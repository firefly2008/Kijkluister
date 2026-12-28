// SPDX-License-Identifier: GPL-2.0-or-later
#include "timeshift.h"
#include "streamoptions.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>
#include <cmath>

#include "components.h"

namespace {
QString randomToken()
{
    return QString::number(QRandomGenerator::system()->generate64(), 16);
}
}

TimeShift::TimeShift(const QString &dataDir, QObject *parent)
    : QObject(parent)
    , m_dir(dataDir + QStringLiteral("/timeshift"))
{
    m_poll.setInterval(700);
    connect(&m_poll, &QTimer::timeout, this, &TimeShift::readList);
    // Resten van een vorige keer (bv. na een crash) opruimen
    QDir(m_dir).removeRecursively();
}

TimeShift::~TimeShift()
{
    stop();
}

double TimeShift::bufferedSeconds() const
{
    return m_segments.isEmpty() ? 0.0 : m_segments.last().start + m_segments.last().duration;
}

double TimeShift::bufferStart() const
{
    return m_segments.isEmpty() ? 0.0 : m_segments.first().start;
}

bool TimeShift::start(const QString &url)
{
    stop();
    const QString ffmpeg = Components::ffmpegPath();
    if (ffmpeg.isEmpty() || url.isEmpty()) {
        qWarning() << "TimeShift: no ffmpeg";
        return false;
    }
    QDir(m_dir).removeRecursively();
    QDir().mkpath(m_dir);

    m_server = new QTcpServer(this);
    if (!m_server->listen(QHostAddress::LocalHost, 0)) {
        qWarning() << "TimeShift: listen failed" << m_server->errorString();
        delete m_server;
        m_server = nullptr;
        return false;
    }
    connect(m_server, &QTcpServer::newConnection, this, &TimeShift::onConnection);
    m_token = randomToken();

    const QStringList args = QStringList{
        QStringLiteral("-hide_banner"), QStringLiteral("-loglevel"), QStringLiteral("warning"), QStringLiteral("-y")} + StreamOptions::ffmpegArgs(url) + QStringList{
        QStringLiteral("-reconnect"), QStringLiteral("1"), QStringLiteral("-reconnect_streamed"), QStringLiteral("1"),
        QStringLiteral("-reconnect_delay_max"), QStringLiteral("10"),
        QStringLiteral("-rw_timeout"), QStringLiteral("20000000"),
        // Alleen netwerkstromen, net als bij opnemen en de doorgifte
        QStringLiteral("-protocol_whitelist"), QString::fromLatin1(Components::kStreamProtocols),
        QStringLiteral("-i"), url,
        QStringLiteral("-map"), QStringLiteral("0:v?"), QStringLiteral("-map"), QStringLiteral("0:a?"),
        QStringLiteral("-c"), QStringLiteral("copy"),
        QStringLiteral("-f"), QStringLiteral("segment"),
        QStringLiteral("-segment_time"), QStringLiteral("2"),
        QStringLiteral("-segment_format"), QStringLiteral("mpegts"),
        QStringLiteral("-reset_timestamps"), QStringLiteral("0"),
        QStringLiteral("-segment_list"), QDir::toNativeSeparators(m_dir + QStringLiteral("/segments.csv")),
        QStringLiteral("-segment_list_type"), QStringLiteral("csv"),
        QDir::toNativeSeparators(m_dir + QStringLiteral("/seg%06d.ts")),
    };
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::readyRead, this, [this] {
        m_stderr = (m_stderr + m_process->readAll()).right(2000);
    });
    connect(m_process, &QProcess::finished, this, [this](int code) {
        qWarning().noquote() << "TimeShift: ffmpeg stopped" << code << QString::fromUtf8(m_stderr).trimmed().right(300);
        readList();
        // De opname is gestopt (stream weg); wat er al is blijft te bekijken
        Q_EMIT failed(QString::fromUtf8(m_stderr).trimmed().right(200));
    });
    m_process->start(ffmpeg, args);
    if (!m_process->waitForStarted(5000)) {
        qWarning() << "TimeShift: ffmpeg did not start";
        stop();
        return false;
    }
    m_segments.clear();
    m_sessions.clear();
    m_listOffset = 0;
    m_nextSeq = 0;
    m_poll.start();
    qInfo() << "TimeShift: started on port" << m_server->serverPort();
    Q_EMIT activeChanged();
    Q_EMIT bufferChanged();
    return true;
}

void TimeShift::stop()
{
    m_poll.stop();
    const bool was = m_process != nullptr;
    if (m_process) {
        m_process->disconnect(this);
        if (m_process->state() != QProcess::NotRunning) {
            m_process->kill();
            m_process->waitForFinished(2000);
        }
        m_process->deleteLater();
        m_process = nullptr;
    }
    if (m_server) {
        m_server->close();
        m_server->deleteLater();
        m_server = nullptr;
    }
    m_segments.clear();
    m_sessions.clear();
    QDir(m_dir).removeRecursively();
    if (was) {
        qInfo() << "TimeShift: stopped";
        Q_EMIT activeChanged();
        Q_EMIT bufferChanged();
    }
}

// segments.csv: één regel per afgerond stukje: "seg000001.ts,<begin>,<eind>" (tijden van de stream)
void TimeShift::readList()
{
    QFile f(m_dir + QStringLiteral("/segments.csv"));
    if (!f.open(QIODevice::ReadOnly) || f.size() <= m_listOffset) {
        return;
    }
    f.seek(m_listOffset);
    const QByteArray data = f.readAll();
    const int lastNl = data.lastIndexOf('\n');
    if (lastNl < 0) {
        return;
    }
    m_listOffset += lastNl + 1;
    bool added = false;
    for (const QByteArray &raw : data.left(lastNl).split('\n')) {
        const QList<QByteArray> parts = raw.trimmed().split(',');
        if (parts.size() < 3) {
            continue;
        }
        Segment s;
        s.file = QString::fromLatin1(parts.at(0)).remove(QLatin1Char('"'));
        const double begin = parts.at(1).toDouble();
        const double end = parts.at(2).toDouble();
        s.duration = end - begin;
        if (!(s.duration > 0.05 && s.duration < 30)) {
            s.duration = 2.0;   // rare tijden (sprong in de stream): gewoon doortellen
        }
        if (m_segments.isEmpty() && m_nextSeq == 0) {
            m_origin = begin;
        }
        s.start = m_segments.isEmpty() ? (m_nextSeq == 0 ? 0.0 : begin - m_origin) : m_segments.last().start + m_segments.last().duration;
        s.seq = m_nextSeq++;
        m_segments.append(s);
        added = true;
    }
    if (added) {
        prune();
        Q_EMIT bufferChanged();
    }
}

void TimeShift::prune()
{
    while (m_segments.size() > 2 && bufferedSeconds() - m_segments.first().start > kMaxSeconds) {
        QFile::remove(m_dir + QLatin1Char('/') + m_segments.first().file);
        m_segments.removeFirst();
    }
}

int TimeShift::indexForSeq(int seq) const
{
    if (m_segments.isEmpty()) {
        return -1;
    }
    const int i = seq - m_segments.first().seq;
    return i >= 0 && i < m_segments.size() ? i : -1;
}

double TimeShift::snap(double position) const
{
    for (const Segment &s : m_segments) {
        if (position < s.start + s.duration) {
            return qMax(s.start, 0.0);
        }
    }
    return m_segments.isEmpty() ? 0.0 : m_segments.last().start;
}

QString TimeShift::playUrl(double position)
{
    if (!m_server || m_segments.isEmpty()) {
        return {};
    }
    int seq = m_segments.last().seq;
    for (const Segment &s : m_segments) {
        if (position < s.start + s.duration) {
            seq = s.seq;
            break;
        }
    }
    if (m_sessions.size() > 20) {
        m_sessions.clear();
    }
    const QString id = randomToken();
    m_sessions.insert(id, Session{seq, false});
    qInfo() << "TimeShift: play from" << qRound(position) << "s of" << qRound(bufferedSeconds()) << "s";
    return QStringLiteral("http://127.0.0.1:%1/%2/%3/live.m3u8").arg(m_server->serverPort()).arg(m_token, id);
}

// Live HLS-lijst: de eerste keer alleen drie stukjes vanaf de gekozen plek (ffmpeg begint bij een live
// lijst drie stukjes voor het einde), daarna alles tot het nieuwste stukje.
QByteArray TimeShift::playlist(Session &session) const
{
    int first = indexForSeq(session.firstSeq);
    if (first < 0) {
        first = 0;   // oude stukjes al weg: begin bij het oudste
    }
    const int last = session.served ? int(m_segments.size()) - 1 : qMin(int(m_segments.size()) - 1, first + 2);
    session.served = true;
    double target = 2;
    for (int i = first; i <= last; ++i) {
        target = qMax(target, m_segments.at(i).duration);
    }
    QByteArray out = "#EXTM3U\n#EXT-X-VERSION:3\n";
    out += "#EXT-X-TARGETDURATION:" + QByteArray::number(int(std::ceil(target))) + "\n";
    out += "#EXT-X-MEDIA-SEQUENCE:" + QByteArray::number(m_segments.isEmpty() ? 0 : m_segments.at(first).seq) + "\n";
    for (int i = first; i <= last; ++i) {
        out += "#EXTINF:" + QByteArray::number(m_segments.at(i).duration, 'f', 3) + ",\n";
        out += "seg/" + m_segments.at(i).file.toLatin1() + "\n";
    }
    return out;
}

void TimeShift::onConnection()
{
    while (QTcpSocket *socket = m_server ? m_server->nextPendingConnection() : nullptr) {
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] { handle(socket); });
    }
}

void TimeShift::handle(QTcpSocket *socket)
{
    // Verzoek bijeen sparen tot de lege regel
    QByteArray request = socket->property("req").toByteArray() + socket->readAll();
    if (request.size() > 8192) {
        socket->abort();
        return;
    }
    if (!request.contains("\r\n\r\n")) {
        socket->setProperty("req", request);
        return;
    }
    socket->setProperty("req", QVariant());
    const QList<QByteArray> line = request.left(request.indexOf("\r\n")).split(' ');
    auto reply = [socket](const QByteArray &status, const QByteArray &type, const QByteArray &body) {
        QByteArray head = "HTTP/1.1 " + status + "\r\nContent-Type: " + type + "\r\nContent-Length: "
                          + QByteArray::number(body.size()) + "\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n";
        socket->write(head + body);
        socket->disconnectFromHost();
    };
    if (line.size() < 2 || line.at(0) != "GET") {
        reply("405 Method Not Allowed", "text/plain", "");
        return;
    }
    const QStringList parts = QUrl(QString::fromLatin1(line.at(1))).path().split(QLatin1Char('/'));
    // "", token, sessie, "live.m3u8"   of   "", token, sessie, "seg", bestand
    if (parts.size() < 4 || parts.at(1) != m_token || !m_sessions.contains(parts.at(2))) {
        reply("404 Not Found", "text/plain", "");
        return;
    }
    if (parts.size() == 4 && parts.at(3) == QLatin1String("live.m3u8")) {
        readList();
        reply("200 OK", "application/vnd.apple.mpegurl", playlist(m_sessions[parts.at(2)]));
        return;
    }
    static const QRegularExpression segName(QStringLiteral("^seg\\d{6}\\.ts$"));
    if (parts.size() == 5 && parts.at(3) == QLatin1String("seg") && segName.match(parts.at(4)).hasMatch()) {
        QFile f(m_dir + QLatin1Char('/') + parts.at(4));
        if (f.open(QIODevice::ReadOnly)) {
            reply("200 OK", "video/mp2t", f.readAll());
            return;
        }
    }
    reply("404 Not Found", "text/plain", "");
}
