// Doorgeefluik voor films en series van de tv-aanbieder (4.27.1), alleen op 127.0.0.1.
// - sommige aanbieders weigeren de speler van Qt (403): dan haalt Kijkluister de film op met de User-Agent van VLC
// - een andere speler (MPC-HC) krijgt dit adres, zodat gebruikersnaam en wachtwoord niet in zijn geschiedenis komen
// Spoelen werkt: "Range" gaat door naar de aanbieder. Eén adres tegelijk; een nieuw adres sluit het vorige.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QByteArray>
#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QTcpServer>
#include <QThread>
#include <QUrl>

class QNetworkReply;
class QTcpSocket;

// Het eigenlijke werk, in een eigen thread: de speler van Qt laat het hoofdprogramma bij stoppen en spoelen
// op zijn leesthread wachten, en die wacht weer op gegevens van hier.
class StreamProxyWorker : public QObject
{
    Q_OBJECT
public:
    StreamProxyWorker();
    ~StreamProxyWorker() override;

    QString serve(const QString &url);
    void stop();

private:
    void onConnection();
    void onRequest(QTcpSocket *socket);
    void pump(QTcpSocket *socket, QNetworkReply *reply);
    void closeAll();

    QTcpServer m_server;
    QNetworkAccessManager m_network;
    QByteArray m_token;
    QByteArray m_path;
    QUrl m_target;
};

class StreamProxy : public QObject
{
    Q_OBJECT
public:
    explicit StreamProxy(QObject *parent = nullptr);
    ~StreamProxy() override;

    // Lokaal adres voor deze film, of "" als het niet lukt
    Q_INVOKABLE QString serve(const QString &url);
    Q_INVOKABLE void stop();

private:
    QThread m_thread;
    StreamProxyWorker *m_worker;
};
