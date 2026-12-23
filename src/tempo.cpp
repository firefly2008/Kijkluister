// SPDX-License-Identifier: GPL-2.0-or-later
#include "tempo.h"

#include <QDebug>
#include <QHostAddress>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>

#include "components.h"

namespace {
constexpr qint64 kBuffer = 256 * 1024;   // meer niet vooruit rekenen: ffmpeg wacht tot de speler iets ophaalt
}

Tempo::Tempo(QObject *parent)
    : QObject(parent)
{
}

Tempo::~Tempo()
{
    stop();
}

QString Tempo::start(const QString &url, double fromSeconds, double rate)
{
    stop();
    const QString ffmpeg = Components::ffmpegPath();
    const QString scheme = QUrl(url).scheme();
    if (ffmpeg.isEmpty() || (scheme != QLatin1String("http") && scheme != QLatin1String("https"))) {
        return {};
    }
    m_input = new QTcpServer(this);
    m_output = new QTcpServer(this);
    if (!m_input->listen(QHostAddress::LocalHost) || !m_output->listen(QHostAddress::LocalHost)) {
        stop();
        return {};
    }
    connect(m_input, &QTcpServer::newConnection, this, [this] {
        QTcpSocket *s = m_input->nextPendingConnection();
        if (m_from) {
            delete s;
            return;
        }
        m_from = s;
        s->setParent(this);
        s->setReadBufferSize(kBuffer);
        connect(s, &QTcpSocket::readyRead, this, &Tempo::pump);
        connect(s, &QTcpSocket::disconnected, this, [this] { m_ended = true; pump(); });
    });
    connect(m_output, &QTcpServer::newConnection, this, [this] {
        QTcpSocket *s = m_output->nextPendingConnection();
        if (m_to) {
            delete s;   // het geluid loopt door: één luisteraar
            return;
        }
        s->setParent(this);
        connect(s, &QTcpSocket::readyRead, this, [this, s] {
            if (m_to || !s->peek(16384).contains("\r\n\r\n")) {
                return;
            }
            s->readAll();
            s->write("HTTP/1.1 200 OK\r\nContent-Type: audio/aac\r\nAccept-Ranges: none\r\nConnection: close\r\n\r\n");
            m_to = s;
            pump();
        });
        connect(s, &QTcpSocket::bytesWritten, this, &Tempo::pump);
    });
    m_duration = 0;
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::readyRead, this, [this] {
        static const QRegularExpression re(QStringLiteral(R"(Duration: (\d+):(\d+):([\d.]+))"));
        const auto m = re.match(QString::fromUtf8(m_process->readAll()));
        if (m.hasMatch() && m_duration <= 0) {
            m_duration = m.captured(1).toDouble() * 3600 + m.captured(2).toDouble() * 60 + m.captured(3).toDouble();
            Q_EMIT durationChanged();
        }
    });
    m_process->start(ffmpeg, {
        QStringLiteral("-hide_banner"), QStringLiteral("-nostats"), QStringLiteral("-nostdin"),
        QStringLiteral("-reconnect"), QStringLiteral("1"), QStringLiteral("-rw_timeout"), QStringLiteral("20000000"),
        QStringLiteral("-protocol_whitelist"), QString::fromLatin1(Components::kStreamProtocols),
        QStringLiteral("-ss"), QString::number(qMax(0.0, fromSeconds), 'f', 2), QStringLiteral("-i"), url,
        QStringLiteral("-map"), QStringLiteral("0:a:0"), QStringLiteral("-vn"),
        QStringLiteral("-af"), QStringLiteral("atempo=%1").arg(qBound(0.5, rate, 3.0), 0, 'f', 2),
        QStringLiteral("-c:a"), QStringLiteral("aac"), QStringLiteral("-b:a"), QStringLiteral("160k"),
        QStringLiteral("-f"), QStringLiteral("adts"), QStringLiteral("tcp://127.0.0.1:%1").arg(m_input->serverPort()),
    });
    if (!m_process->waitForStarted(5000)) {
        qWarning() << "Tempo: ffmpeg did not start";
        stop();
        return {};
    }
    qInfo() << "Tempo:" << rate << "from" << fromSeconds;
    return QStringLiteral("http://127.0.0.1:%1/podcast.aac").arg(m_output->serverPort());
}

void Tempo::pump()
{
    if (!m_to) {
        return;
    }
    if (m_from) {
        while (m_from->bytesAvailable() > 0 && m_to->bytesToWrite() < kBuffer) {
            m_to->write(m_from->read(65536));
        }
    }
    if (m_ended && (!m_from || m_from->bytesAvailable() == 0)) {
        m_to->disconnectFromHost();   // stuurt eerst nog weg wat klaarstaat
    }
}

void Tempo::stop()
{
    if (m_process) {
        m_process->disconnect(this);
        if (m_process->state() != QProcess::NotRunning) {
            m_process->kill();
            m_process->waitForFinished(2000);
        }
        m_process->deleteLater();
        m_process = nullptr;
    }
    for (QTcpSocket **s : {&m_from, &m_to}) {
        if (*s) {
            (*s)->disconnect(this);
            (*s)->deleteLater();
            *s = nullptr;
        }
    }
    for (QTcpServer **s : {&m_input, &m_output}) {
        if (*s) {
            (*s)->disconnect(this);
            (*s)->close();
            (*s)->deleteLater();
            *s = nullptr;
        }
    }
    m_ended = false;
}
