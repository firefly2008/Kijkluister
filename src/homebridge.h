// Terug naar het startscherm vanuit elke app of website:
// - Home-toets van een (Bluetooth-)afstandsbediening of toetsenbord (VK_BROWSER_HOME), overal
// - Terug-toets van de afstandsbediening (VK_BROWSER_BACK) vasthouden; kort = vorige pagina
// - Esc een seconde ingedrukt houden (kort Esc blijft van de app: bv. volledig scherm verlaten)
// - een Home-knop bovenaan, rechts van het midden (ons eigen zwevende venster) zolang een app of website voorop staat,
//   in plaats van de grijze titelbalk van de browser
// Een browservenster of MPC-HC wordt daarbij gesloten; een ander programma geminimaliseerd.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPoint>
#include <QTimer>

class QWindow;

class HomeBridge : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool external READ external NOTIFY changed)       // er staat een app/website voorop
    Q_PROPERTY(bool showButton READ showButton NOTIFY changed)   // Home-knop tonen
    Q_PROPERTY(bool justOpened READ justOpened NOTIFY changed)   // eerste seconden na het openen: uitleg bij de knop
    // 4.30: muisstand voor websites. OK vasthouden of Menu zet hem aan en uit; pijltjes bewegen de aanwijzer, OK klikt.
    // De stick van een controller en het muisvlak op de telefoon bewegen hem ook
    Q_PROPERTY(bool mouseEnabled READ mouseEnabled WRITE setMouseEnabled NOTIFY mouseChanged)
    Q_PROPERTY(bool mouseMode READ mouseMode NOTIFY mouseChanged)
    Q_PROPERTY(bool pointerShown READ pointerShown NOTIFY mouseChanged)   // onze grote aanwijzer tonen
    Q_PROPERTY(QPoint pointer READ pointer NOTIFY pointerMoved)

public:
    explicit HomeBridge(QWindow *main, QObject *parent = nullptr);
    ~HomeBridge() override;

    bool external() const { return m_external; }
    bool showButton() const { return m_showButton; }
    bool justOpened() const { return m_justOpened; }

    bool mouseEnabled() const { return m_mouseEnabled; }
    void setMouseEnabled(bool on);
    bool mouseMode() const { return m_mouseMode; }
    Q_INVOKABLE void setMouseMode(bool on);
    bool pointerShown() const { return m_pointerShown; }
    QPoint pointer() const { return m_pointer; }
    bool browserInFront() const { return m_external && m_browserFront; }
    void movePointer(double dx, double dy);        // in beeldpunten van een scherm van 1080 hoog
    void clickPointer();
    void wheel(int steps);                         // + = omhoog
    void stick(double x, double y, double scroll); // controller, elke 16 ms; -1..1
    void phonePointer(const QString &command);     // "m,dx,dy", "c" of "s,stappen"
    Q_INVOKABLE void testMouse();

    // Na het openen van een app/website/film aanroepen. returnHere (trailer): leave() gaat terug naar het scherm
    // waar je was; backLeaves: kort Terug of Esc doet dat ook, in plaats van de vorige pagina; keepBrowser: het is de
    // eigen browser van de gebruiker, dus bij teruggaan verkleinen en niet sluiten (daar staan ook andere tabbladen open)
    Q_INVOKABLE void externalLaunched(bool returnHere = false, bool backLeaves = false, bool keepBrowser = false);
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
    // 4.33: staat het geluid uit (gedempt of 0)? Gemeten zolang er iets speelt; doorgegeven aan Playback
    void checkSound();
    // Alleen voor de zelftest: de volumebalk tonen zonder het volume te veranderen
    Q_INVOKABLE void testVolumeOsd(int level) { Q_EMIT volumeChanged(level, false); }

    // Voor de toetsenbord-hook (Windows)
    void keyEvent(unsigned long vk, bool down, bool &swallow);

Q_SIGNALS:
    void changed();
    void homeRequested();
    void mouseChanged();
    void pointerMoved();
    void mouseToggled(bool on);                  // door de kijker aan- of uitgezet: uitleg in beeld
    void returned();                             // Kijkluister staat weer voorop, zelfde scherm
    void volumeChanged(int level, bool muted);   // level 0-100

private:
    bool mouseKeyEvent(unsigned long vk, bool down);
    void arrowKey(int direction, bool down);
    void arrowTick();
    void showPointer();

    bool m_justOpened = false;
    bool m_mouseEnabled = true;
    bool m_mouseMode = false;
    bool m_browserFront = false;
    bool m_pointerShown = false;
    QPoint m_pointer;
    QTimer m_pointerHide;
    QTimer m_arrowTimer;
    QElapsedTimer m_arrowHeld;
    int m_arrows = 0;            // bits: links 1, omhoog 2, rechts 4, omlaag 8
    int m_arrowKeys = 0;         // idem, zoals de toetshook ze ziet (loopt voor op m_arrows)
    int m_edgeTicks = 0;
    double m_restX = 0, m_restY = 0, m_restScroll = 0;
    QTimer m_okHold;
    bool m_okDown = false;
    bool m_okFired = false;
    bool m_menuKeyDown = false;
    int m_clicks = 0, m_enters = 0;   // voor de zelftest
    bool m_mouseTest = false;

    void poll();
    void closeExternal();
    void setShowButton(bool show);

    QWindow *m_main;
    QTimer m_poll;
    QTimer m_volumeGuard;
    QTimer m_soundCheck;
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
    bool m_keepBrowser = false;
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
