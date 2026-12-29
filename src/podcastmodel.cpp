// SPDX-License-Identifier: GPL-2.0-or-later
#include "podcastmodel.h"
#include "playback.h"

#include "paths.h"

#include <QDateTime>
#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSettings>
#include <QUrlQuery>
#include <QXmlStreamReader>

namespace {
const char *kFeedsKey = "podcasts/feeds";
const char *kPositionsKey = "podcasts/positions";
const int kMaxEpisodes = 60;
const int kMaxPositions = 300;

QNetworkRequest request(const QUrl &url)
{
    QNetworkRequest r(url);
    r.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Kijkluister"));
    r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    r.setTransferTimeout(20000);
    return r;
}

// HTML uit beschrijvingen halen (QML toont het toch als platte tekst)
QString plain(QString s)
{
    static const QRegularExpression tags(QStringLiteral("<[^>]*>"));
    static const QRegularExpression spaces(QStringLiteral("\\s+"));
    s.remove(tags);
    s.replace(QStringLiteral("&nbsp;"), QStringLiteral(" ")).replace(QStringLiteral("&amp;"), QStringLiteral("&"))
        .replace(QStringLiteral("&lt;"), QStringLiteral("<")).replace(QStringLiteral("&gt;"), QStringLiteral(">"))
        .replace(QStringLiteral("&quot;"), QStringLiteral("\"")).replace(QStringLiteral("&#39;"), QStringLiteral("'"));
    return s.replace(spaces, QStringLiteral(" ")).trimmed().left(600);
}

// itunes:duration: "3600", "59:12" of "1:02:03" -> seconden
int durationSeconds(const QString &text)
{
    const QStringList parts = text.trimmed().split(QLatin1Char(':'));
    int total = 0;
    for (const QString &p : parts) {
        total = total * 60 + p.toInt();
    }
    return total;
}
}

PodcastModel::PodcastModel(const QString &dataDir, QObject *parent)
    : QAbstractListModel(parent)
{
    Q_UNUSED(dataDir);
    QSettings settings(appSettingsFile(), QSettings::IniFormat);
    const QJsonArray feeds = QJsonDocument::fromJson(settings.value(QLatin1String(kFeedsKey)).toByteArray()).array();
    for (const QJsonValue &v : feeds) {
        const QJsonObject o = v.toObject();
        const QUrl url(o.value(QStringLiteral("url")).toString());
        if (allowedUrl(url)) {
            m_feeds.append(Feed{url.toString(), o.value(QStringLiteral("title")).toString(), o.value(QStringLiteral("image")).toString(),
                                o.value(QStringLiteral("author")).toString()});
        }
    }
    const QJsonObject pos = QJsonDocument::fromJson(settings.value(QLatin1String(kPositionsKey)).toByteArray()).object();
    for (auto it = pos.begin(); it != pos.end(); ++it) {
        const QJsonArray a = it.value().toArray();
        m_positions.insert(it.key(), {qint64(a.at(0).toDouble()), a.at(1).toBool()});
    }
}

bool PodcastModel::allowedUrl(const QUrl &url) const
{
    // Alleen internet; lokale bestanden alleen in de zelftest
    const QString scheme = url.scheme().toLower();
    return url.isValid() && (scheme == QLatin1String("https") || scheme == QLatin1String("http")
                             || (scheme == QLatin1String("file") && !qEnvironmentVariableIsEmpty("BIGSCREEN_SELFTEST")));
}

void PodcastModel::save() const
{
    QJsonArray feeds;
    for (const Feed &f : m_feeds) {
        feeds.append(QJsonObject{{QStringLiteral("url"), f.url}, {QStringLiteral("title"), f.title},
                                 {QStringLiteral("image"), f.image}, {QStringLiteral("author"), f.author}});
    }
    QSettings settings(appSettingsFile(), QSettings::IniFormat);
    settings.setValue(QLatin1String(kFeedsKey), QJsonDocument(feeds).toJson(QJsonDocument::Compact));
}

int PodcastModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant PodcastModel::data(const QModelIndex &index, int role) const
{
    const int row = index.row();
    switch (role) {
    case NameRole: return nameAt(row);
    case IconRole: return iconAt(row);
    case AccentRole: return accentAt(row);
    case PathRole: return pathAt(row);
    }
    return {};
}

QHash<int, QByteArray> PodcastModel::roleNames() const
{
    return {{NameRole, "name"}, {IconRole, "iconSource"}, {AccentRole, "accent"}, {PathRole, "path"}};
}

QString PodcastModel::nameAt(int row) const
{
    if (isAddTile(row)) {
        return tr("Podcast toevoegen");
    }
    return row >= 0 && row < m_feeds.size() ? m_feeds.at(row).title : QString();
}

QString PodcastModel::iconAt(int row) const
{
    if (isAddTile(row)) {
        return QStringLiteral("glyph:") + QChar(0xE710);   // plus
    }
    if (row < 0 || row >= m_feeds.size()) {
        return {};
    }
    const QString image = m_feeds.at(row).image;
    return image.isEmpty() ? QStringLiteral("glyph:") + QChar(0xE720) : image;   // microfoon
}

QString PodcastModel::pathAt(int row) const
{
    return isAddTile(row) ? QStringLiteral("podcast:add") : QStringLiteral("podcast:") + feedUrlAt(row);
}

QString PodcastModel::feedUrlAt(int row) const
{
    return row >= 0 && row < m_feeds.size() ? m_feeds.at(row).url : QString();
}

QString PodcastModel::subtitleAt(int row) const
{
    if (isAddTile(row)) {
        return tr("Zoeken of RSS-adres");
    }
    return row >= 0 && row < m_feeds.size() ? m_feeds.at(row).author : QString();
}

void PodcastModel::move(int from, int to)
{
    if (from == to || from < 0 || to < 0 || from >= m_feeds.size() || to >= m_feeds.size()) {
        return;
    }
    beginMoveRows({}, from, from, {}, to > from ? to + 1 : to);
    m_feeds.move(from, to);
    endMoveRows();
    save();
    ++m_revision;
    Q_EMIT revisionChanged();
}

bool PodcastModel::launch(int row)
{
    if (isAddTile(row)) {
        Q_EMIT addRequested();
        return true;
    }
    if (row < 0 || row >= m_feeds.size()) {
        return false;
    }
    Q_EMIT openRequested(row);
    return true;
}

void PodcastModel::search(const QString &query)
{
    const QString q = query.trimmed();
    if (q.isEmpty()) {
        return;
    }
    // Zelf een adres getypt of geplakt: meteen als resultaat
    if (q.startsWith(QLatin1String("http://")) || q.startsWith(QLatin1String("https://"))) {
        m_results = {QVariantMap{{QStringLiteral("title"), q}, {QStringLiteral("author"), tr("RSS-adres")},
                                 {QStringLiteral("feedUrl"), q}, {QStringLiteral("image"), QString()}}};
        Q_EMIT resultsChanged();
        return;
    }
    QUrl url(QStringLiteral("https://itunes.apple.com/search"));
    QUrlQuery query2;
    query2.addQueryItem(QStringLiteral("media"), QStringLiteral("podcast"));
    query2.addQueryItem(QStringLiteral("country"), QStringLiteral("NL"));
    query2.addQueryItem(QStringLiteral("limit"), QStringLiteral("25"));
    query2.addQueryItem(QStringLiteral("term"), q);
    url.setQuery(query2);
    m_searching = true;
    Q_EMIT resultsChanged();
    QNetworkReply *reply = m_network.get(request(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_searching = false;
        m_results.clear();
        const QJsonArray items = QJsonDocument::fromJson(reply->readAll()).object().value(QStringLiteral("results")).toArray();
        for (const QJsonValue &v : items) {
            const QJsonObject o = v.toObject();
            const QString feed = o.value(QStringLiteral("feedUrl")).toString();
            if (!allowedUrl(QUrl(feed))) {
                continue;
            }
            m_results.append(QVariantMap{
                {QStringLiteral("title"), o.value(QStringLiteral("collectionName")).toString()},
                {QStringLiteral("author"), o.value(QStringLiteral("artistName")).toString()},
                {QStringLiteral("feedUrl"), feed},
                {QStringLiteral("image"), o.value(QStringLiteral("artworkUrl600")).toString()},
            });
        }
        qInfo() << "Podcast search results" << m_results.size() << (reply->error() != QNetworkReply::NoError ? reply->errorString() : QString());
        Q_EMIT resultsChanged();
    });
}

bool PodcastModel::addResult(int index)
{
    if (index < 0 || index >= m_results.size()) {
        return false;
    }
    const QVariantMap r = m_results.at(index).toMap();
    return addFeed(r.value(QStringLiteral("feedUrl")).toString(), r.value(QStringLiteral("title")).toString(),
                   r.value(QStringLiteral("image")).toString());
}

bool PodcastModel::addFeed(const QString &url, const QString &title, const QString &image)
{
    const QUrl u(url.trimmed());
    if (!allowedUrl(u)) {
        return false;
    }
    for (const Feed &f : std::as_const(m_feeds)) {
        if (f.url == u.toString()) {
            return true;
        }
    }
    const int row = int(m_feeds.size());
    beginInsertRows({}, row, row);
    m_feeds.append(Feed{u.toString(), title.isEmpty() ? u.host() : title, image, QString()});
    endInsertRows();
    save();
    ++m_revision;
    Q_EMIT countChanged();
    Q_EMIT revisionChanged();
    qInfo() << "Podcast added" << m_feeds.last().title;
    // Titel, plaatje en maker uit de feed halen (zonder dat er afleveringen getoond worden)
    QNetworkReply *reply = m_network.get(request(u));
    connect(reply, &QNetworkReply::finished, this, [this, reply, feedUrl = u.toString()] {
        reply->deleteLater();
        const QByteArray xml = reply->readAll();
        for (int i = 0; i < m_feeds.size(); ++i) {
            if (m_feeds.at(i).url == feedUrl) {
                parseFeed(i, xml);   // alleen titel, plaatje en maker gebruiken
                break;
            }
        }
    });
    return true;
}

void PodcastModel::remove(int row)
{
    if (row < 0 || row >= m_feeds.size()) {
        return;
    }
    beginRemoveRows({}, row, row);
    m_feeds.removeAt(row);
    endRemoveRows();
    save();
    ++m_revision;
    Q_EMIT countChanged();
    Q_EMIT revisionChanged();
}

void PodcastModel::loadEpisodes(int row)
{
    if (row < 0 || row >= m_feeds.size()) {
        return;
    }
    const int requestId = ++m_episodesRequest;
    m_loading = true;
    m_error.clear();
    m_episodes.clear();
    Q_EMIT episodesChanged();
    QNetworkReply *reply = m_network.get(request(QUrl(m_feeds.at(row).url)));
    connect(reply, &QNetworkReply::finished, this, [this, reply, row, requestId] {
        reply->deleteLater();
        if (requestId != m_episodesRequest) {
            return;   // ondertussen een andere podcast gekozen
        }
        m_loading = false;
        if (reply->error() != QNetworkReply::NoError) {
            m_error = tr("Deze podcast is nu niet te laden.");
            qWarning() << "Podcast feed error" << reply->errorString();
            Q_EMIT episodesChanged();
            return;
        }
        m_episodes = parseFeed(row, reply->readAll());
        qInfo() << "Podcast episodes" << m_episodes.size();
        Q_EMIT episodesChanged();
    });
}

QVariantList PodcastModel::parseFeed(int row, const QByteArray &xml)
{
    QXmlStreamReader r(xml);
    QVariantList episodes;
    QString channelTitle, channelImage, channelAuthor;
    QVariantMap item;
    bool inItem = false;
    while (!r.atEnd() && episodes.size() < kMaxEpisodes) {
        r.readNext();
        if (r.isStartElement()) {
            const QString name = r.qualifiedName().toString();
            if (name == QLatin1String("item")) {
                inItem = true;
                item.clear();
            } else if (name == QLatin1String("enclosure") && inItem) {
                item[QStringLiteral("url")] = r.attributes().value(QStringLiteral("url")).toString();
            } else if (name == QLatin1String("itunes:image")) {
                const QString href = r.attributes().value(QStringLiteral("href")).toString();
                if (inItem) {
                    item[QStringLiteral("image")] = href;
                } else if (channelImage.isEmpty()) {
                    channelImage = href;
                }
            } else if (name == QLatin1String("title")) {
                const QString t = r.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
                if (inItem) {
                    item[QStringLiteral("title")] = t;
                } else if (channelTitle.isEmpty()) {
                    channelTitle = t;
                }
            } else if (name == QLatin1String("itunes:author") && !inItem) {
                channelAuthor = r.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
            } else if (inItem && name == QLatin1String("pubDate")) {
                const QDateTime d = QDateTime::fromString(r.readElementText().trimmed(), Qt::RFC2822Date);
                item[QStringLiteral("date")] = d.isValid() ? QLocale().toString(d.toLocalTime().date(), QStringLiteral("d MMM yyyy")) : QString();
            } else if (inItem && name == QLatin1String("itunes:duration")) {
                item[QStringLiteral("duration")] = durationSeconds(r.readElementText());
            } else if (inItem && (name == QLatin1String("description") || name == QLatin1String("itunes:summary"))) {
                const QString d = plain(r.readElementText(QXmlStreamReader::IncludeChildElements));
                if (item.value(QStringLiteral("description")).toString().isEmpty()) {
                    item[QStringLiteral("description")] = d;
                }
            }
        } else if (r.isEndElement() && r.qualifiedName() == QLatin1String("item")) {
            inItem = false;
            const QString url = item.value(QStringLiteral("url")).toString();
            if (allowedUrl(QUrl(url))) {
                const auto pos = m_positions.value(url, {0, false});
                item[QStringLiteral("position")] = double(pos.first);
                item[QStringLiteral("played")] = pos.second;
                episodes.append(item);
            }
        }
    }
    if (row >= 0 && row < m_feeds.size()) {
        Feed &f = m_feeds[row];
        bool changed = false;
        if (!channelTitle.isEmpty() && (f.title.isEmpty() || f.title == QUrl(f.url).host() || f.title == f.url)) {
            f.title = channelTitle;
            changed = true;
        }
        if (f.image.isEmpty() && !channelImage.isEmpty()) {
            f.image = channelImage;
            changed = true;
        }
        if (f.author.isEmpty() && !channelAuthor.isEmpty()) {
            f.author = channelAuthor;
            changed = true;
        }
        if (changed) {
            save();
            Q_EMIT dataChanged(index(row), index(row));
            ++m_revision;
            Q_EMIT revisionChanged();
        }
    }
    return episodes;
}

qint64 PodcastModel::position(const QString &episodeUrl) const
{
    return m_positions.value(episodeUrl, {0, false}).first;
}

void PodcastModel::savePosition(const QString &episodeUrl, qint64 ms, qint64 durationMs)
{
    if (episodeUrl.isEmpty() || Playback::isPrivate()) {
        return;
    }
    // Bijna aan het einde: als beluisterd markeren en de volgende keer vooraan beginnen
    const bool played = durationMs > 0 && ms > durationMs - 30000;
    m_positions.insert(episodeUrl, {played ? 0 : ms, played || m_positions.value(episodeUrl).second});
    if (m_positions.size() > kMaxPositions) {
        m_positions.erase(m_positions.begin());
    }
    QJsonObject o;
    for (auto it = m_positions.cbegin(); it != m_positions.cend(); ++it) {
        o.insert(it.key(), QJsonArray{double(it.value().first), it.value().second});
    }
    QSettings(appSettingsFile(), QSettings::IniFormat).setValue(QLatin1String(kPositionsKey), QJsonDocument(o).toJson(QJsonDocument::Compact));
    for (int i = 0; i < m_episodes.size(); ++i) {
        QVariantMap e = m_episodes.at(i).toMap();
        if (e.value(QStringLiteral("url")).toString() == episodeUrl) {
            e[QStringLiteral("position")] = double(m_positions.value(episodeUrl).first);
            e[QStringLiteral("played")] = m_positions.value(episodeUrl).second;
            m_episodes[i] = e;   // stil bijwerken: de lijst in beeld houdt zijn focus
            break;
        }
    }
}
