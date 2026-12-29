// Titel, artiest, album en hoes uit een muziekbestand lezen (4.30): MP3 (ID3), FLAC, Ogg/Opus, M4A en WMA.
// Leest alleen het stukje met de gegevens, niet de muziek zelf; wat niet klopt wordt overgeslagen.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QByteArray>
#include <QString>

struct MusicTags {
    QString title, artist, albumArtist, album, year;
    int track = 0;
    int disc = 0;
    QByteArray cover;   // jpg of png, zoals het in het bestand staat

    static MusicTags read(const QString &path);
};
