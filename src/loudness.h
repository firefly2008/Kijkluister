// Gelijk volume (4.26) voor geluid dat Kijkluister zelf afspeelt (live tv, radio, podcasts).
// Meet hoe hard het geluid is en geeft een versterking (gain, hooguit 1) waarmee QML het volume vermenigvuldigt:
// harde reclame gaat snel zachter, na een hard stuk komt het geluid rustig terug. Omdat alles wat hard is
// zachter wordt, zijn stille stemmen bij hetzelfde tv-volume beter te verstaan.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QAudioBuffer>
#include <QObject>
#include <QPointer>

class QAudioBufferOutput;
class QMediaPlayer;

class LoudnessMeter : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *player READ player WRITE setPlayer NOTIFY playerChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(qreal gain READ gain NOTIFY gainChanged)

public:
    explicit LoudnessMeter(QObject *parent = nullptr);
    ~LoudnessMeter() override;

    QObject *player() const;
    void setPlayer(QObject *player);
    bool active() const { return m_active; }
    void setActive(bool active);
    qreal gain() const { return m_gain; }

    // Eén stukje geluid: niveau in dBFS en duur in seconden (los te testen)
    void feed(double levelDb, double seconds);
    Q_INVOKABLE static bool selfTest();

Q_SIGNALS:
    void playerChanged();
    void activeChanged();
    void gainChanged();

private:
    void attach();
    void reset();
    void measure(const QAudioBuffer &buffer);
    void setGain(qreal gain);

    QPointer<QMediaPlayer> m_player;
    QAudioBufferOutput *m_output = nullptr;
    bool m_active = true;
    double m_level = -27;
    qreal m_gain = 1;
};
