// Telefoon als afstandsbediening (4.4): kleine webserver op het thuisnetwerk.
// De telefoon opent http://<pc>:8642/?c=<code> (QR-code in Kijkluister) en krijgt een pagina met
// pijltjes, OK, Terug, Home, Menu, afspelen/pauze, volume en typen. Zonder de juiste code doet de pc niets.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QFile>
#include <QHash>
#include <QObject>
#include <QTcpServer>
#include <QUrl>

class QTcpSocket;
class DeviceStream;
class IptvModel;
class Parental;
class Recorder;

class RemoteServer : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(bool listening READ listening NOTIFY changed)
    Q_PROPERTY(QString address READ address NOTIFY changed)     // http://192.168.1.20:8642
    Q_PROPERTY(QString code READ code NOTIFY changed)
    Q_PROPERTY(QUrl qrImage READ qrImage NOTIFY changed)        // PNG met de QR-code (adres + code)
    // 4.25: tv en opnames kijken op een telefoon, tablet of andere pc (zelfde adres en code, pagina /tv)
    Q_PROPERTY(bool watchEnabled READ watchEnabled WRITE setWatchEnabled NOTIFY changed)
    Q_PROPERTY(int clients READ clients NOTIFY clientsChanged)  // telefoons die de laatste 2 minuten iets stuurden

public:
    explicit RemoteServer(const QString &dataDir, QObject *parent = nullptr);

    bool enabled() const { return m_enabled; }
    void setEnabled(bool on);
    bool listening() const { return m_server.isListening(); }
    QString address() const;
    QString code() const { return m_code; }
    QUrl qrImage() const { return m_qr; }
    int clients() const;

    Q_INVOKABLE void newCode();
    bool watchEnabled() const { return m_watchEnabled; }
    void setWatchEnabled(bool on);
    void setTv(IptvModel *iptv, Recorder *recorder, Parental *parental, DeviceStream *stream);

    // Ook voor de rooktest: een opdracht uitvoeren zoals de telefoon hem stuurt
    Q_INVOKABLE bool command(const QString &key);
    Q_INVOKABLE void typeText(const QString &text);

Q_SIGNALS:
    void changed();
    void clientsChanged();
    void commandReceived(const QString &key);
    // 4.24: foto (video=false) of video van de telefoon ontvangen (file:-adres)
    // 4.25: een ander apparaat wil deze zender op de tv, of wil de verbinding met de aanbieder overnemen
    void showOnTv(const QString &url);
    void takeOver();
    void mediaReceived(const QString &url, bool video);

private:
    void start();
    void handle(QTcpSocket *socket);
    void respond(QTcpSocket *socket, int status, const QByteArray &type, const QByteArray &body, bool webPictures = false);
    void handleTv(QTcpSocket *socket, const QByteArray &method, const QUrl &url, const QByteArray &body, bool english);
    void sendFile(QTcpSocket *socket, const QString &path, const QByteArray &range);
    bool tvAllowed() const;
    void makeQr();
    QString uploadDir() const;
    void startUpload(QTcpSocket *socket, const QString &name, qint64 length, const QByteArray &first);
    void continueUpload(QTcpSocket *socket, const QByteArray &chunk);
    struct Upload {
        QFile *file = nullptr;
        qint64 remaining = 0;
        bool video = false;
    };
    QHash<QTcpSocket *, Upload> m_uploads;
    static constexpr qint64 kMaxUpload = 2LL * 1024 * 1024 * 1024;

    QString m_dataDir;
    IptvModel *m_iptv = nullptr;
    Recorder *m_recorder = nullptr;
    Parental *m_parental = nullptr;
    DeviceStream *m_stream = nullptr;
    bool m_watchEnabled = false;
    QTcpServer m_server;
    bool m_enabled = false;
    QString m_code;
    QUrl m_qr;
    QHash<QString, qint64> m_seen;   // telefoon (ip) → laatst gezien
    QHash<QString, QList<qint64>> m_failures;   // ip → tijden van foute codes
    QHash<QString, qint64> m_blockedUntil;      // ip → geblokkeerd tot
    int m_open = 0;                              // open verbindingen
};
