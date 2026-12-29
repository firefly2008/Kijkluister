// Back-up met een eigen wachtwoord (4.32): AES-256-GCM, met een sleutel uit het wachtwoord (PBKDF2-HMAC-SHA256).
// Anders dan securestore.h hangt dit niet aan deze pc: met het wachtwoord is het bestand overal te lezen.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QByteArray>
#include <QString>

namespace BackupCrypt {
bool isSealed(const QByteArray &data);                                   // begint het bestand met ons kenmerk?
QByteArray seal(const QByteArray &plain, const QString &password);       // leeg als het niet lukt
// Leeg bij een verkeerd wachtwoord of een beschadigd bestand (die twee zijn niet te onderscheiden)
QByteArray open(const QByteArray &sealed, const QString &password);
bool selfTest();
}
