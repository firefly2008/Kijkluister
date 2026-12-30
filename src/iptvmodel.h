// Live tv (IPTV): zenders uit M3U-afspeellijsten (link of bestand) en Xtream
// Codes-accounts, met groepen, favorieten en zoeken.
//
// Gebaseerd op open-tv van Fredolx (https://github.com/Fredolx/open-tv, GPL-2.0):
// dezelfde manier van M3U-regels lezen (tvg-name, tvg-id, tvg-logo, group-title,
// naam na de komma) en dezelfde Xtream-aanroepen (player_api.php, get_live_categories,
// get_live_streams, stream-adres server/live/gebruiker/wachtwoord/id.ts).
// open-tv speelt af met mpv; hier gebeurt dat in Bigscreen zelf (Qt Multimedia).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QFutureWatcher>
#include <QHash>
#include <QColor>
#include <QNetworkAccessManager>
#include <QSet>
#include <QSettings>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <functional>

class Ratings;

class IptvModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY channelsChanged)
    Q_PROPERTY(QStringList groups READ groups NOTIFY channelsChanged)
    Q_PROPERTY(QString group READ group WRITE setGroup NOTIFY filterChanged)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY filterChanged)
    Q_PROPERTY(QVariantList sources READ sources NOTIFY sourcesChanged)
    // Eigen gidsadressen (XMLTV-links, .xml of .xml.gz), voor alle zenders
    Q_PROPERTY(QStringList extraEpgUrls READ extraEpgUrls WRITE setExtraEpgUrls NOTIFY sourcesChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY statusChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    // Gids (EPG): telt op bij nieuwe gegevens, zodat QML opnieuw opvraagt
    Q_PROPERTY(int epgRevision READ epgRevision NOTIFY epgChanged)
    Q_PROPERTY(QString epgStatus READ epgStatus NOTIFY epgChanged)
    // 4.4: herinneringen en series opnemen
    Q_PROPERTY(QVariantList reminders READ reminders NOTIFY remindersChanged)
    Q_PROPERTY(QVariantList seriesRules READ seriesRules NOTIFY seriesChanged)
    // 4.25: eigen zenderlijst (Favorieten, in eigen volgorde en met eigen nummers) en aanbevelingen
    Q_PROPERTY(int favoriteCount READ favoriteCount NOTIFY favoritesChanged)
    // Zenderbeheer (iptvmanage.cpp): telt op als er iets aan categorieën, uitgezette zenders of testuitslagen verandert
    Q_PROPERTY(int manageRevision READ manageRevision NOTIFY manageChanged)
    Q_PROPERTY(QString groupSort READ groupSort WRITE setGroupSort NOTIFY manageChanged)
    Q_PROPERTY(bool bestFirst READ bestFirst WRITE setBestFirst NOTIFY manageChanged)
    Q_PROPERTY(bool recommendEnabled READ recommendEnabled WRITE setRecommendEnabled NOTIFY historyChanged)

public:
    enum Roles { NameRole = Qt::UserRole + 1, IconRole, AccentRole, GroupRole, UrlRole, FavoriteRole, NumberRole, QualityRole, DeadRole };

    IptvModel(const QString &dataDir, QObject *parent = nullptr);
    ~IptvModel() override;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_visible.size(); }
    int totalCount() const { return m_all.size(); }
    QStringList groups() const { return m_groups; }
    QString group() const { return m_group; }
    void setGroup(const QString &group);
    QString search() const { return m_search; }
    void setSearch(const QString &search);
    QVariantList sources() const { return m_sources; }
    bool busy() const { return m_busy; }
    QString status() const { return m_status; }

    // type: "m3u-url", "m3u-file" of "xtream"
    // Gratis, openbaar beschikbare zenders (iptv-org) toevoegen als ze er nog niet zijn
    Q_INVOKABLE int addFreeSources(bool includeNews = false);
    QStringList extraEpgUrls() const { return m_extraEpgUrls; }
    void setExtraEpgUrls(const QStringList &urls);
    // Gids voor de gratis zenders, elke nacht gemaakt door de workflow "Tv-gids" in de Kijkluister-repo
    static QString freeGuideUrl();
    void addFreeSourcesOnce();
    Q_INVOKABLE bool addSource(const QString &type, const QString &name, const QString &url,
                               const QString &user, const QString &password);
    Q_INVOKABLE void removeSource(int index);
    Q_INVOKABLE void reload();
    Q_INVOKABLE void toggleFavorite(int row);
    Q_INVOKABLE bool isFavorite(int row) const;
    Q_INVOKABLE QVariantMap channelAt(int row) const;
    Q_INVOKABLE bool openExternal(int row);
    Q_INVOKABLE bool openAddress(const QString &url);     // film van de aanbieder, via streamproxy.cpp
    // NPO- en RTL-zenders (live kijken op de site van de omroep)
    Q_INVOKABLE bool isWebChannel(int row) const;
    Q_INVOKABLE bool openWeb(int row);
    static QString nlGuideUrl();
    // Tv-gidsen per land (iptvcountries.cpp): [{ code, name, on, chosen, channels }]
    Q_INVOKABLE QVariantList guideCountries() const;
    Q_INVOKABLE void setGuideCountry(const QString &code, bool enabled);
    Q_INVOKABLE void setAllGuideCountries(const QString &mode);     // "auto", "all" of "none"
    Q_INVOKABLE static bool selfTestCountries();
    Q_INVOKABLE QString localPath(const QUrl &url) const;

    // Gids: wat er nu en straks op een zender is, en het hele overzicht
    int epgRevision() const { return m_epgRevision; }
    QString epgStatus() const { return m_epgStatus; }
    Q_INVOKABLE QVariantMap nowNext(int row) const;
    // withPast: ook wat al geweest is, zover de aanbieder het bewaart (terugkijken)
    Q_INVOKABLE QVariantList guide(int row, bool withPast = false) const;
    Q_INVOKABLE void requestEpg(int row);   // Xtream: gids van deze zender ophalen
    Q_INVOKABLE void reloadEpg();
    // Zoeken over alle zenders en de tv-gids (voor het zoekscherm)
    Q_INVOKABLE QVariantList searchAll(const QString &query, int limit = 30) const;
    // Groep "Alle zenders" kiezen en de rij van deze zender teruggeven (-1 = niet gevonden)
    Q_INVOKABLE int showChannel(const QString &url);

    // Gidsraster: zenders first..first+count uit de huidige lijst met hun programma's tussen from en until
    // [{ row, name, logo, url, programmes: [{ title, startSecs, stopSecs, start, stop, description, isNow }] }]
    Q_INVOKABLE QVariantList guideGrid(int first, int count, double from, double until) const;
    // Favoriete zenders met wat er nu speelt (rij "Nu op tv")
    // [{ url, name, logo, title, time, progress }]
    Q_INVOKABLE QVariantList favoritesNow(int limit = 12) const;
    // Rij van een zender in de huidige lijst (-1 = niet in deze lijst)
    Q_INVOKABLE int rowOf(const QString &url) const;

    // Herinneringen: melding 2 minuten voor het begin (signaal reminderDue)
    QVariantList reminders() const { return m_reminders; }
    Q_INVOKABLE bool isReminder(const QString &url, double start) const;
    // Zenderlogo's die niet laden: onthouden en deze sessie niet opnieuw proberen
    Q_INVOKABLE QString logoSource(const QString &url) const { return m_badLogos.contains(url) ? QString() : url; }
    Q_INVOKABLE void markLogoFailed(const QString &url) { if (!url.isEmpty()) m_badLogos.insert(url); }
    Q_INVOKABLE void toggleReminder(const QString &channel, const QString &url, const QString &logo, const QString &title, double start);
    Q_INVOKABLE void checkReminders();

    // Serie opnemen: alle uitzendingen met deze titel op deze zender (via signaal seriesEpisode → recorder)
    QVariantList seriesRules() const { return m_seriesRules; }
    Q_INVOKABLE bool isSeries(const QString &url, const QString &title) const;
    Q_INVOKABLE void toggleSeries(const QString &channel, const QString &url, const QString &title);
    Q_INVOKABLE void planSeries();

    // --- 4.25: begin gemist en terugkijken (iptvcatchup.cpp) ---
    // Hoeveel dagen de aanbieder deze zender bewaart (0 = geen archief)
    Q_INVOKABLE int archiveDays(const QString &url) const;
    // Adres om een uitzending vanaf `from` af te spelen; variant 1 = tweede schrijfwijze (Xtream). Leeg = kan niet.
    Q_INVOKABLE QString replayUrl(const QString &url, double from, double stop, int variant = 0) const;
    // Stapgrootte van het archief in seconden (Xtream telt in hele minuten)
    Q_INVOKABLE int replayStep(const QString &url) const;
    // Sjabloon uit een M3U-lijst (catchup-source) invullen; los te testen
    static QString fillCatchup(const QString &templ, qint64 start, qint64 stop, qint64 now);
    Q_INVOKABLE static bool selfTestCatchup();

    // --- 4.25: eigen zenderlijst met nummers ---
    int favoriteCount() const { return int(m_favNumbers.size()); }
    Q_INVOKABLE bool isFavoriteUrl(const QString &url) const { return m_favorites.contains(url); }
    Q_INVOKABLE void moveFavorite(const QString &url, int number);   // 1 = vooraan
    // Zender bij een getypt nummer: eigen lijst eerst, daarna de huidige lijst (vanaf numberOffset)
    Q_INVOKABLE QString nameForNumber(int number) const;
    Q_INVOKABLE QString urlForNumber(int number) const { return m_favNumbers.key(number); }   // alleen de eigen lijst
    Q_INVOKABLE int rowForNumber(int number);

    // --- 4.25: aanbevelingen (iptvrecommend.cpp) ---
    bool recommendEnabled() const;
    void setRecommendEnabled(bool on);
    Q_INVOKABLE void noteWatching(const QString &url, int seconds);
    Q_INVOKABLE void clearHistory();
    // [{ title, channel, url, logo, startSecs, stopSecs, isNow, time, reason }]
    Q_INVOKABLE QVariantList recommendations(int limit = 12) const;
    // Duimen bij films en series tellen mee (4.26, zie ratings.h)
    void setRatings(const Ratings *ratings) { m_ratings = ratings; }
    // Kijklijst (4.25): titel zonder afleveringsnummer, en per titel de beste uitzending (titel -> zender)
    static QString titleKey(const QString &title);
    QHash<QString, QVariantMap> airings(const QHash<QString, QString> &wanted) const;

    // --- 4.27.1: reservezender en extra regels uit M3U-lijsten (iptvreserve.cpp) ---
    // Dezelfde zender op een ander adres, het liefst van een andere bron; tried = al geprobeerde adressen.
    // {} = geen; anders zoals channelAt, met source = naam van de bron
    // 4.29: dezelfde zender bij een dienst: [{ service, url, direct }]; direct = meteen die zender (iptvalternatives.cpp)
    static QVariantList alternativesFor(const QString &name, const QString &epgId);
    Q_INVOKABLE QVariantList alternativesForUrl(const QString &url) const;
    Q_INVOKABLE static bool selfTestAlternatives();
    Q_INVOKABLE QVariantMap reserveFor(const QString &url, const QStringList &tried, bool hideAdult = false) const;
    // Heeft deze zender een eigen User-Agent of andere koppen nodig? Dan kijken via de doorgifte.
    Q_INVOKABLE bool hasOptions(const QString &url) const;
    // Adres uit het archief van dezelfde zender: zelfde koppen. Geeft het adres terug.
    Q_INVOKABLE QString shareOptions(const QString &url, const QString &archive) const;
    Q_INVOKABLE static bool selfTestReserve();

    // --- Zenderbeheer (iptvmanage.cpp) ---
    int manageRevision() const { return m_manageRevision; }
    // Volgorde van de categorieën: "provider" (zoals de aanbieder), "alpha" of "own"
    QString groupSort() const { return m_groupSort; }
    void setGroupSort(const QString &sort);
    // Van dezelfde zender de beste kwaliteit bovenaan
    bool bestFirst() const { return m_bestFirst; }
    void setBestFirst(bool on);
    // Alle categorieën, ook de verborgen: [{ name, count, hidden }]
    Q_INVOKABLE QVariantList groupRows(const QString &filter = {}) const;
    Q_INVOKABLE int hiddenGroupCount() const { return int(m_hiddenGroups.size()); }
    Q_INVOKABLE static bool isFixedGroup(const QString &group);
    Q_INVOKABLE void setGroupsHidden(const QStringList &names, bool hidden);
    // delta = plaatsen omhoog (-) of omlaag (+), 0 = helemaal bovenaan; skipHidden: verborgen categorieën tellen niet mee
    Q_INVOKABLE void moveGroup(const QString &name, int delta, bool skipHidden = false);
    // "ES | LALIGA VIP" -> "ES"; leeg = geen voorvoegsel
    // 4.33, voor filmguide.cpp: [{ title, year, startSecs, stopSecs, start, stop, channel, url, logo, web, overview, sure }]
    QVariantList filmBroadcasts() const;
    static bool selfTestFilms();
    Q_INVOKABLE static QString groupPrefix(const QString &group);
    Q_INVOKABLE QStringList groupsWithPrefix(const QString &prefix) const;

    // Uitslag van een test (channeltest.cpp) of van gewoon kijken
    enum State { Unknown, Works, Dead, Refused };
    struct TestItem { QString url; QString name; };
    // scope: "group" (met naam), "favorites", "all" (alles wat niet verborgen of uitgezet is) of "off"
    QList<TestItem> testItems(const QString &scope, const QString &group) const;
    void setChannelState(const QString &url, State state, int height);
    void statesReady();                    // na een test: bewaren en de lijst opnieuw ordenen
    Q_INVOKABLE void noteWorking(const QString &url, int height);
    // Dode zenders die nog aan staan (favorieten nooit), en wat er uit staat: [{ name, group, url }]
    Q_INVOKABLE QVariantList deadChannels() const;
    Q_INVOKABLE QVariantList offChannels() const;
    Q_INVOKABLE void setChannelsOff(const QStringList &urls, bool off);
    Q_INVOKABLE QString qualityOf(const QString &url) const;
    static int heightFromName(const QString &name);
    static QString qualityLabel(int height);

    // Gids zelf koppelen: zenders uit de geladen gidsen, de meest waarschijnlijke eerst: [{ id, name, now, chosen }]
    Q_INVOKABLE QVariantList guideChoices(const QString &url, const QString &query, int limit = 60) const;
    // "" = automatisch, "-" = geen gids. Geldt ook voor de andere versies van deze zender; geeft terug voor hoeveel in totaal
    Q_INVOKABLE int setGuideLink(const QString &url, const QString &guideId);
    Q_INVOKABLE QString guideLink(const QString &url) const { return m_guideLinks.value(url).toString(); }
    Q_INVOKABLE static bool selfTestManage();

    // Zenders zelf bewerken (iptvedit.cpp): naam, categorie en logo. Leeg = zoals de aanbieder het doorgeeft.
    // Naam en categorie van zenders voor volwassenen staan vast, anders is het kinderslot te omzeilen.
    Q_INVOKABLE bool canRename(const QString &url) const;
    Q_INVOKABLE bool isEdited(const QString &url) const { return m_edits.contains(url) || m_guideLinks.contains(url); }
    Q_INVOKABLE bool setChannelName(const QString &url, const QString &name);
    Q_INVOKABLE bool setChannelGroup(const QString &url, const QString &group);
    Q_INVOKABLE bool setChannelLogo(const QString &url, const QString &address);     // http(s)
    Q_INVOKABLE bool setChannelLogoFile(const QString &url, const QUrl &file);       // afbeelding van deze pc
    Q_INVOKABLE void resetChannel(const QString &url);
    // Logo's uit alle lijsten en gidsen, de best passende eerst: [{ name, logo }]
    Q_INVOKABLE QVariantList logoChoices(const QString &url, const QString &query, int limit = 60) const;
    // Eigen volgorde binnen een categorie; geeft de nieuwe rij terug (-1 = kan hier niet)
    Q_INVOKABLE bool canMoveChannels() const;
    Q_INVOKABLE int moveChannel(int row, int delta);
    Q_INVOKABLE void saveChannelOrder();
    Q_INVOKABLE bool hasChannelOrder(const QString &group) const { return m_channelOrder.contains(group); }
    Q_INVOKABLE void resetChannelOrder(const QString &group);

    // --- 4.25: zenderlijst voor de telefoon of een andere pc (zonder adressen: die bevatten inloggegevens) ---
    Q_INVOKABLE static QString channelId(const QString &url);
    QVariantList channelList(const QString &query, const QString &group, int limit, bool hideAdult) const;
    QString urlForId(const QString &id) const;
    Q_INVOKABLE QString nameForUrl(const QString &url) const;

Q_SIGNALS:
    void countChanged();
    void channelsChanged();
    void filterChanged();
    void sourcesChanged();
    void statusChanged();
    void epgChanged();
    void remindersChanged();
    void favoritesChanged();
    void historyChanged();
    void seriesChanged();
    void manageChanged();
    void reminderDue(const QVariantMap &reminder);
    void seriesEpisode(const QString &channel, const QString &url, const QString &title, qint64 start, qint64 stop);

private:
    struct Channel {
        QString name;
        QString logo;
        QString group;
        QString url;
        QString epgId;       // tvg-id (M3U) of epg_channel_id (Xtream)
        int xtreamSource = -1;
        QString streamId;
        // Terugkijken: soort (default, append, shift, flussonic, xc), sjabloon (xc: tijdzone van de server), dagen
        QString catchup;
        QString catchupSource;
        int catchupDays = 0;
        int source = -1;     // plaats in m_sources
        QString options;     // extra HTTP-koppen uit de lijst (streamoptions.h)
        bool builtin = false;      // regionaal, NPO of RTL: zit in Kijkluister zelf
        bool edited = false;
        QString ownerName, ownerGroup, ownerLogo;   // zoals de aanbieder het doorgeeft, als edited
        // Naam om te vergelijken met gidsen en andere zenders: die van de aanbieder, ook na hernoemen
        const QString &matchName() const { return edited ? ownerName : name; }
        mutable QString version;   // versionKey(), pas uitgerekend als het nodig is
        mutable QString country;   // guideCountry(), idem
    };
    struct Programme {
        qint64 start = 0;    // seconden sinds 1970 (UTC)
        qint64 stop = 0;
        QString title;
        QString description;
        QString category;
    };
    struct GuideChannel {
        QString name;
        QString match;       // guideName(name)
        QString now;         // wat er bij het laden op was
        qint64 nowStop = 0;
        QString icon;
    };
    struct ChannelState {
        State state = Unknown;
        int height = 0;      // gemeten beeldhoogte, 0 = niet gemeten
        qint64 when = 0;
    };
    struct EpgData {
        QHash<QString, GuideChannel> channels;       // alles wat in de gidsen staat (om zelf te koppelen)
        QHash<QString, QList<Programme>> programmes; // per gids-id, op tijd gesorteerd
        // guideName -> gids-id; uit een gids van een land staat het land ervoor ("se/svt1")
        QHash<QString, QString> names;
    };
    struct GuideFile {
        QString url;
        QStringList countries;   // leeg = gids van de aanbieder of een eigen adres
        QByteArray data;
    };

    QString epgKey(const Channel &c) const;
    const QList<Programme> *programmesFor(const Channel &c) const;
    void downloadNextEpg();
    void finishEpgDownload();
    void saveEpgCache() const;
    bool loadEpgCache();
    static EpgData parseXmltv(const QList<GuideFile> &files, const QSet<QString> &wanted, const QHash<QString, int> &archive);
    void mergePastProgrammes(const EpgData &old);
    static bool canReplay(const Channel &c, const Programme &p, qint64 now);
    static void readCatchup(Channel &c, const QString &info, const QString &header);
    void fetchXtreamInfo(const QUrl &server, const QString &user, const QString &password, std::function<void(const QString &timezone)> done);
    void linkXtreamArchive(const QString &server, const QString &user, const QString &password, int from, std::function<void()> done);
    void rebuildFavorites();
    void saveFavorites();
    int numberFor(int row) const;
    int numberOffset() const;
    QString historyFile() const;
    void loadHistory();
    void saveHistory() const;
    static void sortAndTrim(EpgData &data);
    static bool sameChannel(const Channel &a, const Channel &b);
    void registerOptions() const;
    static int filmKind(const QString &category, const QString &description, int minutes, bool filmChannel, QString &title, int &year);
    static QString countryOf(const QString &name, const QString &epgId);
    static const QString &versionKey(const Channel &c);
    bool offered(const Channel &c) const;      // niet uitgezet en niet in een verborgen categorie
    bool isOff(const Channel &c) const { return m_off.contains(c.url) && !m_favorites.contains(c.url); }
    int heightOf(const Channel &c) const;
    void orderVersions(QList<int> &rows) const;
    QStringList orderedGroups() const;
    void applyGroups();
    void manageTouched();
    void loadManage();
    void applyEdit(Channel &c) const;
    void countGroups();
    void setEdit(const QString &url, const QString &key, const QString &value);
    void editsChanged();
    static int matchScore(const QString &own, const QString &other);
    void saveStates() const;

    void loadNext();
    void finishLoading();
    void parseM3u(const QByteArray &data);
    void loadXtream(const QVariantMap &source);
    void applyFilter();
    void rebuildGroups();
    void saveCache() const;
    void loadCache();
    void setStatus(const QString &status, bool busy);
    QString sourceLabel(const QVariantMap &source) const;

    QString m_dataDir;
    QSettings m_settings;
    QNetworkAccessManager m_network;
    QVariantList m_sources;
    QList<Channel> m_all;
    QList<Channel> m_loading;
    QList<int> m_visible;
    QStringList m_groups;                   // wat links in beeld staat
    QStringList m_allGroups;                // volgorde van de aanbieder, zonder Favorieten en Alle zenders
    QHash<QString, int> m_groupCounts;
    QSet<QString> m_hiddenGroups;
    QStringList m_groupOrder;
    QString m_groupSort;
    bool m_bestFirst = true;
    QSet<QString> m_off;                    // adressen van uitgezette zenders
    QHash<QString, ChannelState> m_states;
    QVariantMap m_guideLinks;               // adres -> gids-id, "-" = geen gids
    QVariantMap m_edits;                    // adres -> { name, group, logo }
    QHash<QString, QStringList> m_channelOrder;   // categorie -> kenmerken (channelId) in eigen volgorde
    int m_manageRevision = 0;
    QSet<QString> m_favorites;
    QStringList m_favoriteOrder;            // eigen volgorde
    QHash<QString, int> m_favNumbers;       // adres -> nummer (alleen zenders die er nu zijn)
    const Ratings *m_ratings = nullptr;
    QVariantMap m_history;                  // titels, soorten en zenders met kijktijd
    QSet<QString> m_badLogos;
    QString m_group;
    QString m_search;
    int m_loadIndex = -1;
    QStringList m_errors;
    bool m_busy = false;
    QString m_status;

    QStringList m_epgUrls;
    QStringList m_extraEpgUrls;
    bool m_groupChosen = false;
    int m_epgFailures = 0;
    QHash<QString, QString> m_epgBase;   // gids-id zonder "@SD"/"@HD" (klein) -> gids-id
    void rebuildEpgIndex();
    QStringList m_loadingEpgUrls;
    QList<GuideFile> m_epgFiles;
    static const QString &guideCountry(const Channel &c);
    void countCountries();                   // na elke nieuwe zenderlijst of keuze
    QList<GuideFile> guideFiles() const;
    QHash<QString, int> m_countryCounts;     // land -> aantal zenders
    QSet<QString> m_activeCountries;
    QHash<QString, QString> m_epgAny;        // naam -> gids-id als maar één land die naam kent
    int m_epgIndex = -1;
    EpgData m_epg;
    QSet<QString> m_shortEpgRequested;
    QFutureWatcher<EpgData> m_epgWatcher;
    int m_epgRevision = 0;
    QString m_epgStatus;
    bool m_epgBusy = false;
    bool m_epgAgain = false;      // tijdens het laden kwam er een andere zenderlijst: daarna nog een keer
    QVariantList m_reminders;
    QVariantList m_seriesRules;
    const Channel *channelByUrl(const QString &url) const;
};
