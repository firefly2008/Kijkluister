// SPDX-License-Identifier: GPL-2.0-or-later
#include "vod.h"
#include "playback.h"
#include "streamsearch.h"

#include "iptvshared.h"

#include <numeric>

using namespace iptvshared;

namespace {
const QString kAll = QStringLiteral("Alles");
const QString kContinue = QStringLiteral("Verder kijken");
const QString kFollowed = QStringLiteral("Gevolgd");
constexpr qint64 kFresh = 12 * 3600;
constexpr int kMaxProgress = 200;
constexpr qint64 kFollowEvery = 6 * 3600;

QString keyOf(const QVariantMap &item)
{
    return item.value(QStringLiteral("key")).toString();
}

// Genoeg om een titel later te tonen en af te spelen, ook als de lijst nog niet geladen is
QJsonObject snapshot(const QVariantMap &item)
{
    QJsonObject o;
    for (const char *name : {"title", "poster", "backdrop", "year", "ext", "category", "adult"}) {
        const QVariant v = item.value(QLatin1String(name));
        if (!v.toString().isEmpty()) {
            o.insert(QLatin1String(name), QJsonValue::fromVariant(v));
        }
    }
    return o;
}

QString text(const QJsonObject &o, std::initializer_list<const char *> keys)
{
    for (const char *key : keys) {
        const QJsonValue v = o.value(QLatin1String(key));
        const QString s = v.isArray() ? v.toArray().first().toString() : v.isString() || v.isDouble() ? v.toVariant().toString().trimmed() : QString();
        if (!s.isEmpty() && s != QLatin1String("null") && s != QLatin1String("N/A")) {
            return s;
        }
    }
    return {};
}

// Alleen plaatjes van internet; een lijst mag nooit naar een bestand op deze pc wijzen
QString picture(const QString &url)
{
    return url.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) || url.startsWith(QLatin1String("https://"), Qt::CaseInsensitive) ? url : QString();
}

int yearIn(const QString &s)
{
    static const QRegularExpression year(QStringLiteral("(?<!\\d)(19\\d\\d|20\\d\\d)(?!\\d)"));
    return year.match(s).captured(1).toInt();
}

// "Titel (2020)" of "Titel - 2020": jaar eraf
QString splitYear(QString title, int &year)
{
    static const QRegularExpression tail(QStringLiteral("\\s*(?:[\\[(](19\\d\\d|20\\d\\d)[\\])]|\\s-\\s(19\\d\\d|20\\d\\d))\\s*$"));
    const auto m = tail.match(title);
    if (m.hasMatch() && m.capturedStart() > 0) {
        year = (m.captured(1) + m.captured(2)).toInt();
        title.truncate(m.capturedStart());
    }
    return title.trimmed();
}

bool safeId(const QString &id)
{
    static const QRegularExpression valid(QStringLiteral("^[A-Za-z0-9_-]{1,40}$"));
    return valid.match(id).hasMatch();
}

QString safeExt(const QString &ext)
{
    static const QRegularExpression valid(QStringLiteral("^[A-Za-z0-9]{1,5}$"));
    return valid.match(ext).hasMatch() ? ext.toLower() : QStringLiteral("mp4");
}

QString folded(const QString &s)
{
    QString out = s.normalized(QString::NormalizationForm_D).toLower();
    static const QRegularExpression marks(QStringLiteral("[\\x{0300}-\\x{036f}]"));
    return out.remove(marks);
}

// Aanbieders schrijven genres in allerlei talen: herkennen aan woorden (zonder accenten), tonen onder een vaste naam.
// De volgorde is de plek van de bit in Item::genres en in vod-*.bin: alleen achteraan aanvullen (hooguit 32).
struct Genre {
    const char *name;
    const char *words;
};
constexpr Genre kGenres[] = {
    {QT_TRANSLATE_NOOP("Vod", "Actie"), "actie|actiefilms?|action|aktion|azione|accion|aksiyon"},
    {QT_TRANSLATE_NOOP("Vod", "Animatie"), "animatie|animatiefilms?|animation|animated|anime|tekenfilms?|cartoons?|zeichentrick"},
    {QT_TRANSLATE_NOOP("Vod", "Avontuur"), "avontuur|avonturen|avonturenfilms?|adventures?|abenteuer|aventures?"},
    {QT_TRANSLATE_NOOP("Vod", "Biografie"), "biografie|biografisch|biography|biographie|biopic"},
    {QT_TRANSLATE_NOOP("Vod", "Documentaire"), "docu|docus|documentaires?|documentary|documentaries|dokumentation|dokumentarfilme?|doku"},
    {QT_TRANSLATE_NOOP("Vod", "Drama"), "dramas?|drame|dramafilms?"},
    {QT_TRANSLATE_NOOP("Vod", "Familie"), "familie|familiefilms?|family|familial|famille"},
    {QT_TRANSLATE_NOOP("Vod", "Fantasy"), "fantasy|fantasie|fantastique"},
    {QT_TRANSLATE_NOOP("Vod", "Geschiedenis"), "geschiedenis|historisch|history|historical|histoire|historie"},
    {QT_TRANSLATE_NOOP("Vod", "Horror"), "horror|horrorfilms?|horreur|griezelfilms?"},
    {QT_TRANSLATE_NOOP("Vod", "Kerst"), "kerst|kerstfilms?|christmas|xmas|weihnachten"},
    {QT_TRANSLATE_NOOP("Vod", "Kinderen"), "kids|kinder|kinderen|kinderfilms?|kinderseries|children|jeugd|enfants"},
    {QT_TRANSLATE_NOOP("Vod", "Komedie"), "komedies?|comedy|comedies|komodie|comedie|humor|cabaret|stand[ -]?up"},
    {QT_TRANSLATE_NOOP("Vod", "Misdaad"), "misdaad|crime|krimi|policier"},
    {QT_TRANSLATE_NOOP("Vod", "Muziek"), "muziek|music|musicals?|musik|musique|concerts?|concerten"},
    {QT_TRANSLATE_NOOP("Vod", "Mysterie"), "mysterie|mystery|mystere"},
    {QT_TRANSLATE_NOOP("Vod", "Oorlog"), "oorlog|oorlogsfilms?|war|krieg|kriegsfilme?|guerre"},
    {QT_TRANSLATE_NOOP("Vod", "Reality"), "reality|reality[ -]?tv|realityseries"},
    {QT_TRANSLATE_NOOP("Vod", "Romantiek"), "romantiek|romantisch|romantische|romance|romantic|romantik|liebesfilme?"},
    {QT_TRANSLATE_NOOP("Vod", "Sciencefiction"), "science[ -]?fiction|sci[ -]?fi|sf"},
    {QT_TRANSLATE_NOOP("Vod", "Soap"), "soaps?|soapseries"},
    {QT_TRANSLATE_NOOP("Vod", "Sport"), "sports?"},
    {QT_TRANSLATE_NOOP("Vod", "Talkshow"), "talk|talkshows?"},
    {QT_TRANSLATE_NOOP("Vod", "Thriller"), "thrillers?"},
    {QT_TRANSLATE_NOOP("Vod", "Western"), "westerns?"},
};
constexpr int kGenreCount = int(std::size(kGenres));
static_assert(kGenreCount <= 32);
const QString kNoGenre = QStringLiteral("?");

quint32 genreBits(const QString &text)
{
    if (text.isEmpty()) {
        return 0;
    }
    static const QList<QRegularExpression> patterns = [] {
        QList<QRegularExpression> list;
        for (const Genre &g : kGenres) {
            list.append(QRegularExpression(QStringLiteral("(?<![a-z0-9])(?:") + QLatin1String(g.words) + QStringLiteral(")(?![a-z0-9])")));
        }
        return list;
    }();
    const QString hay = folded(text);
    quint32 bits = 0;
    for (int n = 0; n < kGenreCount; ++n) {
        if (patterns.at(n).match(hay).hasMatch()) {
            bits |= quint32(1) << n;
        }
    }
    return bits;
}

QString genreLabel(int n)
{
    return n < 0 ? Vod::tr("Genre onbekend") : Vod::tr(kGenres[n].name);
}

// Plekken in de vaste lijst, op alfabet in de taal van het scherm
QList<int> genreOrder()
{
    QList<int> order(kGenreCount);
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [](int a, int b) { return genreLabel(a).localeAwareCompare(genreLabel(b)) < 0; });
    return order;
}

// De vaste namen, los van de taal van het scherm (voor de duimen)
QString genreKeyText(quint32 bits)
{
    QStringList names;
    for (int n = 0; n < kGenreCount; ++n) {
        if (bits & (quint32(1) << n)) {
            names << QString::fromLatin1(kGenres[n].name);
        }
    }
    return names.join(QStringLiteral(" / "));
}

QString genreText(quint32 bits)
{
    QStringList names;
    for (int n = 0; n < kGenreCount; ++n) {
        if (bits & (quint32(1) << n)) {
            names << genreLabel(n);
        }
    }
    std::sort(names.begin(), names.end(), [](const QString &a, const QString &b) { return a.localeAwareCompare(b) < 0; });
    return names.join(QStringLiteral(" / "));   // zoals in de eigen bibliotheek
}

bool hasGenre(quint32 bits, const QString &genre, quint32 wanted)
{
    return genre.isEmpty() || (genre == kNoGenre ? bits == 0 : (bits & wanted) != 0);
}

QUrl apiUrl(const QString &server, const QString &user, const QString &password, const QString &action, const QString &key = {}, const QString &id = {})
{
    QUrl url(server + QStringLiteral("/player_api.php"));
    // Zelf coderen: QUrlQuery laat een + staan, en die wordt aan de andere kant een spatie
    const auto enc = [](const QString &s) { return QString::fromLatin1(QUrl::toPercentEncoding(s)); };
    QString query = QStringLiteral("username=") + enc(user) + QStringLiteral("&password=") + enc(password) + QStringLiteral("&action=") + action;
    if (!key.isEmpty()) {
        query += QLatin1Char('&') + key + QLatin1Char('=') + enc(id);
    }
    url.setQuery(query, QUrl::StrictMode);
    return url;
}
}

Vod::Vod(const QString &dataDir, IptvModel *iptv, QObject *parent)
    : QAbstractListModel(parent)
    , m_dataDir(dataDir)
    , m_iptv(iptv)
{
    m_progress = QJsonDocument::fromJson(SecureStore::readFile(m_dataDir + QStringLiteral("/vod-progress.json"))).object();
    m_seen = QJsonDocument::fromJson(SecureStore::readFile(m_dataDir + QStringLiteral("/vod-seen.json"))).object();
    m_follow = QJsonDocument::fromJson(SecureStore::readFile(m_dataDir + QStringLiteral("/vod-follow.json"))).object();
    if (m_seen.isEmpty()) {
        // Van voor 4.29: alleen de laatst uitgekeken aflevering was bekend
        for (auto it = m_progress.begin(); it != m_progress.end(); ++it) {
            const QJsonObject p = it.value().toObject();
            if (p.value(QStringLiteral("finished")).toBool()) {
                m_seen.insert(it.key(), QJsonObject{{p.value(QStringLiteral("episode")).toString(), p.value(QStringLiteral("when"))}});
            }
        }
    }
    m_category = kAll;
    connect(&m_watcher, &QFutureWatcher<QList<Item>>::finished, this, [this] {
        if (m_parseRun == m_run) {
            m_fetched += m_watcher.result();
            fetchNext();
        }
    });
    const auto ids = [this] {
        QStringList list;
        for (const Account &a : accounts()) {
            list << a.id + a.password;
        }
        return list;
    };
    m_accountIds = ids();
    // Andere bronnen: opnieuw beginnen
    connect(m_iptv, &IptvModel::sourcesChanged, this, [this, ids] {
        if (ids() == m_accountIds) {
            return;   // bijvoorbeeld alleen een gidsadres erbij
        }
        m_accountIds = ids();
        ++m_run;
        m_libraries.clear();
        m_fetchQueue.clear();
        QFile::remove(cacheFile(QStringLiteral("movie")));
        QFile::remove(cacheFile(QStringLiteral("show")));
        setStatus({}, false);
        rebuildCategories();
        applyFilter();
        Q_EMIT availableChanged();
    });
}

Vod::~Vod()
{
    m_watcher.disconnect(this);
    m_watcher.waitForFinished();
}

QList<Vod::Account> Vod::accounts() const
{
    QList<Account> list;
    QSet<QString> seen;
    const QVariantList sources = m_iptv->sources();
    for (const QVariant &v : sources) {
        const QVariantMap source = v.toMap();
        const XtreamLogin login = xtreamLoginFor(source);
        if (!login.valid()) {
            continue;
        }
        const QString id = QString::fromLatin1(QCryptographicHash::hash((login.server + QLatin1Char('\n') + login.user).toUtf8(), QCryptographicHash::Sha256).toHex().left(12));
        if (!seen.contains(id)) {
            seen.insert(id);
            list.append({id, login.server, login.user, login.password, source.value(QStringLiteral("name")).toString()});
        }
    }
    return list;
}

bool Vod::available() const
{
    return !accounts().isEmpty();
}

void Vod::setStatus(const QString &status, bool busy)
{
    m_status = status;
    m_loading = busy;
    Q_EMIT statusChanged();
}

// ---------------------------------------------------------------- lijsten ophalen

void Vod::open(const QString &kind)
{
    const QString wanted = kind == QLatin1String("show") ? kind : QStringLiteral("movie");
    const bool other = wanted != m_kind;
    if (other) {
        m_kind = wanted;
        m_category = kAll;
        m_search.clear();
        m_genre.clear();
    }
    fetch(wanted);
    rebuildCategories();
    applyFilter();
    if (other) {
        Q_EMIT filterChanged();
    }
}

void Vod::reload()
{
    if (m_loading) {
        return;
    }
    m_libraries[m_kind].loadedAt = 0;
    QFile::remove(cacheFile(m_kind));
    fetch(m_kind);
}

void Vod::prepare()
{
    fetch(QStringLiteral("movie"));
    fetch(QStringLiteral("show"));
}

void Vod::fetch(const QString &kind)
{
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (m_libraries.value(kind).loadedAt == 0) {
        loadCache(kind);
    }
    if (now - m_libraries.value(kind).loadedAt < kFresh || !available()) {
        return;
    }
    if (m_loading) {
        if (m_fetchKind != kind && !m_fetchQueue.contains(kind)) {
            m_fetchQueue << kind;
        }
        return;
    }
    m_fetchKind = kind;
    m_fetchAccounts = accounts();
    m_fetched.clear();
    m_failed = 0;
    setStatus(kind == QLatin1String("show") ? tr("Series ophalen…") : tr("Films ophalen…"), true);
    fetchNext();
}

void Vod::fetchNext()
{
    if (!m_loading) {
        return;   // intussen zijn de bronnen gewijzigd
    }
    if (m_fetchAccounts.isEmpty()) {
        finishFetch();
        return;
    }
    const Account a = m_fetchAccounts.takeFirst();
    const QString kind = m_fetchKind;
    const bool show = kind == QLatin1String("show");
    const int run = m_run;
    QNetworkReply *categories = m_network.get(request(apiUrl(a.server, a.user, a.password, show ? QStringLiteral("get_series_categories") : QStringLiteral("get_vod_categories"))));
    connect(categories, &QNetworkReply::finished, this, [this, categories, a, kind, show, run] {
        categories->deleteLater();
        if (run != m_run) {
            return;
        }
        const QByteArray names = categories->readAll();
        QNetworkReply *list = m_network.get(request(apiUrl(a.server, a.user, a.password, show ? QStringLiteral("get_series") : QStringLiteral("get_vod_streams"))));
        connect(list, &QNetworkReply::finished, this, [this, list, names, a, kind, run] {
            list->deleteLater();
            if (run != m_run) {
                return;
            }
            const QByteArray data = list->readAll();
            // Geen films is geen fout: veel aanbieders geven dan [] of niets
            if (list->error() != QNetworkReply::NoError) {
                qWarning() << "Vod: list failed" << kind << list->error();
                ++m_failed;
                fetchNext();
                return;
            }
            // Grote aanbieders hebben tienduizenden titels: buiten het scherm om lezen
            m_parseRun = m_run;
            m_watcher.setFuture(QtConcurrent::run(&Vod::parseList, kind, a.id, names, data));
        });
    });
}

QList<Vod::Item> Vod::parseList(const QString &kind, const QString &account, const QByteArray &categories, const QByteArray &list)
{
    const bool show = kind == QLatin1String("show");
    QHash<QString, QString> names;
    const QJsonArray cats = QJsonDocument::fromJson(categories).array();
    for (const QJsonValue &v : cats) {
        const QJsonObject o = v.toObject();
        names.insert(o.value(QStringLiteral("category_id")).toVariant().toString(), o.value(QStringLiteral("category_name")).toString().trimmed());
    }
    QList<Item> items;
    QSet<QString> seen;
    QHash<QString, quint32> genres;   // steeds dezelfde teksten: één keer uitzoeken
    const auto genresIn = [&genres](const QString &s) {
        const auto it = genres.constFind(s);
        return it != genres.constEnd() ? *it : *genres.insert(s, genreBits(s));
    };
    const QJsonArray array = QJsonDocument::fromJson(list).array();
    items.reserve(array.size());
    for (const QJsonValue &v : array) {
        const QJsonObject o = v.toObject();
        Item item;
        item.account = account;
        item.id = o.value(show ? QStringLiteral("series_id") : QStringLiteral("stream_id")).toVariant().toString();
        const QString name = text(o, {"name", "title"});
        if (!safeId(item.id) || name.isEmpty() || seen.contains(item.id)) {
            continue;
        }
        seen.insert(item.id);
        item.title = splitYear(name, item.year);
        if (item.year == 0) {
            item.year = yearIn(text(o, {"year", "releaseDate", "release_date", "releasedate"}));
        }
        item.poster = picture(text(o, {"stream_icon", "cover"}));
        item.category = names.value(o.value(QStringLiteral("category_id")).toVariant().toString());
        if (item.category.isEmpty()) {
            item.category = otherGroup;
        }
        item.ext = show ? QString() : safeExt(text(o, {"container_extension"}));
        item.rating = qBound(0.0, o.value(QStringLiteral("rating")).toVariant().toDouble(), 10.0);
        item.added = o.value(show ? QStringLiteral("last_modified") : QStringLiteral("added")).toVariant().toLongLong();
        item.adult = o.value(QStringLiteral("is_adult")).toVariant().toInt() == 1 || adultPattern().match(item.category + QLatin1Char('\n') + item.title).hasMatch();
        // Bij films geven veel aanbieders geen genre: dan zegt de naam van de categorie het vaak
        item.genres = genresIn(text(o, {"genre", "genres"}));
        if (item.genres == 0) {
            item.genres = genresIn(item.category);
        }
        items.append(item);
    }
    return items;
}

void Vod::finishFetch()
{
    const QString kind = m_fetchKind;
    Library &library = m_libraries[kind];
    const bool ok = !m_fetched.isEmpty() || m_failed == 0;
    if (ok) {
        library.items = m_fetched;
        library.loadedAt = QDateTime::currentSecsSinceEpoch();
        if (m_failed == 0) {
            saveCache(kind);
        }
    }
    qInfo() << "Vod:" << kind << library.items.size() << "titles, without genre"
            << std::count_if(library.items.cbegin(), library.items.cend(), [](const Item &i) { return i.genres == 0; }) << "failed accounts" << m_failed;
    m_fetched.clear();
    setStatus(ok ? QString() : tr("Ophalen lukt nu niet. Probeer het straks opnieuw."), false);
    if (kind == m_kind) {
        rebuildCategories();
        applyFilter();
    }
    Q_EMIT loaded(kind);
    if (!m_fetchQueue.isEmpty()) {
        fetch(m_fetchQueue.takeFirst());
    }
}

QString Vod::cacheFile(const QString &kind) const
{
    return m_dataDir + QStringLiteral("/vod-") + kind + QStringLiteral(".bin");
}

void Vod::saveCache(const QString &kind) const
{
    const Library library = m_libraries.value(kind);
    QByteArray data;
    QDataStream out(&data, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_5);
    out << quint32(2) << library.loadedAt << quint32(library.items.size());
    for (const Item &i : library.items) {
        out << i.account << i.id << i.title << i.poster << i.category << i.ext << qint32(i.year) << i.rating << i.added << i.adult << i.genres;
    }
    SecureStore::writeFile(cacheFile(kind), qCompress(data, 3));
}

bool Vod::loadCache(const QString &kind)
{
    if (!QFile::exists(cacheFile(kind))) {
        return false;
    }
    const QByteArray data = qUncompress(SecureStore::readFile(cacheFile(kind)));
    QDataStream in(data);
    in.setVersion(QDataStream::Qt_6_5);
    quint32 version = 0, count = 0;
    Library library;
    in >> version >> library.loadedAt >> count;
    if (version != 2 || in.status() != QDataStream::Ok) {
        return false;
    }
    for (quint32 n = 0; n < count && in.status() == QDataStream::Ok; ++n) {
        Item i;
        qint32 year = 0;
        in >> i.account >> i.id >> i.title >> i.poster >> i.category >> i.ext >> year >> i.rating >> i.added >> i.adult >> i.genres;
        i.year = year;
        library.items.append(i);
    }
    if (in.status() != QDataStream::Ok) {
        return false;
    }
    m_libraries.insert(kind, library);
    qInfo() << "Vod: from cache" << kind << library.items.size();
    return true;
}

// ---------------------------------------------------------------- lijst tonen

int Vod::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_visible.size());
}

QHash<int, QByteArray> Vod::roleNames() const
{
    return {{ItemRole, "modelData"}};
}

QVariant Vod::data(const QModelIndex &index, int role) const
{
    return index.isValid() && role == ItemRole ? itemAt(index.row()) : QVariant();
}

QVariantMap Vod::toMap(const QString &kind, const Item &i) const
{
    QVariantMap map{{QStringLiteral("key"), itemKey(kind, i.account, i.id)}, {QStringLiteral("kind"), kind}, {QStringLiteral("account"), i.account},
            {QStringLiteral("id"), i.id}, {QStringLiteral("title"), i.title}, {QStringLiteral("poster"), i.poster}, {QStringLiteral("category"), i.category},
            {QStringLiteral("ext"), i.ext}, {QStringLiteral("year"), i.year > 0 ? QVariant(i.year) : QVariant()}, {QStringLiteral("rating"), i.rating},
            {QStringLiteral("adult"), i.adult}, {QStringLiteral("added"), double(i.added)}};
    if (i.genres != 0) {
        map.insert(QStringLiteral("genres"), genreText(i.genres));
    }
    return map;
}

QVariantMap Vod::itemAt(int row) const
{
    if (row < 0 || row >= m_visible.size()) {
        return {};
    }
    // Bij een andere soort of bron kan het scherm nog even naar de oude rijen vragen
    const QList<Item> items = m_libraries.value(m_kind).items;
    const int n = m_visible.at(row);
    return n < items.size() ? toMap(m_kind, items.at(n)) : QVariantMap();
}

void Vod::setCategory(const QString &category)
{
    m_category = category;
    m_search.clear();
    m_genre.clear();
    applyFilter();
    Q_EMIT filterChanged();
}

void Vod::setSearch(const QString &search)
{
    if (search != m_search) {
        m_search = search;
        m_genre.clear();   // zoeken gaat over alles
        applyFilter();
        Q_EMIT filterChanged();
    }
}

void Vod::setGenre(const QString &genre)
{
    if (genre != m_genre) {
        m_genre = genre;
        applyFilter();
        Q_EMIT filterChanged();
    }
}

void Vod::countGenres(const Item &item, QHash<int, int> &counts)
{
    if (item.genres == 0) {
        ++counts[-1];
    }
    for (int n = 0; n < kGenreCount; ++n) {
        if (item.genres & (quint32(1) << n)) {
            ++counts[n];
        }
    }
}

QVariantList Vod::genreList(const QHash<int, int> &counts)
{
    QVariantList list;
    QList<int> order = genreOrder();
    order << -1;
    for (int n : std::as_const(order)) {
        if (const int count = counts.value(n); count > 0) {
            list.append(QVariantMap{{QStringLiteral("key"), n < 0 ? kNoGenre : QString::fromLatin1(kGenres[n].name)},
                                    {QStringLiteral("label"), genreLabel(n)}, {QStringLiteral("count"), count}});
        }
    }
    // Weet de aanbieder van geen enkele titel het genre, dan valt er niets te kiezen
    return list.size() == 1 && counts.contains(-1) ? QVariantList() : list;
}

QVariantList Vod::allGenres() const
{
    QHash<int, int> counts;
    const QList<Item> items = m_libraries.value(m_kind).items;
    for (const Item &i : items) {
        if (!m_hideAdult || !i.adult) {
            countGenres(i, counts);
        }
    }
    return genreList(counts);
}

QStringList Vod::genreKeys(const QString &text)
{
    const quint32 bits = genreBits(text);
    QStringList keys;
    for (int n = 0; n < kGenreCount; ++n) {
        if (bits & (quint32(1) << n)) {
            keys << QString::fromLatin1(kGenres[n].name);
        }
    }
    return keys;
}

QList<int> Vod::genreRows(const QString &genre, const QString &search) const
{
    const QList<Item> items = m_libraries.value(m_kind).items;
    const QStringList words = folded(search).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    const quint32 wanted = genreBits(genre);
    QList<int> rows;
    for (int n = 0; n < items.size(); ++n) {
        const Item &i = items.at(n);
        if ((m_hideAdult && i.adult) || !hasGenre(i.genres, genre, wanted)) {
            continue;
        }
        if (!words.isEmpty()) {
            const QString hay = folded(i.title) + QLatin1Char(' ') + QString::number(i.year);
            if (!std::all_of(words.begin(), words.end(), [&hay](const QString &w) { return hay.contains(w); })) {
                continue;
            }
        }
        rows.append(n);
    }
    return rows;
}

QVariantList Vod::genreItems(const QString &genre, const QString &search) const
{
    const QList<Item> items = m_libraries.value(m_kind).items;
    const QList<int> rows = genreRows(genre, search);
    QVariantList result;
    result.reserve(rows.size());
    for (int n : rows) {
        result.append(toMap(m_kind, items.at(n)));
    }
    return result;
}

int Vod::genreCount(const QString &genre) const
{
    return int(genreRows(genre, {}).size());
}

void Vod::setSort(const QString &sort)
{
    if (sort != m_sort) {
        m_sort = sort;
        applyFilter();
        Q_EMIT filterChanged();
    }
}

void Vod::setHideAdult(bool hide)
{
    if (hide != m_hideAdult) {
        m_hideAdult = hide;
        rebuildCategories();
        applyFilter();
        Q_EMIT filterChanged();
        changed();
    }
}

void Vod::rebuildCategories()
{
    QStringList list{kAll};
    QSet<QString> seen;
    bool started = false, followed = false;
    const QList<Item> items = m_libraries.value(m_kind).items;
    for (const Item &i : items) {
        if (m_hideAdult && i.adult) {
            continue;
        }
        started = started || !going(itemKey(m_kind, i.account, i.id)).isEmpty();
        followed = followed || (!m_follow.isEmpty() && m_follow.contains(itemKey(m_kind, i.account, i.id)));
        if (!seen.contains(i.category)) {
            seen.insert(i.category);
            list << i.category;
        }
    }
    if (followed) {
        list.insert(1, kFollowed);
    }
    if (started) {
        list.insert(1, kContinue);
    }
    if (list != m_categories) {
        m_categories = list;
        Q_EMIT categoriesChanged();
    }
    if (!m_categories.contains(m_category)) {
        m_category = kAll;
        Q_EMIT filterChanged();
    }
}

void Vod::applyFilter()
{
    const QList<Item> items = m_libraries.value(m_kind).items;
    const QStringList words = folded(m_search).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    const bool resuming = words.isEmpty() && m_category == kContinue;
    QList<int> visible;
    QHash<int, qint64> watched;
    const quint32 wanted = genreBits(m_genre);
    m_genreCounts.clear();
    for (int n = 0; n < items.size(); ++n) {
        const Item &i = items.at(n);
        if (m_hideAdult && i.adult) {
            continue;
        }
        if (!words.isEmpty()) {
            // Zoeken gaat over alle categorieën
            const QString hay = folded(i.title) + QLatin1Char(' ') + QString::number(i.year);
            if (!std::all_of(words.begin(), words.end(), [&hay](const QString &w) { return hay.contains(w); })) {
                continue;
            }
        } else if (resuming) {
            const QJsonObject p = going(itemKey(m_kind, i.account, i.id));
            if (p.isEmpty()) {
                continue;
            }
            watched.insert(n, qint64(p.value(QStringLiteral("when")).toDouble()));
        } else if (m_category == kFollowed) {
            if (!m_follow.contains(itemKey(m_kind, i.account, i.id))) {
                continue;
            }
        } else if (m_category != kAll && i.category != m_category) {
            continue;
        }
        countGenres(i, m_genreCounts);
        if (hasGenre(i.genres, m_genre, wanted)) {
            visible.append(n);
        }
    }
    if (resuming) {
        std::stable_sort(visible.begin(), visible.end(), [&watched](int a, int b) { return watched.value(a) > watched.value(b); });
    } else if (m_sort == QLatin1String("title")) {
        std::stable_sort(visible.begin(), visible.end(), [&items](int a, int b) { return items.at(a).title.compare(items.at(b).title, Qt::CaseInsensitive) < 0; });
    } else if (m_sort == QLatin1String("year")) {
        std::stable_sort(visible.begin(), visible.end(), [&items](int a, int b) { return items.at(a).year > items.at(b).year; });
    } else if (m_sort == QLatin1String("rating")) {
        std::stable_sort(visible.begin(), visible.end(), [&items](int a, int b) { return items.at(a).rating > items.at(b).rating; });
    } else if (m_sort == QLatin1String("genre")) {
        // Op het eerste genre van het alfabet, binnen een genre het nieuwste eerst; onbekend achteraan
        const QList<int> order = genreOrder();
        const auto rank = [&order](quint32 bits) {
            const auto it = std::find_if(order.begin(), order.end(), [bits](int n) { return bits & (quint32(1) << n); });
            return int(it - order.begin());
        };
        QHash<quint32, int> ranks;
        for (int n : std::as_const(visible)) {
            if (const quint32 bits = items.at(n).genres; !ranks.contains(bits)) {
                ranks.insert(bits, rank(bits));
            }
        }
        std::stable_sort(visible.begin(), visible.end(), [&items, &ranks](int a, int b) {
            const int ra = ranks.value(items.at(a).genres), rb = ranks.value(items.at(b).genres);
            return ra != rb ? ra < rb : items.at(a).added > items.at(b).added;
        });
    } else {
        std::stable_sort(visible.begin(), visible.end(), [&items](int a, int b) { return items.at(a).added > items.at(b).added; });
    }
    beginResetModel();
    m_visible = visible;
    endResetModel();
    Q_EMIT countChanged();
}

QVariantList Vod::rowItems(const QString &category, int limit) const
{
    const QList<Item> items = m_libraries.value(m_kind).items;
    QList<std::pair<qint64, int>> found;   // sorteersleutel, rij
    for (int n = 0; n < items.size(); ++n) {
        const Item &i = items.at(n);
        if (m_hideAdult && i.adult) {
            continue;
        }
        if (category == kContinue) {
            const QJsonObject p = going(itemKey(m_kind, i.account, i.id));
            if (!p.isEmpty()) {
                found.append({qint64(p.value(QStringLiteral("when")).toDouble()), n});
            }
        } else if (category == kFollowed) {
            // Eerst de series waar iets bij is gekomen
            if (const QJsonObject f = m_follow.value(itemKey(m_kind, i.account, i.id)).toObject(); !f.isEmpty()) {
                found.append({i.added + (f.value(QStringLiteral("fresh")).toArray().isEmpty() ? 0 : qint64(1) << 40), n});
            }
        } else if (category == kAll || i.category == category) {
            found.append({i.added, n});
        }
    }
    const auto end = found.begin() + std::min<qsizetype>(std::max(0, limit), found.size());
    std::partial_sort(found.begin(), end, found.end(), [](const auto &a, const auto &b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
    QVariantList result;
    for (auto it = found.begin(); it != end; ++it) {
        result.append(toMap(m_kind, items.at(it->second)));
    }
    return result;
}

QVariantList Vod::newest(int limit) const
{
    // Een aanbieder voegt ook oude films toe: van de laatst toegevoegde titels gaan die van dit en vorig jaar voor
    const int recent = QDate::currentDate().year() - 1;
    const auto pick = [this, limit, recent](const QString &kind) {
        const QList<Item> items = m_libraries.value(kind).items;
        QList<int> rows;
        for (int n = 0; n < items.size(); ++n) {
            if (!items.at(n).adult) {
                rows.append(n);
            }
        }
        const auto end = rows.begin() + std::min<qsizetype>(150, rows.size());
        std::partial_sort(rows.begin(), end, rows.end(), [&items](int a, int b) { return items.at(a).added != items.at(b).added ? items.at(a).added > items.at(b).added : a < b; });
        rows.erase(end, rows.end());
        std::stable_partition(rows.begin(), rows.end(), [&items, recent](int n) { return items.at(n).year >= recent; });
        QVariantList out;
        QSet<QString> seen;   // dezelfde film in 4K en HD telt één keer
        for (int n : std::as_const(rows)) {
            QVariantMap item = toMap(kind, items.at(n));
            const QString name = StreamSearch::plainTitle(items.at(n).title);
            if (out.size() < limit && !seen.contains(folded(name))) {
                seen.insert(folded(name));
                item.insert(QStringLiteral("name"), name);
                out.append(item);
            }
        }
        return out;
    };
    const QVariantList movies = pick(QStringLiteral("movie")), shows = pick(QStringLiteral("show"));
    QVariantList out;
    for (qsizetype n = 0; n < std::max(movies.size(), shows.size()) && out.size() < limit; ++n) {
        if (n < movies.size()) {
            out.append(movies.at(n));
        }
        if (n < shows.size() && out.size() < limit) {
            out.append(shows.at(n));
        }
    }
    return out;
}

QVariantList Vod::bestFor(const std::function<double(const QString &)> &taste, const QSet<QString> &liked,
                          const std::function<bool(const QVariantMap &)> &wanted, int limit) const
{
    struct Hit {
        QString kind;
        int row;
        double score;
        qint64 added;
    };
    QList<Hit> hits;
    QHash<quint32, double> tastes;   // er zijn maar weinig verschillende combinaties van genres
    for (const QString &kind : {QStringLiteral("movie"), QStringLiteral("show")}) {
        const QList<Item> items = m_libraries.value(kind).items;
        for (int n = 0; n < items.size(); ++n) {
            const Item &i = items.at(n);
            if (i.adult || i.genres == 0) {
                continue;
            }
            auto t = tastes.constFind(i.genres);
            if (t == tastes.constEnd()) {
                t = tastes.insert(i.genres, taste(genreKeyText(i.genres)));
            }
            if (*t > 0.2) {
                // Een 10 is meestal één stem: telt als een gemiddeld cijfer
                const double rating = i.rating > 9.3 ? 6 : i.rating;
                hits.append({kind, n, *t + rating / 20 + (liked.contains(i.category) ? 0.5 : 0), i.added});
            }
        }
    }
    std::sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) {
        return a.score != b.score ? a.score > b.score : a.added != b.added ? a.added > b.added : a.kind != b.kind ? a.kind < b.kind : a.row < b.row;
    });
    const auto watched = [this](const QString &key) {
        const QJsonObject title = m_seen.value(key).toObject();   // negatief = vinkje weggehaald
        return std::any_of(title.begin(), title.end(), [](const QJsonValue &v) { return v.toDouble() > 0; });
    };
    QVariantList result;
    QSet<QString> seen;   // dezelfde film in 4K en HD telt één keer
    for (const Hit &h : std::as_const(hits)) {
        if (result.size() >= limit) {
            break;
        }
        const QVariantMap item = toMap(h.kind, m_libraries.value(h.kind).items.at(h.row));
        const QString key = keyOf(item), name = h.kind + folded(StreamSearch::plainTitle(item.value(QStringLiteral("title")).toString()));
        if (seen.contains(name) || watched(key) || !going(key).isEmpty() || !wanted(item)) {
            continue;
        }
        seen.insert(name);
        result.append(item);
    }
    return result;
}

bool Vod::hasAccount(const QString &id) const
{
    const QList<Account> list = accounts();
    return std::any_of(list.begin(), list.end(), [&id](const Account &a) { return a.id == id; });
}

QVariantList Vod::searchAll(const QString &query, int limit) const
{
    const QStringList words = folded(query).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    QVariantList result;
    if (words.isEmpty()) {
        return result;
    }
    for (const QString &kind : {QStringLiteral("movie"), QStringLiteral("show")}) {
        const QList<Item> items = m_libraries.value(kind).items;
        int found = 0;
        for (const Item &i : items) {
            const QString hay = folded(i.title);
            if ((m_hideAdult && i.adult) || !std::all_of(words.begin(), words.end(), [&hay](const QString &w) { return hay.contains(w); })) {
                continue;
            }
            result.append(toMap(kind, i));
            if (++found >= limit) {
                break;
            }
        }
    }
    return result;
}

// ---------------------------------------------------------------- details en afspelen

void Vod::loadDetails(const QVariantMap &item)
{
    const QString key = keyOf(item);
    m_detailKey = key;
    details(item, [this, key](const QVariantMap &out) {
        if (key == m_detailKey) {   // anders is er al iets anders gekozen
            Q_EMIT detailsReady(out);
        }
    });
}

void Vod::details(const QVariantMap &item, const std::function<void(const QVariantMap &)> &done)
{
    const QString kind = item.value(QStringLiteral("kind")).toString();
    const bool show = kind == QLatin1String("show");
    const QList<Account> list = accounts();
    const auto account = std::find_if(list.begin(), list.end(), [&item](const Account &a) { return a.id == item.value(QStringLiteral("account")).toString(); });
    if (account == list.end()) {
        QVariantMap out = item;
        out.insert(QStringLiteral("failed"), true);
        QMetaObject::invokeMethod(this, [done, out] { done(out); }, Qt::QueuedConnection);
        return;
    }
    QNetworkReply *reply = m_network.get(request(apiUrl(account->server, account->user, account->password, show ? QStringLiteral("get_series_info") : QStringLiteral("get_vod_info"),
                                                        show ? QStringLiteral("series_id") : QStringLiteral("vod_id"), item.value(QStringLiteral("id")).toString())));
    connect(reply, &QNetworkReply::finished, this, [reply, item, kind, done] {
        reply->deleteLater();
        QVariantMap out = item;
        const QVariantMap found = parseDetails(kind, reply->readAll());
        for (auto it = found.begin(); it != found.end(); ++it) {
            out.insert(it.key(), it.value());
        }
        out.insert(QStringLiteral("failed"), reply->error() != QNetworkReply::NoError);
        qInfo() << "Vod: details" << kind << reply->error() << "episodes" << out.value(QStringLiteral("episodes")).toList().size();
        done(out);
    });
}

QVariantMap Vod::parseDetails(const QString &kind, const QByteArray &data)
{
    const QJsonObject root = QJsonDocument::fromJson(data).object();
    const QJsonObject info = root.value(QStringLiteral("info")).toObject();   // soms [] als er niets bekend is
    QVariantMap out;
    const auto put = [&out](const char *key, const QVariant &value) {
        if (!value.toString().isEmpty()) {
            out.insert(QLatin1String(key), value);
        }
    };
    put("overview", text(info, {"plot", "description"}));
    put("castText", text(info, {"cast", "actors"}));
    put("genres", text(info, {"genre"}));
    put("backdrop", picture(text(info, {"backdrop_path"})));
    put("poster", picture(text(info, {"cover_big", "movie_image", "cover"})));
    if (const int year = yearIn(text(info, {"releasedate", "releaseDate", "release_date"})); year > 0) {
        out.insert(QStringLiteral("year"), year);
    }
    if (const int seconds = info.value(QStringLiteral("duration_secs")).toVariant().toInt(); seconds > 0) {
        out.insert(QStringLiteral("runtime"), (seconds + 30) / 60);
    }
    if (kind != QLatin1String("show")) {
        const QString ext = text(root.value(QStringLiteral("movie_data")).toObject(), {"container_extension"});
        if (!ext.isEmpty()) {
            out.insert(QStringLiteral("ext"), safeExt(ext));
        }
        return out;
    }
    // Afleveringen: { "1": [..], "2": [..] } of een lijst van lijsten
    QList<QPair<int, QJsonObject>> found;
    const QJsonValue episodes = root.value(QStringLiteral("episodes"));
    const auto addSeason = [&found](int season, const QJsonArray &list) {
        for (const QJsonValue &v : list) {
            const QJsonObject e = v.toObject();
            const int own = e.value(QStringLiteral("season")).toVariant().toInt();
            found.append({own > 0 ? own : season, e});
        }
    };
    if (episodes.isObject()) {
        const QJsonObject seasons = episodes.toObject();
        for (auto it = seasons.begin(); it != seasons.end(); ++it) {
            addSeason(it.key().toInt(), it.value().toArray());
        }
    } else {
        int n = 0;
        const QJsonArray seasons = episodes.toArray();
        for (const QJsonValue &v : seasons) {
            addSeason(++n, v.toArray());
        }
    }
    std::stable_sort(found.begin(), found.end(), [](const auto &a, const auto &b) {
        const int ea = a.second.value(QStringLiteral("episode_num")).toVariant().toInt(), eb = b.second.value(QStringLiteral("episode_num")).toVariant().toInt();
        return a.first != b.first ? a.first < b.first : ea < eb;
    });
    QVariantList list;
    for (const auto &[season, e] : std::as_const(found)) {
        const QString id = e.value(QStringLiteral("id")).toVariant().toString();
        if (!safeId(id)) {
            continue;
        }
        const int number = e.value(QStringLiteral("episode_num")).toVariant().toInt();
        const QJsonObject about = e.value(QStringLiteral("info")).toObject();
        const int seconds = about.value(QStringLiteral("duration_secs")).toVariant().toInt();
        list.append(QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("season"), season}, {QStringLiteral("episode"), number},
                                {QStringLiteral("code"), QStringLiteral("S%1E%2").arg(season, 2, 10, QLatin1Char('0')).arg(number, 2, 10, QLatin1Char('0'))},
                                {QStringLiteral("title"), text(e, {"title"})}, {QStringLiteral("ext"), safeExt(text(e, {"container_extension"}))},
                                {QStringLiteral("overview"), text(about, {"plot"})}, {QStringLiteral("still"), picture(text(about, {"movie_image"}))},
                                {QStringLiteral("runtime"), (seconds + 30) / 60}});
    }
    out.insert(QStringLiteral("episodes"), list);
    return out;
}

QString Vod::streamUrl(const QVariantMap &item, const QVariantMap &episode) const
{
    const bool show = item.value(QStringLiteral("kind")).toString() == QLatin1String("show");
    const QVariantMap &from = show ? episode : item;
    const QString id = from.value(QStringLiteral("id")).toString();
    if (!safeId(id)) {
        return {};
    }
    const QList<Account> list = accounts();
    for (const Account &a : list) {
        if (a.id == item.value(QStringLiteral("account")).toString()) {
            const auto enc = [](const QString &s) { return QString::fromLatin1(QUrl::toPercentEncoding(s)); };
            return a.server + (show ? QStringLiteral("/series/") : QStringLiteral("/movie/")) + enc(a.user) + QLatin1Char('/') + enc(a.password)
                   + QLatin1Char('/') + id + QLatin1Char('.') + safeExt(from.value(QStringLiteral("ext")).toString());
        }
    }
    return {};
}

// ---------------------------------------------------------------- verder kijken

QJsonObject Vod::going(const QString &key) const
{
    const QJsonObject p = m_progress.value(key).toObject();
    return p.value(QStringLiteral("gone")).toBool() ? QJsonObject() : p;
}

void Vod::savePosition(const QVariantMap &item, const QVariantMap &episode, double seconds, double duration)
{
    const QString key = keyOf(item);
    if (key.isEmpty() || Playback::isPrivate()) {
        return;
    }
    const bool finished = duration > 0 && seconds > duration - qMax(duration * 0.04, qMin(60.0, duration * 0.1));
    const QString id = episode.value(QStringLiteral("id")).toString();
    if (finished && !isSeen(item, id)) {
        setSeen(item, {id}, true);
    }
    if (episode.isEmpty() && finished) {
        forget(item);   // film uit
        return;
    }
    const bool added = going(key).isEmpty();
    QJsonObject p{{QStringLiteral("position"), finished ? 0 : seconds}, {QStringLiteral("duration"), duration}, {QStringLiteral("episode"), id},
                  {QStringLiteral("finished"), finished}, {QStringLiteral("code"), episode.value(QStringLiteral("code")).toString()},
                  {QStringLiteral("when"), double(QDateTime::currentSecsSinceEpoch())}, {QStringLiteral("item"), snapshot(item)}};
    // Wat hierna komt: het startscherm toont dan de volgende aflevering, en niets meer als de serie uit is
    const QVariantList episodes = item.value(QStringLiteral("episodes")).toList();
    for (qsizetype n = 0; finished && n + 1 < episodes.size(); ++n) {
        if (episodes.at(n).toMap().value(QStringLiteral("id")).toString() == id) {
            p.insert(QStringLiteral("next"), episodes.at(n + 1).toMap().value(QStringLiteral("code")).toString());
        }
    }
    m_progress.insert(key, p);
    if (m_progress.size() > kMaxProgress) {
        QString oldest;
        double when = 1e18;
        for (auto it = m_progress.begin(); it != m_progress.end(); ++it) {
            if (const double w = it.value().toObject().value(QStringLiteral("when")).toDouble(); w < when) {
                when = w;
                oldest = it.key();
            }
        }
        m_progress.remove(oldest);
    }
    saveProgress();
    if (added) {
        rebuildCategories();   // de eerste titel: nu bestaat "Verder kijken"
    }
}

QVariantMap Vod::progressFor(const QVariantMap &item) const
{
    QJsonObject p = going(keyOf(item));
    p.remove(QStringLiteral("item"));
    return p.toVariantMap();
}

void Vod::dropProgress(const QString &key)
{
    // Niet weggooien maar afvinken: anders zet een andere pc hem weer terug
    m_progress.insert(key, QJsonObject{{QStringLiteral("gone"), true}, {QStringLiteral("when"), double(QDateTime::currentSecsSinceEpoch())}});
    saveProgress();
}

void Vod::forget(const QVariantMap &item)
{
    const QString key = keyOf(item);
    if (going(key).isEmpty()) {
        return;
    }
    dropProgress(key);
    const bool listed = m_category == kContinue;
    rebuildCategories();       // was het de laatste, dan verdwijnt "Verder kijken"
    if (listed) {
        applyFilter();
    }
}

// Titel bij een sleutel "soort/abonnement/nummer": wat we bewaarden, aangevuld uit de lijst als die geladen is
QVariantMap Vod::known(const QString &key, const QJsonObject &snapshot) const
{
    const QStringList parts = key.split(QLatin1Char('/'));
    if (parts.size() != 3) {
        return {};
    }
    QVariantMap item = snapshot.toVariantMap();
    if (item.value(QStringLiteral("title")).toString().isEmpty() || item.value(QStringLiteral("poster")).toString().isEmpty()) {
        const auto library = m_libraries.constFind(parts.at(0));
        if (library != m_libraries.constEnd()) {
            for (const Item &i : library->items) {
                if (i.id == parts.at(2) && i.account == parts.at(1)) {
                    QVariantMap full = toMap(parts.at(0), i);
                    if (item.contains(QStringLiteral("backdrop"))) {
                        full.insert(QStringLiteral("backdrop"), item.value(QStringLiteral("backdrop")));
                    }
                    return full;
                }
            }
        }
    }
    if (item.value(QStringLiteral("title")).toString().isEmpty()) {
        return {};
    }
    item.insert(QStringLiteral("key"), key);
    item.insert(QStringLiteral("kind"), parts.at(0));
    item.insert(QStringLiteral("account"), parts.at(1));
    item.insert(QStringLiteral("id"), parts.at(2));
    return item;
}

QVariantList Vod::resumeItems(int limit) const
{
    QSet<QString> mine;   // van een opgezegd abonnement valt niets meer af te spelen
    const QList<Account> list = accounts();
    for (const Account &a : list) {
        mine.insert(a.id);
    }
    QList<std::pair<double, QVariantMap>> found;
    const auto add = [&](const QString &key, const QJsonObject &from, double when, QVariantMap extra) {
        const QVariantMap item = known(key, from.value(QStringLiteral("item")).toObject());
        if (item.isEmpty() || !mine.contains(item.value(QStringLiteral("account")).toString()) || (m_hideAdult && item.value(QStringLiteral("adult")).toBool())) {
            return;
        }
        extra.insert(QStringLiteral("item"), item);
        extra.insert(QStringLiteral("when"), when);
        found.append({when, extra});
    };
    for (auto it = m_follow.begin(); it != m_follow.end(); ++it) {
        const QJsonObject f = it.value().toObject();
        const QJsonArray fresh = f.value(QStringLiteral("fresh")).toArray();
        if (!fresh.isEmpty()) {
            add(it.key(), f, f.value(QStringLiteral("freshAt")).toDouble(), {{QStringLiteral("fresh"), fresh.first().toString()}, {QStringLiteral("freshCount"), int(fresh.size())}});
        }
    }
    for (auto it = m_progress.begin(); it != m_progress.end(); ++it) {
        const QJsonObject p = going(it.key());
        const bool finished = p.value(QStringLiteral("finished")).toBool();
        const QString next = p.value(QStringLiteral("next")).toString();
        if (p.isEmpty() || (finished ? next.isEmpty() : p.value(QStringLiteral("position")).toDouble() < 60)
            || !m_follow.value(it.key()).toObject().value(QStringLiteral("fresh")).toArray().isEmpty()) {
            continue;   // net begonnen, helemaal uit, of hierboven al genoemd
        }
        add(it.key(), p, p.value(QStringLiteral("when")).toDouble(),
            {{QStringLiteral("position"), p.value(QStringLiteral("position")).toDouble()}, {QStringLiteral("duration"), p.value(QStringLiteral("duration")).toDouble()},
             {QStringLiteral("code"), p.value(QStringLiteral("code")).toString()}, {QStringLiteral("next"), finished ? next : QString()}});
    }
    std::sort(found.begin(), found.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    QVariantList out;
    for (qsizetype n = 0; n < found.size() && n < limit; ++n) {
        out.append(found.at(n).second);
    }
    return out;
}

void Vod::changed()
{
    ++m_watchRevision;
    Q_EMIT watchChanged();
}

void Vod::saveProgress()
{
    SecureStore::writeFile(m_dataDir + QStringLiteral("/vod-progress.json"), QJsonDocument(m_progress).toJson(QJsonDocument::Compact));
    changed();
}

// ---------------------------------------------------------------- gezien

bool Vod::isSeen(const QVariantMap &item, const QString &episode) const
{
    const auto title = m_seen.constFind(keyOf(item));
    return title != m_seen.constEnd() && title->toObject().value(episode).toDouble() > 0;
}

void Vod::setSeen(const QVariantMap &item, const QStringList &episodes, bool seen)
{
    const QString key = keyOf(item);
    if (key.isEmpty()) {
        return;
    }
    QJsonObject title = m_seen.value(key).toObject();
    const double now = double(QDateTime::currentSecsSinceEpoch());
    for (const QString &id : episodes.isEmpty() ? QStringList{QString()} : episodes) {
        title.insert(id, seen ? now : -now);
    }
    m_seen.insert(key, title);
    saveSeen();
}

void Vod::saveSeen()
{
    SecureStore::writeFile(m_dataDir + QStringLiteral("/vod-seen.json"), QJsonDocument(m_seen).toJson(QJsonDocument::Compact));
    changed();
}

// ---------------------------------------------------------------- series volgen

bool Vod::follows(const QVariantMap &item) const
{
    return m_follow.contains(keyOf(item));
}

bool Vod::toggleFollow(const QVariantMap &item)
{
    const QString key = keyOf(item);
    if (key.isEmpty() || follows(item)) {
        m_follow.remove(key);
        saveFollow();
        return false;
    }
    QJsonArray ids;
    const QVariantList episodes = item.value(QStringLiteral("episodes")).toList();
    for (const QVariant &e : episodes) {
        ids.append(e.toMap().value(QStringLiteral("id")).toString());
    }
    m_follow.insert(key, QJsonObject{{QStringLiteral("item"), snapshot(item)}, {QStringLiteral("known"), ids},
                                     {QStringLiteral("checked"), ids.isEmpty() ? 0.0 : double(QDateTime::currentSecsSinceEpoch())}});
    saveFollow();
    return true;
}

QStringList Vod::freshCodes(const QVariantMap &item) const
{
    return m_follow.value(keyOf(item)).toObject().value(QStringLiteral("fresh")).toVariant().toStringList();
}

void Vod::clearFresh(const QVariantMap &item)
{
    QJsonObject f = m_follow.value(keyOf(item)).toObject();
    const QVariantList episodes = item.value(QStringLiteral("episodes")).toList();
    if (f.isEmpty() || episodes.isEmpty()) {
        return;
    }
    // Wat je nu voor je ziet, is geen nieuws meer
    QJsonArray ids;
    for (const QVariant &e : episodes) {
        ids.append(e.toMap().value(QStringLiteral("id")).toString());
    }
    f.insert(QStringLiteral("known"), ids);
    f.insert(QStringLiteral("checked"), double(QDateTime::currentSecsSinceEpoch()));
    f.remove(QStringLiteral("fresh"));
    m_follow.insert(keyOf(item), f);
    saveFollow();
}

void Vod::dismissFresh(const QVariantMap &item)
{
    QJsonObject f = m_follow.value(keyOf(item)).toObject();
    f.remove(QStringLiteral("fresh"));
    m_follow.insert(keyOf(item), f);
    saveFollow();
}

void Vod::saveFollow()
{
    SecureStore::writeFile(m_dataDir + QStringLiteral("/vod-follow.json"), QJsonDocument(m_follow).toJson(QJsonDocument::Compact));
    const bool listed = m_category == kFollowed;
    rebuildCategories();
    if (listed) {
        applyFilter();
    }
    changed();
}

void Vod::checkFollowed(bool now)
{
    if (!m_checkQueue.isEmpty()) {
        return;   // loopt al
    }
    const double before = double(QDateTime::currentSecsSinceEpoch() - (now ? -1 : kFollowEvery));
    for (auto it = m_follow.begin(); it != m_follow.end(); ++it) {
        if (it.value().toObject().value(QStringLiteral("checked")).toDouble() < before) {
            m_checkQueue << it.key();
        }
    }
    if (!m_checkQueue.isEmpty()) {
        checkNext();
    }
}

// Eén serie tegelijk, met een seconde ertussen: niet drammen bij de aanbieder
void Vod::checkNext()
{
    if (m_checkQueue.isEmpty()) {
        return;
    }
    const QString key = m_checkQueue.first();
    const QStringList parts = key.split(QLatin1Char('/'));
    const auto done = [this] {
        if (!m_checkQueue.isEmpty()) {
            m_checkQueue.removeFirst();
        }
        QTimer::singleShot(1000, this, &Vod::checkNext);
    };
    const QList<Account> list = accounts();
    const auto account = std::find_if(list.begin(), list.end(), [&parts](const Account &a) { return a.id == parts.value(1); });
    if (parts.size() != 3 || account == list.end()) {
        done();
        return;
    }
    QNetworkReply *reply = m_network.get(request(apiUrl(account->server, account->user, account->password, QStringLiteral("get_series_info"), QStringLiteral("series_id"), parts.at(2))));
    connect(reply, &QNetworkReply::finished, this, [this, reply, key, done] {
        reply->deleteLater();
        done();
        const QVariantList episodes = parseDetails(QStringLiteral("show"), reply->readAll()).value(QStringLiteral("episodes")).toList();
        if (!m_follow.contains(key) || reply->error() != QNetworkReply::NoError || episodes.isEmpty()) {
            return;   // straks opnieuw
        }
        QJsonObject f = m_follow.value(key).toObject();
        const QStringList before = f.value(QStringLiteral("known")).toVariant().toStringList();
        const QSet<QString> old(before.begin(), before.end());
        QStringList codes;
        QJsonArray ids;
        for (const QVariant &v : episodes) {
            const QVariantMap e = v.toMap();
            const QString id = e.value(QStringLiteral("id")).toString();
            ids.append(id);
            if (!old.isEmpty() && !old.contains(id)) {
                codes << e.value(QStringLiteral("code")).toString();
            }
        }
        const double now = double(QDateTime::currentSecsSinceEpoch());
        f.insert(QStringLiteral("known"), ids);
        f.insert(QStringLiteral("checked"), now);
        if (!codes.isEmpty()) {
            QJsonArray fresh = f.value(QStringLiteral("fresh")).toArray();
            for (const QString &code : std::as_const(codes)) {
                fresh.append(code);
            }
            f.insert(QStringLiteral("fresh"), fresh);
            f.insert(QStringLiteral("freshAt"), now);
        }
        m_follow.insert(key, f);
        saveFollow();
        qInfo() << "Vod: followed series checked, new episodes" << codes.size();
        if (!codes.isEmpty()) {
            Q_EMIT newEpisodes(known(key, f.value(QStringLiteral("item")).toObject()), codes);
        }
    });
}

// ---------------------------------------------------------------- verder op een andere pc

QJsonObject Vod::exportState() const
{
    QJsonObject progress = m_progress;
    for (auto it = progress.begin(); it != progress.end(); ++it) {
        QJsonObject p = it.value().toObject();
        QJsonObject item = p.value(QStringLiteral("item")).toObject();
        if (item.value(QStringLiteral("adult")).toBool()) {
            it.value() = QJsonObject();   // titels voor volwassenen blijven op deze pc
        } else if (!item.isEmpty()) {
            // Plaatjes staan vaak op de server van de aanbieder: dat adres hoort niet in een gedeelde map
            item.remove(QStringLiteral("poster"));
            item.remove(QStringLiteral("backdrop"));
            p.insert(QStringLiteral("item"), item);
            it.value() = p;
        }
    }
    for (auto it = progress.begin(); it != progress.end();) {
        it = it.value().toObject().isEmpty() ? progress.erase(it) : std::next(it);
    }
    return {{QStringLiteral("progress"), progress}, {QStringLiteral("seen"), m_seen}};
}

void Vod::mergeState(const QJsonObject &state)
{
    static const QRegularExpression valid(QStringLiteral("^(movie|show)/[0-9a-f]{12}/[A-Za-z0-9_-]{1,40}$"));
    // Loopt een klok een eind voor, dan mag die niet eeuwig winnen
    const double limit = double(QDateTime::currentSecsSinceEpoch() + 600);
    bool moved = false, ticked = false;
    const QJsonObject progress = state.value(QStringLiteral("progress")).toObject();
    for (auto it = progress.begin(); it != progress.end(); ++it) {
        QJsonObject theirs = it.value().toObject();
        const QJsonObject ours = m_progress.value(it.key()).toObject();
        const double when = theirs.value(QStringLiteral("when")).toDouble();
        if (!valid.match(it.key()).hasMatch() || when <= ours.value(QStringLiteral("when")).toDouble() || when > limit) {
            continue;
        }
        QJsonObject item = theirs.value(QStringLiteral("item")).toObject();
        const QJsonObject mine = ours.value(QStringLiteral("item")).toObject();
        for (const QString &name : {QStringLiteral("poster"), QStringLiteral("backdrop")}) {
            item.remove(name);
            if (mine.contains(name)) {
                item.insert(name, mine.value(name));
            }
        }
        theirs.insert(QStringLiteral("item"), item);
        m_progress.insert(it.key(), theirs);
        moved = true;
    }
    const QJsonObject seen = state.value(QStringLiteral("seen")).toObject();
    for (auto it = seen.begin(); it != seen.end(); ++it) {
        if (!valid.match(it.key()).hasMatch()) {
            continue;
        }
        QJsonObject title = m_seen.value(it.key()).toObject();
        const QJsonObject theirs = it.value().toObject();
        bool here = false;
        for (auto e = theirs.begin(); e != theirs.end(); ++e) {
            const double when = std::abs(e.value().toDouble());
            if (when > std::abs(title.value(e.key()).toDouble()) && when <= limit) {
                title.insert(e.key(), e.value());
                here = true;
            }
        }
        if (here) {
            m_seen.insert(it.key(), title);
            ticked = true;
        }
    }
    if (ticked) {
        saveSeen();
    }
    if (moved) {
        saveProgress();
        rebuildCategories();
        if (m_category == kContinue) {
            applyFilter();
        }
    }
}

bool Vod::selfTest()
{
    const QList<Item> movies = parseList(QStringLiteral("movie"), QStringLiteral("a"), R"([{"category_id":"7","category_name":"Actie"}])",
                                         R"J([{"stream_id":12,"name":"NL | De Film (2019)","category_id":7,"container_extension":"mkv","rating":"7.5","added":"100","stream_icon":"file:///c:/x.png"},)J"
                                         R"({"stream_id":"13","name":"2012","category_id":"9","container_extension":"../x"},{"stream_id":"../1","name":"Fout"},{"stream_id":14,"name":"XXX iets"}])");
    const bool okMovies = movies.size() == 3 && movies.at(0).title == QLatin1String("NL | De Film") && movies.at(0).year == 2019 && movies.at(0).category == QLatin1String("Actie")
                          && movies.at(0).ext == QLatin1String("mkv") && movies.at(0).poster.isEmpty() && qFuzzyCompare(movies.at(0).rating, 7.5)
                          && movies.at(1).title == QLatin1String("2012") && movies.at(1).ext == QLatin1String("mp4") && movies.at(2).adult && !movies.at(0).adult;
    const QVariantMap show = parseDetails(QStringLiteral("show"), R"({"info":{"plot":"Tekst","backdrop_path":["https://x/b.jpg"],"releaseDate":"2021-02-03"},"episodes":{"2":[{"id":"9","episode_num":1,"title":"C"}],)"
                                                                  R"("1":[{"id":8,"episode_num":"2","title":"B","container_extension":"mkv"},{"id":"7","episode_num":1,"title":"A","info":[]}]}})");
    const QVariantList eps = show.value(QStringLiteral("episodes")).toList();
    const bool okShow = eps.size() == 3 && eps.at(0).toMap().value(QStringLiteral("code")) == QLatin1String("S01E01") && eps.at(1).toMap().value(QStringLiteral("ext")) == QLatin1String("mkv")
                        && eps.at(2).toMap().value(QStringLiteral("code")) == QLatin1String("S02E01") && show.value(QStringLiteral("backdrop")) == QLatin1String("https://x/b.jpg")
                        && show.value(QStringLiteral("year")).toInt() == 2021;
    const bool okEmpty = parseList(QStringLiteral("show"), QStringLiteral("a"), "", "").isEmpty() && parseDetails(QStringLiteral("movie"), R"({"info":[],"movie_data":{"container_extension":"avi"}})").value(QStringLiteral("ext")) == QLatin1String("avi");
    // Genre uit de lijst, anders uit de categorie; in elke taal hetzelfde genre, en geen halve woorden
    const QList<Item> genres = parseList(QStringLiteral("show"), QStringLiteral("a"), R"([{"category_id":"1","category_name":"NL | KOMÖDIE 2024"},{"category_id":"2","category_name":"Star Wars"}])",
                                         R"([{"series_id":1,"name":"A","category_id":"1","genre":"Sci-Fi & Fantasy, Action"},{"series_id":2,"name":"B","category_id":"1"},{"series_id":3,"name":"C","category_id":"2","genre":null}])");
    const bool okGenres = genres.size() == 3 && genres.at(0).genres == genreBits(QStringLiteral("Actie / Fantasy / Sciencefiction")) && genres.at(1).genres == genreBits(QStringLiteral("Komedie"))
                          && genres.at(2).genres == 0 && genreKeys(QStringLiteral("Action & Adventure")) == QStringList({QStringLiteral("Actie"), QStringLiteral("Avontuur")})
                          && std::all_of(std::begin(kGenres), std::end(kGenres), [](const Genre &g) { return genreKeys(QString::fromLatin1(g.name)) == QStringList(QString::fromLatin1(g.name)); });
    qInfo() << "Vod parse" << okMovies << okShow << okEmpty << okGenres;
    return okMovies && okShow && okEmpty && okGenres;
}
