// Ontbrekende Nederlandse ondertitels ophalen bij OpenSubtitles.com (4.26), voor eigen films en series.
// - Alleen als er nog geen Nederlandse ondertitel naast of in het bestand zit en het niet Nederlands gesproken is.
// - Met een eigen gratis sleutel (Instellingen → Sleutels). Verstuurd worden: titel, jaar, aflevering, het
//   TMDB-nummer en een controlegetal van het videobestand; nooit namen van mappen of van de gebruiker.
// - Bewaard als "<video>.nl.srt" naast de video, of in de eigen datamap als daar niet geschreven mag worden.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSettings>
#include <QVariantMap>

#include <functional>

class QNetworkReply;

class SubtitleFinder : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)

public:
    explicit SubtitleFinder(const QString &dataDir, QObject *parent = nullptr);
    static SubtitleFinder *instance();

    bool enabled() const;
    void setEnabled(bool on);
    // Titel, jaar, seizoen, aflevering en tmdbId uit de bibliotheek (leeg = uit de bestandsnaam)
    void setInfoSource(std::function<QVariantMap(const QString &)> source) { m_info = std::move(source); }

    // Heeft zoeken zin? (aan, sleutel ingevuld, geen Nederlandse ondertitel, niet net nog vergeefs gezocht)
    bool wanted(const QString &video) const;
    // Zoeken en ophalen; done(pad van de ondertitel, of leeg). Duurt hooguit ongeveer tien seconden.
    void find(const QString &video, std::function<void(const QString &)> done);
    // Eerder opgehaalde ondertitel in de eigen datamap
    QString stored(const QString &video) const;

    static QUrl apiUrl(const QString &path);
    static QByteArray userAgent();
    static QString movieHash(const QString &file);
    static QVariantMap parseName(const QString &fileName);
    static QJsonObject best(const QJsonArray &results, const QString &fileName);
    // Heeft het bestand zelf Nederlandse ondertitels of Nederlands geluid? (uitvoer van ffmpeg -i)
    static bool hasDutch(const QString &ffmpegOutput);
    Q_INVOKABLE bool selfTest() const;
    // Zelftest met een nagemaakte dienst (scripts/testondertitels.py)
    Q_INVOKABLE void selfTestFind(const QString &video);

Q_SIGNALS:
    void changed();
    void message(const QString &text);
    void tested(const QString &file);

private:
    struct Job;
    void search(const std::shared_ptr<Job> &job);
    void download(const std::shared_ptr<Job> &job, qint64 fileId);
    void finish(const std::shared_ptr<Job> &job, const QString &file, bool remember);
    QNetworkReply *send(const QUrl &url, const QByteArray &body = {});
    QString store(const QString &video, const QByteArray &data) const;
    static QString fileKey(const QString &video);

    QString m_dataDir;
    QSettings m_settings;
    QNetworkAccessManager m_network;
    std::function<QVariantMap(const QString &)> m_info;
    QJsonObject m_missed;        // video -> dag waarop er niets was
    bool m_quotaUsed = false;    // vandaag geen downloads meer
};
