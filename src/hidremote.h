// Afstandsbedieningen die hun knoppen als HID "Consumer"-codes sturen (bv. Chromecast/Google TV-
// afstandsbediening via Bluetooth). Windows maakt van Menu Omhoog/Omlaag/Links/Rechts/Kiezen geen
// toetsen; wij lezen ze via Raw Input en sturen pijltjes/Enter/Menu. Elke ontvangen code komt in het log.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>

class HidRemote : public QObject
{
    Q_OBJECT
public:
    explicit HidRemote(QObject *parent = nullptr);
    ~HidRemote() override;

#ifdef Q_OS_WIN
    void handleRawInput(void *hRawInput);
private:
    void *m_hwnd = nullptr;
#endif
};
