// Live tv pauzeren en terugspoelen (4.24).
//
// Bij pauze laat Kijkluister de speler los (veel aanbieders staan maar één verbinding toe) en
// neemt ffmpeg de zender op in stukjes van ~2 seconden (MPEG-TS) in %LOCALAPPDATA%\Kijkluister\timeshift.
// Een kleine webserver op 127.0.0.1 biedt die stukjes aan als live HLS-lijst die begint op de plek
// waar je wilt kijken; de speler leest die zoals elke andere live stream en loopt dus achter op live.
// Terugspoelen of vooruit = een nieuwe lijst vanaf een andere plek. Maximaal 2 uur buffer.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QTimer>

class QTcpServer;
class QTcpSocket;

class TimeShift : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    // Seconden die nu in de buffer staan (vanaf het begin van de pauze, of de oudste 2 uur)
    Q_PROPERTY(double bufferedSeconds READ bufferedSeconds NOTIFY bufferChanged)
    // Begin van de buffer in seconden sinds de pauze (loopt op als oude stukjes weg moeten)
    Q_PROPERTY(double bufferStart READ bufferStart NOTIFY bufferChanged)

public:
    explicit TimeShift(const QString &dataDir, QObject *parent = nullptr);
    ~TimeShift() override;

    bool active() const { return m_process != nullptr; }
    double bufferedSeconds() const;
    double bufferStart() const;

    // Begin met bufferen van deze zender (direct naar de aanbieder, met VLC-User-Agent)
    Q_INVOKABLE bool start(const QString &url);
    Q_INVOKABLE void stop();
    // Adres voor de speler: live HLS vanaf `position` seconden (gerekend vanaf het begin van de pauze).
    // Leeg als er nog niets in de buffer staat.
    Q_INVOKABLE QString playUrl(double position);
    // Waar de buffer echt staat (stukjes zijn niet precies 2 s): eerste stukje vanaf deze positie
    Q_INVOKABLE double snap(double position) const;
    static constexpr double kMaxSeconds = 2 * 60 * 60;

Q_SIGNALS:
    void activeChanged();
    void bufferChanged();
    void failed(const QString &message);

private:
    struct Segment {
        QString file;
        double start = 0;      // seconden sinds het begin van de opname
        double duration = 0;
        int seq = 0;
    };
    struct Session {
        int firstSeq = 0;
        bool served = false;   // eerste lijst gegeven: daarna alle stukjes tot nu
    };
    void readList();
    void prune();
    void onConnection();
    void handle(QTcpSocket *socket);
    QByteArray playlist(Session &session) const;
    int indexForSeq(int seq) const;

    QString m_dir;
    QProcess *m_process = nullptr;
    QTimer m_poll;
    QList<Segment> m_segments;
    qint64 m_listOffset = 0;   // tot hoever segments.csv al gelezen is
    int m_nextSeq = 0;
    double m_origin = 0;   // tijd van de stream bij het eerste stukje
    QTcpServer *m_server = nullptr;
    QString m_token;
    QHash<QString, Session> m_sessions;
    QByteArray m_stderr;
};
