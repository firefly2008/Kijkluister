// Kleine aanpassingen in websites die Kijkluister opent, via het DevTools-protocol van Edge/Chrome
// (alleen op 127.0.0.1). Netflix: tegels klappen niet meer vanzelf open bij focus of muis;
// pas OK (Enter) opent een tegel, zodat links/rechts gewoon naar de volgende tegel gaan.
// Trailers (YouTube): is de video afgelopen, dan sluit het venster (HomeBridge::trailerFinished).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QString>

class PageTweaks : public QObject
{
    Q_OBJECT
public:
    static constexpr int kPort = 9333;
    // Script voor deze url, of leeg als de site niets nodig heeft
    static QString scriptFor(const QString &url);
    // Na het starten van de browser: verbinden en het script in de pagina zetten (ook na herladen)
    static void attach(const QString &url, bool trailer = false);

private:
    PageTweaks(const QString &url, bool trailer, QObject *parent = nullptr);
    void tryConnect();
    QString m_url;
    QString m_script;
    bool m_trailer;
    int m_attempts = 0;
};
