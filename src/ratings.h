// Duim omhoog of omlaag bij films en series (4.26). Per profiel, versleuteld op deze pc (ratings*.json).
// De duimen tellen mee bij "Aanbevolen": programma's en films en series in hetzelfde genre schuiven omhoog,
// titels met een duim omlaag komen er niet meer in.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

class MediaLibrary;
class Vod;

class Ratings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int revision READ revision NOTIFY changed)

public:
    Ratings(const QString &dataDir, MediaLibrary *library, QObject *parent = nullptr);

    int revision() const { return m_revision; }
    // item: { title, year, kind, genres } uit de bibliotheek, of een titel van de tv-aanbieder (vod.cpp)
    Q_INVOKABLE int rating(const QVariantMap &item) const;             // 1, -1 of 0
    Q_INVOKABLE void rate(const QVariantMap &item, int value);          // zelfde duim nog een keer = weghalen

    bool any() const { return !m_items.isEmpty(); }
    int titleRating(const QString &title) const;
    // Hoe goed past dit genre bij de duimen: -1 (niet) tot 1 (graag); 0 = niets over bekend
    double taste(const QString &genres) const;
    // Nog niet beoordeelde films en series uit de eigen bibliotheek die goed passen, beste eerst
    QVariantList suggestions(int limit) const;
    // Idem van de tv-aanbieder, uit de lijsten die al geladen zijn
    QVariantList vodSuggestions(const Vod &vod, int limit) const;
    bool likes() const;                                                // minstens één duim omhoog

    // "Komedie / Misdaad", "Comedy", "Krimi" -> dezelfde woorden
    static QStringList genreWords(const QString &genres);

Q_SIGNALS:
    void changed();

private:
    static QString keyOf(const QVariantMap &item);
    static QString nameOf(const QVariantMap &item);
    QString findKey(const QVariantMap &item) const;
    QString file() const;

    QString m_dataDir;
    MediaLibrary *m_library;
    QVariantMap m_items;   // sleutel -> { title, genres, value, category }
    int m_revision = 0;
};
