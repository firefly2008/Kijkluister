// Wat zit er in een zender (4.25)? Vraagt het aan ffmpeg ("ffmpeg -i adres") zonder iets af te spelen:
// nodig om te weten of er teletekst in zit en of een browser het beeld zelf kan afspelen.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <functional>

struct StreamInfo {
    int index = -1;        // volgnummer in de stroom
    QString language;      // "dut", "eng" of leeg
    QString type;          // "Video", "Audio" of "Subtitle"
    QString codec;         // "h264", "aac", "dvb_teletext", ...
};

namespace StreamProbe {
QList<StreamInfo> parse(const QString &ffmpegOutput);
// Roept done aan als het klaar is (hooguit ~15 s). Leeg = zender niet bereikbaar. Verdwijnt owner, dan stopt ook de vraag.
void run(const QString &url, QObject *owner, std::function<void(const QList<StreamInfo> &)> done);
}
