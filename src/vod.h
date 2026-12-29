// Films en series van je tv-aanbieder (4.27.1), uit een Xtream-account of een M3U-link van zo'n account.
// Lijsten: get_vod_streams en get_series; details pas als je iets kiest (get_vod_info, get_series_info).
// Het model toont de gekozen soort (film of serie), categorie en zoekopdracht. Adressen om af te spelen
// bevatten gebruikersnaam en wachtwoord: die worden pas gemaakt bij het afspelen en nergens bewaard.
// Waar je gebleven was, vinkjes en gevolgde series staan (versleuteld) in vod-progress, vod-seen en vod-follow.json.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QFutureWatcher>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QSet>
#include <QStringList>
#include <QVariantMap>

#include <functional>

class IptvModel;

class Vod : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)   // is er een bron die films en series kan hebben?
    Q_PROPERTY(bool busy READ busy NOTIFY statusChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString kind READ kind NOTIFY filterChanged)             // "movie" of "show"
    Q_PROPERTY(QStringList categories READ categories NOTIFY categoriesChanged)
    Q_PROPERTY(QString category READ category WRITE setCategory NOTIFY filterChanged)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY filterChanged)
    Q_PROPERTY(QString sort READ sort WRITE setSort NOTIFY filterChanged)   // "added", "title", "year", "rating" of "genre"
    Q_PROPERTY(QString genre READ genre WRITE setGenre NOTIFY filterChanged)   // sleutel uit genres; leeg = alle genres
    Q_PROPERTY(QVariantList genres READ genres NOTIFY countChanged)     // in de gekozen categorie of zoekopdracht: { key, label, count }
    Q_PROPERTY(bool hideAdult READ hideAdult WRITE setHideAdult NOTIFY filterChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles { ItemRole = Qt::UserRole + 1 };

    Vod(const QString &dataDir, IptvModel *iptv, QObject *parent = nullptr);
    ~Vod() override;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool available() const;
    bool busy() const { return m_loading; }
    QString status() const { return m_status; }
    QString kind() const { return m_kind; }
    QStringList categories() const { return m_categories; }
    QString category() const { return m_category; }
    void setCategory(const QString &category);
    QString search() const { return m_search; }
    void setSearch(const QString &search);
    QString sort() const { return m_sort; }
    void setSort(const QString &sort);
    QString genre() const { return m_genre; }
    void setGenre(const QString &genre);
    QVariantList genres() const { return genreList(m_genreCounts); }
    bool hideAdult() const { return m_hideAdult; }
    void setHideAdult(bool hide);
    int count() const { return int(m_visible.size()); }

    // Soort kiezen; haalt de lijst op als die er nog niet is of ouder is dan twaalf uur
    Q_INVOKABLE void open(const QString &kind);
    Q_INVOKABLE void reload();
    Q_INVOKABLE QVariantMap itemAt(int row) const;
    // Rij op het overzicht: de nieuwste titels van een categorie ("Alles" = van alles, "Verder kijken" = laatst bekeken)
    Q_INVOKABLE QVariantList rowItems(const QString &category, int limit) const;
    // Zoeken in films en series die al geladen zijn (zoekscherm); prepare() laadt ze alvast
    Q_INVOKABLE QVariantList searchAll(const QString &query, int limit = 12) const;
    Q_INVOKABLE void prepare();
    // Genres (eigen vaste lijst, los van taal en schrijfwijze van de aanbieder); LibraryScreen zet ze naast de eigen bestanden
    Q_INVOKABLE QVariantList allGenres() const;                      // van alles van deze soort, zoals genres
    Q_INVOKABLE static QStringList genreKeys(const QString &text);   // "Action & Adventure" -> Actie, Avontuur
    Q_INVOKABLE QVariantList genreItems(const QString &genre, const QString &search = {}) const;
    Q_INVOKABLE int genreCount(const QString &genre) const;
    // Achtergrond van de startpagina (showcase.cpp): pas toegevoegd, films en series om en om, nooit titels voor volwassenen
    QVariantList newest(int limit) const;
    // Aanbevolen (ratings.cpp): films en series die het best bij de smaak passen (taste: -1 tot 1 per genretekst), nog niet
    // begonnen of gezien, nooit voor volwassenen. Titels uit de categorieën in liked gaan voor
    QVariantList bestFor(const std::function<double(const QString &)> &taste, const QSet<QString> &liked,
                         const std::function<bool(const QVariantMap &)> &wanted, int limit) const;
    bool hasAccount(const QString &id) const;
    void details(const QVariantMap &item, const std::function<void(const QVariantMap &)> &done);

    // Beschrijving, cast en (bij series) afleveringen; antwoord via detailsReady
    Q_INVOKABLE void loadDetails(const QVariantMap &item);
    // Adres van een film (episode leeg) of aflevering
    Q_INVOKABLE QString streamUrl(const QVariantMap &item, const QVariantMap &episode = {}) const;

    // Verder kijken: plek in seconden
    Q_INVOKABLE void savePosition(const QVariantMap &item, const QVariantMap &episode, double seconds, double duration);
    // { position, duration, episode (id), code } of leeg
    Q_INVOKABLE QVariantMap progressFor(const QVariantMap &item) const;
    // Uit Verder kijken halen; de plek is dan ook weg
    Q_INVOKABLE void forget(const QVariantMap &item);
    // 4.29: voor de rij op het startscherm, nieuwste eerst: { item, when, position, duration, code, next, fresh }
    QVariantList resumeItems(int limit) const;

    // 4.29: gezien, per film (episode leeg) of aflevering
    Q_PROPERTY(int watchRevision READ watchRevision NOTIFY watchChanged)
    int watchRevision() const { return m_watchRevision; }
    Q_INVOKABLE bool isSeen(const QVariantMap &item, const QString &episode = {}) const;
    Q_INVOKABLE void setSeen(const QVariantMap &item, const QStringList &episodes, bool seen);

    // 4.29: series volgen; checkFollowed() vraagt hooguit om de zes uur per serie of er iets bij is
    Q_INVOKABLE bool follows(const QVariantMap &item) const;
    Q_INVOKABLE bool toggleFollow(const QVariantMap &item);          // true = wordt nu gevolgd
    Q_INVOKABLE QStringList freshCodes(const QVariantMap &item) const;
    Q_INVOKABLE void clearFresh(const QVariantMap &item);            // titel geopend (met de afleveringen erbij)
    void dismissFresh(const QVariantMap &item);                      // melding uit de rij op het startscherm
    Q_INVOKABLE void checkFollowed(bool now = false);

    // 4.29: verder op een andere pc (watchsync.cpp): plekken en vinkjes, zonder adressen of inloggegevens
    QJsonObject exportState() const;
    void mergeState(const QJsonObject &state);
    Q_INVOKABLE static bool selfTest();

Q_SIGNALS:
    void availableChanged();
    void statusChanged();
    void filterChanged();
    void categoriesChanged();
    void countChanged();
    void loaded(const QString &kind);
    void detailsReady(const QVariantMap &item);
    void watchChanged();
    void newEpisodes(const QVariantMap &item, const QStringList &codes);

private:
    struct Item {
        QString account;     // kenmerk van het abonnement (geen inloggegevens)
        QString id;
        QString title;
        QString poster;
        QString category;
        QString ext;
        int year = 0;
        double rating = 0;
        qint64 added = 0;
        bool adult = false;
        quint32 genres = 0;  // bits uit de vaste lijst in vod.cpp; 0 = onbekend
    };
    struct Account {
        QString id;
        QString server;
        QString user;
        QString password;
        QString name;
    };
    struct Library {
        QList<Item> items;
        qint64 loadedAt = 0;   // seconden; 0 = nog niet
    };

    QList<Account> accounts() const;
    static QList<Item> parseList(const QString &kind, const QString &account, const QByteArray &categories, const QByteArray &list);
    static QVariantMap parseDetails(const QString &kind, const QByteArray &data);
    static QString itemKey(const QString &kind, const QString &account, const QString &id) { return kind + QLatin1Char('/') + account + QLatin1Char('/') + id; }
    static QVariantList genreList(const QHash<int, int> &counts);
    static void countGenres(const Item &item, QHash<int, int> &counts);
    QList<int> genreRows(const QString &genre, const QString &search) const;
    QVariantMap toMap(const QString &kind, const Item &item) const;
    void fetch(const QString &kind);
    void fetchNext();
    void finishFetch();
    void applyFilter();
    void rebuildCategories();
    void setStatus(const QString &status, bool busy);
    QString cacheFile(const QString &kind) const;
    void saveCache(const QString &kind) const;
    bool loadCache(const QString &kind);
    void saveProgress();
    void saveSeen();
    void saveFollow();
    void changed();
    QJsonObject going(const QString &key) const;     // plek van een titel; leeg als hij uit Verder kijken is
    void dropProgress(const QString &key);
    QVariantMap known(const QString &key, const QJsonObject &snapshot) const;
    void checkNext();

    QString m_dataDir;
    IptvModel *m_iptv;
    QNetworkAccessManager m_network;
    QHash<QString, Library> m_libraries;    // per soort
    QList<int> m_visible;
    QStringList m_categories;
    QString m_kind = QStringLiteral("movie");
    QString m_category;
    QString m_search;
    QString m_genre;
    QHash<int, int> m_genreCounts;          // plek in de vaste lijst (-1 = onbekend) -> aantal titels
    QString m_sort = QStringLiteral("added");
    bool m_hideAdult = false;

    bool m_loading = false;
    QString m_status;
    QString m_fetchKind;
    QStringList m_fetchQueue;               // soorten die hierna nog aan de beurt zijn
    QList<Account> m_fetchAccounts;
    QList<Item> m_fetched;
    int m_failed = 0;
    int m_run = 0;
    int m_parseRun = 0;
    QStringList m_accountIds;
    QFutureWatcher<QList<Item>> m_watcher;
    QString m_detailKey;
    QJsonObject m_progress;                 // titel -> plek; verwijderd = { gone, when }
    QJsonObject m_seen;                     // titel -> { aflevering of "": tijd }, negatief = vinkje weggehaald
    QJsonObject m_follow;                   // titel -> { item, known, fresh, checked }
    QStringList m_checkQueue;
    int m_watchRevision = 0;
};
