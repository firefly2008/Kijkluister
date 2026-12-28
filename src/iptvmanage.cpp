// Zenderbeheer: categorieën verbergen en sorteren, uitgezette en dode zenders, beeldkwaliteit
// en zelf een gids aan een zender koppelen. Het testen zelf staat in channeltest.cpp.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "iptvshared.h"

using namespace iptvshared;

void IptvModel::loadManage()
{
    const QStringList hidden = m_settings.value(QStringLiteral("iptv/hiddenGroups")).toStringList();
    m_hiddenGroups = QSet<QString>(hidden.begin(), hidden.end());
    m_groupOrder = m_settings.value(QStringLiteral("iptv/groupOrder")).toStringList();
    m_groupSort = m_settings.value(QStringLiteral("iptv/groupSort"), QStringLiteral("provider")).toString();
    m_bestFirst = m_settings.value(QStringLiteral("iptv/bestFirst"), true).toBool();
    // Versleuteld: de adressen bevatten vaak gebruikersnaam en wachtwoord
    const QStringList off = SecureStore::value(m_settings, QStringLiteral("iptv/off")).toStringList();
    m_off = QSet<QString>(off.begin(), off.end());
    m_guideLinks = SecureStore::value(m_settings, QStringLiteral("iptv/guideLinks")).toMap();
    m_edits = SecureStore::value(m_settings, QStringLiteral("iptv/edits")).toMap();
    const QVariantMap order = m_settings.value(QStringLiteral("iptv/channelOrder")).toMap();
    for (auto it = order.constBegin(); it != order.constEnd(); ++it) {
        m_channelOrder.insert(it.key(), it.value().toStringList());
    }
    const QJsonObject states = QJsonDocument::fromJson(SecureStore::readFile(m_dataDir + QStringLiteral("/iptv-states.json"))).object();
    for (auto it = states.constBegin(); it != states.constEnd(); ++it) {
        const QJsonArray a = it.value().toArray();
        const int state = a.at(0).toInt();
        if (state >= Unknown && state <= Refused) {
            m_states.insert(it.key(), {State(state), a.at(1).toInt(), qint64(a.at(2).toDouble())});
        }
    }
}

void IptvModel::saveStates() const
{
    // Uitslagen van meer dan drie maanden geleden zeggen niets meer
    const qint64 oldest = QDateTime::currentSecsSinceEpoch() - 90 * 86400LL;
    QJsonObject states;
    for (auto it = m_states.constBegin(); it != m_states.constEnd(); ++it) {
        if (it->when >= oldest) {
            states.insert(it.key(), QJsonArray{int(it->state), it->height, double(it->when)});
        }
    }
    SecureStore::writeFile(m_dataDir + QStringLiteral("/iptv-states.json"), QJsonDocument(states).toJson(QJsonDocument::Compact));
}

void IptvModel::manageTouched()
{
    ++m_manageRevision;
    Q_EMIT manageChanged();
}

// ---------------------------------------------------------------- categorieën

bool IptvModel::isFixedGroup(const QString &group)
{
    return group == favoritesGroup || group == allGroup;
}

bool IptvModel::offered(const Channel &c) const
{
    return m_favorites.contains(c.url) || (!m_off.contains(c.url) && !m_hiddenGroups.contains(c.group));
}

QStringList IptvModel::orderedGroups() const
{
    QStringList groups = m_allGroups;
    if (m_groupSort == QLatin1String("alpha")) {
        const auto own = [](const QString &g) { return g == nlGroup || g == regionalGroup; };
        std::stable_sort(groups.begin(), groups.end(), [&own](const QString &a, const QString &b) {
            if (own(a) || own(b)) {
                return own(a) && !own(b);   // blijven bovenaan
            }
            return a.compare(b, Qt::CaseInsensitive) < 0;
        });
    } else if (m_groupSort == QLatin1String("own")) {
        QHash<QString, int> place;
        for (int i = 0; i < m_groupOrder.size(); ++i) {
            place.insert(m_groupOrder.at(i), i);
        }
        // Nieuwe categorieën van de aanbieder komen achteraan
        const int last = int(m_groupOrder.size());
        std::stable_sort(groups.begin(), groups.end(), [&place, last](const QString &a, const QString &b) {
            return place.value(a, last) < place.value(b, last);
        });
    }
    return groups;
}

void IptvModel::applyGroups()
{
    QStringList groups{favoritesGroup, allGroup};
    for (const QString &g : orderedGroups()) {
        if (!m_hiddenGroups.contains(g)) {
            groups << g;
        }
    }
    m_groups = groups;
}

QVariantList IptvModel::groupRows(const QString &filter) const
{
    const QString needle = filter.trimmed();
    QVariantList rows;
    for (const QString &g : orderedGroups()) {
        if (needle.isEmpty() || g.contains(needle, Qt::CaseInsensitive)) {
            rows.append(QVariantMap{{QStringLiteral("name"), g}, {QStringLiteral("count"), m_groupCounts.value(g)},
                                    {QStringLiteral("hidden"), m_hiddenGroups.contains(g)}});
        }
    }
    return rows;
}

void IptvModel::setGroupsHidden(const QStringList &names, bool hidden)
{
    for (const QString &name : names) {
        if (hidden && !isFixedGroup(name)) {
            m_hiddenGroups.insert(name);
        } else {
            m_hiddenGroups.remove(name);
        }
    }
    m_settings.setValue(QStringLiteral("iptv/hiddenGroups"), QStringList(m_hiddenGroups.begin(), m_hiddenGroups.end()));
    applyGroups();
    if (!m_groups.contains(m_group)) {
        m_group = allGroup;
    }
    applyFilter();
    qInfo() << "IPTV: hidden categories" << m_hiddenGroups.size();
    Q_EMIT channelsChanged();
    Q_EMIT filterChanged();
    manageTouched();
}

void IptvModel::setGroupSort(const QString &sort)
{
    if (sort == m_groupSort) {
        return;
    }
    if (sort == QLatin1String("own") && m_groupOrder.isEmpty()) {
        m_groupOrder = orderedGroups();   // begin met wat er nu staat
        m_settings.setValue(QStringLiteral("iptv/groupOrder"), m_groupOrder);
    }
    m_groupSort = sort;
    m_settings.setValue(QStringLiteral("iptv/groupSort"), sort);
    applyGroups();
    Q_EMIT channelsChanged();
    manageTouched();
}

void IptvModel::moveGroup(const QString &name, int delta, bool skipHidden)
{
    QStringList order = orderedGroups();
    const int from = int(order.indexOf(name));
    if (from < 0) {
        return;
    }
    int to = delta == 0 ? 0 : from + delta;
    while (skipHidden && delta != 0 && to > 0 && to < order.size() - 1 && m_hiddenGroups.contains(order.at(to))) {
        to += delta < 0 ? -1 : 1;
    }
    order.move(from, qBound(0, to, int(order.size()) - 1));
    // Categorieën die er nu even niet zijn (bron onbereikbaar) hun plaats laten houden
    for (const QString &g : std::as_const(m_groupOrder)) {
        if (!order.contains(g)) {
            order << g;
        }
    }
    m_groupOrder = order;
    m_groupSort = QStringLiteral("own");
    m_settings.setValue(QStringLiteral("iptv/groupOrder"), m_groupOrder);
    m_settings.setValue(QStringLiteral("iptv/groupSort"), m_groupSort);
    applyGroups();
    Q_EMIT channelsChanged();
    manageTouched();
}

QString IptvModel::groupPrefix(const QString &group)
{
    // "ES | LALIGA", "|ES| SPORT", "[ES] NEWS", "ES: KIDS", "ES - CINE"
    static const QRegularExpression prefix(QStringLiteral("^[\\s|\\[(]*([A-Za-z]{2,4})(?:\\s*[|:\\])►▎┃]|\\s+[-–]\\s)"));
    return prefix.match(group).captured(1).toUpper();
}

QStringList IptvModel::groupsWithPrefix(const QString &prefix) const
{
    QStringList names;
    for (const QString &g : m_allGroups) {
        if (!prefix.isEmpty() && groupPrefix(g) == prefix) {
            names << g;
        }
    }
    return names;
}

// ---------------------------------------------------------------- kwaliteit

int IptvModel::heightFromName(const QString &name)
{
    // KC: ook kleine hoofdletters zoals "ᴴᴰ" en "ᵁᴴᴰ" worden gewone letters
    const QString s = name.normalized(QString::NormalizationForm_KC).toUpper();
    static const QRegularExpression uhd8(QStringLiteral("\\b(8K|4320P)\\b"));
    static const QRegularExpression uhd(QStringLiteral("\\b(4K\\+?|UHD|ULTRA ?HD|2160P?)\\b"));
    static const QRegularExpression fhd(QStringLiteral("\\b(FHD|FULL ?HD|1080[PI]?)\\b"));
    static const QRegularExpression hd(QStringLiteral("\\b(HD|HQ|720P?)\\b"));
    static const QRegularExpression sd(QStringLiteral("\\b(SD|LQ|576[PI]?|480[PI]?)\\b"));
    return s.contains(uhd8) ? 4320 : s.contains(uhd) ? 2160 : s.contains(fhd) ? 1080 : s.contains(hd) ? 720 : s.contains(sd) ? 576 : 0;
}

QString IptvModel::qualityLabel(int height)
{
    // Ruime grenzen: breedbeeldfilms en sommige zenders hebben iets minder regels
    return height >= 3000 ? QStringLiteral("8K") : height >= 1600 ? QStringLiteral("4K") : height >= 1000 ? QStringLiteral("Full HD")
         : height >= 700 ? QStringLiteral("HD") : height > 0 ? QStringLiteral("SD") : QString();
}

int IptvModel::heightOf(const Channel &c) const
{
    // Gemeten gaat voor: in de naam staat vaak meer dan je krijgt
    const auto state = m_states.constFind(c.url);
    return state != m_states.constEnd() && state->height > 0 ? state->height : heightFromName(c.matchName());
}

QString IptvModel::qualityOf(const QString &url) const
{
    const Channel *c = channelByUrl(url);
    return c ? qualityLabel(heightOf(*c)) : QString();
}

const QString &IptvModel::versionKey(const Channel &c)
{
    if (c.version.isEmpty()) {
        // NPO en RTL op hun eigen site horen niet bij de zenders van een aanbieder
        c.version = c.url.startsWith(webPrefix) ? c.url : countryOf(c.matchName(), c.epgId) + QLatin1Char('/') + guideName(c.matchName());
    }
    return c.version;
}

// Versies van dezelfde zender (SD, HD, 4K) bij elkaar op de plaats van de eerste, de beste bovenaan en een dode onderaan
void IptvModel::orderVersions(QList<int> &rows) const
{
    if (!m_bestFirst) {
        return;
    }
    QHash<QString, int> place;
    QList<QList<int>> versions;
    for (int i : std::as_const(rows)) {
        const QString &key = versionKey(m_all.at(i));
        const auto known = place.constFind(key);
        if (known == place.constEnd()) {
            place.insert(key, int(versions.size()));
            versions.append(QList<int>{i});
        } else {
            versions[*known].append(i);
        }
    }
    rows.clear();
    for (QList<int> &list : versions) {
        if (list.size() > 1) {
            QHash<int, int> rank;
            for (int i : std::as_const(list)) {
                const Channel &c = m_all.at(i);
                const int height = heightOf(c);
                // Onbekend: beter dan wat zichzelf SD noemt, minder dan HD
                rank.insert(i, m_states.value(c.url).state == Dead ? -1 : height > 0 ? height : 600);
            }
            std::stable_sort(list.begin(), list.end(), [&rank](int a, int b) { return rank.value(a) > rank.value(b); });
        }
        rows += list;
    }
}

void IptvModel::setBestFirst(bool on)
{
    if (on == m_bestFirst) {
        return;
    }
    m_bestFirst = on;
    m_settings.setValue(QStringLiteral("iptv/bestFirst"), on);
    applyFilter();
    manageTouched();
}

// ---------------------------------------------------------------- testen en uitzetten

QList<IptvModel::TestItem> IptvModel::testItems(const QString &scope, const QString &group) const
{
    QList<TestItem> items;
    QSet<QString> seen;
    for (const Channel &c : m_all) {
        // Alleen wat ffmpeg kan openen (zie Components::kStreamProtocols); NPO en RTL lopen via hun eigen site
        static const QRegularExpression testable(QStringLiteral("^(https?|rtmps?|udp|rtp)://"), QRegularExpression::CaseInsensitiveOption);
        if (seen.contains(c.url) || !testable.match(c.url).hasMatch()) {
            continue;
        }
        const bool wanted = scope == QLatin1String("off") ? isOff(c)
                          : isOff(c) ? false
                          : scope == QLatin1String("favorites") ? m_favorites.contains(c.url)
                          : scope == QLatin1String("group") ? c.group == group
                          : offered(c);
        if (wanted) {
            seen.insert(c.url);
            items.append({c.url, c.name});
        }
    }
    return items;
}

void IptvModel::setChannelState(const QString &url, State state, int height)
{
    ChannelState &s = m_states[url];
    s.state = state;
    if (height > 0) {
        s.height = height;
    }
    s.when = QDateTime::currentSecsSinceEpoch();
    if (const int row = rowOf(url); row >= 0) {
        Q_EMIT dataChanged(index(row), index(row), {QualityRole, DeadRole});
    }
}

void IptvModel::statesReady()
{
    saveStates();
    applyFilter();
    manageTouched();
}

void IptvModel::noteWorking(const QString &url, int height)
{
    // Tijdens het kijken: niet opnieuw ordenen, anders verschuift de zender die speelt
    const ChannelState known = m_states.value(url);
    if (!channelByUrl(url) || (known.state == Works && (height <= 0 || known.height == height))) {
        return;
    }
    setChannelState(url, Works, height);
    saveStates();
    manageTouched();
}

QVariantList IptvModel::deadChannels() const
{
    QVariantList result;
    QSet<QString> seen;
    for (const Channel &c : m_all) {
        if (m_states.value(c.url).state == Dead && !m_off.contains(c.url) && !m_favorites.contains(c.url) && !seen.contains(c.url)) {
            seen.insert(c.url);
            result.append(QVariantMap{{QStringLiteral("name"), c.name}, {QStringLiteral("group"), c.group}, {QStringLiteral("url"), c.url}});
        }
    }
    return result;
}

QVariantList IptvModel::offChannels() const
{
    QVariantList result;
    QSet<QString> seen;
    for (const Channel &c : m_all) {
        if (isOff(c) && !seen.contains(c.url)) {
            seen.insert(c.url);
            result.append(QVariantMap{{QStringLiteral("name"), c.name}, {QStringLiteral("group"), c.group}, {QStringLiteral("url"), c.url}});
        }
    }
    return result;
}

void IptvModel::setChannelsOff(const QStringList &urls, bool off)
{
    for (const QString &url : urls) {
        if (off) {
            m_off.insert(url);
        } else {
            m_off.remove(url);
        }
    }
    SecureStore::setValue(m_settings, QStringLiteral("iptv/off"), QStringList(m_off.begin(), m_off.end()));
    applyFilter();
    qInfo() << "IPTV: channels switched off" << m_off.size();
    manageTouched();
}

// ---------------------------------------------------------------- gids zelf koppelen

QVariantList IptvModel::guideChoices(const QString &url, const QString &query, int limit) const
{
    const Channel *channel = channelByUrl(url);
    if (!channel) {
        return {};
    }
    const QString needle = query.trimmed();
    const QString own = guideName(channel->matchName());
    struct Hit { QString id; const GuideChannel *guide; int score; };
    QList<Hit> hits;
    for (auto it = m_epg.channels.constBegin(); it != m_epg.channels.constEnd(); ++it) {
        int score = 0;
        if (!needle.isEmpty()) {
            if (!it->name.contains(needle, Qt::CaseInsensitive) && !it.key().contains(needle, Qt::CaseInsensitive)) {
                continue;
            }
            score = it->name.startsWith(needle, Qt::CaseInsensitive) ? 2 : 1;
        } else {
            score = matchScore(own, it->match);
        }
        hits.append({it.key(), &it.value(), score});
    }
    std::sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) {
        const int order = a.guide->name.compare(b.guide->name, Qt::CaseInsensitive);
        return a.score != b.score ? a.score > b.score : order != 0 ? order < 0 : a.id < b.id;
    });
    const QString current = epgKey(*channel);
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    QVariantList result;
    for (const Hit &h : std::as_const(hits)) {
        QString title = h.guide->nowStop > now ? h.guide->now : QString();
        if (const auto list = m_epg.programmes.constFind(h.id); list != m_epg.programmes.constEnd()) {
            for (const Programme &p : *list) {
                if (p.start <= now && p.stop > now) {
                    title = p.title;
                    break;
                }
            }
        }
        result.append(QVariantMap{{QStringLiteral("id"), h.id}, {QStringLiteral("name"), h.guide->name},
                                  {QStringLiteral("now"), title}, {QStringLiteral("chosen"), h.id == current}});
        if (result.size() >= limit) {
            break;
        }
    }
    return result;
}

int IptvModel::setGuideLink(const QString &url, const QString &guideId)
{
    const Channel *channel = channelByUrl(url);
    if (!channel) {
        return 0;
    }
    const QString key = versionKey(*channel);
    const bool countryKnown = !key.startsWith(QLatin1Char('/'));
    QSet<QString> urls{url};
    for (const Channel &c : std::as_const(m_all)) {
        // Zonder land in de naam kan "Sky Sport" in een andere categorie van een ander land zijn
        if (versionKey(c) == key && (countryKnown || c.group == channel->group)) {
            urls.insert(c.url);
        }
    }
    for (const QString &u : std::as_const(urls)) {
        if (guideId.isEmpty()) {
            m_guideLinks.remove(u);
        } else {
            m_guideLinks.insert(u, guideId);
        }
    }
    SecureStore::setValue(m_settings, QStringLiteral("iptv/guideLinks"), m_guideLinks);
    qInfo() << "IPTV: guide linked for" << urls.size() << "channel(s)";
    // Van zenders buiten je lijst bewaart Kijkluister geen programma's: dan de gids opnieuw lezen
    if (!guideId.isEmpty() && guideId != QLatin1String("-") && !m_epg.programmes.contains(guideId)) {
        reloadEpg();
    }
    ++m_epgRevision;
    Q_EMIT epgChanged();
    manageTouched();
    return int(urls.size());
}

bool IptvModel::selfTestManage()
{
    const auto height = [](const char *name) { return heightFromName(QString::fromUtf8(name)); };
    const auto prefix = [](const char *name) { return groupPrefix(QString::fromUtf8(name)); };
    const bool quality = height("NL: RTL 4 ᵁᴴᴰ") == 2160 && height("RTL 4 FHD") == 1080 && height("RTL 4 HD") == 720 && height("RTL 4 (4K)") == 2160
                         && height("RTL 4") == 0 && height("Shada TV") == 0 && qualityLabel(1080) == QLatin1String("Full HD") && qualityLabel(576) == QLatin1String("SD");
    const bool prefixes = prefix("ES | LALIGA VIP") == QLatin1String("ES") && prefix("|es| Sport") == QLatin1String("ES") && prefix("[ES] News") == QLatin1String("ES")
                          && prefix("ES - Cine") == QLatin1String("ES") && prefix("Nederland").isEmpty() && prefix("Sci-Fi").isEmpty();
    return quality && prefixes;
}
