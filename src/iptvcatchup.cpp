// SPDX-License-Identifier: GPL-2.0-or-later
// IPTV: begin gemist en terugkijken (4.25). De aanbieder bewaart uitzendingen; wij vragen een adres
// op dat begint op het gekozen tijdstip. Kenmerken en sjablonen zoals Kodi (pvr.iptvsimple):
//   default   volledig adres uit catchup-source
//   append    catchup-source achter het gewone adres
//   shift     ?utc=<begin>&lutc=<nu>
//   flussonic .../archive-<begin>-<duur>.m3u8 (of .ts)
//   xc        Xtream: /timeshift/<gebruiker>/<wachtwoord>/<minuten>/<begin>/<id>.ts, in de tijd van de server
#include "iptvshared.h"

using namespace iptvshared;

bool IptvModel::canReplay(const Channel &c, const Programme &p, qint64 now)
{
    return c.catchupDays > 0 && p.start <= now && p.start >= now - c.catchupDays * 86400LL;
}

void IptvModel::readCatchup(Channel &c, const QString &info, const QString &header)
{
    QString mode = capture(catchupAttr, info).toLower();
    if (mode.isEmpty()) {
        mode = capture(catchupAttr, header).toLower();
    }
    QString source = capture(catchupSourceAttr, info);
    if (source.isEmpty()) {
        source = capture(catchupSourceAttr, header);
    }
    QString days = capture(catchupDaysAttr, info);
    if (days.isEmpty()) {
        days = capture(recDaysAttr, info);
    }
    if (days.isEmpty()) {
        days = capture(catchupDaysAttr, header);
    }
    if (days == QLatin1String("0") || mode == QLatin1String("none") || mode == QLatin1String("disabled")) {
        return;
    }
    if (mode.isEmpty()) {
        if (days.toInt() <= 0) {
            return;
        }
        mode = source.isEmpty() ? QStringLiteral("shift") : QStringLiteral("default");
    }
    if (mode == QLatin1String("fs") || mode == QLatin1String("flussonic-ts") || mode == QLatin1String("flussonic-hls")) {
        mode = QStringLiteral("flussonic");
    } else if (mode == QLatin1String("timeshift")) {
        mode = QStringLiteral("shift");
    } else if (mode == QLatin1String("vod")) {
        mode = QStringLiteral("default");
    } else if (mode == QLatin1String("xtream")) {
        mode = QStringLiteral("xc");
    }
    static const QStringList known{QStringLiteral("default"), QStringLiteral("append"), QStringLiteral("shift"),
                                   QStringLiteral("flussonic"), QStringLiteral("xc")};
    if (!known.contains(mode) || (source.isEmpty() && (mode == QLatin1String("default") || mode == QLatin1String("append")))) {
        return;
    }
    // Alleen gewone webadressen: een zenderlijst mag de speler geen lokale bestanden laten openen
    if (mode == QLatin1String("default") && !source.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)
        && !source.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)) {
        return;
    }
    c.catchup = mode;
    c.catchupSource = mode == QLatin1String("xc") ? QString() : source;
    c.catchupDays = qBound(1, days.isEmpty() ? 7 : days.toInt(), 31);
}

// Tijdzone van de Xtream-server (het archief rekent in de klok van de server)
void IptvModel::fetchXtreamInfo(const QUrl &server, const QString &user, const QString &password, std::function<void(const QString &)> done)
{
    QUrl url(server.toString() + QStringLiteral("/player_api.php"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("username"), user);
    query.addQueryItem(QStringLiteral("password"), password);
    url.setQuery(query);
    QNetworkReply *reply = m_network.get(request(url));
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        reply->deleteLater();
        done(QJsonDocument::fromJson(reply->readAll()).object().value(QStringLiteral("server_info")).toObject()
                 .value(QStringLiteral("timezone")).toString());
    });
}

// M3U-link van een Xtream-paneel: de lijst zelf vertelt niet wat er bewaard wordt, het paneel wel
void IptvModel::linkXtreamArchive(const QString &server, const QString &user, const QString &password, int from, std::function<void()> done)
{
    fetchXtreamInfo(QUrl(server), user, password, [=, this](const QString &timezone) {
        QUrl url(server + QStringLiteral("/player_api.php"));
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("username"), user);
        query.addQueryItem(QStringLiteral("password"), password);
        query.addQueryItem(QStringLiteral("action"), QStringLiteral("get_live_streams"));
        url.setQuery(query);
        QNetworkReply *reply = m_network.get(request(url));
        connect(reply, &QNetworkReply::finished, this, [=, this] {
            reply->deleteLater();
            QHash<QString, int> days;
            for (const QJsonValue &v : QJsonDocument::fromJson(reply->readAll()).array()) {
                const QJsonObject o = v.toObject();
                if (o.value(QStringLiteral("tv_archive")).toVariant().toInt() > 0) {
                    days.insert(o.value(QStringLiteral("stream_id")).toVariant().toString(),
                                qMax(1, o.value(QStringLiteral("tv_archive_duration")).toVariant().toInt()));
                }
            }
            for (int i = from; i < m_loading.size(); ++i) {
                Channel &c = m_loading[i];
                if (c.catchup.isEmpty() && days.contains(c.streamId)) {
                    c.catchup = QStringLiteral("xc");
                    c.catchupDays = days.value(c.streamId);
                }
                if (c.catchup == QLatin1String("xc")) {
                    c.catchupSource = timezone;
                }
            }
            qInfo() << "IPTV: provider keeps" << days.size() << "channels for catch-up";
            done();
        });
    });
}

int IptvModel::archiveDays(const QString &url) const
{
    const Channel *c = channelByUrl(url);
    return c ? c->catchupDays : 0;
}

int IptvModel::replayStep(const QString &url) const
{
    const Channel *c = channelByUrl(url);
    return c && c->catchup == QLatin1String("xc") ? 60 : 1;
}

QString IptvModel::fillCatchup(const QString &templ, qint64 start, qint64 stop, qint64 now)
{
    const QDateTime begin = QDateTime::fromSecsSinceEpoch(start).toLocalTime();
    const QDateTime end = QDateTime::fromSecsSinceEpoch(stop).toLocalTime();
    const QDateTime current = QDateTime::fromSecsSinceEpoch(now).toLocalTime();
    // {utc:YmdHMS}: letters door de tijd vervangen, de rest blijft staan
    auto format = [](const QDateTime &t, const QString &letters) {
        QString out;
        for (const QChar ch : letters) {
            switch (ch.unicode()) {
            case 'Y': out += t.toString(QStringLiteral("yyyy")); break;
            case 'm': out += t.toString(QStringLiteral("MM")); break;
            case 'd': out += t.toString(QStringLiteral("dd")); break;
            case 'H': out += t.toString(QStringLiteral("HH")); break;
            case 'M': out += t.toString(QStringLiteral("mm")); break;
            case 'S': out += t.toString(QStringLiteral("ss")); break;
            default: out += ch;
            }
        }
        return out;
    };
    static const QRegularExpression token(QStringLiteral(R"(\$?\{([A-Za-z]+)(?::([^}]*))?\})"));
    QString out;
    qsizetype last = 0;
    auto it = token.globalMatch(templ);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        const QString name = m.captured(1);
        const QString arg = m.captured(2);
        QString value;
        auto time = [&](qint64 secs, const QDateTime &t) { return arg.isEmpty() ? QString::number(secs) : format(t, arg); };
        auto divided = [&](qint64 secs) { return QString::number(secs / qMax(1, arg.isEmpty() ? 1 : arg.toInt())); };
        if (name == QLatin1String("utc") || name == QLatin1String("start")) {
            value = time(start, begin);
        } else if (name == QLatin1String("utcend") || name == QLatin1String("end")) {
            value = time(stop, end);
        } else if (name == QLatin1String("lutc") || name == QLatin1String("now") || name == QLatin1String("timestamp")) {
            value = time(now, current);
        } else if (name == QLatin1String("duration")) {
            value = divided(stop - start);
        } else if (name == QLatin1String("offset")) {
            value = divided(now - start);
        } else if (name.size() == 1 && QStringLiteral("YmdHMS").contains(name)) {
            value = format(begin, name);
        } else {
            value = m.captured(0);
        }
        out += QStringView(templ).mid(last, m.capturedStart() - last);
        out += value;
        last = m.capturedEnd();
    }
    return out + templ.mid(last);
}

QString IptvModel::replayUrl(const QString &url, double from, double until, int variant) const
{
    const Channel *c = channelByUrl(url);
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const qint64 start = qint64(from);
    const qint64 stop = qMax(qint64(until), start + 60);
    if (!c || c->catchupDays <= 0 || start > now || start < now - c->catchupDays * 86400LL - 3600) {
        return {};
    }
    if (c->catchup == QLatin1String("xc")) {
        // Gebruiker, wachtwoord en server uit het adres van de zender zelf
        static const QRegularExpression parts(QStringLiteral(R"(^(https?://[^/]+(?:/[^/]+)*?)/(?:live/)?([^/]+)/([^/]+)/(\d+)(?:\.\w+)?$)"));
        const QRegularExpressionMatch m = parts.match(url);
        if (!m.hasMatch()) {
            return {};
        }
        const QTimeZone zone(c->catchupSource.toLatin1());
        const QDateTime begin = zone.isValid() ? QDateTime::fromSecsSinceEpoch(start, zone) : QDateTime::fromSecsSinceEpoch(start);
        const QString when = begin.toString(QStringLiteral("yyyy-MM-dd:HH-mm"));
        const QString minutes = QString::number((stop - start + 59) / 60);
        if (variant == 1) {
            return QStringLiteral("%1/streaming/timeshift.php?username=%2&password=%3&stream=%4&start=%5&duration=%6")
                .arg(m.captured(1), m.captured(2), m.captured(3), m.captured(4), when, minutes);
        }
        return QStringLiteral("%1/timeshift/%2/%3/%4/%5/%6.ts").arg(m.captured(1), m.captured(2), m.captured(3), minutes, when, m.captured(4));
    }
    if (variant != 0) {
        return {};
    }
    if (c->catchup == QLatin1String("flussonic")) {
        // http://server/zender/index.m3u8?token=… of http://server/zender/mpegts?token=…
        static const QRegularExpression parts(QStringLiteral(R"(^(https?://.+)/([^/?]*)(\?.*)?$)"));
        const QRegularExpressionMatch m = parts.match(url);
        if (!m.hasMatch()) {
            return {};
        }
        const QString ext = m.captured(2).contains(QLatin1String("m3u8")) ? QStringLiteral("m3u8") : QStringLiteral("ts");
        const QString name = stop > now ? QStringLiteral("timeshift_abs-%1.%2").arg(start).arg(ext)
                                        : QStringLiteral("archive-%1-%2.%3").arg(start).arg(stop - start).arg(ext);
        return m.captured(1) + QLatin1Char('/') + name + m.captured(3);
    }
    if (c->catchup == QLatin1String("shift")) {
        return url + (url.contains(QLatin1Char('?')) ? QLatin1Char('&') : QLatin1Char('?'))
               + QStringLiteral("utc=%1&lutc=%2").arg(start).arg(now);
    }
    const QString filled = fillCatchup(c->catchupSource, start, stop, now);
    return c->catchup == QLatin1String("append") ? url + filled : filled;
}

// Na een nieuwe gids: wat al geweest is blijft bewaard voor zenders met archief
void IptvModel::mergePastProgrammes(const EpgData &old)
{
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    QSet<QString> done;
    for (const Channel &c : std::as_const(m_all)) {
        if (c.catchupDays <= 0) {
            continue;
        }
        const QString key = epgKey(c);
        const auto before = old.programmes.constFind(key);
        if (key.isEmpty() || done.contains(key) || before == old.programmes.constEnd()) {
            continue;
        }
        done.insert(key);
        QList<Programme> &list = m_epg.programmes[key];
        const qint64 first = list.isEmpty() ? now : list.first().start;
        const qint64 from = now - qMin(c.catchupDays, 7) * 86400LL;
        QList<Programme> past;
        for (const Programme &p : *before) {
            if (p.stop <= first && p.start >= from) {
                past.append(p);
            }
        }
        list = past + list;
    }
}

bool IptvModel::selfTestCatchup()
{
    const qint64 start = 1766300000;
    const qint64 stop = start + 3600;
    const qint64 now = start + 7200;
    const QString day = QDateTime::fromSecsSinceEpoch(start).toLocalTime().toString(QStringLiteral("yyyyMMddHHmmss"));
    bool ok = fillCatchup(QStringLiteral("http://x/a?s={utc}&e=${end}&n={lutc}&d={duration:60}&o={offset}"), start, stop, now)
              == QStringLiteral("http://x/a?s=1766300000&e=1766303600&n=1766307200&d=60&o=7200");
    ok = ok && fillCatchup(QStringLiteral("http://x/{utc:YmdHMS}/{Y}{m}{d}/{iets}"), start, stop, now)
                   == QStringLiteral("http://x/") + day + QLatin1Char('/') + day.left(8) + QStringLiteral("/{iets}");
    Channel c;
    readCatchup(c, QStringLiteral("#EXTINF:-1 catchup=\"append\" catchup-days=\"3\" catchup-source=\"?utc={utc}\",Test"), QStringLiteral("#EXTM3U"));
    ok = ok && c.catchup == QLatin1String("append") && c.catchupDays == 3;
    Channel local;
    readCatchup(local, QStringLiteral("#EXTINF:-1 catchup=\"default\" catchup-source=\"file:///c:/x\",Test"), QStringLiteral("#EXTM3U"));
    return ok && local.catchupDays == 0;
}
