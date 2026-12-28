// SPDX-License-Identifier: GPL-2.0-or-later
#include "devicestream.h"
#include "streamoptions.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>

#include "components.h"
#include "securestore.h"
#include "streamprobe.h"

namespace {
QString token()
{
    return QString::number(QRandomGenerator::system()->generate64(), 16) + QString::number(QRandomGenerator::system()->generate64(), 16);
}
}

DeviceStream::DeviceStream(const QString &dataDir, QObject *parent)
    : QObject(parent)
    , m_dir(dataDir + QStringLiteral("/apparaten"))
    , m_secret(token())
{
    m_idle.setSingleShot(true);
    m_idle.setInterval(30000);
    connect(&m_idle, &QTimer::timeout, this, [this] {
        qInfo() << "Device stream: nobody watching";
        stop();
    });
    QDir(m_dir).removeRecursively();
}

DeviceStream::~DeviceStream()
{
    stop();
}

QString DeviceStream::start(const QString &url, const QString &name, bool small)
{
    if (Components::ffmpegPath().isEmpty()) {
        if (Components *c = Components::instance()) {
            c->ensure(Components::Ffmpeg);   // alvast ophalen; de pagina vraagt het zo nog een keer
        }
        return {};
    }
    // Kijkt iemand anders deze zender al, dan meekijken
    if (active() && !m_failed && m_url == url && m_small == small) {
        m_idle.start();
        return m_session;
    }
    stop();
    if (!QDir().mkpath(m_dir)) {
        return {};
    }
    m_session = token();
    m_url = url;
    m_name = name;
    m_small = small;
    m_failed = false;
    m_run = new QObject(this);
    m_idle.start();
    qInfo().noquote() << "Device stream: start" << name << (small ? "small" : "original");
    Q_EMIT changed();
    if (small) {
        launch(true);
        return m_session;
    }
    StreamProbe::run(url, m_run, [this](const QList<StreamInfo> &streams) {
        bool h264 = false;
        for (const StreamInfo &s : streams) {
            if (s.type == QLatin1String("Video")) {
                h264 = s.codec == QLatin1String("h264");
                break;
            }
        }
        if (streams.isEmpty()) {
            m_failed = true;
            qWarning() << "Device stream: channel not available";
            return;
        }
        launch(!h264);
    });
    return m_session;
}

void DeviceStream::launch(bool transcode)
{
    QStringList args = QStringList{
        QStringLiteral("-hide_banner"), QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-y")} + StreamOptions::ffmpegArgs(m_url) + QStringList{
        QStringLiteral("-reconnect"), QStringLiteral("1"), QStringLiteral("-reconnect_streamed"), QStringLiteral("1"),
        QStringLiteral("-reconnect_delay_max"), QStringLiteral("10"),
        QStringLiteral("-rw_timeout"), QStringLiteral("20000000"),
        QStringLiteral("-protocol_whitelist"), QString::fromLatin1(Components::kStreamProtocols),
        QStringLiteral("-i"), m_url,
        QStringLiteral("-map"), QStringLiteral("0:v:0?"), QStringLiteral("-map"), QStringLiteral("0:a:0?"),
    };
    if (transcode) {
        args << QStringLiteral("-c:v") << QStringLiteral("libx264") << QStringLiteral("-preset") << QStringLiteral("veryfast")
             << QStringLiteral("-pix_fmt") << QStringLiteral("yuv420p") << QStringLiteral("-vf")
             << QStringLiteral("yadif=deint=interlaced,scale=-2:'min(%1,ih)'").arg(m_small ? 720 : 1080)
             << QStringLiteral("-crf") << QStringLiteral("23") << QStringLiteral("-maxrate") << (m_small ? QStringLiteral("1800k") : QStringLiteral("6000k"))
             << QStringLiteral("-bufsize") << (m_small ? QStringLiteral("3600k") : QStringLiteral("12000k"))
             << QStringLiteral("-force_key_frames") << QStringLiteral("expr:gte(t,n_forced*2)");
    } else {
        args << QStringLiteral("-c:v") << QStringLiteral("copy");
    }
    args << QStringLiteral("-c:a") << QStringLiteral("aac") << QStringLiteral("-ac") << QStringLiteral("2") << QStringLiteral("-b:a") << QStringLiteral("160k")
         << QStringLiteral("-f") << QStringLiteral("hls") << QStringLiteral("-hls_time") << QStringLiteral("2")
         << QStringLiteral("-hls_list_size") << QStringLiteral("10") << QStringLiteral("-hls_delete_threshold") << QStringLiteral("5")
         << QStringLiteral("-hls_flags") << QStringLiteral("delete_segments+omit_endlist+temp_file")
         << QStringLiteral("-hls_segment_filename") << QDir::toNativeSeparators(m_dir + QStringLiteral("/seg%06d.ts"))
         << QDir::toNativeSeparators(m_dir + QStringLiteral("/live.m3u8"));
    m_process = new QProcess(m_run);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::finished, m_run, [this](int code) {
        m_failed = true;
        qWarning().noquote() << "Device stream: ffmpeg stopped" << code
                             << SecureStore::redact(QString::fromUtf8(m_process->readAll()).simplified()).right(300);
    });
    connect(m_process, &QProcess::errorOccurred, m_run, [this](QProcess::ProcessError error) {
        m_failed = m_failed || error == QProcess::FailedToStart;
    });
    m_process->start(Components::ffmpegPath(), args);
    qInfo() << "Device stream: ffmpeg running," << (transcode ? "converting video" : "video unchanged");
}

void DeviceStream::stop(const QString &session)
{
    if (!active() || (!session.isEmpty() && session != m_session)) {
        return;
    }
    m_idle.stop();
    m_session.clear();
    m_name.clear();
    m_url.clear();
    const auto running = m_run->findChildren<QProcess *>();
    for (QProcess *p : running) {
        p->disconnect();
        if (p->state() != QProcess::NotRunning) {
            p->kill();
            p->waitForFinished(2000);
        }
    }
    delete m_run;
    m_run = nullptr;
    m_process = nullptr;
    QDir(m_dir).removeRecursively();
    qInfo() << "Device stream: stopped";
    Q_EMIT changed();
}

int DeviceStream::serve(const QString &session, const QString &file, QByteArray *type, QByteArray *data)
{
    *type = "text/plain";
    if (!active() || session != m_session) {
        return 404;
    }
    m_idle.start();
    static const QRegularExpression segment(QStringLiteral("^seg\\d{6,9}\\.ts$"));
    const bool list = file == QLatin1String("live.m3u8");
    if (!list && !segment.match(file).hasMatch()) {
        return 404;
    }
    QFile f(m_dir + QLatin1Char('/') + file);
    if (!f.open(QIODevice::ReadOnly)) {
        return list ? (m_failed ? 409 : 503) : 404;
    }
    if (list && m_failed) {
        return 409;
    }
    *type = list ? "application/vnd.apple.mpegurl" : "video/mp2t";
    *data = f.readAll();
    return 200;
}
