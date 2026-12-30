// Afspeelvoorkeuren (4.26), in te stellen bij Instellingen → Afspelen en ondertitels:
// - gelijk volume (live tv, radio en podcasts via loudness.cpp; films, series en opnames via MPC-HC)
// - grootte, kleur en achtergrond van ondertitels (888 in Kijkluister en de ondertitels in MPC-HC)
// - snelheid van opnames en podcasts
// De keuzes gelden voor MPC-HC via zijn eigen ini-bestand; alleen de regels die hierbij horen worden aangepast.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QByteArray>
#include <QColor>
#include <QList>
#include <QObject>
#include <QSettings>
#include <QString>
#include <QVariantList>

class Playback : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool loudness READ loudness WRITE setLoudness NOTIFY changed)
    Q_PROPERTY(bool liveBuffer READ liveBuffer WRITE setLiveBuffer NOTIFY changed)   // voorraad voor live tv (livebuffer.cpp)
    Q_PROPERTY(bool dutchSubtitles READ dutchSubtitles WRITE setDutchSubtitles NOTIFY changed)   // 4.33: vanzelf aan bij een film die niet Nederlands gesproken is
    Q_PROPERTY(bool privateViewing READ privateViewing WRITE setPrivateViewing NOTIFY changed)   // 4.30: tot je het uitzet of Kijkluister opnieuw start
    Q_PROPERTY(QString subSize READ subSize NOTIFY changed)               // small, normal, large, xlarge
    Q_PROPERTY(QString subColor READ subColor NOTIFY changed)             // white, yellow, green, cyan
    Q_PROPERTY(QString subBackground READ subBackground NOTIFY changed)   // none, half, black
    Q_PROPERTY(qreal subScale READ subScale NOTIFY changed)
    Q_PROPERTY(QColor subColorValue READ subColorValue NOTIFY changed)
    Q_PROPERTY(QColor subBackgroundValue READ subBackgroundValue NOTIFY changed)
    Q_PROPERTY(double recordingSpeed READ recordingSpeed WRITE setRecordingSpeed NOTIFY changed)
    Q_PROPERTY(double podcastSpeed READ podcastSpeed WRITE setPodcastSpeed NOTIFY changed)

public:
    explicit Playback(const QString &dataDir, QObject *parent = nullptr);
    static Playback *instance();

    bool loudness() const;
    void setLoudness(bool on);
    bool liveBuffer() const;
    void setLiveBuffer(bool on);
    bool dutchSubtitles() const;
    void setDutchSubtitles(bool on);
    // Welk ondertitelspoor moet aan? -1 = zo laten (uitgezet, Nederlands gesproken, geen Nederlandse, of staat al aan)
    Q_INVOKABLE int dutchTrack(const QStringList &audio, int activeAudio, const QStringList &subtitles, int activeSubtitle) const;
    static bool isDutchTrack(const QString &name);
    bool privateViewing() const { return m_private; }
    void setPrivateViewing(bool on);
    // Voor alles wat iets onthoudt (kijkgeschiedenis, Verder kijken, gezien, Vaak gebruikt)
    static bool isPrivate() { return instance() && instance()->m_private; }
    QString subSize() const;
    QString subColor() const;
    QString subBackground() const;
    qreal subScale() const;
    QColor subColorValue() const;
    QColor subBackgroundValue() const;
    // part: "size", "color" of "background"
    Q_INVOKABLE void setSubtitle(const QString &part, const QString &value);

    double recordingSpeed() const;
    void setRecordingSpeed(double speed);
    double podcastSpeed() const;
    void setPodcastSpeed(double speed);
    Q_INVOKABLE QVariantList speeds() const;
    // De volgende snelheid in de lijst; na de snelste weer de langzaamste
    Q_INVOKABLE double nextSpeed(double speed) const;
    Q_INVOKABLE static QString speedText(double speed);   // "1,25×"

    // Voorkeuren in mpc-hc64.ini zetten (vlak voor MPC-HC start)
    void applyToMpc(const QString &iniFile);
    // Regels in de sectie [Settings] vervangen of toevoegen; de rest en de codering blijven gelijk
    static QByteArray patchIni(const QByteArray &ini, const QList<QPair<QString, QString>> &values);
    Q_INVOKABLE bool selfTest();

Q_SIGNALS:
    void changed();

private:
    QString mpcSubtitleStyle() const;
    void set(const QString &key, const QVariant &value);

    QSettings m_settings;
    bool m_private = false;   // bewust niet bewaard
};
