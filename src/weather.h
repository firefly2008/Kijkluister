// Weer naast de klok (Open-Meteo, gratis en zonder sleutel).
// Plaats: zelf gekozen, anders bij de eerste start bepaald via het internetadres (geojs.io).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include "paths.h"
#include <QSettings>
#include <QTimer>
#include <QVariantList>

class Weather : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(QString place READ place NOTIFY changed)
    Q_PROPERTY(int temperature READ temperature NOTIFY changed)
    Q_PROPERTY(QString text READ text NOTIFY changed)
    Q_PROPERTY(QString icon READ icon NOTIFY changed)
    Q_PROPERTY(QString summary READ summary NOTIFY changed)   // "8° bewolkt"
    Q_PROPERTY(QVariantList days READ days NOTIFY changed)    // vandaag en de zes dagen erna
    // Regen voor de komende twee uur van Buienradar (4.25), per vijf minuten: {time, mm}; alleen Nederland en België
    Q_PROPERTY(QVariantList rain READ rain NOTIFY rainChanged)
    Q_PROPERTY(QString rainText READ rainText NOTIFY rainChanged)
    Q_PROPERTY(bool rainArea READ rainArea NOTIFY changed)
    Q_PROPERTY(QVariantList places READ places NOTIFY placesChanged)

public:
    explicit Weather(QObject *parent = nullptr);

    bool available() const { return m_available && enabled(); }
    bool enabled() const { return m_settings.value(QStringLiteral("weather/enabled"), true).toBool(); }
    void setEnabled(bool on);
    QString place() const { return m_settings.value(QStringLiteral("weather/place")).toString(); }
    int temperature() const { return m_temperature; }
    QString text() const { return m_text; }
    QString icon() const { return m_icon; }
    QString summary() const;
    QVariantList days() const { return m_days; }
    QVariantList places() const { return m_places; }

    QVariantList rain() const { return m_rain; }
    QString rainText() const { return m_rainText; }
    bool rainArea() const;

    // Voor de achtergrond met tijd en weer (4.36): stand van zon en maan, en hoeveel wolken, regen, sneeuw, mist en onweer (0 tot 1).
    // when in milliseconden sinds 1970, 0 = nu
    Q_INVOKABLE QVariantMap sky(double when) const;
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void refreshRain();
    Q_INVOKABLE void searchPlaces(const QString &query);
    Q_INVOKABLE void choosePlace(int index);

    static QString describe(int code);
    static QVariantMap skyFor(int code, double latitude, double longitude, qint64 when);
    static QString iconFor(int code, bool day);
    static QVariantList parseRain(const QByteArray &data);
    static QString describeRain(const QVariantList &rain);
    static int beaufort(double kmh);
    static QString windFrom(double degrees);

Q_SIGNALS:
    void changed();
    void placesChanged();
    void rainChanged();

private:
    void locate();
    void fetch();

    QSettings m_settings{appSettingsFile(), QSettings::IniFormat};
    QNetworkAccessManager m_network;
    QTimer m_timer;
    bool m_available = false;
    int m_temperature = 0;
    int m_code = -1;
    qint64 m_codeAt = 0;                        // wanneer opgehaald
    QString m_text;
    QString m_icon;
    QVariantList m_days;
    QVariantList m_rain;
    QString m_rainText;
    QVariantList m_places;
};
