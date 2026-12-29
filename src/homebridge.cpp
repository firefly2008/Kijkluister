// SPDX-License-Identifier: GPL-2.0-or-later
#include "homebridge.h"
#include "adskip.h"
#include "introskip.h"
#include "mpcplayer.h"

#include <QCursor>
#include <QDateTime>
#include <QFileInfo>
#include <QGuiApplication>
#include <QScreen>
#include <QWindow>

#include <SDL3/SDL_gamepad.h>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>


namespace {
HomeBridge *g_bridge = nullptr;
HHOOK g_hook = nullptr;
constexpr ULONG_PTR kOwnInput = 0x4B4C4B42;   // merkt toetsen die we zelf sturen

// RemoteDedupe (zie homebridge.h): tijden per toets, alleen voor navigatietoetsen
qint64 g_physDown[256] = {};
qint64 g_remoteDown[256] = {};
bool g_swallowHeld[256] = {};

bool isNavKey(DWORD vk)
{
    return vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT || vk == VK_RETURN || vk == VK_APPS;
}

// true = echte toets tegenhouden (dubbel van een HidRemote-toets)
bool dedupePhysical(DWORD vk, bool down, bool injected)
{
    if (vk > 255 || injected || !isNavKey(vk)) {
        return false;
    }
    const qint64 now = qint64(GetTickCount64());
    if (!down) {
        const bool held = g_swallowHeld[vk];
        g_swallowHeld[vk] = false;
        return held;
    }
    if (now - g_remoteDown[vk] < RemoteDedupe::kWindowMs) {
        static int logged = 0;
        if (logged++ < 50) {
            qInfo() << "Remote: duplicate key dropped vk" << Qt::hex << vk << Qt::dec << (now - g_remoteDown[vk]) << "ms";
        }
        g_swallowHeld[vk] = true;
        return true;
    }
    g_physDown[vk] = now;
    return false;
}

LRESULT CALLBACK keyboardHook(int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HC_ACTION && g_bridge) {
        const auto *info = reinterpret_cast<KBDLLHOOKSTRUCT *>(lParam);
        const bool down = wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN;
        bool swallow = false;
        // Wat we zelf sturen (Terug doorgeven aan de browser) niet opnieuw afhandelen
        if (info->dwExtraInfo == kOwnInput) {
            return CallNextHookEx(g_hook, code, wParam, lParam);
        }
        if (dedupePhysical(info->vkCode, wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN, info->flags & LLKHF_INJECTED)) {
            return 1;
        }
        // Diagnose afstandsbediening: navigatie- en mediatoetsen loggen (geen letters/cijfers)
        static int logged = 0;
        const DWORD vk = info->vkCode;
        if (down && logged < 300 && ((vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_RETURN || vk == VK_ESCAPE
                                     || vk == VK_APPS || (vk >= VK_BROWSER_BACK && vk <= VK_LAUNCH_APP2))) {
            ++logged;
            qInfo() << "Key: vk" << Qt::hex << vk << "scan" << info->scanCode << ((info->flags & LLKHF_INJECTED) ? "injected" : "");
        }
        g_bridge->keyEvent(info->vkCode, down, swallow);
        if (swallow) {
            return 1;
        }
    }
    return CallNextHookEx(g_hook, code, wParam, lParam);
}

QString processNameOf(HWND hwnd)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) {
        return {};
    }
    wchar_t path[MAX_PATH];
    DWORD size = MAX_PATH;
    QString name;
    if (QueryFullProcessImageNameW(process, 0, path, &size)) {
        name = QFileInfo(QString::fromWCharArray(path, int(size))).fileName().toLower();
    }
    CloseHandle(process);
    return name;
}

// Opdrachtregel van een ander proces (Windows 8.1+: ProcessCommandLineInformation)
QString commandLineOf(DWORD pid)
{
    using NtQip = LONG(NTAPI *)(HANDLE, ULONG, PVOID, ULONG, PULONG);
    static const auto query = reinterpret_cast<NtQip>(
        reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess")));
    if (!query) {
        return {};
    }
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) {
        return {};
    }
    QString result;
    ULONG needed = 0;
    query(process, 60, nullptr, 0, &needed);
    if (needed > 0 && needed < 1 << 20) {
        QByteArray buffer(int(needed), Qt::Uninitialized);
        if (query(process, 60, buffer.data(), needed, &needed) >= 0) {
            struct Us { USHORT length; USHORT maximum; PWSTR text; };
            const auto *us = reinterpret_cast<const Us *>(buffer.constData());
            if (us->text) {
                result = QString::fromWCharArray(us->text, us->length / 2);
            }
        }
    }
    CloseHandle(process);
    return result;
}

void tapKey(WORD vk)
{
    INPUT in[2] = {};
    in[0].type = INPUT_KEYBOARD;
    in[0].ki.wVk = vk;
    in[0].ki.dwExtraInfo = kOwnInput;
    in[1] = in[0];
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, in, sizeof(INPUT));
}

// Volume van het standaard geluidsapparaat een stap omhoog/omlaag (zoals de volumetoetsen van Windows)
// step 0 = dempen aan/uit. Geeft het nieuwe niveau (0-100) of -1 zonder geluidsapparaat.
int stepVolume(int step, bool *mutedOut, int most = 100)
{
    int result = -1;
    IMMDeviceEnumerator *enumerator = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
                                reinterpret_cast<void **>(&enumerator)))) {
        qWarning() << "Volume: no device enumerator";
        return -1;
    }
    IMMDevice *device = nullptr;
    if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device))) {
        IAudioEndpointVolume *volume = nullptr;
        if (SUCCEEDED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, reinterpret_cast<void **>(&volume)))) {
            BOOL muted = FALSE;
            volume->GetMute(&muted);
            if (step > 0) {
                volume->SetMute(FALSE, nullptr);
                volume->VolumeStepUp(nullptr);
                muted = FALSE;
            } else if (step < 0) {
                volume->VolumeStepDown(nullptr);
            } else {
                muted = !muted;
                volume->SetMute(muted, nullptr);
            }
            float level = 0;
            volume->GetMasterVolumeLevelScalar(&level);
            if (step > 0 && level * 100 > float(most) + 0.5F) {
                level = float(most) / 100;
                volume->SetMasterVolumeLevelScalar(level, nullptr);
            }
            result = qRound(level * 100);
            if (mutedOut) {
                *mutedOut = muted;
            }
            qInfo() << "Volume:" << (step > 0 ? "up" : step < 0 ? "down" : "mute") << result << "muted" << bool(muted);
            volume->Release();
        }
        device->Release();
    }
    enumerator->Release();
    return result;
}

// Harder dan toegestaan? Dan terug naar de grens. Geeft het niveau als er iets veranderde, anders -1
int capVolume(int most)
{
    int result = -1;
    IMMDeviceEnumerator *enumerator = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), reinterpret_cast<void **>(&enumerator)))) {
        return -1;
    }
    IMMDevice *device = nullptr;
    if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device))) {
        IAudioEndpointVolume *volume = nullptr;
        if (SUCCEEDED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, reinterpret_cast<void **>(&volume)))) {
            float level = 0;
            if (SUCCEEDED(volume->GetMasterVolumeLevelScalar(&level)) && level * 100 > float(most) + 0.5F
                && SUCCEEDED(volume->SetMasterVolumeLevelScalar(float(most) / 100, nullptr))) {
                result = most;
            }
            volume->Release();
        }
        device->Release();
    }
    enumerator->Release();
    return result;
}

BOOL CALLBACK collectOwnBrowser(HWND hwnd, LPARAM param)
{
    if (!IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER)) {
        return TRUE;
    }
    const QString exe = processNameOf(hwnd);
    if (exe != QLatin1String("msedge.exe") && exe != QLatin1String("chrome.exe")) {
        return TRUE;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    // Onze profielmappen: %LOCALAPPDATA%\Kijkluister\browser, \browser-nieuws, \browser-netflix en \browser-trailer
    if (commandLineOf(pid).contains(QLatin1String("\\Kijkluister\\browser"), Qt::CaseInsensitive)) {
        reinterpret_cast<QList<HWND> *>(param)->append(hwnd);
    }
    return TRUE;
}
}

bool RemoteDedupe::physicalKeyJustDown(unsigned long vk)
{
    return vk <= 255 && qint64(GetTickCount64()) - g_physDown[vk] < kWindowMs;
}

void RemoteDedupe::remoteKeySent(unsigned long vk)
{
    if (vk <= 255) {
        g_remoteDown[vk] = qint64(GetTickCount64());
    }
}
#endif

void HomeBridge::changeVolume(int step)
{
#ifdef Q_OS_WIN
    bool muted = false;
    const int level = stepVolume(step, &muted, m_maxVolume);
    if (level >= 0) {
        Q_EMIT volumeChanged(level, muted);
    }
#else
    Q_UNUSED(step)
#endif
}

void HomeBridge::setMaxVolume(int percent)
{
    percent = qBound(5, percent, 100);
    if (percent == m_maxVolume) {
        return;
    }
    m_maxVolume = percent;
    qInfo() << "Volume: maximum" << percent;
    const auto guard = [this] {
#ifdef Q_OS_WIN
        // Ook als het volume buiten Kijkluister om omhoog gaat, of een andere geluidsuitgang harder staat
        if (const int level = capVolume(m_maxVolume); level >= 0) {
            qInfo() << "Volume: back to the maximum" << level;
            Q_EMIT volumeChanged(level, false);
        }
#endif
    };
    m_volumeGuard.disconnect();
    if (percent >= 100) {
        m_volumeGuard.stop();
        return;
    }
    connect(&m_volumeGuard, &QTimer::timeout, this, guard);
    m_volumeGuard.start(2000);
    guard();
}

int HomeBridge::closeOwnBrowserWindows()
{
#ifdef Q_OS_WIN
    QList<HWND> windows;
    EnumWindows(collectOwnBrowser, reinterpret_cast<LPARAM>(&windows));
    for (HWND w : std::as_const(windows)) {
        PostMessageW(w, WM_CLOSE, 0, 0);
    }
    if (!windows.isEmpty()) {
        qInfo() << "Closed" << windows.size() << "own browser window(s)";
    }
    return int(windows.size());
#else
    return 0;
#endif
}

namespace {
HomeBridge *g_instance = nullptr;
}

HomeBridge *HomeBridge::instance()
{
    return g_instance;
}

HomeBridge::HomeBridge(QWindow *main, QObject *parent)
    : QObject(parent)
    , m_main(main)
{
    g_instance = this;
    m_backHold.setSingleShot(true);
    m_backHold.setInterval(900);
    connect(&m_backHold, &QTimer::timeout, this, [this] {
        m_backFired = true;
        qInfo() << "Home: back held";
        leave();
    });
    m_poll.setInterval(250);
    connect(&m_poll, &QTimer::timeout, this, &HomeBridge::poll);
    m_escHold.setSingleShot(true);
    m_escHold.setInterval(800);
    connect(&m_escHold, &QTimer::timeout, this, [this] {
        if (m_escDown && m_external) {
            qInfo() << "Home: Esc held";
            leave();
        }
    });
#ifdef Q_OS_WIN
    g_bridge = this;
    g_hook = SetWindowsHookExW(WH_KEYBOARD_LL, keyboardHook, GetModuleHandleW(nullptr), 0);
    qInfo() << "Home: keyboard hook" << (g_hook ? "installed" : "FAILED");
#endif
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive && m_external) {
            m_external = false;
            setShowButton(false);
            m_poll.stop();
            Q_EMIT changed();
        }
    });
}

HomeBridge::~HomeBridge()
{
    g_instance = nullptr;
#ifdef Q_OS_WIN
    if (g_hook) {
        UnhookWindowsHookEx(g_hook);
    }
    g_bridge = nullptr;
#endif
}

void HomeBridge::externalLaunched(bool returnHere, bool backLeaves)
{
    m_external = true;
    m_returnHere = returnHere;
    m_backLeaves = backLeaves;
    m_launchedAt = QDateTime::currentMSecsSinceEpoch();
    m_poll.start();
    Q_EMIT changed();
}

// Home-knop: de eerste 6 seconden na het openen, en zolang de muis bovenaan het scherm is
void HomeBridge::poll()
{
    if (!m_external) {
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const QPoint pos = QCursor::pos();
    QScreen *screen = QGuiApplication::screenAt(pos);
    if (screen && pos.y() - screen->geometry().top() < screen->geometry().height() / 12) {
        m_lastNearTop = now;
    }
    setShowButton(now - m_launchedAt < 6000 || now - m_lastNearTop < 2500);
}

void HomeBridge::setShowButton(bool show)
{
    if (show != m_showButton) {
        m_showButton = show;
        Q_EMIT changed();
    }
}

void HomeBridge::keyEvent(unsigned long vk, bool down, bool &swallow)
{
#ifdef Q_OS_WIN
    if (vk == VK_BROWSER_HOME) {
        // Home-toets van afstandsbediening/toetsenbord: altijd naar Kijkluister (niet de startpagina van de browser)
        swallow = true;
        if (down) {
            qInfo() << "Home: home key";
            QMetaObject::invokeMethod(this, &HomeBridge::leave, Qt::QueuedConnection);
        }
        return;
    }
    if (vk == VK_VOLUME_UP || vk == VK_VOLUME_DOWN || vk == VK_VOLUME_MUTE) {
        // Volumetoetsen (bv. Google TV-afstandsbediening): zelf het pc-volume regelen. Windows doet dat
        // niet altijd als Kijkluister voorop staat, omdat Qt de toets dan niet doorgeeft.
        swallow = true;
        if (down) {
            const int step = vk == VK_VOLUME_UP ? 1 : vk == VK_VOLUME_DOWN ? -1 : 0;
            QMetaObject::invokeMethod(this, [this, step] { changeVolume(step); }, Qt::QueuedConnection);
        }
        return;
    }
    if (vk == VK_BROWSER_BACK) {
        // Terug-toets (bv. Chromecast/Google TV-afstandsbediening) in een app of website die wij openden:
        // kort = vorige pagina (MPC-HC: sluiten), vasthouden = startscherm. In Kijkluister zelf: gewoon Qt::Key_Back.
        if (!down) {
            if (m_keyBackDown) {
                swallow = true;
                m_keyBackDown = false;
                QMetaObject::invokeMethod(this, [this] {
                    m_backHold.stop();
                    if (!m_backFired) {
                        backPressed();
                    }
                }, Qt::QueuedConnection);
            }
            return;
        }
        if (m_keyBackDown) {   // herhaling bij vasthouden: ook niet naar Kijkluister, dat intussen voorop kan staan
            swallow = true;
            return;
        }
        const HWND fg = GetForegroundWindow();
        const HWND ours = m_main ? reinterpret_cast<HWND>(m_main->winId()) : nullptr;
        if (!m_external || !fg || fg == ours) {
            return;
        }
        swallow = true;
        m_keyBackDown = true;
        QMetaObject::invokeMethod(this, [this] {
            m_backFired = false;
            m_backHold.start();
        }, Qt::QueuedConnection);
        return;
    }
    // 4.26: bij een opname: ⏭ = reclame overslaan (of een minuut vooruit), Menu-toets = snelheid
    if (vk == VK_MEDIA_NEXT_TRACK || vk == VK_APPS) {
        AdSkip *ads = AdSkip::instance();
        MpcPlayer *mpc = MpcPlayer::instance();
        if (ads && ads->playing() && mpc && mpc->inFront()) {
            swallow = true;
            if (down && !m_adKeyDown) {
                vk == VK_APPS ? QMetaObject::invokeMethod(mpc, &MpcPlayer::cycleSpeed, Qt::QueuedConnection)
                              : QMetaObject::invokeMethod(ads, &AdSkip::jump, Qt::QueuedConnection);
            }
            m_adKeyDown = down;
        }
        return;
    }
    // 4.25: OK/Enter is de knop "Intro overslaan" zolang die in beeld is
    if (vk == VK_RETURN) {
        IntroSkip *intro = IntroSkip::instance();
        MpcPlayer *mpc = MpcPlayer::instance();
        AdSkip *ads = AdSkip::instance();
        const bool introNow = intro && intro->showButton();
        if (down && !m_introKeyDown && (introNow || (ads && ads->showButton())) && mpc && mpc->inFront()) {
            m_introKeyDown = true;
            introNow ? QMetaObject::invokeMethod(intro, &IntroSkip::skip, Qt::QueuedConnection)
                     : QMetaObject::invokeMethod(ads, &AdSkip::skip, Qt::QueuedConnection);
        }
        swallow = m_introKeyDown;
        if (!down) {
            m_introKeyDown = false;
        }
        return;
    }
    if (vk == VK_ESCAPE) {
        if (down && !m_escDown) {
            m_escDown = true;
            QMetaObject::invokeMethod(this, &HomeBridge::escPressed, Qt::QueuedConnection);
        } else if (down) {
            swallow = m_escLeft;   // nog ingedrukt na leave(): niet ook nog het scherm in Kijkluister sluiten
        } else {
            m_escDown = false;
            m_escLeft = false;
            QMetaObject::invokeMethod(&m_escHold, &QTimer::stop, Qt::QueuedConnection);
        }
    }
#else
    Q_UNUSED(vk)
    Q_UNUSED(down)
    Q_UNUSED(swallow)
#endif
}

// Terug kort ingedrukt in een externe app (hoofdthread)
void HomeBridge::backPressed()
{
#ifdef Q_OS_WIN
    if (backLeaves()) {
        qInfo() << "Home: back from trailer";
        leave();
        return;
    }
    const QString exe = processNameOf(GetForegroundWindow());
    if (exe.startsWith(QLatin1String("mpc-hc"))) {
        qInfo() << "Home: back in" << exe;
        goHome();
    } else {
        qInfo() << "Home: back to" << exe;
        tapKey(VK_BROWSER_BACK);
    }
#endif
}

void HomeBridge::setEscMode(const QString &mode)
{
    m_escMode = (mode == QLatin1String("double") || mode == QLatin1String("direct")) ? mode : QStringLiteral("hold");
    qInfo() << "Home: Esc mode" << m_escMode;
}

// Esc ingedrukt (hoofdthread). Alleen in een app die wij openden telt het.
void HomeBridge::escPressed()
{
    if (!m_external) {
        return;
    }
    if (m_escMode == QLatin1String("direct") || m_backLeaves) {
        qInfo() << "Home: Esc direct";
        leave();
    } else if (m_escMode == QLatin1String("double")) {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now - m_escLastMs < 600) {
            m_escLastMs = 0;
            qInfo() << "Home: Esc double";
            leave();
        } else {
            m_escLastMs = now;
        }
    } else {
        m_escHold.start();
    }
}

void HomeBridge::goHome()
{
    closeExternal();
    Q_EMIT homeRequested();
}

void HomeBridge::leave()
{
    const bool returnHere = m_external && m_returnHere;
    m_escLeft = returnHere && m_escDown;
    closeExternal();
    if (returnHere) {
        qInfo() << "Home: back to the same screen";
        Q_EMIT returned();
    } else {
        Q_EMIT homeRequested();
    }
}

void HomeBridge::trailerFinished()
{
    if (m_external && m_returnHere) {
        leave();
    }
}

void HomeBridge::closeExternal()
{
#ifdef Q_OS_WIN
    // Alle diensten die we openden sluiten, ook die achter andere vensters (niet alleen het voorste)
    closeOwnBrowserWindows();
    HWND foreground = GetForegroundWindow();
    const HWND ours = m_main ? reinterpret_cast<HWND>(m_main->winId()) : nullptr;
    if (foreground && foreground != ours && m_external) {
        const QString exe = processNameOf(foreground);
        if (exe == QLatin1String("msedge.exe") || exe == QLatin1String("chrome.exe") || exe.startsWith(QLatin1String("mpc-hc"))) {
            qInfo() << "Home: closing" << exe;
            PostMessageW(foreground, WM_CLOSE, 0, 0);
        } else if (!exe.isEmpty() && exe != QLatin1String("explorer.exe")) {
            qInfo() << "Home: minimizing" << exe;
            ShowWindow(foreground, SW_MINIMIZE);
        }
    }
    if (ours) {
        // Naar voren halen, ook als Windows dat normaal tegenhoudt
        const DWORD fgThread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
        const DWORD ourThread = GetCurrentThreadId();
        if (fgThread != ourThread) {
            AttachThreadInput(fgThread, ourThread, TRUE);
        }
        ShowWindow(ours, SW_SHOW);
        SetForegroundWindow(ours);
        if (fgThread != ourThread) {
            AttachThreadInput(fgThread, ourThread, FALSE);
        }
    }
#endif
    m_external = false;
    setShowButton(false);
    m_poll.stop();
    Q_EMIT changed();
}

#ifdef Q_OS_WIN
namespace {
void tapVirtualKey(WORD vk, bool down, bool withAlt = false)
{
    INPUT inputs[2] = {};
    int n = 0;
    if (withAlt && down) {
        inputs[n].type = INPUT_KEYBOARD;
        inputs[n].ki.wVk = VK_MENU;
        ++n;
    }
    inputs[n].type = INPUT_KEYBOARD;
    inputs[n].ki.wVk = vk;
    if (!down) {
        inputs[n].ki.dwFlags = KEYEVENTF_KEYUP;
    }
    if (vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT) {
        inputs[n].ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    }
    ++n;
    SendInput(n, inputs, sizeof(INPUT));
    if (withAlt && !down) {
        INPUT up = {};
        up.type = INPUT_KEYBOARD;
        up.ki.wVk = VK_MENU;
        up.ki.dwFlags = KEYEVENTF_KEYUP;
        SendInput(1, &up, sizeof(INPUT));
    }
}
}
#endif

bool HomeBridge::handleBrowserButton(int button, bool pressed)
{
#ifdef Q_OS_WIN
    if (!m_external) {
        return false;
    }
    const QString exe = processNameOf(GetForegroundWindow());
    if (exe != QLatin1String("msedge.exe") && exe != QLatin1String("chrome.exe")) {
        return false;
    }
    switch (button) {
    case SDL_GAMEPAD_BUTTON_DPAD_UP: tapVirtualKey(VK_UP, pressed); return true;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: tapVirtualKey(VK_DOWN, pressed); return true;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: tapVirtualKey(VK_LEFT, pressed); return true;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: tapVirtualKey(VK_RIGHT, pressed); return true;
    case SDL_GAMEPAD_BUTTON_SOUTH: tapVirtualKey(VK_RETURN, pressed); return true;
    case SDL_GAMEPAD_BUTTON_EAST:
        // Kort: vorige pagina (Alt+Links). Vasthouden: terug naar de tegels
        if (pressed) {
            m_backFired = false;
            m_backHold.start();
        } else if (!m_backFired) {
            m_backHold.stop();
            if (m_backLeaves) {
                leave();
                return true;
            }
            tapVirtualKey(VK_LEFT, true, true);
            tapVirtualKey(VK_LEFT, false, true);
        }
        return true;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: tapVirtualKey(VK_PRIOR, pressed); return true;   // pagina omhoog
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: tapVirtualKey(VK_NEXT, pressed); return true;  // pagina omlaag
    case SDL_GAMEPAD_BUTTON_NORTH: tapVirtualKey(VK_SPACE, pressed); return true;          // pauze/afspelen
    default:
        return false;
    }
#else
    Q_UNUSED(button)
    Q_UNUSED(pressed)
    return false;
#endif
}

void HomeBridge::startDictation()
{
#ifdef Q_OS_WIN
    INPUT in[4] = {};
    in[0].type = INPUT_KEYBOARD; in[0].ki.wVk = VK_LWIN;
    in[1].type = INPUT_KEYBOARD; in[1].ki.wVk = 'H';
    in[2].type = INPUT_KEYBOARD; in[2].ki.wVk = 'H'; in[2].ki.dwFlags = KEYEVENTF_KEYUP;
    in[3].type = INPUT_KEYBOARD; in[3].ki.wVk = VK_LWIN; in[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(4, in, sizeof(INPUT));
    qInfo() << "Dictation started";
#endif
}

void HomeBridge::raiseWindow()
{
#ifdef Q_OS_WIN
    const HWND ours = m_main ? reinterpret_cast<HWND>(m_main->winId()) : nullptr;
    if (!ours) {
        return;
    }
    const DWORD fgThread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
    const DWORD ourThread = GetCurrentThreadId();
    if (fgThread != ourThread) {
        AttachThreadInput(fgThread, ourThread, TRUE);
    }
    ShowWindow(ours, SW_SHOW);
    SetForegroundWindow(ours);
    if (fgThread != ourThread) {
        AttachThreadInput(fgThread, ourThread, FALSE);
    }
#endif
}
