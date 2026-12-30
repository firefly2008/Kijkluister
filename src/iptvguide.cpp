// SPDX-License-Identifier: GPL-2.0-or-later
// IPTV: zoeken, gidsraster, Nu op tv, herinneringen en series
#include "iptvshared.h"

using namespace iptvshared;

QVariantList IptvModel::searchAll(const QString &query, int limit) const
{
    const QString q = query.trimmed();
    QVariantList result;
    if (q.size() < 2) {
        return result;
    }
    QVariantList programmes;
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    QSet<QString> seenChannels;
    for (const Channel &c : m_all) {
        if (seenChannels.contains(c.url) || !offered(c)) {
            continue;
        }
        seenChannels.insert(c.url);
        if (c.name.contains(q, Qt::CaseInsensitive) && result.size() < limit) {
            result.append(QVariantMap{{QStringLiteral("kind"), QStringLiteral("channel")}, {QStringLiteral("name"), c.name},
                                      {QStringLiteral("detail"), c.group}, {QStringLiteral("icon"), c.logo},
                                      {QStringLiteral("url"), c.url}});
        }
        if (programmes.size() >= limit) {
            continue;
        }
        if (const QList<Programme> *list = programmesFor(c)) {
            for (const Programme &p : *list) {
                if (p.stop <= now || !p.title.contains(q, Qt::CaseInsensitive)) {
                    continue;
                }
                const QDateTime start = QDateTime::fromSecsSinceEpoch(p.start).toLocalTime();
                const qint64 days = QDate::currentDate().daysTo(start.date());
                const QString day = p.start <= now ? tr("Nu") : days == 0 ? tr("Vandaag") : days == 1 ? tr("Morgen")
                                  : QLocale().toString(start.date(), QStringLiteral("dddd"));
                programmes.append(QVariantMap{{QStringLiteral("kind"), QStringLiteral("programme")}, {QStringLiteral("name"), p.title},
                                              {QStringLiteral("detail"), QStringLiteral("%1 · %2 %3").arg(c.name, day, start.toString(QStringLiteral("HH:mm")))},
                                              {QStringLiteral("icon"), c.logo}, {QStringLiteral("url"), c.url},
                                              {QStringLiteral("channel"), c.name},
                                              {QStringLiteral("startSecs"), double(p.start)}, {QStringLiteral("stopSecs"), double(p.stop)},
                                              {QStringLiteral("isNow"), p.start <= now}});
                if (programmes.size() >= limit) {
                    break;
                }
            }
        }
    }
    std::sort(programmes.begin(), programmes.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(QStringLiteral("startSecs")).toDouble() < b.toMap().value(QStringLiteral("startSecs")).toDouble();
    });
    result.append(programmes);
    return result;
}

int IptvModel::showChannel(const QString &url)
{
    if (!m_search.isEmpty()) {
        setSearch(QString());
    }
    if (m_group != allGroup) {
        setGroup(allGroup);
    }
    for (int row = 0; row < m_visible.size(); ++row) {
        if (m_all.at(m_visible.at(row)).url == url) {
            return row;
        }
    }
    // Zender uit een verborgen categorie (favoriet of herinnering): dan die lijst zelf
    if (const Channel *c = channelByUrl(url)) {
        setGroup(m_favNumbers.contains(url) ? favoritesGroup : QString(c->group));
        return rowOf(url);
    }
    return -1;
}

// ---------------------------------------------------------------- 4.4: gidsraster, Nu op tv, herinneringen, series

const IptvModel::Channel *IptvModel::channelByUrl(const QString &url) const
{
    for (const Channel &c : m_all) {
        if (c.url == url) {
            return &c;
        }
    }
    return nullptr;
}

QVariantList IptvModel::guideGrid(int first, int count, double from, double until) const
{
    QVariantList rows;
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    auto fmt = [](qint64 secs) { return QDateTime::fromSecsSinceEpoch(secs).toLocalTime().toString(QStringLiteral("HH:mm")); };
    for (int row = qMax(0, first); row < m_visible.size() && row < first + count; ++row) {
        const Channel &c = m_all.at(m_visible.at(row));
        QVariantList programmes;
        if (const QList<Programme> *list = programmesFor(c)) {
            for (const Programme &p : *list) {
                if (p.stop <= qint64(from) || p.start >= qint64(until)) {
                    continue;
                }
                programmes.append(QVariantMap{
                    {QStringLiteral("title"), p.title},
                    {QStringLiteral("description"), p.description},
                    {QStringLiteral("startSecs"), double(p.start)},
                    {QStringLiteral("stopSecs"), double(p.stop)},
                    {QStringLiteral("start"), fmt(p.start)},
                    {QStringLiteral("stop"), fmt(p.stop)},
                    {QStringLiteral("isNow"), p.start <= now && p.stop > now},
                    {QStringLiteral("canReplay"), canReplay(c, p, now)},
                });
            }
        }
        rows.append(QVariantMap{{QStringLiteral("row"), row}, {QStringLiteral("name"), c.name}, {QStringLiteral("logo"), c.logo},
                                {QStringLiteral("url"), c.url}, {QStringLiteral("programmes"), programmes},
                                {QStringLiteral("number"), numberFor(row)}, {QStringLiteral("archiveDays"), c.catchupDays},
                                {QStringLiteral("web"), c.url.startsWith(webPrefix)}});
    }
    return rows;
}

QVariantList IptvModel::favoritesNow(int limit) const
{
    QVariantList result;
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    auto fmt = [](qint64 secs) { return QDateTime::fromSecsSinceEpoch(secs).toLocalTime().toString(QStringLiteral("HH:mm")); };
    auto itemFor = [&](const Channel &c) {
        QVariantMap item{{QStringLiteral("url"), c.url}, {QStringLiteral("name"), c.name}, {QStringLiteral("logo"), c.logo},
                         {QStringLiteral("title"), QString()}, {QStringLiteral("time"), QString()}, {QStringLiteral("progress"), -1.0}};
        if (const QList<Programme> *list = programmesFor(c)) {
            for (const Programme &p : *list) {
                if (p.start <= now && p.stop > now) {
                    item[QStringLiteral("title")] = p.title;
                    item[QStringLiteral("time")] = fmt(p.start) + QStringLiteral(" – ") + fmt(p.stop);
                    item[QStringLiteral("progress")] = double(now - p.start) / qMax<qint64>(1, p.stop - p.start);
                    break;
                }
            }
        }
        return item;
    };
    QSet<QString> used;
    QHash<QString, int> favoriteAt;
    for (int i = 0; i < m_all.size(); ++i) {
        if (m_favorites.contains(m_all.at(i).url) && !favoriteAt.contains(m_all.at(i).url)) {
            favoriteAt.insert(m_all.at(i).url, i);
        }
    }
    for (const QString &url : m_favoriteOrder) {   // eigen volgorde
        if (!favoriteAt.contains(url)) {
            continue;
        }
        used.insert(url);
        result.append(itemFor(m_all.at(favoriteAt.value(url))));
        if (result.size() >= limit) {
            return result;
        }
    }
    // 4.23: te weinig favorieten? Aanvullen met zenders waar nu volgens de gids iets op is,
    // zodat de rij ook zonder favorieten laat zien wat er op tv is (nooit zenders voor volwassenen).
    const QRegularExpression &adult = adultPattern();
    const int fill = qMin(limit, 8);
    for (const Channel &c : m_all) {
        if (result.size() >= fill) {
            break;
        }
        if (used.contains(c.url) || adult.match(c.group).hasMatch() || adult.match(c.name).hasMatch()) {
            continue;
        }
        const QVariantMap item = itemFor(c);
        if (item.value(QStringLiteral("title")).toString().isEmpty()) {
            continue;
        }
        used.insert(c.url);
        result.append(item);
    }
    return result;
}

bool IptvModel::isReminder(const QString &url, double start) const
{
    for (const QVariant &v : m_reminders) {
        const QVariantMap r = v.toMap();
        if (r.value(QStringLiteral("url")).toString() == url && qint64(r.value(QStringLiteral("start")).toDouble()) == qint64(start)) {
            return true;
        }
    }
    return false;
}

void IptvModel::toggleReminder(const QString &channel, const QString &url, const QString &logo, const QString &title, double start)
{
    for (int i = 0; i < m_reminders.size(); ++i) {
        const QVariantMap r = m_reminders.at(i).toMap();
        if (r.value(QStringLiteral("url")).toString() == url && qint64(r.value(QStringLiteral("start")).toDouble()) == qint64(start)) {
            m_reminders.removeAt(i);
            SecureStore::setValue(m_settings, QStringLiteral("iptv/reminders"), m_reminders);
            qInfo() << "Reminder removed" << title;
            Q_EMIT remindersChanged();
            return;
        }
    }
    m_reminders.append(QVariantMap{{QStringLiteral("channel"), channel}, {QStringLiteral("url"), url}, {QStringLiteral("logo"), logo},
                                   {QStringLiteral("title"), title}, {QStringLiteral("start"), start}});
    SecureStore::setValue(m_settings, QStringLiteral("iptv/reminders"), m_reminders);
    qInfo() << "Reminder set" << title << QDateTime::fromSecsSinceEpoch(qint64(start)).toString(Qt::ISODate);
    Q_EMIT remindersChanged();
    checkReminders();
}

void IptvModel::checkReminders()
{
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    bool changed = false;
    for (int i = m_reminders.size() - 1; i >= 0; --i) {
        QVariantMap r = m_reminders.at(i).toMap();
        const qint64 start = qint64(r.value(QStringLiteral("start")).toDouble());
        if (start - now <= 120) {
            m_reminders.removeAt(i);
            changed = true;
            // Te laat (meer dan een half uur bezig): stil weghalen
            if (now - start < 1800) {
                r[QStringLiteral("time")] = QDateTime::fromSecsSinceEpoch(start).toLocalTime().toString(QStringLiteral("HH:mm"));
                qInfo() << "Reminder due" << r.value(QStringLiteral("title")).toString();
                Q_EMIT reminderDue(r);
            }
        }
    }
    if (changed) {
        SecureStore::setValue(m_settings, QStringLiteral("iptv/reminders"), m_reminders);
        Q_EMIT remindersChanged();
    }
}

bool IptvModel::isSeries(const QString &url, const QString &title) const
{
    for (const QVariant &v : m_seriesRules) {
        const QVariantMap r = v.toMap();
        if (r.value(QStringLiteral("url")).toString() == url
            && r.value(QStringLiteral("title")).toString().compare(title, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

void IptvModel::toggleSeries(const QString &channel, const QString &url, const QString &title)
{
    for (int i = 0; i < m_seriesRules.size(); ++i) {
        const QVariantMap r = m_seriesRules.at(i).toMap();
        if (r.value(QStringLiteral("url")).toString() == url
            && r.value(QStringLiteral("title")).toString().compare(title, Qt::CaseInsensitive) == 0) {
            m_seriesRules.removeAt(i);
            SecureStore::setValue(m_settings, QStringLiteral("iptv/series"), m_seriesRules);
            qInfo() << "Series removed" << title;
            Q_EMIT seriesChanged();
            return;
        }
    }
    m_seriesRules.append(QVariantMap{{QStringLiteral("channel"), channel}, {QStringLiteral("url"), url}, {QStringLiteral("title"), title}});
    SecureStore::setValue(m_settings, QStringLiteral("iptv/series"), m_seriesRules);
    qInfo() << "Series added" << title << channel;
    Q_EMIT seriesChanged();
    planSeries();
}

void IptvModel::planSeries()
{
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    int planned = 0;
    for (const QVariant &v : std::as_const(m_seriesRules)) {
        const QVariantMap r = v.toMap();
        const QString url = r.value(QStringLiteral("url")).toString();
        const QString title = r.value(QStringLiteral("title")).toString();
        const Channel *c = channelByUrl(url);
        const QList<Programme> *list = c ? programmesFor(*c) : nullptr;
        if (!list) {
            continue;
        }
        for (const Programme &p : *list) {
            // Alles wat nog komt (of net begonnen is) in de komende twee dagen
            if (p.stop > now && p.start < now + 48 * 3600 && p.title.compare(title, Qt::CaseInsensitive) == 0) {
                Q_EMIT seriesEpisode(r.value(QStringLiteral("channel")).toString(), url, p.title, p.start, p.stop);
                ++planned;
            }
        }
    }
    if (planned > 0) {
        qInfo() << "Series: checked" << planned << "broadcast(s)";
    }
}

int IptvModel::rowOf(const QString &url) const
{
    for (int row = 0; row < m_visible.size(); ++row) {
        if (m_all.at(m_visible.at(row)).url == url) {
            return row;
        }
    }
    return -1;
}

// ---------------------------------------------------------------- 4.25: zenderlijst voor telefoon of andere pc

// Kort kenmerk van een zender; het adres zelf (met inloggegevens) verlaat de pc nooit
QString IptvModel::channelId(const QString &url)
{
    return QString::fromLatin1(QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha256).toHex().left(20));
}

QVariantList IptvModel::channelList(const QString &query, const QString &group, int limit, bool hideAdult) const
{
    static const QRegularExpression adult(QStringLiteral("(?<!\\w)(xxx|adult|adults|18\\+|porn|erotic|erotiek|playboy|hustler|brazzers|private tv)(?!\\w)"),
                                          QRegularExpression::CaseInsensitiveOption);
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    QList<const Channel *> found;
    QSet<QString> seen;
    for (const Channel &c : m_all) {
        if (c.url.startsWith(webPrefix) || seen.contains(c.url) || !offered(c)) {
            continue;   // NPO en RTL: alleen op hun eigen site
        }
        const bool match = !query.isEmpty() ? c.name.contains(query, Qt::CaseInsensitive)
                         : group == favoritesGroup ? m_favNumbers.contains(c.url)
                         : group.isEmpty() || group == allGroup || c.group == group;
        if (!match || (hideAdult && (adult.match(c.group).hasMatch() || adult.match(c.name).hasMatch()))) {
            continue;
        }
        seen.insert(c.url);
        found.append(&c);
        if (found.size() >= limit) {
            break;
        }
    }
    if (query.isEmpty() && group == favoritesGroup) {
        std::sort(found.begin(), found.end(), [this](const Channel *a, const Channel *b) { return m_favNumbers.value(a->url) < m_favNumbers.value(b->url); });
    }
    QVariantList result;
    for (const Channel *c : std::as_const(found)) {
        QString title;
        if (const QList<Programme> *list = programmesFor(*c)) {
            for (const Programme &p : *list) {
                if (p.start <= now && p.stop > now) {
                    title = p.title;
                    break;
                }
            }
        }
        result.append(QVariantMap{{QStringLiteral("id"), channelId(c->url)}, {QStringLiteral("name"), c->name},
                                  {QStringLiteral("logo"), c->logo.startsWith(QLatin1String("http")) ? c->logo : QString()},
                                  {QStringLiteral("now"), title}});
    }
    return result;
}

QString IptvModel::urlForId(const QString &id) const
{
    for (const Channel &c : m_all) {
        if (!c.url.startsWith(webPrefix) && channelId(c.url) == id) {
            return c.url;
        }
    }
    return {};
}

QString IptvModel::nameForUrl(const QString &url) const
{
    const Channel *c = channelByUrl(url);
    return c ? c->name : QString();
}

// ---------------------------------------------------------------- 4.33: films op tv

// 2 = film volgens de gids, 1 = misschien (dan moet TMDB hem kennen), 0 = geen film.
// title wordt de titel zonder jaartal en genre erachter ("Seized Actie" -> "Seized"), year het jaartal als dat er staat
int IptvModel::filmKind(const QString &category, const QString &description, int minutes, bool filmChannel, QString &title, int &year)
{
    using Option = QRegularExpression;
    static const Option film(QStringLiteral("\\b(speel|tv-|televisie|bioscoop|actie|avonturen|familie|horror|animatie|teken|misdaad|oorlogs)?(film|movie|cinema|spielfilm)s?\\b"), Option::CaseInsensitiveOption);
    static const Option other(QStringLiteral("serie|series|show|sport|voetbal|documentaire|documentary|magazine|nieuws|news|journaal|muziek|kort"), Option::CaseInsensitiveOption);
    static const Option genre(QStringLiteral("\\s+(actie|avontuur|komedie|drama|thriller|horror|misdaad|romantiek|romantisch|oorlog|western|science ?fiction|scifi|animatie|familie|fantasy|mysterie|(?:speel|actie|familie|horror|animatie)film)$"), Option::CaseInsensitiveOption);
    static const Option dated(QStringLiteral("\\b\\w*(film|komedie|thriller|drama|western)\\b[^.]{0,40}?\\b((?:19[3-9]|20[0-4])\\d)\\b"), Option::CaseInsensitiveOption);
    static const Option feature(QStringLiteral("^\\s*(speel|televisie|tv-)film\\b"), Option::CaseInsensitiveOption);
    static const Option noFilm(QStringLiteral("\\b(verslag|wedstrijd|talkshow|documentaire\\w*|\\w*serie|aflevering|seizoen|season|s\\d+ ?e\\d+|live|concert|voetbal|finale|korte film|making of|nieuws|journaal|presentat\\w+|kijkers)\\b"), Option::CaseInsensitiveOption);
    static const Option match(QStringLiteral("\\s(-|vs\\.?|v)\\s"), Option::CaseInsensitiveOption);
    static const Option bracketYear(QStringLiteral("\\s*[\\(\\[]((?:19|20)\\d{2})[\\)\\]]\\s*$"));
    static const Option prefix(QStringLiteral("^\\s*(speel)?film\\s*:\\s*"), Option::CaseInsensitiveOption);

    if (minutes < 60 || minutes > 330) {
        return 0;
    }
    title = title.simplified();
    if (const auto m = bracketYear.match(title); m.hasMatch() && m.capturedStart() > 0) {
        year = m.captured(1).toInt();
        title.truncate(m.capturedStart());
    }
    bool named = false;
    if (const auto m = prefix.match(title); m.hasMatch() && m.capturedEnd() < title.size()) {
        title.remove(0, m.capturedEnd());
        named = true;
    }
    if (const auto m = genre.match(title); m.hasMatch()) {
        // "Het Drama" is zelf een titel: alleen op een filmkanaal of als er meer woorden voor staan
        if (filmChannel || title.left(m.capturedStart()).contains(QLatin1Char(' '))) {
            title.truncate(m.capturedStart());
            named = named || filmChannel;
        }
    }
    if (const auto m = dated.match(description); m.hasMatch() && !noFilm.match(description).hasMatch()) {
        year = year > 0 ? year : m.captured(2).toInt();
        named = true;
    }
    if (title.isEmpty()) {
        return 0;
    }
    if (film.match(category).hasMatch() && !other.match(category).hasMatch()) {
        return 2;
    }
    if (!category.isEmpty() && category != QLatin1String("vide")) {
        return 0;
    }
    if (noFilm.match(title).hasMatch() || match.match(title).hasMatch()) {
        return 0;
    }
    if (named || feature.match(description).hasMatch() || (filmChannel && minutes >= 75)) {
        return 2;
    }
    return minutes >= 80 && minutes <= 240 && !noFilm.match(description).hasMatch() ? 1 : 0;
}

// Films van nu tot morgennacht op de zenders van de kijker. Zenders uit het buitenland alleen als favoriet: sommige
// aanbieders hebben er duizenden
QVariantList IptvModel::filmBroadcasts() const
{
    static const QRegularExpression filmName(QStringLiteral("\\b(film ?1|film|films|movies?|cinema|cinemax|hbo)\\b"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression adultTitle(QStringLiteral("\\((hard|soft)\\)|\\berotiek\\b|\\berotic\\b"), QRegularExpression::CaseInsensitiveOption);
    const QRegularExpression &adult = adultPattern();
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const QDate today = QDateTime::currentDateTime().addSecs(-5 * 3600).date();   // de tv-dag loopt tot vijf uur
    const qint64 until = QDateTime(today.addDays(2), QTime(5, 0)).toSecsSinceEpoch();

    // Dezelfde zender staat er vaak in meer kwaliteiten: één keer, liefst je favoriet, en liever in Kijkluister dan op een site
    QHash<QString, const Channel *> channels;
    QStringList order;
    const auto worth = [this](const Channel &c) { return (m_favorites.contains(c.url) ? 2 : 0) + (c.url.startsWith(webPrefix) ? 0 : 1); };
    for (const Channel &c : m_all) {
        if (!offered(c) || adult.match(c.group).hasMatch() || adult.match(c.name).hasMatch()) {
            continue;
        }
        const QString country = countryOf(c.matchName(), c.epgId), group = groupPrefix(c.group).toLower();
        const auto dutch = [](const QString &code) { return code.isEmpty() || code == QLatin1String("nl") || code == QLatin1String("be") || code == QLatin1String("nld"); };
        if (!m_favorites.contains(c.url) && !(dutch(country) && dutch(group))) {
            continue;
        }
        const QString key = epgKey(c);
        if (key.isEmpty() || !m_epg.programmes.contains(key)) {
            continue;
        }
        if (const Channel *had = channels.value(key); !had) {
            channels.insert(key, &c);
            order << key;
        } else if (worth(c) > worth(*had)) {
            channels.insert(key, &c);
        }
    }
    QVariantList result;
    QSet<QString> seen;
    for (const QString &key : std::as_const(order)) {
        const Channel &c = *channels.value(key);
        const QList<Programme> &list = m_epg.programmes[key];
        QHash<QString, int> times;
        for (const Programme &p : list) {
            ++times[p.title];
        }
        const bool filmChannel = filmName.match(c.matchName()).hasMatch();
        for (const Programme &p : list) {
            if (p.stop <= now || p.start >= until || adultTitle.match(p.title).hasMatch() || adult.match(p.category).hasMatch()) {
                continue;
            }
            QString title = p.title;
            int year = 0;
            const int kind = filmKind(p.category, p.description, int((p.stop - p.start) / 60), filmChannel, title, year);
            // Komt het om de haverklap terug, dan is het een programma en geen film
            if (kind == 0 || (kind == 1 && times.value(p.title) > 3)) {
                continue;
            }
            const QString once = title.toLower() + QLatin1Char('|') + QString::number(p.start) + QLatin1Char('|') + guideName(c.matchName());
            if (seen.contains(once)) {
                continue;
            }
            seen.insert(once);
            const auto clock = [](qint64 secs) { return QDateTime::fromSecsSinceEpoch(secs).toString(QStringLiteral("HH:mm")); };
            result.append(QVariantMap{{QStringLiteral("key"), channelId(c.url) + QLatin1Char('/') + QString::number(p.start)}, {QStringLiteral("kind"), QStringLiteral("movie")},
                                      {QStringLiteral("title"), title}, {QStringLiteral("guideTitle"), p.title}, {QStringLiteral("year"), year > 0 ? QString::number(year) : QString()},
                                      {QStringLiteral("overview"), p.description}, {QStringLiteral("sure"), kind == 2},
                                      {QStringLiteral("startSecs"), double(p.start)}, {QStringLiteral("stopSecs"), double(p.stop)},
                                      {QStringLiteral("start"), clock(p.start)}, {QStringLiteral("stop"), clock(p.stop)},
                                      {QStringLiteral("channel"), c.name}, {QStringLiteral("url"), c.url}, {QStringLiteral("logo"), c.logo},
                                      {QStringLiteral("web"), c.url.startsWith(webPrefix)}});
        }
    }
    std::stable_sort(result.begin(), result.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(QStringLiteral("startSecs")).toDouble() < b.toMap().value(QStringLiteral("startSecs")).toDouble();
    });
    return result;
}

bool IptvModel::selfTestFilms()
{
    const auto is = [](const char *category, const char *description, int minutes, bool channel, const char *name, int kind, const char *plain, int wantedYear) {
        QString title = QString::fromUtf8(name);
        int year = 0;
        const int found = filmKind(QString::fromUtf8(category), QString::fromUtf8(description), minutes, channel, title, year);
        const bool ok = found == kind && (kind == 0 || (title == QString::fromUtf8(plain) && year == wantedYear));
        if (!ok) {
            qWarning() << "Film kind" << name << found << title << year;
        }
        return ok;
    };
    bool ok = is("Film", "", 95, false, "Zwartboek (2006)", 2, "Zwartboek", 2006);
    ok &= is("", "Een studiebeurs.", 120, true, "Cairo Conspiracy Drama", 2, "Cairo Conspiracy", 0);
    ok &= is("", "Amerikaanse actiefilm uit 1988 met Bruce Willis.", 130, false, "Die Hard", 2, "Die Hard", 1988);
    ok &= is("", "Een agent zit vast in een flat.", 130, false, "Die Hard", 1, "Die Hard", 0);
    ok &= is("", "Verslag van een wedstrijd.", 106, false, "Keuken Kampioen Divisie: MVV - Vitesse", 0, "", 0);
    ok &= is("Série/Feuilleton", "", 90, false, "Capitaine Marleau", 0, "", 0);
    ok &= is("Documentaire film", "", 90, false, "Oerwoud", 0, "", 0);
    ok &= is("", "Een influencer vertelt leugens; een film gaat in première.", 20, false, "Hamster & Grietje", 0, "", 0);
    ok &= is("", "Laatste aflevering van het seizoen.", 90, false, "Boer zoekt vrouw", 0, "", 0);
    return ok;
}
