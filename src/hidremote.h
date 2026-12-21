// Afstandsbedieningen die hun knoppen als HID "Consumer"-codes sturen (bv. Chromecast/Google TV-
// afstandsbediening via Bluetooth). Windows maakt van Menu Omhoog/Omlaag/Links/Rechts/Kiezen geen
// toetsen; wij lezen ze via Raw Input en sturen pijltjes/Enter/Menu.
// YouTube/Netflix-knop opent die tegel, aan/uit zet de pc in slaapstand. Elke ontvangen code komt in het log.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>

class HidRemote : public QObject
{
    Q_OBJECT
public:
    explicit HidRemote(QObject *parent = nullptr);
    ~HidRemote() override;

Q_SIGNALS:
    // YouTube- of Netflix-knop: tegel met deze naam openen
    void serviceKey(const QString &name);
    // Microfoon-/Assistent-knop: zoeken met spraak
    void voiceKey();

public:
#ifdef Q_OS_WIN
    void handleRawInput(void *hRawInput);
private:
    void *m_hwnd = nullptr;
#endif
};
