// Terug naar het startscherm vanuit elke app of website:
// - Home-toets van een (Bluetooth-)afstandsbediening of toetsenbord (VK_BROWSER_HOME), overal
// - Terug-toets van de afstandsbediening (VK_BROWSER_BACK) vasthouden; kort = vorige pagina
// - Esc een seconde ingedrukt houden (kort Esc blijft van de app: bv. volledig scherm verlaten)
// - een Home-knop bovenaan in het midden (ons eigen zwevende venster) zolang een app of website voorop staat,
//   in plaats van de grijze titelbalk van de browser
// Een browservenster of MPC-HC wordt daarbij gesloten; een ander programma geminimaliseerd.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QTimer>

class QWindow;

class HomeBridge : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool external READ external NOTIFY changed)       // er staat een app/website voorop
    Q_PROPERTY(bool showButton READ showButton NOTIFY changed)   // Home-knop tonen

public:
    explicit HomeBridge(QWindow *main, QObject *parent = nullptr);
    ~HomeBridge() override;

    bool external() const { return m_external; }
    bool showButton() const { return m_showButton; }

    // Na het openen van een app/website/film aanroepen. returnHere (trailer): leave() gaat terug naar het scherm
    // waar je was; backLeaves: kort Terug of Esc doet dat ook, in plaats van de vorige pagina
    Q_INVOKABLE void externalLaunched(bool returnHere = false, bool backLeaves = false);
    // App sluiten/minimaliseren en Kijkluister naar voren, op het startscherm
    Q_INVOKABLE void goHome();
    // Home-knop, Home-toets, Terug of Esc vasthouden: als goHome, maar na een trailer blijft het scherm eronder staan
    Q_INVOKABLE void leave();
    bool backLeaves() const { return m_external && m_backLeaves; }
    void trailerFinished();   // de trailer is afgelopen (zie pagetweaks.h)
    // Esc in een externe app: "hold" (1 s vasthouden), "double" (twee keer snel) of "direct"
    Q_INVOKABLE void setEscMode(const QString &mode);
    // Kijkluister naar voren halen zonder iets te sluiten (bv. bij een herinnering)
    Q_INVOKABLE void raiseWindow();

    // Controller/CEC terwijl een browservenster voorop staat: pijltjes, OK, Terug = vorige pagina,
    // Terug lang vasthouden = startscherm. Geeft true als de knop is afgehandeld.
    bool handleBrowserButton(int sdlButton, bool pressed);
    static HomeBridge *instance();
    // Alle browservensters die Kijkluister opende (eigen profielmap) sluiten; geeft het aantal
    static int closeOwnBrowserWindows();
    // Spraak: Windows-dicteren (Win+H) openen; de tekst komt in het veld met de focus
    Q_INVOKABLE void startDictation();
    // 4.23: volume hoger/lager/dempen; daarna volumeChanged (balk in beeld, ook boven andere apps)
    Q_INVOKABLE void changeVolume(int step);   // +1, -1 of 0 = dempen aan/uit
    // 4.29: niet harder dan dit (0-100) zolang het nacht is, wat er ook speelt; 100 = geen grens
    Q_INVOKABLE void setMaxVolume(int percent);
    // Alleen voor de zelftest: de volumebalk tonen zonder het volume te veranderen
    Q_INVOKABLE void testVolumeOsd(int level) { Q_EMIT volumeChanged(level, false); }

    // Voor de toetsenbord-hook (Windows)
    void keyEvent(unsigned long vk, bool down, bool &swallow);

Q_SIGNALS:
    void changed();
    void homeRequested();
    void returned();                             // Kijkluister staat weer voorop, zelfde scherm
    void volumeChanged(int level, bool muted);   // level 0-100

private:
    void poll();
    void closeExternal();
    void setShowButton(bool show);

    QWindow *m_main;
    QTimer m_poll;
    QTimer m_volumeGuard;
    int m_maxVolume = 100;
    QTimer m_escHold;
    QString m_escMode = QStringLiteral("hold");
    qint64 m_escLastMs = 0;
    void escPressed();
    void backPressed();
    bool m_keyBackDown = false;
    bool m_introKeyDown = false;
    bool m_adKeyDown = false;
    QTimer m_backHold;
    bool m_backFired = false;
    bool m_external = false;
    bool m_returnHere = false;
    bool m_backLeaves = false;
    bool m_showButton = false;
    bool m_escDown = false;
    bool m_escLeft = false;
    qint64 m_launchedAt = 0;
    qint64 m_lastNearTop = 0;
};

// 4.23: dubbele navigatietoetsen van afstandsbedieningen tegenhouden. Sommige afstandsbedieningen
// sturen een pijltje zowel als HID-Consumer-code (die HidRemote omzet) als als gewone toets.
// HidRemote stuurt zijn toetsen met dit kenmerk (dwExtraInfo) en vraagt eerst of er net een echte
// toets was; de toetshook houdt een echte toets tegen die vlak na dezelfde HidRemote-toets komt.
namespace RemoteDedupe {
constexpr unsigned long long kRemoteInput = 0x4B4C5245;
constexpr long long kWindowMs = 90;
bool physicalKeyJustDown(unsigned long vk);   // voor HidRemote: echte toets < kWindowMs geleden?
void remoteKeySent(unsigned long vk);          // HidRemote heeft deze toets net gestuurd
}
