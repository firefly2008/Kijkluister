// Reservezender (4.27.1): valt een zender uit, dan dezelfde zender op een ander adres zoeken.
// Zelfde zender = zelfde naam zonder toevoegingen als HD, 4K of "NL:" (guideName), en niet uit een ander land.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "iptvshared.h"
#include "streamoptions.h"

using namespace iptvshared;

// Land voor de naam ("NL: RTL 4", "DE | RTL") of aan het eind van de gids-id ("RTL4.nl"); leeg = onbekend
QString IptvModel::countryOf(const QString &name, const QString &epgId)
{
    static const QRegularExpression prefix(QStringLiteral("^\\s*([a-z]{2,3})\\s*[:|]"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression suffix(QStringLiteral("\\.([a-z]{2})(?:@\\w+)?$"), QRegularExpression::CaseInsensitiveOption);
    if (const auto m = prefix.match(name); m.hasMatch()) {
        const QString code = m.captured(1).toLower();
        // Kwaliteit in plaats van een land ("HD: RTL 4")
        if (code != QLatin1String("hd") && code != QLatin1String("sd") && code != QLatin1String("fhd") && code != QLatin1String("uhd")) {
            return code == QLatin1String("nld") ? QStringLiteral("nl") : code;
        }
    }
    const auto m = suffix.match(epgId);
    return m.hasMatch() ? m.captured(1).toLower() : QString();
}

bool IptvModel::sameChannel(const Channel &a, const Channel &b)
{
    if (guideName(a.matchName()) != guideName(b.matchName())) {
        return false;
    }
    const QString ca = countryOf(a.matchName(), a.epgId), cb = countryOf(b.matchName(), b.epgId);
    return ca.isEmpty() || cb.isEmpty() || ca == cb;
}

QVariantMap IptvModel::reserveFor(const QString &url, const QStringList &tried, bool hideAdult) const
{
    const Channel *wanted = channelByUrl(url);
    if (!wanted || wanted->url.startsWith(webPrefix)) {
        return {};
    }
    const Channel *best = nullptr;
    int bestScore = -1;
    for (const Channel &c : m_all) {
        // Webzenders (NPO, RTL) staan alleen op de site van de omroep
        if (c.url.startsWith(webPrefix) || tried.contains(c.url) || isOff(c)
            || m_states.value(c.url).state == Dead || !sameChannel(*wanted, c)) {
            continue;
        }
        if (hideAdult && adultPattern().match(c.group + QLatin1Char('\n') + c.name).hasMatch()) {
            continue;
        }
        // Een andere bron helpt het vaakst: bij dezelfde aanbieder is meestal alles weg
        const int score = (c.source != wanted->source ? 2 : 0) + (!c.epgId.isEmpty() && c.epgId == wanted->epgId ? 1 : 0);
        if (score > bestScore) {
            best = &c;
            bestScore = score;
        }
    }
    if (!best) {
        return {};
    }
    const QString source = best->source >= 0 && best->source < m_sources.size()
                               ? m_sources.at(best->source).toMap().value(QStringLiteral("name")).toString() : best->group;
    return {{QStringLiteral("name"), best->name}, {QStringLiteral("logo"), best->logo}, {QStringLiteral("group"), best->group},
            {QStringLiteral("url"), best->url}, {QStringLiteral("archiveDays"), best->catchupDays}, {QStringLiteral("source"), source}};
}

bool IptvModel::hasOptions(const QString &url) const
{
    return StreamOptions::has(url);
}

QString IptvModel::shareOptions(const QString &url, const QString &archive) const
{
    // Elke stap bij het terugspoelen is een nieuw adres: alleen het laatste onthouden
    static QString last;
    if (!last.isEmpty() && last != archive && !channelByUrl(last)) {
        StreamOptions::set(last, {});
    }
    last = archive;
    StreamOptions::set(archive, StreamOptions::headersFor(url));
    return archive;
}

// Na het laden van de lijst: alles wat ffmpeg start vraagt de koppen op bij StreamOptions
void IptvModel::registerOptions() const
{
    StreamOptions::clear();
    int count = 0;
    for (const Channel &c : m_all) {
        if (!c.options.isEmpty()) {
            StreamOptions::set(c.url, StreamOptions::fromText(c.options));
            ++count;
        }
    }
    if (count > 0) {
        qInfo() << "IPTV: channels with their own headers:" << count;
    }
}

bool IptvModel::selfTestReserve()
{
    const auto same = [](const char *a, const char *idA, const char *b, const char *idB) {
        Channel x, y;
        x.name = QString::fromUtf8(a);
        x.epgId = QString::fromUtf8(idA);
        y.name = QString::fromUtf8(b);
        y.epgId = QString::fromUtf8(idB);
        return sameChannel(x, y);
    };
    const bool ok = same("NL: RTL 4 HD", "", "RTL 4", "RTL4.nl") && same("NPO 1 [backup]", "", "NPO 1 FHD", "") && same("HD: SBS 6", "", "NL | SBS 6", "")
                    && !same("DE: RTL", "", "NL: RTL", "") && !same("Sky Sport 1", "Sky.it", "Sky Sport 1", "Sky.de") && !same("RTL 4", "", "RTL 5", "")
                    && !same("NPO 1", "", "NPO 1 +1", "") && !same("NL: Eén", "", "BE: Eén", "");
    return ok && StreamOptions::selfTest();
}
