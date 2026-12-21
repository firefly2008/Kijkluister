// Beeldfrequentie aanpassen aan de video (4.24) en de pc wekken voor de wekradio (4.24).
//
// Beeldfrequentie: speelt een zender of film met 25 of 50 beelden per seconde, dan zet Kijkluister
// het scherm (tijdelijk, CDS_FULLSCREEN) op 50 Hz; 23,976/24 -> 24 Hz (Windows: 23 = 23,976);
// 29,97/30/60 -> 60 Hz. Na afloop terug naar de stand uit de Windows-instellingen.
// Wekken: een Windows-wektimer (SetWaitableTimer met fResume) haalt de pc uit de slaapstand;
// daarna houdt Kijkluister het scherm aan zolang de wekradio speelt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

class DisplayMode : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool changed READ changed NOTIFY changedChanged)

public:
    explicit DisplayMode(QObject *parent = nullptr);
    ~DisplayMode() override;
    static DisplayMode *instance();

    bool changed() const { return !m_device.isEmpty(); }

    // Frequenties (Hz) die het scherm van Kijkluister bij de huidige resolutie kan
    Q_INVOKABLE QVariantList refreshRates() const;
    Q_INVOKABLE int currentRate() const;
    // Beste frequentie voor deze beelden per seconde (0 = niets passends of al goed)
    Q_INVOKABLE int pickRefreshRate(double fps) const;
    // Instelling aan? (Instellingen → Geluid en apparaten → Beeldfrequentie aanpassen)
    Q_INVOKABLE bool enabled() const;
    // Past de frequentie aan als de instelling aan staat; true als er iets veranderd is
    Q_INVOKABLE bool match(double fps);
    Q_INVOKABLE void restore();
    // Beelden per seconde van een bestand (ffmpeg -i), 0 als onbekend
    static double probeFps(const QString &path);

    // Wekradio: pc wekken op dit moment (seconden sinds 1970); 0 = wektimer uit
    Q_INVOKABLE bool scheduleWake(double epochSeconds);
    // Scherm en pc wakker houden (aan tijdens de wekradio)
    Q_INVOKABLE void keepAwake(bool on);

Q_SIGNALS:
    void changedChanged();

private:
    QString screenDevice() const;
    QString m_device;     // scherm waarvan we de frequentie hebben veranderd
    void *m_wakeTimer = nullptr;
};
