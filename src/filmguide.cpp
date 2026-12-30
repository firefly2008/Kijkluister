// SPDX-License-Identifier: GPL-2.0-or-later
#include "filmguide.h"
#include "iptvmodel.h"
#include "streamsearch.h"

#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>

#include <algorithm>

namespace {
constexpr int kAtOnce = 3;
constexpr int kMostLookups = 250;      // per keer openen
constexpr int kLeastVotes = 50;        // zonder steun van de gids: alleen films die echt bekend zijn
constexpr qint64 kKeepFound = 14 * 86400, kKeepMissed = 3 * 86400;

qint64 at(const QVariant &film, const char *key)
{
    return qint64(film.toMap().value(QLatin1String(key)).toDouble());
}
}

FilmGuide::FilmGuide(const QString &dataDir, IptvModel *iptv, StreamSearch *streams, QObject *parent)
    : QObject(parent)
    , m_file(dataDir + QStringLiteral("/films-tv.json"))
    , m_iptv(iptv)
    , m_streams(streams)
{
    QFile f(m_file);
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonObject all = QJsonDocument::fromJson(f.readAll()).object();
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        for (auto it = all.begin(); it != all.end(); ++it) {
            const QJsonObject o = it.value().toObject();
            if (now - qint64(o.value(QStringLiteral("at")).toDouble()) < (o.value(QStringLiteral("film")).toObject().isEmpty() ? kKeepMissed : kKeepFound)) {
                m_known.insert(it.key(), o);
            }
        }
    }
    m_minute.setInterval(60000);
    connect(&m_minute, &QTimer::timeout, this, &FilmGuide::refresh);   // wat voorbij is gaat eraf
    // Scores druppelen binnen: niet bij elke titel de rijen opnieuw vullen
    m_later.setSingleShot(true);
    m_later.setInterval(700);
    connect(&m_later, &QTimer::timeout, this, &FilmGuide::rebuild);
    connect(iptv, &IptvModel::epgChanged, this, [this] { if (m_active) refresh(); });
    connect(streams, &StreamSearch::changed, this, [this] { if (m_active) refresh(); });   // sleutel ingevuld
}

void FilmGuide::setActive(bool on)
{
    if (on == m_active) {
        return;
    }
    m_active = on;
    if (on) {
        m_offline = false;
        m_minute.start();
        refresh();
        qInfo() << "Films on tv:" << m_found.size() << "candidates," << m_films.size() << "shown," << m_queue.size() + m_running << "to look up";
    } else {
        m_minute.stop();
        m_queue.clear();
        save();
    }
}

QString FilmGuide::lookupKey(const QVariantMap &film)
{
    return film.value(QStringLiteral("title")).toString().toLower() + QLatin1Char('|') + film.value(QStringLiteral("year")).toString();
}

void FilmGuide::refresh()
{
    m_found = m_iptv->filmBroadcasts();
    m_queue.clear();
    if (m_streams->ready() && !m_offline) {
        QSet<QString> asked;
        for (const QVariant &v : std::as_const(m_found)) {
            const QVariantMap film = v.toMap();
            const QString key = lookupKey(film);
            if (!m_known.contains(key) && !asked.contains(key) && asked.size() < kMostLookups) {
                asked.insert(key);
                m_queue.append(film);
            }
        }
    }
    rebuild();
    next();
}

void FilmGuide::next()
{
    while (m_running < kAtOnce && !m_queue.isEmpty()) {
        const QVariantMap film = m_queue.takeFirst().toMap();
        const QString key = lookupKey(film);
        ++m_running;
        m_streams->film(film.value(QStringLiteral("title")).toString(), film.value(QStringLiteral("year")).toInt(), [this, key](const QVariantMap &found, bool ok) {
            --m_running;
            if (ok) {
                m_known.insert(key, QJsonObject{{QStringLiteral("at"), double(QDateTime::currentSecsSinceEpoch())}, {QStringLiteral("film"), QJsonObject::fromVariantMap(found)}});
            } else {
                m_offline = true;
                m_queue.clear();
            }
            if (!busy()) {
                m_later.stop();
                rebuild();
                save();
                qInfo() << "Films on tv: looked up," << m_films.size() << "shown";
            } else if (!m_later.isActive()) {
                m_later.start();
            }
            next();
        });
    }
}

void FilmGuide::rebuild()
{
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    m_films.clear();
    for (const QVariant &v : std::as_const(m_found)) {
        QVariantMap film = v.toMap();
        if (at(film, "stopSecs") <= now) {
            continue;
        }
        const QVariantMap known = m_known.value(lookupKey(film)).toObject().value(QStringLiteral("film")).toObject().toVariantMap();
        if (!film.value(QStringLiteral("sure")).toBool() && known.value(QStringLiteral("votes")).toInt() < kLeastVotes) {
            continue;
        }
        for (const char *name : {"poster", "backdrop", "rating", "tmdbId", "year"}) {
            if (known.contains(QLatin1String(name))) {
                film.insert(QLatin1String(name), known.value(QLatin1String(name)));
            }
        }
        if (known.value(QStringLiteral("votes")).toInt() < 5) {
            film.remove(QStringLiteral("rating"));   // een paar stemmen zegt niets
        }
        if (!known.value(QStringLiteral("overview")).toString().isEmpty()) {
            film.insert(QStringLiteral("overview"), known.value(QStringLiteral("overview")));
        }
        film.insert(QStringLiteral("part"), part(at(film, "startSecs"), at(film, "stopSecs"), now));
        m_films.append(film);
    }
    ++m_revision;
    Q_EMIT changed();
}

QString FilmGuide::part(qint64 start, qint64 stop, qint64 now)
{
    if (start <= now && stop > now) {
        return QStringLiteral("now");
    }
    // De tv-dag loopt tot vijf uur 's nachts
    const auto day = [](qint64 secs) { return QDateTime::fromSecsSinceEpoch(secs).addSecs(-5 * 3600).date(); };
    const qint64 days = day(now).daysTo(day(start));
    const int hour = QDateTime::fromSecsSinceEpoch(start).time().hour();
    return days == 0 ? (hour >= 5 && hour < 18 ? QStringLiteral("today") : QStringLiteral("tonight")) : days == 1 ? QStringLiteral("tomorrow") : QString();
}

QVariantList FilmGuide::items(const QString &when, int limit) const
{
    QVariantList result;
    for (const QVariant &v : m_films) {
        const QString p = v.toMap().value(QStringLiteral("part")).toString();
        if (when == p || ((when == QLatin1String("all") || when == QLatin1String("best")) && !p.isEmpty())) {
            result.append(v);
        }
    }
    if (when == QLatin1String("best")) {
        const auto rating = [](const QVariant &v) { return v.toMap().value(QStringLiteral("rating")).toDouble(); };
        result.removeIf([&](const QVariant &v) { return rating(v) <= 0; });
        std::stable_sort(result.begin(), result.end(), [&](const QVariant &a, const QVariant &b) { return rating(a) > rating(b); });
    }
    return limit > 0 ? result.mid(0, limit) : result;
}

void FilmGuide::save() const
{
    QSaveFile f(m_file);
    if (!m_known.isEmpty() && f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(m_known).toJson(QJsonDocument::Compact));
        f.commit();
    }
}

bool FilmGuide::selfTest()
{
    const QDate day(2026, 12, 30);
    const auto secs = [&day](int days, int hour) { return QDateTime(day.addDays(days), QTime(hour, 0)).toSecsSinceEpoch(); };
    const qint64 now = secs(0, 15);
    const bool parts = part(secs(0, 14), secs(0, 16), now) == QLatin1String("now") && part(secs(0, 17), secs(0, 19), now) == QLatin1String("today")
                       && part(secs(0, 20), secs(0, 22), now) == QLatin1String("tonight") && part(secs(1, 1), secs(1, 3), now) == QLatin1String("tonight")
                       && part(secs(1, 9), secs(1, 11), now) == QLatin1String("tomorrow") && part(secs(2, 2), secs(2, 4), now) == QLatin1String("tomorrow")
                       && part(secs(2, 9), secs(2, 11), now).isEmpty();
    return parts && IptvModel::selfTestFilms();
}
