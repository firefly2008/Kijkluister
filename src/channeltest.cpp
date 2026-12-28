// SPDX-License-Identifier: GPL-2.0-or-later
#include "channeltest.h"

#include "components.h"
#include "streamoptions.h"

#include <QDateTime>
#include <QDebug>
#include <QProcess>
#include <QRegularExpression>
#include <QUrl>
#include <algorithm>

namespace {
constexpr int maxParallel = 4;          // over verschillende aanbieders
constexpr int restMs = 400;
constexpr int killMs = 15000;
}

ChannelTest::ChannelTest(IptvModel *iptv, QObject *parent)
    : QObject(parent)
    , m_iptv(iptv)
{
    m_tick.setInterval(100);
    connect(&m_tick, &QTimer::timeout, this, &ChannelTest::next);
}

ChannelTest::~ChannelTest()
{
    killAll(false);
}

int ChannelTest::countFor(const QString &scope, const QString &group) const
{
    return int(m_iptv->testItems(scope, group).size());
}

void ChannelTest::start(const QString &scope, const QString &group)
{
    stop();
    m_hosts.clear();
    m_awake.clear();
    m_finished = m_unavailable = false;
    m_working = m_dead = m_refused = m_silent = m_first = m_total = 0;
    m_activeMs = 0;
    m_current.clear();
    m_wakeOff = scope == QLatin1String("off");
    for (const IptvModel::TestItem &item : m_iptv->testItems(scope, group)) {
        m_hosts[QUrl(item.url).host()].queue.append({item.url, item.name});
        ++m_total;
    }
    if (m_total == 0) {
        Q_EMIT changed();
        return;
    }
    m_running = true;
    Q_EMIT changed();
    if (!Components::ffmpegPath().isEmpty()) {
        launch();
        return;
    }
    // Eerst ffmpeg ophalen (eenmalig)
    const int run = m_run;
    const auto ready = [this, run](bool ok) {
        if (run != m_run || !m_running) {
            return;
        }
        if (ok && !Components::ffmpegPath().isEmpty()) {
            launch();
        } else {
            m_running = false;
            m_unavailable = true;
            Q_EMIT changed();
        }
    };
    if (Components::instance()) {
        Components::instance()->ensure(Components::Ffmpeg, ready);
    } else {
        ready(false);
    }
}

void ChannelTest::launch()
{
    qInfo() << "Channel test: start" << m_total << "channels at" << m_hosts.size() << "server(s)";
    m_since = QDateTime::currentMSecsSinceEpoch();
    m_tick.start();
    next();
}

void ChannelTest::stop()
{
    if (!m_running) {
        return;
    }
    ++m_run;
    killAll(false);
    m_tick.stop();
    m_running = false;
    m_current.clear();
    qInfo() << "Channel test: stopped at" << m_first << "of" << m_total;
    // Alleen wat twee keer mislukte telt als dood; van de rest weten we het nog niet
    finish();
}

void ChannelTest::setHeld(bool held)
{
    if (held == m_held) {
        return;
    }
    m_held = held;
    if (m_running && m_tick.isActive()) {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (held) {
            // De verbinding meteen vrijgeven: die is nu nodig om te kijken of op te nemen
            killAll(true);
            m_activeMs += now - m_since;
            m_current.clear();
        } else {
            m_since = now;
            for (Host &h : m_hosts) {
                h.readyAt = now + 2000;
            }
        }
        qInfo() << "Channel test:" << (held ? "on hold" : "resumed");
    }
    Q_EMIT changed();
}

void ChannelTest::killAll(bool requeue)
{
    for (Host &h : m_hosts) {
        if (!h.process) {
            continue;
        }
        QProcess *p = h.process;
        h.process = nullptr;
        p->disconnect(this);
        connect(p, &QProcess::finished, p, &QObject::deleteLater);
        p->kill();
        if (requeue) {
            h.queue.prepend(h.item);
        }
    }
}

void ChannelTest::next()
{
    if (!m_running || m_held) {
        return;
    }
    int busy = 0;
    bool left = false;
    for (const Host &h : std::as_const(m_hosts)) {
        busy += h.process ? 1 : 0;
        left = left || h.process || !h.queue.isEmpty();
    }
    if (!left) {
        // Eerste ronde klaar: wat mislukte nog een keer proberen, het kan een hapering zijn geweest
        for (Host &h : m_hosts) {
            for (Item item : std::as_const(h.failed)) {
                item.again = true;
                h.queue.append(item);
                left = true;
            }
            h.failed.clear();
        }
        if (!left) {
            m_tick.stop();
            m_running = false;
            m_finished = true;
            m_current.clear();
            finish();
            return;
        }
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (Host &h : m_hosts) {
        if (busy >= maxParallel) {
            break;
        }
        if (!h.process && !h.queue.isEmpty() && h.readyAt <= now) {
            probe(h);
            ++busy;
        }
    }
}

void ChannelTest::probe(Host &host)
{
    host.item = host.queue.takeFirst();
    m_current = host.item.name;
    const QString name = QUrl(host.item.url).host();
    QStringList args{QStringLiteral("-hide_banner"), QStringLiteral("-nostdin")};
    if (host.item.url.startsWith(QLatin1String("http"), Qt::CaseInsensitive)) {
        args << StreamOptions::ffmpegArgs(host.item.url) << QStringLiteral("-rw_timeout") << QStringLiteral("10000000");
    }
    args << QStringLiteral("-protocol_whitelist") << QString::fromLatin1(Components::kStreamProtocols)
         << QStringLiteral("-analyzeduration") << QStringLiteral("4000000") << QStringLiteral("-i") << host.item.url;
    auto *p = new QProcess(this);
    host.process = p;
    p->setProcessChannelMode(QProcess::MergedChannels);
    connect(p, &QProcess::finished, this, [this, p, name] {
        const QString output = QString::fromUtf8(p->readAll());
        p->deleteLater();
        done(name, output);
    });
    connect(p, &QProcess::errorOccurred, this, [this, p, name](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) {
            return;
        }
        // ffmpeg zelf start niet: dan zegt dat niets over de zenders
        p->deleteLater();
        qWarning() << "Channel test: ffmpeg does not start";
        m_hosts[name].process = nullptr;
        stop();
        m_unavailable = true;
        Q_EMIT changed();
    });
    QTimer::singleShot(killMs, p, [p] { p->kill(); });
    p->start(Components::ffmpegPath(), args);
    Q_EMIT changed();
}

ChannelTest::Result ChannelTest::judge(const QString &output)
{
    static const QRegularExpression stream(QStringLiteral("Stream #\\d+:\\d+.*?: (?:Video|Audio): "));
    static const QRegularExpression size(QStringLiteral(": Video: .*?\\b(\\d{2,5})x(\\d{2,5})\\b"));
    static const QRegularExpression refusal(QStringLiteral("(?:HTTP error|Server returned) (?:401|403|429|45\\d|4XX)"));
    if (output.contains(stream)) {
        // HLS heeft vaak meer kwaliteiten: de beste telt
        int height = 0;
        for (auto it = size.globalMatch(output); it.hasNext();) {
            height = qMax(height, it.next().captured(2).toInt());
        }
        return {IptvModel::Works, height};
    }
    return {output.contains(refusal) ? IptvModel::Refused : IptvModel::Dead, 0};
}

void ChannelTest::done(const QString &hostName, const QString &output)
{
    Host &h = m_hosts[hostName];
    h.process = nullptr;
    h.readyAt = QDateTime::currentMSecsSinceEpoch() + restMs;
    const Result result = judge(output);
    if (!h.item.again) {
        ++m_first;
        ++h.tested;
    }
    if (result.state == IptvModel::Works) {
        ++h.answered;
        ++m_working;
        m_iptv->setChannelState(h.item.url, IptvModel::Works, result.height);
        if (m_wakeOff) {
            m_awake << h.item.url;
        }
    } else if (!h.item.again) {
        h.failed.append(h.item);
    } else {
        h.verdicts.insert(h.item.url, result.state);
        ++(result.state == IptvModel::Dead ? m_dead : m_refused);
    }
    Q_EMIT changed();
    next();
}

// Uitslagen verwerken. Antwoordt van een aanbieder helemaal niets, dan ligt hij er zelf uit (of je internet):
// dat zegt niets over de losse zenders, dus dan heet er niets dood.
void ChannelTest::finish()
{
    int answered = 0;
    for (const Host &h : std::as_const(m_hosts)) {
        answered += h.answered;
    }
    for (const Host &h : std::as_const(m_hosts)) {
        const bool silent = h.answered == 0 && (h.tested >= 3 || (answered == 0 && m_first >= 3));
        if (silent && !h.verdicts.isEmpty()) {
            ++m_silent;
        }
        for (auto it = h.verdicts.constBegin(); it != h.verdicts.constEnd(); ++it) {
            IptvModel::State state = it.value();
            if (silent && state == IptvModel::Dead) {
                state = IptvModel::Refused;
                --m_dead;
                ++m_refused;
            }
            m_iptv->setChannelState(it.key(), state, 0);
        }
    }
    m_hosts.clear();
    if (!m_awake.isEmpty()) {
        m_iptv->setChannelsOff(m_awake, false);
    }
    m_iptv->statesReady();
    qInfo() << "Channel test: result" << m_working << "ok" << m_dead << "dead" << m_refused << "refused" << m_silent << "silent server(s)";
    Q_EMIT changed();
    Q_EMIT completed();
}

int ChannelTest::minutesLeft() const
{
    // De drukste aanbieder bepaalt hoe lang het duurt
    qsizetype longest = 0;
    qsizetype all = 0;
    for (const Host &h : m_hosts) {
        longest = qMax(longest, h.queue.size());
        all += h.queue.size();
    }
    longest = qMax(longest, all / maxParallel);
    const qint64 active = m_activeMs + (m_running && !m_held && m_since > 0 ? QDateTime::currentMSecsSinceEpoch() - m_since : 0);
    double each = 4.0;      // seconden per zender, tot we het beter weten
    if (m_first >= 5 && active > 0 && !m_hosts.isEmpty()) {
        each = active / 1000.0 / m_first * qMin<qsizetype>(m_hosts.size(), maxParallel);
    }
    return int(longest * each / 60 + 0.99);
}

bool ChannelTest::selfTest()
{
    const Result hd = judge(QStringLiteral("  Stream #0:0[0x100]: Video: h264 (High) ([27][0][0][0] / 0x001B), yuv420p(tv, bt709), 1920x1080 [SAR 1:1 DAR 16:9], 25 fps\n"
                                           "  Stream #0:1[0x101](dut): Audio: aac (LC), 48000 Hz, stereo\nAt least one output file must be specified"));
    const Result radio = judge(QStringLiteral("  Stream #0:0: Audio: mp3, 44100 Hz, stereo"));
    const Result gone = judge(QStringLiteral("[http @ 0x1] HTTP error 404 Not Found\nError opening input: Server returned 404 Not Found"));
    const Result busy = judge(QStringLiteral("[http @ 0x1] HTTP error 403 Forbidden\nError opening input: Server returned 403 Forbidden (access denied)"));
    const Result multi = judge(QStringLiteral("  Stream #0:0: Video: h264 (Main), yuv420p, 640x360, 25 fps\n  Stream #0:2: Video: h264 (High), yuv420p, 1280x720, 50 fps"));
    return hd.state == IptvModel::Works && hd.height == 1080 && radio.state == IptvModel::Works && radio.height == 0 && gone.state == IptvModel::Dead
           && busy.state == IptvModel::Refused && multi.height == 720 && judge(QString()).state == IptvModel::Dead;
}
