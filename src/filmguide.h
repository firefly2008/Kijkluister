// "Films op tv" (4.33): alle films op je zenders, vandaag en morgen, met tijd en score.
// Of iets een film is, komt uit de tv-gids (IptvModel::filmBroadcasts). Zegt de gids niets, dan alleen als
// TMDB een bekende film met precies die titel heeft. Score, poster en beschrijving komen ook van TMDB, met de eigen
// sleutel van de kijker; zonder sleutel staan er alleen films die de gids zelf zo noemt. Verstuurd wordt alleen de titel.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QTimer>
#include <QVariantList>

class IptvModel;
class StreamSearch;

class FilmGuide : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)     // nog bezig met scores opzoeken

public:
    FilmGuide(const QString &dataDir, IptvModel *iptv, StreamSearch *streams, QObject *parent = nullptr);

    int revision() const { return m_revision; }
    int count() const { return int(m_films.size()); }
    bool busy() const { return !m_queue.isEmpty() || m_running > 0; }

    // Alleen bijhouden zolang het scherm open is
    Q_INVOKABLE void setActive(bool on);
    // when: "now", "today" (straks, voor 18 uur), "tonight" (tot 5 uur 's nachts), "tomorrow", "best" (hoogste score eerst) of "all"
    Q_INVOKABLE QVariantList items(const QString &when, int limit = 0) const;
    Q_INVOKABLE static bool selfTest();

    static QString part(qint64 start, qint64 stop, qint64 now);

Q_SIGNALS:
    void changed();

private:
    void refresh();
    void next();
    void rebuild();
    void save() const;
    static QString lookupKey(const QVariantMap &film);

    QString m_file;
    IptvModel *m_iptv;
    StreamSearch *m_streams;
    QVariantList m_found;             // uit de gids
    QVariantList m_films;             // wat er getoond wordt
    QJsonObject m_known;              // titel -> { at, film }; film leeg = niet gevonden
    QVariantList m_queue;
    QTimer m_minute, m_later;
    int m_running = 0;
    int m_revision = 0;
    bool m_active = false;
    bool m_offline = false;           // TMDB antwoordt niet: pas bij het volgende openen weer proberen
};
