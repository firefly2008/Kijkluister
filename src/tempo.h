// Podcasts sneller of langzamer zonder "eekhoornstemmen" (4.26). De speler van Qt verandert bij een andere
// snelheid ook de toonhoogte; daarom rekent ffmpeg (atempo) het geluid om en geeft Kijkluister het via een
// adres op deze pc (127.0.0.1) door aan de speler. Alleen wat er gespeeld wordt, wordt omgerekend.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QProcess>
#include <QString>

class QTcpServer;
class QTcpSocket;

class Tempo : public QObject
{
    Q_OBJECT
    Q_PROPERTY(double duration READ duration NOTIFY durationChanged)   // hele aflevering in seconden; 0 = onbekend

public:
    explicit Tempo(QObject *parent = nullptr);
    ~Tempo() override;

    // Geeft het adres voor de speler, of "" als ffmpeg er niet is
    Q_INVOKABLE QString start(const QString &url, double fromSeconds, double rate);
    Q_INVOKABLE void stop();
    double duration() const { return m_duration; }

Q_SIGNALS:
    void durationChanged();

private:
    void pump();

    QProcess *m_process = nullptr;
    QTcpServer *m_input = nullptr;      // ffmpeg levert hier af
    QTcpServer *m_output = nullptr;     // de speler haalt hier op
    QTcpSocket *m_from = nullptr;
    QTcpSocket *m_to = nullptr;
    bool m_ended = false;
    double m_duration = 0;
};
