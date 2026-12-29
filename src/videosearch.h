// Gratis video's van Pixabay als bewegende achtergrond (4.30), met de eigen gratis sleutel van de gebruiker.
// Regels van Pixabay: zoekresultaten 24 uur bewaren, de bron tonen, en een gekozen video zelf opslaan in plaats van
// steeds bij Pixabay ophalen. De video komt in %LOCALAPPDATA%\Kijkluister\backgrounds; alleen de laatste blijft staan.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QVariantList>

class QNetworkReply;

class VideoSearch : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList results READ results NOTIFY resultsChanged)   // [{ name, detail, thumb, url, credit, id }]
    Q_PROPERTY(bool busy READ busy NOTIFY resultsChanged)

public:
    explicit VideoSearch(const QString &dataDir, QObject *parent = nullptr);

    QVariantList results() const { return m_results; }
    bool busy() const { return m_busy; }

    Q_INVOKABLE void search(const QString &query);
    Q_INVOKABLE void download(int index);   // daarna downloaded() of failed(); een nieuwe keuze breekt de vorige af
    // Voor het testen van de sleutel (apikeys.cpp)
    static QUrl apiUrl(const QString &key, const QString &query);

Q_SIGNALS:
    void resultsChanged();
    void progress(int percent);
    void downloaded(const QUrl &file, const QString &credit);
    void failed(const QString &message);

private:
    void show(const QString &query, const QByteArray &answer);
    QString cacheFile(const QString &query) const;

    QString m_dataDir;
    QNetworkAccessManager m_network;
    QVariantList m_results;
    QPointer<QNetworkReply> m_download;
    bool m_busy = false;
    int m_generation = 0;
};
