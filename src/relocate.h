// Verhuizing van Kijkluister naar Mirasono (4.38): programmamap, exe en de map met instellingen heten nu Mirasono.
// - Programma: de installer zet alles in Program Files\Mirasono. In de oude map blijft even een klein startprogramma
//   (starter.cpp), want de updater van oudere versies start daar Kijkluister.exe. Daarna ruimt de geplande taak
//   (kijkluister-update.ps1, hoogste rechten) de oude map op.
// - Instellingen: %LOCALAPPDATA%\Kijkluister wordt in één keer hernoemd (geen kopie, dus niets half). Op de oude plek
//   blijft een verborgen koppeling, zodat oude paden in instellingen en back-ups en een oudere versie blijven werken.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>

namespace Relocate {
// Map met instellingen onder base (= %LOCALAPPDATA%); verhuist zo nodig. Lukt dat niet (in gebruik), dan de oude map
QString dataDir(const QString &base);
// Verborgen koppeling op de oude plek naar de nieuwe map; false als dat niet lukt
bool linkOldDataDir(const QString &base);
// Na de start van een geïnstalleerde versie: snelkoppelingen, vastgezette pictogrammen en "Starten met Windows"
// naar de nieuwe exe. Geeft true als de oude programmamap er nog staat (dan mag die weg)
bool finish();
// Vlak voor het terugzetten van een versie van vóór de verhuizing: alles weer naar de oude plek laten wijzen
void prepareRollback();
}
