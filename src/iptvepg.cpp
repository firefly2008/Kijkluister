// SPDX-License-Identifier: GPL-2.0-or-later
// IPTV: tv-gids (XMLTV downloaden, inlezen, cache, nu/straks)
#include "guidecountries.h"
#include "iptvshared.h"

#include <QStringDecoder>
#include <atomic>

using namespace iptvshared;

namespace {
std::atomic_bool s_stopParsing = false;

// Een gids van een heel land is tot 70 MB: niet elk programma door de XML-lezer halen, alleen wat nodig is.

// Gidsen in een andere codering (bijvoorbeeld ISO-8859-1) eerst omzetten
QByteArray asUtf8(const QByteArray &xml)
{
    static const QRegularExpression declared(QStringLiteral("encoding=[\"']([\\w-]+)[\"']"));
    if (xml.startsWith("\xff\xfe") || xml.startsWith("\xfe\xff")) {
        return QString(QStringDecoder(QStringDecoder::Utf16)(xml)).toUtf8();
    }
    const auto m = declared.match(QString::fromLatin1(xml.left(200)));
    if (!m.hasMatch() || m.captured(1).startsWith(QLatin1String("utf-8"), Qt::CaseInsensitive)) {
        return xml;
    }
    QStringDecoder decoder(m.captured(1).toLatin1().constData());
    return (decoder.isValid() ? QString(decoder(xml)) : QString::fromLatin1(xml)).toUtf8();
}

// Alles behalve de programma's (de zenders dus), en de programma's apart
QByteArray splitProgrammes(const QByteArray &xml, QList<QByteArrayView> &items)
{
    static const QByteArrayView open("<programme"), close("</programme>");
    QByteArray rest;
    const QByteArrayView all(xml);
    qsizetype from = 0;
    for (qsizetype at = all.indexOf(open); at >= 0; at = all.indexOf(open, at)) {
        const qsizetype tagEnd = all.indexOf('>', at);
        const char next = at + open.size() < all.size() ? all.at(at + open.size()) : '>';
        if (tagEnd < 0) {
            break;
        }
        if (next != ' ' && next != '\n' && next != '\r' && next != '\t') {
            at = tagEnd;
            continue;
        }
        qsizetype end = tagEnd + 1;
        if (all.at(tagEnd - 1) != '/') {
            end = all.indexOf(close, tagEnd);
            if (end < 0) {
                break;      // afgebroken download
            }
            end += close.size();
        }
        rest.append(all.sliced(from, at - from));
        items.append(all.sliced(at, end - at));
        from = at = end;
    }
    rest.append(all.sliced(from));
    return rest;
}

// Waarde van een kenmerk; name met een spatie ervoor en een = erachter
QByteArrayView attribute(QByteArrayView tag, QByteArrayView name)
{
    qsizetype at = tag.indexOf(name);
    if (at < 0) {
        // Kenmerken op een eigen regel
        at = tag.indexOf(name.sliced(1));
        if (at < 1 || (tag.at(at - 1) != '\n' && tag.at(at - 1) != '\t')) {
            return {};
        }
        --at;
    }
    at += name.size();
    if (at >= tag.size() || (tag.at(at) != '"' && tag.at(at) != '\'')) {
        return {};
    }
    const qsizetype end = tag.indexOf(tag.at(at), at + 1);
    return end < 0 ? QByteArrayView() : tag.sliced(at + 1, end - at - 1);
}

QString decoded(const QByteArray &escaped)
{
    QXmlStreamReader reader("<a>" + escaped + "</a>");
    reader.readNextStartElement();
    return reader.readElementText();
}

void readProgramme(QByteArrayView item, QString &title, QString &description, QString &category)
{
    QXmlStreamReader reader(QString::fromUtf8(item));
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement()) {
            continue;
        }
        if (reader.name() == QLatin1String("title") && title.isEmpty()) {
            title = reader.readElementText().trimmed();
            // De Hongaarse gids zet de leeftijd er als HTML achter
            if (const qsizetype html = title.indexOf(QLatin1String("<span")); html > 0) {
                title = title.left(html).trimmed();
            }
        } else if (reader.name() == QLatin1String("desc") && description.isEmpty()) {
            description = reader.readElementText().trimmed();
        } else if (reader.name() == QLatin1String("category")) {
            // Meestal telt de eerste; staat er ook "film" bij, dan die (4.33, films op tv)
            const QString text = reader.readElementText().trimmed();
            if (category.isEmpty() || text.compare(QLatin1String("film"), Qt::CaseInsensitive) == 0
                || text.compare(QLatin1String("movie"), Qt::CaseInsensitive) == 0) {
                category = text;
            }
        }
    }
}
}

IptvModel::~IptvModel()
{
    s_stopParsing = true;
}

// =====================================================================
// Gids (EPG)
// =====================================================================

void IptvModel::reloadEpg()
{
    if (m_epgBusy) {
        m_epgAgain = true;
        return;
    }
    m_shortEpgRequested.clear();
    // Gids voor de NPO- en RTL-zenders (gratis, ook zonder eigen zenderlijst)
    if (!m_epgUrls.contains(nlGuideUrl())) {
        m_epgUrls << nlGuideUrl();
    }
    if (m_epgUrls.isEmpty()) {
        m_epg = {};
        m_epgBase.clear();
        ++m_epgRevision;
        m_epgStatus.clear();
        Q_EMIT epgChanged();
        return;
    }
    m_epgBusy = true;
    m_epgFailures = 0;
    m_epgFiles = guideFiles();
    m_epgIndex = -1;
    m_epgStatus = tr("Gids laden…");
    Q_EMIT epgChanged();
    downloadNextEpg();
}

void IptvModel::downloadNextEpg()
{
    ++m_epgIndex;
    if (m_epgIndex >= m_epgFiles.size()) {
        finishEpgDownload();
        return;
    }
    const QUrl url = QUrl::fromUserInput(m_epgFiles.at(m_epgIndex).url);
    QNetworkRequest req = request(url);
    req.setTransferTimeout(180000);
    QNetworkReply *reply = m_network.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            m_epgFiles[m_epgIndex].data = reply->readAll();
        } else {
            ++m_epgFailures;
            qWarning().noquote() << "EPG download failed"
                                 << reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()
                                 << reply->url().toString() << reply->errorString() << reply->readAll().left(160);
        }
        downloadNextEpg();
    });
}

void IptvModel::finishEpgDownload()
{
    // Alleen de zenders uit onze lijst bewaren: gidsen kunnen enorm zijn
    QSet<QString> wanted;
    QHash<QString, int> archive;
    for (const Channel &c : std::as_const(m_all)) {
        if (!c.epgId.isEmpty()) {
            wanted.insert(c.epgId);
            wanted.insert(QStringLiteral("base:") + c.epgId.section(QLatin1Char('@'), 0, 0).toLower());
        }
        const QString name = guideName(c.matchName());
        wanted.insert(QStringLiteral("name:") + name);
        // Zonder land telt een zender als Nederlands (regionale tv zit in Kijkluister zelf)
        const QString country = guideCountry(c);
        wanted.insert(country + QLatin1Char('/') + name);
        if (const QString other = guidecountries::otherName(country.isEmpty() ? QStringLiteral("nl") : country, name); !other.isEmpty()) {
            wanted.insert(QStringLiteral("name:") + other);
            wanted.insert(country + QLatin1Char('/') + other);
        }
        // Zenders met archief: de gids van de afgelopen dagen ook bewaren (hooguit een week)
        if (c.catchupDays > 0) {
            const int days = qMin(c.catchupDays, 7);
            QStringList keys{QStringLiteral("name:") + guideName(c.matchName())};
            if (!c.epgId.isEmpty()) {
                keys << c.epgId << QStringLiteral("base:") + c.epgId.section(QLatin1Char('@'), 0, 0).toLower();
            }
            for (const QString &k : std::as_const(keys)) {
                archive.insert(k, qMax(archive.value(k), days));
            }
        }
    }
    // Zelf gekoppelde gidsen
    for (const Channel &c : std::as_const(m_all)) {
        const QString id = m_guideLinks.value(c.url).toString();
        if (!id.isEmpty() && id != QLatin1String("-")) {
            wanted.insert(id);
            if (c.catchupDays > 0) {
                archive.insert(id, qMax(archive.value(id), qMin(c.catchupDays, 7)));
            }
        }
    }
    const QList<GuideFile> files = m_epgFiles;
    m_epgFiles.clear();
    // Uitpakken en lezen op de achtergrond, zodat het scherm blijft reageren
    m_epgWatcher.setFuture(QtConcurrent::run([files, wanted, archive] { return parseXmltv(files, wanted, archive); }));
}

IptvModel::EpgData IptvModel::parseXmltv(const QList<GuideFile> &files, const QSet<QString> &wanted, const QHash<QString, int> &archive)
{
    EpgData data;
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const qint64 recent = now - 3 * 3600;
    const qint64 until = now + 48 * 3600;
    for (const GuideFile &file : files) {
        const QByteArray xml = asUtf8(gunzip(file.data));
        // Een zender uit een ander land krijgt hier niets, ook niet als hij toevallig net zo heet.
        // De gids van Nederland telt voor iedereen, want die is er altijd
        const bool forAll = file.countries.isEmpty() || file.countries.contains(QLatin1String("nl"));
        const auto wants = [&](const QString &name) {
            return forAll ? wanted.contains(QStringLiteral("name:") + name)
                          : wanted.contains(QLatin1Char('/') + name)
                                || std::any_of(file.countries.cbegin(), file.countries.cend(), [&](const QString &c) { return wanted.contains(c + QLatin1Char('/') + name); });
        };
        // Eerst alles buiten de programma's lezen (de zenders), dan de programma's zelf
        QList<QByteArrayView> items;
        const QString head = QString::fromUtf8(splitProgrammes(xml, items));
        QXmlStreamReader reader(head);
        QString channelId;
        QHash<QString, GuideChannel> labels;      // alle zenders in dit bestand
        QSet<QString> matched;
        QHash<QString, int> matchedDays;         // gids-id's die via hun naam bij een zender met archief horen
        QHash<QString, QStringList> candidates;   // naam -> alle gids-id's met die naam
        while (!reader.atEnd()) {
            // Kijkluister sluit af: Qt wacht dan op dit werk
            if (s_stopParsing) {
                return {};
            }
            reader.readNext();
            if (!reader.isStartElement()) {
                continue;
            }
            if (reader.name() == QLatin1String("channel")) {
                channelId = reader.attributes().value(QLatin1String("id")).toString();
            } else if (reader.name() == QLatin1String("display-name") && !channelId.isEmpty()) {
                QString label = reader.readElementText().trimmed();
                // De Noorse gids noemt het land erachter: "SVT 1 Sweden (SE,sv-SE)"
                static const QRegularExpression region(QStringLiteral("\\s+(?:Norway|Sweden|Denmark|Finland|Iceland|Germany|UK|Nordics?)\\s*\\(([A-Z]{2}),[^)]*\\)$"));
                const auto foreign = file.countries.contains(QLatin1String("no")) ? region.match(label) : QRegularExpressionMatch();
                if (foreign.hasMatch()) {
                    label.truncate(foreign.capturedStart());
                }
                const QString name = guideName(label);
                GuideChannel &entry = labels[channelId];
                if (entry.name.isEmpty()) {
                    entry.name = label;
                    entry.match = name;
                }
                if (wants(name)) {
                    QStringList &ids = candidates[name];
                    if (!ids.contains(channelId)) {
                        // De uitgave voor het land zelf gaat voor
                        ids.insert(foreign.hasMatch() && foreign.captured(1) == QLatin1String("NO") ? 0 : ids.size(), channelId);
                    }
                    matched.insert(channelId);
                    if (const int days = archive.value(QStringLiteral("name:") + name)) {
                        matchedDays.insert(channelId, days);
                    }
                }
            } else if (reader.name() == QLatin1String("icon") && !channelId.isEmpty()) {
                // Alleen het logo van de zender: plaatjes bij programma's worden hieronder overgeslagen
                GuideChannel &entry = labels[channelId];
                const QString icon = reader.attributes().value(QLatin1String("src")).toString();
                if (entry.icon.isEmpty() && icon.startsWith(QLatin1String("http"))) {
                    entry.icon = icon;
                }
            }
        }
        // Per zender één keer uitzoeken wat ervan nodig is: het bestand kan honderdduizend programma's hebben
        struct Info { QString id; bool wanted = false; qint64 from = 0; qint64 filledUntil = 0; bool listed = false; };
        QHash<QByteArray, Info> infos;
        for (const QByteArrayView item : std::as_const(items)) {
            if (s_stopParsing) {
                return {};
            }
            const QByteArrayView tag = item.first(item.indexOf('>') + 1);
            const QByteArray rawId = attribute(tag, " channel=").toByteArray();
            Programme p;
            p.start = xmltvTime(QString::fromLatin1(attribute(tag, " start=")));
            p.stop = xmltvTime(QString::fromLatin1(attribute(tag, " stop=")));
            auto info = infos.find(rawId);
            if (info == infos.end()) {
                Info fresh;
                fresh.id = rawId.contains('&') ? decoded(rawId) : QString::fromUtf8(rawId);
                const QString base = QStringLiteral("base:") + fresh.id.section(QLatin1Char('@'), 0, 0).toLower();
                const int days = qMax(archive.value(fresh.id), qMax(archive.value(base), matchedDays.value(fresh.id)));
                fresh.from = days > 0 ? now - days * 86400LL : recent;
                fresh.wanted = wanted.contains(fresh.id) || matched.contains(fresh.id) || wanted.contains(base);
                // Wat een eerdere gids al heeft: alleen aanvullen, niet dubbel
                for (const Programme &e : data.programmes.value(fresh.id)) {
                    fresh.filledUntil = qMax(fresh.filledUntil, e.stop);
                }
                info = infos.insert(rawId, fresh);
            }
            const QString &channel = info->id;
            const bool keep = info->wanted && p.stop > info->from && p.start < until && p.start >= info->filledUntil;
            const bool current = p.start <= now && p.stop > now;
            if (keep || current) {
                readProgramme(item, p.title, p.description, p.category);
            }
            // Om zelf een gids te kunnen kiezen: alleen zenders waar nog iets komt
            if (p.stop > now && (current || !info->listed)) {
                info->listed = true;
                auto known = data.channels.find(channel);
                if (known == data.channels.end()) {
                    known = data.channels.insert(channel, labels.value(channel));
                    if (known->name.isEmpty()) {
                        known->name = channel;
                        known->match = guideName(channel);
                    }
                }
                if (current && known->now.isEmpty()) {
                    known->now = p.title;
                    known->nowStop = p.stop;
                }
            }
            if (keep && !p.title.isEmpty()) {
                data.programmes[channel].append(p);
            }
        }
        // Per naam de gids-id kiezen die echt programma's heeft (een aanbieder noemt vaak
        // zenders zonder gids; een volgende gids kan dezelfde naam wel vullen)
        const QStringList countries = file.countries.isEmpty() ? QStringList{QString()} : file.countries;
        for (auto it = candidates.constBegin(); it != candidates.constEnd(); ++it) {
            const auto id = std::find_if(it->cbegin(), it->cend(), [&data](const QString &i) { return data.programmes.contains(i); });
            if (id == it->cend()) {
                continue;
            }
            for (const QString &country : countries) {
                const QString key = country.isEmpty() ? it.key() : country + QLatin1Char('/') + it.key();
                if (!data.programmes.contains(data.names.value(key))) {
                    data.names.insert(key, *id);
                }
            }
        }
    }
    // Zenders die alleen via hun naam gekoppeld zijn, en verder ongebruikte gids-id's weg
    QSet<QString> used = wanted;
    for (auto it = data.programmes.constBegin(); it != data.programmes.constEnd(); ++it) {
        if (wanted.contains(QStringLiteral("base:") + it.key().section(QLatin1Char('@'), 0, 0).toLower())) {
            used.insert(it.key());
        }
    }
    for (auto it = data.names.constBegin(); it != data.names.constEnd(); ++it) {
        used.insert(it.value());
    }
    for (auto it = data.programmes.begin(); it != data.programmes.end();) {
        it = used.contains(it.key()) ? std::next(it) : data.programmes.erase(it);
    }
    sortAndTrim(data);
    return data;
}

void IptvModel::sortAndTrim(EpgData &data)
{
    for (auto &list : data.programmes) {
        std::sort(list.begin(), list.end(), [](const Programme &a, const Programme &b) { return a.start < b.start; });
    }
}

QString IptvModel::epgKey(const Channel &c) const
{
    // Zelf gekozen gaat voor alles
    if (const auto own = m_guideLinks.constFind(c.url); own != m_guideLinks.constEnd()) {
        const QString id = own->toString();
        return id == QLatin1String("-") ? QString() : id;
    }
    if (!c.epgId.isEmpty() && m_epg.programmes.contains(c.epgId)) {
        return c.epgId;
    }
    if (c.xtreamSource >= 0 && m_epg.programmes.contains(QStringLiteral("xtream:") + c.streamId)) {
        return QStringLiteral("xtream:") + c.streamId;
    }
    if (!c.epgId.isEmpty()) {
        // Zelfde zender, andere uitvoering in de id (NPO1.nl@SD tegenover NPO1.nl@HD of NPO1.nl)
        const QString viaBase = m_epgBase.value(c.epgId.section(QLatin1Char('@'), 0, 0).toLower());
        if (!viaBase.isEmpty()) {
            return viaBase;
        }
    }
    const QString name = guideName(c.matchName());
    if (const QString own = m_epg.names.value(name); !own.isEmpty()) {
        return own;
    }
    const QString &country = guideCountry(c);
    if (!country.isEmpty()) {
        // De andere naam gaat voor: "TV 2" bestaat in de Noorse gids ook, maar dat is de Deense
        QString id;
        if (const QString other = guidecountries::otherName(country, name); !other.isEmpty()) {
            id = m_epg.names.value(country + QLatin1Char('/') + other);
        }
        if (id.isEmpty()) {
            id = m_epg.names.value(country + QLatin1Char('/') + name);
        }
        // Staat de gids van dat land aan, dan is dezelfde naam in een ander land een andere zender.
        // De gratis Nederlandse gids bevat ook de Belgische zenders
        if (!id.isEmpty() || (m_activeCountries.contains(country) && country != QLatin1String("be"))) {
            return id;
        }
    }
    QString dutch = m_epg.names.value(QStringLiteral("nl/") + name);
    if (dutch.isEmpty() && country.isEmpty()) {
        if (const QString other = guidecountries::otherName(QStringLiteral("nl"), name); !other.isEmpty()) {
            dutch = m_epg.names.value(QStringLiteral("nl/") + other);
        }
    }
    return dutch.isEmpty() && country.isEmpty() ? m_epgAny.value(name) : dutch;
}

void IptvModel::rebuildEpgIndex()
{
    m_epgBase.clear();
    for (auto it = m_epg.programmes.constBegin(); it != m_epg.programmes.constEnd(); ++it) {
        if (!it.key().startsWith(QLatin1String("xtream:"))) {
            m_epgBase.insert(it.key().section(QLatin1Char('@'), 0, 0).toLower(), it.key());
        }
    }
    // Zender zonder land: alleen koppelen als er één kandidaat is, want een verkeerde gids is erger dan geen
    m_epgAny.clear();
    for (auto it = m_epg.names.constBegin(); it != m_epg.names.constEnd(); ++it) {
        if (const qsizetype slash = it.key().indexOf(QLatin1Char('/')); slash > 0) {
            const QString name = it.key().mid(slash + 1);
            m_epgAny.insert(name, !m_epgAny.contains(name) || m_epgAny.value(name) == it.value() ? it.value() : QString());
        }
    }
}

QString IptvModel::freeGuideUrl()
{
    // Openbare repo kijkluister-epg, elke nacht overschreven door de workflow "Tv-gids"
    return QStringLiteral("https://raw.githubusercontent.com/firefly2008/kijkluister-epg/main/guide.xml.gz");
}

void IptvModel::setExtraEpgUrls(const QStringList &urls)
{
    QStringList clean;
    for (const QString &u : urls) {
        if (!u.trimmed().isEmpty() && !clean.contains(u.trimmed())) {
            clean << u.trimmed();
        }
    }
    if (clean == m_extraEpgUrls) {
        return;
    }
    m_extraEpgUrls = clean;
    m_settings.setValue(QStringLiteral("iptv/extraEpg"), m_extraEpgUrls);
    m_settings.sync();
    Q_EMIT sourcesChanged();
    // Gidsadressen opnieuw verzamelen en de gids ophalen
    QStringList all = m_epgUrls;
    for (const QString &u : std::as_const(m_extraEpgUrls)) {
        if (!all.contains(u)) {
            all << u;
        }
    }
    m_epgUrls = all;
    SecureStore::setValue(m_settings, QStringLiteral("iptv/epgUrls"), m_epgUrls);
    reloadEpg();
}

const QList<IptvModel::Programme> *IptvModel::programmesFor(const Channel &c) const
{
    const QString key = epgKey(c);
    const auto it = m_epg.programmes.constFind(key);
    return (key.isEmpty() || it == m_epg.programmes.constEnd()) ? nullptr : &it.value();
}

QVariantMap IptvModel::nowNext(int row) const
{
    if (row < 0 || row >= m_visible.size()) {
        return {};
    }
    const QList<Programme> *list = programmesFor(m_all.at(m_visible.at(row)));
    if (!list) {
        return {};
    }
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    auto fmt = [](qint64 secs) { return QDateTime::fromSecsSinceEpoch(secs).toLocalTime().toString(QStringLiteral("HH:mm")); };
    QVariantMap result;
    for (int i = 0; i < list->size(); ++i) {
        const Programme &p = list->at(i);
        if (p.stop <= now) {
            continue;
        }
        if (p.start <= now) {
            result[QStringLiteral("nowTitle")] = p.title;
            result[QStringLiteral("nowTime")] = fmt(p.start) + QStringLiteral(" – ") + fmt(p.stop);
            result[QStringLiteral("nowProgress")] = double(now - p.start) / qMax<qint64>(1, p.stop - p.start);
            result[QStringLiteral("nowDescription")] = p.description;
            result[QStringLiteral("nowStart")] = double(p.start);
            result[QStringLiteral("nowStop")] = double(p.stop);
            if (i + 1 < list->size()) {
                result[QStringLiteral("nextTitle")] = list->at(i + 1).title;
                result[QStringLiteral("nextTime")] = fmt(list->at(i + 1).start);
            }
        } else {
            result[QStringLiteral("nextTitle")] = p.title;
            result[QStringLiteral("nextTime")] = fmt(p.start);
        }
        break;
    }
    return result;
}

QVariantList IptvModel::guide(int row, bool withPast) const
{
    if (row < 0 || row >= m_visible.size()) {
        return {};
    }
    const QList<Programme> *list = programmesFor(m_all.at(m_visible.at(row)));
    if (!list) {
        return {};
    }
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const QDate today = QDate::currentDate();
    const Channel &channel = m_all.at(m_visible.at(row));
    QVariantList result;
    int upcoming = 0;
    for (const Programme &p : *list) {
        const bool replay = canReplay(channel, p, now);
        if (p.stop <= now && !(withPast && replay)) {
            continue;
        }
        const QDateTime start = QDateTime::fromSecsSinceEpoch(p.start).toLocalTime();
        const QDateTime stop = QDateTime::fromSecsSinceEpoch(p.stop).toLocalTime();
        const qint64 days = today.daysTo(start.date());
        QString day = days == 0 ? tr("Vandaag") : days == 1 ? tr("Morgen") : days == -1 ? tr("Gisteren") : QLocale().toString(start.date(), QStringLiteral("dddd d MMMM"));
        result.append(QVariantMap{
            {QStringLiteral("title"), p.title},
            {QStringLiteral("description"), p.description},
            {QStringLiteral("category"), p.category},
            {QStringLiteral("start"), start.toString(QStringLiteral("HH:mm"))},
            {QStringLiteral("stop"), stop.toString(QStringLiteral("HH:mm"))},
            {QStringLiteral("day"), day},
            {QStringLiteral("duration"), int((p.stop - p.start) / 60)},
            {QStringLiteral("startSecs"), double(p.start)},
            {QStringLiteral("stopSecs"), double(p.stop)},
            {QStringLiteral("isNow"), p.start <= now && p.stop > now},
            {QStringLiteral("isPast"), p.stop <= now},
            {QStringLiteral("canReplay"), replay},
            {QStringLiteral("progress"), p.start <= now ? qMin(1.0, double(now - p.start) / qMax<qint64>(1, p.stop - p.start)) : 0.0},
        });
        if (p.stop > now && ++upcoming >= 60) {
            break;
        }
    }
    return result;
}

// Xtream: gids van een zender rechtstreeks opvragen, zoals open-tv (get_simple_data_table)
void IptvModel::requestEpg(int row)
{
    if (row < 0 || row >= m_visible.size()) {
        return;
    }
    const Channel c = m_all.at(m_visible.at(row));
    if (c.xtreamSource < 0 || c.xtreamSource >= m_sources.size() || c.streamId.isEmpty()
        || m_shortEpgRequested.contains(c.streamId) || m_guideLinks.contains(c.url)) {
        return;
    }
    const QList<Programme> *existing = programmesFor(c);
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    // Zender met archief: ook de afgelopen dagen moeten erin staan
    const bool pastOk = c.catchupDays <= 0
                        || (existing && !existing->isEmpty() && existing->first().start < now - qMin(c.catchupDays, 7) * 86400LL + 43200);
    if (pastOk && existing && !existing->isEmpty() && existing->last().stop > now + 3600) {
        return; // al genoeg gids
    }
    m_shortEpgRequested.insert(c.streamId);
    const XtreamLogin login = xtreamLoginFor(m_sources.at(c.xtreamSource).toMap());
    if (!login.valid()) {
        return;
    }
    QUrl url(login.server + QStringLiteral("/player_api.php"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("username"), login.user);
    query.addQueryItem(QStringLiteral("password"), login.password);
    query.addQueryItem(QStringLiteral("action"), QStringLiteral("get_simple_data_table"));
    query.addQueryItem(QStringLiteral("stream_id"), c.streamId);
    url.setQuery(query);
    QNetworkReply *reply = m_network.get(request(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply, c] {
        reply->deleteLater();
        const QJsonArray listings = QJsonDocument::fromJson(reply->readAll()).object().value(QStringLiteral("epg_listings")).toArray();
        QList<Programme> programmes;
        auto text = [](const QJsonValue &v) { return QString::fromUtf8(QByteArray::fromBase64(v.toString().toUtf8())).trimmed(); };
        for (const QJsonValue &v : listings) {
            const QJsonObject o = v.toObject();
            Programme p;
            p.start = o.value(QStringLiteral("start_timestamp")).toVariant().toLongLong();
            p.stop = o.value(QStringLiteral("stop_timestamp")).toVariant().toLongLong();
            p.title = text(o.value(QStringLiteral("title")));
            p.description = text(o.value(QStringLiteral("description")));
            if (p.start > 0 && p.stop > p.start && !p.title.isEmpty()) {
                programmes.append(p);
            }
        }
        if (programmes.isEmpty() || m_guideLinks.contains(c.url)) {   // intussen zelf een andere gids gekozen
            return;
        }
        std::sort(programmes.begin(), programmes.end(), [](const Programme &a, const Programme &b) { return a.start < b.start; });
        const QString own = QStringLiteral("xtream:") + c.streamId;
        const QString key = epgKey(c);
        if (key.isEmpty() || key == own || m_epg.programmes.value(key).isEmpty()) {
            m_epg.programmes.insert(own, programmes);
        } else {
            // De zender heeft al een (volledige) gids: alleen aanvullen met wat eraan voorafging en erna komt
            QList<Programme> &full = m_epg.programmes[key];
            const qint64 first = full.first().start;
            const qint64 last = full.last().stop;
            QList<Programme> before;
            for (const Programme &p : std::as_const(programmes)) {
                if (p.stop <= first) {
                    before.append(p);
                } else if (p.start >= last) {
                    full.append(p);
                }
            }
            full = before + full;
        }
        ++m_epgRevision;
        Q_EMIT epgChanged();
    });
}

void IptvModel::saveEpgCache() const
{
    QJsonObject programmes;
    for (auto it = m_epg.programmes.constBegin(); it != m_epg.programmes.constEnd(); ++it) {
        QJsonArray list;
        for (const Programme &p : it.value()) {
            list.append(QJsonArray{double(p.start), double(p.stop), p.title, p.description, p.category});
        }
        programmes.insert(it.key(), list);
    }
    QJsonObject names;
    for (auto it = m_epg.names.constBegin(); it != m_epg.names.constEnd(); ++it) {
        names.insert(it.key(), it.value());
    }
    QJsonObject channels;
    for (auto it = m_epg.channels.constBegin(); it != m_epg.channels.constEnd(); ++it) {
        channels.insert(it.key(), QJsonArray{it->name, it->match, it->now, double(it->nowStop), it->icon});
    }
    QStringList urls;
    for (const GuideFile &f : guideFiles()) {
        urls << f.url;
    }
    QFile file(m_dataDir + QStringLiteral("/iptv-epg.json"));
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QJsonDocument(QJsonObject{{QStringLiteral("saved"), double(QDateTime::currentSecsSinceEpoch())},
                                             // Mislukte download: niet als "vers" bewaren, de volgende start probeert het opnieuw
                                             {QStringLiteral("urls"), m_epgFailures > 0 ? QJsonArray() : QJsonArray::fromStringList(urls)},
                                             {QStringLiteral("version"), QStringLiteral(KIJKLUISTER_VERSION)},
                                             {QStringLiteral("programmes"), programmes},
                                             {QStringLiteral("channels"), channels},
                                             {QStringLiteral("names"), names}}).toJson(QJsonDocument::Compact));
    }
}

bool IptvModel::loadEpgCache()
{
    QFile file(m_dataDir + QStringLiteral("/iptv-epg.json"));
    if (m_epgUrls.isEmpty() || !file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    const qint64 saved = qint64(root.value(QStringLiteral("saved")).toDouble());
    const QJsonObject programmes = root.value(QStringLiteral("programmes")).toObject();
    for (auto it = programmes.constBegin(); it != programmes.constEnd(); ++it) {
        QList<Programme> list;
        for (const QJsonValue &v : it.value().toArray()) {
            const QJsonArray a = v.toArray();
            list.append({qint64(a.at(0).toDouble()), qint64(a.at(1).toDouble()), a.at(2).toString(), a.at(3).toString(), a.at(4).toString()});
        }
        m_epg.programmes.insert(it.key(), list);
    }
    const QJsonObject names = root.value(QStringLiteral("names")).toObject();
    for (auto it = names.constBegin(); it != names.constEnd(); ++it) {
        m_epg.names.insert(it.key(), it.value().toString());
    }
    const QJsonObject channels = root.value(QStringLiteral("channels")).toObject();
    for (auto it = channels.constBegin(); it != channels.constEnd(); ++it) {
        const QJsonArray a = it.value().toArray();
        m_epg.channels.insert(it.key(), {a.at(0).toString(), a.at(1).toString(), a.at(2).toString(), qint64(a.at(3).toDouble()), a.at(4).toString()});
    }
    rebuildEpgIndex();
    ++m_epgRevision;
    m_epgStatus = tr("Gids: %1 zenders").arg(m_epg.programmes.size());
    // Ouder dan 6 uur, of er is sindsdien een gidsadres bijgekomen: opnieuw ophalen
    const QStringList cachedUrls = root.value(QStringLiteral("urls")).toVariant().toStringList();
    for (const GuideFile &f : guideFiles()) {
        if (!cachedUrls.contains(f.url)) {
            return false;
        }
    }
    // Na een update van Kijkluister: gids meteen vers ophalen (nieuwe bronnen in de gratis gids)
    if (root.value(QStringLiteral("version")).toString() != QStringLiteral(KIJKLUISTER_VERSION)) {
        return false;
    }
    return QDateTime::currentSecsSinceEpoch() - saved < 6 * 3600;
}
