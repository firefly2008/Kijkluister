// Tv kijken op een telefoon, tablet of andere pc (4.25).
//
// ffmpeg haalt de zender op en knipt hem in stukjes (HLS) in %LOCALAPPDATA%\Kijkluister\apparaten; RemoteServer
// geeft die door op het thuisnetwerk. H.264-beeld gaat ongewijzigd door, ander beeld (HEVC, MPEG-2) wordt omgezet
// omdat browsers dat niet kunnen; geluid wordt altijd AAC. Eén zender tegelijk: alle apparaten die dezelfde
// zender kijken delen de verbinding. Kijkt er een halve minuut niemand meer, dan stopt het vanzelf.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

class QProcess;

class DeviceStream : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(QString channel READ channel NOTIFY changed)

public:
    explicit DeviceStream(const QString &dataDir, QObject *parent = nullptr);
    ~DeviceStream() override;

    bool active() const { return !m_session.isEmpty(); }
    QString channel() const { return m_name; }
    // Kenmerk voor de adressen van opnames; per keer dat Kijkluister draait een ander
    QString secret() const { return m_secret; }

    // Geeft het kenmerk van de sessie (deel van het adres), of leeg als het niet kan. small = 720p, minder data
    QString start(const QString &url, const QString &name, bool small);
    // Leeg = alles; anders alleen als dit nog de lopende sessie is
    Q_INVOKABLE void stop(const QString &session = {});
    // Afspeellijst of stukje; geeft de HTTP-status (503 = nog bezig met starten, 409 = zender lukt niet)
    int serve(const QString &session, const QString &file, QByteArray *type, QByteArray *data);

Q_SIGNALS:
    void changed();

private:
    void launch(bool transcode);

    QString m_dir;
    QString m_secret;
    QString m_session;
    QString m_url;
    QString m_name;
    bool m_small = false;
    bool m_failed = false;
    QObject *m_run = nullptr;       // eigenaar van de lopende processen
    QProcess *m_process = nullptr;
    QTimer m_idle;
};
