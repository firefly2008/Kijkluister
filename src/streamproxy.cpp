// SPDX-License-Identifier: GPL-2.0-or-later
#include "streamproxy.h"

#include <QDebug>
#include <QFileInfo>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTcpSocket>

#include "streamoptions.h"

namespace {
constexpr qint64 kBuffer = 4 * 1024 * 1024;
}

StreamProxyWorker::StreamProxyWorker()
    : m_server(this)
    , m_network(this)
{
    connect(&m_server, &QTcpServer::newConnection, this, &StreamProxyWorker::onConnection);
}

StreamProxyWorker::~StreamProxyWorker()
{
    stop();
}

StreamProxy::StreamProxy(QObject *parent)
    : QObject(parent)
    , m_worker(new StreamProxyWorker)
{
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    m_thread.start();
}

StreamProxy::~StreamProxy()
{
    m_thread.quit();
    m_thread.wait();
}

QString StreamProxy::serve(const QString &url)
{
    QString address;
    QMetaObject::invokeMethod(m_worker, [this, url] { return m_worker->serve(url); }, Qt::BlockingQueuedConnection, &address);
    return address;
}

void StreamProxy::stop()
{
    QMetaObject::invokeMethod(m_worker, [this] { m_worker->stop(); }, Qt::QueuedConnection);
}

QString StreamProxyWorker::serve(const QString &url)
{
    const QUrl target(url);
    if (target.scheme() != QLatin1String("http") && target.scheme() != QLatin1String("https")) {
        return {};
    }
    closeAll();
    if (!m_server.isListening() && !m_server.listen(QHostAddress::LocalHost, 0)) {
        qWarning() << "StreamProxy: listen failed" << m_server.errorString();
        return {};
    }
    // Onraadbaar adres: andere programma's op deze pc kunnen niet meekijken op het abonnement
    quint32 random[4];
    QRandomGenerator::system()->fillRange(random);
    m_token = QByteArray(reinterpret_cast<const char *>(random), sizeof(random)).toHex();
    static const QRegularExpression simple(QStringLiteral("^[A-Za-z0-9]{1,5}$"));
    const QString suffix = QFileInfo(target.path()).suffix();
    m_path = "/" + m_token + "/video." + (simple.match(suffix).hasMatch() ? suffix.toLatin1() : QByteArray("mp4"));
    m_target = target;
    return QStringLiteral("http://127.0.0.1:%1%2").arg(m_server.serverPort()).arg(QString::fromLatin1(m_path));
}

void StreamProxyWorker::stop()
{
    m_target.clear();
    m_path.clear();
    closeAll();
    m_server.close();
}

void StreamProxyWorker::closeAll()
{
    const auto sockets = m_server.findChildren<QTcpSocket *>();
    for (QTcpSocket *socket : sockets) {
        socket->abort();
    }
}

void StreamProxyWorker::onConnection()
{
    while (QTcpSocket *socket = m_server.nextPendingConnection()) {
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] { onRequest(socket); });
    }
}

void StreamProxyWorker::onRequest(QTcpSocket *socket)
{
    if (socket->property("started").toBool()) {
        socket->readAll();
        return;
    }
    QByteArray head = socket->property("head").toByteArray() + socket->readAll();
    if (head.size() > 16384) {
        socket->abort();
        return;
    }
    const qsizetype end = head.indexOf("\r\n\r\n");
    if (end < 0) {
        socket->setProperty("head", head);
        return;
    }
    socket->setProperty("started", true);
    const QList<QByteArray> lines = head.left(end).split('\n');
    const QList<QByteArray> first = lines.first().trimmed().split(' ');
    const bool headOnly = first.value(0) == "HEAD";
    if (m_path.isEmpty() || first.value(1) != m_path || (!headOnly && first.value(0) != "GET")) {
        socket->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        socket->disconnectFromHost();
        return;
    }
    QNetworkRequest request(m_target);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    request.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    request.setRawHeader("User-Agent", StreamOptions::defaultUserAgent());
    request.setRawHeader("Accept-Encoding", "identity");
    for (const QByteArray &line : lines) {
        if (line.toLower().startsWith("range:")) {
            request.setRawHeader("Range", line.mid(6).trimmed());
        }
    }
    QNetworkReply *reply = headOnly ? m_network.head(request) : m_network.get(request);
    reply->setParent(socket);   // verdwijnt de speler, dan ook meteen de verbinding met de aanbieder
    reply->setReadBufferSize(kBuffer);
    connect(socket, &QTcpSocket::disconnected, reply, [reply] { reply->abort(); });
    const auto sendHead = [socket, reply] {
        if (socket->property("sent").toBool()) {
            return;
        }
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status >= 300 && status < 400) {
            return;   // doorverwijzing: het echte antwoord komt nog
        }
        socket->setProperty("sent", true);
        QByteArray out = "HTTP/1.1 " + QByteArray::number(status > 0 ? status : 502) + (status >= 200 && status < 300 ? " OK" : " Error") + "\r\n";
        for (const char *name : {"Content-Type", "Content-Length", "Content-Range", "Accept-Ranges"}) {
            if (const QByteArray value = reply->rawHeader(name); !value.isEmpty()) {
                out += QByteArray(name) + ": " + value + "\r\n";
            }
        }
        socket->write(out + "Connection: close\r\n\r\n");
    };
    connect(reply, &QNetworkReply::metaDataChanged, socket, sendHead);
    connect(reply, &QNetworkReply::readyRead, socket, [this, socket, reply, sendHead] { sendHead(); pump(socket, reply); });
    connect(socket, &QTcpSocket::bytesWritten, reply, [this, socket, reply] { pump(socket, reply); });
    connect(reply, &QNetworkReply::finished, socket, [this, socket, reply, sendHead] {
        if (reply->error() != QNetworkReply::NoError && reply->error() != QNetworkReply::OperationCanceledError) {
            qWarning().noquote() << "StreamProxy:" << reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() << reply->error();
        }
        sendHead();
        pump(socket, reply);
    });
}

// Niet sneller ophalen dan de speler leest: anders staat een hele film in het geheugen
void StreamProxyWorker::pump(QTcpSocket *socket, QNetworkReply *reply)
{
    if (socket->state() != QAbstractSocket::ConnectedState) {
        return;
    }
    while (reply->isOpen() && reply->bytesAvailable() > 0 && socket->bytesToWrite() < kBuffer) {
        const QByteArray data = reply->read(256 * 1024);
        if (data.isEmpty()) {
            break;
        }
        socket->write(data);
    }
    if (reply->isFinished() && reply->bytesAvailable() == 0 && socket->bytesToWrite() == 0) {
        socket->disconnectFromHost();
    }
}
