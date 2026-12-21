// SPDX-License-Identifier: GPL-2.0-or-later
#include "hidremote.h"
#include "homebridge.h"

#include <QDebug>
#include <QHash>
#include <QList>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <hidsdi.h>
#include <hidpi.h>
#include <powrprof.h>

namespace {
HidRemote *g_remote = nullptr;
int g_logged = 0;

constexpr USHORT kConsumerPage = 0x0C;

struct DeviceState {
    QByteArray preparsed;
    QList<USAGE> down;
};
QHash<HANDLE, DeviceState> g_devices;

// 4.23: tegen dubbel stappen. Sommige afstandsbedieningen sturen dezelfde knop via twee
// HID-collecties (of twee keer kort na elkaar). Per toets: welk apparaat hem ingedrukt houdt en
// wanneer hij voor het laatst is ingedrukt. Een tweede "omlaag" binnen kDebounceMs telt niet.
constexpr qint64 kDebounceMs = 90;
struct KeyState {
    HANDLE owner = nullptr;
    qint64 lastDown = -1000000;
};
QHash<WORD, KeyState> g_keys;
int g_debounced = 0;

// Consumer-codes die Windows zelf niet omzet naar een toets
WORD vkForUsage(USAGE usage)
{
    switch (usage) {
    case 0x40: return VK_APPS;     // Menu
    case 0x41: return VK_RETURN;   // Menu Pick (OK)
    case 0x42: return VK_UP;       // Menu Up
    case 0x43: return VK_DOWN;     // Menu Down
    case 0x44: return VK_LEFT;     // Menu Left
    case 0x45: return VK_RIGHT;    // Menu Right
    case 0x46: return VK_BROWSER_BACK;   // Menu Escape
    case 0x9C: return VK_PRIOR;    // Channel Increment
    case 0x9D: return VK_NEXT;     // Channel Decrement
    default: return 0;
    }
}

void sendKey(WORD vk, bool down)
{
    INPUT in = {};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.dwExtraInfo = ULONG_PTR(RemoteDedupe::kRemoteInput);
    if (vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT || vk == VK_APPS || vk == VK_PRIOR || vk == VK_NEXT) {
        in.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    }
    if (!down) {
        in.ki.dwFlags |= KEYEVENTF_KEYUP;
    }
    SendInput(1, &in, sizeof(INPUT));
}

// Alle HID-apparaten in het log, zodat te zien is of de afstandsbediening bij Windows bekend is
void logDevices()
{
    UINT n = 0;
    GetRawInputDeviceList(nullptr, &n, sizeof(RAWINPUTDEVICELIST));
    QList<RAWINPUTDEVICELIST> list(qsizetype(n), RAWINPUTDEVICELIST{});
    if (n == 0 || GetRawInputDeviceList(list.data(), &n, sizeof(RAWINPUTDEVICELIST)) == UINT(-1)) {
        return;
    }
    for (const RAWINPUTDEVICELIST &d : std::as_const(list)) {
        wchar_t name[512] = {};
        UINT nameSize = 512;
        GetRawInputDeviceInfoW(d.hDevice, RIDI_DEVICENAME, name, &nameSize);
        RID_DEVICE_INFO info = {};
        info.cbSize = sizeof(info);
        UINT infoSize = sizeof(info);
        GetRawInputDeviceInfoW(d.hDevice, RIDI_DEVICEINFO, &info, &infoSize);
        if (d.dwType == RIM_TYPEHID) {
            qInfo().nospace() << "Remote: device HID page 0x" << Qt::hex << info.hid.usUsagePage << " usage 0x" << info.hid.usUsage
                              << " vid 0x" << info.hid.dwVendorId << " pid 0x" << info.hid.dwProductId << " " << QString::fromWCharArray(name);
        } else if (d.dwType == RIM_TYPEKEYBOARD) {
            qInfo() << "Remote: device keyboard" << QString::fromWCharArray(name);
        }
    }
}

void goToSleep()
{
    qInfo() << "Remote: power key -> sleep";
    SetSuspendState(FALSE, FALSE, FALSE);
}

LRESULT CALLBACK remoteWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_INPUT && g_remote) {
        g_remote->handleRawInput(reinterpret_cast<void *>(lParam));
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
}

HidRemote::HidRemote(QObject *parent)
    : QObject(parent)
{
    g_remote = this;
    WNDCLASSW wc = {};
    wc.lpfnWndProc = remoteWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"KijkluisterHidRemote";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
    m_hwnd = hwnd;
    RAWINPUTDEVICE rid = {};
    rid.usUsagePage = kConsumerPage;
    rid.usUsage = 0;      // alle Consumer-collecties (niet alleen Consumer Control)
    rid.dwFlags = RIDEV_PAGEONLY | RIDEV_INPUTSINK;
    rid.hwndTarget = hwnd;
    const bool ok = hwnd && RegisterRawInputDevices(&rid, 1, sizeof(rid));
    qInfo() << "Remote: HID consumer input" << (ok ? "registered" : "FAILED") << GetLastError();
    logDevices();
}

HidRemote::~HidRemote()
{
    g_remote = nullptr;
    if (m_hwnd) {
        DestroyWindow(static_cast<HWND>(m_hwnd));
    }
}

void HidRemote::handleRawInput(void *hRawInput)
{
    UINT size = 0;
    const auto handle = static_cast<HRAWINPUT>(hRawInput);
    GetRawInputData(handle, RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER));
    if (size == 0 || size > 65536) {
        return;
    }
    QByteArray buffer(int(size), Qt::Uninitialized);
    if (GetRawInputData(handle, RID_INPUT, buffer.data(), &size, sizeof(RAWINPUTHEADER)) != size) {
        return;
    }
    const auto *raw = reinterpret_cast<const RAWINPUT *>(buffer.constData());
    if (raw->header.dwType != RIM_TYPEHID) {
        return;
    }
    DeviceState &dev = g_devices[raw->header.hDevice];
    if (dev.preparsed.isEmpty()) {
        UINT ppSize = 0;
        GetRawInputDeviceInfoW(raw->header.hDevice, RIDI_PREPARSEDDATA, nullptr, &ppSize);
        if (ppSize == 0 || ppSize > 1 << 20) {
            return;
        }
        dev.preparsed.resize(int(ppSize));
        if (GetRawInputDeviceInfoW(raw->header.hDevice, RIDI_PREPARSEDDATA, dev.preparsed.data(), &ppSize) == UINT(-1)) {
            dev.preparsed.clear();
            return;
        }
        wchar_t name[512] = {};
        UINT nameSize = 512;
        GetRawInputDeviceInfoW(raw->header.hDevice, RIDI_DEVICENAME, name, &nameSize);
        qInfo() << "Remote: HID device" << QString::fromWCharArray(name);
    }
    const auto ppd = reinterpret_cast<PHIDP_PREPARSED_DATA>(dev.preparsed.data());
    const BYTE *report = raw->data.hid.bRawData;
    for (DWORD r = 0; r < raw->data.hid.dwCount; ++r, report += raw->data.hid.dwSizeHid) {
        USAGE usages[32];
        ULONG count = 32;
        const NTSTATUS st = HidP_GetUsages(HidP_Input, kConsumerPage, 0, usages, &count, ppd,
                                           reinterpret_cast<PCHAR>(const_cast<BYTE *>(report)), raw->data.hid.dwSizeHid);
        if (st != HIDP_STATUS_SUCCESS) {
            // Ander rapport (bv. accu of spraak): alleen de eerste keren loggen
            if (g_logged < 20) {
                ++g_logged;
                qInfo() << "Remote: HID report" << QByteArray(reinterpret_cast<const char *>(report), int(raw->data.hid.dwSizeHid)).toHex(' ')
                        << "status" << Qt::hex << ULONG(st);
            }
            continue;
        }
        QList<USAGE> now(usages, usages + count);
        for (USAGE u : std::as_const(now)) {
            if (!dev.down.contains(u)) {
                const WORD vk = vkForUsage(u);
                if (g_logged < 500) {
                    ++g_logged;
                    qInfo() << "Remote: HID usage" << Qt::hex << u << "down ->" << (vk ? "vk" : "(Windows)") << vk;
                }
                if (vk) {
                    KeyState &ks = g_keys[vk];
                    const qint64 t = qint64(GetTickCount64());
                    if ((ks.owner && ks.owner != raw->header.hDevice) || t - ks.lastDown < kDebounceMs
                        || RemoteDedupe::physicalKeyJustDown(vk)) {
                        if (g_debounced++ < 50) {
                            qInfo() << "Remote: debounced" << Qt::hex << u << "vk" << vk << Qt::dec << (t - ks.lastDown) << "ms";
                        }
                    } else {
                        ks.owner = raw->header.hDevice;
                        ks.lastDown = t;
                        RemoteDedupe::remoteKeySent(vk);
                        sendKey(vk, true);
                    }
                } else if (u == 0xCF || u == 0x221) {   // Spraak / Assistent (microfoonknop)
                    Q_EMIT voiceKey();
                } else if (u == 0x30) {   // Power
                    QMetaObject::invokeMethod(this, [] { goToSleep(); }, Qt::QueuedConnection);
                } else if (u == 0x77) {   // YouTube-knop
                    Q_EMIT serviceKey(QStringLiteral("YouTube"));
                } else if (u == 0x78) {   // Netflix-knop
                    Q_EMIT serviceKey(QStringLiteral("Netflix"));
                }
            }
        }
        for (USAGE u : std::as_const(dev.down)) {
            if (!now.contains(u)) {
                if (const WORD vk = vkForUsage(u)) {
                    KeyState &ks = g_keys[vk];
                    if (ks.owner == raw->header.hDevice) {
                        ks.owner = nullptr;
                        sendKey(vk, false);
                    }
                }
            }
        }
        dev.down = now;
    }
}
#else
HidRemote::HidRemote(QObject *parent) : QObject(parent) {}
HidRemote::~HidRemote() = default;
#endif
