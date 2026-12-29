// Eigen muziek (4.30): albums en artiesten uit de mappen met muziek op deze pc of op een NAS.
// Zonder keuze is dat de map Muziek van Windows. De lijst staat in music.json, hoezen in de map music-covers;
// bij opnieuw kijken worden alleen nieuwe en gewijzigde bestanden gelezen. Er gaat niets naar internet.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QHash>
#include <QObject>
#include <QSettings>
#include <QUrl>
#include <QVariantList>

#include <atomic>
#include <memory>

class MusicLibrary : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList albums READ albums NOTIFY changed)     // [{ key, title, artist, year, cover, count }], op artiest en jaar
    Q_PROPERTY(QVariantList artists READ artists NOTIFY changed)   // [{ title, cover, count (albums) }]
    Q_PROPERTY(int trackCount READ trackCount NOTIFY changed)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanChanged)
    Q_PROPERTY(int found READ found NOTIFY scanChanged)
    Q_PROPERTY(QStringList folders READ folders NOTIFY foldersChanged)

public:
    struct Track {
        QString path;
        qint64 size = 0, modified = 0;
        QString title, artist, albumArtist, album, year, cover;
        int track = 0, disc = 0;
    };

    explicit MusicLibrary(const QString &dataDir, QObject *parent = nullptr);
    ~MusicLibrary() override;

    QVariantList albums() const { return m_albums; }
    QVariantList artists() const { return m_artists; }
    int trackCount() const { return int(m_tracks.size()); }
    bool scanning() const { return m_work != nullptr; }
    int found() const { return m_found; }
    QStringList folders() const;

    Q_INVOKABLE void addFolder(const QUrl &folder);
    Q_INVOKABLE void removeFolder(const QString &folder);
    Q_INVOKABLE void open();                 // lijst laden en kijken of er iets nieuws is
    Q_INVOKABLE void scan();
    // Nummers: [{ url, title, artist, album, cover, track }]
    Q_INVOKABLE QVariantList tracksOf(const QString &albumKey) const;
    Q_INVOKABLE QVariantList tracksBy(const QString &artist) const;
    Q_INVOKABLE QVariantList allTracks() const;
    Q_INVOKABLE QVariantList albumsBy(const QString &artist) const;

Q_SIGNALS:
    void changed();
    void scanChanged();
    void foldersChanged();

private:
    struct Work {
        std::atomic<bool> stop{false};
        std::atomic<int> found{0};
        QHash<QString, Track> known;
        QStringList folders;
        QString coverDir;
    };
    static QList<Track> collect(const std::shared_ptr<Work> &work, bool *complete);
    void finished(const std::shared_ptr<Work> &work, const QList<Track> &tracks, bool complete);
    void rebuild();
    void load();
    void save() const;
    QVariantMap toMap(const Track &track) const;

    QString m_dataDir;
    QSettings m_settings;
    QList<Track> m_tracks;                   // op album, schijf en nummer
    QHash<QString, QList<int>> m_byAlbum;
    QVariantList m_albums, m_artists;
    std::shared_ptr<Work> m_work;
    int m_found = 0;
    bool m_loaded = false;
};
