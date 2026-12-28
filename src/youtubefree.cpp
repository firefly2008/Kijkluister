// SPDX-License-Identifier: GPL-2.0-or-later
#include "youtubefree.h"

#include "paths.h"

#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QUrl>

#include <algorithm>

namespace {
constexpr qint64 maxList = 2 * 1024 * 1024;
constexpr int maxChannels = 5000;
constexpr int minChannels = 10;   // minder: de lijst is van vorm veranderd, dan de bewaarde houden
const QString kidsCategory = QStringLiteral("Kids Media");
// Volgorde op het scherm; wat de lijst verder nog heeft komt erachter
const QStringList firstCategories = {QStringLiteral("Movies"), QStringLiteral("TV Shows"), QStringLiteral("Documentaries"), kidsCategory,
                                     QStringLiteral("Cartoons"), QStringLiteral("Anime"), QStringLiteral("Short Films"), QStringLiteral("Sport")};

// Opmaak van Markdown eruit: [tekst](adres) wordt tekst
QString plain(QString text)
{
    static const QRegularExpression link(QStringLiteral("\\[([^\\]]*)\\]\\([^)]*\\)"));
    static const QRegularExpression marks(QStringLiteral("\\*+|`"));
    return text.replace(link, QStringLiteral("\\1")).remove(marks).simplified();
}
}

YoutubeFree::YoutubeFree(const QString &dataDir, QObject *parent)
    : QObject(parent)
    , m_dataDir(dataDir)
    , m_settings(appSettingsFile(), QSettings::IniFormat)
{
}

QString YoutubeFree::channelUrl(const QString &link)
{
    const QUrl url(link, QUrl::StrictMode);
    const QString host = url.host().toLower();
    if (!url.isValid() || !url.userInfo().isEmpty() || (host != QLatin1String("youtube.com") && host != QLatin1String("www.youtube.com"))) {
        return {};
    }
    QStringList parts = url.path(QUrl::FullyEncoded).split(QLatin1Char('/'), Qt::SkipEmptyParts);
    static const QStringList tabs = {QStringLiteral("featured"), QStringLiteral("videos"), QStringLiteral("playlists"), QStringLiteral("streams")};
    if (parts.size() > 1 && tabs.contains(parts.last())) {
        parts.removeLast();
    }
    static const QStringList prefixes = {QStringLiteral("channel"), QStringLiteral("c"), QStringLiteral("user")};
    static const QStringList pages = {QStringLiteral("watch"), QStringLiteral("playlist"), QStringLiteral("results"), QStringLiteral("redirect"),
                                      QStringLiteral("shorts"), QStringLiteral("feed"), QStringLiteral("live"), QStringLiteral("embed")};
    const bool prefixed = parts.size() == 2 && prefixes.contains(parts.first());
    if (!prefixed && (parts.size() != 1 || prefixes.contains(parts.first()) || pages.contains(parts.first()))) {
        return {};
    }
    return QStringLiteral("https://www.youtube.com/") + parts.join(QLatin1Char('/')) + QStringLiteral("/videos");
}

QString YoutubeFree::contentOf(const QString &about)
{
    static const auto pattern = [](const char *text) { return QRegularExpression(QString::fromLatin1(text), QRegularExpression::CaseInsensitiveOption); };
    static const QRegularExpression whole = pattern("\\b(full|complete|entire|whole)\\b");
    static const QRegularExpression sometimes = pattern("\\b(mostly|some|sometimes|occasional(ly)?|limited|parts of)\\b");
    static const QRegularExpression pieces = pattern("\\b(clips?|trailers?|compilations?|teasers?|previews?|recaps?|scenes|highlights|promotional|behind-the-scenes|bts)\\b");
    static const QRegularExpression titles = pattern("\\b(movies|films|episodes|documentaries|series|cartoons|seasons)\\b");
    if (whole.match(about).hasMatch()) {
        return sometimes.match(about).hasMatch() ? QStringLiteral("some") : QStringLiteral("full");
    }
    if (pieces.match(about).hasMatch()) {
        return QStringLiteral("clips");
    }
    return titles.match(about).hasMatch() ? QStringLiteral("full") : QString();
}

QList<YoutubeFree::Channel> YoutubeFree::parse(const QString &markdown)
{
    // [**Naam**](adres) (uitleg), onder een kop "### Categorie"
    static const QRegularExpression entry(QStringLiteral("^\\[(.+?)\\]\\((https?://[^\\s)]+)\\)\\s*(.*)$"));
    QList<Channel> list;
    QSet<QString> seen;
    QString category;
    const QStringList lines = markdown.split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.startsWith(QLatin1Char('#'))) {
            category = line.startsWith(QLatin1String("### ")) ? plain(line.mid(4)).left(60) : QString();
            continue;
        }
        const QRegularExpressionMatch m = category.isEmpty() ? QRegularExpressionMatch() : entry.match(line);
        if (!m.hasMatch()) {
            continue;
        }
        Channel c;
        c.name = plain(m.captured(1)).left(120);
        c.url = channelUrl(m.captured(2));
        c.about = plain(m.captured(3)).left(600);
        if (c.about.startsWith(QLatin1Char('(')) && c.about.endsWith(QLatin1Char(')'))) {
            c.about = c.about.mid(1, c.about.size() - 2).trimmed();
        }
        c.category = category;
        c.content = contentOf(c.about);
        const QString id = category + QLatin1Char('\n') + c.url;
        if (c.name.isEmpty() || c.url.isEmpty() || seen.contains(id)) {
            continue;
        }
        seen.insert(id);
        list.append(c);
        if (list.size() >= maxChannels) {
            break;
        }
    }
    return list;
}

bool YoutubeFree::use(const QByteArray &bytes)
{
    const QList<Channel> list = parse(QString::fromUtf8(bytes));
    if (list.size() < minChannels) {
        return false;
    }
    m_channels = list;
    m_failed = false;
    qInfo() << "YouTube free channels" << m_channels.size() << "in" << categories().size() << "categories";
    Q_EMIT changed();
    return true;
}

void YoutubeFree::load()
{
    const QFileInfo cached(cacheFile());
    if (m_channels.isEmpty() && cached.exists() && cached.size() <= maxList) {
        QFile f(cacheFile());
        if (f.open(QIODevice::ReadOnly)) {
            use(f.readAll());
        }
    }
    if (m_channels.isEmpty() || !cached.exists() || cached.lastModified().secsTo(QDateTime::currentDateTime()) > 24 * 3600) {
        reload();
    }
}

void YoutubeFree::reload()
{
    if (m_loading) {
        return;
    }
    const QString test = qEnvironmentVariable("BIGSCREEN_TEST_YOUTUBE");   // zelftest zonder internet
    QNetworkRequest request(QUrl(test.isEmpty() ? QStringLiteral("https://raw.githubusercontent.com/SuperAB123/Free-Official-Youtube-Content/HEAD/README.md") : test));
    request.setTransferTimeout(15000);
    m_loading = true;
    Q_EMIT loadingChanged();
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
        if (received > maxList) {
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_loading = false;
        const QByteArray bytes = reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray();
        if (!bytes.isEmpty() && use(bytes)) {
            QSaveFile f(cacheFile());
            if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) {
                qWarning() << "YouTube list not saved:" << f.errorString();
            }
        } else {
            qWarning() << "YouTube list not loaded:" << (bytes.isEmpty() ? reply->errorString() : QStringLiteral("unexpected contents"));
            m_failed = m_channels.isEmpty();
            Q_EMIT changed();
        }
        Q_EMIT loadingChanged();
    });
}

bool YoutubeFree::clips() const
{
    return m_settings.value(profileKey(QStringLiteral("youtubefree/clips")), false).toBool();
}

void YoutubeFree::setClips(bool on)
{
    if (on != clips()) {
        m_settings.setValue(profileKey(QStringLiteral("youtubefree/clips")), on);
        Q_EMIT changed();
    }
}

void YoutubeFree::setKids(bool on)
{
    if (on != m_kids) {
        m_kids = on;
        Q_EMIT changed();
    }
}

QStringList YoutubeFree::favorites() const
{
    return m_settings.value(profileKey(QStringLiteral("youtubefree/favorites"))).toStringList();
}

bool YoutubeFree::toggleFavorite(const QString &url)
{
    QStringList list = favorites();
    const bool on = list.removeAll(url) == 0;
    if (on) {
        list.prepend(url);
    }
    m_settings.setValue(profileKey(QStringLiteral("youtubefree/favorites")), list);
    Q_EMIT changed();
    return on;
}

int YoutubeFree::count() const
{
    return int(items(QString()).size());
}

QStringList YoutubeFree::categories() const
{
    const bool withClips = clips();
    QStringList found;
    for (const Channel &c : m_channels) {
        if (!found.contains(c.category) && (!m_kids || c.category == kidsCategory) && (withClips || c.content != QLatin1String("clips"))) {
            found.append(c.category);
        }
    }
    std::stable_sort(found.begin(), found.end(), [](const QString &a, const QString &b) {
        const auto rank = [](const QString &name) { const auto i = firstCategories.indexOf(name); return i < 0 ? firstCategories.size() : i; };
        return rank(a) < rank(b);
    });
    return found;
}

QVariantMap YoutubeFree::toMap(const Channel &channel)
{
    return {{QStringLiteral("key"), channel.url},           {QStringLiteral("url"), channel.url},
            {QStringLiteral("title"), channel.name},        {QStringLiteral("overview"), channel.about},
            {QStringLiteral("category"), channel.category}, {QStringLiteral("content"), channel.content}};
}

// Staat een kanaal in meer categorieën, dan komt het in "alles", zoeken en de eigen kanalen één keer voor
QVariantList YoutubeFree::items(const QString &category, int limit) const
{
    QVariantList list;
    QSet<QString> seen;
    if (category == QLatin1String("favorites")) {
        const QStringList mine = favorites();
        for (const QString &url : mine) {
            // Zelf bewaard: ook tonen als het alleen fragmenten heeft
            const auto it = std::find_if(m_channels.cbegin(), m_channels.cend(),
                                         [&](const Channel &c) { return c.url == url && (!m_kids || c.category == kidsCategory); });
            if (it != m_channels.cend() && (limit <= 0 || list.size() < limit)) {
                list.append(toMap(*it));
            }
        }
        return list;
    }
    const bool withClips = clips();
    for (const Channel &c : m_channels) {
        if ((!category.isEmpty() && c.category != category) || (m_kids && c.category != kidsCategory)
            || (!withClips && c.content == QLatin1String("clips")) || seen.contains(c.url)) {
            continue;
        }
        seen.insert(c.url);
        list.append(toMap(c));
        if (limit > 0 && list.size() >= limit) {
            break;
        }
    }
    return list;
}

QVariantList YoutubeFree::search(const QString &text, int limit) const
{
    const QString wanted = text.trimmed();
    QVariantList names, others;
    if (wanted.isEmpty()) {
        return names;
    }
    const QVariantList all = items(QString());
    for (const QVariant &item : all) {
        const QVariantMap map = item.toMap();
        if (map.value(QStringLiteral("title")).toString().contains(wanted, Qt::CaseInsensitive)) {
            names.append(item);
        } else if (map.value(QStringLiteral("overview")).toString().contains(wanted, Qt::CaseInsensitive)) {
            others.append(item);
        }
    }
    names.append(others);
    return limit > 0 ? names.mid(0, limit) : names;
}

bool YoutubeFree::selfTest()
{
    const QList<Channel> list = parse(QString::fromUtf8(
        "# Lijst\n[Reclame](https://www.youtube.com/@reclame)\n### Movies\r\n\r\n"
        "[**Eerste & co**](https://www.youtube.com/@Eerste/) (Full movies like [Film](https://www.youtube.com/watch?v=x))\r\n"
        "[**Dubbel**](https://youtube.com/@Eerste/videos)\n"
        "[Tweede](https://www.youtube.com/channel/UCabc/featured) (Clips and trailers)\n"
        "[**Elders**](https://www.youtube.com.example.org/@nep) (Full movies)\n"
        "[**Video**](https://www.youtube.com/watch?v=abc)\n"
        "[Steun](https://torbox.app/subscription)\n"
        "### Kids Media\n[**Oud**](https://www.youtube.com/CBBC) (Mostly clips, some full episodes)\n"));
    return list.size() == 3 && list.at(0).name == QLatin1String("Eerste & co") && list.at(0).about == QLatin1String("Full movies like Film")
           && list.at(0).url == QLatin1String("https://www.youtube.com/@Eerste/videos") && list.at(0).content == QLatin1String("full")
           && list.at(1).url == QLatin1String("https://www.youtube.com/channel/UCabc/videos") && list.at(1).content == QLatin1String("clips")
           && list.at(2).url == QLatin1String("https://www.youtube.com/CBBC/videos") && list.at(2).content == QLatin1String("some")
           && list.at(2).category == kidsCategory && channelUrl(QStringLiteral("javascript:alert(1)")).isEmpty()
           && channelUrl(QStringLiteral("https://user@www.youtube.com/@x")).isEmpty() && contentOf(QStringLiteral("Free western movies")) == QLatin1String("full")
           && contentOf(QStringLiteral("Official Australian channel")).isEmpty();
}
