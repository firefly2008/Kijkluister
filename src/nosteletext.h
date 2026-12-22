// NOS Teletekst als volledige pagina's (4.26). Los van teletext.h: dat zijn de ondertitels (888) uit een tv-zender.
//
// NOS geeft elke pagina als JSON met een stukje HTML: regels van 40 tekens, kleuren als class ("yellow bg-blue")
// en blokjes (mozaïek) als tekens U+F020 t/m U+F07F. NosTeletext haalt op en leest; TeletextPage tekent.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QHash>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QTimer>
#include <QVariantList>

class NosTeletext : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString page READ page NOTIFY changed)             // "101" of "101-2"
    Q_PROPERTY(QString contentPage READ contentPage NOTIFY changed)   // van welke pagina de tekst nu is
    Q_PROPERTY(QString nextPage READ nextPage NOTIFY changed)
    Q_PROPERTY(QString prevPage READ prevPage NOTIFY changed)
    Q_PROPERTY(QString nextSubPage READ nextSubPage NOTIFY changed)
    Q_PROPERTY(QString prevSubPage READ prevSubPage NOTIFY changed)
    Q_PROPERTY(QVariantList links READ links NOTIFY changed)      // {page, row, column, length}, van boven naar beneden
    Q_PROPERTY(QVariantList colourLinks READ colourLinks NOTIFY changed)   // rood, groen, geel, blauw: {title, page}
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString error READ error NOTIFY changed)           // "", "missing" of "offline"
    // Aan zolang het scherm open is: de pagina elke minuut opnieuw ophalen (uitslagen, laatste nieuws)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)

public:
    static constexpr int columns = 40;
    static constexpr int rowCount = 25;
    struct Cell {
        char16_t character = u' ';
        quint8 foreground = 7;   // 0-7: zwart, rood, groen, geel, blauw, paars, cyaan, wit
        quint8 background = 0;
        qint8 mosaic = -1;       // 0-63: welke van de zes blokjes aan staan (bit 0 = linksboven); -1 = letter
    };
    struct Page {
        QList<Cell> cells;       // rowCount * columns
        QString next, prev, nextSub, prevSub;
        QVariantList links, colours;
    };

    explicit NosTeletext(QObject *parent = nullptr);

    QString page() const { return m_page; }
    QString contentPage() const { return m_contentPage; }
    QString nextPage() const { return m_data.next; }
    QString prevPage() const { return m_data.prev; }
    QString nextSubPage() const { return m_data.nextSub; }
    QString prevSubPage() const { return m_data.prevSub; }
    QVariantList links() const { return m_data.links; }
    QVariantList colourLinks() const { return m_data.colours; }
    bool loading() const { return m_loading; }
    QString error() const { return m_error; }
    bool active() const { return m_timer.isActive(); }
    void setActive(bool on);
    const QList<Cell> &cells() const { return m_data.cells; }

    // false = geen geldig paginanummer (100 t/m 899, eventueel met -subpagina)
    Q_INVOKABLE bool open(const QString &page);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE QString rowText(int row) const;   // blokjes als spatie; voor de zelftest

    static bool validPage(const QString &page);
    static bool parse(const QByteArray &json, Page &page);

Q_SIGNALS:
    void changed();
    void loadingChanged();
    void activeChanged();

private:
    void fetch();
    void setLoading(bool on);

    QNetworkAccessManager m_network;
    QTimer m_timer;
    QString m_page;
    QString m_contentPage;
    Page m_data;
    QHash<QString, Page> m_cache;   // eerder bekeken pagina's meteen tonen, daarna verversen
    QString m_error;
    bool m_loading = false;
    int m_request = 0;
};

class TeletextPage : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(NosTeletext *source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool seeThrough READ seeThrough WRITE setSeeThrough NOTIFY seeThroughChanged)   // zwart weglaten (over tv-beeld)

public:
    explicit TeletextPage(QQuickItem *parent = nullptr);
    NosTeletext *source() const { return m_source; }
    void setSource(NosTeletext *source);
    bool seeThrough() const { return m_seeThrough; }
    void setSeeThrough(bool on);
    void paint(QPainter *painter) override;

Q_SIGNALS:
    void sourceChanged();
    void seeThroughChanged();

private:
    QPointer<NosTeletext> m_source;
    bool m_seeThrough = false;
};
