// SPDX-License-Identifier: GPL-2.0-or-later
#include "loudness.h"

#include <QAudioBufferOutput>
#include <QAudioFormat>
#include <QDebug>
#include <QMediaPlayer>

#include <algorithm>
#include <cmath>

namespace {
constexpr double kTarget = -27;     // dBFS: hier blijft gewoon gesproken tv-geluid ongeveer op zitten
constexpr double kDeepest = -18;    // zoveel dB zachter kan het hooguit worden
constexpr double kSilence = -50;    // stilte telt niet mee: anders springt het geluid na een pauze omhoog
constexpr double kAttack = 0.35;    // seconden om op hard geluid te reageren
constexpr double kRelease = 7;      // seconden om weer harder te worden
}

LoudnessMeter::LoudnessMeter(QObject *parent)
    : QObject(parent)
{
}

LoudnessMeter::~LoudnessMeter()
{
    if (m_player && m_output) {
        m_player->setAudioBufferOutput(nullptr);
    }
}

QObject *LoudnessMeter::player() const
{
    return m_player;
}

void LoudnessMeter::setPlayer(QObject *player)
{
    auto *media = qobject_cast<QMediaPlayer *>(player);
    if (media == m_player) {
        return;
    }
    if (m_player && m_output) {
        m_player->setAudioBufferOutput(nullptr);
    }
    if (m_player) {
        m_player->disconnect(this);
    }
    m_player = media;
    if (media) {
        // Andere zender: opnieuw beginnen met meten
        connect(media, &QMediaPlayer::sourceChanged, this, &LoudnessMeter::reset);
    }
    attach();
    Q_EMIT playerChanged();
}

void LoudnessMeter::setActive(bool active)
{
    if (active == m_active) {
        return;
    }
    m_active = active;
    attach();
    Q_EMIT activeChanged();
}

void LoudnessMeter::attach()
{
    reset();
    if (!m_player) {
        return;
    }
    if (m_active && !m_output) {
        QAudioFormat format;
        format.setSampleRate(48000);
        format.setChannelCount(1);
        format.setSampleFormat(QAudioFormat::Float);
        m_output = new QAudioBufferOutput(format, this);
        connect(m_output, &QAudioBufferOutput::audioBufferReceived, this, &LoudnessMeter::measure);
    }
    m_player->setAudioBufferOutput(m_active ? m_output : nullptr);
}

void LoudnessMeter::reset()
{
    m_level = kTarget;
    setGain(1);
}

void LoudnessMeter::setGain(qreal gain)
{
    if (std::abs(gain - m_gain) > 0.004 || (gain == 1 && m_gain != 1)) {
        m_gain = gain;
        Q_EMIT gainChanged();
    }
}

void LoudnessMeter::measure(const QAudioBuffer &buffer)
{
    const qsizetype count = buffer.sampleCount();
    if (!m_active || count <= 0 || buffer.format().sampleFormat() != QAudioFormat::Float) {
        return;
    }
    const float *samples = buffer.constData<float>();
    double sum = 0;
    for (qsizetype i = 0; i < count; ++i) {
        sum += double(samples[i]) * samples[i];
    }
    feed(10 * std::log10(std::max(sum / double(count), 1e-10)), double(buffer.duration()) / 1e6);
}

void LoudnessMeter::feed(double levelDb, double seconds)
{
    if (levelDb < kSilence || seconds <= 0) {
        return;
    }
    const double tau = levelDb > m_level ? kAttack : kRelease;
    m_level += (levelDb - m_level) * (1 - std::exp(-seconds / tau));
    setGain(std::pow(10, std::clamp(kTarget - m_level, kDeepest, 0.0) / 20));
}

bool LoudnessMeter::selfTest()
{
    LoudnessMeter m;
    const auto play = [&m](double db, double seconds) {
        for (double t = 0; t < seconds; t += 0.02) {
            m.feed(db, 0.02);
        }
        return db + 20 * std::log10(m.gain());   // zo hard komt het eruit
    };
    const double speech = play(-28, 10);
    const double advert = play(-14, 2);
    play(-80, 5);
    const double held = m.gain();
    const double after = play(-28, 30);
    qInfo() << "Loudness" << speech << advert << held << after;
    return std::abs(speech + 28) < 0.5 && std::abs(advert - kTarget) < 1 && held < 0.4 && std::abs(after + 28) < 0.5;
}
