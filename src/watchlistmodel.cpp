// SPDX-License-Identifier: GPL-2.0-or-later
#include "watchlistmodel.h"

#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>

#include "iptvmodel.h"
#include "medialibrary.h"
#include "paths.h"
#include "securestore.h"

namespace {
QString text(const QVariantMap &map, const char *key)
{
    return map.value(QLatin1String(key)).toString();
}
}

WatchlistModel::WatchlistModel(const QString &dataDir, IptvModel *iptv, MediaLibrary *library, QObject *parent)
    : QAbstractListModel(parent)
    , m_dataDir(dataDir)
    , m_iptv(iptv)
    , m_library(library)
{
    load();
    // Gids en bibliotheek veranderen vaak achter elkaar: even wachten, dan één keer bijwerken
    m_soon.setSingleShot(true);
    m_soon.setInterval(1500);
    connect(&m_soon, &QTimer::timeout, this, &WatchlistModel::refresh);
    const auto soon = [this] {
        if (!m_soon.isActive()) {
            m_soon.start();
        }
    };
    connect(iptv, &IptvModel::epgChanged, this, soon);
    connect(iptv, &IptvModel::channelsChanged, this, soon);
    connect(library, &MediaLibrary::itemsChanged, this, soon);
    m_timer.setInterval(5 * 60000);
    connect(&m_timer, &QTimer::timeout, this, &WatchlistModel::refresh);
    m_timer.start();
    refresh();
}

QString WatchlistModel::file() const
{
    const QString profile = currentProfile();
    return m_dataDir + QStringLiteral("/watchlist%1.json").arg(profile.isEmpty() ? QString() : QLatin1Char('-') + profile);
}

void WatchlistModel::load()
{
    m_saved = QJsonDocument::fromJson(SecureStore::readFile(file())).array().toVariantList();
}

void WatchlistModel::store(const QVariantList &saved)
{
    m_saved = saved;
    SecureStore::writeFile(file(), QJsonDocument(QJsonArray::fromVariantList(m_saved)).toJson(QJsonDocument::Compact));
    refresh();
}

qsizetype WatchlistModel::find(const QString &key) const
{
    for (qsizetype i = 0; i < m_saved.size(); ++i) {
        if (text(m_saved.at(i).toMap(), "key") == key) {
            return i;
        }
    }
    return -1;
}

bool WatchlistModel::toggle(const QVariantMap &item)
{
    QVariantList saved = m_saved;
    const qsizetype at = find(text(item, "key"));
    if (at >= 0) {
        saved.removeAt(at);
    } else {
        saved.prepend(item);
    }
    store(saved);
    qInfo() << "Watchlist:" << (at < 0 ? "added" : "removed") << text(item, "kind") << m_saved.size();
    return at < 0;
}

bool WatchlistModel::hasTitle(const QString &path) const
{
    return find(path) >= 0;
}

bool WatchlistModel::toggleTitle(const QVariantMap &item)
{
    // 4.29: titels van de tv-aanbieder; genoeg erbij om hem later te openen, geen inloggegevens
    if (const QString key = text(item, "account").isEmpty() ? QString() : text(item, "key"); !key.isEmpty()) {
        QVariantMap keep;
        for (const char *name : {"key", "kind", "account", "id", "title", "poster", "backdrop", "category", "ext", "year", "rating", "adult"}) {
            if (item.contains(QLatin1String(name))) {
                keep.insert(QLatin1String(name), item.value(QLatin1String(name)));
            }
        }
        return toggle({{QStringLiteral("key"), QStringLiteral("vod:") + key}, {QStringLiteral("kind"), QStringLiteral("vod")}, {QStringLiteral("title"), text(item, "title")},
                       {QStringLiteral("year"), text(item, "year")}, {QStringLiteral("poster"), text(item, "poster")}, {QStringLiteral("backdrop"), text(item, "backdrop")},
                       {QStringLiteral("item"), keep}});
    }
    const QString path = text(item, "path");
    if (path.isEmpty()) {
        return false;
    }
    return toggle({{QStringLiteral("key"), path}, {QStringLiteral("kind"), text(item, "kind") == QLatin1String("show") ? QStringLiteral("show") : QStringLiteral("movie")},
                   {QStringLiteral("title"), text(item, "title")}, {QStringLiteral("year"), text(item, "year")},
                   {QStringLiteral("poster"), text(item, "poster")}, {QStringLiteral("backdrop"), text(item, "backdrop")}});
}

bool WatchlistModel::hasProgramme(const QString &title) const
{
    return find(QStringLiteral("tv:") + IptvModel::titleKey(title)) >= 0;
}

bool WatchlistModel::toggleProgramme(const QString &title, const QString &channel, const QString &url, const QString &logo)
{
    const QString key = IptvModel::titleKey(title);
    if (key.isEmpty()) {
        return false;
    }
    return toggle({{QStringLiteral("key"), QStringLiteral("tv:") + key}, {QStringLiteral("kind"), QStringLiteral("tv")}, {QStringLiteral("title"), title},
                   {QStringLiteral("channel"), channel}, {QStringLiteral("url"), url}, {QStringLiteral("logo"), logo}});
}

void WatchlistModel::remove(int row)
{
    if (row >= 0 && row < m_items.size()) {
        toggle(itemAt(row));
    }
}

void WatchlistModel::refresh()
{
    // Films en series: actuele titel en plaatjes uit de bibliotheek
    QHash<QString, QVariantMap> known;
    if (!m_saved.isEmpty()) {
        for (const QVariantList &list : {m_library->movies(), m_library->shows()}) {
            for (const QVariant &v : list) {
                const QVariantMap m = v.toMap();
                known.insert(text(m, "path"), m);
            }
        }
    }
    QHash<QString, QString> wanted;   // titel -> zender waar je hem bewaarde
    for (const QVariant &v : std::as_const(m_saved)) {
        const QVariantMap m = v.toMap();
        if (text(m, "kind") == QLatin1String("tv")) {
            wanted.insert(text(m, "key").mid(3), text(m, "url"));
        }
    }
    const QHash<QString, QVariantMap> airings = m_iptv->airings(wanted);
    QVariantList items;
    for (const QVariant &v : std::as_const(m_saved)) {
        QVariantMap m = v.toMap();
        if (m_hideAdult && m.value(QStringLiteral("item")).toMap().value(QStringLiteral("adult")).toBool()) {
            continue;
        }
        if (text(m, "kind") == QLatin1String("tv")) {
            const QVariantMap airing = airings.value(text(m, "key").mid(3));
            m.insert(airing);
            m[QStringLiteral("found")] = !airing.isEmpty();
            m[QStringLiteral("subtitle")] = (airing.isEmpty() ? tr("Nog niet in de gids") : text(airing, "time")) + QStringLiteral("  ·  ") + text(m, "channel");
        } else {
            const QVariantMap info = known.value(text(m, "key"));
            for (const char *key : {"title", "year", "poster", "backdrop"}) {
                if (!text(info, key).isEmpty()) {
                    m[QLatin1String(key)] = info.value(QLatin1String(key));
                }
            }
            const QString type = text(m, "kind") == QLatin1String("vod") ? text(m.value(QStringLiteral("item")).toMap(), "kind") : text(m, "kind");
            const QString kind = type == QLatin1String("show") ? tr("Serie") : tr("Film");
            m[QStringLiteral("subtitle")] = text(m, "year").isEmpty() ? kind : kind + QStringLiteral("  ·  ") + text(m, "year");
        }
        items.append(m);
    }
    const bool resized = items.size() != m_items.size();
    if (resized) {
        beginResetModel();
    }
    m_items = items;
    if (resized) {
        endResetModel();
        Q_EMIT countChanged();
    } else if (!m_items.isEmpty()) {
        Q_EMIT dataChanged(index(0), index(int(m_items.size()) - 1));
    }
    ++m_revision;
    Q_EMIT revisionChanged();
}

int WatchlistModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant WatchlistModel::data(const QModelIndex &index, int role) const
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

QHash<int, QByteArray> WatchlistModel::roleNames() const
{
    return {{NameRole, "name"}, {IconRole, "iconSource"}, {AccentRole, "accent"}, {PathRole, "path"}};
}

QVariantMap WatchlistModel::itemAt(int row) const
{
    return row >= 0 && row < m_items.size() ? m_items.at(row).toMap() : QVariantMap();
}

QString WatchlistModel::nameAt(int row) const { return text(itemAt(row), "title"); }
QString WatchlistModel::pathAt(int row) const { return QStringLiteral("watch:") + text(itemAt(row), "key"); }
QString WatchlistModel::backdropAt(int row) const { return text(itemAt(row), "backdrop"); }
QString WatchlistModel::subtitleAt(int row) const { return text(itemAt(row), "subtitle"); }
double WatchlistModel::progressAt(int row) const { return itemAt(row).value(QStringLiteral("progress"), text(itemAt(row), "kind") == QLatin1String("tv") ? 0.0 : -1.0).toDouble(); }

QString WatchlistModel::iconAt(int row) const
{
    const QVariantMap m = itemAt(row);
    return text(m, "kind") == QLatin1String("tv") ? text(m, "logo") : text(m, "poster");
}
