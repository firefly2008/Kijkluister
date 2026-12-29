// Nieuwste films en series van de tv-aanbieder als achtergrond van de startpagina (thema's Google TV en Apple TV).
// De titels komen uit vod.cpp, beeld en tekst uit de gegevens van de aanbieder en, met een eigen sleutel, van TMDB.
// Het resultaat wordt (versleuteld) bewaard, zodat het beeld er bij het opstarten meteen staat.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QTimer>
#include <QVariantList>

class StreamSearch;
class Vod;

class Showcase : public QObject
{
    Q_OBJECT
    // Titels zoals in vod.cpp, met name (zonder "NL |" en "4K"), overview, genres en backdrop
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)
    // Alleen ophalen als een thema het laat zien
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)

public:
    Showcase(const QString &dataDir, Vod *vod, StreamSearch *streams, QObject *parent = nullptr);

    QVariantList items() const { return m_items; }
    bool active() const { return m_active; }
    void setActive(bool on);
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void changed();
    void activeChanged();

private:
    void load();
    void save() const;
    void choose();                              // lijsten zijn er: kandidaten bepalen
    void next();                                // gegevens van de volgende kandidaat
    void publish();
    QString file() const { return m_dataDir + QStringLiteral("/showcase.json"); }

    QString m_dataDir;
    Vod *m_vod;
    StreamSearch *m_streams;
    bool m_active = false;
    bool m_loaded = false;
    bool m_running = false;
    QVariantList m_items;
    QVariantList m_queue;
    QVariantList m_found;
    QTimer m_refresh;
};
