// Films en afleveringen van de tv-aanbieder downloaden om zonder internet te kijken (4.27.1).
// Alleen gewone, onbeveiligde bestanden: is een bestand versleuteld (DRM) of is het een doorlopende stream, dan stopt
// de download met een melding. Er loopt er één tegelijk, en hij wacht zolang er tv wordt gekeken of opgenomen:
// veel abonnementen staan maar één verbinding toe. Afgebroken downloads gaan verder waar ze waren.
// De lijst staat (versleuteld) in downloads.json; adressen met inloggegevens worden pas bij het ophalen gemaakt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QElapsedTimer>
#include <QFile>
#include <QNetworkAccessManager>
#include <QThread>
#include <QTimer>
#include <QVariantMap>

class QNetworkReply;
class Vod;

// Ophalen en wegschrijven, in een eigen thread (een trage schijf mag het scherm niet laten haperen)
class DownloadWorker : public QObject
{
    Q_OBJECT
public:
    enum Error { Network, Refused, NotAFile, Protected, NoSpace, Disk };
    Q_ENUM(Error)

    DownloadWorker();
    void start(int run, const QString &url, const QString &part);
    void stop();
    static bool isProtected(const QByteArray &data);

Q_SIGNALS:
    void progress(int run, qint64 done, qint64 total);
    void finished(int run, qint64 size);
    void failed(int run, int error);

private:
    void readSome();
    void onHead();
    void onFinished();
    void fail(Error error);
    void keepAwake(bool on);

    QNetworkAccessManager m_network;
    QNetworkReply *m_reply = nullptr;
    QFile m_file;
    QElapsedTimer m_shown;
    int m_run = 0;
    qint64 m_total = 0;
    bool m_headDone = false;
};

class Downloads : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(int openCount READ openCount NOTIFY changed)          // nog niet klaar
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY folderChanged)
    Q_PROPERTY(bool hold READ hold WRITE setHold NOTIFY changed)     // er wordt gekeken of opgenomen: even wachten
    Q_PROPERTY(bool hideAdult READ hideAdult WRITE setHideAdult NOTIFY changed)

public:
    enum Roles { JobRole = Qt::UserRole + 1 };

    Downloads(const QString &dataDir, Vod *vod, QObject *parent = nullptr);
    ~Downloads() override;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_visible.size()); }
    int openCount() const;
    QString folder() const;
    void setFolder(const QString &folder);
    bool hold() const { return m_hold; }
    void setHold(bool hold);
    bool hideAdult() const { return m_hideAdult; }
    void setHideAdult(bool hide);

    Q_INVOKABLE bool add(const QVariantMap &item, const QVariantMap &episode = {});
    Q_INVOKABLE QVariantMap jobAt(int row) const;
    // "", "waiting", "active", "done", "failed" of "missing" (bestand weg)
    Q_INVOKABLE QString stateOf(const QVariantMap &item, const QVariantMap &episode = {}) const;
    // Klaar en aanwezig: file:-adres of pad, anders leeg
    Q_INVOKABLE QString localUrl(const QVariantMap &item, const QVariantMap &episode = {}) const;
    Q_INVOKABLE QString localPath(const QVariantMap &item, const QVariantMap &episode = {}) const;
    Q_INVOKABLE void retry(int row);
    Q_INVOKABLE void remove(int row);                                // ook het bestand
    Q_INVOKABLE void openFolder();
    Q_INVOKABLE QString toPath(const QUrl &url) const;               // gekozen map uit het venster van Windows
    Q_INVOKABLE static bool selfTest();

Q_SIGNALS:
    void changed();
    void folderChanged();
    void done(const QString &title);
    void failed(const QString &title, const QString &reason);

private:
    struct Job {
        QString key;
        QVariantMap item;
        QVariantMap episode;
        QString path;
        QString state;
        QString error;
        qint64 size = 0;
        qint64 total = 0;
        int tries = 0;
    };

    static QString keyOf(const QVariantMap &item, const QVariantMap &episode);
    static QString safeName(const QString &name);
    static QString fileFor(const QVariantMap &item, const QVariantMap &episode);
    static QString labelOf(const Job &job);
    static QString errorText(int error);
    int find(const QString &key) const;
    QVariantMap toMap(const Job &job) const;
    void next();
    void stopActive();
    void rebuild();
    void touch(int job);
    void save() const;

    QString m_dataDir;
    Vod *m_vod;
    QList<Job> m_jobs;
    QList<int> m_visible;
    int m_active = -1;
    int m_run = 0;
    bool m_hold = false;
    bool m_hideAdult = false;
    QTimer m_retry;
    QThread m_thread;
    DownloadWorker *m_worker;
};
