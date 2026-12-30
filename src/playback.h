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
#include <QTimer>
#include <QVariantList>

class Playback : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool loudness READ loudness WRITE setLoudness NOTIFY changed)
    Q_PROPERTY(bool liveBuffer READ liveBuffer WRITE setLiveBuffer NOTIFY changed)   // voorraad voor live tv (livebuffer.cpp)
    Q_PROPERTY(int liveBufferSeconds READ liveBufferSeconds WRITE setLiveBufferSeconds NOTIFY changed)   // 3, 6 of 10
    Q_PROPERTY(bool dutchSubtitles READ dutchSubtitles WRITE setDutchSubtitles NOTIFY changed)   // 4.33: vanzelf aan bij een film die niet Nederlands gesproken is
    Q_PROPERTY(bool muteSubtitles READ muteSubtitles WRITE setMuteSubtitles NOTIFY changed)      // 4.33: geluid uit = ondertitels aan
    Q_PROPERTY(bool quiet READ quiet NOTIFY quietChanged)                    // het geluid staat uit en er moeten dus ondertitels bij
    Q_PROPERTY(bool watching READ watching WRITE setWatching NOTIFY changed) // er speelt beeld in Kijkluister zelf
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
    int liveBufferSeconds() const;
    void setLiveBufferSeconds(int seconds);
    bool dutchSubtitles() const;
    void setDutchSubtitles(bool on);
    // Welk ondertitelspoor moet aan? -1 = zo laten (uitgezet, Nederlands gesproken, geen Nederlandse, of staat al aan)
    Q_INVOKABLE int dutchTrack(const QStringList &audio, int activeAudio, const QStringList &subtitles, int activeSubtitle) const;
    static bool isDutchTrack(const QString &name);
    bool muteSubtitles() const;
    void setMuteSubtitles(bool on);
    bool quiet() const { return m_soundOff && muteSubtitles(); }
    bool watching() const { return m_watching; }
    void setWatching(bool on);
    // Gemeten door HomeBridge: gedempt of volume 0. Even wachten, want bij zachter en harder zetten kom je langs 0
    void setSoundOff(bool off);
    // Welk spoor moet aan als het geluid uit staat? -1 = zo laten (er staat er al een aan, of er is er geen)
    Q_INVOKABLE int muteTrack(const QStringList &subtitles, int activeSubtitle) const;
    // Alleen voor de zelftest: doen alsof het geluid uit of aan is; de echte stand telt dan niet meer
    Q_INVOKABLE void testSoundOff(bool off);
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
    void quietChanged();

private:
    void applySound(bool off);

    QString mpcSubtitleStyle() const;
    void set(const QString &key, const QVariant &value);

    QSettings m_settings;
    QTimer m_soundTimer;
    bool m_soundOff = false, m_soundWanted = false, m_soundTest = false, m_watching = false;
    bool m_private = false;   // bewust niet bewaard
};
