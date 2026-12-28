// SPDX-License-Identifier: GPL-2.0-or-later
#include "vod.h"

#include "iptvshared.h"

using namespace iptvshared;

namespace {
const QString kAll = QStringLiteral("Alles");
const QString kContinue = QStringLiteral("Verder kijken");
constexpr qint64 kFresh = 12 * 3600;
constexpr int kMaxProgress = 200;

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
    qInfo() << "Vod:" << kind << library.items.size() << "titles, failed accounts" << m_failed;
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
    out << quint32(1) << library.loadedAt << quint32(library.items.size());
    for (const Item &i : library.items) {
        out << i.account << i.id << i.title << i.poster << i.category << i.ext << qint32(i.year) << i.rating << i.added << i.adult;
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
    if (version != 1 || in.status() != QDataStream::Ok) {
        return false;
    }
    for (quint32 n = 0; n < count && in.status() == QDataStream::Ok; ++n) {
        Item i;
        qint32 year = 0;
        in >> i.account >> i.id >> i.title >> i.poster >> i.category >> i.ext >> year >> i.rating >> i.added >> i.adult;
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
    return {{QStringLiteral("key"), itemKey(kind, i.account, i.id)}, {QStringLiteral("kind"), kind}, {QStringLiteral("account"), i.account},
            {QStringLiteral("id"), i.id}, {QStringLiteral("title"), i.title}, {QStringLiteral("poster"), i.poster}, {QStringLiteral("category"), i.category},
            {QStringLiteral("ext"), i.ext}, {QStringLiteral("year"), i.year > 0 ? QVariant(i.year) : QVariant()}, {QStringLiteral("rating"), i.rating},
            {QStringLiteral("adult"), i.adult}};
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
    applyFilter();
    Q_EMIT filterChanged();
}

void Vod::setSearch(const QString &search)
{
    if (search != m_search) {
        m_search = search;
        applyFilter();
        Q_EMIT filterChanged();
    }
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
    }
}

void Vod::rebuildCategories()
{
    QStringList list{kAll};
    QSet<QString> seen;
    bool started = false;
    const QList<Item> items = m_libraries.value(m_kind).items;
    for (const Item &i : items) {
        if (m_hideAdult && i.adult) {
            continue;
        }
        started = started || m_progress.contains(itemKey(m_kind, i.account, i.id));
        if (!seen.contains(i.category)) {
            seen.insert(i.category);
            list << i.category;
        }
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
    const bool going = words.isEmpty() && m_category == kContinue;
    QList<int> visible;
    QHash<int, qint64> watched;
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
        } else if (going) {
            const QJsonObject p = m_progress.value(itemKey(m_kind, i.account, i.id)).toObject();
            if (p.isEmpty()) {
                continue;
            }
            watched.insert(n, qint64(p.value(QStringLiteral("when")).toDouble()));
        } else if (m_category != kAll && i.category != m_category) {
            continue;
        }
        visible.append(n);
    }
    if (going) {
        std::stable_sort(visible.begin(), visible.end(), [&watched](int a, int b) { return watched.value(a) > watched.value(b); });
    } else if (m_sort == QLatin1String("title")) {
        std::stable_sort(visible.begin(), visible.end(), [&items](int a, int b) { return items.at(a).title.compare(items.at(b).title, Qt::CaseInsensitive) < 0; });
    } else if (m_sort == QLatin1String("year")) {
        std::stable_sort(visible.begin(), visible.end(), [&items](int a, int b) { return items.at(a).year > items.at(b).year; });
    } else if (m_sort == QLatin1String("rating")) {
        std::stable_sort(visible.begin(), visible.end(), [&items](int a, int b) { return items.at(a).rating > items.at(b).rating; });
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
            const QJsonObject p = m_progress.value(itemKey(m_kind, i.account, i.id)).toObject();
            if (!p.isEmpty()) {
                found.append({qint64(p.value(QStringLiteral("when")).toDouble()), n});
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
    const QString key = item.value(QStringLiteral("key")).toString();
    const QString kind = item.value(QStringLiteral("kind")).toString();
    const bool show = kind == QLatin1String("show");
    m_detailKey = key;
    const QList<Account> list = accounts();
    const auto account = std::find_if(list.begin(), list.end(), [&item](const Account &a) { return a.id == item.value(QStringLiteral("account")).toString(); });
    if (account == list.end()) {
        QVariantMap out = item;
        out.insert(QStringLiteral("failed"), true);
        QMetaObject::invokeMethod(this, [this, out] { Q_EMIT detailsReady(out); }, Qt::QueuedConnection);
        return;
    }
    QNetworkReply *reply = m_network.get(request(apiUrl(account->server, account->user, account->password, show ? QStringLiteral("get_series_info") : QStringLiteral("get_vod_info"),
                                                        show ? QStringLiteral("series_id") : QStringLiteral("vod_id"), item.value(QStringLiteral("id")).toString())));
    connect(reply, &QNetworkReply::finished, this, [this, reply, item, kind, key] {
        reply->deleteLater();
        if (key != m_detailKey) {
            return;   // er is al iets anders gekozen
        }
        QVariantMap out = item;
        const QVariantMap found = parseDetails(kind, reply->readAll());
        for (auto it = found.begin(); it != found.end(); ++it) {
            out.insert(it.key(), it.value());
        }
        out.insert(QStringLiteral("failed"), reply->error() != QNetworkReply::NoError);
        qInfo() << "Vod: details" << kind << reply->error() << "episodes" << out.value(QStringLiteral("episodes")).toList().size();
        Q_EMIT detailsReady(out);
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

void Vod::savePosition(const QVariantMap &item, const QVariantMap &episode, double seconds, double duration)
{
    const QString key = item.value(QStringLiteral("key")).toString();
    if (key.isEmpty()) {
        return;
    }
    const bool finished = duration > 0 && seconds > duration - qMax(duration * 0.04, qMin(60.0, duration * 0.1));
    if (episode.isEmpty() && finished) {
        forget(item);   // film uit
        return;
    }
    const bool added = !m_progress.contains(key);
    m_progress.insert(key, QJsonObject{{QStringLiteral("position"), finished ? 0 : seconds}, {QStringLiteral("duration"), duration},
                                       {QStringLiteral("episode"), episode.value(QStringLiteral("id")).toString()}, {QStringLiteral("finished"), finished},
                                       {QStringLiteral("code"), episode.value(QStringLiteral("code")).toString()},
                                       {QStringLiteral("when"), double(QDateTime::currentSecsSinceEpoch())}});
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
    return m_progress.value(item.value(QStringLiteral("key")).toString()).toObject().toVariantMap();
}

void Vod::forget(const QVariantMap &item)
{
    const QString key = item.value(QStringLiteral("key")).toString();
    if (!m_progress.contains(key)) {
        return;
    }
    m_progress.remove(key);
    saveProgress();
    const bool listed = m_category == kContinue;
    rebuildCategories();       // was het de laatste, dan verdwijnt "Verder kijken"
    if (listed) {
        applyFilter();
    }
}

void Vod::saveProgress() const
{
    SecureStore::writeFile(m_dataDir + QStringLiteral("/vod-progress.json"), QJsonDocument(m_progress).toJson(QJsonDocument::Compact));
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
    qInfo() << "Vod parse" << okMovies << okShow << okEmpty;
    return okMovies && okShow && okEmpty;
}
