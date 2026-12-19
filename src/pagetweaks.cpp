// SPDX-License-Identifier: GPL-2.0-or-later
#include "pagetweaks.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <QUrl>
#include <QWebSocket>

namespace {
// Netflix in de browser opent een tegel (voorbeeld met knoppen) zodra die focus of de muis krijgt;
// daarna blijven de pijltjes in dat voorbeeld hangen. Wij houden die gebeurtenissen bij de tegels
// tegen voordat Netflix ze ziet. Enter (OK) op een tegel klikt hem nog steeds gewoon aan.
const char kNetflixScript[] = R"JS(
(() => {
  if (window.__kijkluister) return;
  window.__kijkluister = true;
  const cards = '.slider-item, .title-card, .title-card-container, .boxart-container, [data-uia="title-card"]';
  const block = (e) => {
    const t = e.target;
    if (t && t.closest && t.closest(cards)) e.stopImmediatePropagation();
  };
  for (const name of ['mouseover', 'mouseout', 'mouseenter', 'mouseleave', 'pointerover', 'pointerout',
                      'pointerenter', 'pointerleave', 'mousemove', 'pointermove', 'focusin', 'focusout', 'focus', 'blur'])
    window.addEventListener(name, block, true);
  // Duidelijke focusrand, zodat je ziet welke tegel gekozen is
  const style = document.createElement('style');
  style.textContent = '.slider-item a:focus, .title-card a:focus, [data-uia="title-card"] a:focus { outline: 4px solid #fff !important; outline-offset: -4px; }';
  (document.head || document.documentElement).appendChild(style);
  // Gekozen tegel in beeld schuiven
  document.addEventListener('keyup', (e) => {
    if (e.key.startsWith('Arrow') && document.activeElement && document.activeElement.scrollIntoView)
      document.activeElement.scrollIntoView({ block: 'nearest', inline: 'nearest' });
  }, true);
})();
)JS";
}

QString PageTweaks::scriptFor(const QString &url)
{
    const QString host = QUrl(url).host().toLower();
    if (host == QLatin1String("netflix.com") || host.endsWith(QLatin1String(".netflix.com"))) {
        return QString::fromUtf8(kNetflixScript);
    }
    return {};
}

void PageTweaks::attach(const QString &url)
{
    if (scriptFor(url).isEmpty()) {
        return;
    }
    new PageTweaks(url, QCoreApplication::instance());
}

PageTweaks::PageTweaks(const QString &url, QObject *parent)
    : QObject(parent)
    , m_url(url)
    , m_script(scriptFor(url))
{
    QTimer::singleShot(800, this, &PageTweaks::tryConnect);
}

// Wachten tot de browser luistert, dan het tabblad van de site zoeken
void PageTweaks::tryConnect()
{
    if (++m_attempts > 40) {
        qInfo() << "PageTweaks: no browser target for" << m_url;
        deleteLater();
        return;
    }
    auto *nam = new QNetworkAccessManager(this);
    QNetworkReply *reply = nam->get(QNetworkRequest(QUrl(QStringLiteral("http://127.0.0.1:%1/json/list").arg(kPort))));
    connect(reply, &QNetworkReply::finished, this, [this, reply, nam] {
        reply->deleteLater();
        nam->deleteLater();
        QString wsUrl;
        const QString host = QUrl(m_url).host();
        const QJsonArray targets = QJsonDocument::fromJson(reply->readAll()).array();
        for (const QJsonValue &v : targets) {
            const QJsonObject t = v.toObject();
            if (t.value(QStringLiteral("type")).toString() == QLatin1String("page")
                && QUrl(t.value(QStringLiteral("url")).toString()).host().endsWith(host.section(QLatin1Char('.'), -2))) {
                wsUrl = t.value(QStringLiteral("webSocketDebuggerUrl")).toString();
                break;
            }
        }
        if (wsUrl.isEmpty()) {
            QTimer::singleShot(500, this, &PageTweaks::tryConnect);
            return;
        }
        auto *socket = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
        connect(socket, &QWebSocket::connected, this, [this, socket] {
            const auto send = [socket](int id, const QString &method, const QJsonObject &params) {
                socket->sendTextMessage(QString::fromUtf8(QJsonDocument(QJsonObject{
                    {QStringLiteral("id"), id}, {QStringLiteral("method"), method}, {QStringLiteral("params"), params}}).toJson(QJsonDocument::Compact)));
            };
            send(1, QStringLiteral("Page.addScriptToEvaluateOnNewDocument"), {{QStringLiteral("source"), m_script}});
            send(2, QStringLiteral("Runtime.evaluate"), {{QStringLiteral("expression"), m_script}});
            qInfo() << "PageTweaks: script added for" << m_url;
        });
        // Verbinding open houden: het script blijft dan ook na herladen actief. Browser dicht = klaar.
        connect(socket, &QWebSocket::disconnected, this, &QObject::deleteLater);
        socket->open(QUrl(wsUrl));
    });
}
