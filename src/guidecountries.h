// Tv-gidsen per land: welke landen er zijn, waar hun gids staat, en bij welk land een zender hoort.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace guidecountries {

struct Country {
    const char *code;      // zoals in tvg-id's: "uk", niet "gb"
    const char *name;      // Nederlands, vertaald in de context IptvModel
    const char *files;     // "SE1" = epgshare01.online, "+ee" = onze eigen gids per land; meer met een spatie ertussen
    const char *aliases;   // zoals aanbieders het land schrijven, klein en zonder accenten
};

const QList<Country> &all();
QStringList urls(const Country &country);
// Land van een zender: eerst wat voor de naam staat ("SE: SVT1"), dan de gids-id ("SVT1.se"), dan de categorie ("Sweden HD").
// Leeg = onbekend of buiten Europa
QString detect(const QString &name, const QString &epgId, const QString &group);
// Hoe dezelfde zender in de gids van dat land heet, als dat anders is dan bij aanbieders
// (namen zoals guideName ze maakt: "uk" + "bbcone" -> "bbconelon"). Leeg = geen andere naam
QString otherName(const QString &country, const QString &name);
bool selfTest();

} // namespace guidecountries
