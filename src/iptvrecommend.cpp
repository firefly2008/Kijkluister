// SPDX-License-Identifier: GPL-2.0-or-later
// IPTV: aanbevelingen (4.25) op basis van wat je zelf kijkt. Alles blijft op deze pc, per profiel en
// versleuteld (watch-history*.json); er gaat niets naar een server.
#include "iptvshared.h"
#include "paths.h"
#include "ratings.h"

#include <cmath>

using namespace iptvshared;

namespace {
const QRegularExpression &adultPattern()
{
    static const QRegularExpression adult(QStringLiteral("(?<!\\w)(xxx|adult|adults|18\\+|porn|erotic|erotiek|playboy|hustler|brazzers|private tv)(?!\\w)"),
                                          QRegularExpression::CaseInsensitiveOption);
    return adult;
}
constexpr int minimumSeconds = 300;   // korter dan vijf minuten is zappen, geen kijken
}

// "Flikken Maastricht (afl. 3)", "Flikken Maastricht S12E03" en "Flikken Maastricht" zijn dezelfde titel
QString IptvModel::titleKey(const QString &title)
{
    static const QRegularExpression extra(QStringLiteral(R"(\s*(\([^)]*\)|\bS\d+\s*E\d+\b.*|\bafl(?:evering)?\.?\s*\d+.*|\bseizoen\s*\d+.*)\s*$)"),
                                          QRegularExpression::CaseInsensitiveOption);
    QString key = title;
    key.remove(extra);
    return key.trimmed().toLower();
}

bool IptvModel::recommendEnabled() const
{
    return m_settings.value(QStringLiteral("iptv/recommend"), true).toBool();
}

void IptvModel::setRecommendEnabled(bool on)
{
    m_settings.setValue(QStringLiteral("iptv/recommend"), on);
    Q_EMIT historyChanged();
}

QString IptvModel::historyFile() const
{
    const QString profile = currentProfile();
    return m_dataDir + QStringLiteral("/watch-history%1.json").arg(profile.isEmpty() ? QString() : QLatin1Char('-') + profile);
}

void IptvModel::loadHistory()
{
    m_history = QJsonDocument::fromJson(SecureStore::readFile(historyFile())).object().toVariantMap();
}

void IptvModel::saveHistory() const
{
    SecureStore::writeFile(historyFile(), QJsonDocument(QJsonObject::fromVariantMap(m_history)).toJson(QJsonDocument::Compact));
}

void IptvModel::clearHistory()
{
    m_history.clear();
    QFile::remove(historyFile());
    qInfo() << "Watch history cleared";
    Q_EMIT historyChanged();
}

void IptvModel::noteWatching(const QString &url, int seconds)
{
    const Channel *c = channelByUrl(url);
    if (!recommendEnabled() || !c || seconds <= 0 || adultPattern().match(c->group).hasMatch() || adultPattern().match(c->name).hasMatch()) {
        return;
    }
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    // Oude voorkeuren langzaam laten wegzakken (halvering in ongeveer drie weken)
    const qint64 today = now / 86400;
    const qint64 last = m_history.value(QStringLiteral("day"), today).toLongLong();
    if (today > last) {
        const double factor = std::pow(0.967, double(today - last));
        for (const QString &part : {QStringLiteral("titles"), QStringLiteral("categories"), QStringLiteral("channels")}) {
            QVariantMap map = m_history.value(part).toMap();
            for (auto it = map.begin(); it != map.end();) {
                const double left = it.value().toDouble() * factor;
                if (left < 60) {
                    it = map.erase(it);
                } else {
                    it.value() = left;
                    ++it;
                }
            }
            m_history[part] = map;
        }
    }
    m_history[QStringLiteral("day")] = today;
    auto add = [this, seconds](const QString &part, const QString &key) {
        QVariantMap map = m_history.value(part).toMap();
        map[key] = map.value(key).toDouble() + seconds;
        m_history[part] = map;
    };
    add(QStringLiteral("channels"), channelId(url));
    if (const QList<Programme> *list = programmesFor(*c)) {
        for (const Programme &p : *list) {
            if (p.start <= now && p.stop > now) {
                add(QStringLiteral("titles"), titleKey(p.title));
                if (!p.category.isEmpty()) {
                    add(QStringLiteral("categories"), p.category.toLower());
                }
                break;
            }
        }
    }
    saveHistory();
    Q_EMIT historyChanged();
}

QVariantList IptvModel::recommendations(int limit) const
{
    const QVariantMap titles = m_history.value(QStringLiteral("titles")).toMap();
    const QVariantMap categories = m_history.value(QStringLiteral("categories")).toMap();
    const QVariantMap channels = m_history.value(QStringLiteral("channels")).toMap();
    double total = 0;
    for (const QVariant &v : channels) {
        total += v.toDouble();
    }
    double categoryTotal = 0;
    for (const QVariant &v : categories) {
        categoryTotal += v.toDouble();
    }
    const bool rated = m_ratings && m_ratings->any();
    if (!recommendEnabled() || (total < 2 * minimumSeconds && !rated)) {
        return {};
    }
    // Kandidaten: zenders die je kijkt, je favorieten en zenders uit dezelfde groepen (genoeg, en snel)
    QSet<QString> groups;
    QHash<QString, QString> ids;
    for (const Channel &c : m_all) {
        const QString id = channelId(c.url);
        if (channels.contains(id)) {
            ids.insert(c.url, id);
            groups.insert(c.group);
        }
    }
    struct Hit {
        const Channel *channel;
        const Programme *programme;
        double score;
        QString reason;
    };
    QHash<QString, Hit> best;   // per titel de beste uitzending
    QSet<QString> guides;
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    int looked = 0;
    for (int round = 0; round < 2; ++round) {
        for (const Channel &c : m_all) {
            const bool own = ids.contains(c.url) || m_favorites.contains(c.url);
            if (own != (round == 0) || (round == 1 && !groups.isEmpty() && !groups.contains(c.group)) || looked >= 200
                || adultPattern().match(c.group).hasMatch() || adultPattern().match(c.name).hasMatch()) {
                continue;
            }
            const QString key = epgKey(c);
            const QList<Programme> *list = programmesFor(c);
            if (!list || guides.contains(key)) {
                continue;   // zelfde zender in SD en HD: één keer
            }
            guides.insert(key);
            ++looked;
            const double channelScore = total > 0 ? 1.5 * channels.value(ids.value(c.url)).toDouble() / total : 0;
            for (const Programme &p : *list) {
                const bool isNow = p.start <= now;
                // Bijna afgelopen of pas over een dag: niet handig om aan te raden
                if (p.stop <= now || p.start > now + 24 * 3600 || (isNow && now - p.start > (p.stop - p.start) / 2 && !canReplay(c, p, now))) {
                    continue;
                }
                const QString title = titleKey(p.title);
                const double seen = titles.value(title).toDouble();
                double score = channelScore + (m_favorites.contains(c.url) ? 0.2 : 0.0);
                QString reason;
                if (seen >= minimumSeconds) {
                    score += 3 + qMin(2.0, seen / 7200);
                    reason = tr("Je kijkt dit vaker");
                }
                if (categoryTotal > 0 && !p.category.isEmpty()) {
                    const double share = categories.value(p.category.toLower()).toDouble() / categoryTotal;
                    score += 2 * share;
                    if (reason.isEmpty() && share > 0.15) {
                        reason = tr("Omdat je graag %1 kijkt").arg(p.category.toLower());
                    }
                }
                if (rated) {
                    // Duim omlaag: nooit; duim omhoog of een genre dat vaak een duim omhoog kreeg: eerder
                    const int thumb = m_ratings->titleRating(p.title);
                    const double taste = m_ratings->taste(p.category);
                    if (thumb < 0 || (taste < -0.7 && seen < minimumSeconds)) {
                        continue;
                    }
                    score += 3 * thumb + 1.5 * taste;
                    if (thumb > 0) {
                        reason = tr("Je gaf dit een duim omhoog");
                    } else if (reason.isEmpty() && taste > 0.3) {
                        reason = tr("Past bij je duimen omhoog");
                    }
                }
                if (reason.isEmpty() && channelScore > 0.3) {
                    reason = tr("Vaak bekeken zender");
                }
                if (reason.isEmpty() || (best.contains(title) && best.value(title).score >= score)) {
                    continue;
                }
                best.insert(title, {&c, &p, score, reason});
            }
        }
    }
    QList<Hit> hits = best.values();
    std::sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) {
        return !qFuzzyCompare(a.score, b.score) ? a.score > b.score : a.programme->start < b.programme->start;
    });
    // Hooguit drie per zender, daarna op tijd
    QHash<const Channel *, int> perChannel;
    QList<Hit> chosen;
    for (const Hit &h : std::as_const(hits)) {
        if (perChannel[h.channel]++ < 3 && chosen.size() < limit) {
            chosen.append(h);
        }
    }
    std::stable_sort(chosen.begin(), chosen.end(), [](const Hit &a, const Hit &b) { return a.programme->start < b.programme->start; });
    QVariantList result;
    for (const Hit &h : std::as_const(chosen)) {
        const QDateTime start = QDateTime::fromSecsSinceEpoch(h.programme->start).toLocalTime();
        const bool isNow = h.programme->start <= now;
        const QString day = QDate::currentDate().daysTo(start.date()) == 1 ? tr("Morgen") + QLatin1Char(' ') : QString();
        result.append(QVariantMap{
            {QStringLiteral("title"), h.programme->title}, {QStringLiteral("channel"), h.channel->name},
            {QStringLiteral("url"), h.channel->url}, {QStringLiteral("logo"), h.channel->logo},
            {QStringLiteral("startSecs"), double(h.programme->start)}, {QStringLiteral("stopSecs"), double(h.programme->stop)},
            {QStringLiteral("isNow"), isNow}, {QStringLiteral("reason"), h.reason},
            {QStringLiteral("time"), isNow ? tr("Nu") : day + start.toString(QStringLiteral("HH:mm"))},
            {QStringLiteral("progress"), isNow ? double(now - h.programme->start) / qMax<qint64>(1, h.programme->stop - h.programme->start) : 0.0},
        });
    }
    return result;
}

// Kijklijst: per titel de beste uitzending. Nu op de zender waar je hem bewaarde, anders nu op een andere
// zender, anders de eerstvolgende, anders de laatste die je nog kunt terugkijken.
QHash<QString, QVariantMap> IptvModel::airings(const QHash<QString, QString> &wanted) const
{
    struct Hit {
        const Channel *channel = nullptr;
        const Programme *programme = nullptr;
        int rank = 0;
    };
    QHash<QString, Hit> best;
    QHash<QString, QVariantMap> result;
    if (wanted.isEmpty()) {
        return result;
    }
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    QSet<QString> guides;
    const auto look = [&](const Channel &c) {
        const QList<Programme> *list = programmesFor(c);
        const QString guide = epgKey(c);
        if (!list || guides.contains(guide)) {
            return;   // zelfde zender in SD en HD: één keer
        }
        guides.insert(guide);
        for (const Programme &p : *list) {
            for (auto it = wanted.constBegin(); it != wanted.constEnd(); ++it) {
                // Eerst grof (snel), dan precies
                if (!p.title.startsWith(it.key(), Qt::CaseInsensitive) || titleKey(p.title) != it.key()) {
                    continue;
                }
                const bool isNow = p.start <= now && p.stop > now;
                const int rank = isNow ? (c.url == it.value() ? 4 : 3) : p.start > now ? 2 : canReplay(c, p, now) ? 1 : 0;
                Hit &h = best[it.key()];
                const bool closer = h.programme && rank == h.rank && (rank == 2 ? p.start < h.programme->start : p.start > h.programme->start);
                if (rank > h.rank || (rank > 0 && closer)) {
                    h = {&c, &p, rank};
                }
            }
        }
    };
    for (const QString &url : wanted) {
        if (const Channel *c = channelByUrl(url)) {
            look(*c);   // de eigen zender eerst: die telt als er ook een SD- of HD-versie is
        }
    }
    for (const Channel &c : m_all) {
        look(c);
    }
    for (auto it = best.constBegin(); it != best.constEnd(); ++it) {
        const Hit &h = it.value();
        if (!h.programme) {
            continue;
        }
        const QDateTime start = QDateTime::fromSecsSinceEpoch(h.programme->start).toLocalTime();
        const qint64 days = QDate::currentDate().daysTo(start.date());
        const QString day = days == 0 ? QString() : (days == 1 ? tr("Morgen") : days == -1 ? tr("Gisteren") : start.toString(QStringLiteral("dd-MM"))) + QLatin1Char(' ');
        const QString time = day + start.toString(QStringLiteral("HH:mm"));
        result.insert(it.key(), QVariantMap{
            {QStringLiteral("channel"), h.channel->name}, {QStringLiteral("url"), h.channel->url}, {QStringLiteral("logo"), h.channel->logo},
            {QStringLiteral("startSecs"), double(h.programme->start)}, {QStringLiteral("stopSecs"), double(h.programme->stop)},
            {QStringLiteral("isNow"), h.rank >= 3}, {QStringLiteral("canReplay"), canReplay(*h.channel, *h.programme, now)},
            {QStringLiteral("time"), h.rank >= 3 ? tr("Nu") : h.rank == 2 ? time : tr("Terugkijken: ") + time},
            {QStringLiteral("progress"), h.rank >= 3 ? double(now - h.programme->start) / qMax<qint64>(1, h.programme->stop - h.programme->start) : 0.0},
        });
    }
    return result;
}
