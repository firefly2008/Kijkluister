// Zender valt uit (4.29): dezelfde zender bij een dienst waar je zelf een abonnement hebt.
// NLZIET en NPO Start hebben een adres per zender; bij Ziggo GO, KPN TV, Odido TV en Delta TV is er geen bekend
// adres per zender en gaat het beginscherm open.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "iptvshared.h"

using namespace iptvshared;

namespace {
struct Known {
    const char *names;   // zoals guideName ze geeft, zonder spaties; gescheiden door |
    const char *id;
};
// Kenmerken uit de webapp van NLZIET zelf (app.nlziet.nl, 29-12-2026): https://app.nlziet.nl/live/<kenmerk>
const Known nlziet[] = {
    {"npo1|nederland1", "npo1"}, {"npo2|nederland2", "npo2"}, {"npo3|nederland3|npo3zapp", "npo3"},
    {"rtl4", "rtl4"}, {"rtl5", "rtl5"}, {"rtl7", "rtl7"}, {"rtl8", "rtl8"}, {"rtlz", "rtlz"},
    {"sbs6", "sbs6"}, {"sbs9", "sbs9"}, {"net5", "net5"}, {"veronica|veronicatv|veronicadisneyxd|veronicadisneyjr", "veronica"},
    {"bbcnl|bbcfirst", "bbcfirst"}, {"comedycentral", "comedycentral"}, {"paramountnetwork", "paramountnetwork"},
    {"nickelodeon", "nickelodeon"}, {"nickjr", "nickjr"}, {"nickmusic", "nickmusic"}, {"nicktoons", "nicktoons"}, {"mtv", "mtv"},
    {"ons", "ons"}, {"history|historychannel", "historychannel"}, {"een|vrt1", "een"}, {"canvas|vrtcanvas", "canvas"}, {"ketnet", "ketnet"},
    {"curiosity|curiositychannel", "curiosity"}, {"rtlcrime", "rtlcrime"}, {"crimeinvestigation", "crimeinvestigation"}, {"rtllounge", "rtllounge"},
    {"rtltelekids", "rtltelekids"}, {"sbs6classics", "sbs6classics"}, {"e|eentertainment", "eentertainment"}, {"npo1extra", "npo1extra"},
    {"npo2extra", "npo2extra"}, {"npopolitiek|npopolitiekennieuws", "npopolitiek"}, {"bbcone|bbc1", "bbcone"}, {"bbctwo|bbc2", "bbctwo"},
    {"bbcthree|bbc3", "bbcthree"}, {"bbcfour|bbc4", "bbcfour"}, {"bbcnews|bbcworldnews", "bbcworldnewseurope"}, {"euronews", "euronews"},
    {"pebbletv", "pebbletv"}, {"tv538", "tv538"}, {"omropfryslan", "omropfryslan"}, {"rtvnoord", "rtvnoord"}, {"rtvdrenthe|tvdrenthe", "tvdrenthe"},
    {"rtvoost|tvoost|oost", "tvoost"}, {"omroepgelderland|tvgelderland", "tvgelderland"}, {"omroepflevoland", "omroepflevoland"}, {"nh|nhtv|nhnieuws", "nhtv"},
    {"rtvutrecht", "rtvutrecht"}, {"omroepwest|tvwest", "tvwest"}, {"rijnmond|tvrijnmond|rtvrijnmond", "tvrijnmond"}, {"omroepzeeland", "omroepzeeland"},
    {"omroepbrabant", "omroepbrabant"}, {"l1|l1tv|l1limburg", "l1tv"}, {"at5", "at5"},
};
const Known npo[] = {{"npo1|nederland1", "npo-1"}, {"npo2|nederland2", "npo-2"}, {"npo3|nederland3|npo3zapp", "npo-3"}};

template<size_t N>
QString find(const Known (&list)[N], const QString &name)
{
    for (const Known &k : list) {
        if (QString::fromLatin1(k.names).split(QLatin1Char('|')).contains(name)) {
            return QString::fromLatin1(k.id);
        }
    }
    return {};
}

QString plain(const QString &name)
{
    QString out;
    const QString split = guideName(name).normalized(QString::NormalizationForm_D);
    for (const QChar c : split) {
        if ((c >= QLatin1Char('a') && c <= QLatin1Char('z')) || c.isDigit()) {
            out += c;
        }
    }
    return out;
}
}

QVariantList IptvModel::alternativesFor(const QString &name, const QString &epgId)
{
    const QString country = countryOf(name, epgId);
    const QString known = plain(name);
    const bool belgian = country == QLatin1String("be"), british = country == QLatin1String("uk") || country == QLatin1String("gb");
    if (known.isEmpty() || !(country.isEmpty() || country == QLatin1String("nl") || belgian || (british && known.startsWith(QLatin1String("bbc"))))) {
        return {};   // een Duitse of Spaanse zender hebben deze diensten niet
    }
    QVariantList out;
    const auto add = [&out](const char *service, const QString &url, bool direct) {
        out.append(QVariantMap{{QStringLiteral("service"), QString::fromLatin1(service)}, {QStringLiteral("url"), url}, {QStringLiteral("direct"), direct}});
    };
    if (const QString id = find(npo, known); !id.isEmpty()) {
        add("NPO Start", QStringLiteral("https://npo.nl/start/live/") + id, true);
    }
    if (const QString id = find(nlziet, known); !id.isEmpty()) {
        add("NLZIET", QStringLiteral("https://app.nlziet.nl/live/") + id, true);
    }
    add("Ziggo GO", QStringLiteral("https://www.ziggogo.tv"), false);
    add("KPN TV", QStringLiteral("https://tv.kpn.com"), false);
    add("Odido TV", QStringLiteral("https://tv.odido.nl"), false);
    add("Delta TV", QStringLiteral("https://tv.delta.nl"), false);
    return out;
}

QVariantList IptvModel::alternativesForUrl(const QString &url) const
{
    const Channel *channel = channelByUrl(url);
    if (!channel || adultPattern().match(channel->group + QLatin1Char('\n') + channel->name).hasMatch()) {
        return {};
    }
    return alternativesFor(channel->matchName(), channel->epgId);
}

bool IptvModel::selfTestAlternatives()
{
    const auto url = [](const char *name, const char *service, const char *epg = "") {
        const QVariantList list = alternativesFor(QString::fromUtf8(name), QString::fromLatin1(epg));
        for (const QVariant &v : list) {
            const QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("service")) == QLatin1String(service)) {
                return m.value(QStringLiteral("url")).toString();
            }
        }
        return QString();
    };
    const bool ok = url("NL: SBS 6 HD", "NLZIET") == QLatin1String("https://app.nlziet.nl/live/sbs6") && url("NPO1 FHD", "NPO Start") == QLatin1String("https://npo.nl/start/live/npo-1")
                    && url("Eén", "NLZIET") == QLatin1String("https://app.nlziet.nl/live/een") && url("NL | RTL 4", "Ziggo GO") == QLatin1String("https://www.ziggogo.tv")
                    && url("RTL 4", "NPO Start").isEmpty() && url("DE: RTL 4", "Ziggo GO").isEmpty() && url("ES: Cine 1", "NLZIET").isEmpty()
                    && url("Onbekend TV", "NLZIET").isEmpty() && url("Onbekend TV", "KPN TV") == QLatin1String("https://tv.kpn.com");
    qInfo() << "Channel alternatives" << ok << url("NL: SBS 6 HD", "NLZIET") << url("NPO1 FHD", "NPO Start") << url("Eén", "NLZIET");
    return ok;
}
