// Tv-gidsen per land: standaard de landen waarvan er zenders in je lijst staan, zelf aan of uit te zetten.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "guidecountries.h"
#include "iptvshared.h"

using namespace iptvshared;

const QString &IptvModel::guideCountry(const Channel &c)
{
    if (c.country.isNull()) {
        c.country = guidecountries::detect(c.matchName(), c.epgId, c.edited ? c.ownerGroup : c.group);
        if (c.country.isNull()) {
            c.country = QStringLiteral("");   // bekeken, geen land gevonden
        }
    }
    return c.country;
}

void IptvModel::countCountries()
{
    m_countryCounts.clear();
    for (const Channel &c : std::as_const(m_all)) {
        // De gratis lijsten bevatten nieuwszenders uit de hele wereld: daarvoor geen dertig gidsen ophalen
        const bool free = c.source >= 0 && c.source < m_sources.size() && m_sources.at(c.source).toMap().value(QStringLiteral("free")).toBool();
        if (!c.builtin && !free && !guideCountry(c).isEmpty()) {
            ++m_countryCounts[guideCountry(c)];
        }
    }
    m_activeCountries.clear();
    const QStringList on = m_settings.value(QStringLiteral("iptv/guideOn")).toStringList();
    const QStringList off = m_settings.value(QStringLiteral("iptv/guideOff")).toStringList();
    for (const auto &country : guidecountries::all()) {
        const QString code = QString::fromLatin1(country.code);
        // Nederland staat altijd aan (nlGuideUrl)
        if (code == QLatin1String("nl") || on.contains(code) || (!off.contains(code) && m_countryCounts.value(code) > 0)) {
            m_activeCountries.insert(code);
        }
    }
}

QList<IptvModel::GuideFile> IptvModel::guideFiles() const
{
    QList<GuideFile> files;
    for (const QString &url : m_epgUrls) {
        const bool dutch = url == nlGuideUrl() || url == freeGuideUrl();
        files.append({url, dutch ? QStringList{QStringLiteral("nl")} : QStringList(), {}});
    }
    for (const auto &country : guidecountries::all()) {
        const QString code = QString::fromLatin1(country.code);
        if (!m_activeCountries.contains(code) || code == QLatin1String("nl")) {
            continue;
        }
        for (const QString &url : guidecountries::urls(country)) {
            const auto known = std::find_if(files.begin(), files.end(), [&url](const GuideFile &f) { return f.url == url; });
            if (known == files.end()) {
                files.append({url, {code}, {}});
            } else {
                known->countries << code;
            }
        }
    }
    return files;
}

QVariantList IptvModel::guideCountries() const
{
    const QStringList on = m_settings.value(QStringLiteral("iptv/guideOn")).toStringList();
    const QStringList off = m_settings.value(QStringLiteral("iptv/guideOff")).toStringList();
    QVariantList result;
    for (const auto &country : guidecountries::all()) {
        const QString code = QString::fromLatin1(country.code);
        if (code != QLatin1String("nl")) {
            result.append(QVariantMap{{QStringLiteral("code"), code}, {QStringLiteral("name"), tr(country.name)},
                                      {QStringLiteral("on"), m_activeCountries.contains(code)},
                                      {QStringLiteral("chosen"), on.contains(code) || off.contains(code)},
                                      {QStringLiteral("channels"), m_countryCounts.value(code)}});
        }
    }
    return result;
}

void IptvModel::setGuideCountry(const QString &code, bool enabled)
{
    QStringList on = m_settings.value(QStringLiteral("iptv/guideOn")).toStringList();
    QStringList off = m_settings.value(QStringLiteral("iptv/guideOff")).toStringList();
    on.removeAll(code);
    off.removeAll(code);
    (enabled ? on : off) << code;
    m_settings.setValue(QStringLiteral("iptv/guideOn"), on);
    m_settings.setValue(QStringLiteral("iptv/guideOff"), off);
    countCountries();
}

void IptvModel::setAllGuideCountries(const QString &mode)
{
    QStringList codes;
    for (const auto &country : guidecountries::all()) {
        codes << QString::fromLatin1(country.code);
    }
    m_settings.setValue(QStringLiteral("iptv/guideOn"), mode == QLatin1String("all") ? codes : QStringList());
    m_settings.setValue(QStringLiteral("iptv/guideOff"), mode == QLatin1String("none") ? codes : QStringList());
    countCountries();
}

bool IptvModel::selfTestCountries()
{
    const auto same = [](const char *a, const char *b) { return guideName(QString::fromUtf8(a)) == guideName(QString::fromUtf8(b)); };
    return guidecountries::selfTest()
           && same("BG: Планета Фолк HD", "Планета Фолк") && !same("БНТ 1", "БНТ 2") && same("DK: TV 2 FHD", "TV2") && same("|PL| TVP Łódź", "TVP Lodz")
           && same("SE: SVT1 ᴴᴰ", "SVT1") && same("TR: HABERTÜRK", "Haberturk") && same("NL: NPO 1 HD", "npo1") && same("RO - Pro TV", "Pro TV")
           && !same("TV 3", "TV 4");
}
