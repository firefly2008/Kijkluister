// SPDX-License-Identifier: GPL-2.0-or-later
#include "videosearch.h"
#include "apikeys.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSaveFile>
#include <QUrlQuery>

#include <memory>

namespace {
constexpr qint64 kMostVideo = 300LL * 1024 * 1024;
constexpr qint64 kLikedVideo = 120LL * 1024 * 1024;   // liever een kleiner formaat dan lang wachten

QString testServer()
{
    return qEnvironmentVariable("BIGSCREEN_TEST_TV");   // scripts/testtv.py
}

bool fromPixabay(const QUrl &url)
{
    if (!testServer().isEmpty() && url.toString().startsWith(testServer())) {
        return true;
    }
    const QString host = url.host().toLower();
    return url.scheme() == QLatin1String("https") && (host == QLatin1String("pixabay.com") || host.endsWith(QLatin1String(".pixabay.com")));
}
}

VideoSearch::VideoSearch(const QString &dataDir, QObject *parent)
    : QObject(parent)
    , m_dataDir(dataDir)
{
}

QUrl VideoSearch::apiUrl(const QString &key, const QString &query)
{
    QUrl url(testServer().isEmpty() ? QStringLiteral("https://pixabay.com/api/videos/") : testServer() + QStringLiteral("/pixabay/"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("key"), QString::fromLatin1(QUrl::toPercentEncoding(key)));
    q.addQueryItem(QStringLiteral("q"), QString::fromLatin1(QUrl::toPercentEncoding(query.left(100))));
    q.addQueryItem(QStringLiteral("lang"), QStringLiteral("nl"));
    q.addQueryItem(QStringLiteral("video_type"), QStringLiteral("film"));
    q.addQueryItem(QStringLiteral("safesearch"), QStringLiteral("true"));
    q.addQueryItem(QStringLiteral("per_page"), QStringLiteral("40"));
    url.setQuery(q);
    return url;
}

QString VideoSearch::cacheFile(const QString &query) const
{
    return m_dataDir + QStringLiteral("/pixabay/") + QString::fromLatin1(QCryptographicHash::hash(query.toLower().toUtf8(), QCryptographicHash::Sha1).toHex().left(16)) + QStringLiteral(".json");
}

void VideoSearch::search(const QString &query)
{
    const QString q = query.simplified();
    const int generation = ++m_generation;
    const QString key = ApiKeys::instance() ? ApiKeys::instance()->pixabayKey() : QString();
    if (q.size() < 2 || key.isEmpty()) {
        m_results.clear();
        m_busy = false;
        Q_EMIT resultsChanged();
        return;
    }
    // Pixabay vraagt om antwoorden 24 uur te bewaren
    const QDir dir(m_dataDir + QStringLiteral("/pixabay"));
    for (const QFileInfo &old : dir.entryInfoList({QStringLiteral("*.json")}, QDir::Files)) {
        if (old.lastModified().secsTo(QDateTime::currentDateTime()) > 24 * 3600) {
            QFile::remove(old.absoluteFilePath());
        }
    }
    QFile kept(cacheFile(q));
    if (kept.open(QIODevice::ReadOnly)) {
        show(q, kept.readAll());
        return;
    }
    m_busy = true;
    Q_EMIT resultsChanged();
    QNetworkRequest request(apiUrl(key, q));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Kijkluister"));
    request.setTransferTimeout(15000);
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation, q] {
        reply->deleteLater();
        if (generation != m_generation) {
            return;   // er is intussen verder getypt
        }
        const QByteArray answer = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status != 200) {
            qInfo() << "Video search failed" << status;   // niet het adres: daar staat de sleutel in
            m_busy = false;
            m_results.clear();
            Q_EMIT resultsChanged();
            Q_EMIT failed(status == 400 || status == 401 || status == 403 ? tr("Pixabay weigert de sleutel. Kijk hem na bij Instellingen → Tv, opnames en sleutels.")
                          : status == 429                                 ? tr("Pixabay vraagt om even te wachten. Probeer het over een minuut opnieuw.")
                                                                          : tr("Pixabay is niet bereikbaar"));
            return;
        }
        QDir().mkpath(m_dataDir + QStringLiteral("/pixabay"));
        QSaveFile keep(cacheFile(q));
        if (keep.open(QIODevice::WriteOnly)) {
            keep.write(answer);
            keep.commit();
        }
        show(q, answer);
    });
}

void VideoSearch::show(const QString &query, const QByteArray &answer)
{
    m_busy = false;
    m_results.clear();
    const QJsonArray hits = QJsonDocument::fromJson(answer).object().value(QStringLiteral("hits")).toArray();
    for (const QJsonValue &v : hits) {
        const QJsonObject hit = v.toObject(), videos = hit.value(QStringLiteral("videos")).toObject();
        QJsonObject chosen;
        for (const char *size : {"medium", "small", "tiny"}) {
            const QJsonObject video = videos.value(QLatin1String(size)).toObject();
            if (!fromPixabay(QUrl(video.value(QStringLiteral("url")).toString()))) {
                continue;
            }
            chosen = video;
            if (video.value(QStringLiteral("size")).toDouble() <= kLikedVideo) {
                break;
            }
        }
        if (chosen.isEmpty()) {
            continue;
        }
        const QUrl thumb(chosen.value(QStringLiteral("thumbnail")).toString());
        const QString user = hit.value(QStringLiteral("user")).toString();
        const int seconds = hit.value(QStringLiteral("duration")).toInt();
        QString name = hit.value(QStringLiteral("tags")).toString().section(QLatin1Char(','), 0, 2).simplified();
        if (name.isEmpty()) {
            name = query;
        }
        name[0] = name.at(0).toUpper();
        m_results.append(QVariantMap{{QStringLiteral("name"), name},
                                     {QStringLiteral("detail"), tr("Video: %1 (Pixabay) · %2 s").arg(user).arg(seconds)},
                                     {QStringLiteral("thumb"), fromPixabay(thumb) ? thumb.toString() : QString()},
                                     {QStringLiteral("url"), chosen.value(QStringLiteral("url")).toString()},
                                     {QStringLiteral("credit"), tr("Video: %1 via Pixabay").arg(user)},
                                     {QStringLiteral("id"), QString::number(qint64(hit.value(QStringLiteral("id")).toDouble()))}});
    }
    qInfo() << "Video search" << query << m_results.size() << "Pixabay";
    Q_EMIT resultsChanged();
}

void VideoSearch::download(int index)
{
    if (index < 0 || index >= m_results.size()) {
        return;
    }
    if (m_download) {
        m_download->disconnect(this);
        m_download->abort();
        m_download->deleteLater();
    }
    const QVariantMap r = m_results.at(index).toMap();
    const QString dir = m_dataDir + QStringLiteral("/backgrounds"), name = QStringLiteral("pixabay-") + r.value(QStringLiteral("id")).toString() + QStringLiteral(".mp4");
    const QString credit = r.value(QStringLiteral("credit")).toString();
    QDir().mkpath(dir);
    const auto done = [this, dir, name, credit] {
        for (const QString &old : QDir(dir).entryList({QStringLiteral("pixabay-*.mp4")}, QDir::Files)) {
            if (old != name) {
                QFile::remove(dir + QLatin1Char('/') + old);   // speelt hij nog, dan de volgende keer
            }
        }
        Q_EMIT downloaded(QUrl::fromLocalFile(dir + QLatin1Char('/') + name), credit);
    };
    if (QFileInfo::exists(dir + QLatin1Char('/') + name)) {
        done();
        return;
    }
    auto file = std::make_shared<QSaveFile>(dir + QLatin1Char('/') + name);
    if (!file->open(QIODevice::WriteOnly)) {
        Q_EMIT failed(tr("De video kon niet worden opgeslagen"));
        return;
    }
    QNetworkRequest request(QUrl(r.value(QStringLiteral("url")).toString()));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Kijkluister"));
    request.setTransferTimeout(30000);
    QNetworkReply *reply = m_network.get(request);
    m_download = reply;
    connect(reply, &QNetworkReply::readyRead, this, [reply, file] {
        if (file->write(reply->readAll()) < 0 || file->pos() > kMostVideo) {
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 got, qint64 total) {
        if (total > 0) {
            Q_EMIT progress(int(got * 100 / total));
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, file, done] {
        reply->deleteLater();
        const bool ok = reply->error() == QNetworkReply::NoError && file->write(reply->readAll()) >= 0 && file->pos() > 10000 && file->commit();
        qInfo() << "Video download" << ok << reply->error();
        if (ok) {
            done();
        } else {
            Q_EMIT failed(tr("De video kon niet worden opgehaald"));
        }
    });
}
