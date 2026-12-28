// Gratis op YouTube (4.28): officiële YouTube-kanalen met hele films, series en documentaires.
// De kanalen komen uit de lijst Free-Official-Youtube-Content op GitHub. Die lijst heeft geen licentie en zit
// daarom niet in Kijkluister: hij wordt op de pc zelf opgehaald, hooguit één keer per dag, en daar bewaard.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QSettings>
#include <QStringList>
#include <QVariantList>

class YoutubeFree : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList categories READ categories NOTIFY changed)   // namen uit de lijst, films vooraan
    Q_PROPERTY(int count READ count NOTIFY changed)                     // kanalen die nu te zien zijn
    Q_PROPERTY(int favoriteCount READ favoriteCount NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool failed READ failed NOTIFY changed)                  // ophalen mislukt en ook niets bewaard
    Q_PROPERTY(bool clips READ clips WRITE setClips NOTIFY changed)     // ook kanalen met alleen fragmenten en trailers
    Q_PROPERTY(bool kids READ kids WRITE setKids NOTIFY changed)        // kinderprofiel: alleen kanalen voor kinderen

public:
    struct Channel {
        QString name, url, about, category;
        QString content;   // "full" = hele films of afleveringen, "some" = soms, "clips" = fragmenten, "" = onbekend
    };

    explicit YoutubeFree(const QString &dataDir, QObject *parent = nullptr);

    QStringList categories() const;
    int count() const;
    int favoriteCount() const { return int(items(QStringLiteral("favorites")).size()); }
    bool loading() const { return m_loading; }
    bool failed() const { return m_failed; }
    bool clips() const;
    void setClips(bool on);
    bool kids() const { return m_kids; }
    void setKids(bool on);

    Q_INVOKABLE void load();                    // bewaarde lijst tonen, en ophalen als die ouder is dan een dag
    Q_INVOKABLE void reload();
    // category: naam uit de lijst, "favorites" of "" (alles)
    Q_INVOKABLE QVariantList items(const QString &category, int limit = 0) const;
    Q_INVOKABLE QVariantList search(const QString &text, int limit = 0) const;
    Q_INVOKABLE bool isFavorite(const QString &url) const { return favorites().contains(url); }
    Q_INVOKABLE bool toggleFavorite(const QString &url);   // geeft terug of hij nu bewaard is

    static QList<Channel> parse(const QString &markdown);
    static QString channelUrl(const QString &link);        // leeg = geen kanaal op youtube.com
    static QString contentOf(const QString &about);
    Q_INVOKABLE static bool selfTest();

Q_SIGNALS:
    void changed();
    void loadingChanged();

private:
    QStringList favorites() const;
    bool use(const QByteArray &bytes);
    static QVariantMap toMap(const Channel &channel);
    // De nagemaakte lijst van de zelftest komt niet door de echte heen
    QString cacheFile() const { return m_dataDir + (qEnvironmentVariableIsEmpty("BIGSCREEN_TEST_YOUTUBE") ? QStringLiteral("/youtube-gratis.md") : QStringLiteral("/youtube-gratis-test.md")); }

    QString m_dataDir;
    mutable QSettings m_settings;
    QNetworkAccessManager m_network;
    QList<Channel> m_channels;
    bool m_loading = false;
    bool m_failed = false;
    bool m_kids = false;
};
