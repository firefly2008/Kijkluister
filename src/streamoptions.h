// Extra regels bij een zender in een M3U-lijst (4.27.1): sommige zenders starten alleen met een bepaalde
// User-Agent, Referer of andere kop. Lijsten geven dat door op vijf manieren:
//   #EXTVLCOPT:http-user-agent=…            (VLC)
//   #KODIPROP:inputstream.adaptive.stream_headers=User-Agent=…&Referer=…   (Kodi)
//   #EXTHTTP:{"Cookie":"…"}
//   #EXTINF:-1 http-user-agent="…" http-referrer="…",Naam
//   http://server/zender|User-Agent=…&Referer=…
// Alles wat ffmpeg start (opnemen, pauzeren, 888, telefoon, doorgifte) vraagt hier de juiste opties op.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QByteArray>
#include <QMap>
#include <QString>
#include <QStringList>

namespace StreamOptions {
using Headers = QMap<QString, QString>;   // naam (zoals in HTTP) -> waarde

// Eén regel uit de lijst lezen; true = het was een regel met opties
bool readLine(const QString &line, Headers &headers);
// Kenmerken in de #EXTINF-regel zelf
void readInfo(const QString &info, Headers &headers);
// Opties achter het adres ("|User-Agent=…") eraf halen
QString splitUrl(const QString &url, Headers &headers);

// Voor in de zenderlijst-cache
QString toText(const Headers &headers);
Headers fromText(const QString &text);

// Welke zender heeft welke koppen (adres -> koppen)
void clear();
void set(const QString &url, const Headers &headers);
Headers headersFor(const QString &url);
bool has(const QString &url);
// Opties voor ffmpeg, te plaatsen voor "-i": altijd een User-Agent (standaard die van VLC)
QStringList ffmpegArgs(const QString &url);
QByteArray defaultUserAgent();

bool selfTest();
}
