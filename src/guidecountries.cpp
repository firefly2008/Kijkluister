// Tv-gidsen per land: welke landen er zijn, waar hun gids staat, en bij welk land een zender hoort.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "guidecountries.h"

#include <QCoreApplication>
#include <QHash>
#include <QRegularExpression>

namespace guidecountries {

const QList<Country> &all()
{
    // De dwergstaten staan in de gids van hun buurland
    static const QList<Country> list{
        {"nl", QT_TRANSLATE_NOOP("IptvModel", "Nederland"), "NL1", "nl|nld|ned|nederland|netherlands|holland|dutch"},
        {"al", QT_TRANSLATE_NOOP("IptvModel", "Albanië"), "AL1", "al|alb|albanie|albania|shqip|shqiperia"},
        {"ad", QT_TRANSLATE_NOOP("IptvModel", "Andorra"), "ES1", "ad|and|andorra"},
        {"be", QT_TRANSLATE_NOOP("IptvModel", "België"), "BE2", "be|bel|vl|belgie|belgium|belgique|vlaanderen|wallonie"},
        {"ba", QT_TRANSLATE_NOOP("IptvModel", "Bosnië en Herzegovina"), "BA1", "ba|bih|bosnie|bosnia|bosna"},
        {"bg", QT_TRANSLATE_NOOP("IptvModel", "Bulgarije"), "BG1", "bg|bul|bgr|bulgarije|bulgaria"},
        {"cy", QT_TRANSLATE_NOOP("IptvModel", "Cyprus"), "CY1", "cy|cyp|cyprus|kypros"},
        {"dk", QT_TRANSLATE_NOOP("IptvModel", "Denemarken"), "DK1", "dk|den|dnk|denemarken|denmark|danmark"},
        {"de", QT_TRANSLATE_NOOP("IptvModel", "Duitsland"), "DE1", "de|ger|deu|duitsland|germany|deutschland|german"},
        {"ee", QT_TRANSLATE_NOOP("IptvModel", "Estland"), "+ee", "ee|est|estland|estonia|eesti"},
        {"fi", QT_TRANSLATE_NOOP("IptvModel", "Finland"), "FI1", "fi|fin|finland|suomi"},
        {"fr", QT_TRANSLATE_NOOP("IptvModel", "Frankrijk"), "FR1", "fr|fra|frankrijk|france"},
        {"gr", QT_TRANSLATE_NOOP("IptvModel", "Griekenland"), "GR1", "gr|gre|grc|griekenland|greece|hellas|greek"},
        {"hu", QT_TRANSLATE_NOOP("IptvModel", "Hongarije"), "HU1", "hu|hun|hongarije|hungary|magyar|magyarorszag"},
        {"ie", QT_TRANSLATE_NOOP("IptvModel", "Ierland"), "IE1", "ie|irl|ierland|ireland|irish"},
        {"is", QT_TRANSLATE_NOOP("IptvModel", "IJsland"), "+is", "is|isl|ijsland|iceland|island"},
        {"it", QT_TRANSLATE_NOOP("IptvModel", "Italië"), "IT1", "it|ita|italie|italy|italia"},
        {"xk", QT_TRANSLATE_NOOP("IptvModel", "Kosovo"), "+xk AL1", "xk|kos|ks|kosovo|kosova"},
        {"hr", QT_TRANSLATE_NOOP("IptvModel", "Kroatië"), "HR1", "hr|cro|hrv|kroatie|croatia|hrvatska"},
        {"lv", QT_TRANSLATE_NOOP("IptvModel", "Letland"), "LV1", "lv|lat|lva|letland|latvia|latvija"},
        {"li", QT_TRANSLATE_NOOP("IptvModel", "Liechtenstein"), "CH1", "li|lie|liechtenstein"},
        {"lt", QT_TRANSLATE_NOOP("IptvModel", "Litouwen"), "LT1", "lt|ltu|litouwen|lithuania|lietuva"},
        {"lu", QT_TRANSLATE_NOOP("IptvModel", "Luxemburg"), "LU1", "lu|lux|luxemburg|luxembourg"},
        {"mt", QT_TRANSLATE_NOOP("IptvModel", "Malta"), "MT1", "mt|mlt|malta"},
        {"md", QT_TRANSLATE_NOOP("IptvModel", "Moldavië"), "+md RO1", "md|mda|moldavie|moldova"},
        {"mc", QT_TRANSLATE_NOOP("IptvModel", "Monaco"), "FR1", "mc|mco|monaco"},
        {"me", QT_TRANSLATE_NOOP("IptvModel", "Montenegro"), "+me RS1 HR1", "me|mne|montenegro|crnagora"},
        {"mk", QT_TRANSLATE_NOOP("IptvModel", "Noord-Macedonië"), "+mk RS1", "mk|mkd|macedonie|macedonia|makedonija"},
        {"no", QT_TRANSLATE_NOOP("IptvModel", "Noorwegen"), "NO1", "no|nor|noorwegen|norway|norge"},
        {"ua", QT_TRANSLATE_NOOP("IptvModel", "Oekraïne"), "UA1", "ua|ukr|oekraine|ukraine|ukraina"},
        {"at", QT_TRANSLATE_NOOP("IptvModel", "Oostenrijk"), "AT1", "at|aut|oostenrijk|austria|osterreich"},
        {"pl", QT_TRANSLATE_NOOP("IptvModel", "Polen"), "PL1", "pl|pol|polen|poland|polska|polish"},
        {"pt", QT_TRANSLATE_NOOP("IptvModel", "Portugal"), "PT1", "pt|por|prt|portugal"},
        {"ro", QT_TRANSLATE_NOOP("IptvModel", "Roemenië"), "RO1 RO2", "ro|rom|rou|roemenie|romania"},
        {"ru", QT_TRANSLATE_NOOP("IptvModel", "Rusland"), "+ru", "ru|rus|rusland|russia|rossiya"},
        {"sm", QT_TRANSLATE_NOOP("IptvModel", "San Marino"), "IT1", "sm|smr|marino"},
        {"rs", QT_TRANSLATE_NOOP("IptvModel", "Servië"), "RS1", "rs|srb|servie|serbia|srbija|exyu|yugoslavia"},
        {"si", QT_TRANSLATE_NOOP("IptvModel", "Slovenië"), "+si", "si|slo|svn|slovenie|slovenia|slovenija"},
        {"sk", QT_TRANSLATE_NOOP("IptvModel", "Slowakije"), "SK1", "sk|svk|slowakije|slovakia|slovensko"},
        {"es", QT_TRANSLATE_NOOP("IptvModel", "Spanje"), "ES1", "es|esp|spa|spanje|spain|espana"},
        {"cz", QT_TRANSLATE_NOOP("IptvModel", "Tsjechië"), "CZ1", "cz|cze|tsjechie|czech|czechia|cesko"},
        {"tr", QT_TRANSLATE_NOOP("IptvModel", "Turkije"), "TR3 TR1", "tr|tur|turkije|turkey|turkiye|turk|turkish"},
        {"va", QT_TRANSLATE_NOOP("IptvModel", "Vaticaanstad"), "IT1", "va|vat|vaticaanstad|vatican|vaticano"},
        {"uk", QT_TRANSLATE_NOOP("IptvModel", "Verenigd Koninkrijk"), "UK1", "uk|gb|gbr|eng|en|kingdom|britain|england|engeland|koninkrijk|british"},
        {"by", QT_TRANSLATE_NOOP("IptvModel", "Wit-Rusland"), "+by UA1", "by|blr|witrusland|belarus"},
        {"se", QT_TRANSLATE_NOOP("IptvModel", "Zweden"), "SE1", "se|swe|zweden|sweden|sverige"},
        {"ch", QT_TRANSLATE_NOOP("IptvModel", "Zwitserland"), "CH1", "ch|sui|swi|che|zwitserland|switzerland|schweiz|suisse"},
    };
    return list;
}

QStringList urls(const Country &country)
{
    QStringList result;
    // Zelftest: nagebootste gidsen van scripts/testtv.py
    if (const QString test = qEnvironmentVariable("BIGSCREEN_TEST_GUIDES"); !test.isEmpty()) {
        return {test + QLatin1Char('/') + QString::fromLatin1(country.code) + QStringLiteral(".xml.gz")};
    }
    for (const QString &file : QString::fromLatin1(country.files).split(QLatin1Char(' '))) {
        // Landen zonder kant-en-klare gids maakt de repo kijkluister-epg elke nacht zelf (workflow "Tv-gids per land")
        result << (file.startsWith(QLatin1Char('+'))
                       ? QStringLiteral("https://raw.githubusercontent.com/firefly2008/kijkluister-epg/landen/%1.xml.gz").arg(file.mid(1))
                       : QStringLiteral("https://epgshare01.online/epgshare01/epg_ripper_%1.xml.gz").arg(file));
    }
    return result;
}

namespace {
QString byAlias(const QString &word)
{
    static const QHash<QString, QString> map = [] {
        QHash<QString, QString> m;
        for (const Country &c : all()) {
            for (const QString &alias : QString::fromLatin1(c.aliases).split(QLatin1Char('|'))) {
                m.insert(alias, QString::fromLatin1(c.code));
            }
        }
        return m;
    }();
    return map.value(word);
}

QString plain(const QString &text)
{
    static const QRegularExpression marks(QStringLiteral("[\\x{0300}-\\x{036f}]"));
    return text.normalized(QString::NormalizationForm_D).toLower().remove(marks);
}

QString prefixCountry(const QString &text)
{
    // "SE: ", "|SE| ", "[SE] ", "SE ┃ " en "SE - "; ook "EX-YU: "
    static const QRegularExpression prefix(QStringLiteral("^\\s*[|\\[(┃▎]*\\s*(ex-?yu|\\p{L}{2,14})\\s*(?:[:|\\])┃▎•]|\\s[-–]\\s)"));
    const auto m = prefix.match(text);
    return m.hasMatch() ? byAlias(m.captured(1).remove(QLatin1Char('-'))) : QString();
}
}

QString detect(const QString &name, const QString &epgId, const QString &group)
{
    if (const QString code = prefixCountry(plain(name)); !code.isEmpty()) {
        return code;
    }
    static const QRegularExpression suffix(QStringLiteral("\\.([a-z]{2})(?:@\\w+)?$"), QRegularExpression::CaseInsensitiveOption);
    if (const auto m = suffix.match(epgId); m.hasMatch()) {
        if (const QString code = byAlias(m.captured(1).toLower()); !code.isEmpty()) {
            return code;
        }
    }
    const QString category = plain(group).trimmed();
    if (const QString code = prefixCountry(category); !code.isEmpty()) {
        return code;
    }
    static const QRegularExpression other(QStringLiteral("[^\\p{L}]+"));
    const QStringList words = category.split(other, Qt::SkipEmptyParts);
    for (const QString &word : words) {
        // Korte codes alleen als de categorie verder niets zegt: "is" en "no" zijn ook gewone woorden
        if (word.size() >= 4 || words.size() == 1) {
            if (const QString code = byAlias(word); !code.isEmpty()) {
                return code;
            }
        }
    }
    return {};
}

QString otherName(const QString &country, const QString &name)
{
    static const QHash<QString, QString> names{
        {QStringLiteral("uk/bbcone"), QStringLiteral("bbconelon")}, {QStringLiteral("uk/bbc1"), QStringLiteral("bbconelon")},
        {QStringLiteral("uk/bbc2"), QStringLiteral("bbctwo")}, {QStringLiteral("uk/itv"), QStringLiteral("itv1")},
        {QStringLiteral("ie/rte1"), QStringLiteral("rteone")}, {QStringLiteral("ie/rte2"), QStringLiteral("rtetwo")},
        {QStringLiteral("de/pro7"), QStringLiteral("prosieben")}, {QStringLiteral("de/ard"), QStringLiteral("daserste")},
        {QStringLiteral("de/ard1"), QStringLiteral("daserste")}, {QStringLiteral("de/kabel1"), QStringLiteral("kabeleins")},
        {QStringLiteral("de/rtl2"), QStringLiteral("rtlzwei")},
        {QStringLiteral("gr/ert1"), QStringLiteral("ερτ1")}, {QStringLiteral("gr/ert2"), QStringLiteral("ερτ2")},
        {QStringLiteral("gr/ert3"), QStringLiteral("ερτ3")}, {QStringLiteral("gr/ertnews"), QStringLiteral("ερτnews")},
        {QStringLiteral("gr/open"), QStringLiteral("openbeyond")},
        {QStringLiteral("hr/hrt1"), QStringLiteral("htv1")}, {QStringLiteral("hr/hrt2"), QStringLiteral("htv2")},
        {QStringLiteral("hr/hrt3"), QStringLiteral("htv3")}, {QStringLiteral("hr/hrt4"), QStringLiteral("htv4")},
        {QStringLiteral("bg/nova"), QStringLiteral("нователевизия")}, {QStringLiteral("bg/нова"), QStringLiteral("нователевизия")},
        {QStringLiteral("bg/diema"), QStringLiteral("диема")}, {QStringLiteral("bg/bnt1"), QStringLiteral("бнт1")},
        {QStringLiteral("bg/bnt2"), QStringLiteral("бнт2")},
        {QStringLiteral("lt/tv3"), QStringLiteral("tv3lt")}, {QStringLiteral("al/vizionplus"), QStringLiteral("vizion+")},
        {QStringLiteral("lu/rtlteleletzebuerg"), QStringLiteral("rtlletzebuerg")},
        {QStringLiteral("ua/1+1"), QStringLiteral("1+1украіна")}, {QStringLiteral("ua/inter"), QStringLiteral("інтер")},
        {QStringLiteral("ua/stb"), QStringLiteral("стб")}, {QStringLiteral("ua/novyi"), QStringLiteral("новыиканал")},
        {QStringLiteral("no/tv2"), QStringLiteral("tv2direkte")},      // TV 2 zelf is in de Noorse gids de Deense zender
        {QStringLiteral("nl/rtvoost"), QStringLiteral("oost")}, {QStringLiteral("nl/rijnmond"), QStringLiteral("rtvrijnmond")},
        {QStringLiteral("nl/omroepwest"), QStringLiteral("rtvwest")},
    };
    return names.value(country + QLatin1Char('/') + name);
}

bool selfTest()
{
    const auto is = [](const char *name, const char *id, const char *group, const char *code) {
        const QString found = detect(QString::fromUtf8(name), QString::fromUtf8(id), QString::fromUtf8(group));
        if (found != QLatin1String(code)) {
            qWarning("Guide country: %s / %s / %s gives %s, not %s", name, id, group, qPrintable(found), code);
        }
        return found == QLatin1String(code);
    };
    bool ok = is("SE: SVT1 HD", "", "", "se") && is("|UK| BBC One", "", "", "uk") && is("[GR] ANT1", "", "", "gr") && is("RO - Pro TV", "", "", "ro")
              && is("EX-YU: HRT 1", "", "", "rs") && is("SVT1", "SVT1.se@HD", "", "se") && is("BBC One", "BBCOne.gb", "", "uk")
              && is("ORF 1", "", "Österreich HD", "at") && is("TRT 1", "", "TR | ULUSAL", "tr") && is("Rai 1", "", "Italië", "it")
              && is("HD: RTL 4", "", "", "") && is("US: HBO", "", "", "") && is("BBC - One", "", "", "") && is("Film", "", "This is no fun", "")
              && is("SI: POP TV", "x.us", "Sweden", "si");
    for (const Country &c : all()) {
        ok = ok && !urls(c).isEmpty() && byAlias(QString::fromLatin1(c.code)) == QLatin1String(c.code);
    }
    return ok;
}

} // namespace guidecountries
