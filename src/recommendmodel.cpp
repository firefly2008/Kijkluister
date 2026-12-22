// SPDX-License-Identifier: GPL-2.0-or-later
#include "recommendmodel.h"
#include "iptvmodel.h"

RecommendModel::RecommendModel(IptvModel *iptv, QObject *parent)
    : QAbstractListModel(parent)
    , m_iptv(iptv)
{
    // Gids en kijkgeschiedenis veranderen vaak achter elkaar: even wachten, dan één keer rekenen
    m_soon.setSingleShot(true);
    m_soon.setInterval(1500);
    connect(&m_soon, &QTimer::timeout, this, &RecommendModel::refresh);
    auto soon = [this] { if (!m_soon.isActive()) m_soon.start(); };
    connect(iptv, &IptvModel::epgChanged, this, soon);
    connect(iptv, &IptvModel::channelsChanged, this, soon);
    connect(iptv, &IptvModel::favoritesChanged, this, soon);
    connect(iptv, &IptvModel::historyChanged, this, soon);
    m_timer.setInterval(5 * 60000);
    connect(&m_timer, &QTimer::timeout, this, &RecommendModel::refresh);
    m_timer.start();
    m_soon.start();
}

void RecommendModel::refresh()
{
    const QVariantList items = m_iptv->recommendations(12);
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

int RecommendModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant RecommendModel::data(const QModelIndex &index, int role) const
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

QHash<int, QByteArray> RecommendModel::roleNames() const
{
    return {{NameRole, "name"}, {IconRole, "iconSource"}, {AccentRole, "accent"}, {PathRole, "path"}};
}

QVariantMap RecommendModel::itemAt(int row) const
{
    return row >= 0 && row < m_items.size() ? m_items.at(row).toMap() : QVariantMap();
}

QString RecommendModel::nameAt(int row) const { return itemAt(row).value(QStringLiteral("title")).toString(); }
QString RecommendModel::iconAt(int row) const { return itemAt(row).value(QStringLiteral("logo")).toString(); }
QString RecommendModel::pathAt(int row) const { return QStringLiteral("tip:") + itemAt(row).value(QStringLiteral("url")).toString(); }

QString RecommendModel::subtitleAt(int row) const
{
    const QVariantMap m = itemAt(row);
    return m.isEmpty() ? QString()
                       : m.value(QStringLiteral("time")).toString() + QStringLiteral("  ·  ") + m.value(QStringLiteral("channel")).toString()
                             + QStringLiteral("  ·  ") + m.value(QStringLiteral("reason")).toString();
}

double RecommendModel::progressAt(int row) const
{
    return itemAt(row).value(QStringLiteral("progress")).toDouble();
}
