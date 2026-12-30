// Films en series afspelen in MPC-HC (clsid2/mpc-hc), meegeleverd met Kijkluister.
// - draagbare installatie in %LOCALAPPDATA%\Kijkluister\mpc-hc (eigen, schrijfbare instellingen:
//   Nederlands, schermvullend, positie onthouden)
// - series: de gekozen aflevering en de afleveringen daarna als afspeellijst
// - gamepad bedient MPC-HC zolang die speelt; daarna terug naar Kijkluister
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QHash>
#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QTimer>

class MpcPlayer : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(bool bundled READ bundled CONSTANT)

public:
    explicit MpcPlayer(const QString &dataDir, QObject *parent = nullptr);
    ~MpcPlayer() override;

    static MpcPlayer *instance();

    bool running() const;
    bool bundled() const;
    // Privé kijken: de geschiedenis van MPC-HC apart leggen en terugzetten (dir = map met mpc-hc64.ini)
    static void keepHistory(const QString &dir);
    static void restoreHistory(const QString &dir);
    QString executable();      // door Kijkluister opgehaalde MPC-HC, anders een geïnstalleerde
    // Speel één bestand, of een reeks (eerste = nu, rest = daarna). closeAtEnd: MPC-HC sluit na afloop.
    // subtitlesChecked: er is al naar ontbrekende Nederlandse ondertitels gezocht.
    bool play(const QStringList &files, bool closeAtEnd, bool subtitlesChecked = false);
    // 4.29: beginplek (ms) voor bestanden waar je op een andere pc gebleven was (pad in kleine letters)
    void setStarts(const QHash<QString, qint64> &starts) { m_starts = starts; }
    // Slaaptimer: MPC-HC netjes sluiten (positie wordt onthouden)
    Q_INVOKABLE void stop();

    // Zelftest (CI): maakt tijdelijke bestanden en controleert de ondertitelkeuze
    Q_INVOKABLE bool selfTestSubtitles() const;

    // Staat er al een Nederlandse ondertitel bij deze video?
    static bool hasDutchSubtitle(const QString &video);
    // Opname: sneller of langzamer (4.26). cycleSpeed: de volgende snelheid, en die onthouden
    void setSpeed(double speed);
    Q_INVOKABLE void cycleSpeed();
    void askQuiet();   // 4.33: het geluid ging uit of aan
    Q_INVOKABLE void setSubtitle(int track);   // -1 = uit
    double lastPosition() const { return m_lastPosition; }

    // Is het voorste venster van onze MPC-HC?
    bool inFront() const;
    // Bericht van MPC-HC via zijn stuurkanaal (/slave, zie MpcApi.h van MPC-HC)
    void apiMessage(quintptr window, unsigned long command, const QString &text);
    // Spring naar deze plek in de video
    void seek(double seconds);

    // Gamepad naar MPC-HC (alleen zolang die speelt en voorop staat)
    bool handleButton(int sdlButton, bool pressed);

Q_SIGNALS:
    void runningChanged();
    void finished();

private:
    static void configure(const QString &dir);
    void updatePolling();
    void prepareNext(const QStringList &files);
    void sendApi(unsigned long command, const QString &text = {});
    void askTracks(const QString &file, int left);
    void takeTracks();
    void takeQuiet();
    void sendVirtualKey(unsigned short vk, bool pressed, bool alt = false);

    QString m_dataDir;
    QString m_portableDir;
    QProcess *m_process = nullptr;
    quintptr m_host = 0;            // ons onzichtbare venster dat de berichten ontvangt
    quintptr m_api = 0;             // venster van MPC-HC
    QTimer m_position;
    double m_lastPosition = 0;
    QHash<QString, qint64> m_starts;
    QString m_speedFile;   // opname waarvoor de snelheid al is ingesteld
    // 4.33: Nederlandse ondertiteling vanzelf aan, één keer per bestand (daarna beslist de kijker)
    QString m_trackFile;
    QStringList m_audio, m_subtitles;
    int m_activeAudio = -1, m_activeSubtitle = -1;
    bool m_hasAudio = false, m_hasSubtitles = false;
    enum class Tracks { Idle, Asked, Checking } m_tracks = Tracks::Idle;
    // 4.33: geluid uit = ondertitels aan, en bij geluid weer zoals het was
    bool m_quietAsked = false, m_quietCheck = false;
    int m_quietTrack = -1;          // door ons aangezet, -1 = niets
    int m_quietBefore = -1;
    int m_request = 0;              // telt keuzes: een nieuwe keuze tijdens het zoeken naar ondertitels gaat voor
    bool m_introPressed = false;    // A sloeg de intro over: het loslaten hoort er ook bij
};
