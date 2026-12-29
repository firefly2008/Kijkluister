// Verder op een andere pc (4.29): elke pc schrijft een eigen bestandje in een gedeelde map die je zelf kiest
// (OneDrive, NAS) en leest dat van de andere pc's. Daarin staat alleen waar je gebleven bent en wat je gezien hebt:
// geen adressen, inloggegevens of namen van pc's.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QUrl>

#include <memory>

class ResumeModel;
class Vod;

class WatchSync : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)     // leeg = uit
    Q_PROPERTY(int others READ others NOTIFY changed)         // andere pc's in dezelfde map

public:
    WatchSync(const QString &dataDir, Vod *vod, ResumeModel *resume, QObject *parent = nullptr);
    ~WatchSync() override;

    QString folder() const { return m_folder; }
    void setFolder(const QString &folder);
    QString status() const { return m_status; }
    int others() const { return m_others; }
    Q_INVOKABLE QString localPath(const QUrl &url) const { return url.toLocalFile(); }
    Q_INVOKABLE void syncNow();

Q_SIGNALS:
    void changed();
    void synced();

private:
    struct Work;
    void poll();
    void setStatus(const QString &status, int others);

    QString m_dataDir;
    Vod *m_vod;
    ResumeModel *m_resume;
    QString m_folder;
    QString m_id;                       // willekeurig, zegt niets over de pc
    QString m_status;
    int m_others = 0;
    QHash<QString, QByteArray> m_seen;  // bestand -> kenmerk van de inhoud die al verwerkt is
    QByteArray m_written;
    std::shared_ptr<Work> m_work;       // lezen en schrijven gebeurt los van het scherm: een NAS die uit staat mag niets ophouden
    QTimer m_every;
    QTimer m_soon;
    QTimer m_poll;
};
