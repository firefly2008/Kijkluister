// SPDX-License-Identifier: GPL-2.0-or-later
#include "streamoptions.h"

#include <QDebug>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrl>

namespace {
QHash<QString, StreamOptions::Headers> s_headers;

// Koppen komen uit een lijst van internet: alleen gewone namen, geen regeleinden, en niets wat de verbinding zelf regelt
void put(StreamOptions::Headers &headers, QString name, QString value)
{
    static const QRegularExpression valid(QStringLiteral("^[A-Za-z0-9-]{1,64}$"));
    static const QRegularExpression control(QStringLiteral("[\\x00-\\x1f\\x7f]"));
    name = name.trimmed();
    value = value.trimmed();
    if (name.compare(QLatin1String("referrer"), Qt::CaseInsensitive) == 0) {
        name = QStringLiteral("Referer");
    }
    static const QStringList refused{QStringLiteral("host"), QStringLiteral("connection"), QStringLiteral("content-length"),
                                     QStringLiteral("transfer-encoding"), QStringLiteral("range"), QStringLiteral("accept-encoding")};
    if (!valid.match(name).hasMatch() || refused.contains(name.toLower()) || value.isEmpty() || value.size() > 2000 || value.contains(control)) {
        return;
    }
    for (const char *known : {"User-Agent", "Referer", "Origin", "Cookie"}) {
        if (name.compare(QLatin1String(known), Qt::CaseInsensitive) == 0) {
            name = QLatin1String(known);
        }
    }
    headers.insert(name, value);
}

// "User-Agent=…&Referer=…" (waarden mogen met %XX geschreven zijn)
void putPairs(StreamOptions::Headers &headers, const QString &text)
{
    for (const QString &pair : text.split(QLatin1Char('&'), Qt::SkipEmptyParts)) {
        const qsizetype at = pair.indexOf(QLatin1Char('='));
        if (at > 0) {
            put(headers, pair.left(at), QUrl::fromPercentEncoding(pair.mid(at + 1).toUtf8()));
        }
    }
}
}

bool StreamOptions::readLine(const QString &line, Headers &headers)
{
    if (line.startsWith(QLatin1String("#EXTVLCOPT:"), Qt::CaseInsensitive)) {
        const QString option = line.mid(11).trimmed();
        const qsizetype at = option.indexOf(QLatin1Char('='));
        const QString key = option.left(qMax<qsizetype>(at, 0)).trimmed().toLower();
        if (key == QLatin1String("http-user-agent")) {
            put(headers, QStringLiteral("User-Agent"), option.mid(at + 1));
        } else if (key == QLatin1String("http-referrer") || key == QLatin1String("http-referer")) {
            put(headers, QStringLiteral("Referer"), option.mid(at + 1));
        } else if (key == QLatin1String("http-origin")) {
            put(headers, QStringLiteral("Origin"), option.mid(at + 1));
        } else if (key == QLatin1String("http-cookie")) {
            put(headers, QStringLiteral("Cookie"), option.mid(at + 1));
        }
        return true;
    }
    if (line.startsWith(QLatin1String("#KODIPROP:"), Qt::CaseInsensitive)) {
        const QString option = line.mid(10).trimmed();
        const qsizetype at = option.indexOf(QLatin1Char('='));
        const QString key = option.left(qMax<qsizetype>(at, 0)).trimmed().toLower();
        if (key.endsWith(QLatin1String(".stream_headers")) || key.endsWith(QLatin1String(".manifest_headers")) || key.endsWith(QLatin1String(".common_headers"))) {
            putPairs(headers, option.mid(at + 1));
        }
        return true;
    }
    if (line.startsWith(QLatin1String("#EXTHTTP:"), Qt::CaseInsensitive)) {
        const QJsonObject o = QJsonDocument::fromJson(line.mid(9).trimmed().toUtf8()).object();
        for (auto it = o.begin(); it != o.end(); ++it) {
            put(headers, it.key(), it.value().toString());
        }
        return true;
    }
    return false;
}

void StreamOptions::readInfo(const QString &info, Headers &headers)
{
    static const QRegularExpression agent(QStringLiteral(R"re(\s(?:http-)?user-agent="([^"]+)")re"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression referrer(QStringLiteral(R"re(\s(?:http-)?referr?er="([^"]+)")re"), QRegularExpression::CaseInsensitiveOption);
    if (const auto m = agent.match(info); m.hasMatch()) {
        put(headers, QStringLiteral("User-Agent"), m.captured(1));
    }
    if (const auto m = referrer.match(info); m.hasMatch()) {
        put(headers, QStringLiteral("Referer"), m.captured(1));
    }
}

QString StreamOptions::splitUrl(const QString &url, Headers &headers)
{
    const qsizetype at = url.indexOf(QLatin1Char('|'));
    if (at <= 0) {
        return url;
    }
    // Alleen als er echt opties achter staan; een los streepje kan bij het adres horen
    static const QRegularExpression option(QStringLiteral("^[A-Za-z0-9-]+="));
    const QString rest = url.mid(at + 1);
    if (!option.match(rest).hasMatch()) {
        return url;
    }
    putPairs(headers, rest);
    return url.left(at).trimmed();
}

QString StreamOptions::toText(const Headers &headers)
{
    if (headers.isEmpty()) {
        return {};
    }
    QJsonObject o;
    for (auto it = headers.begin(); it != headers.end(); ++it) {
        o.insert(it.key(), it.value());
    }
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

StreamOptions::Headers StreamOptions::fromText(const QString &text)
{
    Headers headers;
    if (text.isEmpty()) {
        return headers;
    }
    const QJsonObject o = QJsonDocument::fromJson(text.toUtf8()).object();
    for (auto it = o.begin(); it != o.end(); ++it) {
        put(headers, it.key(), it.value().toString());
    }
    return headers;
}

void StreamOptions::clear()
{
    s_headers.clear();
}

void StreamOptions::set(const QString &url, const Headers &headers)
{
    if (headers.isEmpty()) {
        s_headers.remove(url);
    } else {
        s_headers.insert(url, headers);
    }
}

StreamOptions::Headers StreamOptions::headersFor(const QString &url)
{
    return s_headers.value(url);
}

bool StreamOptions::has(const QString &url)
{
    return s_headers.contains(url);
}

QByteArray StreamOptions::defaultUserAgent()
{
    return QByteArrayLiteral("VLC/3.0.9 LibVLC/3.0.9");
}

QStringList StreamOptions::ffmpegArgs(const QString &url)
{
    Headers headers = headersFor(url);
    const QString agent = headers.take(QStringLiteral("User-Agent"));
    QStringList args{QStringLiteral("-user_agent"), agent.isEmpty() ? QString::fromLatin1(defaultUserAgent()) : agent};
    QString lines;
    for (auto it = headers.begin(); it != headers.end(); ++it) {
        lines += it.key() + QStringLiteral(": ") + it.value() + QStringLiteral("\r\n");
    }
    if (!lines.isEmpty()) {
        args << QStringLiteral("-headers") << lines;
    }
    return args;
}

bool StreamOptions::selfTest()
{
    Headers h;
    bool ok = readLine(QStringLiteral("#EXTVLCOPT:http-user-agent=Test Agent/1.0 (a=b)"), h) && readLine(QStringLiteral("#EXTVLCOPT:http-referrer=https://voorbeeld.nl/?a=1"), h)
              && readLine(QStringLiteral("#EXTVLCOPT:network-caching=1000"), h) && h.size() == 2
              && h.value(QStringLiteral("User-Agent")) == QLatin1String("Test Agent/1.0 (a=b)") && h.value(QStringLiteral("Referer")) == QLatin1String("https://voorbeeld.nl/?a=1");
    Headers k;
    ok = ok && readLine(QStringLiteral("#KODIPROP:inputstream.adaptive.stream_headers=user-agent=A%20B&Referer=https%3A%2F%2Fx.nl%2F"), k)
         && k.value(QStringLiteral("User-Agent")) == QLatin1String("A B") && k.value(QStringLiteral("Referer")) == QLatin1String("https://x.nl/");
    // Niets binnensmokkelen: regeleinden en koppen die de verbinding regelen
    Headers bad;
    readLine(QStringLiteral("#EXTHTTP:{\"X-A\":\"1\\r\\nX-B: 2\",\"Host\":\"x\",\"Cookie\":\"a=1\"}"), bad);
    readLine(QStringLiteral("#KODIPROP:inputstream.adaptive.stream_headers=X-C=1%0d%0aX-D: 2"), bad);
    ok = ok && bad.size() == 1 && bad.value(QStringLiteral("Cookie")) == QLatin1String("a=1");
    Headers u;
    ok = ok && splitUrl(QStringLiteral("http://s/1.ts|User-Agent=X&Referer=http://y/"), u) == QLatin1String("http://s/1.ts") && u.size() == 2
         && splitUrl(QStringLiteral("http://s/a|b.ts"), u) == QLatin1String("http://s/a|b.ts");
    Headers i;
    readInfo(QStringLiteral("#EXTINF:-1 tvg-id=\"a\" http-referrer=\"https://z.nl\" http-user-agent=\"Q\",Naam"), i);
    ok = ok && i.size() == 2 && fromText(toText(i)) == i;
    const QString probe = QStringLiteral("test:streamoptions");
    set(probe, h);
    ok = ok && ffmpegArgs(probe) == QStringList{QStringLiteral("-user_agent"), QStringLiteral("Test Agent/1.0 (a=b)"), QStringLiteral("-headers"), QStringLiteral("Referer: https://voorbeeld.nl/?a=1\r\n")};
    set(probe, {});
    return ok && !has(probe) && ffmpegArgs(probe).size() == 2;
}
