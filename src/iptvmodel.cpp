// SPDX-License-Identifier: GPL-2.0-or-later
#include "iptvshared.h"
#include "streamoptions.h"

using namespace iptvshared;


IptvModel::IptvModel(const QString &dataDir, QObject *parent)
    : QAbstractListModel(parent)
    , m_dataDir(dataDir)
    , m_settings(dataDir + QStringLiteral("/settings.ini"), QSettings::IniFormat)
{
    m_sources = SecureStore::value(m_settings, QStringLiteral("iptv/sources")).toList();
    // Versleuteld: de adressen van zenders bevatten vaak gebruikersnaam en wachtwoord
    m_favoriteOrder = SecureStore::value(m_settings, QStringLiteral("iptv/favorites")).toStringList();
    m_favoriteOrder.removeDuplicates();
    m_favorites = QSet<QString>(m_favoriteOrder.begin(), m_favoriteOrder.end());
    m_group = m_favorites.isEmpty() ? allGroup : favoritesGroup;
    loadManage();
    loadCache();
    rebuildGroups();
    // Tot 4.24 hadden favorieten geen eigen volgorde: eenmalig in de volgorde van de zenderlijst zetten
    if (!m_settings.value(QStringLiteral("iptv/favoritesOrdered")).toBool()) {
        m_settings.setValue(QStringLiteral("iptv/favoritesOrdered"), true);
        QStringList ordered;
        for (const Channel &c : std::as_const(m_all)) {
            if (m_favorites.contains(c.url) && !ordered.contains(c.url)) {
                ordered << c.url;
            }
        }
        for (const QString &u : std::as_const(m_favoriteOrder)) {
            if (!ordered.contains(u)) {
                ordered << u;
            }
        }
        m_favoriteOrder = ordered;
        saveFavorites();
    }
    rebuildFavorites();
    loadHistory();
    applyFilter();
    m_epgUrls = SecureStore::value(m_settings, QStringLiteral("iptv/epgUrls")).toStringList();
    m_extraEpgUrls = m_settings.value(QStringLiteral("iptv/extraEpg")).toStringList();
    m_epgUrls.removeIf([](const QString &u) { return u.contains(QLatin1String("firefly2008/bigscreen-host-windows")); });
    // Bestaande installaties met gratis zenders: gratis gids er meteen bij
    for (const QVariant &v : std::as_const(m_sources)) {
        if (v.toMap().value(QStringLiteral("free")).toBool() && !m_epgUrls.contains(freeGuideUrl())) {
            m_epgUrls << freeGuideUrl();
        }
    }
    for (const QString &u : std::as_const(m_extraEpgUrls)) {
        if (!m_epgUrls.contains(u)) {
            m_epgUrls << u;
        }
    }
    if (!m_epgUrls.contains(nlGuideUrl())) {
        m_epgUrls << nlGuideUrl();
    }
    m_reminders = SecureStore::value(m_settings, QStringLiteral("iptv/reminders")).toList();
    m_seriesRules = SecureStore::value(m_settings, QStringLiteral("iptv/series")).toList();
    // Herinneringen en series: elke halve minuut kijken
    auto *tick = new QTimer(this);
    tick->setInterval(30000);
    connect(tick, &QTimer::timeout, this, &IptvModel::checkReminders);
    tick->start();
    connect(this, &IptvModel::epgChanged, this, [this] {
        static qint64 lastPlan = 0;
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        if (!m_seriesRules.isEmpty() && now - lastPlan > 600) {
            lastPlan = now;
            QTimer::singleShot(0, this, &IptvModel::planSeries);
        }
    });
    // 4.3.1: M3U-links van een Xtream-paneel krijgen nu ook de gids; eenmalig de lijst opnieuw laden
    if (!m_settings.value(QStringLiteral("iptv/xtreamLinkGuide")).toBool()) {
        m_settings.setValue(QStringLiteral("iptv/xtreamLinkGuide"), true);
        for (const QVariant &v : std::as_const(m_sources)) {
            const QVariantMap source = v.toMap();
            if (source.value(QStringLiteral("type")).toString() != QLatin1String("xtream") && xtreamLoginFor(source).valid()) {
                QTimer::singleShot(3000, this, &IptvModel::reload);
                break;
            }
        }
    }
    connect(&m_epgWatcher, &QFutureWatcher<EpgData>::finished, this, [this] {
        const EpgData old = m_epg;
        m_epg = m_epgWatcher.result();
        rebuildEpgIndex();
        mergePastProgrammes(old);   // terugkijken: veel gidsen bevatten alleen vandaag en later
        m_epgBusy = false;
        saveEpgCache();
        ++m_epgRevision;
        m_epgStatus = m_epg.programmes.isEmpty() ? tr("Geen gids gevonden") : tr("Gids: %1 zenders").arg(m_epg.programmes.size());
        qInfo() << "EPG ready:" << m_epg.programmes.size() << "channels";
        Q_EMIT epgChanged();
        if (m_epgAgain) {
            m_epgAgain = false;
            reloadEpg();
        }
    });
    countCountries();
    // Gids uit het geheugen van de vorige keer; is die ouder dan 6 uur, opnieuw ophalen
    if (!loadEpgCache() && !m_all.isEmpty()) {
        QMetaObject::invokeMethod(this, &IptvModel::reloadEpg, Qt::QueuedConnection);
    }
    setStatus(m_all.isEmpty() ? QString() : tr("%1 zenders").arg(m_all.size()), false);
}

int IptvModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_visible.size();
}

QVariant IptvModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_visible.size()) {
        return {};
    }
    const Channel &c = m_all.at(m_visible.at(index.row()));
    switch (role) {
    case NameRole:
        return m_favorites.contains(c.url) ? QStringLiteral("★ ") + c.name : c.name;
    case IconRole:
        return c.logo;
    case AccentRole:
        return QColor(QStringLiteral("#22252b"));
    case GroupRole:
        return c.group;
    case UrlRole:
        return c.url;
    case FavoriteRole:
        return m_favorites.contains(c.url);
    case NumberRole:
        return numberFor(index.row());
    case QualityRole:
        return qualityLabel(heightOf(c));
    case DeadRole:
        return m_states.value(c.url).state == Dead;
    }
    return {};
}

QHash<int, QByteArray> IptvModel::roleNames() const
{
    return {{NameRole, "name"}, {IconRole, "iconSource"}, {AccentRole, "accent"}, {GroupRole, "group"},
            {UrlRole, "url"}, {FavoriteRole, "favorite"}, {NumberRole, "number"},
            {QualityRole, "quality"}, {DeadRole, "dead"}};
}

void IptvModel::setGroup(const QString &group)
{
    m_groupChosen = true;
    if (group == m_group) {
        return;
    }
    m_group = group;
    applyFilter();
    Q_EMIT filterChanged();
}

void IptvModel::setSearch(const QString &search)
{
    if (search == m_search) {
        return;
    }
    m_search = search;
    applyFilter();
    Q_EMIT filterChanged();
}

void IptvModel::applyFilter()
{
    const QString needle = m_search.trimmed();
    QList<int> visible;
    for (int i = 0; i < m_all.size(); ++i) {
        const Channel &c = m_all.at(i);
        if (isOff(c)) {
            continue;
        }
        if (!needle.isEmpty()) {
            // Zoeken gaat over alle zenders, behalve wat je zelf verborgen hebt
            if (!c.name.contains(needle, Qt::CaseInsensitive) || !offered(c)) {
                continue;
            }
        } else if (m_group == favoritesGroup) {
            if (!m_favNumbers.contains(c.url)) {
                continue;
            }
        } else if (m_group == allGroup ? m_hiddenGroups.contains(c.group) : c.group != m_group) {
            continue;
        }
        visible.append(i);
    }
    if (needle.isEmpty() && m_group == favoritesGroup) {
        // Eigen volgorde; staat een zender twee keer in de lijst, dan alleen de eerste
        QSet<QString> seen;
        visible.removeIf([&](int i) {
            const QString &url = m_all.at(i).url;
            const bool twice = seen.contains(url);
            seen.insert(url);
            return twice;
        });
        std::sort(visible.begin(), visible.end(), [this](int a, int b) {
            return m_favNumbers.value(m_all.at(a).url) < m_favNumbers.value(m_all.at(b).url);
        });
    } else if (needle.isEmpty() && m_channelOrder.contains(m_group)) {
        // Zelf gesorteerd; nieuwe zenders komen achteraan
        const QStringList &order = m_channelOrder[m_group];
        QHash<QString, int> place;
        for (int i = 0; i < order.size(); ++i) {
            place.insert(order.at(i), i);
        }
        QHash<int, int> rank;
        for (int i : std::as_const(visible)) {
            rank.insert(i, place.value(channelId(m_all.at(i).url), int(order.size())));
        }
        std::stable_sort(visible.begin(), visible.end(), [&rank](int a, int b) { return rank.value(a) < rank.value(b); });
    } else {
        orderVersions(visible);
    }
    beginResetModel();
    m_visible = visible;
    endResetModel();
    Q_EMIT countChanged();
}

namespace {
// Regionale omroepen van Nederland (vrije streams van de omroepen zelf; lijst via iptv-org,
// getest november 2026). Altijd aanwezig, ook zonder eigen IPTV-bron: tegel "Regionale tv".
struct Regional {
    const char *name;
    const char *url;
    const char *logo;
    const char *epg;
};
const Regional regionals[] = {
    {"NH", "https://takeoff.jetstre.am/?account=nhnieuws&file=live&output=playlist.m3u8&protocol=https&service=wowza&type=live", "https://i.imgur.com/SPkK4md.png", "NH.nl"},
    {"AT5", "https://takeoff.jetstre.am/?account=atvijf&file=live&output=playlist.m3u8&protocol=https&service=wowza&type=live", "https://i.imgur.com/iAiSlEL.png", "AT5.nl"},
    {"RTV Utrecht", "https://d18rwjdhpr8dcw.cloudfront.net/live/rtvutrecht/rtvutrecht/index.m3u8", "https://i.imgur.com/nrvs30l.png", "RTVUtrecht.nl"},
    {"Omroep Gelderland", "https://d2od87akyl46nm.cloudfront.net/live/omroepgelderland/tvgelderland-hls/index.m3u8", "https://i.imgur.com/G08hKit.png", "OmroepGelderland.nl"},
    {"Omroep Brabant", "https://d3slqp9xhts6qb.cloudfront.net/live/omroepbrabant/tv/index.m3u8", "https://i.imgur.com/KLYsKKC.png", "OmroepBrabant.nl"},
    {"L1 (Limburg)", "https://d34pj260kw1xmk.cloudfront.net/live/l1/tv/index.m3u8", "https://i.imgur.com/SDD5KS5.png", "L1TV.nl"},
    {"RTV Oost", "https://d34cg2bnc08ruf.cloudfront.net/live/rtvoost/tv/index.m3u8", "https://i.imgur.com/nTR6q9H.png", "RTVOost.nl"},
    {"RTV Noord", "https://media.rtvnoord.nl/live/rtvnoord/tv/index.m3u8", "https://i.imgur.com/l92Cb6H.png", "RTVNoord.nl"},
    {"Omrop Fryslân", "https://s-d15f8b0b.b.cdn.bluebillywig.com/live/omropfryslan/f8f68bd5/index.m3u8", "https://i.imgur.com/khacDTU.png", "OmropFryslan.nl"},
    {"RTV Drenthe", "https://cdn.rtvdrenthe.nl/live/rtvdrenthe/tv/index.m3u8", "https://i.imgur.com/UBQCjnG.png", "RTVDrenthe.nl"},
    {"Omroep Flevoland", "https://d5ms27yy6exnf.cloudfront.net/live/omroepflevoland/tv/index.m3u8", "https://i.imgur.com/rF4MTYD.png", "OmroepFlevoland.nl"},
    {"Rijnmond", "https://dcur8bjarl5c2.cloudfront.net/live/rijnmond/tv/index.m3u8", "https://i.imgur.com/fJTs9xH.png", "RTVRijnmond.nl"},
    {"Omroep West", "https://d1axml5ozykh3g.cloudfront.net/live/omroepwest/tv/index.m3u8", "https://i.imgur.com/5IDb9fk.png", "OmroepWest.nl"},
    {"Omroep Zeeland", "https://d3isaxd2t6q8zm.cloudfront.net/live/omroepzeeland/tv/index.m3u8", "https://i.imgur.com/3c3QUSn.png", "OmroepZeeland.nl"},
    {"Rijnmond Extra", "https://dcur8bjarl5c2.cloudfront.net/live/rijnmond/tv-extra/index.m3u8", "https://i.imgur.com/mlrd5ia.png", "RTVRijnmondExtra.nl"},
    {"RTV Noord Extra", "https://media.rtvnoord.nl/live/rtvnoord/extra/index.m3u8", "https://i.imgur.com/T0UvltB.png", "RTVNoordExtra.nl"},
    {"Omroep Brabant Radio (beeld)", "https://d3slqp9xhts6qb.cloudfront.net/live/omroepbrabant/visualradio/index.m3u8", "https://i.imgur.com/KLYsKKC.png", "OmroepBrabantRadio.nl"},
};
}

void IptvModel::rebuildGroups()
{
    // Regionale zenders altijd in hun eigen groep
    m_all.removeIf([](const Channel &c) { return c.builtin; });
    QList<Channel> regional;
    for (const Regional &r : regionals) {
        regional.append({QString::fromUtf8(r.name), QString::fromUtf8(r.logo), regionalGroup, QString::fromUtf8(r.url),
                         QString::fromUtf8(r.epg), -1, QString()});
        regional.last().builtin = true;
    }
    m_all.append(regional);   // achteraan: in "Alle zenders" blijven je eigen zenders vooraan
    for (const NlChannel &n : nlChannels) {
        m_all.append({QString::fromUtf8(n.name), QString(), nlGroup, webPrefix + QString::fromUtf8(n.page),
                      QString::fromUtf8(n.epg), -1, QString()});
        m_all.last().builtin = true;
    }

    for (Channel &c : m_all) {
        applyEdit(c);
    }
    countGroups();
    applyGroups();
    // Zolang je zelf nog niets kiest: begin bij de Nederlandse zenders (niet bij ruim 1.000 zenders)
    if (!m_groupChosen && m_group == allGroup && m_groups.contains(QStringLiteral("Nederland"))) {
        m_group = QStringLiteral("Nederland");
    }
    if (!m_groups.contains(m_group)) {
        m_group = allGroup;
    }
}

namespace {
struct FreeList {
    const char *name;
    const char *url;
    bool news;   // internationaal nieuws: alleen op verzoek (ruim 1.000 zenders)
};
// iptv-org verzamelt alleen vrij en openbaar beschikbare streams van de zenders zelf
const FreeList freeLists[] = {
    {"Nederland", "https://iptv-org.github.io/iptv/countries/nl.m3u", false},
    {"België", "https://iptv-org.github.io/iptv/countries/be.m3u", false},
    {"Nieuws (internationaal)", "https://iptv-org.github.io/iptv/categories/news.m3u", true},
};
}

int IptvModel::addFreeSources(bool includeNews)
{
    QStringList present;
    for (const QVariant &v : std::as_const(m_sources)) {
        present << v.toMap().value(QStringLiteral("url")).toString();
    }
    int added = 0;
    for (const FreeList &list : freeLists) {
        const QString url = QString::fromLatin1(list.url);
        if (present.contains(url) || (list.news && !includeNews)) {
            continue;
        }
        const QString name = QString::fromUtf8(list.name);
        m_sources.append(QVariantMap{
            {QStringLiteral("type"), QStringLiteral("m3u-url")},
            {QStringLiteral("name"), tr("Gratis: %1").arg(name)},
            {QStringLiteral("url"), url},
            {QStringLiteral("group"), name},
            {QStringLiteral("free"), true},
        });
        ++added;
    }
    if (added > 0) {
        SecureStore::setValue(m_settings, QStringLiteral("iptv/sources"), m_sources);
        m_settings.sync();
        Q_EMIT sourcesChanged();
        reload();
    }
    qInfo() << "IPTV: free sources added:" << added;
    return added;
}

// Eén keer, ook bij een bestaande installatie: daarna beslist de gebruiker zelf
void IptvModel::addFreeSourcesOnce()
{
    if (m_settings.value(QStringLiteral("iptv/freeSourcesAdded")).toBool()) {
        return;
    }
    m_settings.setValue(QStringLiteral("iptv/freeSourcesAdded"), true);
    addFreeSources();
}

bool IptvModel::addSource(const QString &type, const QString &name, const QString &url, const QString &user, const QString &password)
{
    QString target = url.trimmed();
    if (type == QLatin1String("m3u-file") && target.startsWith(QLatin1String("file:"))) {
        target = QUrl(target).toLocalFile();
    }
    if (target.isEmpty() || (type == QLatin1String("xtream") && (user.trimmed().isEmpty() || password.isEmpty()))) {
        return false;
    }
    if (type == QLatin1String("m3u-url") && !target.contains(QStringLiteral("://"))) {
        target.prepend(QStringLiteral("http://"));
    }
    if (type == QLatin1String("m3u-file") && !QFileInfo::exists(target)) {
        return false;
    }
    if (type == QLatin1String("xtream")) {
        target = serverUrl(target);
    }
    QVariantMap source{
        {QStringLiteral("type"), type},
        {QStringLiteral("name"), name.trimmed()},
        {QStringLiteral("url"), target},
        {QStringLiteral("user"), user.trimmed()},
        {QStringLiteral("password"), password},
    };
    if (source.value(QStringLiteral("name")).toString().isEmpty()) {
        source[QStringLiteral("name")] = sourceLabel(source);
    }
    m_sources.append(source);
    SecureStore::setValue(m_settings, QStringLiteral("iptv/sources"), m_sources);
    m_settings.sync();
    Q_EMIT sourcesChanged();
    reload();
    return true;
}

void IptvModel::removeSource(int index)
{
    if (index < 0 || index >= m_sources.size()) {
        return;
    }
    m_sources.removeAt(index);
    SecureStore::setValue(m_settings, QStringLiteral("iptv/sources"), m_sources);
    Q_EMIT sourcesChanged();
    reload();
}

QString IptvModel::sourceLabel(const QVariantMap &source) const
{
    const QString type = source.value(QStringLiteral("type")).toString();
    const QString url = source.value(QStringLiteral("url")).toString();
    if (type == QLatin1String("m3u-file")) {
        return QFileInfo(url).completeBaseName();
    }
    return QUrl(url).host();
}

void IptvModel::reload()
{
    if (m_busy) {
        return;
    }
    m_loading.clear();
    m_errors.clear();
    m_loadingEpgUrls.clear();
    m_loadingEpgUrls << m_extraEpgUrls;
    m_loadIndex = -1;
    if (m_sources.isEmpty()) {
        finishLoading();
        return;
    }
    setStatus(tr("Zenders laden…"), true);
    loadNext();
}

void IptvModel::loadNext()
{
    ++m_loadIndex;
    if (m_loadIndex >= m_sources.size()) {
        finishLoading();
        return;
    }
    const QVariantMap source = m_sources.at(m_loadIndex).toMap();
    const QString type = source.value(QStringLiteral("type")).toString();
    const QString name = source.value(QStringLiteral("name")).toString();
    setStatus(tr("Zenders laden: %1").arg(name), true);

    if (type == QLatin1String("xtream")) {
        loadXtream(source);
        return;
    }
    if (type == QLatin1String("m3u-file")) {
        QFile file(source.value(QStringLiteral("url")).toString());
        if (file.open(QIODevice::ReadOnly)) {
            parseM3u(file.readAll());
        } else {
            m_errors << tr("%1: bestand niet te openen").arg(name);
        }
        QMetaObject::invokeMethod(this, &IptvModel::loadNext, Qt::QueuedConnection);
        return;
    }
    QNetworkReply *reply = m_network.get(request(QUrl(source.value(QStringLiteral("url")).toString())));
    const QString fixedGroup = source.value(QStringLiteral("group")).toString();
    if (source.value(QStringLiteral("free")).toBool()) {
        m_loadingEpgUrls << freeGuideUrl();
    }
    const XtreamLogin login = xtreamLoginFor(source);
    connect(reply, &QNetworkReply::finished, this, [this, reply, name, fixedGroup, login] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            m_errors << tr("%1: %2").arg(name, reply->errorString());
            qWarning().noquote() << "IPTV load failed" << name << reply->errorString();
        } else {
            const int before = m_loading.size();
            parseM3u(reply->readAll());
            if (login.valid()) {
                // Xtream-paneel achter de link: volledige gids (xmltv.php) en per zender het stream-id
                QUrl xmltv(login.server + QStringLiteral("/xmltv.php"));
                QUrlQuery q;
                q.addQueryItem(QStringLiteral("username"), login.user);
                q.addQueryItem(QStringLiteral("password"), login.password);
                xmltv.setQuery(q);
                m_loadingEpgUrls << xmltv.toString();
                static const QRegularExpression streamPath(QStringLiteral(R"((?:/live)?/[^/]+/[^/]+/(\d+)(?:\.\w+)?$)"));
                int linked = 0;
                for (int i = before; i < m_loading.size(); ++i) {
                    const auto m = streamPath.match(QUrl(m_loading.at(i).url).path());
                    if (m.hasMatch()) {
                        m_loading[i].xtreamSource = m_loadIndex;
                        m_loading[i].streamId = m.captured(1);
                        ++linked;
                    }
                }
                qInfo() << "IPTV: M3U link is an Xtream panel; guide via xmltv.php," << linked << "channels with stream id";
            }
            // Gratis lijsten: één groep per land in plaats van losse categorieën
            for (int i = before; !fixedGroup.isEmpty() && i < m_loading.size(); ++i) {
                m_loading[i].group = fixedGroup;
            }
            if (login.valid()) {
                // Welke zenders bewaart de aanbieder (terugkijken)?
                linkXtreamArchive(login.server, login.user, login.password, before, [this] { loadNext(); });
                return;
            }
        }
        loadNext();
    });
}

// Leest een M3U-lijst zoals open-tv: #EXTINF-regel met kenmerken, daarna het adres
void IptvModel::parseM3u(const QByteArray &data)
{
    const int before = m_loading.size();
    // Gids-adres(sen) uit de kop
    const QString head = QString::fromUtf8(data.left(4096)).section(QLatin1Char('\n'), 0, 0);
    const QString epg = capture(epgHeader, head);
    for (const QString &url : epg.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        m_loadingEpgUrls << url.trimmed();
    }
    QString info;
    QString extGroup;
    StreamOptions::Headers options;   // #EXTVLCOPT, #KODIPROP en #EXTHTTP: horen bij het eerstvolgende adres
    const QList<QByteArray> lines = data.split('\n');
    for (const QByteArray &raw : lines) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.isEmpty()) {
            continue;
        }
        if (line.startsWith(QLatin1String("#EXTINF"), Qt::CaseInsensitive)) {
            info = line;
            extGroup.clear();
            continue;
        }
        if (line.startsWith(QLatin1String("#EXTGRP:"), Qt::CaseInsensitive)) {
            extGroup = line.mid(8).trimmed();
            continue;
        }
        if (line.startsWith(QLatin1Char('#'))) {
            StreamOptions::readLine(line, options);
            continue;
        }
        if (info.isEmpty()) {
            options.clear();
            continue;
        }
        StreamOptions::readInfo(info, options);
        const QString address = StreamOptions::splitUrl(line, options);
        QString name = capture(nameAttr, info);
        if (name.isEmpty()) {
            // Naam na de komma, voorbij alle kenmerken (die zelf komma's kunnen bevatten)
            const int lastQuote = info.lastIndexOf(QLatin1Char('"'));
            const int comma = info.indexOf(QLatin1Char(','), lastQuote < 0 ? 0 : lastQuote);
            if (comma >= 0) {
                name = info.mid(comma + 1).trimmed();
            }
        }
        if (name.isEmpty()) {
            name = capture(idAttr, info);
        }
        QString group = capture(groupAttr, info);
        if (group.isEmpty()) {
            group = extGroup.isEmpty() ? otherGroup : extGroup;
        }
        if (!name.isEmpty()) {
            Channel channel{name, capture(logoAttr, info), group, address, capture(idAttr, info)};
            channel.source = m_loadIndex;
            channel.options = StreamOptions::toText(options);
            readCatchup(channel, info, head);
            m_loading.append(channel);
        }
        info.clear();
        options.clear();
    }
    qInfo() << "IPTV: M3U gave" << (m_loading.size() - before) << "channels";
}

void IptvModel::loadXtream(const QVariantMap &source)
{
    const QString server = source.value(QStringLiteral("url")).toString();
    const QString user = source.value(QStringLiteral("user")).toString();
    const QString password = source.value(QStringLiteral("password")).toString();
    const QString name = source.value(QStringLiteral("name")).toString();
    auto apiUrl = [server, user, password](const QString &action) {
        QUrl url(server + QStringLiteral("/player_api.php"));
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("username"), user);
        query.addQueryItem(QStringLiteral("password"), password);
        query.addQueryItem(QStringLiteral("action"), action);
        url.setQuery(query);
        return url;
    };

    QNetworkReply *categories = m_network.get(request(apiUrl(QStringLiteral("get_live_categories"))));
    connect(categories, &QNetworkReply::finished, this, [=, this] {
        categories->deleteLater();
        const QJsonDocument doc = QJsonDocument::fromJson(categories->readAll());
        if (categories->error() != QNetworkReply::NoError || !doc.isArray()) {
            m_errors << tr("%1: inloggen mislukt of server niet bereikbaar").arg(name);
            loadNext();
            return;
        }
        QHash<QString, QString> categoryNames;
        for (const QJsonValue &v : doc.array()) {
            const QJsonObject o = v.toObject();
            categoryNames.insert(o.value(QStringLiteral("category_id")).toVariant().toString(),
                                 o.value(QStringLiteral("category_name")).toString());
        }
        fetchXtreamInfo(QUrl(server), user, password, [=, this](const QString &timezone) {
        QNetworkReply *streams = m_network.get(request(apiUrl(QStringLiteral("get_live_streams"))));
        connect(streams, &QNetworkReply::finished, this, [=, this] {
            streams->deleteLater();
            const QJsonDocument list = QJsonDocument::fromJson(streams->readAll());
            if (streams->error() != QNetworkReply::NoError || !list.isArray()) {
                m_errors << tr("%1: zenderlijst niet op te halen").arg(name);
                loadNext();
                return;
            }
            for (const QJsonValue &v : list.array()) {
                const QJsonObject o = v.toObject();
                const QString id = o.value(QStringLiteral("stream_id")).toVariant().toString();
                const QString channelName = o.value(QStringLiteral("name")).toString().trimmed();
                if (id.isEmpty() || channelName.isEmpty()) {
                    continue;
                }
                QString group = categoryNames.value(o.value(QStringLiteral("category_id")).toVariant().toString());
                m_loading.append({
                    channelName,
                    o.value(QStringLiteral("stream_icon")).toString(),
                    group.isEmpty() ? otherGroup : group,
                    QStringLiteral("%1/live/%2/%3/%4.ts").arg(server, user, password, id),
                    o.value(QStringLiteral("epg_channel_id")).toString(),
                    m_loadIndex,
                    id,
                });
                m_loading.last().source = m_loadIndex;
                if (o.value(QStringLiteral("tv_archive")).toVariant().toInt() > 0) {
                    Channel &c = m_loading.last();
                    c.catchup = QStringLiteral("xc");
                    c.catchupSource = timezone;
                    c.catchupDays = qMax(1, o.value(QStringLiteral("tv_archive_duration")).toVariant().toInt());
                }
            }
            qInfo() << "IPTV: Xtream gave" << list.array().size() << "channels";
            // Volledige gids van de server (XMLTV); per zender ook nog op aanvraag
            QUrl xmltv(server + QStringLiteral("/xmltv.php"));
            QUrlQuery q;
            q.addQueryItem(QStringLiteral("username"), user);
            q.addQueryItem(QStringLiteral("password"), password);
            xmltv.setQuery(q);
            m_loadingEpgUrls << xmltv.toString();
            loadNext();
        });
        });
    });
}

void IptvModel::finishLoading()
{
    // Zijn alle bronnen mislukt, dan de vorige lijst houden
    const bool fresh = !m_loading.isEmpty() || m_errors.isEmpty();
    if (fresh) {
        m_all = m_loading;
        registerOptions();
        countCountries();
        saveCache();
        m_loadingEpgUrls.removeDuplicates();
        m_epgUrls = m_loadingEpgUrls;
        SecureStore::setValue(m_settings, QStringLiteral("iptv/epgUrls"), m_epgUrls);
    }
    m_loading.clear();
    {
        // Tot applyFilter wijst m_visible nog naar de oude lijst. Een scherm dat op een melding meteen een zender
        // opvraagt, zou dan buiten de lijst lezen (crash bij het verwijderen van een bron terwijl er tv speelt)
        const QSignalBlocker quiet(this);
        rebuildGroups();
        rebuildFavorites();
    }
    applyFilter();
    Q_EMIT favoritesChanged();
    if (fresh) {
        reloadEpg();
    }
    Q_EMIT channelsChanged();
    Q_EMIT filterChanged();
    QString text = m_sources.isEmpty() ? QString() : tr("%1 zenders").arg(m_all.size());
    if (!m_errors.isEmpty()) {
        text += (text.isEmpty() ? QString() : QStringLiteral("  ·  ")) + m_errors.join(QStringLiteral("  ·  "));
    }
    setStatus(text, false);
}

void IptvModel::toggleFavorite(int row)
{
    if (row < 0 || row >= m_visible.size()) {
        return;
    }
    const QString url = m_all.at(m_visible.at(row)).url;
    if (m_favorites.contains(url)) {
        m_favorites.remove(url);
        m_favoriteOrder.removeAll(url);
    } else {
        m_favorites.insert(url);
        m_favoriteOrder.append(url);
    }
    saveFavorites();
    rebuildFavorites();
    if (m_group == favoritesGroup && m_search.isEmpty()) {
        applyFilter();
    } else {
        // Ook de nummers van de andere zenders kunnen opschuiven
        Q_EMIT dataChanged(index(0), index(int(m_visible.size()) - 1), {NameRole, FavoriteRole, NumberRole});
    }
}

bool IptvModel::isFavorite(int row) const
{
    return row >= 0 && row < m_visible.size() && m_favorites.contains(m_all.at(m_visible.at(row)).url);
}

QVariantMap IptvModel::channelAt(int row) const
{
    if (row < 0 || row >= m_visible.size()) {
        return {};
    }
    const Channel &c = m_all.at(m_visible.at(row));
    return {{QStringLiteral("name"), c.name}, {QStringLiteral("logo"), c.logo}, {QStringLiteral("group"), c.group},
            {QStringLiteral("url"), c.url}, {QStringLiteral("number"), numberFor(row)},
            {QStringLiteral("favorite"), m_favorites.contains(c.url)}, {QStringLiteral("archiveDays"), c.catchupDays}};
}

QString IptvModel::nlGuideUrl()
{
    return QStringLiteral("https://epgshare01.online/epgshare01/epg_ripper_NL1.xml.gz");
}

bool IptvModel::isWebChannel(int row) const
{
    return channelAt(row).value(QStringLiteral("url")).toString().startsWith(webPrefix);
}

// NPO/RTL: de zender op de site van de omroep openen
bool IptvModel::openWeb(int row)
{
    const QString url = channelAt(row).value(QStringLiteral("url")).toString();
    if (!url.startsWith(webPrefix)) {
        return false;
    }
    const bool ok = QDesktopServices::openUrl(QUrl(url.mid(webPrefix.size())));
    qInfo() << "IPTV web channel" << channelAt(row).value(QStringLiteral("name")).toString() << (ok ? "opened" : "FAILED");
    return ok;
}

bool IptvModel::openExternal(int row)
{
    return openAddress(channelAt(row).value(QStringLiteral("url")).toString());
}

bool IptvModel::openAddress(const QString &url)
{
    if (url.isEmpty()) {
        return false;
    }
    if (MpcPlayer *mpc = MpcPlayer::instance(); mpc && mpc->play({url}, false)) {
        return true;
    }
    return QDesktopServices::openUrl(QUrl(url));
}

QString IptvModel::localPath(const QUrl &url) const
{
    return QDir::toNativeSeparators(url.isLocalFile() ? url.toLocalFile() : url.toString());
}

void IptvModel::saveCache() const
{
    QJsonArray array;
    for (const Channel &c : m_all) {
        if (c.builtin) {
            continue;
        }
        // Eigen wijzigingen staan apart (iptvedit.cpp)
        array.append(QJsonArray{c.matchName(), c.edited ? c.ownerLogo : c.logo, c.edited ? c.ownerGroup : c.group, c.url, c.epgId, c.xtreamSource, c.streamId,
                                c.catchup, c.catchupSource, c.catchupDays, c.source, c.options});
    }
    // Versleuteld: de links bevatten bij Xtream en veel M3U-lijsten gebruikersnaam en wachtwoord
    SecureStore::writeFile(m_dataDir + QStringLiteral("/iptv-channels.json"), QJsonDocument(array).toJson(QJsonDocument::Compact));
}

void IptvModel::loadCache()
{
    if (m_sources.isEmpty()) {
        return;
    }
    for (const QJsonValue &v : QJsonDocument::fromJson(SecureStore::readFile(m_dataDir + QStringLiteral("/iptv-channels.json"))).array()) {
        const QJsonArray a = v.toArray();
        if (a.size() >= 4) {
            m_all.append({a.at(0).toString(), a.at(1).toString(), a.at(2).toString(), a.at(3).toString(),
                          a.at(4).toString(), a.size() > 5 ? a.at(5).toInt(-1) : -1, a.at(6).toString(),
                          a.at(7).toString(), a.at(8).toString(), a.at(9).toInt(),
                          a.size() > 10 ? a.at(10).toInt(-1) : -1, a.at(11).toString()});
        }
    }
    registerOptions();
}

void IptvModel::setStatus(const QString &status, bool busy)
{
    m_status = status;
    m_busy = busy;
    Q_EMIT statusChanged();
}

// ---------------------------------------------------------------- 4.25: eigen zenderlijst met nummers

void IptvModel::saveFavorites()
{
    SecureStore::setValue(m_settings, QStringLiteral("iptv/favorites"), m_favoriteOrder);
}

// Nummers 1, 2, 3… voor de favorieten die er nu echt zijn (een zender die de aanbieder
// heeft weggehaald, laat geen gat achter maar blijft wel bewaard)
void IptvModel::rebuildFavorites()
{
    QSet<QString> present;
    for (const Channel &c : std::as_const(m_all)) {
        if (m_favorites.contains(c.url)) {
            present.insert(c.url);
        }
    }
    m_favNumbers.clear();
    int n = 0;
    for (const QString &url : std::as_const(m_favoriteOrder)) {
        if (present.contains(url)) {
            m_favNumbers.insert(url, ++n);
        }
    }
    Q_EMIT favoritesChanged();
}

void IptvModel::moveFavorite(const QString &url, int number)
{
    if (!m_favNumbers.contains(url) || number < 1 || number > m_favNumbers.size()) {
        return;
    }
    // Plaats in de volledige lijst: die van de zender die dit nummer nu heeft
    const QString target = m_favNumbers.key(number);
    m_favoriteOrder.move(m_favoriteOrder.indexOf(url), m_favoriteOrder.indexOf(target));
    saveFavorites();
    rebuildFavorites();
    applyFilter();
}

// Met een eigen lijst beginnen de andere zenders bij het volgende honderdtal, zodat een getypt
// nummer altijd maar één zender betekent. Zonder eigen lijst: gewoon de plaats in de lijst.
int IptvModel::numberOffset() const
{
    return m_favNumbers.isEmpty() ? 0 : int(m_favNumbers.size() / 100 + 1) * 100;
}

int IptvModel::numberFor(int row) const
{
    const int own = m_favNumbers.value(m_all.at(m_visible.at(row)).url);
    return own > 0 ? own : numberOffset() + row + 1;
}

QString IptvModel::nameForNumber(int number) const
{
    if (number >= 1 && number <= m_favNumbers.size()) {
        const Channel *c = channelByUrl(m_favNumbers.key(number));
        return c ? c->name : QString();
    }
    const int row = number - numberOffset() - 1;
    return row >= 0 && row < m_visible.size() ? m_all.at(m_visible.at(row)).name : QString();
}

int IptvModel::rowForNumber(int number)
{
    if (number >= 1 && number <= m_favNumbers.size()) {
        // Eigen zender: ook de eigen lijst kiezen, zodat zappen daarin verdergaat
        const QString url = m_favNumbers.key(number);
        setSearch(QString());
        setGroup(favoritesGroup);
        return rowOf(url);
    }
    const int row = number - numberOffset() - 1;
    return row >= 0 && row < m_visible.size() ? row : -1;
}
