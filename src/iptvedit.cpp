// Zenders zelf bewerken: naam, categorie, logo en de volgorde binnen een categorie.
// De lijst van de aanbieder blijft zoals hij is; wijzigingen worden er na het laden overheen gelegd.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "iptvshared.h"

#include <QImageReader>

using namespace iptvshared;

void IptvModel::applyEdit(Channel &c) const
{
    if (c.edited) {
        // Eerst terug naar wat de aanbieder doorgeeft
        c.name = c.ownerName;
        c.group = c.ownerGroup;
        c.logo = c.ownerLogo;
        c.edited = false;
    }
    const auto found = m_edits.constFind(c.url);
    if (found == m_edits.constEnd()) {
        return;
    }
    const QVariantMap edit = found->toMap();
    c.ownerName = c.name;
    c.ownerGroup = c.group;
    c.ownerLogo = c.logo;
    c.edited = true;
    const auto take = [&edit](const char *key, QString &field) {
        const QString value = edit.value(QLatin1String(key)).toString();
        if (!value.isEmpty()) {
            field = value;
        }
    };
    if (!adultPattern().match(c.ownerGroup + QLatin1Char('\n') + c.ownerName).hasMatch()) {
        take("name", c.name);
        take("group", c.group);
    }
    take("logo", c.logo);
}

// Categorieën en aantallen opnieuw bepalen
void IptvModel::countGroups()
{
    m_allGroups.clear();
    m_groupCounts.clear();
    QSet<QString> provider;
    for (const Channel &c : std::as_const(m_all)) {
        provider.insert(c.edited ? c.ownerGroup : c.group);
        if (++m_groupCounts[c.group] == 1) {
            m_allGroups.append(c.group);   // volgorde van de aanbieder aanhouden
        }
    }
    // NPO & RTL en Regionale tv als eerste groepen na Alle zenders, met zelfgemaakte categorieën daar nog voor
    for (const QString &own : {regionalGroup, nlGroup}) {
        if (m_allGroups.removeAll(own) > 0) {
            m_allGroups.prepend(own);
        }
    }
    std::stable_partition(m_allGroups.begin(), m_allGroups.end(), [&provider](const QString &g) { return !provider.contains(g); });
}

void IptvModel::editsChanged()
{
    SecureStore::setValue(m_settings, QStringLiteral("iptv/edits"), m_edits);
    countGroups();
    applyGroups();
    if (!m_groups.contains(m_group)) {
        m_group = allGroup;
    }
    applyFilter();
    Q_EMIT channelsChanged();
    Q_EMIT filterChanged();
    Q_EMIT favoritesChanged();
    manageTouched();
}

void IptvModel::setEdit(const QString &url, const QString &key, const QString &value)
{
    QVariantMap edit = m_edits.value(url).toMap();
    const QString before = edit.value(key).toString();
    // Een vervangen eigen plaatje opruimen
    if (key == QLatin1String("logo") && before.startsWith(QLatin1String("file:")) && before != value) {
        QFile::remove(QUrl(before).toLocalFile());
    }
    if (value.isEmpty()) {
        edit.remove(key);
    } else {
        edit.insert(key, value);
    }
    if (edit.isEmpty()) {
        m_edits.remove(url);
    } else {
        m_edits.insert(url, edit);
    }
    for (Channel &c : m_all) {
        if (c.url == url) {
            applyEdit(c);
        }
    }
}

bool IptvModel::canRename(const QString &url) const
{
    const Channel *c = channelByUrl(url);
    return c && !adultPattern().match((c->edited ? c->ownerGroup : c->group) + QLatin1Char('\n') + c->matchName()).hasMatch();
}

bool IptvModel::setChannelName(const QString &url, const QString &name)
{
    if (!canRename(url)) {
        return false;
    }
    const QString clean = name.simplified().left(120);
    setEdit(url, QStringLiteral("name"), clean == channelByUrl(url)->matchName() ? QString() : clean);
    editsChanged();
    return true;
}

bool IptvModel::setChannelGroup(const QString &url, const QString &group)
{
    const QString clean = group.simplified().left(80);
    if (!canRename(url) || isFixedGroup(clean)) {
        return false;
    }
    const Channel *c = channelByUrl(url);
    // Zelf gemaakte naam opgeschoond, maar een naam van de aanbieder precies zo laten
    const QString target = m_allGroups.contains(group) ? group : clean;
    setEdit(url, QStringLiteral("group"), target == (c->edited ? c->ownerGroup : c->group) ? QString() : target);
    m_hiddenGroups.remove(target);
    m_settings.setValue(QStringLiteral("iptv/hiddenGroups"), QStringList(m_hiddenGroups.begin(), m_hiddenGroups.end()));
    editsChanged();
    return true;
}

bool IptvModel::setChannelLogo(const QString &url, const QString &address)
{
    const QUrl logo(address.trimmed());
    if (!channelByUrl(url) || !logo.isValid() || !logo.scheme().startsWith(QLatin1String("http")) || logo.host().isEmpty()) {
        return false;
    }
    m_badLogos.remove(logo.toString());
    setEdit(url, QStringLiteral("logo"), logo.toString());
    editsChanged();
    return true;
}

bool IptvModel::setChannelLogoFile(const QString &url, const QUrl &file)
{
    if (!channelByUrl(url)) {
        return false;
    }
    QImageReader reader(file.toLocalFile());
    reader.setAutoTransform(true);
    QImage image = reader.read();
    if (image.isNull()) {
        return false;
    }
    if (image.width() > 512 || image.height() > 512) {
        image = image.scaled(512, 512, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    // Een kopie bewaren: het origineel kan verplaatst worden. Telkens een nieuwe naam, anders toont Qt het oude plaatje
    const QString folder = m_dataDir + QStringLiteral("/logos");
    const QString target = QStringLiteral("%1/%2-%3.png").arg(folder, channelId(url)).arg(QDateTime::currentMSecsSinceEpoch());
    if (!QDir().mkpath(folder) || !image.save(target)) {
        return false;
    }
    setEdit(url, QStringLiteral("logo"), QUrl::fromLocalFile(target).toString());
    editsChanged();
    return true;
}

void IptvModel::resetChannel(const QString &url)
{
    setEdit(url, QStringLiteral("logo"), {});
    setEdit(url, QStringLiteral("name"), {});
    setEdit(url, QStringLiteral("group"), {});
    if (m_guideLinks.contains(url)) {
        setGuideLink(url, {});
    }
    editsChanged();
}

// Hoe goed lijken twee namen (guideName) op elkaar: 4 = gelijk, 0 = niet
int IptvModel::matchScore(const QString &own, const QString &other)
{
    if (own == other) {
        return 4;
    }
    if (qMin(own.size(), other.size()) < 3) {
        return 0;
    }
    return other.startsWith(own) || own.startsWith(other) ? 3 : other.contains(own) || own.contains(other) ? 2 : 0;
}

QVariantList IptvModel::logoChoices(const QString &url, const QString &query, int limit) const
{
    const Channel *channel = channelByUrl(url);
    if (!channel) {
        return {};
    }
    const QString needle = query.trimmed();
    const QString own = guideName(channel->matchName());
    struct Hit { QString name; QString logo; int score; };
    QList<Hit> hits;
    QSet<QString> seen;
    const auto look = [&](const QString &name, const QString &match, const QString &logo) {
        if (!logo.startsWith(QLatin1String("http")) || m_badLogos.contains(logo) || seen.contains(logo)) {
            return;
        }
        const int score = needle.isEmpty() ? matchScore(own, match)
                        : name.startsWith(needle, Qt::CaseInsensitive) ? 2 : name.contains(needle, Qt::CaseInsensitive) ? 1 : 0;
        if (score > 0) {
            seen.insert(logo);
            hits.append({name, logo, score});
        }
    };
    for (const Channel &c : m_all) {
        if (!adultPattern().match(c.group + QLatin1Char('\n') + c.name).hasMatch()) {
            look(c.name, needle.isEmpty() ? guideName(c.matchName()) : QString(), c.edited ? c.ownerLogo : c.logo);
        }
    }
    for (const GuideChannel &g : m_epg.channels) {
        look(g.name, g.match, g.icon);
    }
    std::stable_sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) {
        return a.score != b.score ? a.score > b.score : a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    QVariantList result;
    for (const Hit &h : std::as_const(hits)) {
        result.append(QVariantMap{{QStringLiteral("name"), h.name}, {QStringLiteral("logo"), h.logo}});
        if (result.size() >= limit) {
            break;
        }
    }
    return result;
}

// ---------------------------------------------------------------- volgorde binnen een categorie

bool IptvModel::canMoveChannels() const
{
    return m_search.trimmed().isEmpty() && m_group != allGroup && m_visible.size() > 1;
}

int IptvModel::moveChannel(int row, int delta)
{
    const int target = row + delta;
    if (!canMoveChannels() || row < 0 || row >= m_visible.size() || target < 0 || target >= m_visible.size() || delta == 0) {
        return -1;
    }
    if (m_group == favoritesGroup) {
        const QString url = m_all.at(m_visible.at(row)).url;
        moveFavorite(url, target + 1);
        return rowOf(url);
    }
    // Alleen deze regel verplaatsen: het raster blijft staan waar het staat
    if (beginMoveRows({}, row, row, {}, target > row ? target + 1 : target)) {
        m_visible.move(row, target);
        endMoveRows();
    }
    QStringList order;
    order.reserve(m_visible.size());
    for (int i : std::as_const(m_visible)) {
        order << channelId(m_all.at(i).url);
    }
    m_channelOrder.insert(m_group, order);
    Q_EMIT dataChanged(index(qMin(row, target)), index(qMax(row, target)), {NumberRole});
    return target;
}

void IptvModel::saveChannelOrder()
{
    QVariantMap order;
    for (auto it = m_channelOrder.constBegin(); it != m_channelOrder.constEnd(); ++it) {
        order.insert(it.key(), it.value());
    }
    m_settings.setValue(QStringLiteral("iptv/channelOrder"), order);
    manageTouched();
}

void IptvModel::resetChannelOrder(const QString &group)
{
    if (m_channelOrder.remove(group) > 0) {
        saveChannelOrder();
        applyFilter();
    }
}
