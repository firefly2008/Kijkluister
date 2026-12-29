// Casten vanaf telefoon of tablet (4.30): Kijkluister meldt zich op het thuisnetwerk als DLNA-speler (MediaRenderer).
// Staat standaard uit. Neemt alleen aanvragen aan van apparaten op het eigen netwerk en opent alleen http(s)-adressen,
// nooit bestanden van deze pc. Het afspelen doet PhoneMedia.qml; die meldt hier hoe ver hij is.
// Geschreven volgens de UPnP-beschrijvingen AVTransport:1, RenderingControl:1 en ConnectionManager:1.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QHostAddress>
#include <QObject>
#include <QTcpServer>
#include <QTimer>
#include <QUdpSocket>
#include <QUrl>

class CastReceiver : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(bool listening READ listening NOTIFY changed)
    Q_PROPERTY(QString name READ name CONSTANT)

public:
    explicit CastReceiver(const QString &settingsFile, QObject *parent = nullptr);
    ~CastReceiver() override;

    bool enabled() const { return m_enabled; }
    void setEnabled(bool on);
    bool listening() const { return m_server.isListening(); }
    QString name() const { return m_name; }

    // Vanuit PhoneMedia.qml: "playing", "paused", "loading" of "stopped"
    Q_INVOKABLE void report(const QString &state, double position, double duration);
    Q_INVOKABLE void failed();
    // Zelftest: doet als een telefoon (beschrijving, SOAP, gebeurtenissen) en laat dit adres afspelen
    Q_INVOKABLE void selfTest(const QString &mediaUrl);

Q_SIGNALS:
    void changed();
    void load(const QString &url, const QString &kind, const QString &title);   // kind: video, audio of image
    void play();
    void pause();
    void stop();
    void seek(double ms);
    void volume(double level);   // 0 tot 1

private:
    struct Request {
        QByteArray method, path, body;
        QHash<QByteArray, QByteArray> headers;   // namen in kleine letters
    };
    struct Subscriber {
        QUrl callback;
        QByteArray service;
        quint32 sequence = 0;
        qint64 until = 0;
    };
    void start();
    void close();
    void announce(bool alive);
    void searched();
    QList<QByteArray> targets() const;
    QByteArray location(const QHostAddress &to) const;
    void read(QTcpSocket *socket);
    void handle(QTcpSocket *socket, const Request &request);
    void answer(QTcpSocket *socket, int status, const QByteArray &body = {}, const QByteArray &extra = {}, const QByteArray &type = "text/xml; charset=\"utf-8\"");
    void soap(QTcpSocket *socket, const Request &request, const QByteArray &service);
    void subscribe(QTcpSocket *socket, const Request &request, const QByteArray &service, bool leave);
    void notify(const QByteArray &sid);
    void setState(const QByteArray &state);
    QByteArray lastChange(const QByteArray &service) const;
    QByteArray actions() const;
    void begin();
    qint64 now() const;   // plek in de film in ms

    QString m_settingsFile, m_name;
    QByteArray m_uuid;
    bool m_enabled = false;
    QTcpServer m_server;
    QUdpSocket m_ssdp;
    QTimer m_alive, m_events;
    QHash<QByteArray, Subscriber> m_subscribers;

    QByteArray m_state = "NO_MEDIA_PRESENT";
    bool m_error = false;
    QString m_uri, m_meta, m_title, m_kind;
    bool m_loaded = false;
    qint64 m_position = 0, m_duration = 0;
    QElapsedTimer m_since;
    int m_volume = 100;
    bool m_mute = false;
    bool m_test = false;
};
