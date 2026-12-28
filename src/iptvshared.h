// Gedeelde hulpjes voor de IPTV-bestanden (iptvmodel.cpp, iptvepg.cpp, iptvguide.cpp).
// Alleen intern gebruiken; niet in andere bestanden opnemen.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "mpcplayer.h"
#include "iptvmodel.h"
#include "securestore.h"
#include "appmodel.h"

#include <QCryptographicHash>
#include <QDebug>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>
#include <QUrlQuery>
#include <QLocale>
#include <QTimeZone>
#include <algorithm>
#include <QXmlStreamReader>
#include <QtConcurrent/QtConcurrentRun>

#include <zlib.h>


namespace iptvshared {

inline const QString favoritesGroup = QStringLiteral("Favorieten");
inline const QString allGroup = QStringLiteral("Alle zenders");
inline const QString regionalGroup = QStringLiteral("Regionale tv");
inline const QString otherGroup = QStringLiteral("Overig");
inline const QString nlGroup = QStringLiteral("NPO & RTL");
inline const QString webPrefix = QStringLiteral("web:");

// NPO- en RTL-zenders: live kijken kan alleen op hun eigen site (beveiligde streams),
// de tv-gids (nu/straks en omschrijvingen) halen we wel zelf op
struct NlChannel { const char *name; const char *page; const char *epg; };
inline const NlChannel nlChannels[] = {
    {"NPO 1", "https://npo.nl/start/live/npo-1", "NPO.1.nl"},
    {"NPO 2", "https://npo.nl/start/live/npo-2", "NPO.2.nl"},
    {"NPO 3", "https://npo.nl/start/live/npo-3", "NPO.3.nl"},
    {"NPO 1 Extra", "https://npo.nl/start/live", "NPO.1.Extra.nl"},
    {"NPO 2 Extra", "https://npo.nl/start/live", "NPO.2.Extra.nl"},
    {"NPO Politiek en Nieuws", "https://npo.nl/start/live", "NPO.Politiek.en.Nieuws.nl"},
    {"RTL 4", "https://www.rtl.nl/", "RTL.4.nl"},
    {"RTL 5", "https://www.rtl.nl/", "RTL.5.nl"},
    {"RTL 7", "https://www.rtl.nl/", "RTL.7.nl"},
    {"RTL 8", "https://www.rtl.nl/", "RTL.8.nl"},
    {"RTL Z", "https://www.rtl.nl/", "RTL.Z.nl"},
};

// Zelfde kenmerken als open-tv (src-tauri/src/m3u.rs)
inline const QRegularExpression nameAttr(QStringLiteral(R"re(tvg-name="([^"]*)")re"));
inline const QRegularExpression idAttr(QStringLiteral(R"re(tvg-id="([^"]*)")re"));
inline const QRegularExpression logoAttr(QStringLiteral(R"re(tvg-logo="([^"]*)")re"));
inline const QRegularExpression groupAttr(QStringLiteral(R"re(group-title="([^"]*)")re"));
// Terugkijken (catch-up), dezelfde kenmerken als Kodi: catchup, catchup-days, catchup-source, tvg-rec, timeshift
inline const QRegularExpression catchupAttr(QStringLiteral(R"re((?:^|\s)catchup(?:-type)?="([^"]*)")re"));
inline const QRegularExpression catchupDaysAttr(QStringLiteral(R"re(catchup-days="([^"]*)")re"));
inline const QRegularExpression catchupSourceAttr(QStringLiteral(R"re(catchup-source="([^"]*)")re"));
inline const QRegularExpression recDaysAttr(QStringLiteral(R"re((?:^|\s)(?:tvg-rec|timeshift)="([^"]*)")re"));
// Verwijzing naar de gids in de kop van de lijst: #EXTM3U url-tvg="..." of x-tvg-url="..."
inline const QRegularExpression epgHeader(QStringLiteral(R"re((?:url-tvg|x-tvg-url)="([^"]*)")re"));

// Link van een Xtream-paneel (…/get.php?username=…&password=…): server en inloggegevens eruit halen,
// zodat ook bij een M3U-link de gids van de aanbieder (xmltv.php en per zender) gebruikt kan worden
struct XtreamLogin {
    QString server;
    QString user;
    QString password;
    bool valid() const { return !server.isEmpty() && !user.isEmpty() && !password.isEmpty(); }
};
inline XtreamLogin xtreamLoginFor(const QVariantMap &source)
{
    XtreamLogin login;
    if (source.value(QStringLiteral("type")).toString() == QLatin1String("xtream")) {
        login.server = source.value(QStringLiteral("url")).toString();
        login.user = source.value(QStringLiteral("user")).toString();
        login.password = source.value(QStringLiteral("password")).toString();
        return login;
    }
    const QUrl url(source.value(QStringLiteral("url")).toString());
    if (!url.path().endsWith(QLatin1String("get.php"), Qt::CaseInsensitive)) {
        return login;
    }
    const QUrlQuery query(url);
    login.user = query.queryItemValue(QStringLiteral("username"), QUrl::FullyDecoded);
    login.password = query.queryItemValue(QStringLiteral("password"), QUrl::FullyDecoded);
    QUrl server = url.adjusted(QUrl::RemoveQuery | QUrl::RemoveFragment | QUrl::RemoveFilename | QUrl::StripTrailingSlash);
    login.server = server.toString();
    return login;
}

// .xml.gz-gidsen uitpakken (gzip)
inline QByteArray gunzip(const QByteArray &data)
{
    if (data.size() < 2 || uchar(data[0]) != 0x1f || uchar(data[1]) != 0x8b) {
        return data;
    }
    z_stream stream{};
    if (inflateInit2(&stream, 16 + MAX_WBITS) != Z_OK) {
        return {};
    }
    QByteArray out;
    char buffer[65536];
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data.constData()));
    stream.avail_in = uInt(data.size());
    int result = Z_OK;
    do {
        stream.next_out = reinterpret_cast<Bytef *>(buffer);
        stream.avail_out = sizeof(buffer);
        result = inflate(&stream, Z_NO_FLUSH);
        if (result != Z_OK && result != Z_STREAM_END) {
            break;
        }
        out.append(buffer, int(sizeof(buffer) - stream.avail_out));
    } while (result != Z_STREAM_END);
    inflateEnd(&stream);
    return out;
}

// XMLTV-tijd: "20261113120000 +0100"
inline qint64 xmltvTime(const QString &value)
{
    QDateTime time = QDateTime::fromString(value.left(14), QStringLiteral("yyyyMMddHHmmss"));
    time.setTimeZone(QTimeZone::UTC);
    const QString zone = value.mid(14).trimmed();
    if (zone.size() == 5) {
        const int sign = zone.startsWith(QLatin1Char('-')) ? -1 : 1;
        const int offset = sign * (zone.mid(1, 2).toInt() * 3600 + zone.mid(3, 2).toInt() * 60);
        return time.toSecsSinceEpoch() - offset;
    }
    return time.toSecsSinceEpoch();
}

// Zendernaam vergelijkbaar maken tussen zenderlijst en gids:
// "NL: NPO 1 HD", "NPO 1 [TV]", "NPO 1.nl" en "npo1" worden allemaal "npo1"
inline QString guideName(const QString &name)
{
    QString s = name.normalized(QString::NormalizationForm_D).toLower();
    static const QRegularExpression marks(QStringLiteral("[\\x{0300}-\\x{036f}]"));
    s.remove(marks);
    static const QRegularExpression prefix(QStringLiteral("^\\s*[a-z]{2,3}\\s*[:|]\\s*"));
    static const QRegularExpression brackets(QStringLiteral("[\\[(][^\\])]*[\\])]"));
    static const QRegularExpression country(QStringLiteral("\\.(nl|be|uk|de|fr)$"));
    static const QRegularExpression noise(QStringLiteral("\\b(u?hd|fhd|sd|4k|uhd|hevc|h265|backup|tv)\\b"));
    static const QRegularExpression other(QStringLiteral("[^a-z0-9+]"));
    s.remove(prefix);
    s.remove(brackets);
    s = s.trimmed();
    s.remove(country);
    s.replace(QLatin1Char('&'), QStringLiteral(" en "));
    s.remove(noise);
    s.remove(other);
    return s.isEmpty() ? name.toLower() : s;
}

// Groepen en zenders voor volwassenen (zelfde woorden als Parental::isAdultChannel)
inline const QRegularExpression &adultPattern()
{
    static const QRegularExpression adult(QStringLiteral("(?<!\\w)(xxx|adult|adults|18\\+|porn|erotic|erotiek|playboy|hustler|brazzers|private tv)(?!\\w)"),
                                          QRegularExpression::CaseInsensitiveOption);
    return adult;
}

inline QString capture(const QRegularExpression &re, const QString &line)
{
    return re.match(line).captured(1).trimmed();
}

inline QString serverUrl(QString url)
{
    url = url.trimmed();
    if (!url.contains(QStringLiteral("://"))) {
        url.prepend(QStringLiteral("http://"));
    }
    while (url.endsWith(QLatin1Char('/'))) {
        url.chop(1);
    }
    // Iemand plakt soms het hele player_api-adres: alleen de server bewaren
    const int api = url.indexOf(QStringLiteral("/player_api.php"));
    if (api > 0) {
        url = url.left(api);
    }
    return url;
}

inline QNetworkRequest request(const QUrl &url)
{
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Mozilla/5.0 (Windows NT 10.0; Win64; x64) Kijkluister"));
    req.setTransferTimeout(60000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    return req;
}

} // namespace iptvshared
