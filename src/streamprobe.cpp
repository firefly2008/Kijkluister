// SPDX-License-Identifier: GPL-2.0-or-later
#include "streamprobe.h"
#include "streamoptions.h"

#include <QProcess>
#include <QRegularExpression>
#include <QTimer>

#include "components.h"

QList<StreamInfo> StreamProbe::parse(const QString &out)
{
    // "  Stream #0:2[0x103](dut): Subtitle: dvb_teletext ([6][0][0][0] / 0x0006)"
    static const QRegularExpression line(QStringLiteral(R"(Stream #0:(\d+)(?:\[0x[0-9a-fA-F]+\])?(?:\((\w+)\))?: (Video|Audio|Subtitle): (\w+))"));
    QList<StreamInfo> list;
    auto it = line.globalMatch(out);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        list.append({m.captured(1).toInt(), m.captured(2) == QLatin1String("und") ? QString() : m.captured(2), m.captured(3), m.captured(4)});
    }
    return list;
}

void StreamProbe::run(const QString &url, QObject *owner, std::function<void(const QList<StreamInfo> &)> done)
{
    auto *p = new QProcess(owner);
    p->setProcessChannelMode(QProcess::MergedChannels);
    QObject::connect(p, &QProcess::finished, owner, [p, done] {
        p->deleteLater();
        done(parse(QString::fromUtf8(p->readAll())));
    });
    QObject::connect(p, &QProcess::errorOccurred, owner, [p, done](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            p->deleteLater();
            done({});
        }
    });
    QTimer::singleShot(15000, p, [p] { p->kill(); });
    p->start(Components::ffmpegPath(), QStringList{QStringLiteral("-hide_banner")} + StreamOptions::ffmpegArgs(url) + QStringList{
                                        QStringLiteral("-rw_timeout"), QStringLiteral("10000000"),
                                        QStringLiteral("-protocol_whitelist"), QString::fromLatin1(Components::kStreamProtocols),
                                        QStringLiteral("-i"), url});
}
