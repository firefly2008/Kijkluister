// SPDX-License-Identifier: GPL-2.0-or-later
#include "displaymode.h"

#include "components.h"
#include "paths.h"

#include <QDebug>
#include <QGuiApplication>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QWindow>
#include <algorithm>
#include <cmath>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {
DisplayMode *s_instance = nullptr;
}

DisplayMode::DisplayMode(QObject *parent)
    : QObject(parent)
{
    s_instance = this;
}

DisplayMode::~DisplayMode()
{
    restore();
#ifdef Q_OS_WIN
    if (m_wakeTimer) {
        CancelWaitableTimer(m_wakeTimer);
        CloseHandle(m_wakeTimer);
    }
    SetThreadExecutionState(ES_CONTINUOUS);
#endif
    if (s_instance == this) {
        s_instance = nullptr;
    }
}

DisplayMode *DisplayMode::instance()
{
    return s_instance;
}

bool DisplayMode::enabled() const
{
    return QSettings(appSettingsFile(), QSettings::IniFormat).value(QStringLiteral("global/matchRate"), false).toBool();
}

QString DisplayMode::screenDevice() const
{
    // GDI-naam (\\.\DISPLAY1) van het scherm waar het Kijkluister-venster op staat.
    // (QScreen::name() geeft in Qt 6 de naam van de monitor, niet de GDI-naam.)
#ifdef Q_OS_WIN
    HMONITOR monitor = nullptr;
    const auto windows = QGuiApplication::topLevelWindows();
    for (QWindow *w : windows) {
        if (w->isVisible() && w->handle()) {
            monitor = MonitorFromWindow(reinterpret_cast<HWND>(w->winId()), MONITOR_DEFAULTTOPRIMARY);
            break;
        }
    }
    if (!monitor) {
        monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    }
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (monitor && GetMonitorInfoW(monitor, &info)) {
        return QString::fromWCharArray(info.szDevice);
    }
#endif
    return {};
}

QVariantList DisplayMode::refreshRates() const
{
    QVariantList rates;
#ifdef Q_OS_WIN
    const std::wstring dev = screenDevice().toStdWString();
    DEVMODEW cur{};
    cur.dmSize = sizeof(cur);
    if (!EnumDisplaySettingsW(dev.c_str(), ENUM_CURRENT_SETTINGS, &cur)) {
        return rates;
    }
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    for (DWORD i = 0; EnumDisplaySettingsW(dev.c_str(), i, &dm); ++i) {
        if (dm.dmPelsWidth == cur.dmPelsWidth && dm.dmPelsHeight == cur.dmPelsHeight && dm.dmBitsPerPel == cur.dmBitsPerPel
            && dm.dmDisplayFrequency > 1 && !rates.contains(int(dm.dmDisplayFrequency))) {
            rates.append(int(dm.dmDisplayFrequency));
        }
    }
    std::sort(rates.begin(), rates.end(), [](const QVariant &a, const QVariant &b) { return a.toInt() < b.toInt(); });
#endif
    return rates;
}

int DisplayMode::currentRate() const
{
#ifdef Q_OS_WIN
    DEVMODEW cur{};
    cur.dmSize = sizeof(cur);
    const std::wstring dev = screenDevice().toStdWString();
    if (EnumDisplaySettingsW(dev.c_str(), ENUM_CURRENT_SETTINGS, &cur)) {
        return int(cur.dmDisplayFrequency);
    }
#endif
    return 0;
}

int DisplayMode::pickRefreshRate(double fps) const
{
    if (!(fps > 10 && fps < 130)) {
        return 0;
    }
    QList<int> rates;
    for (const QVariant &v : refreshRates()) {
        rates.append(v.toInt());
    }
    // Windows noemt 23,976 Hz "23", 29,97 "29" en 59,94 "59"
    auto hzOf = [](int r) { return (r == 23 || r == 29 || r == 59 || r == 119) ? (r + 1) / 1.001 : double(r); };
    int best = 0;
    double bestScore = 1e9;
    for (int r : rates) {
        const double hz = hzOf(r);
        const double ratio = hz / fps;
        const double k = std::round(ratio);
        if (k < 1 || k > 5) {
            continue;
        }
        const double err = std::abs(hz - k * fps);
        if (err > 0.05 * k) {
            continue;
        }
        // Liefst een lage veelvoud (50 boven 25, 60 boven 30) en zo precies mogelijk
        const double score = err * 10 + (hz < 45 ? 1.0 : 0.0) + k * 0.1;
        if (score < bestScore) {
            bestScore = score;
            best = r;
        }
    }
    return best == currentRate() ? 0 : best;
}

bool DisplayMode::match(double fps)
{
    if (!enabled()) {
        return false;
    }
    const int rate = pickRefreshRate(fps);
    if (rate <= 0) {
        qInfo() << "DisplayMode: no change for" << fps << "fps (now" << currentRate() << "Hz)";
        return false;
    }
#ifdef Q_OS_WIN
    const QString device = screenDevice();
    const std::wstring dev = device.toStdWString();
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    if (!EnumDisplaySettingsW(dev.c_str(), ENUM_CURRENT_SETTINGS, &dm)) {
        return false;
    }
    dm.dmDisplayFrequency = DWORD(rate);
    dm.dmFields = DM_DISPLAYFREQUENCY | DM_PELSWIDTH | DM_PELSHEIGHT;
    const LONG res = ChangeDisplaySettingsExW(dev.c_str(), &dm, nullptr, CDS_FULLSCREEN, nullptr);
    qInfo() << "DisplayMode:" << fps << "fps ->" << rate << "Hz, result" << res;
    if (res == DISP_CHANGE_SUCCESSFUL) {
        const bool was = changed();
        m_device = device;
        if (!was) {
            Q_EMIT changedChanged();
        }
        return true;
    }
#endif
    return false;
}

void DisplayMode::restore()
{
    if (m_device.isEmpty()) {
        return;
    }
#ifdef Q_OS_WIN
    const std::wstring dev = m_device.toStdWString();
    const LONG res = ChangeDisplaySettingsExW(dev.c_str(), nullptr, nullptr, 0, nullptr);
    qInfo() << "DisplayMode: restored, result" << res;
#endif
    m_device.clear();
    Q_EMIT changedChanged();
}

double DisplayMode::probeFps(const QString &path)
{
    const QString ffmpeg = Components::ffmpegPath();
    if (ffmpeg.isEmpty() || path.isEmpty()) {
        return 0;
    }
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(ffmpeg, {QStringLiteral("-hide_banner"), QStringLiteral("-i"), path});
    if (!p.waitForFinished(4000)) {
        p.kill();
        p.waitForFinished(1000);
    }
    const QString out = QString::fromUtf8(p.readAll());
    static const QRegularExpression re(QStringLiteral("Video:.*?([0-9]+(?:\\.[0-9]+)?) fps"));
    const auto m = re.match(out);
    return m.hasMatch() ? m.captured(1).toDouble() : 0;
}

bool DisplayMode::scheduleWake(double epochSeconds)
{
#ifdef Q_OS_WIN
    if (!m_wakeTimer) {
        m_wakeTimer = CreateWaitableTimerW(nullptr, TRUE, nullptr);
    }
    if (!m_wakeTimer) {
        return false;
    }
    CancelWaitableTimer(m_wakeTimer);
    if (epochSeconds <= 0) {
        qInfo() << "Wake timer: off";
        return true;
    }
    // FILETIME: 100 ns sinds 1601 (UTC)
    LARGE_INTEGER due;
    due.QuadPart = qint64(epochSeconds) * 10000000LL + 116444736000000000LL;
    const bool ok = SetWaitableTimer(m_wakeTimer, &due, 0, nullptr, nullptr, TRUE);
    qInfo() << "Wake timer: set" << ok << "resume supported" << (GetLastError() != ERROR_NOT_SUPPORTED);
    return ok;
#else
    Q_UNUSED(epochSeconds);
    return false;
#endif
}

void DisplayMode::keepAwake(bool on)
{
#ifdef Q_OS_WIN
    SetThreadExecutionState(on ? (ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED) : ES_CONTINUOUS);
#else
    Q_UNUSED(on);
#endif
}
