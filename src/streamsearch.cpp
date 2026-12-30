// SPDX-License-Identifier: GPL-2.0-or-later
#include "streamsearch.h"

#include <QDateTime>
#include <QDebug>
#include <QJsonDocument>
#include <QLocale>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>

#include <algorithm>

#include "apikeys.h"
#include "appmodel.h"
#include "medialibrary.h"
#include "securestore.h"

namespace {
constexpr int kTitles = 10;                      // zoveel titels tonen we, met diensten erbij
constexpr int kCast = 12;                        // acteurs op de titelpagina, evenveel als in de eigen bibliotheek
constexpr int kMore = 18;                        // "Meer zoals dit"
constexpr qint64 kDetailsSecs = 6 * 3600;
constexpr qint64 kExactSecs = 7 * 24 * 3600;

// Diensten herkennen aan hun naam (TMDB en Movie of the Night schrijven ze net anders), en hoe je er een titel zoekt.
// tile = naam van de tegel in Kijkluister; daar komen het webadres en het kinderslot vandaan.
// Alleen zoekadressen die de dienst zelf in de adresbalk zet; bij de andere diensten opent de startpagina.
struct Service {
    const char *match;     // begin van de naam, zonder spaties en leestekens
    const char *tile;
    const char *search;    // %1 = titel
};
const Service services[] = {
    {"netflix", "Netflix", "https://www.netflix.com/search?q=%1"},
    {"disney", "Disney+", ""},
    {"amazon", "Prime Video", "https://www.primevideo.com/search?phrase=%1"},
    {"prime", "Prime Video", "https://www.primevideo.com/search?phrase=%1"},
    {"hbo", "HBO Max", ""},
    {"max", "HBO Max", ""},
    {"videoland", "Videoland", ""},
    {"npo", "NPO Start", ""},
    {"nlziet", "NLZIET", ""},
    {"skyshowtime", "SkyShowtime", ""},
    {"apple", "Apple TV", "https://tv.apple.com/nl/search?term=%1"},
    {"itunes", "Apple TV", "https://tv.apple.com/nl/search?term=%1"},
    {"viaplay", "Viaplay", ""},
    {"youtube", "YouTube", "https://www.youtube.com/results?search_query=%1"},
    {"kijk", "KIJK", ""},
    {"canal", "Canal+", ""},
    {"discovery", "Discovery+", ""},
    {"pathe", "Pathé Thuis", ""},
    {"rakuten", "Rakuten TV", ""},
    {"mubi", "MUBI", ""},
    {"cinemember", "CineMember", ""},
    {"picl", "Picl", ""},
    {"cinetree", "Cinetree", ""},
    {"film1", "Film1", ""},
    {"crunchyroll", "Crunchyroll", ""},
    {"plex", "Plex", ""},
};

QString plainName(const QString &name)
{
    static const QRegularExpression other(QStringLiteral("[^a-z0-9]"));
    // Eerst accenten losmaken: "Pathé" -> "pathe"
    return name.normalized(QString::NormalizationForm_D).toLower().remove(other);
}

const Service *serviceFor(const QString &name)
{
    const QString plain = plainName(name);
    // "MUBI Amazon Channel" kijk je bij Prime Video
    if (plain.contains(QLatin1String("amazonchannel"))) {
        return serviceFor(QStringLiteral("Prime Video"));
    }
    if (plain.contains(QLatin1String("appletvchannel"))) {
        return serviceFor(QStringLiteral("Apple TV"));
    }
    for (const Service &s : services) {
        if (plain.startsWith(QLatin1String(s.match))) {
            return &s;
        }
    }
    return nullptr;
}

// Naam zoals op de tegel; een kanaal bij een andere dienst houdt zijn eigen naam
QString shownName(const QString &name, const Service *service)
{
    return !service || plainName(name).contains(QLatin1String("channel")) ? name : QString::fromUtf8(service->tile);
}

bool safeLink(const QString &link)
{
    const QUrl url(link, QUrl::StrictMode);
    return url.isValid() && url.scheme() == QLatin1String("https") && !url.host().isEmpty() && url.userInfo().isEmpty();
}

int typeOrder(const QString &type)
{
    static const QStringList order{QStringLiteral("subscription"), QStringLiteral("free"), QStringLiteral("ads"),
                                   QStringLiteral("addon"), QStringLiteral("rent"), QStringLiteral("buy")};
    return int(order.indexOf(type));
}

QString testBase()
{
    return qEnvironmentVariable("BIGSCREEN_TEST_STREAMING");   // scripts/teststreaming.py
}

QString image(const QString &path, const char *size)
{
    const QString test = testBase();
    return path.isEmpty() ? QString() : (test.isEmpty() ? QStringLiteral("https://image.tmdb.org") : test) + QStringLiteral("/t/p/%1%2").arg(QLatin1String(size), path);
}

QString keyOf(const QVariantMap &title)
{
    return title.value(QStringLiteral("key")).toString();
}
}

StreamSearch::StreamSearch(const QString &dataDir, MediaLibrary *library, ApiKeys *keys, QObject *parent)
    : QObject(parent)
    , m_dataDir(dataDir)
    , m_library(library)
    , m_keys(keys)
{
    m_exact = QJsonDocument::fromJson(SecureStore::readFile(m_dataDir + QStringLiteral("/streaming.json"))).object();
    m_language = library->infoLanguage();
    connect(library, &MediaLibrary::settingsChanged, this, [this] {
        if (m_language != m_library->infoLanguage()) {
            m_language = m_library->infoLanguage();
            m_details.clear();
        }
        Q_EMIT changed();
    });
    connect(keys, &ApiKeys::changed, this, &StreamSearch::changed);
}

bool StreamSearch::ready() const
{
    return !m_library->tmdbKey().isEmpty();
}

bool StreamSearch::exact() const
{
    return !m_keys->streamingKey().isEmpty();
}

void StreamSearch::setSearching(bool on)
{
    if (m_searching != on) {
        m_searching = on;
        Q_EMIT searchingChanged();
    }
}

QUrl StreamSearch::exactUrl(const QString &path)
{
    const QString test = testBase();
    return QUrl((test.isEmpty() ? QStringLiteral("https://api.movieofthenight.com") : test) + QStringLiteral("/v4") + path);
}

void StreamSearch::get(QNetworkRequest request, const JsonCallback &callback)
{
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Kijkluister (gebaseerd op Plasma Bigscreen)"));
    request.setTransferTimeout(8000);
    // De sleutels gaan alleen naar de dienst zelf
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [reply, callback] {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError) {
            qWarning().noquote() << "Streaming: no answer from" << reply->url().host() << status;   // nooit het hele adres: daar kan de sleutel in staan
        }
        callback(QJsonDocument::fromJson(reply->readAll()).object(), reply->error() == QNetworkReply::NoError || status >= 400 ? status : 0);
    });
}

void StreamSearch::tmdb(const QString &path, const QList<QPair<QString, QString>> &query, const JsonCallback &callback)
{
    const QString test = testBase();
    QUrl url((test.isEmpty() ? QStringLiteral("https://api.themoviedb.org") : test) + QStringLiteral("/3/") + path);
    QUrlQuery q;
    for (const auto &[name, value] : query) {
        // QUrlQuery laat een plusteken staan, en dat leest de dienst als spatie
        q.addQueryItem(name, QString::fromLatin1(QUrl::toPercentEncoding(value)));
    }
    QNetworkRequest request;
    const QString key = m_library->tmdbKey();
    if (key.size() > 40) {
        request.setRawHeader("Authorization", "Bearer " + key.toUtf8());
    } else {
        q.addQueryItem(QStringLiteral("api_key"), key);
    }
    url.setQuery(q);
    request.setUrl(url);
    get(request, callback);
}

QVariantMap StreamSearch::titleFrom(const QJsonObject &o, const QString &mediaType)
{
    const bool show = mediaType == QLatin1String("tv");
    const int id = o.value(QStringLiteral("id")).toInt();
    const QString date = o.value(show ? QStringLiteral("first_air_date") : QStringLiteral("release_date")).toString();
    return {{QStringLiteral("key"), QStringLiteral("%1/%2").arg(mediaType).arg(id)},
            {QStringLiteral("tmdbId"), id},
            {QStringLiteral("kind"), show ? QStringLiteral("show") : QStringLiteral("movie")},
            {QStringLiteral("title"), o.value(show ? QStringLiteral("name") : QStringLiteral("title")).toString()},
            {QStringLiteral("year"), date.left(4)},
            {QStringLiteral("overview"), o.value(QStringLiteral("overview")).toString()},
            {QStringLiteral("rating"), o.value(QStringLiteral("vote_average")).toDouble()},
            {QStringLiteral("poster"), image(o.value(QStringLiteral("poster_path")).toString(), "w500")},
            {QStringLiteral("backdrop"), image(o.value(QStringLiteral("backdrop_path")).toString(), "w1280")}};
}

void StreamSearch::search(const QString &query)
{
    m_query = query;
    if (query.size() < 2 || !ready()) {
        setSearching(false);
        return;
    }
    setSearching(true);
    tmdb(QStringLiteral("search/multi"),
         {{QStringLiteral("query"), query}, {QStringLiteral("language"), m_library->tmdbLanguage()}, {QStringLiteral("include_adult"), QStringLiteral("false")}},
         [this, query](const QJsonObject &answer, int status) {
             if (query != m_query) {
                 return;   // er is alweer verder getypt
             }
             setSearching(false);
             if (status != 200) {
                 Q_EMIT found(query, {}, status == 401 || status == 403 ? QStringLiteral("key") : QStringLiteral("net"));
                 return;
             }
             QVariantList titles;
             for (const QJsonValue &v : answer.value(QStringLiteral("results")).toArray()) {
                 const QJsonObject o = v.toObject();
                 const QString type = o.value(QStringLiteral("media_type")).toString();
                 if ((type != QLatin1String("movie") && type != QLatin1String("tv")) || titles.size() >= kTitles) {
                     continue;
                 }
                 const QVariantMap title = titleFrom(o, type);
                 if (!title.value(QStringLiteral("title")).toString().isEmpty()) {
                     titles.append(title);
                 }
             }
             qInfo() << "Streaming: search gave" << titles.size();
             Q_EMIT found(query, titles, QString());
             for (const QVariant &v : std::as_const(titles)) {
                 details(v.toMap(), [this, query](const QVariantMap &title, bool ok) {
                     if (ok && query == m_query) {
                         Q_EMIT updated(title);
                     }
                 });
             }
         });
}

QJsonArray StreamSearch::providersFrom(const QJsonObject &details)
{
    const QJsonObject nl = details.value(QStringLiteral("watch/providers")).toObject().value(QStringLiteral("results")).toObject()
                               .value(QStringLiteral("NL")).toObject();
    QJsonArray list;
    const QList<QPair<QString, QString>> kinds{{QStringLiteral("flatrate"), QStringLiteral("subscription")}, {QStringLiteral("free"), QStringLiteral("free")},
                                               {QStringLiteral("ads"), QStringLiteral("ads")}, {QStringLiteral("rent"), QStringLiteral("rent")},
                                               {QStringLiteral("buy"), QStringLiteral("buy")}};
    for (const auto &[from, type] : kinds) {
        for (const QJsonValue &v : nl.value(from).toArray()) {
            const QJsonObject p = v.toObject();
            list.append(QJsonObject{{QStringLiteral("name"), p.value(QStringLiteral("provider_name"))}, {QStringLiteral("type"), type},
                                    {QStringLiteral("logo"), image(p.value(QStringLiteral("logo_path")).toString(), "w92")},
                                    {QStringLiteral("page"), nl.value(QStringLiteral("link"))}});
        }
    }
    return list;
}

QStringList StreamSearch::serviceNames(const QJsonArray &providers)
{
    // In de zoekresultaten: eerst waar je hem zonder bijbetalen ziet; huren en kopen alleen als er niets anders is
    QStringList names;
    for (const bool paid : {false, true}) {
        for (const QJsonValue &v : providers) {
            const QString type = v.toObject().value(QStringLiteral("type")).toString();
            const QString name = v.toObject().value(QStringLiteral("name")).toString();
            const QString shown = shownName(name, serviceFor(name));
            if ((type == QLatin1String("rent") || type == QLatin1String("buy")) == paid && !names.contains(shown)) {
                names << shown;
            }
        }
        if (!names.isEmpty()) {
            break;
        }
    }
    return names;
}

QVariantList StreamSearch::castFrom(const QJsonObject &details)
{
    QVariantList cast;
    const QJsonArray source = details.value(QStringLiteral("credits")).toObject().value(QStringLiteral("cast")).toArray();
    for (const QJsonValue &v : source) {
        const QJsonObject c = v.toObject();
        const QString name = c.value(QStringLiteral("name")).toString();
        if (name.isEmpty()) {
            continue;
        }
        cast.append(QVariantMap{{QStringLiteral("name"), name},
                                {QStringLiteral("role"), c.value(QStringLiteral("character")).toString()},
                                {QStringLiteral("photo"), image(c.value(QStringLiteral("profile_path")).toString(), "w185")}});
        if (cast.size() >= kCast) {
            break;
        }
    }
    return cast;
}

void StreamSearch::details(const QVariantMap &title, const std::function<void(const QVariantMap &, bool)> &done)
{
    const QString key = keyOf(title);
    static const QRegularExpression valid(QStringLiteral("^(movie|tv)/[1-9][0-9]*$"));
    if (!valid.match(key).hasMatch()) {
        done(title, false);
        return;
    }
    const QVariantMap known = m_details.value(key);
    if (!known.isEmpty() && QDateTime::currentSecsSinceEpoch() - known.value(QStringLiteral("at")).toLongLong() < kDetailsSecs) {
        done(known, true);
        return;
    }
    tmdb(key, {{QStringLiteral("language"), m_library->tmdbLanguage()}, {QStringLiteral("append_to_response"), QStringLiteral("watch/providers,external_ids,credits")}},
         [this, title, key, done](const QJsonObject &o, int status) {
             if (status != 200) {
                 done(title, false);
                 return;
             }
             QVariantMap full = titleFrom(o, key.section(QLatin1Char('/'), 0, 0));
             QStringList genres;
             for (const QJsonValue &g : o.value(QStringLiteral("genres")).toArray()) {
                 genres << g.toObject().value(QStringLiteral("name")).toString();
             }
             const QJsonArray providers = providersFrom(o);
             const QStringList names = serviceNames(providers);
             const bool paid = std::none_of(providers.begin(), providers.end(), [](const QJsonValue &v) {
                 const QString type = v.toObject().value(QStringLiteral("type")).toString();
                 return type != QLatin1String("rent") && type != QLatin1String("buy");
             });
             full[QStringLiteral("genres")] = genres.join(QStringLiteral(" / "));
             full[QStringLiteral("runtime")] = o.value(QStringLiteral("runtime")).toInt();
             full[QStringLiteral("seasons")] = o.value(QStringLiteral("number_of_seasons")).toInt();
             full[QStringLiteral("providers")] = providers.toVariantList();
             full[QStringLiteral("cast")] = castFrom(o);
             full[QStringLiteral("services")] = names;
             full[QStringLiteral("paidOnly")] = paid && !names.isEmpty();
             full[QStringLiteral("wikidata")] = o.value(QStringLiteral("external_ids")).toObject().value(QStringLiteral("wikidata_id")).toString();
             full[QStringLiteral("at")] = QDateTime::currentSecsSinceEpoch();
             m_details.insert(key, full);
             done(full, true);
         });
}

void StreamSearch::load(const QVariantMap &title)
{
    details(title, [this, title](const QVariantMap &full, bool ok) {
        if (!ok) {
            QVariantMap failed = title;
            failed[QStringLiteral("options")] = QVariantList();
            failed[QStringLiteral("note")] = tr("De gegevens konden niet worden opgehaald. Probeer het later nog eens.");
            Q_EMIT loaded(failed);
            return;
        }
        if (!full.value(QStringLiteral("overview")).toString().isEmpty()) {
            loadExact(full);
            return;
        }
        // Geen Nederlandse beschrijving: dan de Engelse
        tmdb(keyOf(full), {{QStringLiteral("language"), QStringLiteral("en-US")}}, [this, full](const QJsonObject &o, int) {
            QVariantMap more = full;
            more[QStringLiteral("overview")] = o.value(QStringLiteral("overview")).toString();
            m_details.insert(keyOf(more), more);
            loadExact(more);
        });
    });
}

QJsonArray StreamSearch::exactFrom(const QJsonObject &show)
{
    QJsonArray list;
    for (const QJsonValue &v : show.value(QStringLiteral("streamingOptions")).toObject().value(QStringLiteral("nl")).toArray()) {
        const QJsonObject o = v.toObject();
        const QString link = o.value(QStringLiteral("link")).toString();
        const QString type = o.value(QStringLiteral("type")).toString();
        if (!safeLink(link) || typeOrder(type) < 0) {
            continue;
        }
        const QJsonObject price = o.value(QStringLiteral("price")).toObject();
        list.append(QJsonObject{{QStringLiteral("name"), o.value(QStringLiteral("service")).toObject().value(QStringLiteral("name"))},
                                {QStringLiteral("addon"), o.value(QStringLiteral("addon")).toObject().value(QStringLiteral("name"))},
                                {QStringLiteral("type"), type}, {QStringLiteral("link"), link},
                                {QStringLiteral("amount"), price.value(QStringLiteral("amount"))}, {QStringLiteral("currency"), price.value(QStringLiteral("currency"))}});
    }
    return list;
}

void StreamSearch::loadExact(const QVariantMap &title)
{
    if (!exact()) {
        loadNetflix(title, {});
        return;
    }
    const QString key = keyOf(title);
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const QJsonObject known = m_exact.value(key).toObject();
    if (!known.isEmpty() && now - known.value(QStringLiteral("at")).toInteger() < kExactSecs) {
        loadNetflix(title, known.value(QStringLiteral("options")).toArray());
        return;
    }
    QUrl url = exactUrl(QStringLiteral("/shows/") + key);
    url.setQuery(QStringLiteral("country=nl&series_granularity=show"));
    QNetworkRequest request(url);
    request.setRawHeader("X-API-Key", m_keys->streamingKey().toUtf8());
    get(request, [this, title, key, now](const QJsonObject &show, int status) {
        QVariantMap more = title;
        QJsonArray options;
        if (status == 200 || status == 404) {   // 404: de dienst kent deze titel niet
            options = exactFrom(show);
            for (const QString &old : m_exact.keys()) {
                if (now - m_exact.value(old).toObject().value(QStringLiteral("at")).toInteger() >= kExactSecs) {
                    m_exact.remove(old);
                }
            }
            m_exact.insert(key, QJsonObject{{QStringLiteral("at"), now}, {QStringLiteral("options"), options}});
            SecureStore::writeFile(m_dataDir + QStringLiteral("/streaming.json"), QJsonDocument(m_exact).toJson(QJsonDocument::Compact));
        } else {
            more[QStringLiteral("note")] = status == 401 || status == 403 ? tr("Geen prijzen: de sleutel van Movie of the Night is geweigerd (Instellingen → Diensten en sleutels).")
                                           : status == 429                ? tr("Geen prijzen: je gratis aantal vragen bij Movie of the Night is op.")
                                                                          : tr("De prijzen konden niet worden opgehaald.");
        }
        loadNetflix(more, options);
    });
}

void StreamSearch::loadNetflix(QVariantMap title, const QJsonArray &exact)
{
    const auto isNetflix = [](const QJsonValue &v) { return plainName(v.toObject().value(QStringLiteral("name")).toString()).startsWith(QLatin1String("netflix")); };
    const QJsonArray providers = QJsonArray::fromVariantList(title.value(QStringLiteral("providers")).toList());
    const QString entity = title.value(QStringLiteral("wikidata")).toString();
    static const QRegularExpression validEntity(QStringLiteral("^Q[1-9][0-9]*$"));
    if (std::any_of(exact.begin(), exact.end(), isNetflix) || std::none_of(providers.begin(), providers.end(), isNetflix)
        || !validEntity.match(entity).hasMatch()) {
        finish(title, exact, QString());
        return;
    }
    const QString test = testBase();
    QUrl url((test.isEmpty() ? QStringLiteral("https://www.wikidata.org") : test) + QStringLiteral("/w/api.php"));
    url.setQuery(QStringLiteral("action=wbgetclaims&property=P1874&format=json&entity=") + entity);   // P1874 = Netflix ID
    get(QNetworkRequest(url), [this, title, exact](const QJsonObject &answer, int) {
        static const QRegularExpression validId(QStringLiteral("^[0-9]{5,12}$"));
        const QString id = answer.value(QStringLiteral("claims")).toObject().value(QStringLiteral("P1874")).toArray().first().toObject()
                               .value(QStringLiteral("mainsnak")).toObject().value(QStringLiteral("datavalue")).toObject().value(QStringLiteral("value")).toString();
        finish(title, exact, validId.match(id).hasMatch() ? id : QString());
    });
}

QVariantList StreamSearch::merge(const QVariantMap &title, const QJsonArray &providers, const QJsonArray &exact, const QString &netflixId)
{
    const QString name = title.value(QStringLiteral("title")).toString();
    struct Option {
        QVariantMap map;
        double amount;
    };
    QList<Option> options;
    QHash<QString, QString> links;   // tegel -> directe link, ook te gebruiken als alleen TMDB de prijsvorm kent
    QHash<QString, QString> logos;
    for (const QJsonValue &v : providers) {
        const QString provider = v.toObject().value(QStringLiteral("name")).toString();
        const QString shown = shownName(provider, serviceFor(provider));
        if (!logos.contains(shown)) {
            logos.insert(shown, v.toObject().value(QStringLiteral("logo")).toString());
        }
    }
    const auto add = [&options](const QVariantMap &option, double amount) {
        for (Option &o : options) {
            if (o.map.value(QStringLiteral("name")) == option.value(QStringLiteral("name")) && o.map.value(QStringLiteral("type")) == option.value(QStringLiteral("type"))) {
                if (amount > 0 && (o.amount <= 0 || amount < o.amount)) {
                    o = {option, amount};   // SD, HD en 4K: de laagste prijs
                }
                return;
            }
        }
        options.append({option, amount});
    };
    const auto homeOf = [](const Service *s) { return s ? AppModel::webDefaultUrl(QString::fromUtf8(s->tile)) : QString(); };

    for (const QJsonValue &v : exact) {
        const QJsonObject o = v.toObject();
        const QString provider = o.value(QStringLiteral("name")).toString();
        const QString addon = o.value(QStringLiteral("addon")).toString();
        const QString type = o.value(QStringLiteral("type")).toString();
        const QString link = o.value(QStringLiteral("link")).toString();
        const Service *service = serviceFor(provider);
        const QString shown = shownName(provider, service);
        const double amount = o.value(QStringLiteral("amount")).toString().toDouble();
        const QString currency = o.value(QStringLiteral("currency")).toString();
        const QString number = QLocale(QLocale::Dutch, QLocale::Netherlands).toString(amount, 'f', 2);
        if (addon.isEmpty()) {
            links.insert(shown, link);
        }
        add({{QStringLiteral("service"), shown}, {QStringLiteral("name"), addon.isEmpty() ? shown : tr("%1 via %2").arg(addon, shown)}, {QStringLiteral("type"), type},
             {QStringLiteral("price"), amount <= 0 ? QString() : (currency == QLatin1String("EUR") ? QStringLiteral("€") : currency) + QChar(0x00A0) + number},
             {QStringLiteral("url"), link}, {QStringLiteral("how"), QStringLiteral("direct")}, {QStringLiteral("home"), homeOf(service)},
             {QStringLiteral("logo"), logos.value(shown)}},
            amount);
    }
    const bool addons = std::any_of(options.begin(), options.end(), [](const Option &o) { return o.map.value(QStringLiteral("type")) == QLatin1String("addon"); });
    for (const QJsonValue &v : providers) {
        const QJsonObject o = v.toObject();
        const QString provider = o.value(QStringLiteral("name")).toString();
        const Service *service = serviceFor(provider);
        const QString shown = shownName(provider, service);
        const QString home = homeOf(service);
        const bool channel = service && shown == provider && plainName(provider).contains(QLatin1String("channel"));
        if (channel && addons) {
            continue;   // die staat er al in, met een directe link
        }
        QString url;
        QString how;
        const QString direct = service && !channel ? links.value(shown) : QString();
        if (!direct.isEmpty()) {
            url = direct;
            how = QStringLiteral("direct");
        } else if (!netflixId.isEmpty() && shown == QLatin1String("Netflix")) {
            url = QStringLiteral("https://www.netflix.com/title/") + netflixId;
            how = QStringLiteral("direct");
        } else if (service && *service->search) {
            url = QString::fromUtf8(service->search).arg(QString::fromLatin1(QUrl::toPercentEncoding(name)));
            how = QStringLiteral("search");
        } else if (!home.isEmpty()) {
            url = home;
            how = QStringLiteral("home");
        } else if (safeLink(o.value(QStringLiteral("page")).toString())) {
            url = o.value(QStringLiteral("page")).toString();   // onbekende dienst: de pagina van TMDB linkt door
            how = QStringLiteral("page");
        } else {
            continue;
        }
        add({{QStringLiteral("service"), service ? QString::fromUtf8(service->tile) : provider}, {QStringLiteral("name"), shown},
             {QStringLiteral("type"), channel ? QStringLiteral("addon") : o.value(QStringLiteral("type")).toString()}, {QStringLiteral("price"), QString()},
             {QStringLiteral("url"), url}, {QStringLiteral("how"), how}, {QStringLiteral("home"), home}, {QStringLiteral("logo"), o.value(QStringLiteral("logo")).toString()}},
            0);
    }
    std::stable_sort(options.begin(), options.end(), [](const Option &a, const Option &b) {
        const int ta = typeOrder(a.map.value(QStringLiteral("type")).toString());
        const int tb = typeOrder(b.map.value(QStringLiteral("type")).toString());
        // Binnen huren en kopen: goedkoopste eerst, zonder prijs achteraan
        return ta != tb ? ta < tb : (a.amount > 0 ? a.amount : 1e9) < (b.amount > 0 ? b.amount : 1e9);
    });
    QVariantList result;
    for (const Option &o : std::as_const(options)) {
        result.append(o.map);
    }
    return result;
}

void StreamSearch::finish(QVariantMap title, const QJsonArray &exact, const QString &netflixId)
{
    const QVariantList options = merge(title, QJsonArray::fromVariantList(title.value(QStringLiteral("providers")).toList()), exact, netflixId);
    title[QStringLiteral("options")] = options;
    title[QStringLiteral("exact")] = !exact.isEmpty();
    qInfo() << "Streaming:" << options.size() << "options," << exact.size() << "with a direct link";
    Q_EMIT loaded(title);
}

// ---------------------------------------------------------------- titels van de aanbieder herkennen

QString StreamSearch::plainTitle(const QString &title)
{
    QString s = title;
    // Vooraan een land, taal of kwaliteit: "NL | ", "EN - ", "4K: ", "[MULTI] ", "|NL| "
    static const QRegularExpression front(QStringLiteral(R"(^\s*(?:[|\[(](?=[^|\])]*[A-Z])\s*[A-Z0-9+ -]{2,12}\s*[|\])]|(?:[A-Z]{2,3}|4K|UHD|FHD|HD|MULTI|VOD)(?:[ -]?(?:4K|UHD|FHD|HD|SUBS?))?\s*(?:[|:\x{2022}\x{2502}]|\s[-\x{2013}]\s))\s*)"));
    // Overal: haakjes met taal, kwaliteit of jaar; en losse kwaliteit achteraan
    static const QRegularExpression inside(QStringLiteral(R"([\[(]\s*(?:(?:19|20)\d\d|[A-Z]{2,3}|4K|UHD|FHD|HD|HEVC|H\.?26[45]|\d{3,4}p|MULTI|NL[ -]?SUBS?|DUBBED|SUBBED|HDR|DV|IMAX)\s*[\])])"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression back(QStringLiteral(R"(\s+(?:4K|UHD|FHD|HEVC|\d{3,4}p|NL ?SUBS?)\s*$)"), QRegularExpression::CaseInsensitiveOption);
    for (int n = 0; n < 3; ++n) {
        const QString before = s;
        s.remove(front);
        s.remove(inside);
        s.remove(back);
        if (s == before) {
            break;
        }
    }
    s = s.simplified();
    return s.isEmpty() ? title.simplified() : s;
}

// Alleen dezelfde titel telt; een jaar mag er één naast zitten (première tegenover Nederlandse bioscoop)
int StreamSearch::bestMatch(const QJsonArray &results, const QString &title, int year, bool show)
{
    const QString wanted = plainName(title);
    int best = 0;
    double bestScore = 0;
    for (const QJsonValue &v : results) {
        const QJsonObject o = v.toObject();
        const auto same = [&](const char *name) { return plainName(o.value(QLatin1String(name)).toString()) == wanted; };
        const int found = o.value(show ? QStringLiteral("first_air_date") : QStringLiteral("release_date")).toString().left(4).toInt();
        if (wanted.isEmpty() || !(same("title") || same("name") || same("original_title") || same("original_name")) || (year > 0 && found > 0 && std::abs(found - year) > 1)) {
            continue;
        }
        const double score = 1 + (year > 0 && found == year ? 1000 : 0) + std::min(500.0, o.value(QStringLiteral("popularity")).toDouble());
        if (score > bestScore) {
            bestScore = score;
            best = o.value(QStringLiteral("id")).toInt();
        }
    }
    return best;
}

void StreamSearch::identify(const QVariantMap &item, const std::function<void(int)> &done)
{
    if (const int known = item.value(QStringLiteral("tmdbId")).toInt(); known > 0) {
        done(known);
        return;
    }
    const bool show = item.value(QStringLiteral("kind")) == QLatin1String("show");
    const QString title = plainTitle(item.value(QStringLiteral("title")).toString());
    const int year = item.value(QStringLiteral("year")).toInt();
    const QString key = QStringLiteral("%1|%2|%3").arg(show ? QStringLiteral("tv") : QStringLiteral("movie"), title).arg(year);
    if (!ready() || title.isEmpty()) {
        done(0);
        return;
    }
    if (m_ids.contains(key)) {
        done(m_ids.value(key));
        return;
    }
    tmdb(show ? QStringLiteral("search/tv") : QStringLiteral("search/movie"),
         {{QStringLiteral("query"), title}, {QStringLiteral("language"), m_library->tmdbLanguage()}, {QStringLiteral("include_adult"), QStringLiteral("false")}},
         [this, key, title, year, show, done](const QJsonObject &answer, int status) {
             const int id = bestMatch(answer.value(QStringLiteral("results")).toArray(), title, year, show);
             if (status == 200) {
                 m_ids.insert(key, id);
             }
             done(id);
         });
}

void StreamSearch::film(const QString &title, int year, const std::function<void(const QVariantMap &, bool)> &done)
{
    tmdb(QStringLiteral("search/movie"),
         {{QStringLiteral("query"), title}, {QStringLiteral("language"), m_library->tmdbLanguage()}, {QStringLiteral("include_adult"), QStringLiteral("false")}},
         [title, year, done](const QJsonObject &answer, int status) {
             const QJsonArray results = answer.value(QStringLiteral("results")).toArray();
             const int id = bestMatch(results, title, year, false);
             for (const QJsonValue &v : results) {
                 if (id > 0 && v.toObject().value(QStringLiteral("id")).toInt() == id) {
                     QVariantMap film = titleFrom(v.toObject(), QStringLiteral("movie"));
                     film[QStringLiteral("votes")] = v.toObject().value(QStringLiteral("vote_count")).toInt();
                     done(film, true);
                     return;
                 }
             }
             done({}, status == 200);
         });
}

void StreamSearch::trailer(const QVariantMap &item)
{
    identify(item, [this, item](int id) {
        QVariantMap known = item;
        known[QStringLiteral("title")] = plainTitle(item.value(QStringLiteral("title")).toString());
        known[QStringLiteral("tmdbId")] = id;
        m_library->findTrailer(known);
    });
}

void StreamSearch::info(const QVariantMap &item)
{
    const QString key = keyOf(item);
    identify(item, [this, item, key](int id) {
        if (id <= 0) {
            return;
        }
        const QString type = item.value(QStringLiteral("kind")) == QLatin1String("show") ? QStringLiteral("tv") : QStringLiteral("movie");
        details({{QStringLiteral("key"), QStringLiteral("%1/%2").arg(type).arg(id)}}, [this, key, id](const QVariantMap &found, bool ok) {
            if (!ok) {
                return;
            }
            QVariantMap out{{QStringLiteral("tmdbId"), id}};
            for (const QString &name : {QStringLiteral("overview"), QStringLiteral("genres"), QStringLiteral("backdrop")}) {
                if (!found.value(name).toString().isEmpty()) {
                    out.insert(name, found.value(name));
                }
            }
            if (const QVariantList cast = found.value(QStringLiteral("cast")).toList(); !cast.isEmpty()) {
                out.insert(QStringLiteral("cast"), cast);
            }
            qInfo() << "Streaming: info with cast" << out.value(QStringLiteral("cast")).toList().size();
            Q_EMIT infoFound(key, out);
        });
    });
}

void StreamSearch::more(const QVariantMap &item)
{
    const QString asked = keyOf(item) + item.value(QStringLiteral("title")).toString();
    m_moreKey = asked;
    if (!ready()) {
        Q_EMIT moreFound(item, {}, QStringLiteral("key"));
        return;
    }
    identify(item, [this, item, asked](int id) {
        if (asked != m_moreKey) {
            return;
        }
        if (id <= 0) {
            Q_EMIT moreFound(item, {}, QStringLiteral("none"));
            return;
        }
        const QString type = item.value(QStringLiteral("kind")) == QLatin1String("show") ? QStringLiteral("tv") : QStringLiteral("movie");
        tmdb(QStringLiteral("%1/%2/recommendations").arg(type).arg(id), {{QStringLiteral("language"), m_library->tmdbLanguage()}},
             [this, item, asked, type](const QJsonObject &answer, int status) {
                 if (asked != m_moreKey) {
                     return;
                 }
                 QVariantList titles;
                 const QJsonArray results = answer.value(QStringLiteral("results")).toArray();
                 for (const QJsonValue &v : results) {
                     const QVariantMap title = titleFrom(v.toObject(), type);
                     if (titles.size() < kMore && !v.toObject().value(QStringLiteral("adult")).toBool() && !title.value(QStringLiteral("title")).toString().isEmpty()) {
                         titles.append(title);
                     }
                 }
                 qInfo() << "Streaming: more like this gave" << titles.size();
                 Q_EMIT moreFound(item, titles, status == 401 || status == 403 ? QStringLiteral("key") : status != 200 ? QStringLiteral("net") : titles.isEmpty() ? QStringLiteral("none") : QString());
                 for (const QVariant &v : std::as_const(titles)) {
                     details(v.toMap(), [this, asked](const QVariantMap &title, bool ok) {
                         if (ok && asked == m_moreKey) {
                             Q_EMIT updated(title);
                         }
                     });
                 }
             });
    });
}

bool StreamSearch::selfTest()
{
    const auto provider = [](const char *name, const char *type) {
        return QJsonObject{{QStringLiteral("name"), QString::fromUtf8(name)}, {QStringLiteral("type"), QLatin1String(type)},
                           {QStringLiteral("page"), QStringLiteral("https://www.themoviedb.org/movie/1/watch?locale=NL")}};
    };
    const QVariantMap title{{QStringLiteral("title"), QStringLiteral("Tom & Jerry")}};
    const QJsonArray providers{provider("Netflix", "subscription"), provider("Netflix Standard with Ads", "ads"), provider("MUBI Amazon Channel", "subscription"),
                               provider("Pathé Thuis", "rent"), provider("Amazon Video", "rent"), provider("Onbekende Dienst", "buy")};
    const auto at = [](const QVariantList &list, const char *name, const char *type) {
        for (const QVariant &v : list) {
            if (v.toMap().value(QStringLiteral("name")) == QString::fromUtf8(name) && v.toMap().value(QStringLiteral("type")) == QLatin1String(type)) {
                return v.toMap();
            }
        }
        return QVariantMap();
    };
    const auto is = [](const QVariantMap &o, const char *how, const char *url) {
        return o.value(QStringLiteral("how")) == QLatin1String(how) && o.value(QStringLiteral("url")) == QLatin1String(url);
    };
    // Zonder tweede sleutel: zoeken, startpagina, of de pagina van TMDB
    const QVariantList basic = merge(title, providers, {}, QString());
    bool ok = is(at(basic, "Netflix", "subscription"), "search", "https://www.netflix.com/search?q=Tom%20%26%20Jerry")
              && is(at(basic, "MUBI Amazon Channel", "addon"), "search", "https://www.primevideo.com/search?phrase=Tom%20%26%20Jerry")
              && is(at(basic, "Pathé Thuis", "rent"), "home", "https://www.pathe-thuis.nl")
              && is(at(basic, "Onbekende Dienst", "buy"), "page", "https://www.themoviedb.org/movie/1/watch?locale=NL");
    ok = ok && is(at(merge(title, providers, {}, QStringLiteral("70143836")), "Netflix", "subscription"), "direct", "https://www.netflix.com/title/70143836");
    // Met: laagste prijs, en een link met een ander schema of een naam erin telt niet
    const auto option = [](const char *name, const char *type, const char *link, const char *amount) {
        return QJsonObject{{QStringLiteral("service"), QJsonObject{{QStringLiteral("name"), QString::fromUtf8(name)}}}, {QStringLiteral("type"), QLatin1String(type)},
                           {QStringLiteral("link"), QLatin1String(link)},
                           {QStringLiteral("price"), QJsonObject{{QStringLiteral("amount"), QLatin1String(amount)}, {QStringLiteral("currency"), QStringLiteral("EUR")}}}};
    };
    const QJsonArray exact = exactFrom({{QStringLiteral("streamingOptions"), QJsonObject{{QStringLiteral("nl"),
        QJsonArray{option("Prime Video", "rent", "https://www.primevideo.com/detail/X", "4.99"), option("Prime Video", "rent", "https://www.primevideo.com/detail/X", "3.99"),
                   option("Netflix", "subscription", "file:///c:/windows", ""), option("Disney+", "subscription", "https://a:b@www.disneyplus.com/x", "")}}}}});
    const QVariantList full = merge(title, providers, exact, QString());
    const QVariantMap rent = at(full, "Prime Video", "rent");
    ok = ok && exact.size() == 2 && is(rent, "direct", "https://www.primevideo.com/detail/X") && rent.value(QStringLiteral("price")) == QString::fromUtf8("€\u00a03,99")
         && is(at(full, "Netflix", "subscription"), "search", "https://www.netflix.com/search?q=Tom%20%26%20Jerry");
    ok = ok && serviceNames(providers) == QStringList{QStringLiteral("Netflix"), QStringLiteral("MUBI Amazon Channel")};
    const auto result = [](int id, const char *title, const char *date) {
        return QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("title"), QString::fromUtf8(title)}, {QStringLiteral("release_date"), QLatin1String(date)}};
    };
    const QJsonArray found{result(1, "De Film 2", "2019-01-01"), result(2, "De film", "1990-01-01"), result(3, "De Film", "2020-02-02")};
    ok = ok && plainTitle(QStringLiteral("NL | De Film (2019) [4K]")) == QLatin1String("De Film") && plainTitle(QStringLiteral("EN - 1917")) == QLatin1String("1917")
         && plainTitle(QStringLiteral("(500) Days")) == QLatin1String("(500) Days") && plainTitle(QStringLiteral("|NL| Up")) == QLatin1String("Up") && plainTitle(QStringLiteral("2012")) == QLatin1String("2012") && plainTitle(QStringLiteral("It")) == QLatin1String("It")
         && plainTitle(QStringLiteral("NL 4K - Mission: Impossible")) == QLatin1String("Mission: Impossible");
    ok = ok && bestMatch(found, QStringLiteral("De Film"), 2019, false) == 3 && bestMatch(found, QStringLiteral("Iets anders"), 0, false) == 0 && bestMatch(found, QStringLiteral("De Film"), 2005, false) == 0;
    return ok;
}
