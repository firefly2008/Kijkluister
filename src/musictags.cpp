// SPDX-License-Identifier: GPL-2.0-or-later
#include "musictags.h"

#include <QFile>
#include <QHash>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringDecoder>
#include <QtEndian>

namespace {
constexpr qint64 kMostTag = 24 * 1024 * 1024;
constexpr qint64 kMostCover = 12 * 1024 * 1024;

quint32 be(const QByteArray &d, qsizetype at, int bytes)
{
    quint32 v = 0;
    for (int i = 0; i < bytes; ++i) {
        v = v << 8 | (at + i >= 0 && at + i < d.size() ? uchar(d.at(at + i)) : 0);
    }
    return v;
}
quint32 le(const QByteArray &d, qsizetype at, int bytes)
{
    quint32 v = 0;
    for (int i = bytes - 1; i >= 0; --i) {
        v = v << 8 | (at + i >= 0 && at + i < d.size() ? uchar(d.at(at + i)) : 0);
    }
    return v;
}
quint32 syncsafe(const QByteArray &d, qsizetype at)
{
    return (be(d, at, 1) & 0x7f) << 21 | (be(d, at + 1, 1) & 0x7f) << 14 | (be(d, at + 2, 1) & 0x7f) << 7 | (be(d, at + 3, 1) & 0x7f);
}

QString clean(QString s)
{
    const qsizetype end = s.indexOf(QChar(0));   // meer waarden achter elkaar: de eerste
    if (end >= 0) {
        s.truncate(end);
    }
    return s.trimmed().left(300);
}

bool picture(const QByteArray &d)
{
    return d.size() > 32 && d.size() <= kMostCover && (d.startsWith("\xFF\xD8") || d.startsWith("\x89PNG"));
}

// "3/12" -> 3
int number(const QString &s)
{
    return s.section(QLatin1Char('/'), 0, 0).trimmed().toInt();
}

void put(MusicTags &t, const QString &key, const QString &raw)
{
    const QString value = clean(raw);
    if (value.isEmpty()) {
        return;
    }
    const auto first = [&value](QString &field) {
        if (field.isEmpty()) {
            field = value;
        }
    };
    const QString k = key.toUpper();
    if (k == QLatin1String("TITLE")) {
        first(t.title);
    } else if (k == QLatin1String("ARTIST")) {
        first(t.artist);
    } else if (k == QLatin1String("ALBUMARTIST") || k == QLatin1String("ALBUM ARTIST")) {
        first(t.albumArtist);
    } else if (k == QLatin1String("ALBUM")) {
        first(t.album);
    } else if (k == QLatin1String("DATE") || k == QLatin1String("YEAR")) {
        if (t.year.isEmpty()) {
            static const QRegularExpression year(QStringLiteral("(1[89]|20)\\d\\d"));
            t.year = year.match(value).captured(0);
        }
    } else if (k == QLatin1String("TRACKNUMBER") || k == QLatin1String("TRACK")) {
        t.track = t.track ? t.track : number(value);
    } else if (k == QLatin1String("DISCNUMBER") || k == QLatin1String("DISC")) {
        t.disc = t.disc ? t.disc : number(value);
    }
}

// ---- MP3: ID3v2 (vooraan) en ID3v1 (achteraan)
QString id3Text(const QByteArray &d)
{
    if (d.isEmpty()) {
        return {};
    }
    const QByteArray body = d.mid(1);
    switch (d.at(0)) {
    case 1: return QStringDecoder(body.startsWith("\xFE\xFF") ? QStringDecoder::Utf16BE : QStringDecoder::Utf16LE).decode(body);
    case 2: return QStringDecoder(QStringDecoder::Utf16BE).decode(body);
    case 3: return QString::fromUtf8(body);
    default: return QString::fromLatin1(body);
    }
}

QByteArray id3Picture(const QByteArray &d, bool v22)
{
    // codering, soort bestand, soort plaatje, omschrijving, plaatje
    qsizetype at = v22 ? 4 : d.indexOf('\0', 1) + 1;
    if (at <= 0) {
        return {};
    }
    ++at;
    if (d.at(0) == 1 || d.at(0) == 2) {
        while (at + 1 < d.size() && (d.at(at) || d.at(at + 1))) {
            at += 2;
        }
        at += 2;
    } else {
        at = d.indexOf('\0', at) + 1;
        if (at <= 0) {
            return {};
        }
    }
    return d.mid(at);
}

// Leest het blok en geeft de lengte ervan (de muziek begint daarna)
qint64 readId3(QFile &f, MusicTags &t)
{
    f.seek(0);
    const QByteArray head = f.read(10);
    if (head.size() < 10 || !head.startsWith("ID3")) {
        return 0;
    }
    const int version = head.at(3);
    const int flags = uchar(head.at(5));
    const qint64 size = syncsafe(head, 6);
    const qint64 total = size + 10 + ((flags & 0x10) ? 10 : 0);
    if (version < 2 || version > 4 || size > kMostTag) {
        return total;
    }
    QByteArray d = f.read(size);
    if ((flags & 0x80) && version < 4) {
        d.replace(QByteArray("\xFF\x00", 2), QByteArray("\xFF"));
    }
    qsizetype at = 0;
    if ((flags & 0x40) && version > 2) {
        at = version == 4 ? qsizetype(syncsafe(d, 0)) : qsizetype(be(d, 0, 4)) + 4;
    }
    static const QHash<QByteArray, QString> names{
        {"TIT2", QStringLiteral("TITLE")}, {"TPE1", QStringLiteral("ARTIST")}, {"TPE2", QStringLiteral("ALBUMARTIST")}, {"TALB", QStringLiteral("ALBUM")},
        {"TRCK", QStringLiteral("TRACK")}, {"TPOS", QStringLiteral("DISC")}, {"TYER", QStringLiteral("YEAR")}, {"TDRC", QStringLiteral("DATE")},
        {"TT2", QStringLiteral("TITLE")}, {"TP1", QStringLiteral("ARTIST")}, {"TP2", QStringLiteral("ALBUMARTIST")}, {"TAL", QStringLiteral("ALBUM")},
        {"TRK", QStringLiteral("TRACK")}, {"TPA", QStringLiteral("DISC")}, {"TYE", QStringLiteral("YEAR")}};
    const int idLength = version == 2 ? 3 : 4, headLength = version == 2 ? 6 : 10;
    while (at >= 0 && at + headLength < d.size() && d.at(at) >= 'A') {
        const QByteArray id = d.mid(at, idLength);
        const qint64 length = version == 2 ? be(d, at + 3, 3) : version == 3 ? be(d, at + 4, 4) : syncsafe(d, at + 4);
        const int frameFlags = version == 2 ? 0 : int(be(d, at + 9, 1));
        at += headLength;
        if (length <= 0 || length > d.size() - at) {
            break;
        }
        QByteArray frame = d.mid(at, length);
        at += length;
        if (version == 4) {
            if (frameFlags & 0x01) {
                frame.remove(0, 4);   // lengte zonder extra nullen
            }
            if (frameFlags & 0x02) {
                frame.replace(QByteArray("\xFF\x00", 2), QByteArray("\xFF"));
            }
        }
        if (version > 2 && (frameFlags & (version == 4 ? 0x0c : 0xc0))) {
            continue;   // ingepakt of versleuteld
        }
        if (id == "APIC" || id == "PIC") {
            const QByteArray image = frame.isEmpty() ? QByteArray() : id3Picture(frame, version == 2);
            if (t.cover.isEmpty() && picture(image)) {
                t.cover = image;
            }
        } else if (names.contains(id)) {
            put(t, names.value(id), id3Text(frame));
        }
    }
    return total;
}

void readId3v1(QFile &f, MusicTags &t)
{
    if (!t.title.isEmpty() || f.size() < 128 || !f.seek(f.size() - 128)) {
        return;
    }
    const QByteArray d = f.read(128);
    if (!d.startsWith("TAG")) {
        return;
    }
    put(t, QStringLiteral("TITLE"), QString::fromLatin1(d.mid(3, 30)));
    put(t, QStringLiteral("ARTIST"), QString::fromLatin1(d.mid(33, 30)));
    put(t, QStringLiteral("ALBUM"), QString::fromLatin1(d.mid(63, 30)));
    put(t, QStringLiteral("YEAR"), QString::fromLatin1(d.mid(93, 4)));
    if (!d.at(125) && d.at(126) && !t.track) {
        t.track = uchar(d.at(126));
    }
}

// ---- FLAC en Ogg
QByteArray flacPicture(const QByteArray &d)
{
    qsizetype at = 4;
    at += 4 + qsizetype(be(d, at, 4));       // soort bestand
    if (at + 4 > d.size()) {
        return {};
    }
    at += 4 + qsizetype(be(d, at, 4)) + 16;  // omschrijving, maten
    if (at + 4 > d.size()) {
        return {};
    }
    return d.mid(at + 4, be(d, at, 4));
}

void vorbisComments(const QByteArray &d, MusicTags &t)
{
    qsizetype at = 4 + qsizetype(le(d, 0, 4));
    if (at + 4 > d.size()) {
        return;
    }
    const quint32 count = le(d, at, 4);
    at += 4;
    for (quint32 i = 0; i < count && at + 4 <= d.size(); ++i) {
        const qsizetype length = le(d, at, 4);
        at += 4;
        if (length > d.size() - at) {
            return;
        }
        const QByteArray line = d.mid(at, length);
        at += length;
        const qsizetype eq = line.indexOf('=');
        if (eq <= 0) {
            continue;
        }
        const QByteArray key = line.left(eq).toUpper();
        if (key == "METADATA_BLOCK_PICTURE") {
            const QByteArray image = flacPicture(QByteArray::fromBase64(line.mid(eq + 1)));
            if (t.cover.isEmpty() && picture(image)) {
                t.cover = image;
            }
        } else {
            put(t, QString::fromLatin1(key), QString::fromUtf8(line.mid(eq + 1)));
        }
    }
}

void readFlac(QFile &f, qint64 from, MusicTags &t)
{
    if (!f.seek(from) || f.read(4) != "fLaC") {
        return;
    }
    for (int block = 0; block < 128; ++block) {
        const QByteArray head = f.read(4);
        if (head.size() < 4) {
            return;
        }
        const int type = head.at(0) & 0x7f;
        const qint64 length = be(head, 1, 3);
        if (type == 4 || (type == 6 && t.cover.isEmpty())) {
            const QByteArray d = f.read(length);
            if (type == 4) {
                vorbisComments(d, t);
            } else if (const QByteArray image = flacPicture(d); picture(image)) {
                t.cover = image;
            }
        } else if (!f.seek(f.pos() + length)) {
            return;
        }
        if (uchar(head.at(0)) & 0x80) {
            return;
        }
    }
}

void readOgg(QFile &f, MusicTags &t)
{
    // De gegevens staan in het tweede pakket van de stroom; dat kan over meer bladzijden lopen
    f.seek(0);
    QByteArray packet;
    int packets = 0;
    qint64 taken = 0;
    while (taken < kMostTag) {
        const QByteArray head = f.read(27);
        if (head.size() < 27 || !head.startsWith("OggS")) {
            return;
        }
        const QByteArray lacing = f.read(uchar(head.at(26)));
        for (const char c : lacing) {
            const int n = uchar(c);
            packet += f.read(n);
            taken += n;
            if (n == 255) {
                continue;
            }
            if (++packets == 2) {
                if (packet.startsWith("\x03vorbis")) {
                    vorbisComments(packet.mid(7), t);
                } else if (packet.startsWith("OpusTags")) {
                    vorbisComments(packet.mid(8), t);
                } else if (packet.size() > 4 && (packet.at(0) & 0x7f) == 4) {
                    vorbisComments(packet.mid(4), t);   // FLAC in Ogg
                }
                return;
            }
            packet.clear();
        }
    }
}

// ---- M4A
void readMp4(QFile &f, qint64 from, qint64 to, int depth, MusicTags &t)
{
    for (qint64 at = from; at + 8 <= to;) {
        if (!f.seek(at)) {
            return;
        }
        const QByteArray head = f.read(16);
        qint64 size = be(head, 0, 4), skip = 8;
        const QByteArray name = head.mid(4, 4);
        if (size == 1) {
            size = qint64(be(head, 8, 4)) << 32 | be(head, 12, 4);
            skip = 16;
        } else if (size == 0) {
            size = to - at;
        }
        if (size < skip || size > to - at) {
            return;
        }
        const qint64 body = at + skip, end = at + size;
        if (depth < 3 && (name == "moov" || name == "udta" || name == "meta")) {
            readMp4(f, name == "meta" ? body + 4 : body, end, depth + 1, t);
        } else if (depth == 3 && name == "ilst") {
            readMp4(f, body, end, 4, t);
        } else if (depth == 4 && size <= kMostCover + 64) {
            static const QHash<QByteArray, QString> names{{"\xA9nam", QStringLiteral("TITLE")}, {"\xA9""ART", QStringLiteral("ARTIST")}, {"aART", QStringLiteral("ALBUMARTIST")},
                                                          {"\xA9""alb", QStringLiteral("ALBUM")}, {"\xA9""day", QStringLiteral("DATE")}};
            if (names.contains(name) || name == "trkn" || name == "disk" || name == "covr") {
                f.seek(body);
                const QByteArray d = f.read(size - skip);
                const QByteArray value = d.mid(4, 4) == "data" ? d.mid(16, qsizetype(be(d, 0, 4)) - 16) : QByteArray();
                if (names.contains(name)) {
                    put(t, names.value(name), QString::fromUtf8(value));
                } else if (name == "covr") {
                    if (t.cover.isEmpty() && picture(value)) {
                        t.cover = value;
                    }
                } else {
                    (name == "trkn" ? t.track : t.disc) = int(be(value, 2, 2));
                }
            }
        }
        at = end;
    }
}

// ---- WMA
QString wide(const QByteArray &d)
{
    return QStringDecoder(QStringDecoder::Utf16LE).decode(d);
}

void readAsf(QFile &f, MusicTags &t)
{
    f.seek(0);
    const QByteArray head = f.read(30);
    const qint64 size = le(head, 16, 4);
    if (!head.startsWith(QByteArray::fromHex("3026b2758e66cf11")) || size > kMostTag) {
        return;
    }
    const QByteArray d = f.read(size - 30);
    for (qsizetype at = 0; at + 24 <= d.size();) {
        const QByteArray id = d.mid(at, 8);
        const qint64 length = le(d, at + 16, 4);
        if (length < 24 || length > d.size() - at) {
            return;
        }
        const QByteArray o = d.mid(at + 24, length - 24);
        at += length;
        if (id == QByteArray::fromHex("3326b2758e66cf11")) {
            const qsizetype title = le(o, 0, 2), artist = le(o, 2, 2);
            put(t, QStringLiteral("TITLE"), wide(o.mid(10, title)));
            put(t, QStringLiteral("ARTIST"), wide(o.mid(10 + title, artist)));
        } else if (id == QByteArray::fromHex("40a4d0d207e3d211")) {
            static const QHash<QString, QString> names{{QStringLiteral("WM/AlbumTitle"), QStringLiteral("ALBUM")}, {QStringLiteral("WM/AlbumArtist"), QStringLiteral("ALBUMARTIST")},
                                                       {QStringLiteral("WM/Year"), QStringLiteral("YEAR")}, {QStringLiteral("WM/TrackNumber"), QStringLiteral("TRACK")},
                                                       {QStringLiteral("WM/PartOfSet"), QStringLiteral("DISC")}};
            qsizetype p = 2;
            for (quint32 n = le(o, 0, 2); n > 0 && p + 6 <= o.size(); --n) {
                const qsizetype nameLength = le(o, p, 2);
                const QString name = clean(wide(o.mid(p + 2, nameLength)));
                p += 2 + nameLength;
                const quint32 type = le(o, p, 2);
                const qsizetype valueLength = le(o, p + 2, 2);
                const QByteArray value = o.mid(p + 4, valueLength);
                p += 4 + valueLength;
                if (names.contains(name)) {
                    put(t, names.value(name), type == 0 ? wide(value) : QString::number(le(value, 0, int(qMin<qsizetype>(4, value.size())))));
                }
            }
        }
    }
}
}

MusicTags MusicTags::read(const QString &path)
{
    MusicTags t;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return t;
    }
    const QByteArray head = f.peek(12);
    if (head.startsWith("OggS")) {
        readOgg(f, t);
    } else if (head.mid(4, 4) == "ftyp") {
        readMp4(f, 0, f.size(), 0, t);
    } else if (head.startsWith("\x30\x26\xb2\x75")) {
        readAsf(f, t);
    } else {
        const qint64 start = readId3(f, t);
        readFlac(f, start, t);
        readId3v1(f, t);
    }
    return t;
}
