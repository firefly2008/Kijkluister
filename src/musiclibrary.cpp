// SPDX-License-Identifier: GPL-2.0-or-later
#include "musiclibrary.h"
#include "musictags.h"

#include <QCollator>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>

#include <algorithm>
#include <thread>

namespace {
constexpr int kMostTracks = 100000;
const QStringList kKinds{QStringLiteral("*.mp3"), QStringLiteral("*.flac"), QStringLiteral("*.m4a"), QStringLiteral("*.aac"), QStringLiteral("*.ogg"),
                         QStringLiteral("*.oga"), QStringLiteral("*.opus"), QStringLiteral("*.wma"), QStringLiteral("*.wav"), QStringLiteral("*.aiff"), QStringLiteral("*.aif")};

QString folderCover(const QString &dir)
{
    for (const QString &name : {QStringLiteral("cover"), QStringLiteral("folder"), QStringLiteral("front"), QStringLiteral("album"), QStringLiteral("AlbumArt*")}) {
        // Windows Media Player zet zijn hoezen er verborgen bij
        const QFileInfoList list = QDir(dir).entryInfoList({name + QStringLiteral(".jpg"), name + QStringLiteral(".jpeg"), name + QStringLiteral(".png")},
                                                           QDir::Files | QDir::Hidden | QDir::System, QDir::Size);
        if (!list.isEmpty()) {
            return list.first().absoluteFilePath();
        }
    }
    return {};
}

// Wat niet in het bestand staat, uit de naam en de mappen halen: Artiest/Album/03 - Titel.mp3
void fromPath(MusicLibrary::Track &t, const QString &root)
{
    const QFileInfo info(t.path);
    const QStringList dirs = QDir(root).relativeFilePath(info.absolutePath()).split(QLatin1Char('/'), Qt::SkipEmptyParts);
    static const QRegularExpression numbered(QStringLiteral(R"(^(?:\d{1,2}[-.])?(\d{1,3})[\s._-]+(.+)$)"));
    static const QRegularExpression disc(QStringLiteral(R"(^(?:cd|disc|disk|schijf)\s*(\d+)$)"), QRegularExpression::CaseInsensitiveOption);
    if (t.title.isEmpty()) {
        const QString base = info.completeBaseName();
        const auto m = numbered.match(base);
        t.title = m.hasMatch() ? m.captured(2) : base;
        t.title.replace(QLatin1Char('_'), QLatin1Char(' '));
        if (m.hasMatch() && !t.track) {
            t.track = m.captured(1).toInt();
        }
    }
    int last = int(dirs.size()) - 1;
    if (last >= 0) {
        if (const auto m = disc.match(dirs.at(last)); m.hasMatch()) {
            t.disc = t.disc ? t.disc : m.captured(1).toInt();
            --last;
        }
    }
    if (t.album.isEmpty() && last >= 0 && dirs.at(last) != QLatin1String(".")) {
        t.album = dirs.at(last);
        if (t.artist.isEmpty() && last >= 1) {
            t.artist = dirs.at(last - 1);
        }
    }
}

QString albumKey(const MusicLibrary::Track &t)
{
    // Zonder albumartiest horen nummers bij elkaar als ze in dezelfde map staan (verzamelalbums)
    const QString by = !t.albumArtist.isEmpty() ? t.albumArtist : QFileInfo(t.path).absolutePath();
    return QString::fromLatin1(QCryptographicHash::hash((t.album + QLatin1Char('\n') + by).toLower().toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
}
}

MusicLibrary::MusicLibrary(const QString &dataDir, QObject *parent)
    : QObject(parent)
    , m_dataDir(dataDir)
    , m_settings(dataDir + QStringLiteral("/settings.ini"), QSettings::IniFormat)
{
}

MusicLibrary::~MusicLibrary()
{
    if (m_work) {
        m_work->stop = true;
    }
}

QStringList MusicLibrary::folders() const
{
    const QStringList own = m_settings.value(QStringLiteral("music/folders")).toStringList();
    if (!own.isEmpty()) {
        return own;
    }
    const QString standard = QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
    return standard.isEmpty() || standard == QDir::homePath() ? QStringList() : QStringList{standard};
}

void MusicLibrary::addFolder(const QUrl &folder)
{
    const QString path = QDir::cleanPath(folder.isLocalFile() ? folder.toLocalFile() : folder.toString());
    if (!QFileInfo(path).isDir()) {
        return;
    }
    QStringList list = folders();
    if (!list.contains(path, Qt::CaseInsensitive)) {
        list << path;
        m_settings.setValue(QStringLiteral("music/folders"), list);
        Q_EMIT foldersChanged();
    }
    scan();
}

void MusicLibrary::removeFolder(const QString &folder)
{
    QStringList list = folders();
    list.removeAll(folder);
    m_settings.setValue(QStringLiteral("music/folders"), list);
    Q_EMIT foldersChanged();
    scan();
}

void MusicLibrary::open()
{
    if (!m_loaded) {
        load();
    }
    if (!m_work) {
        scan();
    }
}

void MusicLibrary::scan()
{
    if (m_work) {
        m_work->stop = true;   // andere mappen: opnieuw beginnen
    }
    auto work = std::make_shared<Work>();
    for (const Track &t : std::as_const(m_tracks)) {
        work->known.insert(t.path, t);
    }
    work->folders = folders();
    work->coverDir = m_dataDir + QStringLiteral("/music-covers");
    m_work = work;
    m_found = 0;
    Q_EMIT scanChanged();
    auto *watch = new QTimer(this);
    connect(watch, &QTimer::timeout, this, [this, watch, work] {
        if (m_work != work) {
            watch->deleteLater();
        } else if (m_found != work->found) {
            m_found = work->found;
            Q_EMIT scanChanged();
        }
    });
    watch->start(500);
    std::thread([self = QPointer<MusicLibrary>(this), work] {
        bool complete = true;
        const QList<Track> tracks = collect(work, &complete);
        QMetaObject::invokeMethod(qApp, [self, work, tracks, complete] {
            if (self) {
                self->finished(work, tracks, complete);
            }
        }, Qt::QueuedConnection);
    }).detach();
}

// Eigen thread: een NAS of slapende schijf mag het scherm niet ophouden
QList<MusicLibrary::Track> MusicLibrary::collect(const std::shared_ptr<Work> &work, bool *complete)
{
    QList<Track> tracks;
    QSet<QString> seen;
    QHash<QString, QString> dirCovers;
    QDir().mkpath(work->coverDir);
    for (const QString &root : std::as_const(work->folders)) {
        if (!QFileInfo(root).isDir()) {
            // NAS uit: wat we al wisten blijft staan
            *complete = false;
            for (const Track &t : std::as_const(work->known)) {
                if (t.path.startsWith(root + QLatin1Char('/')) && !seen.contains(t.path)) {
                    seen.insert(t.path);
                    tracks << t;
                }
            }
            continue;
        }
        QDirIterator it(root, kKinds, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
        while (it.hasNext() && !work->stop && tracks.size() < kMostTracks) {
            it.next();
            const QFileInfo info = it.fileInfo();
            Track t;
            t.path = info.absoluteFilePath();
            if (seen.contains(t.path)) {
                continue;
            }
            seen.insert(t.path);
            t.size = info.size();
            t.modified = info.lastModified().toSecsSinceEpoch();
            const Track old = work->known.value(t.path);
            if (old.size == t.size && old.modified == t.modified && !old.path.isEmpty() && (old.cover.isEmpty() || QFileInfo::exists(old.cover))) {
                t = old;
            } else {
                const MusicTags tags = MusicTags::read(t.path);
                t.title = tags.title;
                t.artist = tags.artist;
                t.albumArtist = tags.albumArtist;
                t.album = tags.album;
                t.year = tags.year;
                t.track = tags.track;
                t.disc = tags.disc;
                fromPath(t, root);
                if (!tags.cover.isEmpty()) {
                    // Zelfde hoes bij elk nummer: één bestand
                    const QString file = work->coverDir + QLatin1Char('/') + QString::fromLatin1(QCryptographicHash::hash(tags.cover, QCryptographicHash::Sha1).toHex())
                                         + (tags.cover.startsWith("\x89PNG") ? QStringLiteral(".png") : QStringLiteral(".jpg"));
                    if (!QFileInfo::exists(file)) {
                        QSaveFile out(file);
                        if (out.open(QIODevice::WriteOnly)) {
                            out.write(tags.cover);
                            out.commit();
                        }
                    }
                    t.cover = file;
                }
            }
            if (t.cover.isEmpty()) {
                const QString dir = info.absolutePath();
                if (!dirCovers.contains(dir)) {
                    dirCovers.insert(dir, folderCover(dir));
                }
                t.cover = dirCovers.value(dir);
            }
            tracks << t;
            work->found = int(tracks.size());
        }
    }
    return tracks;
}

void MusicLibrary::finished(const std::shared_ptr<Work> &work, const QList<Track> &tracks, bool complete)
{
    if (work != m_work) {
        return;
    }
    m_work.reset();
    m_found = int(tracks.size());
    m_tracks = tracks;
    rebuild();
    save();
    qInfo() << "Music:" << m_tracks.size() << "tracks" << m_albums.size() << "albums" << m_artists.size() << "artists, all folders" << complete;
    Q_EMIT changed();
    Q_EMIT scanChanged();
}

void MusicLibrary::rebuild()
{
    QCollator order(QLocale(QLocale::Dutch));
    order.setCaseSensitivity(Qt::CaseInsensitive);
    order.setNumericMode(true);
    std::sort(m_tracks.begin(), m_tracks.end(), [&order](const Track &a, const Track &b) {
        if (a.disc != b.disc) return a.disc < b.disc;
        if (a.track != b.track) return a.track < b.track;
        return order.compare(a.path, b.path) < 0;
    });
    m_byAlbum.clear();
    for (int i = 0; i < m_tracks.size(); ++i) {
        m_byAlbum[albumKey(m_tracks.at(i))].append(i);
    }
    m_albums.clear();
    struct Artist { QString name, cover; int albums = 0; };
    QHash<QString, Artist> artists;
    for (auto it = m_byAlbum.cbegin(); it != m_byAlbum.cend(); ++it) {
        const Track &first = m_tracks.at(it.value().first());
        QString artist = first.albumArtist.isEmpty() ? first.artist : first.albumArtist, cover = first.cover, year = first.year;
        QSet<QString> names;
        for (const int i : it.value()) {
            const Track &t = m_tracks.at(i);
            names.insert(t.artist.toLower());
            cover = cover.isEmpty() ? t.cover : cover;
            year = year.isEmpty() ? t.year : year;
            Artist &a = artists[t.artist.toLower()];
            a.name = a.name.isEmpty() ? t.artist : a.name;
            a.cover = a.cover.isEmpty() ? t.cover : a.cover;
        }
        for (const QString &name : std::as_const(names)) {
            ++artists[name].albums;
        }
        if (first.albumArtist.isEmpty() && names.size() > 1) {
            artist = tr("Diverse artiesten");
        }
        m_albums.append(QVariantMap{{QStringLiteral("key"), it.key()}, {QStringLiteral("title"), first.album.isEmpty() ? tr("Losse nummers") : first.album},
                                    {QStringLiteral("artist"), artist}, {QStringLiteral("year"), year}, {QStringLiteral("count"), it.value().size()},
                                    {QStringLiteral("cover"), cover.isEmpty() ? QString() : QUrl::fromLocalFile(cover).toString()}});
    }
    const auto text = [](const QVariant &v, const char *key) { return v.toMap().value(QLatin1String(key)).toString(); };
    std::sort(m_albums.begin(), m_albums.end(), [&](const QVariant &a, const QVariant &b) {
        for (const char *key : {"artist", "year", "title"}) {
            if (const int c = order.compare(text(a, key), text(b, key))) {
                return c < 0;
            }
        }
        return text(a, "key") < text(b, "key");
    });
    m_artists.clear();
    for (const Artist &a : std::as_const(artists)) {
        if (!a.name.isEmpty()) {
            m_artists.append(QVariantMap{{QStringLiteral("title"), a.name}, {QStringLiteral("count"), a.albums}, {QStringLiteral("cover"), a.cover.isEmpty() ? QString() : QUrl::fromLocalFile(a.cover).toString()}});
        }
    }
    std::sort(m_artists.begin(), m_artists.end(), [&](const QVariant &a, const QVariant &b) { return order.compare(text(a, "title"), text(b, "title")) < 0; });
}

QVariantMap MusicLibrary::toMap(const Track &t) const
{
    return {{QStringLiteral("url"), QUrl::fromLocalFile(t.path).toString()}, {QStringLiteral("title"), t.title}, {QStringLiteral("artist"), t.artist}, {QStringLiteral("album"), t.album},
            {QStringLiteral("track"), t.track}, {QStringLiteral("cover"), t.cover.isEmpty() ? QString() : QUrl::fromLocalFile(t.cover).toString()}};
}

QVariantList MusicLibrary::tracksOf(const QString &key) const
{
    QVariantList list;
    for (const int i : m_byAlbum.value(key)) {
        list << toMap(m_tracks.at(i));
    }
    return list;
}

QVariantList MusicLibrary::albumsBy(const QString &artist) const
{
    QVariantList list;
    for (const QVariant &v : m_albums) {
        const QList<int> tracks = m_byAlbum.value(v.toMap().value(QStringLiteral("key")).toString());
        if (std::any_of(tracks.begin(), tracks.end(), [&](int i) { return m_tracks.at(i).artist.compare(artist, Qt::CaseInsensitive) == 0; })) {
            list << v;
        }
    }
    return list;
}

QVariantList MusicLibrary::tracksBy(const QString &artist) const
{
    QVariantList list;
    const QVariantList albums = albumsBy(artist);
    for (const QVariant &v : albums) {
        for (const int i : m_byAlbum.value(v.toMap().value(QStringLiteral("key")).toString())) {
            if (m_tracks.at(i).artist.compare(artist, Qt::CaseInsensitive) == 0) {
                list << toMap(m_tracks.at(i));
            }
        }
    }
    return list;
}

QVariantList MusicLibrary::allTracks() const
{
    QVariantList list;
    list.reserve(m_tracks.size());
    for (const QVariant &v : m_albums) {
        list << tracksOf(v.toMap().value(QStringLiteral("key")).toString());
    }
    return list;
}

void MusicLibrary::load()
{
    m_loaded = true;
    QFile f(m_dataDir + QStringLiteral("/music.json"));
    if (!f.open(QIODevice::ReadOnly)) {
        return;
    }
    const QJsonArray list = QJsonDocument::fromJson(f.readAll()).array();
    m_tracks.clear();
    for (const QJsonValue &v : list) {
        const QJsonArray a = v.toArray();
        if (a.size() == 11) {
            m_tracks.append({a[0].toString(), qint64(a[1].toDouble()), qint64(a[2].toDouble()), a[3].toString(), a[4].toString(), a[5].toString(), a[6].toString(),
                             a[7].toString(), a[8].toString(), a[9].toInt(), a[10].toInt()});
        }
    }
    rebuild();
    Q_EMIT changed();
}

void MusicLibrary::save() const
{
    QJsonArray list;
    for (const Track &t : m_tracks) {
        list.append(QJsonArray{t.path, double(t.size), double(t.modified), t.title, t.artist, t.albumArtist, t.album, t.year, t.cover, t.track, t.disc});
    }
    QSaveFile f(m_dataDir + QStringLiteral("/music.json"));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(list).toJson(QJsonDocument::Compact));
        f.commit();
    }
}
