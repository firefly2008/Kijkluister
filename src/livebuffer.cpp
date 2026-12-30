// SPDX-License-Identifier: GPL-2.0-or-later
#include "livebuffer.h"

#include <QDebug>
#include <QFileInfo>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QTcpSocket>

#include <algorithm>

#include "streamoptions.h"

namespace {
constexpr int kPacket = 188;
constexpr qint64 kGap = 1000;                // ms zonder gegevens = een hapering bij de aanbieder
constexpr qint64 kHoldExtra = 1000;          // ms: komt de voorraad niet op tijd binnen, dan hoe dan ook beginnen
constexpr qint64 kGiveUpExtra = 5000;        // ms zonder gegevens, boven op de voorraad: verbinding sluiten, IptvScreen zoekt dan verder
constexpr qint64 kReadBuffer = 8 * 1024 * 1024;
constexpr qint64 kMaxWaiting = 96 * 1024 * 1024;   // speler staat stil: niet eindeloos blijven ophalen

// Leeg pakketje (PID 0x1FFF): de speler slaat het over, maar houdt de verbinding open (hij geeft het na 5 s op)
QByteArray nullPacket()
{
    QByteArray p(kPacket, char(0xff));
    p[0] = 0x47;
    p[1] = 0x1f;
    p[2] = char(0xff);
    p[3] = 0x10;
    return p;
}
}

void TsClock::feed(const char *packet)
{
    const auto *p = reinterpret_cast<const uchar *>(packet);
    const int pid = (p[1] & 0x1f) << 8 | p[2];
    const bool has = (p[3] & 0x20) && p[4] >= 7 && (p[5] & 0x10);
    if (!has || (m_pid >= 0 && pid != m_pid && m_without < 20000)) {
        ++m_without;
        return;
    }
    const quint64 base = quint64(p[6]) << 25 | quint64(p[7]) << 17 | quint64(p[8]) << 9 | quint64(p[9]) << 1 | p[10] >> 7;
    const double now = double(base) / 90000;
    // Sprong in de klok (reclameblok, nieuwe begintijd) of een andere klok: niet meetellen
    if (pid == m_pid && m_last >= 0 && now > m_last && now - m_last < 5) {
        m_seconds += now - m_last;
    }
    m_pid = pid;
    m_last = now;
    m_without = 0;
}

LiveFeed::LiveFeed(QTcpSocket *socket, QNetworkAccessManager *network, const QUrl &target, int seconds)
    : QObject(socket)
    , m_socket(socket)
    , m_target(target)
    , m_seconds(seconds)
{
    QNetworkRequest request(target);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    request.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    request.setRawHeader("User-Agent", StreamOptions::defaultUserAgent());
    request.setRawHeader("Accept-Encoding", "identity");
    m_reply = network->get(request);
    m_reply->setParent(this);   // stopt de speler, dan ook meteen de verbinding met de aanbieder
    m_reply->setReadBufferSize(kReadBuffer);
    connect(m_reply, &QNetworkReply::readyRead, this, &LiveFeed::onData);
    connect(m_reply, &QNetworkReply::finished, this, &LiveFeed::onFinished);
    connect(m_socket, &QTcpSocket::bytesWritten, this, &LiveFeed::onData);
    connect(m_socket, &QTcpSocket::disconnected, m_reply, &QNetworkReply::abort);
    m_total.start();
    m_sinceReport.start();
    m_timer.setInterval(250);
    connect(&m_timer, &QTimer::timeout, this, &LiveFeed::tick);
    m_timer.start();
}

LiveFeed::~LiveFeed()
{
    m_reply->disconnect(this);
    m_socket->disconnect(this);
    if (m_kind == Kind::Ts) {
        qInfo().noquote() << "LiveBuffer: closed after" << m_total.elapsed() / 1000 << "s, gaps" << m_gaps << "longest"
                          << QString::number(double(m_longestGap) / 1000, 'f', 1) << "s, ran dry" << m_dry;
    }
}

void LiveFeed::sendHead(const QByteArray &status)
{
    if (!m_headSent) {
        m_headSent = true;
        m_socket->write("HTTP/1.1 " + status + "\r\nContent-Type: video/mp2t\r\nConnection: close\r\n\r\n");
        m_sinceWrite.start();
    }
}

void LiveFeed::sendDirect()
{
    m_headSent = true;
    m_done = true;
    m_timer.stop();
    m_reply->disconnect(this);
    m_reply->abort();   // eerst los: veel abonnementen staan één verbinding toe
    m_socket->write("HTTP/1.1 302 Found\r\nLocation: " + m_target.toEncoded() + "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
    m_socket->disconnectFromHost();
}

double LiveFeed::stock() const
{
    return m_clock.seconds() - m_mediaAtHold - (m_sincePlay.isValid() ? double(m_sincePlay.elapsed()) / 1000 : 0);
}

void LiveFeed::hold()
{
    m_holding = true;
    m_mediaAtHold = m_clock.seconds();
    m_sincePlay.invalidate();
    m_sinceHold.start();
}

void LiveFeed::release()
{
    m_holding = false;
    m_sincePlay.start();
    if (!m_held.isEmpty()) {
        m_socket->write(m_held);
        m_held.clear();
        m_sinceWrite.start();
    }
}

void LiveFeed::onData()
{
    if (m_done || m_socket->state() != QAbstractSocket::ConnectedState || !m_reply->isOpen()
        || m_socket->bytesToWrite() + m_held.size() > kMaxWaiting) {
        return;
    }
    const QByteArray data = m_reply->readAll();
    if (data.isEmpty()) {
        return;
    }
    const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status < 200 || status >= 300) {
        return;   // tekst bij een fout; onFinished meldt de fout zelf
    }
    if (m_sinceData.isValid() && m_sinceData.elapsed() >= kGap) {
        const qint64 gap = m_sinceData.elapsed();
        m_longestGap = std::max(m_longestGap, gap);
        m_lastGapAt = m_total.elapsed();
        if (++m_gaps <= 50) {
            qInfo().noquote() << "LiveBuffer: provider silent for" << QString::number(double(gap) / 1000, 'f', 1) << "s";
        }
    }
    m_sinceData.start();
    m_in += data;
    m_received += data.size();

    if (m_kind == Kind::Unknown) {
        // Een lijst (HLS) heeft zelf al voorraad en verwijst naar andere adressen; een bestand met een vaste
        // lengte moet kunnen spoelen. Die opent de speler rechtstreeks.
        const QByteArray type = m_reply->rawHeader("Content-Type").toLower();
        if (type.contains("mpegurl") || m_in.left(16).contains("#EXTM3U")
            || m_reply->header(QNetworkRequest::ContentLengthHeader).toLongLong() > 0) {
            sendDirect();
            return;
        }
        if (m_in.size() < 2 * kPacket + 1) {
            return;
        }
        m_kind = m_in.at(0) == 0x47 && m_in.at(kPacket) == 0x47 && m_in.at(2 * kPacket) == 0x47 ? Kind::Ts : Kind::Other;
        sendHead("200 OK");
        if (m_kind == Kind::Ts) {
            hold();
        } else {
            m_holding = false;
        }
    }
    if (m_kind == Kind::Other) {
        m_socket->write(m_in);
        m_in.clear();
        return;
    }
    // Voorraad op? Alleen als de speler ook echt alles al heeft
    if (!m_holding && m_clock.seconds() > 0 && stock() < 0 && m_socket->bytesToWrite() == 0) {
        if (++m_dry <= 50) {
            qWarning() << "LiveBuffer: ran dry, filling up again" << m_dry;
        }
        hold();
    }
    takePackets();
    if (m_holding && stock() >= m_seconds) {
        if (m_dry == 0) {
            qInfo().noquote() << "LiveBuffer: ready after" << QString::number(double(m_total.elapsed()) / 1000, 'f', 1) << "s";
        }
        release();
    }
}

// Alleen hele pakketjes doorgeven, zodat er een leeg pakketje tussen past
void LiveFeed::takePackets()
{
    QByteArray out;
    qsizetype at = 0;
    while (m_in.size() - at >= kPacket) {
        if (m_in.at(at) != 0x47) {
            const qsizetype next = m_in.indexOf(char(0x47), at + 1);
            at = next < 0 ? m_in.size() : next;   // spoor kwijt: door naar het volgende begin
            continue;
        }
        m_clock.feed(m_in.constData() + at);
        out.append(m_in.constData() + at, kPacket);
        at += kPacket;
    }
    m_in.remove(0, at);
    if (out.isEmpty()) {
        return;
    }
    if (m_holding) {
        m_held += out;
    } else {
        m_socket->write(out);
        m_sinceWrite.start();
    }
}

void LiveFeed::report()
{
    const double seconds = double(m_sinceReport.restart()) / 1000;
    const double now = double(m_received - m_reported) * 8 / std::max(0.1, seconds);
    m_reported = m_received;
    m_rate = m_rate > 0 ? m_rate * 0.7 + now * 0.3 : now;
    Q_EMIT stats({{QStringLiteral("rate"), m_rate}, {QStringLiteral("stock"), m_kind == Kind::Ts ? std::max(0.0, stock()) : -1.0}, {QStringLiteral("holding"), m_holding},
                  {QStringLiteral("silent"), m_sinceData.isValid() ? m_sinceData.elapsed() : 0}, {QStringLiteral("gaps"), m_gaps}, {QStringLiteral("longest"), m_longestGap},
                  {QStringLiteral("lastGap"), m_lastGapAt < 0 ? -1 : m_total.elapsed() - m_lastGapAt}, {QStringLiteral("dry"), m_dry}, {QStringLiteral("seconds"), m_total.elapsed() / 1000}});
}

void LiveFeed::tick()
{
    if (m_kind == Kind::Unknown || m_done) {
        return;
    }
    if (m_sinceReport.elapsed() >= 1000) {
        report();
    }
    if (m_kind == Kind::Ts) {
        // Traag begin, of een stroom zonder klok: niet blijven wachten
        if (m_holding && m_sinceHold.elapsed() >= m_seconds * 1000 + kHoldExtra) {
            release();
        }
        if (m_sinceWrite.elapsed() >= 1000 && m_socket->bytesToWrite() == 0) {
            m_socket->write(nullPacket());
            m_sinceWrite.start();
        }
    }
    // Staat de speler stil, dan lezen we zelf niet: dat is geen storing van de aanbieder
    if (m_sinceData.elapsed() >= m_seconds * 1000 + kGiveUpExtra && m_socket->bytesToWrite() == 0) {
        qWarning() << "LiveBuffer: provider stopped sending";
        m_done = true;
        m_reply->abort();
        if (m_holding) {
            release();
        }
        m_socket->disconnectFromHost();
    }
}

void LiveFeed::onFinished()
{
    if (m_done || m_socket->state() != QAbstractSocket::ConnectedState) {
        return;   // de speler is zelf gestopt
    }
    onData();   // het laatste stukje
    if (m_done) {
        return;
    }
    m_done = true;
    m_timer.stop();
    if (!m_headSent) {
        const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto error = m_reply->error();
        qWarning() << "LiveBuffer: not opened" << status << error;
        if (status >= 400) {
            sendHead(QByteArray::number(status) + " Error");
        } else if (status == 0 && (error == QNetworkReply::ProtocolFailure || error == QNetworkReply::SslHandshakeFailedError
                                   || error == QNetworkReply::ProtocolUnknownError)) {
            // Antwoord of certificaat dat Qt niet accepteert, maar de speler misschien wel
            sendDirect();
            return;
        } else {
            sendHead("502 Error");
        }
    } else if (m_holding) {
        release();
    }
    m_socket->disconnectFromHost();   // stuurt eerst nog weg wat er klaarstaat
}

LiveBufferWorker::LiveBufferWorker()
    : m_server(this)
    , m_network(this)
{
    connect(&m_server, &QTcpServer::newConnection, this, &LiveBufferWorker::onConnection);
}

LiveBufferWorker::~LiveBufferWorker()
{
    stop();
}

QString LiveBufferWorker::serve(const QString &url, int seconds)
{
    const QUrl target(url);
    if (target.scheme() != QLatin1String("http") && target.scheme() != QLatin1String("https")) {
        return {};
    }
    const QString suffix = QFileInfo(target.path()).suffix().toLower();
    if (!suffix.isEmpty() && suffix != QLatin1String("ts") && suffix != QLatin1String("mpegts")) {
        return {};
    }
    closeAll();
    if (!m_server.isListening() && !m_server.listen(QHostAddress::LocalHost, 0)) {
        qWarning() << "LiveBuffer: listen failed" << m_server.errorString();
        return {};
    }
    // Onraadbaar adres: andere programma's op deze pc kunnen niet meekijken op het abonnement
    quint32 random[4];
    QRandomGenerator::system()->fillRange(random);
    m_path = "/" + QByteArray(reinterpret_cast<const char *>(random), sizeof(random)).toHex() + "/live.ts";
    m_target = target;
    m_seconds = seconds;
    return QStringLiteral("http://127.0.0.1:%1%2").arg(m_server.serverPort()).arg(QString::fromLatin1(m_path));
}

void LiveBufferWorker::stop()
{
    m_target.clear();
    m_path.clear();
    closeAll();
    m_server.close();
}

void LiveBufferWorker::closeAll()
{
    const auto sockets = m_server.findChildren<QTcpSocket *>();
    for (QTcpSocket *socket : sockets) {
        socket->abort();
    }
}

void LiveBufferWorker::onConnection()
{
    while (QTcpSocket *socket = m_server.nextPendingConnection()) {
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] { onRequest(socket); });
    }
}

void LiveBufferWorker::onRequest(QTcpSocket *socket)
{
    if (socket->property("started").toBool()) {
        socket->readAll();
        return;
    }
    const QByteArray head = socket->property("head").toByteArray() + socket->readAll();
    if (head.size() > 16384) {
        socket->abort();
        return;
    }
    if (!head.contains("\r\n\r\n")) {
        socket->setProperty("head", head);
        return;
    }
    socket->setProperty("started", true);
    const QList<QByteArray> first = head.left(head.indexOf("\r\n")).split(' ');
    if (m_path.isEmpty() || first.value(1) != m_path || first.value(0) != "GET") {
        socket->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        socket->disconnectFromHost();
        return;
    }
    connect(new LiveFeed(socket, &m_network, m_target, m_seconds), &LiveFeed::stats, this, &LiveBufferWorker::stats);
}

LiveBuffer::LiveBuffer(QObject *parent)
    : QObject(parent)
    , m_worker(new LiveBufferWorker)
{
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(m_worker, &LiveBufferWorker::stats, this, &LiveBuffer::setStats);
    m_thread.start();
}

LiveBuffer::~LiveBuffer()
{
    m_thread.quit();
    m_thread.wait();
}

QString LiveBuffer::serve(const QString &url, int seconds)
{
    setStats({});
    QString address;
    QMetaObject::invokeMethod(m_worker, [this, url, seconds] { return m_worker->serve(url, seconds); }, Qt::BlockingQueuedConnection, &address);
    return address;
}

void LiveBuffer::setStats(const QVariantMap &values)
{
    if (values != m_stats) {
        m_stats = values;
        Q_EMIT statsChanged();
    }
}

void LiveBuffer::stop()
{
    setStats({});
    QMetaObject::invokeMethod(m_worker, [this] { m_worker->stop(); }, Qt::QueuedConnection);
}
