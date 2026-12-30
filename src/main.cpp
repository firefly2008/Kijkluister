// Bigscreen Host -- Fase 0/1 proof-of-concept (Optie A uit het migratieplan)
//
// Vervangt op Windows de combinatie van: startplasma-wayland (sessiestart),
// KWin (fullscreen containment + screenshots), envmanager (sessie-instellingen)
// en de XDG-portal-input-injectie uit inputhandler/. Draait als EEN proces,
// geen D-Bus, geen compositor-aanroepen.
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include <QCommandLineParser>
#include <QFile>
#include <QMutex>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlError>
#include <QRegularExpression>
#include <QTextStream>
#include <QDateTime>
#include <QDir>
#include <QGuiApplication>
#include <QIcon>
#include <QLocale>
#include <QSettings>
#include <QTranslator>
#include <QQuickItem>
#include <QQuickView>
#include <QQuickWindow>
#include <QScreen>
#include <QStandardPaths>
#include <QtQml>

#include "appiconprovider.h"
#include "appmodel.h"
#include "gamepadnavigator.h"
#include "medialibrary.h"
#include "artframe.h"
#include "paths.h"
#include "apikeys.h"
#include "autobackup.h"
#include "watchsync.h"
#include "recorder.h"
#include "streamrelay.h"
#include "timeshift.h"
#include "displaymode.h"
#include "components.h"
#include "radiomodel.h"
#include "parental.h"
#include "weather.h"
#include "updater.h"
#include "cec.h"
#include "homebridge.h"
#include "systemtools.h"
#include "remoteserver.h"
#include "nowtvmodel.h"
#include "recordingsmodel.h"
#include "recommendmodel.h"
#include "downloads.h"
#include "streamproxy.h"
#include "livebuffer.h"
#include "showcase.h"
#include "streamsearch.h"
#include "youtubefree.h"
#include "vod.h"
#include "channeltest.h"
#include "watchlistmodel.h"
#include "teletext.h"
#include "nosteletext.h"
#include "devicestream.h"
#include "podcastmodel.h"
#include "musiclibrary.h"
#include "castreceiver.h"
#include "videosearch.h"
#include "photosearch.h"
#include "profiles.h"
#include "usagemodel.h"
#include "resumemodel.h"
#include "introskip.h"
#include "adskip.h"
#include "artcolor.h"
#include "loudness.h"
#include "playback.h"
#include "ratings.h"
#include "filmguide.h"
#include "subtitlefinder.h"
#include "tempo.h"
#include "mpcplayer.h"
#include "iptvmodel.h"

#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QNetworkReply>
#include <QThread>
#include <QTimer>
#include <QQmlNetworkAccessManagerFactory>

#ifdef Q_OS_WIN
#include <windows.h>
#include <string>
#endif

#include "inputsystem.h"
#ifdef BIGSCREEN_HAVE_WIN32_INPUT
#include "win32inputsystem.h"
#include "hidremote.h"
#else
#include "noopinputsystem.h"
#endif

namespace {

// Posters, achtergronden en castfoto's op schijf bewaren, zodat de bibliotheek
// ook zonder internet en zonder opnieuw downloaden snel laadt.
class CachingNetworkFactory : public QQmlNetworkAccessManagerFactory
{
public:
    explicit CachingNetworkFactory(const QString &dir)
        : m_dir(dir)
    {
    }
    // Afbeeldingen in QML krijgen een herkenbare User-Agent: sommige beeldbanken
    // (museum-IIIF-servers, Wikimedia) weigeren verzoeken zonder.
    class Manager : public QNetworkAccessManager
    {
    public:
        using QNetworkAccessManager::QNetworkAccessManager;
    protected:
        QNetworkReply *createRequest(Operation op, const QNetworkRequest &original, QIODevice *data) override
        {
            QNetworkRequest request(original);
            if (!request.hasRawHeader("User-Agent")) {
                request.setRawHeader("User-Agent",
                                     "Mozilla/5.0 (Windows NT 10.0; Win64; x64) Kijkluister/3.8 (+https://github.com/firefly2008/bigscreen-host-windows)");
            }
            return QNetworkAccessManager::createRequest(op, request, data);
        }
    };

    QNetworkAccessManager *create(QObject *parent) override
    {
        auto *manager = new Manager(parent);
        auto *cache = new QNetworkDiskCache(manager);
        cache->setCacheDirectory(m_dir);
        cache->setMaximumCacheSize(512LL * 1024 * 1024);
        manager->setCache(cache);
        return manager;
    }

private:
    QString m_dir;
};

} // namespace

QString appDataDir()
{
    static const QString dir = [] {
        QString base = qEnvironmentVariable("LOCALAPPDATA");
        if (base.isEmpty()) {
            base = QDir::tempPath();
        }
        base = QDir::fromNativeSeparators(base);
        const QString oldDir = base + QStringLiteral("/BigscreenHost");
        const QString newDir = base + QStringLiteral("/Kijkluister");
        // Oude map (tot en met 3.8.1) meenemen: instellingen, bibliotheek, zenders en cache
        if (QDir(oldDir).exists() && !QDir(newDir).exists()) {
            if (!QDir().rename(oldDir, newDir)) {
                return oldDir; // in gebruik of geen rechten: dan de oude map blijven gebruiken
            }
        }
        QDir().mkpath(newDir);
        return newDir;
    }();
    return dir;
}

namespace {

// De app is een GUI-programma zonder console: zonder logbestand verdwijnen alle
// foutmeldingen. Log staat in %LOCALAPPDATA%\\Kijkluister\\kijkluister.log
QString g_logPath;
QMutex g_logMutex;

// Inloggegevens nooit in het logbestand: wachtwoorden/sleutels in links (…?password=…) en
// Xtream-adressen met gebruiker en wachtwoord in het pad (http://server:8080[/live]/<gebruiker>/<wachtwoord>/<id>)
QString redactSecrets(QString text)
{
    static const QRegularExpression query(QStringLiteral(R"(\b(password|passwd|pwd|username|user|token|api_key|apikey|key|access_token|auth)=[^&\s"']+)"),
                                          QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression xtream(QStringLiteral(R"((https?://[^/\s"']+)/((?:live|movie|series|timeshift)/)?[^/\s"']+/[^/\s"']+/(\d+(?:\.\w+)?))"),
                                           QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression userinfo(QStringLiteral(R"(://[^/\s"'@]+:[^/\s"'@]+@)"));
    text.replace(query, QStringLiteral("\\1=***"));
    text.replace(xtream, QStringLiteral("\\1/\\2***/***/\\3"));
    text.replace(userinfo, QStringLiteral("://***:***@"));
    return text;
}

void logHandler(QtMsgType type, const QMessageLogContext &, const QString &msg)
{
    static const char *names[] = {"DEBUG", "WARN", "CRIT", "FATAL", "INFO"};
    const QString safe = redactSecrets(msg);
    QMutexLocker lock(&g_logMutex);
    QFile f(g_logPath);
    if (f.open(QIODevice::Append | QIODevice::Text)) {
        QTextStream(&f) << QDateTime::currentDateTime().toString(Qt::ISODate) << " [" << names[type] << "] " << safe << "\n";
    }
}

void showFatal(const QString &text)
{
    qCritical().noquote() << text;
#ifdef Q_OS_WIN
    const QString full = text + QStringLiteral("\n\nLog: ") + g_logPath;
    MessageBoxW(nullptr, reinterpret_cast<LPCWSTR>(full.utf16()), L"Mirasono", MB_OK | MB_ICONERROR);
#endif
}

std::unique_ptr<InputSystem> createInputSystem()
{
#ifdef BIGSCREEN_HAVE_WIN32_INPUT
    auto system = std::make_unique<Win32InputSystem>();
#else
    auto system = std::make_unique<NoopInputSystem>();
#endif
    if (!system->init()) {
        qWarning() << "Input system could not be initialized; input injection will be disabled.";
    }
    return system;
}

// Vervangt Global::takeScreenshot() (components/bigscreenplugin/global.cpp),
// dat op Linux org.kde.KWin.ScreenShot2 over D-Bus aanriep. Hier heeft het
// Host-proces zelf het venster in handen, dus is dat niet meer nodig.
[[maybe_unused]] void takeScreenshot(QQuickWindow *window)
{
    if (!window) {
        qWarning() << "Could not take screenshot: no window";
        return;
    }

    const QImage result = window->grabWindow();

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)
        + QStringLiteral("/Screenshots");
    QDir().mkpath(dir);

    const QString path = dir + QStringLiteral("/Screenshot_%1.png")
        .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_hhmmss")));

    if (!result.save(path)) {
        qWarning() << "Screenshot failed, could not save to" << path;
    } else {
        qInfo() << "Screenshot saved to" << path;
    }
}

} // namespace

#ifdef Q_OS_WIN
// 4.23: waakhond. Kijkluister start zichzelf als tweede proces en houdt dat in de gaten.
// Stopt het door een crash (uitzonderingscode 0xC..., of abort), dan start de waakhond het opnieuw,
// hooguit 3 keer binnen 10 minuten. Gewoon afsluiten (code 0), een startfout (1) of beeindigen
// door Taakbeheer/installer (0xFFFFFFFF) beeindigt ook de waakhond. Niet bij zelftests.
namespace {
constexpr wchar_t kWatchedEnv[] = L"KIJKLUISTER_WATCHED";
constexpr wchar_t kRestartsEnv[] = L"KIJKLUISTER_RESTARTS";
constexpr wchar_t kClosingEnv[] = L"KIJKLUISTER_CLOSING";   // naam van het sein "ik word gewoon afgesloten"

void watchdogLog(const std::wstring &line)
{
    wchar_t dir[MAX_PATH] = {};
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", dir, MAX_PATH)) {
        return;
    }
    const std::wstring path = std::wstring(dir) + L"\\Kijkluister\\watchdog.log";
    HANDLE f = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        return;
    }
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t stamp[64];
    swprintf(stamp, 64, L"%04d-%02d-%02d %02d:%02d:%02d ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    const QByteArray utf8 = QString::fromStdWString(std::wstring(stamp) + line + L"\r\n").toUtf8();
    DWORD written = 0;
    WriteFile(f, utf8.constData(), DWORD(utf8.size()), &written, nullptr);
    CloseHandle(f);
}

bool isCrashCode(DWORD code)
{
    return code == 3 /* abort() */ || (code >= 0xC0000000u && code != 0xFFFFFFFFu);
}

// -1 = geen waakhond (we zijn zelf het bewaakte proces of het mag niet), anders de afsluitcode
int runWatchdog()
{
    wchar_t buf[8] = {};
    if (GetEnvironmentVariableW(kWatchedEnv, buf, 8) > 0) {
        return -1;
    }
    if (GetEnvironmentVariableW(L"BIGSCREEN_SELFTEST", buf, 8) > 0 || GetEnvironmentVariableW(L"KIJKLUISTER_NO_WATCHDOG", buf, 8) > 0) {
        return -1;
    }
    SetEnvironmentVariableW(kWatchedEnv, L"1");
    // Sein van Kijkluister zelf: Alt+F4 of Afsluiten gekozen. Gaat er daarna bij het opruimen nog iets mis,
    // dan is dat geen storing waar een herstart bij hoort.
    const std::wstring closingName = L"Local\\KijkluisterClosing-" + std::to_wstring(GetCurrentProcessId());
    HANDLE closing = CreateEventW(nullptr, TRUE, FALSE, closingName.c_str());
    SetEnvironmentVariableW(kClosingEnv, closing ? closingName.c_str() : nullptr);
    int restarts = 0;
    ULONGLONG windowStart = GetTickCount64();
    for (;;) {
        const std::wstring count = std::to_wstring(restarts);
        SetEnvironmentVariableW(kRestartsEnv, restarts > 0 ? count.c_str() : nullptr);
        if (closing) {
            ResetEvent(closing);
        }
        std::wstring cmd = GetCommandLineW();
        STARTUPINFOW si = {};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi = {};
        if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
            watchdogLog(L"start mislukt, zonder waakhond verder");
            SetEnvironmentVariableW(kWatchedEnv, nullptr);
            SetEnvironmentVariableW(kClosingEnv, nullptr);
            return -1;   // dan maar zonder waakhond in dit proces
        }
        AllowSetForegroundWindow(pi.dwProcessId);
        const ULONGLONG started = GetTickCount64();
        WaitForSingleObject(pi.hProcess, INFINITE);
        DWORD code = 0;
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        wchar_t msg[128];
        if (closing && WaitForSingleObject(closing, 0) == WAIT_OBJECT_0) {
            swprintf(msg, 128, L"gewoon afgesloten (code 0x%08X)", unsigned(code));
            watchdogLog(msg);
            return 0;
        }
        if (!isCrashCode(code)) {
            return 0;
        }
        const ULONGLONG now = GetTickCount64();
        if (now - started > 10ull * 60 * 1000 || now - windowStart > 10ull * 60 * 1000) {
            restarts = 0;
            windowStart = now;
        }
        if (restarts >= 3) {
            swprintf(msg, 128, L"gestopt met code 0x%08X; te vaak achter elkaar, niet opnieuw gestart", unsigned(code));
            watchdogLog(msg);
            return int(code);
        }
        ++restarts;
        swprintf(msg, 128, L"gestopt met code 0x%08X na %llu s; opnieuw starten (%d)", unsigned(code), (now - started) / 1000, restarts);
        watchdogLog(msg);
        Sleep(1500);
    }
}
}
#endif

namespace {
// Alt+F4, Afsluiten en alles wat via quit() loopt: één weg naar buiten. Eerst het sein aan de waakhond, dan pas
// (vanuit de event loop, dus niet midden in een toets of klik) stoppen. Het venster blijft bestaan tot de
// QML-schermen zijn opgeruimd; sloot Windows het venster eerst, dan liep het opruimen vast (melding na Alt+F4).
class ClosingGuard : public QObject
{
public:
    using QObject::QObject;

    void leave()
    {
        if (m_leaving) {
            return;
        }
        m_leaving = true;
        qInfo() << "Closing normally";
#ifdef Q_OS_WIN
        const std::wstring name = qEnvironmentVariable("KIJKLUISTER_CLOSING").toStdWString();
        if (HANDLE closing = name.empty() ? nullptr : OpenEventW(EVENT_MODIFY_STATE, FALSE, name.c_str())) {
            SetEvent(closing);
            CloseHandle(closing);
        }
#endif
        QTimer::singleShot(0, qApp, [] { QCoreApplication::exit(0); });
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Close) {
            leave();
            event->ignore();
            return true;
        }
        return QObject::eventFilter(watched, event);
    }

private:
    bool m_leaving = false;
};
}

int main(int argc, char *argv[])
{
    // Test voor de workflow: klopt de handtekening van een installer? (exitcode 0 = ja)
    if (argc == 4 && qstrcmp(argv[1], "--verify-signature") == 0) {
        return Updater::verifyFile(QString::fromLocal8Bit(argv[2]), QString::fromLocal8Bit(argv[3])) ? 0 : 1;
    }
#ifdef Q_OS_WIN
    if (const int watchdogExit = runWatchdog(); watchdogExit >= 0) {
        return watchdogExit;
    }
    // Niet doorgeven: een herstart vanuit de app zelf (profiel wisselen) krijgt weer een eigen waakhond
    const int crashRestarts = qEnvironmentVariableIntValue("KIJKLUISTER_RESTARTS");
    const bool watched = qEnvironmentVariableIsSet("KIJKLUISTER_WATCHED");
    qunsetenv("KIJKLUISTER_WATCHED");
    qunsetenv("KIJKLUISTER_RESTARTS");
#else
    const int crashRestarts = 0;
    const bool watched = false;
#endif
    // Log zo vroeg mogelijk opzetten, nog voor QGuiApplication, zodat ook een
    // mislukte start van Qt zelf (platform-plugin, grafische backend) in het log komt.
    {
        const QString logDir = appDataDir();
        g_logPath = logDir + QStringLiteral("/kijkluister.log");
        // Vorig log bewaren (voor "Logbestand delen")
        QFile::remove(logDir + QStringLiteral("/kijkluister-vorige.log"));
        QFile::rename(g_logPath, logDir + QStringLiteral("/kijkluister-vorige.log"));
        QFile::remove(logDir + QStringLiteral("/bigscreen-host.log")); // oude naam
        qInstallMessageHandler(logHandler);
        qInfo() << "main() reached; Qt" << qVersion() << "data" << logDir << "watchdog" << watched << "restarts" << crashRestarts;
    }

    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);

    QGuiApplication app(argc, argv);
    // Sinds 4.35 heet de app Mirasono. De interne naam blijft Kijkluister: daar hangen de instellingen aan
    QGuiApplication::setApplicationName(QStringLiteral("Kijkluister"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Mirasono"));
    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/assets/mirasono-256.png")));
    QGuiApplication::setOrganizationName(QStringLiteral("KDE"));

    // Klaargezette automatische back-up terugzetten, voordat er iets uit de instellingen is gelezen
    if (AutoBackup::staged(appDataDir())) {
        QThread::msleep(1500);   // het vorige proces is dan klaar met opslaan
        AutoBackup::applyStaged(appDataDir());
    }

    // Taal: Nederlands (standaard) of Engels (Instellingen → Meer instellingen → Taal / Language)
    // (BIGSCREEN_LANGUAGE: voor de rooktest)
    const QString uiLanguage = qEnvironmentVariableIsSet("BIGSCREEN_LANGUAGE")
                                   ? qEnvironmentVariable("BIGSCREEN_LANGUAGE")
                                   : QSettings(appSettingsFile(), QSettings::IniFormat)
                                         .value(QStringLiteral("global/language"), QStringLiteral("nl")).toString();
    static QTranslator translator;
    if (uiLanguage == QLatin1String("en") && translator.load(QStringLiteral(":/i18n/kijkluister_en.qm"))) {
        QCoreApplication::installTranslator(&translator);
        qInfo() << "Translator loaded: en";
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedKingdom));
    } else {
        QLocale::setDefault(QLocale(QLocale::Dutch, QLocale::Netherlands));
    }

    qInfo() << "QGuiApplication created; platform" << QGuiApplication::platformName();

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Mirasono: tv, films, series, muziek en podcasts op een groot scherm"));
    parser.addHelpOption();
    QCommandLineOption screenOption(
        QStringList{QStringLiteral("screen")},
        QStringLiteral("Index van de monitor om fullscreen op te openen (bv. de HDMI-tv-uitgang)."),
        QStringLiteral("index"),
        QStringLiteral("-1"));
    parser.addOption(screenOption);
    // Gebruikt door "Starten met Windows" en het wisselen van profiel (zonder deze stopte Kijkluister met
    // "Unknown option" in 4.4.0)
    parser.addOption(QCommandLineOption(QStringLiteral("autostart"), QStringLiteral("Gestart door Windows bij het aanmelden.")));
    parser.addOption(QCommandLineOption(QStringLiteral("profile-chosen"), QStringLiteral("Profiel is al gekozen; niet opnieuw vragen.")));
    parser.process(app);

    // Gamepad-navigatie (SDL3) en de lijst met toepassingen voor de startpagina
    GamepadNavigator gamepad;
    AppModel appModel(AppModel::Apps);
    AppModel webVideo(AppModel::Web, QStringLiteral("video"));
    AppModel webMusic(AppModel::Web, QStringLiteral("muziek"));
    AppModel webPodcasts(AppModel::Web, QStringLiteral("podcasts"));
    AppModel webNews(AppModel::Web, QStringLiteral("nieuws"));
    MediaLibrary library(appDataDir());
    IptvModel iptv(appDataDir());
    ArtFrame frame(appDataDir());
    Recorder recorder(appDataDir());
    StreamRelay streamRelay;
    TimeShift timeShift(appDataDir());
    DisplayMode displayMode;
    TeletextSubtitles teletext;
    NosTeletext nosTeletext;
    qmlRegisterType<TeletextPage>("Kijkluister.Teletext", 1, 0, "TeletextPage");
    DeviceStream deviceStream(appDataDir());
    ApiKeys apiKeys(appDataDir());
    Components components(appDataDir());
    IntroSkip introSkip(appDataDir());   // voor MpcPlayer: die luistert ernaar
    Playback playback(appDataDir());
    AdSkip adSkip(appDataDir());
    adSkip.setFolder(recorder.folder());
    QObject::connect(&recorder, &Recorder::folderChanged, &adSkip, [&adSkip, &recorder] { adSkip.setFolder(recorder.folder()); });
    QObject::connect(&recorder, &Recorder::finished, &adSkip, [&adSkip](const QString &file, bool ok) {
        if (ok && qEnvironmentVariableIsEmpty("BIGSCREEN_SELFTEST")) {
            adSkip.scan(file);   // reclame alvast opzoeken
        }
    });
    SubtitleFinder subtitleFinder(appDataDir());
    subtitleFinder.setInfoSource([&library](const QString &video) { return library.infoFor(video); });
    StreamSearch streams(appDataDir(), &library, &apiKeys);
    FilmGuide filmGuide(appDataDir(), &iptv, &streams);
    subtitleFinder.setIdentify([&streams](const QVariantMap &title, const std::function<void(int)> &done) { streams.identify(title, done); });
    Vod vod(appDataDir(), &iptv);
    Downloads downloads(appDataDir(), &vod);
    StreamProxy streamProxy;
    LiveBuffer liveBuffer;
    ChannelTest channelTest(&iptv);
    Ratings ratings(appDataDir(), &library);
    iptv.setRatings(&ratings);
    Tempo tempo;
    qmlRegisterType<LoudnessMeter>("Kijkluister.Audio", 1, 0, "LoudnessMeter");
    MpcPlayer mpc(appDataDir());
    QObject::connect(&playback, &Playback::quietChanged, &mpc, &MpcPlayer::askQuiet);

    auto inputSystem = createInputSystem();
    Q_UNUSED(inputSystem); // in dit skeleton nog niet aan QML-signalen gekoppeld

    const int screenIndex = parser.value(screenOption).toInt();
    const auto screens = QGuiApplication::screens();
    QScreen *targetScreen = (screenIndex >= 0 && screenIndex < screens.size())
        ? screens.at(screenIndex)
        : QGuiApplication::primaryScreen();

    QQuickView view;
    view.setFlags(Qt::FramelessWindowHint); // StaysOnTop bewust uit tijdens de PoC-fase
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.setScreen(targetScreen);
    view.setGeometry(targetScreen->geometry());
    view.setColor(Qt::black);
    ClosingGuard closingGuard;
    view.installEventFilter(&closingGuard);
    QObject::connect(view.engine(), &QQmlEngine::quit, &closingGuard, &ClosingGuard::leave);
    view.engine()->addImageProvider(QStringLiteral("appicon"), new AppIconProvider);
    view.rootContext()->setContextProperty(QStringLiteral("appModel"), &appModel);
    view.rootContext()->setContextProperty(QStringLiteral("webVideo"), &webVideo);
    view.rootContext()->setContextProperty(QStringLiteral("webMusic"), &webMusic);
    view.rootContext()->setContextProperty(QStringLiteral("webPodcasts"), &webPodcasts);
    view.rootContext()->setContextProperty(QStringLiteral("webNews"), &webNews);
    view.rootContext()->setContextProperty(QStringLiteral("library"), &library);
    view.rootContext()->setContextProperty(QStringLiteral("iptv"), &iptv);
    view.rootContext()->setContextProperty(QStringLiteral("frame"), &frame);
    view.rootContext()->setContextProperty(QStringLiteral("recorder"), &recorder);
    view.rootContext()->setContextProperty(QStringLiteral("streamRelay"), &streamRelay);
    view.rootContext()->setContextProperty(QStringLiteral("timeShift"), &timeShift);
    view.rootContext()->setContextProperty(QStringLiteral("displayMode"), &displayMode);
    view.rootContext()->setContextProperty(QStringLiteral("teletext"), &teletext);
    view.rootContext()->setContextProperty(QStringLiteral("nosTeletext"), &nosTeletext);
    view.rootContext()->setContextProperty(QStringLiteral("deviceStream"), &deviceStream);
    view.rootContext()->setContextProperty(QStringLiteral("apiKeys"), &apiKeys);
    view.rootContext()->setContextProperty(QStringLiteral("mpc"), &mpc);
    view.rootContext()->setContextProperty(QStringLiteral("introSkip"), &introSkip);
    view.rootContext()->setContextProperty(QStringLiteral("components"), &components);
    view.rootContext()->setContextProperty(QStringLiteral("playback"), &playback);
    view.rootContext()->setContextProperty(QStringLiteral("adSkip"), &adSkip);
    view.rootContext()->setContextProperty(QStringLiteral("filmGuide"), &filmGuide);
    view.rootContext()->setContextProperty(QStringLiteral("subtitleFinder"), &subtitleFinder);
    view.rootContext()->setContextProperty(QStringLiteral("ratings"), &ratings);
    view.rootContext()->setContextProperty(QStringLiteral("streams"), &streams);
    YoutubeFree youtubeFree(appDataDir());
    view.rootContext()->setContextProperty(QStringLiteral("youtubeFree"), &youtubeFree);
    ArtColor artColor;
    view.rootContext()->setContextProperty(QStringLiteral("artColor"), &artColor);
    view.rootContext()->setContextProperty(QStringLiteral("vod"), &vod);
    Showcase showcase(appDataDir(), &vod, &streams);
    view.rootContext()->setContextProperty(QStringLiteral("showcase"), &showcase);
    view.rootContext()->setContextProperty(QStringLiteral("downloads"), &downloads);
    view.rootContext()->setContextProperty(QStringLiteral("streamProxy"), &streamProxy);
    view.rootContext()->setContextProperty(QStringLiteral("liveBuffer"), &liveBuffer);
    view.rootContext()->setContextProperty(QStringLiteral("channelTest"), &channelTest);
    view.rootContext()->setContextProperty(QStringLiteral("tempo"), &tempo);
    RadioModel radio(appDataDir());
    view.rootContext()->setContextProperty(QStringLiteral("radio"), &radio);
    ResumeModel resume(appDataDir(), &library, &vod);
    WatchSync watchSync(appDataDir(), &vod, &resume);
    view.rootContext()->setContextProperty(QStringLiteral("watchSync"), &watchSync);
    view.rootContext()->setContextProperty(QStringLiteral("resume"), &resume);
    Parental parental;
    view.rootContext()->setContextProperty(QStringLiteral("parental"), &parental);
    Weather weather;
    view.rootContext()->setContextProperty(QStringLiteral("weather"), &weather);
    Updater updater;
    view.rootContext()->setContextProperty(QStringLiteral("updater"), &updater);
    Cec cec;
    view.rootContext()->setContextProperty(QStringLiteral("cec"), &cec);
    QObject::connect(&cec, &Cec::button, &gamepad, &GamepadNavigator::handleButton);
    if (qEnvironmentVariable("BIGSCREEN_SELFTEST").isEmpty()) {
        QTimer::singleShot(4000, &weather, &Weather::refresh);
        updater.startAutomatic();
        QTimer::singleShot(2000, &cec, &Cec::start);
    }
    // MPC-HC en ffmpeg op de achtergrond ophalen of bijwerken (niet tijdens de tests)
    if (qEnvironmentVariable("BIGSCREEN_SELFTEST").isEmpty()) {
        QTimer::singleShot(20000, &components, &Components::startBackground);
    }
    // Na de film of serie terug naar Kijkluister
    QObject::connect(&mpc, &MpcPlayer::finished, &view, [&view] {
        view.raise();
        view.requestActivate();
    });
    view.engine()->setNetworkAccessManagerFactory(new CachingNetworkFactory(appDataDir() + QStringLiteral("/imagecache")));
    view.rootContext()->setContextProperty(QStringLiteral("gamepad"), &gamepad);
    // Alleen voor de geautomatiseerde test: opent bij het starten een menu
    view.rootContext()->setContextProperty(QStringLiteral("uiLanguage"), uiLanguage == QLatin1String("en") ? QStringLiteral("en") : QStringLiteral("nl"));
    view.rootContext()->setContextProperty(QStringLiteral("selfTest"), qEnvironmentVariable("BIGSCREEN_SELFTEST"));
    view.rootContext()->setContextProperty(QStringLiteral("crashRestarts"), crashRestarts);
    view.rootContext()->setContextProperty(QStringLiteral("selfTestM3u"), qEnvironmentVariable("BIGSCREEN_TEST_M3U"));
    view.rootContext()->setContextProperty(QStringLiteral("selfTestM3uLocal"), qEnvironmentVariable("BIGSCREEN_TEST_M3U_LOCAL"));
    view.rootContext()->setContextProperty(QStringLiteral("selfTestTv"), qEnvironmentVariable("BIGSCREEN_TEST_TV"));   // scripts/testtv.py
    view.rootContext()->setContextProperty(QStringLiteral("selfTestRecordDir"), qEnvironmentVariable("BIGSCREEN_TEST_RECORD_DIR"));
    view.rootContext()->setContextProperty(QStringLiteral("selfTestPodcastFeed"), qEnvironmentVariable("BIGSCREEN_TEST_PODCAST_FEED"));
    view.rootContext()->setContextProperty(QStringLiteral("selfTestIntro"), qEnvironmentVariable("BIGSCREEN_TEST_INTRO"));   // scripts/testafleveringen.py
    view.rootContext()->setContextProperty(QStringLiteral("selfTest426"), qEnvironmentVariable("BIGSCREEN_TEST_426"));   // scripts/test426.py
    // Gratis zenders klaarzetten (de tests gebruiken hun eigen lijst)
    const QString selfTestMode = qEnvironmentVariable("BIGSCREEN_SELFTEST");
    if (selfTestMode.isEmpty() || selfTestMode == QLatin1String("iptvfree")) {
        iptv.addFreeSourcesOnce();
    }
    Profiles profiles;
    view.rootContext()->setContextProperty(QStringLiteral("profiles"), &profiles);
    parental.setKids(profiles.kids());
    youtubeFree.setKids(profiles.kids());
    UsageModel usage;
    usage.addSource(QStringLiteral("media"), &appModel);
    usage.addSource(QStringLiteral("video"), &webVideo);
    usage.addSource(QStringLiteral("muziek"), &webMusic);
    usage.addSource(QStringLiteral("podcasts"), &webPodcasts);
    usage.addSource(QStringLiteral("nieuws"), &webNews);
    usage.addSource(QStringLiteral("radio"), &radio);
    view.rootContext()->setContextProperty(QStringLiteral("usage"), &usage);
    RemoteServer remote(appDataDir());
    remote.setTv(&iptv, &recorder, &parental, &deviceStream);
    view.rootContext()->setContextProperty(QStringLiteral("remote"), &remote);
    // Serie opnemen: elke gevonden uitzending inplannen (dubbele slaat de recorder over)
    QObject::connect(&iptv, &IptvModel::seriesEpisode, &recorder,
                     [&recorder](const QString &channel, const QString &url, const QString &title, qint64 start, qint64 stop) {
                         if (!recorder.isScheduled(url, start)) {
                             recorder.addToSchedule(channel, url, title, start, stop);
                         }
                     });
    NowTvModel nowTv(&iptv);
    view.rootContext()->setContextProperty(QStringLiteral("nowTv"), &nowTv);
    RecommendModel recommended(&iptv, &ratings, &vod);
    view.rootContext()->setContextProperty(QStringLiteral("recommended"), &recommended);
    WatchlistModel watchlist(appDataDir(), &iptv, &library);
    view.rootContext()->setContextProperty(QStringLiteral("watchlist"), &watchlist);
    RecordingsModel recordings(&recorder);
    view.rootContext()->setContextProperty(QStringLiteral("recordings"), &recordings);
    PodcastModel podcasts(appDataDir());
    view.rootContext()->setContextProperty(QStringLiteral("podcasts"), &podcasts);
    MusicLibrary music(appDataDir());
    view.rootContext()->setContextProperty(QStringLiteral("music"), &music);
    VideoSearch videoSearch(appDataDir());
    view.rootContext()->setContextProperty(QStringLiteral("videoSearch"), &videoSearch);
    CastReceiver castReceiver(appSettingsFile());
    view.rootContext()->setContextProperty(QStringLiteral("castReceiver"), &castReceiver);
    SystemTools systemTools;
    view.rootContext()->setContextProperty(QStringLiteral("systemTools"), &systemTools);
    PhotoSearch photos(appDataDir());
    view.rootContext()->setContextProperty(QStringLiteral("photos"), &photos);
    HomeBridge home(&view);
#ifdef BIGSCREEN_HAVE_WIN32_INPUT
    HidRemote hidRemote;   // Chromecast/Google TV-afstandsbediening: HID-menuknoppen
#endif
    view.rootContext()->setContextProperty(QStringLiteral("homeBridge"), &home);
    home.setEscMode(QSettings(appDataDir() + QStringLiteral("/settings.ini"), QSettings::IniFormat).value(QStringLiteral("global/escMode")).toString());
    home.setMouseEnabled(systemTools.globalSetting(QStringLiteral("mouseMode"), true).toBool());
    QObject::connect(&home, &HomeBridge::homeRequested, &gamepad, &GamepadNavigator::homeRequested);
    QObject::connect(&gamepad, &GamepadNavigator::guidePressed, &home, &HomeBridge::leave);
    QObject::connect(&cec, &Cec::homeRequested, &home, &HomeBridge::leave);
    QObject::connect(&mpc, &MpcPlayer::runningChanged, &home, [&mpc, &home] {
        if (mpc.running()) {
            home.externalLaunched();
        }
    });
    const auto showView = [&view] {
        view.showFullScreen();
        view.raise();
        view.requestActivate();
    };
    QObject::connect(&gamepad, &GamepadNavigator::homeRequested, &view, showView);
    QObject::connect(&home, &HomeBridge::returned, &view, showView);
    qInfo() << "Target screen" << targetScreen->name() << targetScreen->geometry();
    view.setSource(QUrl(QStringLiteral("qrc:/qt/qml/org/kde/plasma/bigscreen/host/Main.qml")));
#ifdef BIGSCREEN_HAVE_WIN32_INPUT
    QObject::connect(&hidRemote, &HidRemote::serviceKey, &view, [&view, &home](const QString &name) {
        qInfo() << "Remote: service key" << name;
        if (home.external()) {
            home.goHome();
        }
        if (QObject *root = view.rootObject()) {
            QMetaObject::invokeMethod(root, "launchByName", Q_ARG(QVariant, QVariant(name)));
        }
    });
    QObject::connect(&hidRemote, &HidRemote::voiceKey, &view, [&view, &home] {
        qInfo() << "Remote: voice key";
        if (home.external()) {
            home.goHome();
        }
        if (QObject *root = view.rootObject()) {
            QMetaObject::invokeMethod(root, "voiceSearch");
        }
    });
#endif

    if (view.status() != QQuickView::Ready) {
        QString details = QStringLiteral("Main.qml kon niet geladen worden.");
        const auto errors = view.errors();
        for (const QQmlError &e : errors) {
            details += QStringLiteral("\n") + e.toString();
        }
        showFatal(details);
        return 1;
    }

    view.showFullScreen();
    view.raise();
    view.requestActivate();
    qInfo() << "Window shown" << view.geometry() << "visible" << view.isVisible();
#ifdef Q_OS_WIN
    // Test van de waakhond (rooktest): eerste keer na 8 s "crashen" zonder Windows-foutmelding
    if (watched && crashRestarts == 0 && qEnvironmentVariableIsSet("KIJKLUISTER_TEST_CRASH")) {
        QTimer::singleShot(8000, [] {
            qInfo() << "Watchdog test: simulated crash";
            TerminateProcess(GetCurrentProcess(), 0xC0000005);
        });
    }
#endif
    QObject::connect(view.engine(), &QQmlEngine::warnings, &view, [](const QList<QQmlError> &warnings) {
        for (const QQmlError &w : warnings) {
            qWarning().noquote() << "QML:" << w.toString();
        }
    });

    QObject::connect(&view, &QQuickWindow::sceneGraphError, &view, [](QQuickWindow::SceneGraphError, const QString &message) {
        showFatal(QStringLiteral("Grafische fout (scene graph): ") + message);
    });

    // takeScreenshot(&view) wordt in de echte app getriggerd door een QML-signaal
    // of controllerknop (zie Global::takeScreenshot() in het migratieplan),
    // niet hier op een vast moment -- de functie staat hierboven als referentie.

    // Bij afsluiten eerst de QML-schermen opruimen, dan pas de onderdelen waar ze naar kijken
    // (anders ~100 meldingen "Cannot read property … of null" en kans op een vastloper)
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &view, [&view] { view.setSource(QUrl()); });
    const int code = app.exec();
    qInfo() << "Closed" << code;
    return code;
}
