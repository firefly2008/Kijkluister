// SPDX-License-Identifier: GPL-2.0-or-later
#include "subtitlefinder.h"

#include <QCryptographicHash>
#include <QDate>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStringDecoder>
#include <QTimer>
#include <QUrlQuery>
#include <QtEndian>

#include <algorithm>
#include <cmath>

#include <memory>

#include "apikeys.h"
#include "components.h"
#include "mpcplayer.h"

namespace {
SubtitleFinder *s_instance = nullptr;
constexpr int kTimeoutMs = 10000;      // zo lang wacht het afspelen hooguit
constexpr qint64 kLargest = 5 * 1024 * 1024;
constexpr int kRetryDays = 7;
}

struct SubtitleFinder::Job {
    QString video;
    QVariantMap info;                  // ingevuld bij een titel van de aanbieder: dan is er geen bestand
    QString name;                      // waarmee de uitgave wordt vergeleken
    std::function<void(const QString &)> done;
    QList<QPointer<QNetworkReply>> replies;
    bool finished = false;
};

SubtitleFinder::SubtitleFinder(const QString &dataDir, QObject *parent)
    : QObject(parent)
    , m_dataDir(dataDir)
    , m_settings(dataDir + QStringLiteral("/settings.ini"), QSettings::IniFormat)
{
    s_instance = this;
    QFile f(m_dataDir + QStringLiteral("/subtitles-missed.json"));
    if (f.open(QIODevice::ReadOnly)) {
        m_missed = QJsonDocument::fromJson(f.readAll()).object();
    }
}

SubtitleFinder *SubtitleFinder::instance()
{
    return s_instance;
}

bool SubtitleFinder::enabled() const
{
    return m_settings.value(QStringLiteral("playback/findSubtitles"), true).toBool();
}

void SubtitleFinder::setEnabled(bool on)
{
    m_settings.setValue(QStringLiteral("playback/findSubtitles"), on);
    m_settings.sync();
    Q_EMIT changed();
}

QUrl SubtitleFinder::apiUrl(const QString &path)
{
    // Alleen voor de zelftest een ander adres (scripts/testondertitels.py)
    const QString base = qEnvironmentVariable("BIGSCREEN_TEST_SUBTITLES", QStringLiteral("https://api.opensubtitles.com/api/v1"));
    return QUrl(base + path);
}

QByteArray SubtitleFinder::userAgent()
{
    return "Kijkluister v" KIJKLUISTER_VERSION;
}

QString SubtitleFinder::fileKey(const QString &video)
{
    // Geen pad in het bestand op schijf nodig: een korte code is genoeg
    return QString::fromLatin1(QCryptographicHash::hash((QDir::fromNativeSeparators(video).toLower() + QLatin1Char('|') + QString::number(QFileInfo(video).size())).toUtf8(),
                                                        QCryptographicHash::Sha1).toHex());
}

QString SubtitleFinder::stored(const QString &video) const
{
    const QString file = m_dataDir + QStringLiteral("/subtitles/") + fileKey(video) + QStringLiteral(".nl.srt");
    return QFile::exists(file) ? file : QString();
}

bool SubtitleFinder::wanted(const QString &video) const
{
    if (!enabled() || m_quotaUsed || ApiKeys::instance() == nullptr || ApiKeys::instance()->openSubtitlesKey().isEmpty()
        || !stored(video).isEmpty() || MpcPlayer::hasDutchSubtitle(video)) {
        return false;
    }
    const QDate missed = QDate::fromString(m_missed.value(fileKey(video)).toString(), Qt::ISODate);
    return !missed.isValid() || missed.daysTo(QDate::currentDate()) >= kRetryDays;
}

bool SubtitleFinder::hasDutch(const QString &out)
{
    static const QRegularExpression re(QStringLiteral(R"(Stream #\d+:\d+(\[0x[0-9a-f]+\])?\((dut|nld|nl)\): (Subtitle|Audio))"), QRegularExpression::CaseInsensitiveOption);
    return re.match(out).hasMatch();
}

// Controlegetal van OpenSubtitles: bestandsgrootte plus de eerste en laatste 64 kB als getallen van 64 bits
QString SubtitleFinder::movieHash(const QString &path)
{
    QFile f(path);
    constexpr qint64 kPart = 65536;
    if (f.size() < kPart * 2 || !f.open(QIODevice::ReadOnly)) {
        return {};
    }
    quint64 hash = quint64(f.size());
    for (const qint64 at : {qint64(0), f.size() - kPart}) {
        f.seek(at);
        const QByteArray part = f.read(kPart);
        if (part.size() != kPart) {
            return {};
        }
        for (qsizetype i = 0; i < kPart; i += 8) {
            hash += qFromLittleEndian<quint64>(part.constData() + i);
        }
    }
    return QStringLiteral("%1").arg(hash, 16, 16, QLatin1Char('0'));
}

// "De.Film.2019.1080p.mkv" en "Serie S02E05 Titel.mkv"
QVariantMap SubtitleFinder::parseName(const QString &fileName)
{
    QString name = QFileInfo(fileName).completeBaseName();
    name.replace(QRegularExpression(QStringLiteral("[._]+")), QStringLiteral(" "));
    QVariantMap info;
    static const QRegularExpression episode(QStringLiteral(R"(\bs(\d{1,2})[ -]*e(\d{1,3})|\b(\d{1,2})x(\d{2,3})\b)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression year(QStringLiteral(R"([\(\[ ]((?:19|20)\d{2})(?:[\)\] ]|$))"));
    if (const auto m = episode.match(name); m.hasMatch()) {
        info[QStringLiteral("season")] = (m.captured(1) + m.captured(3)).toInt();
        info[QStringLiteral("episode")] = (m.captured(2) + m.captured(4)).toInt();
        name.truncate(m.capturedStart());
    }
    // Het laatste jaartal: een jaartal vooraan hoort bij de titel ("2012", "Blade Runner 2049")
    QRegularExpressionMatch last;
    for (qsizetype at = 1; at < name.size();) {
        const QRegularExpressionMatch m = year.match(name, at);
        if (!m.hasMatch()) {
            break;
        }
        last = m;
        at = m.capturedEnd(1);
    }
    if (last.hasMatch()) {
        info[QStringLiteral("year")] = last.captured(1);
        name.truncate(last.capturedStart());
    }
    info[QStringLiteral("title")] = name.simplified().remove(QRegularExpression(QStringLiteral("[ -]+$")));
    return info;
}

QJsonObject SubtitleFinder::best(const QJsonArray &results, const QString &fileName)
{
    static const QRegularExpression split(QStringLiteral("[^a-z0-9]+"));
    const QStringList own = QFileInfo(fileName).completeBaseName().toLower().split(split, Qt::SkipEmptyParts);
    QJsonObject chosen;
    double bestScore = -1e9;
    for (const QJsonValue &v : results) {
        const QJsonObject a = v.toObject().value(QStringLiteral("attributes")).toObject();
        const QString language = a.value(QStringLiteral("language")).toString().toLower();
        if (a.value(QStringLiteral("files")).toArray().isEmpty() || (!language.isEmpty() && language != QLatin1String("nl"))
            || a.value(QStringLiteral("foreign_parts_only")).toBool()) {
            continue;
        }
        double score = a.value(QStringLiteral("moviehash_match")).toBool() ? 1000 : 0;   // precies dit bestand: loopt gelijk
        // Zelfde uitgave (bluray, web, groep): grote kans dat hij gelijk loopt
        const QStringList release = a.value(QStringLiteral("release")).toString().toLower().split(split, Qt::SkipEmptyParts);
        for (const QString &word : own) {
            score += release.contains(word) ? 10 : 0;
        }
        score += std::min(9.0, std::log10(1 + a.value(QStringLiteral("download_count")).toDouble()) * 2);
        score -= a.value(QStringLiteral("machine_translated")).toBool() || a.value(QStringLiteral("ai_translated")).toBool() ? 60 : 0;
        score -= a.value(QStringLiteral("hearing_impaired")).toBool() ? 5 : 0;
        if (score > bestScore) {
            bestScore = score;
            chosen = a;
        }
    }
    return chosen;
}

QNetworkReply *SubtitleFinder::send(const QUrl &url, const QByteArray &body)
{
    QNetworkRequest request(url);
    request.setTransferTimeout(kTimeoutMs);
    request.setRawHeader("User-Agent", userAgent());
    // De sleutel gaat alleen naar de dienst zelf, niet naar het downloadadres dat hij teruggeeft
    if (url.host() == apiUrl({}).host()) {
        request.setRawHeader("Api-Key", ApiKeys::instance()->openSubtitlesKey().toUtf8());
        request.setRawHeader("Accept", "application/json");
    }
    if (body.isEmpty()) {
        return m_network.get(request);
    }
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    return m_network.post(request, body);
}

void SubtitleFinder::find(const QString &video, std::function<void(const QString &)> done)
{
    auto job = std::make_shared<Job>();
    job->video = video;
    job->done = std::move(done);
    QTimer::singleShot(kTimeoutMs, this, [this, job] { finish(job, {}, false); });
    // Zit er in het bestand zelf al Nederlands? Dan niets ophalen
    const QString ffmpeg = Components::ffmpegPath();
    if (ffmpeg.isEmpty()) {
        search(job);
        return;
    }
    auto *p = new QProcess(this);
    p->setProcessChannelMode(QProcess::MergedChannels);
    connect(p, &QProcess::finished, this, [this, p, job] {
        p->deleteLater();
        if (hasDutch(QString::fromUtf8(p->readAll()))) {
            qInfo() << "Subtitles: file already has Dutch";
            finish(job, {}, true);
        } else {
            search(job);
        }
    });
    connect(p, &QProcess::errorOccurred, this, [this, p, job](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            p->deleteLater();
            search(job);
        }
    });
    QTimer::singleShot(4000, p, [p] { p->kill(); });
    p->start(ffmpeg, {QStringLiteral("-hide_banner"), QStringLiteral("-nostdin"), QStringLiteral("-i"), QDir::toNativeSeparators(video)});
}

bool SubtitleFinder::wantedOnline(const QString &key) const
{
    return !key.isEmpty() && wanted(onlineName(key));
}

void SubtitleFinder::findOnline(const QVariantMap &title)
{
    const QString key = title.value(QStringLiteral("key")).toString();
    if (key.isEmpty() || ApiKeys::instance() == nullptr || ApiKeys::instance()->openSubtitlesKey().isEmpty()) {
        Q_EMIT online(key, {});
        return;
    }
    auto job = std::make_shared<Job>();
    job->video = onlineName(key);
    job->info = title;
    // Titel van de aanbieder: "NL | De Film (2019) 1080p.WEB". Kwaliteit en uitgave helpen bij het kiezen
    job->name = title.value(QStringLiteral("name"), title.value(QStringLiteral("title"))).toString() + QStringLiteral(".x");
    job->done = [this, key](const QString &file) { Q_EMIT online(key, file); };
    QTimer::singleShot(2 * kTimeoutMs, this, [this, job] { finish(job, {}, false); });
    if (!m_identify) {
        search(job);
        return;
    }
    m_identify(title, [this, job](int tmdbId) {
        if (tmdbId > 0) {
            job->info[QStringLiteral("tmdbId")] = tmdbId;
        }
        search(job);
    });
}

QVariantList SubtitleFinder::cues(const QString &file)
{
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? parseCues(QString::fromUtf8(f.read(kLargest))) : QVariantList();
}

QVariantList SubtitleFinder::parseCues(const QString &source)
{
    static const QRegularExpression times(QStringLiteral(R"((\d{1,3}):(\d\d):(\d\d)[,.](\d{1,3})\s*-->\s*(\d{1,3}):(\d\d):(\d\d)[,.](\d{1,3}))"));
    static const QRegularExpression marks(QStringLiteral(R"(<[^>]{0,60}>|\{\\[^}]{0,60}\})"));
    const auto ms = [](const QRegularExpressionMatch &m, int at) {
        return ((m.captured(at).toLongLong() * 60 + m.captured(at + 1).toLongLong()) * 60 + m.captured(at + 2).toLongLong()) * 1000 + m.captured(at + 3).leftJustified(3, QLatin1Char('0')).toLongLong();
    };
    QList<QVariantMap> list;
    QString text = source;
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n")).replace(QLatin1Char('\r'), QLatin1Char('\n'));
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (qsizetype n = 0; n < lines.size(); ++n) {
        const QRegularExpressionMatch m = times.match(lines.at(n));
        if (!m.hasMatch()) {
            continue;
        }
        QStringList words;
        while (n + 1 < lines.size() && !lines.at(n + 1).trimmed().isEmpty() && !times.match(lines.at(n + 1)).hasMatch()) {
            words << QString(lines.at(++n)).remove(marks).trimmed();
        }
        // Loopt de volgende tijd meteen door zonder lege regel, dan is de laatste regel het volgnummer
        if (n + 1 < lines.size() && times.match(lines.at(n + 1)).hasMatch() && !words.isEmpty()) {
            words.removeLast();
        }
        const QString shown = words.join(QLatin1Char('\n')).trimmed();
        if (!shown.isEmpty() && ms(m, 5) > ms(m, 1)) {
            list.append({{QStringLiteral("from"), ms(m, 1)}, {QStringLiteral("to"), ms(m, 5)}, {QStringLiteral("text"), shown}});
        }
    }
    std::stable_sort(list.begin(), list.end(), [](const QVariantMap &a, const QVariantMap &b) { return a.value(QStringLiteral("from")).toLongLong() < b.value(QStringLiteral("from")).toLongLong(); });
    return QVariantList(list.begin(), list.end());
}

void SubtitleFinder::search(const std::shared_ptr<Job> &job)
{
    if (job->finished) {
        return;
    }
    QVariantMap info = !job->info.isEmpty() ? job->info : m_info ? m_info(job->video) : QVariantMap();
    if (info.value(QStringLiteral("title")).toString().isEmpty()) {
        info = parseName(job->video);
    }
    const int episode = info.value(QStringLiteral("episode")).toInt();
    const int tmdb = info.value(QStringLiteral("tmdbId")).toInt();
    // Op alfabet, zoals de dienst voorschrijft
    QMap<QString, QString> fields{{QStringLiteral("languages"), QStringLiteral("nl")}};
    if (const QString hash = job->info.isEmpty() ? movieHash(job->video) : QString(); !hash.isEmpty()) {
        fields[QStringLiteral("moviehash")] = hash;
    }
    if (episode > 0) {
        fields[QStringLiteral("episode_number")] = QString::number(episode);
        fields[QStringLiteral("season_number")] = info.value(QStringLiteral("season")).toString();
    }
    if (tmdb > 0) {
        fields[episode > 0 ? QStringLiteral("parent_tmdb_id") : QStringLiteral("tmdb_id")] = QString::number(tmdb);
    } else {
        fields[QStringLiteral("query")] = info.value(QStringLiteral("title")).toString().toLower();
        if (episode <= 0 && !info.value(QStringLiteral("year")).toString().isEmpty()) {
            fields[QStringLiteral("year")] = info.value(QStringLiteral("year")).toString();
        }
    }
    QUrlQuery query;
    for (auto it = fields.cbegin(); it != fields.cend(); ++it) {
        query.addQueryItem(it.key(), QString::fromLatin1(QUrl::toPercentEncoding(it.value())));
    }
    QUrl url = apiUrl(QStringLiteral("/subtitles"));
    url.setQuery(query);
    QNetworkReply *reply = send(url);
    job->replies << reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, job] {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (job->finished) {
            return;
        }
        if (status != 200) {
            qWarning() << "Subtitles: search failed, status" << status;
            if (status == 401 || status == 403) {
                Q_EMIT message(tr("OpenSubtitles weigert de sleutel. Controleer hem bij Instellingen → Diensten en sleutels."));
            }
            finish(job, {}, false);
            return;
        }
        const QJsonArray results = QJsonDocument::fromJson(reply->readAll()).object().value(QStringLiteral("data")).toArray();
        const QJsonObject pick = best(results, job->info.isEmpty() ? job->video : job->name);
        qInfo() << "Subtitles:" << results.size() << "results, hash match" << pick.value(QStringLiteral("moviehash_match")).toBool();
        if (pick.isEmpty()) {
            finish(job, {}, true);
            return;
        }
        download(job, pick.value(QStringLiteral("files")).toArray().first().toObject().value(QStringLiteral("file_id")).toInteger());
    });
}

void SubtitleFinder::download(const std::shared_ptr<Job> &job, qint64 fileId)
{
    QNetworkReply *reply = send(apiUrl(QStringLiteral("/download")), QJsonDocument(QJsonObject{{QStringLiteral("file_id"), fileId}}).toJson(QJsonDocument::Compact));
    job->replies << reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, job] {
        reply->deleteLater();
        if (job->finished) {
            return;
        }
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QUrl link(QJsonDocument::fromJson(reply->readAll()).object().value(QStringLiteral("link")).toString());
        const bool safe = link.scheme() == QLatin1String("https") || link.host() == QLatin1String("127.0.0.1");
        if (status != 200 || !safe) {
            qWarning() << "Subtitles: no download link, status" << status;
            if (status == 406) {   // aantal downloads per dag is op
                m_quotaUsed = true;
                QTimer::singleShot(12 * 3600 * 1000, this, [this] { m_quotaUsed = false; });
                Q_EMIT message(tr("Je hebt vandaag het aantal gratis ondertitels van OpenSubtitles gebruikt."));
            }
            finish(job, {}, false);
            return;
        }
        QNetworkReply *file = send(link);
        job->replies << file;
        connect(file, &QNetworkReply::finished, this, [this, file, job] {
            file->deleteLater();
            if (job->finished) {
                return;
            }
            const QByteArray data = file->error() == QNetworkReply::NoError ? file->read(kLargest) : QByteArray();
            finish(job, data.contains("-->") ? store(job->video, data) : QString(), false);
        });
    });
}

QString SubtitleFinder::store(const QString &video, const QByteArray &data) const
{
    // Altijd als UTF-8 met BOM: dan staan ë en é in elke speler goed
    QStringDecoder utf8(QStringDecoder::Utf8);
    QString text = utf8(data);
    if (utf8.hasError()) {
        text = QString::fromLatin1(data);
    }
    if (text.startsWith(QChar(0xFEFF))) {
        text.remove(0, 1);
    }
    const QByteArray out = "\xEF\xBB\xBF" + text.toUtf8();
    const QFileInfo info(video);
    QDir().mkpath(m_dataDir + QStringLiteral("/subtitles"));
    QStringList places{m_dataDir + QStringLiteral("/subtitles/") + fileKey(video) + QStringLiteral(".nl.srt")};
    if (!video.startsWith(QLatin1String("vod:"))) {
        places.prepend(info.absolutePath() + QLatin1Char('/') + info.completeBaseName() + QStringLiteral(".nl.srt"));
    }
    for (const QString &file : std::as_const(places)) {
        QSaveFile f(file);
        if (!QFile::exists(file) && f.open(QIODevice::WriteOnly) && f.write(out) == out.size() && f.commit()) {
            return file;
        }
    }
    qWarning() << "Subtitles: could not save";
    return {};
}

void SubtitleFinder::finish(const std::shared_ptr<Job> &job, const QString &file, bool remember)
{
    if (job->finished) {
        return;
    }
    job->finished = true;
    for (const QPointer<QNetworkReply> &r : std::as_const(job->replies)) {
        if (r && r->isRunning()) {
            r->abort();
        }
    }
    if (remember) {
        // Er is (nog) niets: een week lang niet bij elke start opnieuw vragen
        m_missed.insert(fileKey(job->video), QDate::currentDate().toString(Qt::ISODate));
        QSaveFile f(m_dataDir + QStringLiteral("/subtitles-missed.json"));
        if (f.open(QIODevice::WriteOnly)) {
            f.write(QJsonDocument(m_missed).toJson(QJsonDocument::Compact));
            f.commit();
        }
    }
    qInfo() << "Subtitles:" << (file.isEmpty() ? "none" : "saved");
    job->done(file);
}

void SubtitleFinder::selfTestFind(const QString &video)
{
    if (!wanted(video)) {
        Q_EMIT tested(QStringLiteral("not wanted"));
        return;
    }
    find(video, [this](const QString &file) { Q_EMIT tested(file); });
}

bool SubtitleFinder::selfTest() const
{
    const QVariantMap film = parseName(QStringLiteral("De.Film.van.2012.2019.1080p.BluRay.mkv"));
    const QVariantMap serie = parseName(QStringLiteral("Mooie Serie - S02E05 - Titel.mkv"));
    const bool okNames = film.value(QStringLiteral("year")).toString() == QLatin1String("2019") && serie.value(QStringLiteral("title")).toString() == QLatin1String("Mooie Serie")
                         && serie.value(QStringLiteral("season")).toInt() == 2 && serie.value(QStringLiteral("episode")).toInt() == 5;
    const auto entry = [](const char *release, bool hash, bool ai) {
        return QJsonObject{{QStringLiteral("attributes"), QJsonObject{{QStringLiteral("release"), QLatin1String(release)}, {QStringLiteral("language"), QStringLiteral("nl")},
            {QStringLiteral("moviehash_match"), hash}, {QStringLiteral("ai_translated"), ai}, {QStringLiteral("files"), QJsonArray{QJsonObject{{QStringLiteral("file_id"), 1}}}}}}};
    };
    const auto pick = [](const QJsonArray &list) { return best(list, QStringLiteral("Film.2020.1080p.WEB.mkv")).value(QStringLiteral("release")).toString(); };
    const bool okPick = pick({entry("Film.2020.BluRay", false, false), entry("Film.2020.1080p.WEB", false, false)}) == QLatin1String("Film.2020.1080p.WEB")
                        && pick({entry("Film.2020.1080p.WEB", false, false), entry("anders", true, false)}) == QLatin1String("anders")
                        && pick({entry("Film.2020.1080p.WEB", false, true), entry("Film", false, false)}) == QLatin1String("Film");
    const bool okDutch = hasDutch(QStringLiteral("  Stream #0:2(dut): Subtitle: subrip")) && !hasDutch(QStringLiteral("  Stream #0:1(eng): Audio: aac"));
    const QVariantList read = parseCues(QStringLiteral("1\r\n00:00:01,500 --> 00:00:03,000\r\n<i>Hallo</i>\r\n{\\an8}daar\r\n\r\n2\n00:01:00.000 --> 00:01:02,000\nTwee\n"));
    const bool okCues = read.size() == 2 && read.at(0).toMap().value(QStringLiteral("from")).toInt() == 1500 && read.at(0).toMap().value(QStringLiteral("text")) == QLatin1String("Hallo\ndaar")
                        && read.at(1).toMap().value(QStringLiteral("to")).toInt() == 62000;
    qInfo() << "Subtitle finder" << okNames << okPick << okDutch << okCues;
    return okNames && okPick && okDutch && okCues;
}
