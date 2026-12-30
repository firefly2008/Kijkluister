// Zoeken in alle films en series, ook die je niet zelf hebt, met de streamingdiensten in Nederland (4.27).
// - TMDB (eigen sleutel van de gebruiker): titels, gegevens en bij welke dienst een titel staat; die laatste
//   lijst komt van JustWatch en moet zo vermeld worden. TMDB geeft geen prijzen en geen directe links.
// - Movie of the Night, Streaming Availability (eigen sleutel, mag leeg blijven): prijzen en de link naar de titel zelf.
//   Gratis tot 1000 vragen per maand: daarom alleen bij het openen van een titel, en een week bewaard.
// - Wikidata (geen sleutel): het Netflix-nummer van een titel, zodat Netflix ook zonder die tweede sleutel direct opent.
// Verstuurd worden alleen het zoekwoord en het nummer van de titel.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

class ApiKeys;
class MediaLibrary;
class QNetworkRequest;

class StreamSearch : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool ready READ ready NOTIFY changed)            // TMDB-sleutel ingevuld
    Q_PROPERTY(bool exact READ exact NOTIFY changed)            // ook de sleutel voor prijzen en directe links
    Q_PROPERTY(bool searching READ searching NOTIFY searchingChanged)

public:
    StreamSearch(const QString &dataDir, MediaLibrary *library, ApiKeys *keys, QObject *parent = nullptr);

    bool ready() const;
    bool exact() const;
    bool searching() const { return m_searching; }

    // Antwoord via found(); daarna per titel updated() zodra bekend is bij welke diensten hij staat
    Q_INVOKABLE void search(const QString &query);
    // Alles over één titel, met prijzen en links. Antwoord via loaded()
    Q_INVOKABLE void load(const QVariantMap &title);
    // 4.29: "Meer zoals dit" bij een titel { kind, title, year, tmdbId }; antwoord via moreFound(), daarna updated() per titel
    Q_INVOKABLE void more(const QVariantMap &item);
    // 4.29: beschrijving, genres en acteurs met foto in de gekozen taal bij een titel van de aanbieder; antwoord via infoFound() als er iets is
    Q_INVOKABLE void info(const QVariantMap &item);
    // 4.29: trailer van een titel van de aanbieder: eerst het TMDB-nummer erbij zoeken (antwoord via MediaLibrary::trailerReady)
    Q_INVOKABLE void trailer(const QVariantMap &item);
    // 4.33: film met precies deze titel, met score en aantal stemmen ("votes"); leeg = niet gevonden, ok = er was antwoord
    void film(const QString &title, int year, const std::function<void(const QVariantMap &film, bool ok)> &done);
    // TMDB-nummer bij een titel; 0 = niet zeker genoeg. Ook voor de ondertitels
    void identify(const QVariantMap &item, const std::function<void(int tmdbId)> &done);
    // "NL | De Film [4K] (2019)" -> "De Film"
    static QString plainTitle(const QString &title);
    Q_INVOKABLE static bool selfTest();

    static QUrl exactUrl(const QString &path);   // adres van de dienst met prijzen en links

Q_SIGNALS:
    void changed();
    void searchingChanged();
    // error: leeg, "key" (sleutel geweigerd) of "net" (geen verbinding)
    void found(const QString &query, const QVariantList &titles, const QString &error);
    void updated(const QVariantMap &title);
    // title.options: [{ service, name, type, price, url, how, home, logo }]; title.note: waarom prijzen ontbreken
    void loaded(const QVariantMap &title);
    void moreFound(const QVariantMap &item, const QVariantList &titles, const QString &error);   // error: leeg, "key", "none" of "net"
    void infoFound(const QString &key, const QVariantMap &info);

private:
    using JsonCallback = std::function<void(const QJsonObject &, int httpStatus)>;
    void get(QNetworkRequest request, const JsonCallback &callback);
    void tmdb(const QString &path, const QList<QPair<QString, QString>> &query, const JsonCallback &callback);
    void details(const QVariantMap &title, const std::function<void(const QVariantMap &, bool ok)> &done);
    void loadExact(const QVariantMap &title);
    void loadNetflix(QVariantMap title, const QJsonArray &exact);
    void finish(QVariantMap title, const QJsonArray &exact, const QString &netflixId);
    void setSearching(bool on);

    static int bestMatch(const QJsonArray &results, const QString &title, int year, bool show);
    static QVariantMap titleFrom(const QJsonObject &o, const QString &mediaType);
    static QJsonArray providersFrom(const QJsonObject &details);
    static QVariantList castFrom(const QJsonObject &details);   // [{ name, role, photo }], zoals in de eigen bibliotheek
    static QJsonArray exactFrom(const QJsonObject &show);
    static QVariantList merge(const QVariantMap &title, const QJsonArray &providers, const QJsonArray &exact, const QString &netflixId);
    static QStringList serviceNames(const QJsonArray &providers);

    QString m_dataDir;
    MediaLibrary *m_library;
    ApiKeys *m_keys;
    QNetworkAccessManager m_network;
    QHash<QString, QVariantMap> m_details;   // "movie/123" -> titel met diensten (zolang Kijkluister draait, hooguit zes uur)
    QJsonObject m_exact;                     // "movie/123" -> { at, options }: een week bewaard
    QHash<QString, int> m_ids;               // "movie|titel|jaar" -> TMDB-nummer
    QString m_language;
    QString m_query;
    QString m_moreKey;
    bool m_searching = false;
};
