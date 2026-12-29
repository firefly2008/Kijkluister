// Automatische back-up (4.29): eens per week alle instellingen, zenderlijsten, profielen en tegels in één bestand
// in %LOCALAPPDATA%\Kijkluister\backups. Er staan inloggegevens van de tv-aanbieder in: het hele bestand is
// versleuteld (securestore.h) en alleen deze Windows-gebruiker op deze pc kan het lezen.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>
#include <QStringList>

namespace AutoBackup {
QString folder(const QString &dataDir);
// Nieuwe back-up maken en alleen de nieuwste vier bewaren; geeft de bestandsnaam of leeg
QString make(const QString &dataDir);
QStringList list(const QString &dataDir);          // nieuwste eerst
bool due(const QString &dataDir, int days = 7);
// Terugzetten gaat in twee stappen: klaarzetten, en bij de volgende start toepassen voordat er iets is geladen
bool stage(const QString &dataDir, const QString &fileName);
bool staged(const QString &dataDir);
bool applyStaged(const QString &dataDir);
// 4.32: back-up met een eigen wachtwoord (backupcrypt.h), ook op een andere pc terug te zetten. Zelfde inhoud.
bool makePortable(const QString &dataDir, const QString &target, const QString &password);
enum class Result { Ok, WrongPassword, NotABackup };
// Openen met het wachtwoord en klaarzetten; bij de volgende start wordt hij toegepast
Result stagePortable(const QString &dataDir, const QString &source, const QString &password);
bool selfTest();
}
