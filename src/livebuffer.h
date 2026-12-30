// Voorraad voor live tv (4.30), alleen op 127.0.0.1. De speler van Qt begint zodra er iets binnen is en bouwt
// daarna geen reserve meer op: elke korte dip bij de aanbieder is dan een stilstaand beeld. Kijkluister haalt de
// zender daarom zelf op, houdt eerst drie seconden vast en geeft alles daarna meteen door. Stuurt de aanbieder bij
// het begin al genoeg vooruit (dat meten we aan de klok in de stream), dan is er geen extra wachttijd.
// Raakt de voorraad toch op, dan wordt hij één keer rustig aangevuld in plaats van steeds te haperen.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTcpServer>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

class QNetworkReply;
class QTcpSocket;

// Telt hoeveel seconden tv er in een MPEG-TS-stroom zitten, aan de hand van de klok (PCR) in de pakketjes
class TsClock
{
public:
    void feed(const char *packet);   // 188 bytes
    double seconds() const { return m_seconds; }

private:
    double m_seconds = 0;
    double m_last = -1;
    int m_pid = -1;
    int m_without = 0;   // pakketjes sinds de laatste klok van m_pid
};

// Eén verbinding van de speler, met de verbinding naar de aanbieder die erbij hoort (kind van de socket)
class LiveFeed : public QObject
{
    Q_OBJECT
public:
    LiveFeed(QTcpSocket *socket, QNetworkAccessManager *network, const QUrl &target, int seconds);
    ~LiveFeed() override;

Q_SIGNALS:
    void stats(const QVariantMap &values);   // elke seconde

private:
    enum class Kind { Unknown, Ts, Other };

    void onData();
    void onFinished();
    void tick();
    void report();
    void sendHead(const QByteArray &status);
    void sendDirect();   // de speler moet dit adres zelf openen
    void takePackets();
    void hold();
    void release();
    double stock() const;

    QTcpSocket *m_socket;
    QNetworkReply *m_reply = nullptr;
    QUrl m_target;
    int m_seconds;       // zoveel tv houden we vast
    QTimer m_timer;
    QByteArray m_in;     // nog niet bekeken
    QByteArray m_held;   // vastgehouden voorraad
    Kind m_kind = Kind::Unknown;
    TsClock m_clock;
    bool m_headSent = false;
    bool m_done = false;
    bool m_holding = true;
    double m_mediaAtHold = 0;
    QElapsedTimer m_sinceHold;
    QElapsedTimer m_sincePlay;
    QElapsedTimer m_sinceData;
    QElapsedTimer m_sinceWrite;
    QElapsedTimer m_total;
    int m_gaps = 0;
    int m_dry = 0;
    qint64 m_longestGap = 0;
    qint64 m_received = 0;
    qint64 m_lastGapAt = -1;      // ms sinds het begin
    QElapsedTimer m_sinceReport;
    qint64 m_reported = 0;
    double m_rate = 0;            // bits per seconde, afgevlakt
};

// Eigen thread: de speler laat het hoofdprogramma bij stoppen op zijn leesthread wachten, en die weer op ons
class LiveBufferWorker : public QObject
{
    Q_OBJECT
public:
    LiveBufferWorker();
    ~LiveBufferWorker() override;

    QString serve(const QString &url, int seconds);
    void stop();

Q_SIGNALS:
    void stats(const QVariantMap &values);

private:
    void onConnection();
    void onRequest(QTcpSocket *socket);
    void closeAll();

    QTcpServer m_server;
    QNetworkAccessManager m_network;
    QByteArray m_path;
    QUrl m_target;
    int m_seconds = 3;
};

class LiveBuffer : public QObject
{
    Q_OBJECT
    // 4.30, verbindingsinfo: { rate (bit/s), stock (s), holding, silent (ms), gaps, longest (ms), lastGap (ms geleden, -1), dry, seconds };
    // leeg zolang er geen voorraad loopt
    Q_PROPERTY(QVariantMap stats READ stats NOTIFY statsChanged)
public:
    explicit LiveBuffer(QObject *parent = nullptr);
    ~LiveBuffer() override;

    // Lokaal adres voor deze zender, of "" als een voorraad hier niet past (bv. een .m3u8: die heeft er zelf een)
    Q_INVOKABLE QString serve(const QString &url, int seconds);
    Q_INVOKABLE void stop();
    QVariantMap stats() const { return m_stats; }

Q_SIGNALS:
    void statsChanged();

private:
    void setStats(const QVariantMap &values);
    QVariantMap m_stats;
    QThread m_thread;
    LiveBufferWorker *m_worker;
};
