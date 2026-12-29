// Gevoelige instellingen (inloggegevens van de tv-aanbieder, eigen TMDB-sleutel) versleuteld bewaren
// met Windows DPAPI: alleen deze Windows-gebruiker op deze pc kan ze lezen. In settings.ini staan ze
// dan als "<sleutel>_dpapi". Oude, onversleutelde waarden worden bij het lezen vanzelf omgezet.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QSettings>
#include <QVariant>

namespace SecureStore {
QVariant value(QSettings &settings, const QString &key, const QVariant &fallback = {});
void setValue(QSettings &settings, const QString &key, const QVariant &value);
void remove(QSettings &settings, const QString &key);
// Alle instellingen als losse waarden, leesbaar (alleen voor in een bestand dat zelf versleuteld wordt), en weer terug;
// bij het terugzetten worden de gevoelige waarden meteen voor deze pc versleuteld
QByteArray exportSettings(const QString &iniFile);
bool importSettings(const QString &iniFile, const QByteArray &data);
// Voor de back-up (naar een andere pc): alle "_dpapi"-waarden in dit bestand weer leesbaar maken
int unprotectFile(const QString &iniFile);
// Hele bestanden (zenderlijst-cache, geplande opnames: daarin staan links met inloggegevens)
// versleuteld schrijven en lezen. Oude, onversleutelde bestanden worden gewoon gelezen.
bool writeFile(const QString &path, const QByteArray &data);
QByteArray readFile(const QString &path);
// Gebruikersnamen, wachtwoorden en sleutels uit links halen (voor logregels)
QString redact(QString text);
}
