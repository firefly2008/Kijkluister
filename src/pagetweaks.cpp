// SPDX-License-Identifier: GPL-2.0-or-later
#include "pagetweaks.h"
#include "homebridge.h"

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

// Einde van de video op een YouTube-pagina melden. Een reclame ervoor speelt in dezelfde speler (ad-showing);
// voorbeeldjes in de zoekresultaten tellen niet mee.
const char kTrailerScript[] = R"JS(
(() => {
  if (window.__kijkluister) return;
  window.__kijkluister = true;
  const watching = () => location.pathname === '/watch';
  document.addEventListener('ended', (e) => {
    const player = e.target.closest && e.target.closest('#movie_player');
    if (watching() && player && !player.classList.contains('ad-showing') && window.kijkluisterEnded)
      window.kijkluisterEnded('');
  }, true);
  // Alleen de speler, over het hele venster: geen balk, geen reacties. Ook als echt volledig scherm niet mag.
  const css = `
    html.kijkluister-film, html.kijkluister-film body { overflow: hidden !important; background: #000 !important; }
    html.kijkluister-film ytd-masthead, html.kijkluister-film #masthead-container, html.kijkluister-film #guide,
    html.kijkluister-film ytd-mini-guide-renderer, html.kijkluister-film #secondary, html.kijkluister-film #below,
    html.kijkluister-film #comments { display: none !important; }
    html.kijkluister-film #movie_player { position: fixed !important; inset: 0 !important; width: 100vw !important;
      height: 100vh !important; max-width: none !important; max-height: none !important; z-index: 99999 !important; background: #000 !important; }
    html.kijkluister-film #movie_player video { left: 0 !important; top: 0 !important; width: 100vw !important;
      height: 100vh !important; object-fit: contain !important; }`;
  const arrange = () => {
    if (!document.documentElement) return;
    document.documentElement.classList.toggle('kijkluister-film', watching());
    if (!document.getElementById('kijkluister-stijl') && document.head) {
      const style = document.createElement('style');
      style.id = 'kijkluister-stijl';
      style.textContent = css;
      document.head.appendChild(style);
    }
    // Geen trailer bekend bij TMDB: dan opent Kijkluister de zoekresultaten. De eerste video daarvan is hem bijna altijd
    if (location.pathname === '/results' && !sessionStorage.kijkluisterKeuze) {
      const first = document.querySelector('ytd-video-renderer a#video-title[href^="/watch"], ytd-video-renderer a#thumbnail[href^="/watch"]');
      if (first) {
        sessionStorage.kijkluisterKeuze = '1';
        location.assign(first.href);
      }
    }
  };
  setInterval(arrange, 400);
  arrange();
  // Kijkluister roept dit aan alsof er op een knop is gedrukt: zonder dat staat de browser geen volledig scherm toe
  window.kijkluisterFull = () => {
    if (document.fullscreenElement) return 'full';
    const player = watching() && document.querySelector('#movie_player');
    if (!player || !player.querySelector('video')) return 'wait';
    const button = player.querySelector('.ytp-fullscreen-button');
    if (button) button.click();
    else player.requestFullscreen().catch(() => {});
    return 'asked';
  };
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

void PageTweaks::attach(const QString &url, bool trailer)
{
    if (!trailer && scriptFor(url).isEmpty()) {
        return;
    }
    new PageTweaks(url, trailer, QCoreApplication::instance());
}

PageTweaks::PageTweaks(const QString &url, bool trailer, QObject *parent)
    : QObject(parent)
    , m_url(url)
    , m_script(trailer ? QString::fromUtf8(kTrailerScript) : scriptFor(url))
    , m_trailer(trailer)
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
            // Zonder Page.enable geldt het script alleen voor de eerste pagina, niet na herladen of doorklikken
            send(5, QStringLiteral("Page.enable"), {});
            if (m_trailer) {
                send(3, QStringLiteral("Runtime.enable"), {});
                send(4, QStringLiteral("Runtime.addBinding"), {{QStringLiteral("name"), QStringLiteral("kijkluisterEnded")}});
            }
            send(1, QStringLiteral("Page.addScriptToEvaluateOnNewDocument"), {{QStringLiteral("source"), m_script}});
            send(2, QStringLiteral("Runtime.evaluate"), {{QStringLiteral("expression"), m_script}});
            qInfo() << "PageTweaks: script added for" << m_url;
            if (m_trailer) {
                // Elke seconde vragen tot de speler het hele scherm vult; daarna niet meer, want wie er zelf uit gaat bedoelt dat
                auto *ask = new QTimer(socket);
                ask->setObjectName(QStringLiteral("fullscreen"));
                connect(ask, &QTimer::timeout, socket, [send, ask, left = 90]() mutable {
                    send(6, QStringLiteral("Runtime.evaluate"), {{QStringLiteral("expression"), QStringLiteral("window.kijkluisterFull ? window.kijkluisterFull() : 'wait'")},
                                                                 {QStringLiteral("userGesture"), true}, {QStringLiteral("returnByValue"), true}});
                    if (--left <= 0) {
                        ask->stop();
                    }
                });
                ask->start(1000);
            }
        });
        if (m_trailer) {
            connect(socket, &QWebSocket::textMessageReceived, this, [socket](const QString &message) {
                if (message.contains(QLatin1String("\"id\":6"))) {
                    const QJsonObject answer = QJsonDocument::fromJson(message.toUtf8()).object();
                    if (answer.value(QStringLiteral("id")).toInt() == 6
                        && answer.value(QStringLiteral("result")).toObject().value(QStringLiteral("result")).toObject().value(QStringLiteral("value")) == QLatin1String("full")) {
                        qInfo() << "PageTweaks: trailer fills the screen";
                        if (auto *ask = socket->findChild<QTimer *>(QStringLiteral("fullscreen"))) {
                            ask->stop();
                        }
                    }
                    return;
                }
                if (!message.contains(QLatin1String("Runtime.bindingCalled"))
                    || QJsonDocument::fromJson(message.toUtf8()).object().value(QStringLiteral("method")).toString() != QLatin1String("Runtime.bindingCalled")) {
                    return;
                }
                qInfo() << "PageTweaks: trailer finished";
                if (HomeBridge *home = HomeBridge::instance()) {
                    home->trailerFinished();
                }
            });
        }
        // Verbinding open houden: het script blijft dan ook na herladen actief. Browser dicht = klaar.
        connect(socket, &QWebSocket::disconnected, this, &QObject::deleteLater);
        socket->open(QUrl(wsUrl));
    });
}
