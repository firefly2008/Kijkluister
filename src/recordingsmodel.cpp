// SPDX-License-Identifier: GPL-2.0-or-later
#include "recordingsmodel.h"
#include "playback.h"

#include "paths.h"
#include "recorder.h"

#include <QFileInfo>
#include <QSettings>

namespace {
const int kMaxTiles = 20;
QString watchedKey()
{
    return QStringLiteral("recordings/watched");
}
}

RecordingsModel::RecordingsModel(Recorder *recorder, QObject *parent)
    : QAbstractListModel(parent)
    , m_recorder(recorder)
{
    const QStringList watched = QSettings(appSettingsFile(), QSettings::IniFormat).value(watchedKey()).toStringList();
    m_watched = QSet<QString>(watched.begin(), watched.end());
    connect(recorder, &Recorder::recordingsChanged, this, &RecordingsModel::refresh);
    connect(recorder, &Recorder::folderChanged, this, &RecordingsModel::refresh);
    connect(recorder, &Recorder::stateChanged, this, &RecordingsModel::refresh);
    refresh();
}

void RecordingsModel::refresh()
{
    QVariantList items;
    for (const QVariant &v : m_recorder->recordings()) {
        const QVariantMap m = v.toMap();
        // Een opname die nog loopt of bijna leeg is, staat er (nog) niet bij
        if (m.value(QStringLiteral("busy")).toBool() || m.value(QStringLiteral("size")).toLongLong() < 100000) {
            continue;
        }
        items.append(m);
        if (items.size() >= kMaxTiles) {
            break;
        }
    }
    const bool sizeChanged = items.size() != m_items.size();
    beginResetModel();
    m_items = items;
    endResetModel();
    if (sizeChanged) {
        Q_EMIT countChanged();
    }
    ++m_revision;
    Q_EMIT revisionChanged();
}

int RecordingsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_items.size());
}

QVariant RecordingsModel::data(const QModelIndex &index, int role) const
{
    const int row = index.row();
    switch (role) {
    case NameRole: return nameAt(row);
    case IconRole: return iconAt(row);
    case AccentRole: return accentAt(row);
    case PathRole: return pathAt(row);
    }
    return {};
}

QHash<int, QByteArray> RecordingsModel::roleNames() const
{
    return {{NameRole, "name"}, {IconRole, "iconSource"}, {AccentRole, "accent"}, {PathRole, "path"}};
}

static QVariantMap itemAt(const QVariantList &items, int row)
{
    return row >= 0 && row < items.size() ? items.at(row).toMap() : QVariantMap();
}

QString RecordingsModel::nameAt(int row) const
{
    return itemAt(m_items, row).value(QStringLiteral("name")).toString();
}

QString RecordingsModel::pathAt(int row) const
{
    return itemAt(m_items, row).value(QStringLiteral("path")).toString();
}

bool RecordingsModel::watchedAt(int row) const
{
    return m_watched.contains(QFileInfo(pathAt(row)).fileName());
}

QString RecordingsModel::subtitleAt(int row) const
{
    const QVariantMap m = itemAt(m_items, row);
    if (m.isEmpty()) {
        return {};
    }
    return (watchedAt(row) ? tr("✓ Gezien") : tr("● Nieuw")) + QStringLiteral("  ·  ") + m.value(QStringLiteral("date")).toString();
}

bool RecordingsModel::launch(int row)
{
    const QString path = pathAt(row);
    if (path.isEmpty()) {
        return false;
    }
    if (!Playback::isPrivate()) {
        setWatched(row, true);
    }
    return m_recorder->play(path);
}

void RecordingsModel::setWatched(int row, bool watched)
{
    const QString name = QFileInfo(pathAt(row)).fileName();
    if (name.isEmpty() || m_watched.contains(name) == watched) {
        return;
    }
    if (watched) {
        m_watched.insert(name);
    } else {
        m_watched.remove(name);
    }
    saveWatched();
    ++m_revision;
    Q_EMIT dataChanged(index(row), index(row));
    Q_EMIT revisionChanged();
}

bool RecordingsModel::remove(int row)
{
    const QString path = pathAt(row);
    if (path.isEmpty()) {
        return false;
    }
    m_watched.remove(QFileInfo(path).fileName());
    saveWatched();
    return m_recorder->remove(path);   // stuurt recordingsChanged -> refresh
}

void RecordingsModel::saveWatched() const
{
    // Alleen namen van opnames die er nog zijn bewaren
    QStringList keep;
    for (const QVariant &v : m_recorder->recordings()) {
        const QString name = QFileInfo(v.toMap().value(QStringLiteral("path")).toString()).fileName();
        if (m_watched.contains(name)) {
            keep.append(name);
        }
    }
    QSettings(appSettingsFile(), QSettings::IniFormat).setValue(watchedKey(), keep);
}
