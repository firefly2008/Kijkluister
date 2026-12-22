// SPDX-License-Identifier: GPL-2.0-or-later
// IPTV: aanbevelingen (4.25) op basis van wat je zelf kijkt. Alles blijft op deze pc, per profiel en
// versleuteld (watch-history*.json); er gaat niets naar een server.
#include "iptvshared.h"
#include "paths.h"

#include <cmath>

using namespace iptvshared;

namespace {
// "Flikken Maastricht (afl. 3)", "Flikken Maastricht S12E03" en "Flikken Maastricht" zijn dezelfde titel
QString titleKey(const QString &title)
{
    static const QRegularExpression extra(QStringLiteral(R"(\s*(\([^)]*\)|\bS\d+\s*E\d+\b.*|\bafl(?:evering)?\.?\s*\d+.*|\bseizoen\s*\d+.*)\s*$)"),
                                          QRegularExpression::CaseInsensitiveOption);
    QString key = title;
    key.remove(extra);
    return key.trimmed().toLower();
}

const QRegularExpression &adultPattern()
{
    static const QRegularExpression adult(QStringLiteral("(?<!\\w)(xxx|adult|adults|18\\+|porn|erotic|erotiek|playboy|hustler|brazzers|private tv)(?!\\w)"),
                                          QRegularExpression::CaseInsensitiveOption);
    return adult;
}
constexpr int minimumSeconds = 300;   // korter dan vijf minuten is zappen, geen kijken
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
    if (!recommendEnabled() || total < 2 * minimumSeconds) {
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
            if (own != (round == 0) || (round == 1 && !groups.contains(c.group)) || looked >= 200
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
            const double channelScore = 1.5 * channels.value(ids.value(c.url)).toDouble() / total;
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
