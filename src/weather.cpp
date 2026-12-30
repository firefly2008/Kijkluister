// SPDX-License-Identifier: GPL-2.0-or-later
#include "weather.h"

#include <QDate>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkReply>
#include <QTime>
#include <QTimeZone>
#include <QUrlQuery>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

Weather::Weather(QObject *parent)
    : QObject(parent)
{
    m_timer.setInterval(30 * 60 * 1000);
    connect(&m_timer, &QTimer::timeout, this, &Weather::refresh);
    m_timer.start();
}

void Weather::setEnabled(bool on)
{
    m_settings.setValue(QStringLiteral("weather/enabled"), on);
    Q_EMIT changed();
    if (on) {
        refresh();
    }
}

QString Weather::summary() const
{
    if (!m_available) {
        return {};
    }
    return QStringLiteral("%1°  %2").arg(m_temperature).arg(m_text);
}

void Weather::refresh()
{
    if (!enabled()) {
        return;
    }
    if (m_settings.contains(QStringLiteral("weather/lat")) || !qEnvironmentVariableIsEmpty("BIGSCREEN_TEST_WEATHER")) {
        fetch();
    } else {
        locate();
    }
}

// Ongeveer waar de computer staat (plaats van het internetadres); alleen bij de eerste keer
void Weather::locate()
{
    // Niet eindeloos wachten als de dienst niet antwoordt (dan later opnieuw)
    QNetworkRequest request(QUrl(QStringLiteral("https://get.geojs.io/v1/ip/geo.json")));
    request.setTransferTimeout(8000);
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const QJsonObject o = QJsonDocument::fromJson(reply->readAll()).object();
        const double lat = o.value(QStringLiteral("latitude")).toString().toDouble();
        const double lon = o.value(QStringLiteral("longitude")).toString().toDouble();
        if (reply->error() != QNetworkReply::NoError || (lat == 0 && lon == 0)) {
            qInfo() << "Weather: location unknown" << reply->errorString();
            return;
        }
        m_settings.setValue(QStringLiteral("weather/lat"), lat);
        m_settings.setValue(QStringLiteral("weather/lon"), lon);
        m_settings.setValue(QStringLiteral("weather/place"), o.value(QStringLiteral("city")).toString());
        fetch();
    });
}

void Weather::fetch()
{
    QUrl url(QStringLiteral("https://api.open-meteo.com/v1/forecast"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("latitude"), QString::number(m_settings.value(QStringLiteral("weather/lat")).toDouble(), 'f', 3));
    q.addQueryItem(QStringLiteral("longitude"), QString::number(m_settings.value(QStringLiteral("weather/lon")).toDouble(), 'f', 3));
    q.addQueryItem(QStringLiteral("current"), QStringLiteral("temperature_2m,weather_code,is_day"));
    q.addQueryItem(QStringLiteral("daily"), QStringLiteral("weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,precipitation_sum,wind_speed_10m_max,wind_direction_10m_dominant"));
    q.addQueryItem(QStringLiteral("timezone"), QStringLiteral("auto"));
    q.addQueryItem(QStringLiteral("forecast_days"), QStringLiteral("7"));
    url.setQuery(q);
    const QString test = qEnvironmentVariable("BIGSCREEN_TEST_WEATHER");   // zelftest zonder internet
    if (!test.isEmpty()) {
        url = QUrl(test);
    }
    QNetworkRequest request(url);
    request.setTransferTimeout(8000);
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const QJsonObject o = QJsonDocument::fromJson(reply->readAll()).object();
        const QJsonObject current = o.value(QStringLiteral("current")).toObject();
        if (reply->error() != QNetworkReply::NoError || current.isEmpty()) {
            qInfo() << "Weather: failed" << reply->errorString();
            return;
        }
        const int code = current.value(QStringLiteral("weather_code")).toInt();
        m_temperature = qRound(current.value(QStringLiteral("temperature_2m")).toDouble());
        m_code = code;
        m_codeAt = QDateTime::currentMSecsSinceEpoch();
        m_text = describe(code);
        m_icon = iconFor(code, current.value(QStringLiteral("is_day")).toInt(1) == 1);
        m_days.clear();
        const QJsonObject daily = o.value(QStringLiteral("daily")).toObject();
        const QJsonArray dates = daily.value(QStringLiteral("time")).toArray();
        const auto number = [&daily](const QString &key, int i) { return daily.value(key).toArray().at(i).toDouble(); };
        for (int i = 0; i < dates.size(); ++i) {
            const QDate date = QDate::fromString(dates.at(i).toString(), Qt::ISODate);
            const int dcode = daily.value(QStringLiteral("weather_code")).toArray().at(i).toInt();
            m_days.append(QVariantMap{
                {QStringLiteral("day"), i == 0 ? tr("Vandaag") : i == 1 ? tr("Morgen") : QLocale().toString(date, QStringLiteral("dddd"))},
                {QStringLiteral("date"), date.toString(QStringLiteral("dd-MM"))},
                {QStringLiteral("icon"), iconFor(dcode, true)},
                {QStringLiteral("text"), describe(dcode)},
                {QStringLiteral("max"), qRound(daily.value(QStringLiteral("temperature_2m_max")).toArray().at(i).toDouble())},
                {QStringLiteral("min"), qRound(daily.value(QStringLiteral("temperature_2m_min")).toArray().at(i).toDouble())},
                {QStringLiteral("rain"), daily.value(QStringLiteral("precipitation_probability_max")).toArray().at(i).toInt()},
                {QStringLiteral("millimeters"), QLocale().toString(number(QStringLiteral("precipitation_sum"), i), 'f', 1)},
                {QStringLiteral("beaufort"), beaufort(number(QStringLiteral("wind_speed_10m_max"), i))},
                {QStringLiteral("windFrom"), windFrom(number(QStringLiteral("wind_direction_10m_dominant"), i))},
            });
        }
        m_available = true;
        qInfo().noquote() << "Weather:" << place() << summary();
        Q_EMIT changed();
    });
}

QVariantMap Weather::sky(double when) const
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    // Plaats niet bekend: de tijdzone zegt ongeveer hoe ver oostelijk de computer staat
    const bool known = m_settings.contains(QStringLiteral("weather/lat"));
    const double lat = known ? m_settings.value(QStringLiteral("weather/lat")).toDouble() : 50;
    const double lon = known ? m_settings.value(QStringLiteral("weather/lon")).toDouble()
                             : QDateTime::currentDateTime().timeZone().standardTimeOffset(QDateTime::currentDateTime()) / 240.0;
    // Weer van uren geleden (geen internet) niet blijven tonen
    const bool fresh = m_available && enabled() && now - m_codeAt < 3 * 3600 * 1000;
    return skyFor(fresh ? m_code : -1, lat, lon, when > 0 ? qint64(when) : now);
}

QVariantMap Weather::skyFor(int code, double latitude, double longitude, qint64 when)
{
    using std::numbers::pi;
    const double rad = pi / 180;
    // Zonnestand met de korte formules uit de Astronomical Almanac: ruim nauwkeurig genoeg voor een achtergrond
    const double n = when / 86400000.0 - 10957.5;   // dagen sinds 1 januari 2000, 12 uur
    const double g = (357.528 + 0.9856003 * n) * rad;
    const double lambda = (280.460 + 0.9856474 * n + 1.915 * std::sin(g) + 0.020 * std::sin(2 * g)) * rad;
    const double tilt = 23.439 * rad;
    const double declination = std::asin(std::sin(tilt) * std::sin(lambda));
    const double ascension = std::atan2(std::cos(tilt) * std::sin(lambda), std::cos(lambda));
    const double sidereal = (280.46062 + 360.98564737 * n + longitude) * rad;
    const double hour = std::remainder(sidereal - ascension, 2 * pi);   // 0 = zon op het hoogst, negatief = ochtend
    const double lat = latitude * rad;
    const double height = std::asin(std::sin(lat) * std::sin(declination) + std::cos(lat) * std::cos(declination) * std::cos(hour)) / rad;
    // Van links naar rechts door beeld; op het zuidelijk halfrond andersom
    const double half = std::acos(std::clamp(-std::tan(lat) * std::tan(declination), -1.0, 1.0));   // halve daglengte
    double part;
    if (height > -1) {
        part = 0.5 + 0.5 * hour / std::max(half, 0.2);
    } else {
        part = ((hour > 0 ? hour : hour + 2 * pi) - half) / std::max(2 * (pi - half), 0.2);
    }
    part = 0.12 + 0.76 * std::clamp(part, 0.0, 1.0);
    const double age = (n - 5.26) / 29.530588;      // nieuwe maan op 6 januari 2000

    const bool drizzle = code >= 51 && code <= 57;
    const bool showers = code >= 80 && code <= 82;
    const bool thunder = code >= 95;
    const bool snowing = (code >= 71 && code <= 77) || code == 85 || code == 86;
    // Laatste cijfer van de code: 1 of 0 licht, 3 matig, 5 zwaar (bij buien 0, 1 en 2)
    const double rain = drizzle ? 0.35 : code == 61 || code == 66 || code == 80 ? 0.5 : code == 65 || code == 67 || code == 82 || thunder ? 1.0
                      : (code >= 61 && code <= 67) || showers ? 0.75 : 0.0;
    const double snow = !snowing ? 0.0 : code == 71 || code == 77 || code == 85 ? 0.55 : 1.0;
    const double cloud = code < 0 ? 0.3 : code == 0 ? 0.0 : code == 1 ? 0.25 : code == 2 ? 0.5 : code == 45 || code == 48 ? 0.6
                       : showers || code == 85 || code == 86 ? 0.8 : 1.0;
    return {
        {QStringLiteral("sun"), height},
        {QStringLiteral("across"), latitude < 0 ? 1 - part : part},
        {QStringLiteral("moon"), age - std::floor(age)},
        {QStringLiteral("cloud"), cloud},
        {QStringLiteral("rain"), rain},
        {QStringLiteral("snow"), snow},
        {QStringLiteral("fog"), code == 45 || code == 48 ? 1.0 : 0.0},
        {QStringLiteral("storm"), thunder ? 1.0 : 0.0},
    };
}

bool Weather::rainArea() const
{
    // Zo ver reikt de regenverwachting van Buienradar ongeveer
    const double lat = m_settings.value(QStringLiteral("weather/lat")).toDouble();
    const double lon = m_settings.value(QStringLiteral("weather/lon")).toDouble();
    return !qEnvironmentVariableIsEmpty("BIGSCREEN_TEST_RAIN") || (lat > 49.4 && lat < 54 && lon > 2 && lon < 7.6);
}

void Weather::refreshRain()
{
    if (!enabled() || !rainArea()) {
        return;
    }
    QUrl url(QStringLiteral("https://gpsgadget.buienradar.nl/data/raintext"));
    QUrlQuery q;
    // Twee decimalen (ongeveer een kilometer): genoeg voor een bui, en niet preciezer dan nodig
    q.addQueryItem(QStringLiteral("lat"), QString::number(m_settings.value(QStringLiteral("weather/lat")).toDouble(), 'f', 2));
    q.addQueryItem(QStringLiteral("lon"), QString::number(m_settings.value(QStringLiteral("weather/lon")).toDouble(), 'f', 2));
    url.setQuery(q);
    const QString test = qEnvironmentVariable("BIGSCREEN_TEST_RAIN");   // zelftest zonder internet
    QNetworkRequest request(test.isEmpty() ? url : QUrl(test));
    request.setTransferTimeout(8000);
    if (m_rain.isEmpty()) {
        m_rainText = tr("Regen ophalen…");
        Q_EMIT rainChanged();
    }
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const bool ok = reply->error() == QNetworkReply::NoError;
        m_rain = ok ? parseRain(reply->readAll()) : QVariantList();
        m_rainText = m_rain.isEmpty() ? tr("Buienradar is nu niet bereikbaar") : describeRain(m_rain);
        qInfo().noquote() << "Rain:" << m_rain.size() << (ok ? m_rainText : reply->errorString());
        Q_EMIT rainChanged();
    });
}

// Regels als "077|10:05": millimeter per uur = 10^((waarde - 109) / 32); 0 is droog
QVariantList Weather::parseRain(const QByteArray &data)
{
    QVariantList result;
    for (const QByteArray &line : data.split('\n')) {
        const QList<QByteArray> parts = line.trimmed().split('|');
        bool ok = false;
        const double value = QByteArray(parts.first()).replace(',', '.').toDouble(&ok);
        if (parts.size() != 2 || !ok || !QTime::fromString(QString::fromLatin1(parts.at(1)), QStringLiteral("HH:mm")).isValid()) {
            continue;
        }
        const double mm = value > 0 ? std::pow(10.0, (qMin(value, 255.0) - 109) / 32) : 0;
        result.append(QVariantMap{{QStringLiteral("time"), QString::fromLatin1(parts.at(1))}, {QStringLiteral("mm"), mm}});
    }
    return result;
}

QString Weather::describeRain(const QVariantList &rain)
{
    const auto mm = [&rain](qsizetype i) { return rain.at(i).toMap().value(QStringLiteral("mm")).toDouble(); };
    const auto time = [&rain](qsizetype i) { return rain.at(i).toMap().value(QStringLiteral("time")).toString(); };
    const auto wet = [&](qsizetype i) { return mm(i) >= 0.1; };
    qsizetype first = 0;
    while (first < rain.size() && !wet(first)) {
        ++first;
    }
    if (first == rain.size()) {
        return tr("Het blijft de komende twee uur droog");
    }
    // Einde van de bui: minstens tien minuten droog
    qsizetype end = first;
    double heaviest = 0;
    while (end < rain.size() && (wet(end) || (end + 1 < rain.size() && wet(end + 1)))) {
        heaviest = qMax(heaviest, mm(end));
        ++end;
    }
    const QString kind = heaviest < 1 ? tr("lichte regen") : heaviest < 5 ? tr("regen") : tr("zware regen");
    if (first > 0) {
        return end < rain.size() ? tr("Droog tot %1, daarna %2 tot %3").arg(time(first), kind, time(end)) : tr("Droog tot %1, daarna %2").arg(time(first), kind);
    }
    return end < rain.size() ? tr("Nu %1, droog vanaf %2").arg(kind, time(end)) : tr("Nu %1, dat blijft de komende twee uur zo").arg(kind);
}

void Weather::searchPlaces(const QString &query)
{
    QUrl url(QStringLiteral("https://geocoding-api.open-meteo.com/v1/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("name"), query.trimmed());
    q.addQueryItem(QStringLiteral("count"), QStringLiteral("8"));
    q.addQueryItem(QStringLiteral("language"), QStringLiteral("nl"));
    url.setQuery(q);
    QNetworkRequest request(url);
    request.setTransferTimeout(8000);
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_places.clear();
        const QJsonArray results = QJsonDocument::fromJson(reply->readAll()).object().value(QStringLiteral("results")).toArray();
        for (const QJsonValue &v : results) {
            const QJsonObject r = v.toObject();
            QStringList where{r.value(QStringLiteral("admin1")).toString(), r.value(QStringLiteral("country")).toString()};
            where.removeAll(QString());
            m_places.append(QVariantMap{
                {QStringLiteral("name"), r.value(QStringLiteral("name")).toString()},
                {QStringLiteral("detail"), where.join(QStringLiteral(", "))},
                {QStringLiteral("lat"), r.value(QStringLiteral("latitude")).toDouble()},
                {QStringLiteral("lon"), r.value(QStringLiteral("longitude")).toDouble()},
            });
        }
        Q_EMIT placesChanged();
    });
}

void Weather::choosePlace(int index)
{
    if (index < 0 || index >= m_places.size()) {
        return;
    }
    const QVariantMap p = m_places.at(index).toMap();
    m_settings.setValue(QStringLiteral("weather/lat"), p.value(QStringLiteral("lat")));
    m_settings.setValue(QStringLiteral("weather/lon"), p.value(QStringLiteral("lon")));
    m_settings.setValue(QStringLiteral("weather/place"), p.value(QStringLiteral("name")));
    m_settings.setValue(QStringLiteral("weather/enabled"), true);
    m_rain.clear();   // die was van de vorige plaats
    m_rainText.clear();
    Q_EMIT rainChanged();
    Q_EMIT changed();
    fetch();
}

QString Weather::describe(int code)
{
    if (code == 0) return tr("helder");
    if (code == 1) return tr("vrijwel helder");
    if (code == 2) return tr("half bewolkt");
    if (code == 3) return tr("bewolkt");
    if (code == 45 || code == 48) return tr("mist");
    if (code >= 51 && code <= 57) return tr("motregen");
    if (code >= 61 && code <= 67) return tr("regen");
    if (code >= 71 && code <= 77) return tr("sneeuw");
    if (code >= 80 && code <= 82) return tr("buien");
    if (code == 85 || code == 86) return tr("sneeuwbuien");
    if (code >= 95) return tr("onweer");
    return {};
}

int Weather::beaufort(double kmh)
{
    static const double limits[] = {1, 6, 12, 20, 29, 39, 50, 62, 75, 89, 103, 118};   // vanaf windkracht 1, 2, …
    return int(std::upper_bound(std::begin(limits), std::end(limits), kmh) - std::begin(limits));
}

QString Weather::windFrom(double degrees)
{
    const QStringList names{tr("N"), tr("NO"), tr("O"), tr("ZO"), tr("Z"), tr("ZW"), tr("W"), tr("NW")};
    return names.at(qRound(degrees / 45) % 8);
}

QString Weather::iconFor(int code, bool day)
{
    if (code == 0) return day ? QStringLiteral("☀️") : QStringLiteral("🌙");
    if (code == 1 || code == 2) return day ? QStringLiteral("⛅") : QStringLiteral("☁️");
    if (code == 3) return QStringLiteral("☁️");
    if (code == 45 || code == 48) return QStringLiteral("🌫️");
    if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) return QStringLiteral("🌧️");
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return QStringLiteral("❄️");
    if (code >= 95) return QStringLiteral("⛈️");
    return QStringLiteral("🌡️");
}
