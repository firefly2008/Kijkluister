// Podcasts (4.24): rij "Mijn podcasts" bij Luisteren. Elke tegel is een podcast (RSS-feed) die je
// zelf toevoegt; zoeken gaat via de openbare zoekdienst van Apple Podcasts (geen sleutel nodig),
// of plak/typ zelf een RSS-adres. Afleveringen spelen in Kijkluister (PodcastScreen.qml) en
// Kijkluister onthoudt per aflevering waar je was (verder luisteren).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QNetworkAccessManager>
#include <QVariantList>

class PodcastModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)
    Q_PROPERTY(QVariantList results READ results NOTIFY resultsChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY resultsChanged)
    Q_PROPERTY(QVariantList episodes READ episodes NOTIFY episodesChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY episodesChanged)
    Q_PROPERTY(QString episodesError READ episodesError NOTIFY episodesChanged)

public:
    enum Roles { NameRole = Qt::UserRole + 1, IconRole, AccentRole, PathRole };
    explicit PodcastModel(const QString &dataDir, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_feeds.size()) + 1; }   // + tegel "Podcast toevoegen"
    int revision() const { return m_revision; }
    QVariantList results() const { return m_results; }
    bool searching() const { return m_searching; }
    QVariantList episodes() const { return m_episodes; }
    bool loading() const { return m_loading; }
    QString episodesError() const { return m_error; }

    Q_INVOKABLE QString nameAt(int row) const;
    Q_INVOKABLE QString iconAt(int row) const;
    Q_INVOKABLE QString accentAt(int) const { return QStringLiteral("#4a2c6b"); }
    Q_INVOKABLE QString pathAt(int row) const;
    Q_INVOKABLE QString subtitleAt(int row) const;
    Q_INVOKABLE QString feedUrlAt(int row) const;
    Q_INVOKABLE bool isAddTile(int row) const { return row == int(m_feeds.size()); }
    Q_INVOKABLE bool hasCustomIcon(int) const { return false; }
    Q_INVOKABLE void move(int from, int to);
    Q_INVOKABLE bool launch(int row);

    // Zoeken (Apple Podcasts, Nederland) -> results: [{ title, author, feedUrl, image }]
    Q_INVOKABLE void search(const QString &query);
    Q_INVOKABLE bool addResult(int index);
    Q_INVOKABLE bool addFeed(const QString &url, const QString &title = {}, const QString &image = {});
    Q_INVOKABLE void remove(int row);

    // Afleveringen van een podcast ophalen -> episodes: [{ title, url, date, duration, description, image, position, played }]
    Q_INVOKABLE void loadEpisodes(int row);
    // Verder luisteren: positie per aflevering (ms); played = helemaal beluisterd
    Q_INVOKABLE qint64 position(const QString &episodeUrl) const;
    Q_INVOKABLE void savePosition(const QString &episodeUrl, qint64 ms, qint64 durationMs);

Q_SIGNALS:
    void countChanged();
    void revisionChanged();
    void resultsChanged();
    void episodesChanged();
    void openRequested(int row);
    void addRequested();

private:
    struct Feed {
        QString url;
        QString title;
        QString image;
        QString author;
    };
    void save() const;
    QVariantList parseFeed(int row, const QByteArray &xml);
    bool allowedUrl(const QUrl &url) const;
    QNetworkAccessManager m_network;
    QList<Feed> m_feeds;
    QVariantList m_results;
    QVariantList m_episodes;
    QHash<QString, QPair<qint64, bool>> m_positions;   // aflevering -> (ms, beluisterd)
    bool m_searching = false;
    bool m_loading = false;
    QString m_error;
    int m_revision = 0;
    int m_episodesRequest = 0;
};
