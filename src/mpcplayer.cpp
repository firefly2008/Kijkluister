// SPDX-License-Identifier: GPL-2.0-or-later
#include "mpcplayer.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QTextStream>

#include <SDL3/SDL.h>

#include "adskip.h"
#include "appmodel.h" // mpcHcPath(): een eventueel zelf geïnstalleerde MPC-HC
#include "components.h"
#include "displaymode.h"
#include "introskip.h"
#include "playback.h"
#include "subtitlefinder.h"

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
MpcPlayer *s_instance = nullptr;

// Stuurkanaal van MPC-HC (MpcApi.h): WM_COPYDATA met een opdracht en tekst
constexpr unsigned long kApiConnect = 0x50000000;       // tekst: het venster van MPC-HC
constexpr unsigned long kApiNowPlaying = 0x50000003;    // titel|maker|omschrijving|bestand|duur
constexpr unsigned long kApiSubtitles = 0x50000004;     // namen met | ertussen, als laatste het gekozen nummer; -1 of -2: geen
constexpr unsigned long kApiAudio = 0x50000005;         // idem, geluidssporen
constexpr unsigned long kApiPosition = 0x50000007;      // seconden
constexpr unsigned long kApiGetPosition = 0xA0003004;
constexpr unsigned long kApiGetSubtitles = 0xA0003000;
constexpr unsigned long kApiGetAudio = 0xA0003001;
constexpr unsigned long kApiSetSubtitle = 0xA0002005;   // zet ondertitels ook aan als ze uit staan
constexpr unsigned long kApiSetPosition = 0xA0002000;
constexpr unsigned long kApiSetSpeed = 0xA0004008;       // 1.0 = gewoon

#ifdef Q_OS_WIN
LRESULT CALLBACK apiWindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_COPYDATA && s_instance) {
        const auto *data = reinterpret_cast<const COPYDATASTRUCT *>(lParam);
        QString text = QString::fromWCharArray(static_cast<const wchar_t *>(data->lpData), int(data->cbData / sizeof(wchar_t)));
        text.truncate(text.indexOf(QChar(0)) >= 0 ? text.indexOf(QChar(0)) : text.size());
        const quintptr sender = quintptr(wParam);
        const unsigned long command = DWORD(data->dwData);
        // Meteen teruggeven: MPC-HC wacht zolang wij hier bezig zijn
        QMetaObject::invokeMethod(s_instance, [sender, command, text] { s_instance->apiMessage(sender, command, text); }, Qt::QueuedConnection);
        return TRUE;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

HWND createApiWindow()
{
    WNDCLASSW wc = {};
    wc.lpfnWndProc = apiWindowProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"KijkluisterMpcApi";
    RegisterClassW(&wc);
    return CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
}
#endif

// Adres op internet (live tv, film van de aanbieder) in plaats van een bestand
bool isAddress(const QString &file)
{
    return file.contains(QLatin1String("://"));
}

// Zoek een ondertitelbestand bij een video. MPC-HC laadt gelijknamige subs in
// dezelfde map zelf al; dit vindt ook afwijkend genoemde bestanden en veelgebruikte
// submappen, met voorkeur voor Nederlands. Lege string = laat MPC-HC het zelf doen.
QString findSubtitle(const QString &videoPath, bool *dutch = nullptr)
{
    const QFileInfo vi(videoPath);
    const QString base = vi.completeBaseName(); // zonder extensie
    const QString dir = vi.absolutePath();
    static const QStringList subExt = {QStringLiteral("srt"), QStringLiteral("ass"),
                                       QStringLiteral("ssa"), QStringLiteral("sub"),
                                       QStringLiteral("vtt")};
    static const QStringList subDirs = {QString(), QStringLiteral("Subs"), QStringLiteral("Subtitles"),
                                        QStringLiteral("Ondertitels"), QStringLiteral("subs"),
                                        QStringLiteral("subtitles")};
    // Nederlandse en Engelse taalaanduidingen in de bestandsnaam
    static const QStringList nlTags = {QStringLiteral(".nl"), QStringLiteral(".nld"), QStringLiteral(".dut"),
                                       QStringLiteral("dutch"), QStringLiteral("nederlands"), QStringLiteral("nederlandse")};
    static const QStringList enTags = {QStringLiteral(".en"), QStringLiteral(".eng"),
                                       QStringLiteral("english"), QStringLiteral("engels")};

    QString best;
    int bestScore = -1;
    for (const QString &sd : subDirs) {
        const QString folder = sd.isEmpty() ? dir : dir + QLatin1Char('/') + sd;
        QDir d(folder);
        if (!d.exists()) {
            continue;
        }
        QStringList filters;
        for (const QString &e : subExt) {
            filters << (QStringLiteral("*.") + e);
        }
        const QFileInfoList subs = d.entryInfoList(filters, QDir::Files);
        for (const QFileInfo &si : subs) {
            const QString name = si.completeBaseName();
            const QString lower = si.fileName().toLower();
            // Moet bij deze video horen: zelfde basisnaam, of in een submap bij deze video
            const bool sameBase = name.compare(base, Qt::CaseInsensitive) == 0
                                  || name.startsWith(base + QLatin1Char('.'), Qt::CaseInsensitive);
            // Dezelfde map: alleen bij gelijke basisnaam. Submap: gelijke basisnaam,
            // of de enige ondertitel in die submap (dan hoort hij duidelijk bij deze video).
            const bool accept = sd.isEmpty() ? sameBase : (sameBase || subs.size() == 1);
            if (!accept) {
                continue;
            }
            int score = 0;
            for (const QString &t : nlTags) {
                if (lower.contains(t)) { score = 3; break; }
            }
            if (score == 0) {
                for (const QString &t : enTags) {
                    if (lower.contains(t)) { score = 2; break; }
                }
            }
            if (score == 0) {
                score = 1; // onbekende taal, maar wel passend
            }
            if (score > bestScore) {
                bestScore = score;
                best = si.absoluteFilePath();
            }
        }
    }
    if (dutch) {
        *dutch = bestScore == 3;
    }
    return best;
}

}

bool MpcPlayer::hasDutchSubtitle(const QString &video)
{
    bool dutch = false;
    findSubtitle(video, &dutch);
    return dutch;
}

MpcPlayer::MpcPlayer(const QString &dataDir, QObject *parent)
    : QObject(parent)
    , m_dataDir(dataDir)
    , m_portableDir(dataDir + QStringLiteral("/mpc-hc"))
{
    s_instance = this;
#ifdef Q_OS_WIN
    m_host = quintptr(createApiWindow());
#endif
    restoreHistory(m_portableDir);   // vorige keer niet netjes afgesloten
    m_position.setInterval(500);
    connect(&m_position, &QTimer::timeout, this, [this] { sendApi(kApiGetPosition); });
    if (IntroSkip *intro = IntroSkip::instance()) {
        connect(intro, &IntroSkip::seekRequested, this, &MpcPlayer::seek);
        connect(intro, &IntroSkip::changed, this, &MpcPlayer::updatePolling);
    }
    if (AdSkip *ads = AdSkip::instance()) {
        connect(ads, &AdSkip::seekRequested, this, &MpcPlayer::seek);
        connect(ads, &AdSkip::changed, this, &MpcPlayer::updatePolling);
    }
}

// Alleen naar de plek vragen als dat ergens voor nodig is
void MpcPlayer::updatePolling()
{
    const IntroSkip *intro = IntroSkip::instance();
    const AdSkip *ads = AdSkip::instance();
    const bool wanted = m_api && ((intro && intro->introEnd() > 0) || (ads && ads->playing()));
    if (wanted != m_position.isActive()) {
        wanted ? m_position.start() : m_position.stop();
    }
}

MpcPlayer::~MpcPlayer()
{
#ifdef Q_OS_WIN
    if (m_host) {
        DestroyWindow(HWND(m_host));
    }
#endif
    if (s_instance == this) {
        s_instance = nullptr;
    }
}

MpcPlayer *MpcPlayer::instance()
{
    return s_instance;
}

bool MpcPlayer::bundled() const
{
    return Components::instance() && !Components::instance()->executable(Components::MpcHc).isEmpty();
}

bool MpcPlayer::running() const
{
    return m_process && m_process->state() != QProcess::NotRunning;
}

// MPC-HC haalt Kijkluister zelf op (zie components.cpp) in %LOCALAPPDATA%\Kijkluister\mpc-hc.
// Daar staat ook mpc-hc64.ini: zolang die er is gebruikt MPC-HC geen register maar dit bestand.
void MpcPlayer::configure(const QString &dir)
{
    const QString ini = dir + QStringLiteral("/mpc-hc64.ini");
    if (QFileInfo::exists(ini)) {
        return; // eigen instellingen van de gebruiker niet overschrijven
    }
    // Nederlands, schermvullend, onthouden waar je was, geen updatevraag (Kijkluister houdt MPC-HC bij)
    // (namen uit MPC-HC SettingsDefines.h; alles in de sectie [Settings])
    QFile f(ini);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write("[Settings]\r\n"
                "InterfaceLanguage=1043\r\n"
                "LaunchFullScreen=1\r\n"
                "RememberFilePos=1\r\n"
                "UpdaterAutoCheck=0\r\n");
    }
}

QString MpcPlayer::executable()
{
    if (Components *c = Components::instance()) {
        const QString exe = c->executable(Components::MpcHc);
        if (!exe.isEmpty()) {
            configure(QFileInfo(exe).absolutePath());
            return exe;
        }
    }
    const QString installed = mpcHcPath();
    return QFileInfo::exists(installed) ? installed : QString();
}

// 4.30: privé kijken. MPC-HC houdt zelf bij wat je opent en waar je was, in zijn ini. Die leggen we vooraf apart en
// zetten we na het sluiten terug (en anders bij de volgende start van Kijkluister)
void MpcPlayer::keepHistory(const QString &dir)
{
    const QString ini = dir + QStringLiteral("/mpc-hc64.ini"), kept = dir + QStringLiteral("/mpc-hc64.prive");
    if (!QFileInfo::exists(kept) && QFileInfo::exists(ini) && !QFile::copy(ini, kept)) {
        qWarning() << "MPC-HC: could not set the history aside";
    }
}

void MpcPlayer::restoreHistory(const QString &dir)
{
    const QString ini = dir + QStringLiteral("/mpc-hc64.ini"), kept = dir + QStringLiteral("/mpc-hc64.prive");
    QFile from(kept);
    if (!from.open(QIODevice::ReadOnly)) {
        return;
    }
    QSaveFile to(ini);
    const QByteArray data = from.readAll();
    const bool ok = to.open(QIODevice::WriteOnly) && to.write(data) == data.size() && to.commit();
    from.close();
    if (ok) {
        QFile::remove(kept);
    }
    qInfo() << "MPC-HC: private viewing, history restored" << ok;
}

bool MpcPlayer::play(const QStringList &files, bool closeAtEnd, bool subtitlesChecked)
{
    if (files.isEmpty()) {
        return false;
    }
    const int request = ++m_request;
    const QString exe = executable();
    if (exe.isEmpty()) {
        // Nog niet aanwezig: ophalen en daarna meteen afspelen
        Components *c = Components::instance();
        if (!c) {
            return false;
        }
        qInfo() << "MPC-HC: not present yet, downloading first";
        c->ensure(Components::MpcHc, [this, files, closeAtEnd](bool ok) {
            if (ok) {
                play(files, closeAtEnd);
            }
        });
        return true;
    }
    // 4.26: nog geen Nederlandse ondertitels? Eerst even zoeken (hooguit tien seconden), dan afspelen
    SubtitleFinder *finder = SubtitleFinder::instance();
    const bool recording = AdSkip::instance() && AdSkip::instance()->isRecording(files.first());
    const bool online = isAddress(files.first());
    if (finder && !online && !subtitlesChecked && !recording && finder->wanted(files.first())) {
        Q_EMIT finder->message(tr("Nederlandse ondertitels zoeken…"));
        finder->find(files.first(), [this, finder, files, closeAtEnd, request](const QString &file) {
            if (request != m_request) {
                return;   // intussen iets anders gekozen
            }
            if (!file.isEmpty()) {
                Q_EMIT finder->message(tr("Nederlandse ondertitels gevonden"));
            }
            play(files, closeAtEnd, true);
        });
        return true;
    }
    if (running()) {
        // Nieuwe keuze: het lopende venster netjes sluiten, MPC-HC onthoudt de positie
        m_process->terminate();
        m_process->waitForFinished(3000);
    }
    QStringList args;
    for (const QString &f : files) {
        args << (isAddress(f) ? f : QDir::toNativeSeparators(f));   // een adres met \\ in plaats van / werkt niet
    }
    // Ondertitel erbij zoeken (submappen + taalvoorkeur nl); MPC-HC laadt
    // gelijknamige subs in dezelfde map anders zelf wel.
    if (!files.isEmpty() && !online) {
        bool dutch = false;
        QString sub = findSubtitle(files.first(), &dutch);
        if (const QString own = finder ? finder->stored(files.first()) : QString(); !dutch && !own.isEmpty()) {
            sub = own;   // eerder opgehaald, bij een map waarin niet geschreven mag worden
        }
        if (!sub.isEmpty()) {
            args << QStringLiteral("/sub") << QDir::toNativeSeparators(sub);
            qInfo() << "MPC-HC: subtitle" << QFileInfo(sub).fileName();
        }
    }
    // /new: altijd een eigen venster dat bij Kijkluister hoort; /fullscreen /play;
    // bij een film na afloop sluiten, bij een serie de volgende aflevering laten spelen
    args << QStringLiteral("/new") << QStringLiteral("/fullscreen") << QStringLiteral("/play");
    if (closeAtEnd) {
        args << QStringLiteral("/close");
    }
    if (const qint64 start = m_starts.value(QDir::toNativeSeparators(files.first()).toLower()); start > 0) {
        args << QStringLiteral("/start") << QString::number(start);
    }
    // 4.25: stuurkanaal, om te weten waar de aflevering is en de intro over te kunnen slaan
    if (m_host) {
        args << QStringLiteral("/slave") << QString::number(m_host);
    }
    m_api = 0;
    m_lastPosition = 0;
    m_speedFile.clear();
    m_trackFile.clear();
    m_tracks = Tracks::Idle;
    m_quietAsked = false;
    m_quietTrack = -1;
    // 4.26: gelijk volume en uiterlijk van ondertitels (alleen in onze eigen MPC-HC)
    if (Playback *playback = Playback::instance(); playback && bundled()) {
        playback->applyToMpc(QFileInfo(exe).absolutePath() + QStringLiteral("/mpc-hc64.ini"));
    }
    const QString history = bundled() ? QFileInfo(exe).absolutePath() : QString();
    if (!history.isEmpty() && Playback::isPrivate()) {
        keepHistory(history);
    }
    // 4.24: beeldfrequentie van het scherm laten passen bij de film (als dat aan staat)
    if (DisplayMode *dm = DisplayMode::instance(); dm && dm->enabled() && !online) {
        dm->match(DisplayMode::probeFps(files.first()));
    }
    delete m_process;
    m_process = new QProcess(this);
    connect(m_process, &QProcess::finished, this, [this, history](int code) {
        qInfo() << "MPC-HC: closed" << code;
        if (!history.isEmpty()) {
            restoreHistory(history);
        }
        m_api = 0;
        m_position.stop();
        if (IntroSkip *intro = IntroSkip::instance()) {
            intro->setFile({});
        }
        if (AdSkip *ads = AdSkip::instance()) {
            ads->setFile({});
        }
        if (DisplayMode *dm = DisplayMode::instance()) {
            dm->restore();
        }
        Q_EMIT runningChanged();
        Q_EMIT finished();
    });
    m_process->setProgram(exe);
    m_process->setArguments(args);
    m_process->start();
    if (!m_process->waitForStarted(5000)) {
        qWarning() << "MPC-HC: could not start" << exe << m_process->errorString();
        return false;
    }
    qInfo().noquote() << "MPC-HC: playing" << files.size() << "file(s), first" << (online ? QStringLiteral("(stream)") : files.first());
#ifdef Q_OS_WIN
    AllowSetForegroundWindow(DWORD(m_process->processId()));
#endif
    Q_EMIT runningChanged();
    if (!recording && !online) {
        prepareNext(files);
    }
    return true;
}

// Serie: de ondertitels van de volgende aflevering alvast klaarzetten; MPC-HC laadt ze dan vanzelf
void MpcPlayer::prepareNext(const QStringList &files)
{
    SubtitleFinder *finder = SubtitleFinder::instance();
    if (files.size() > 1 && finder && finder->wanted(files.at(1))) {
        finder->find(files.at(1), [](const QString &) {});
    }
}

bool MpcPlayer::inFront() const
{
#ifdef Q_OS_WIN
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return running() && pid == DWORD(m_process->processId());
#else
    return running();
#endif
}

void MpcPlayer::sendApi(unsigned long command, const QString &text)
{
#ifdef Q_OS_WIN
    if (!m_api) {
        return;
    }
    const std::wstring wide = text.toStdWString();
    COPYDATASTRUCT data = {};
    data.dwData = command;
    data.cbData = DWORD((wide.size() + 1) * sizeof(wchar_t));
    data.lpData = const_cast<wchar_t *>(wide.c_str());
    DWORD_PTR result = 0;
    SendMessageTimeoutW(HWND(m_api), WM_COPYDATA, WPARAM(m_host), LPARAM(&data), SMTO_ABORTIFHUNG, 300, &result);
#else
    Q_UNUSED(command) Q_UNUSED(text)
#endif
}

void MpcPlayer::apiMessage(quintptr window, unsigned long command, const QString &text)
{
    if (!running()) {
        return;
    }
    if (command == kApiConnect) {
#ifdef Q_OS_WIN
        // Alleen luisteren naar de MPC-HC die wij gestart hebben
        DWORD pid = 0;
        GetWindowThreadProcessId(HWND(window), &pid);
        if (pid != DWORD(m_process->processId())) {
            return;
        }
#endif
        m_api = window;
        updatePolling();
        qInfo() << "MPC-HC: connected";
        return;
    }
    if (!m_api || window != m_api) {
        return;
    }
    IntroSkip *intro = IntroSkip::instance();
    AdSkip *ads = AdSkip::instance();
    if (command == kApiNowPlaying) {
        // Streepjes in namen staan er als \| in; de bestandsnaam is het voorlaatste veld
        QString safe = text;
        const QStringList fields = safe.replace(QStringLiteral("\\|"), QStringLiteral("\x01")).split(QLatin1Char('|'));
        if (fields.size() >= 5) {
            QString file = fields.at(fields.size() - 2);
            file = QDir::fromNativeSeparators(file.replace(QChar(1), QLatin1Char('|')));
            if (file != m_trackFile) {
                m_trackFile = file;
                m_tracks = Tracks::Idle;
                m_quietTrack = -1;
                // Na de keuze van Nederlandse ondertitels (die mag hooguit vier seconden duren)
                QTimer::singleShot(4500, this, [this, file] {
                    if (file == m_trackFile && Playback::instance() && Playback::instance()->quiet()) {
                        askQuiet();
                    }
                });
                if (Playback::instance() && Playback::instance()->dutchSubtitles()) {
                    askTracks(file, 5);
                }
            }
            if (intro) {
                intro->setFile(file);
            }
            if (ads) {
                ads->setFile(ads->isRecording(file) ? file : QString());
                // Opname op de gekozen snelheid (even wachten: MPC-HC neemt dit pas aan als alles geladen is)
                // MPC-HC stuurt dit bericht na elke snelheidswissel opnieuw: één keer per bestand is genoeg
                const bool fresh = m_speedFile != file;
                m_speedFile = file;
                if (fresh && ads->playing() && Playback::instance() && Playback::instance()->recordingSpeed() != 1) {
                    QTimer::singleShot(800, this, [this] { setSpeed(Playback::instance()->recordingSpeed()); });
                }
            }
        }
    } else if (command == kApiSubtitles || command == kApiAudio) {
        QString safe = text;
        QStringList names = safe.replace(QStringLiteral("\\|"), QStringLiteral("\x01")).split(QLatin1Char('|'));
        const int active = names.takeLast().toInt();
        (command == kApiAudio ? m_audio : m_subtitles) = names;
        (command == kApiAudio ? m_activeAudio : m_activeSubtitle) = names.isEmpty() ? -1 : active;
        (command == kApiAudio ? m_hasAudio : m_hasSubtitles) = !names.isEmpty();
        takeTracks();
        if (command == kApiSubtitles) {
            takeQuiet();
        }
    } else if (command == kApiPosition) {
        bool ok = false;
        const double seconds = text.toDouble(&ok);
        if (ok) {
            m_lastPosition = seconds;
            if (intro) {
                intro->setPosition(seconds);
            }
            if (ads && ads->playing()) {
                ads->setPosition(seconds);
            }
        }
    }
}

// De sporen opvragen; even wachten en zo nodig nog eens, want MPC-HC kent ze pas als alles geladen is
void MpcPlayer::askTracks(const QString &file, int left)
{
    QTimer::singleShot(800, this, [this, file, left] {
        if (file != m_trackFile || !m_api || (m_tracks == Tracks::Idle && left < 5)) {
            return;   // ander bestand, of al klaar
        }
        if (left == 0) {
            m_tracks = Tracks::Idle;
            return;
        }
        if (left == 5) {
            m_tracks = Tracks::Asked;
        }
        m_hasAudio = m_hasSubtitles = false;
        sendApi(kApiGetAudio);
        sendApi(kApiGetSubtitles);
        askTracks(file, left - 1);
    });
}

void MpcPlayer::takeTracks()
{
    const Playback *playback = Playback::instance();
    if (m_tracks == Tracks::Idle || !m_hasAudio || !m_hasSubtitles || !playback) {
        return;
    }
    const int track = playback->dutchTrack(m_audio, m_activeAudio, m_subtitles, m_activeSubtitle);
    if (m_tracks == Tracks::Asked && track >= 0) {
        m_hasAudio = m_hasSubtitles = false;
        m_tracks = Tracks::Checking;   // bij de volgende vraag kijken of het gelukt is
        qInfo() << "MPC-HC: Dutch subtitles on, track" << track << "of" << m_subtitles.size();
        sendApi(kApiSetSubtitle, QString::number(track));
        return;
    }
    const QString now = m_subtitles.value(m_activeSubtitle);
    if (m_tracks == Tracks::Checking) {
        qInfo() << "MPC-HC: subtitles switched ok" << Playback::isDutchTrack(now) << now;
    } else {
        qInfo() << "MPC-HC: subtitles left as they are" << now << "audio" << m_audio.value(m_activeAudio);
    }
    m_tracks = Tracks::Idle;
}

// Het geluid ging uit of weer aan: vragen welke ondertitels er nu zijn, takeQuiet beslist
void MpcPlayer::askQuiet()
{
    if (!running() || !m_api) {
        return;
    }
    if (m_tracks != Tracks::Idle) {   // eerst de Nederlandse ondertitels kiezen
        QTimer::singleShot(1000, this, &MpcPlayer::askQuiet);
        return;
    }
    m_quietAsked = true;
    sendApi(kApiGetSubtitles);
}

void MpcPlayer::setSubtitle(int track)
{
    sendApi(kApiSetSubtitle, QString::number(track));
    QTimer::singleShot(800, this, [this] {   // navragen, voor het logboek
        m_quietCheck = true;
        sendApi(kApiGetSubtitles);
    });
}

void MpcPlayer::takeQuiet()
{
    const Playback *playback = Playback::instance();
    if (m_quietCheck) {
        m_quietCheck = false;
        qInfo() << "MPC-HC: subtitles now" << m_activeSubtitle << m_subtitles.value(m_activeSubtitle);
    }
    if (!m_quietAsked || !playback) {
        return;
    }
    m_quietAsked = false;
    if (playback->quiet()) {
        if (m_quietTrack >= 0) {
            return;
        }
        const int track = playback->muteTrack(m_subtitles, m_activeSubtitle);
        qInfo() << "MPC-HC: sound off, subtitle track" << track << "of" << m_subtitles.size() << "active" << m_activeSubtitle;
        if (track >= 0) {
            m_quietBefore = std::max(-1, m_activeSubtitle);
            m_quietTrack = track;
            setSubtitle(track);
        }
    } else if (m_quietTrack >= 0) {
        // Koos de kijker intussen zelf iets anders? Dan blijft dat zo
        const bool ours = m_activeSubtitle == m_quietTrack;
        qInfo() << "MPC-HC: sound on, subtitles back to" << m_quietBefore << ours;
        if (ours) {
            setSubtitle(m_quietBefore);
        }
        m_quietTrack = -1;
    }
}

void MpcPlayer::seek(double seconds)
{
    sendApi(kApiSetPosition, QString::number(seconds, 'f', 2));
}

void MpcPlayer::setSpeed(double speed)
{
    qInfo() << "MPC-HC: speed" << speed;
    sendApi(kApiSetSpeed, QString::number(speed, 'f', 2));   // MPC-HC toont de snelheid zelf even in beeld
}

void MpcPlayer::cycleSpeed()
{
    if (Playback *playback = Playback::instance()) {
        playback->setRecordingSpeed(playback->nextSpeed(playback->recordingSpeed()));
        setSpeed(playback->recordingSpeed());
    }
}

void MpcPlayer::sendVirtualKey(unsigned short vk, bool pressed, bool alt)
{
#ifdef Q_OS_WIN
    INPUT inputs[2] = {};
    int n = 0;
    if (alt && pressed) {
        inputs[n].type = INPUT_KEYBOARD;
        inputs[n].ki.wVk = VK_MENU;
        ++n;
    }
    inputs[n].type = INPUT_KEYBOARD;
    inputs[n].ki.wVk = vk;
    inputs[n].ki.dwFlags = pressed ? 0 : KEYEVENTF_KEYUP;
    ++n;
    SendInput(UINT(n), inputs, sizeof(INPUT));
    if (alt && !pressed) {
        INPUT up = {};
        up.type = INPUT_KEYBOARD;
        up.ki.wVk = VK_MENU;
        up.ki.dwFlags = KEYEVENTF_KEYUP;
        SendInput(1, &up, sizeof(INPUT));
    }
#else
    Q_UNUSED(vk) Q_UNUSED(pressed) Q_UNUSED(alt)
#endif
}

// Standaardtoetsen van MPC-HC: spatie pauze, ←/→ spoelen, ↑/↓ volume,
// PageUp/PageDown vorige/volgende in de lijst, Alt+X afsluiten
bool MpcPlayer::handleButton(int sdlButton, bool pressed)
{
#ifdef Q_OS_WIN
    if (!running()) {
        return false;
    }
    // Alleen als MPC-HC zelf voorop staat (anders bedient de controller iets anders)
    if (!inFront()) {
        return false;
    }
    // 4.25: staat de knop "Intro overslaan" er, dan is A die knop
    if (sdlButton == SDL_GAMEPAD_BUTTON_SOUTH) {
        IntroSkip *intro = IntroSkip::instance();
        AdSkip *ads = AdSkip::instance();
        if (pressed && ((intro && intro->showButton()) || (ads && ads->showButton()))) {
            m_introPressed = true;
            intro && intro->showButton() ? intro->skip() : ads->skip();
            return true;
        }
        if (!pressed && m_introPressed) {
            m_introPressed = false;
            return true;
        }
    }
    // 4.26: bij een opname is RB reclame overslaan (of een minuut vooruit) en ☰ de snelheid
    if (AdSkip *ads = AdSkip::instance(); ads && ads->playing()) {
        if (sdlButton == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER || sdlButton == SDL_GAMEPAD_BUTTON_START) {
            if (pressed) {
                sdlButton == SDL_GAMEPAD_BUTTON_START ? cycleSpeed() : ads->jump();
            }
            return true;
        }
    }
    switch (sdlButton) {
    case SDL_GAMEPAD_BUTTON_SOUTH: sendVirtualKey(VK_SPACE, pressed); return true;           // A: pauze/verder
    case SDL_GAMEPAD_BUTTON_EAST: sendVirtualKey('X', pressed, true); return true;           // B: stoppen
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: sendVirtualKey(VK_LEFT, pressed); return true;        // terugspoelen
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: sendVirtualKey(VK_RIGHT, pressed); return true;      // vooruitspoelen
    case SDL_GAMEPAD_BUTTON_DPAD_UP: sendVirtualKey(VK_UP, pressed); return true;            // harder
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: sendVirtualKey(VK_DOWN, pressed); return true;        // zachter
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: sendVirtualKey(VK_PRIOR, pressed); return true;   // vorige aflevering
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: sendVirtualKey(VK_NEXT, pressed); return true;   // volgende aflevering
    case SDL_GAMEPAD_BUTTON_NORTH: sendVirtualKey('S', pressed); return true;                // Y: ondertitels wisselen
    case SDL_GAMEPAD_BUTTON_WEST: sendVirtualKey('A', pressed); return true;                 // X: audiospoor wisselen
    default: return false;
    }
#else
    Q_UNUSED(sdlButton) Q_UNUSED(pressed)
    return false;
#endif
}

void MpcPlayer::stop()
{
    if (m_process && m_process->state() != QProcess::NotRunning) {
        qInfo() << "MPC-HC: stop (sleep timer)";
        m_process->terminate();   // WM_CLOSE: MPC-HC slaat de positie op
    }
}

bool MpcPlayer::selfTestSubtitles() const
{
    QTemporaryDir tmp;
    if (!tmp.isValid()) {
        return false;
    }
    const QString root = tmp.path();
    auto write = [](const QString &path) {
        QFile f(path);
        if (f.open(QIODevice::WriteOnly)) {
            f.write("1\n00:00:00,000 --> 00:00:01,000\nx\n");
        }
    };
    // 1) Zelfde map, meerdere talen: Nederlands moet winnen
    const QString film = root + QStringLiteral("/Film (2020).mkv");
    write(film);
    write(root + QStringLiteral("/Film (2020).en.srt"));
    write(root + QStringLiteral("/Film (2020).nl.srt"));
    const QString pick1 = findSubtitle(film);
    const bool ok1 = pick1.endsWith(QStringLiteral("Film (2020).nl.srt"));

    // 2) Submap met één ondertitel, afwijkende naam: moet toch gekozen worden
    const QString dir2 = root + QStringLiteral("/Serie");
    QDir().mkpath(dir2 + QStringLiteral("/Subs"));
    const QString ep = dir2 + QStringLiteral("/Aflevering.mkv");
    write(ep);
    write(dir2 + QStringLiteral("/Subs/anders.srt"));
    const QString pick2 = findSubtitle(ep);
    const bool ok2 = pick2.endsWith(QStringLiteral("anders.srt"));

    qInfo() << "Subtitle pick nl" << ok1 << "subdir" << ok2;
    return ok1 && ok2;
}
