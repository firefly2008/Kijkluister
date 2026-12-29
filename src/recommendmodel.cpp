// SPDX-License-Identifier: GPL-2.0-or-later
#include "recommendmodel.h"
#include "iptvmodel.h"
#include "ratings.h"
#include "streamsearch.h"
#include "vod.h"

RecommendModel::RecommendModel(IptvModel *iptv, Ratings *ratings, Vod *vod, QObject *parent)
    : QAbstractListModel(parent)
    , m_iptv(iptv)
    , m_ratings(ratings)
    , m_vod(vod)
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
    connect(ratings, &Ratings::changed, this, soon);
    connect(vod, &Vod::loaded, this, soon);
    connect(vod, &Vod::availableChanged, this, [this, soon] {
        m_prepared.invalidate();
        soon();
    });
    m_timer.setInterval(5 * 60000);
    connect(&m_timer, &QTimer::timeout, this, &RecommendModel::refresh);
    m_timer.start();
    m_soon.start();
}

void RecommendModel::setWithVod(bool on)
{
    if (on != m_withVod) {
        m_withVod = on;
        Q_EMIT withVodChanged();
        m_soon.start();
    }
}

void RecommendModel::refresh()
{
    QVariantList items = m_iptv->recommendations(12);
    // 4.26: ook films en series die je zelf hebt en die bij je duimen passen
    if (m_iptv->recommendEnabled()) {
        for (const QVariant &v : m_ratings->suggestions(6)) {
            const QVariantMap m = v.toMap();
            items.append(QVariantMap{
                {QStringLiteral("title"), m.value(QStringLiteral("title"))}, {QStringLiteral("logo"), m.value(QStringLiteral("poster"))},
                {QStringLiteral("backdrop"), m.value(QStringLiteral("backdrop"))}, {QStringLiteral("library"), m},
                {QStringLiteral("time"), m.value(QStringLiteral("kind")).toString() == QLatin1String("show") ? tr("Eigen serie") : tr("Eigen film")},
                {QStringLiteral("channel"), m.value(QStringLiteral("genres"))}, {QStringLiteral("reason"), tr("Past bij je duimen omhoog")},
            });
        }
        // 4.32: en films en series van de tv-aanbieder. De lijst alleen ophalen als er iets te raden valt
        if (m_withVod && m_vod->available() && m_ratings->likes()) {
            // Ook na een mislukte poging komt loaded(): niet meteen weer vragen
            if (!m_prepared.isValid() || m_prepared.hasExpired(3600 * 1000)) {
                m_prepared.start();
                m_vod->prepare();
            }
            for (const QVariant &v : m_ratings->vodSuggestions(*m_vod, 6)) {
                const QVariantMap m = v.toMap();
                items.append(QVariantMap{
                    {QStringLiteral("title"), StreamSearch::plainTitle(m.value(QStringLiteral("title")).toString())}, {QStringLiteral("logo"), m.value(QStringLiteral("poster"))},
                    {QStringLiteral("vod"), m},
                    {QStringLiteral("time"), m.value(QStringLiteral("kind")).toString() == QLatin1String("show") ? tr("Serie van je tv-aanbieder") : tr("Film van je tv-aanbieder")},
                    {QStringLiteral("channel"), m.value(QStringLiteral("genres"))}, {QStringLiteral("reason"), tr("Past bij je duimen omhoog")},
                });
            }
        }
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
QString RecommendModel::pathAt(int row) const
{
    const QVariantMap m = itemAt(row);
    if (m.contains(QStringLiteral("vod"))) {
        return QStringLiteral("tip:") + m.value(QStringLiteral("vod")).toMap().value(QStringLiteral("key")).toString();
    }
    return QStringLiteral("tip:") + (m.contains(QStringLiteral("library")) ? m.value(QStringLiteral("library")).toMap().value(QStringLiteral("path")) : m.value(QStringLiteral("url"))).toString();
}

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
