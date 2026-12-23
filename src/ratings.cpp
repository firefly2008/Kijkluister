// SPDX-License-Identifier: GPL-2.0-or-later
#include "ratings.h"

#include <QDebug>
#include <QFile>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

#include "iptvmodel.h"
#include "medialibrary.h"
#include "paths.h"
#include "securestore.h"

Ratings::Ratings(const QString &dataDir, MediaLibrary *library, QObject *parent)
    : QObject(parent)
    , m_dataDir(dataDir)
    , m_library(library)
{
    m_items = QJsonDocument::fromJson(SecureStore::readFile(file())).object().toVariantMap();
}

QString Ratings::file() const
{
    const QString profile = currentProfile();
    return m_dataDir + QStringLiteral("/ratings%1.json").arg(profile.isEmpty() ? QString() : QLatin1Char('-') + profile);
}

QString Ratings::keyOf(const QVariantMap &item)
{
    // Op titel en jaar, niet op het pad: zo blijft de duim als het bestand verhuist
    return item.value(QStringLiteral("kind")).toString() + QLatin1Char('|') + item.value(QStringLiteral("title")).toString().trimmed().toLower()
           + QLatin1Char('|') + item.value(QStringLiteral("year")).toString();
}

int Ratings::rating(const QVariantMap &item) const
{
    return m_items.value(keyOf(item)).toMap().value(QStringLiteral("value")).toInt();
}

void Ratings::rate(const QVariantMap &item, int value)
{
    if (item.value(QStringLiteral("title")).toString().trimmed().isEmpty()) {
        return;
    }
    const QString key = keyOf(item);
    if (value == 0 || rating(item) == value) {
        m_items.remove(key);
    } else {
        m_items.insert(key, QVariantMap{{QStringLiteral("title"), item.value(QStringLiteral("title"))},
                                        {QStringLiteral("genres"), item.value(QStringLiteral("genres"))},
                                        {QStringLiteral("value"), value > 0 ? 1 : -1}});
    }
    SecureStore::writeFile(file(), QJsonDocument(QJsonObject::fromVariantMap(m_items)).toJson(QJsonDocument::Compact));
    ++m_revision;
    qInfo() << "Rating" << rating(item) << "of" << m_items.size();
    Q_EMIT changed();
}

int Ratings::titleRating(const QString &title) const
{
    const QString key = IptvModel::titleKey(title);
    for (const QVariant &v : m_items) {
        const QVariantMap m = v.toMap();
        if (IptvModel::titleKey(m.value(QStringLiteral("title")).toString()) == key) {
            return m.value(QStringLiteral("value")).toInt();
        }
    }
    return 0;
}

QStringList Ratings::genreWords(const QString &genres)
{
    // TMDB, TVmaze en de tv-gids noemen hetzelfde genre net anders
    static const QHash<QString, QString> same{
        {QStringLiteral("comedy"), QStringLiteral("komedie")}, {QStringLiteral("humor"), QStringLiteral("komedie")}, {QStringLiteral("cabaret"), QStringLiteral("komedie")},
        {QStringLiteral("crime"), QStringLiteral("misdaad")}, {QStringLiteral("krimi"), QStringLiteral("misdaad")}, {QStringLiteral("politie"), QStringLiteral("misdaad")},
        {QStringLiteral("action"), QStringLiteral("actie")}, {QStringLiteral("adventure"), QStringLiteral("avontuur")},
        {QStringLiteral("documentary"), QStringLiteral("documentaire")}, {QStringLiteral("docu"), QStringLiteral("documentaire")},
        {QStringLiteral("family"), QStringLiteral("familie")}, {QStringLiteral("kids"), QStringLiteral("familie")}, {QStringLiteral("kinderen"), QStringLiteral("familie")}, {QStringLiteral("jeugd"), QStringLiteral("familie")},
        {QStringLiteral("history"), QStringLiteral("historisch")}, {QStringLiteral("geschiedenis"), QStringLiteral("historisch")},
        {QStringLiteral("music"), QStringLiteral("muziek")}, {QStringLiteral("mystery"), QStringLiteral("mysterie")},
        {QStringLiteral("romance"), QStringLiteral("romantiek")}, {QStringLiteral("romantisch"), QStringLiteral("romantiek")}, {QStringLiteral("romantic"), QStringLiteral("romantiek")},
        {QStringLiteral("war"), QStringLiteral("oorlog")}, {QStringLiteral("animation"), QStringLiteral("animatie")}, {QStringLiteral("nature"), QStringLiteral("natuur")},
        {QStringLiteral("sciencefiction"), QStringLiteral("scifi")}, {QStringLiteral("sports"), QStringLiteral("sport")}, {QStringLiteral("news"), QStringLiteral("nieuws")},
    };
    // Zeggen niets over smaak
    static const QStringList skip{QStringLiteral("en"), QStringLiteral("and"), QStringLiteral("film"), QStringLiteral("films"), QStringLiteral("movie"),
                                  QStringLiteral("serie"), QStringLiteral("series"), QStringLiteral("tv"), QStringLiteral("programma")};
    static const QRegularExpression science(QStringLiteral("sci(ence)?[ -]?fi(ction)?"));
    static const QRegularExpression split(QStringLiteral("[^\\p{L}]+"));
    QString text = genres.toLower();
    text.replace(science, QStringLiteral("scifi"));
    QStringList words;
    for (const QString &w : text.split(split, Qt::SkipEmptyParts)) {
        const QString word = same.value(w, w);
        if (!skip.contains(word) && !words.contains(word)) {
            words << word;
        }
    }
    return words;
}

double Ratings::taste(const QString &genres) const
{
    QHash<QString, int> score;
    for (const QVariant &v : m_items) {
        const QVariantMap m = v.toMap();
        for (const QString &w : genreWords(m.value(QStringLiteral("genres")).toString())) {
            score[w] += m.value(QStringLiteral("value")).toInt();
        }
    }
    double sum = 0;
    int known = 0;
    for (const QString &w : genreWords(genres)) {
        if (score.contains(w)) {
            sum += std::tanh(score.value(w) / 2.0);   // één duim telt, tien duimen niet tien keer zo zwaar
            ++known;
        }
    }
    return known > 0 ? sum / known : 0;
}

QVariantList Ratings::suggestions(int limit) const
{
    if (m_items.isEmpty()) {
        return {};
    }
    struct Hit {
        QVariantMap item;
        double score;
    };
    QList<Hit> hits;
    for (const QVariantList &list : {m_library->movies(), m_library->shows()}) {
        for (const QVariant &v : list) {
            const QVariantMap item = v.toMap();
            const double t = taste(item.value(QStringLiteral("genres")).toString());
            if (t > 0.2 && rating(item) == 0) {
                hits.append({item, t + item.value(QStringLiteral("rating")).toDouble() / 20});
            }
        }
    }
    std::stable_sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) { return a.score > b.score; });
    QVariantList result;
    for (const Hit &h : hits.mid(0, limit)) {
        result.append(h.item);
    }
    return result;
}
