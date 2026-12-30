// SPDX-License-Identifier: GPL-2.0-or-later
#include "homebridge.h"
#include "adskip.h"
#include "introskip.h"
#include "mpcplayer.h"
#include "playback.h"

#include <QCursor>
#include <QDateTime>
#include <QFileInfo>
#include <QGuiApplication>
#include <QScreen>
#include <QWindow>
#include <QtMath>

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

// Het volume van nu (0-100), of -1 zonder geluidsapparaat
int readVolume(bool *muted)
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
            BOOL off = FALSE;
            if (SUCCEEDED(volume->GetMasterVolumeLevelScalar(&level)) && SUCCEEDED(volume->GetMute(&off))) {
                result = qRound(level * 100);
                *muted = off;
            }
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
    // Onze profielmappen: %LOCALAPPDATA%\Mirasono\browser, \browser-nieuws, \browser-netflix en \browser-trailer
    const QString command = commandLineOf(pid);
    if (command.contains(QLatin1String("\\Mirasono\\browser"), Qt::CaseInsensitive)
        || command.contains(QLatin1String("\\Kijkluister\\browser"), Qt::CaseInsensitive)) {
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
        checkSound();
    }
#else
    Q_UNUSED(step)
#endif
}

void HomeBridge::checkSound()
{
#ifdef Q_OS_WIN
    Playback *playback = Playback::instance();
    MpcPlayer *mpc = MpcPlayer::instance();
    if (!playback || !playback->muteSubtitles()) {
        return;
    }
    if (!playback->watching() && !(mpc && mpc->running())) {
        playback->setSoundOff(false);   // er speelt niets: bij de volgende film opnieuw meten
        return;
    }
    bool muted = false;
    if (const int level = readVolume(&muted); level >= 0) {
        playback->setSoundOff(muted || level == 0);
    }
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
    connect(&m_soundCheck, &QTimer::timeout, this, &HomeBridge::checkSound);
    m_soundCheck.start(1000);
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
    m_okHold.setSingleShot(true);
    m_okHold.setInterval(700);
    connect(&m_okHold, &QTimer::timeout, this, [this] {
        m_okFired = true;
        setMouseMode(!m_mouseMode);
        Q_EMIT mouseToggled(m_mouseMode);
    });
    m_arrowTimer.setInterval(16);
    m_arrowTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_arrowTimer, &QTimer::timeout, this, &HomeBridge::arrowTick);
    m_pointerHide.setSingleShot(true);
    m_pointerHide.setInterval(3000);
    connect(&m_pointerHide, &QTimer::timeout, this, [this] {
        m_pointerShown = false;
        Q_EMIT mouseChanged();
    });
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive && m_external) {
            m_external = false;
            setMouseMode(false);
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

void HomeBridge::externalLaunched(bool returnHere, bool backLeaves, bool keepBrowser)
{
    m_external = true;
    m_returnHere = returnHere;
    m_backLeaves = backLeaves;
    m_keepBrowser = keepBrowser;
    m_launchedAt = QDateTime::currentMSecsSinceEpoch();
    m_browserFront = false;
    m_justOpened = true;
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
#ifdef Q_OS_WIN
    const QString exe = processNameOf(GetForegroundWindow());
    m_browserFront = exe == QLatin1String("msedge.exe") || exe == QLatin1String("chrome.exe");
#endif
    if (m_mouseMode && !m_browserFront) {
        setMouseMode(false);   // ander programma voorop: pijltjes horen daar weer bij
    }
    const bool justOpened = now - m_launchedAt < 6000;
    if (justOpened != m_justOpened) {
        m_justOpened = justOpened;
        Q_EMIT changed();
    }
    const QPoint pos = QCursor::pos();
    QScreen *screen = QGuiApplication::screenAt(pos);
    if (screen && pos.y() - screen->geometry().top() < screen->geometry().height() / 12) {
        m_lastNearTop = now;
    }
    setShowButton(justOpened || now - m_lastNearTop < 2500);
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
    if (mouseKeyEvent(vk, down)) {
        swallow = true;
        return;
    }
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
        if (!m_keepBrowser && (exe == QLatin1String("msedge.exe") || exe == QLatin1String("chrome.exe") || exe.startsWith(QLatin1String("mpc-hc")))) {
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
    setMouseMode(false);
    setShowButton(false);
    m_poll.stop();
    Q_EMIT changed();
}

// --- 4.30: muisstand ---
namespace {
constexpr unsigned long kReturn = 0x0D, kPageUp = 0x21, kPageDown = 0x22, kLeft = 0x25, kUp = 0x26, kRight = 0x27, kDown = 0x28, kMenu = 0x5D;

bool modifierDown()
{
#ifdef Q_OS_WIN
    for (const int vk : {VK_SHIFT, VK_CONTROL, VK_MENU, VK_LWIN, VK_RWIN}) {
        if (GetAsyncKeyState(vk) & 0x8000) {
            return true;
        }
    }
#endif
    return false;
}
}

void HomeBridge::setMouseEnabled(bool on)
{
    if (on == m_mouseEnabled) {
        return;
    }
    m_mouseEnabled = on;
    if (!on) {
        setMouseMode(false);
    }
    Q_EMIT mouseChanged();
}

void HomeBridge::setMouseMode(bool on)
{
    on = on && m_mouseEnabled;
    if (on == m_mouseMode) {
        return;
    }
    m_mouseMode = on;
    m_arrows = 0;
    m_arrowTimer.stop();
    qInfo() << "Mouse mode" << on;
    if (on) {
        // Aanwijzer niet in een hoek laten beginnen: dan is hij niet te vinden
        QScreen *screen = m_main ? m_main->screen() : QGuiApplication::primaryScreen();
        const QRect area = screen->geometry();
        const QRect inside = area.adjusted(area.width() / 20, area.height() / 20, -area.width() / 20, -area.height() / 20);
        if (!inside.contains(QCursor::pos())) {
            QCursor::setPos(screen, area.center());
        }
    }
    m_pointer = QCursor::pos();
    m_pointerShown = on;
    m_pointerHide.stop();
    Q_EMIT pointerMoved();
    Q_EMIT mouseChanged();
}

// Toetsen terwijl een website voorop staat (vanuit de toetshook: snel klaar zijn, het werk komt daarna)
bool HomeBridge::mouseKeyEvent(unsigned long vk, bool down)
{
    if (vk == kReturn && m_okDown) {
        if (!down) {
            m_okDown = false;
            QMetaObject::invokeMethod(this, [this] {
                m_okHold.stop();
                if (m_okFired) {
                    return;
                }
                if (m_mouseMode) {
                    clickPointer();
                    return;
                }
                ++m_enters;
#ifdef Q_OS_WIN
                if (!m_mouseTest) {
                    tapKey(VK_RETURN);
                }
#endif
            }, Qt::QueuedConnection);
        }
        return true;
    }
    if (vk == kMenu && m_menuKeyDown) {
        m_menuKeyDown = down;
        return true;
    }
    const int arrow = vk == kLeft ? 1 : vk == kUp ? 2 : vk == kRight ? 4 : vk == kDown ? 8 : 0;
    if (arrow && !down && (m_arrowKeys & arrow)) {
        m_arrowKeys &= ~arrow;
        QMetaObject::invokeMethod(this, [this, arrow] { arrowKey(arrow, false); }, Qt::QueuedConnection);
        return true;
    }
    if (!down || !m_mouseEnabled || !browserInFront() || modifierDown()) {
        return false;
    }
    if (vk == kReturn) {
        m_okDown = true;
        QMetaObject::invokeMethod(this, [this] {
            m_okFired = false;
            m_okHold.start();
        }, Qt::QueuedConnection);
        return true;
    }
    if (vk == kMenu) {
        m_menuKeyDown = true;
        QMetaObject::invokeMethod(this, [this] {
            setMouseMode(!m_mouseMode);
            Q_EMIT mouseToggled(m_mouseMode);
        }, Qt::QueuedConnection);
        return true;
    }
    if (!m_mouseMode) {
        return false;
    }
    if (arrow) {
        m_arrowKeys |= arrow;
        QMetaObject::invokeMethod(this, [this, arrow] { arrowKey(arrow, true); }, Qt::QueuedConnection);
        return true;
    }
    if (vk == kPageUp || vk == kPageDown) {
        QMetaObject::invokeMethod(this, [this, vk] { wheel(vk == kPageUp ? 3 : -3); }, Qt::QueuedConnection);
        return true;
    }
    return false;
}

void HomeBridge::arrowKey(int direction, bool down)
{
    if (!down) {
        m_arrows &= ~direction;
        if (!m_arrows) {
            m_arrowTimer.stop();
        }
        return;
    }
    if (m_arrows & direction) {
        return;   // herhaling van de toets: arrowTick beweegt al
    }
    if (!m_arrows) {
        m_arrowHeld.start();
        m_edgeTicks = 0;
        m_arrowTimer.start();
    }
    m_arrows |= direction;
    // Kort tikken = een klein stapje
    movePointer((direction == 4) * 14 - (direction == 1) * 14, (direction == 8) * 14 - (direction == 2) * 14);
}

// Ingedrukt houden: rustig beginnen, daarna steeds sneller. Aan de boven- of onderrand schuift de pagina door
void HomeBridge::arrowTick()
{
    const qint64 held = m_arrowHeld.elapsed();
    if (held < 180) {
        return;
    }
    const double step = (260 + 1500 * qMin(1.0, double(held - 180) / 1300)) * 0.016;
    const double x = ((m_arrows & 4) ? step : 0) - ((m_arrows & 1) ? step : 0), y = ((m_arrows & 8) ? step : 0) - ((m_arrows & 2) ? step : 0);
    const QPoint before = QCursor::pos();
    movePointer(x, y);
    if (y != 0 && m_pointer.y() == before.y() && ++m_edgeTicks % 7 == 0) {
        wheel(y < 0 ? 1 : -1);
    }
}

void HomeBridge::movePointer(double dx, double dy)
{
#ifdef Q_OS_WIN
    // In echte beeldpunten, en als echte muisbeweging: een speler toont dan ook zijn knoppen
    POINT p{};
    GetCursorPos(&p);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &info);
    const RECT area = info.rcMonitor;
    const double scale = double(area.bottom - area.top) / 1080;
    m_restX += dx * scale;
    m_restY += dy * scale;
    const int moveX = int(m_restX), moveY = int(m_restY);
    m_restX -= moveX;
    m_restY -= moveY;
    const int x = qBound(int(area.left), int(p.x) + moveX, int(area.right) - 1), y = qBound(int(area.top), int(p.y) + moveY, int(area.bottom) - 1);
    const int left = GetSystemMetrics(SM_XVIRTUALSCREEN), top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int width = qMax(2, GetSystemMetrics(SM_CXVIRTUALSCREEN)), height = qMax(2, GetSystemMetrics(SM_CYVIRTUALSCREEN));
    SetCursorPos(x, y);
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
    in.mi.dx = LONG((qint64(x - left) * 65536 + 32768) / width);
    in.mi.dy = LONG((qint64(y - top) * 65536 + 32768) / height);
    SendInput(1, &in, sizeof(INPUT));
    m_pointer = QCursor::pos();
#else
    const QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
    const QRect area = (screen ? screen : QGuiApplication::primaryScreen())->geometry();
    m_restX += dx * area.height() / 1080;
    m_restY += dy * area.height() / 1080;
    const QPoint step{int(m_restX), int(m_restY)};
    m_restX -= step.x();
    m_restY -= step.y();
    const QPoint to = QCursor::pos() + step;
    m_pointer = QPoint(qBound(area.left(), to.x(), area.right()), qBound(area.top(), to.y(), area.bottom()));
    QCursor::setPos(m_pointer);
#endif
    showPointer();
}

void HomeBridge::showPointer()
{
    if (!m_pointerShown) {
        m_pointerShown = true;
        Q_EMIT mouseChanged();
    }
    if (!m_mouseMode) {
        m_pointerHide.start();   // telefoon buiten de muisstand: na een paar tellen weer weg
    }
    Q_EMIT pointerMoved();
}

void HomeBridge::clickPointer()
{
    ++m_clicks;
    showPointer();
    if (m_mouseTest) {
        return;
    }
#ifdef Q_OS_WIN
    INPUT in[2] = {};
    in[0].type = INPUT_MOUSE;
    in[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    in[1].type = INPUT_MOUSE;
    in[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(2, in, sizeof(INPUT));
#endif
}

void HomeBridge::wheel(int steps)
{
#ifdef Q_OS_WIN
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_WHEEL;
    in.mi.mouseData = DWORD(steps * WHEEL_DELTA);
    SendInput(1, &in, sizeof(INPUT));
#else
    Q_UNUSED(steps)
#endif
}

void HomeBridge::stick(double x, double y, double scroll)
{
    // Uit de dode zone, en fijner sturen bij een klein beetje uitslag
    const auto curve = [](double v) { return qAbs(v) < 0.22 ? 0.0 : (v < 0 ? -1 : 1) * qPow((qAbs(v) - 0.22) / 0.78, 2); };
    x = curve(x);
    y = curve(y);
    if (x != 0 || y != 0) {
        if (!m_mouseMode && m_mouseEnabled) {
            setMouseMode(true);
            Q_EMIT mouseToggled(true);
        }
        if (m_mouseMode) {
            movePointer(x * 26, y * 26);
        }
    }
    m_restScroll += curve(scroll) * 0.35;
    if (const int steps = int(m_restScroll)) {
        m_restScroll -= steps;
        wheel(-steps);
    }
}

void HomeBridge::phonePointer(const QString &command)
{
    const QStringList parts = command.split(QLatin1Char(','));
    if (parts.value(0) == QLatin1String("m")) {
        movePointer(qBound(-600.0, parts.value(1).toDouble(), 600.0), qBound(-600.0, parts.value(2).toDouble(), 600.0));
    } else if (parts.value(0) == QLatin1String("c")) {
        clickPointer();
    } else if (parts.value(0) == QLatin1String("s")) {
        wheel(qBound(-10, parts.value(1).toInt(), 10));
    }
}

// Zelftest: net doen of er een website voorop staat, en de toetsen langs dezelfde weg sturen als de toetshook
void HomeBridge::testMouse()
{
    m_mouseTest = true;   // geen echte Enter of klik: die zou de gekozen tegel openen
    externalLaunched();
    m_poll.stop();
    m_browserFront = true;
    m_clicks = m_enters = 0;
    const auto key = [this](unsigned long vk, bool down) {
        bool swallow = false;
        keyEvent(vk, down, swallow);
        return swallow;
    };
    const bool enterHeld = key(kReturn, true) && key(kReturn, false);   // kort: gewoon Enter
    const bool arrowFree = !key(kRight, true);                          // muisstand uit: pijltjes zijn van de website
    const auto after = [this](int ms, auto fn) { QTimer::singleShot(ms, this, fn); };
    after(200, [=, this] {
        const bool shortOk = enterHeld && arrowFree && m_enters == 1 && !m_mouseMode;
        key(kReturn, true);
        after(900, [=, this] {
            const bool longOk = m_mouseMode && key(kReturn, false);
            const QPoint from = QCursor::pos();
            const bool moved = key(kRight, true) && key(kRight, true);
            after(700, [=, this] {
                key(kRight, false);
                key(kReturn, true);
                key(kReturn, false);
                after(150, [=, this] {
                    const QPoint to = QCursor::pos();
                    phonePointer(QStringLiteral("m,0,-90"));
                    const QPoint phone = QCursor::pos();
                    const bool menu = key(kMenu, true) && key(kMenu, false);
                    after(150, [=, this] {
                        qInfo() << "Mouse mode ok" << (shortOk && longOk && moved && to.x() - from.x() > 100 && to.y() == from.y() && m_clicks == 1 && m_enters == 1
                                                       && phone.y() < to.y() && menu && !m_mouseMode)
                                << shortOk << longOk << moved << from << to << phone << m_clicks << m_enters << menu << m_mouseMode;
                        m_browserFront = false;
                        m_mouseTest = false;
                        goHome();
                    });
                });
            });
        });
    });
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
    case SDL_GAMEPAD_BUTTON_START:                                                         // muisstand (4.30)
    case SDL_GAMEPAD_BUTTON_WEST: tapVirtualKey(VK_APPS, pressed); return true;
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
