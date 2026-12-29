// SPDX-License-Identifier: GPL-2.0-or-later
#include "watchsync.h"
#include "playback.h"
#include "resumemodel.h"
#include "vod.h"

#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>
#include <QUuid>

#include <atomic>
#include <thread>

namespace {
constexpr qint64 kLargest = 8 * 1024 * 1024;
constexpr int kMostFiles = 20;
const QString kPrefix = QStringLiteral("kijkluister-verder-");
}

struct WatchSync::Work {
    QString folder;
    QString own;
    QByteArray write;                        // leeg = niets nieuws
    bool ok = false;
    bool written = false;
    QList<QPair<QString, QByteArray>> read;
    std::atomic<bool> done = false;
};

WatchSync::WatchSync(const QString &dataDir, Vod *vod, ResumeModel *resume, QObject *parent)
    : QObject(parent)
    , m_dataDir(dataDir)
    , m_vod(vod)
    , m_resume(resume)
{
    QSettings settings(m_dataDir + QStringLiteral("/settings.ini"), QSettings::IniFormat);
    m_folder = settings.value(QStringLiteral("global/syncFolder")).toString();
    m_id = settings.value(QStringLiteral("global/syncId")).toString();
    m_every.setInterval(60000);
    connect(&m_every, &QTimer::timeout, this, &WatchSync::syncNow);
    m_soon.setSingleShot(true);
    m_soon.setInterval(4000);
    connect(&m_soon, &QTimer::timeout, this, &WatchSync::syncNow);
    m_poll.setInterval(100);
    connect(&m_poll, &QTimer::timeout, this, &WatchSync::poll);
    const auto soon = [this] {
        if (!m_folder.isEmpty() && !m_soon.isActive()) {
            m_soon.start();
        }
    };
    connect(vod, &Vod::watchChanged, this, soon);
    connect(resume, &ResumeModel::revisionChanged, this, soon);
    if (!m_folder.isEmpty()) {
        m_status = tr("aan");
        m_every.start();
        m_soon.start();
    }
}

WatchSync::~WatchSync() = default;

void WatchSync::setFolder(const QString &folder)
{
    QSettings settings(m_dataDir + QStringLiteral("/settings.ini"), QSettings::IniFormat);
    if (folder.isEmpty() && !m_folder.isEmpty() && !m_id.isEmpty()) {
        QFile::remove(QDir(m_folder).filePath(kPrefix + m_id + QStringLiteral(".json")));   // niets achterlaten
    }
    m_folder = folder;
    m_written.clear();
    m_seen.clear();
    settings.setValue(QStringLiteral("global/syncFolder"), folder);
    if (folder.isEmpty()) {
        m_every.stop();
        m_soon.stop();
        setStatus({}, 0);
        return;
    }
    if (m_id.isEmpty()) {
        m_id = QUuid::createUuid().toString(QUuid::Id128).left(16);
        settings.setValue(QStringLiteral("global/syncId"), m_id);
    }
    setStatus(tr("aan"), 0);
    m_every.start();
    syncNow();
}

void WatchSync::setStatus(const QString &status, int others)
{
    if (status != m_status || others != m_others) {
        m_status = status;
        m_others = others;
    }
    Q_EMIT changed();
}

void WatchSync::syncNow()
{
    if (m_folder.isEmpty() || m_id.isEmpty() || m_work || Playback::isPrivate()) {
        return;
    }
    const QJsonObject state{{QStringLiteral("app"), QStringLiteral("kijkluister")}, {QStringLiteral("version"), 1},
                            {QStringLiteral("titles"), m_vod->exportState()}, {QStringLiteral("files"), m_resume->exportState()}};
    const QByteArray data = QJsonDocument(state).toJson(QJsonDocument::Compact);
    m_work = std::make_shared<Work>();
    m_work->folder = m_folder;
    m_work->own = kPrefix + m_id + QStringLiteral(".json");
    if (data != m_written) {
        m_work->write = data;
    }
    std::thread([work = m_work] {
        QDir dir(work->folder);
        work->ok = dir.exists();
        if (work->ok && !work->write.isEmpty()) {
            QSaveFile file(dir.filePath(work->own));
            file.setDirectWriteFallback(true);   // sommige netwerkmappen kunnen niet hernoemen
            work->written = file.open(QIODevice::WriteOnly) && file.write(work->write) == work->write.size() && file.commit();
            work->ok = work->written;
        }
        const QFileInfoList files = dir.entryInfoList({kPrefix + QStringLiteral("*.json")}, QDir::Files, QDir::Time);
        for (const QFileInfo &info : files) {
            QFile f(info.filePath());
            if (info.fileName() != work->own && info.size() <= kLargest && work->read.size() < kMostFiles && f.open(QIODevice::ReadOnly)) {
                work->read.append({info.fileName(), f.readAll()});
            }
        }
        work->done = true;
    }).detach();
    m_poll.start();
}

void WatchSync::poll()
{
    if (!m_work || !m_work->done) {
        return;
    }
    m_poll.stop();
    const std::shared_ptr<Work> work = std::move(m_work);
    m_work.reset();
    if (work->folder != m_folder) {
        syncNow();   // intussen een andere map gekozen
        return;
    }
    if (work->written) {
        m_written = work->write;
    }
    int merged = 0;
    for (const auto &[name, data] : std::as_const(work->read)) {
        const QByteArray mark = QCryptographicHash::hash(data, QCryptographicHash::Sha1);
        if (m_seen.value(name) == mark) {
            continue;
        }
        const QJsonObject state = QJsonDocument::fromJson(data).object();
        if (state.value(QStringLiteral("app")) != QLatin1String("kijkluister")) {
            continue;   // half geschreven of iets anders: volgende keer opnieuw kijken
        }
        m_seen.insert(name, mark);
        m_vod->mergeState(state.value(QStringLiteral("titles")).toObject());
        m_resume->mergeState(state.value(QStringLiteral("files")).toObject());
        ++merged;
    }
    if (merged > 0 || work->written) {
        qInfo() << "Watch sync: written" << work->written << "other computers" << work->read.size() << "new" << merged;
    }
    setStatus(work->ok ? tr("aan") : tr("map niet bereikbaar"), int(work->read.size()));
    Q_EMIT synced();
}
