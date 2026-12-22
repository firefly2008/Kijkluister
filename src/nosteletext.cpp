// SPDX-License-Identifier: GPL-2.0-or-later
#include "nosteletext.h"

#include <QDebug>
#include <QFontMetricsF>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QPainter>
#include <QRegularExpression>
#include <QStringList>
#include <QTextDocumentFragment>

#include <algorithm>
#include <cmath>

namespace {
const QStringList colourNames = {QStringLiteral("black"), QStringLiteral("red"), QStringLiteral("green"), QStringLiteral("yellow"),
                                 QStringLiteral("blue"), QStringLiteral("magenta"), QStringLiteral("cyan"), QStringLiteral("white")};
const QRgb colours[8] = {0xff000000, 0xffff2020, 0xff00e000, 0xffffff00, 0xff3c3cff, 0xffff30ff, 0xff00e8e8, 0xffffffff};
constexpr int maxReply = 512 * 1024;
constexpr int maxCache = 60;

// Eén tekenverwijzing (zonder & en ;) naar een teken; leeg = onbekend
QString decodeEntity(const QString &name)
{
    if (name.startsWith(QLatin1Char('#'))) {
        const bool hex = name.size() > 1 && name.at(1).toLower() == QLatin1Char('x');
        bool ok = false;
        const uint code = QStringView(name).mid(hex ? 2 : 1).toUInt(&ok, hex ? 16 : 10);
        return ok && code > 0 && code < 0x10000 && !QChar::isSurrogate(code) ? QString(QChar(char16_t(code))) : QString();
    }
    const QString entity = QLatin1Char('&') + name + QLatin1Char(';');
    const QString text = QTextDocumentFragment::fromHtml(entity).toPlainText();
    return text.size() == 1 ? text : QString();
}
}

NosTeletext::NosTeletext(QObject *parent)
    : QObject(parent)
{
    m_data.cells.resize(rowCount * columns);
    m_timer.setInterval(60 * 1000);
    connect(&m_timer, &QTimer::timeout, this, &NosTeletext::refresh);
}

void NosTeletext::setActive(bool on)
{
    if (on == active()) {
        return;
    }
    if (on) {
        m_timer.start();
    } else {
        m_timer.stop();
    }
    Q_EMIT activeChanged();
}

bool NosTeletext::validPage(const QString &page)
{
    static const QRegularExpression valid(QStringLiteral("^[1-8]\\d\\d(-\\d{1,2})?$"));
    return valid.match(page).hasMatch();
}

bool NosTeletext::open(const QString &page)
{
    if (!validPage(page)) {
        return false;
    }
    m_page = page;
    m_error.clear();
    const auto cached = m_cache.constFind(page);
    if (cached != m_cache.constEnd()) {
        m_data = *cached;
        m_contentPage = page;
    }
    // Zonder kopie blijft de vorige pagina staan tot de nieuwe binnen is
    Q_EMIT changed();
    fetch();
    return true;
}

void NosTeletext::refresh()
{
    if (!m_page.isEmpty()) {
        fetch();
    }
}

void NosTeletext::setLoading(bool on)
{
    if (m_loading != on) {
        m_loading = on;
        Q_EMIT loadingChanged();
    }
}

void NosTeletext::fetch()
{
    const QString test = qEnvironmentVariable("BIGSCREEN_TEST_TELETEXT");   // zelftest zonder internet: map met pagina's
    const QString base = test.isEmpty() ? QStringLiteral("https://teletekst-data.nos.nl/json") : test;
    QNetworkRequest request(QUrl(base + QLatin1Char('/') + m_page));
    request.setTransferTimeout(10000);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    const int id = ++m_request;
    const QString wanted = m_page;
    setLoading(true);
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, id, wanted] {
        reply->deleteLater();
        if (id != m_request) {
            return;   // er is al een andere pagina gekozen
        }
        setLoading(false);
        Page page;
        const bool failed = reply->error() != QNetworkReply::NoError;
        const bool missing = reply->error() == QNetworkReply::ContentNotFoundError
                             || (!failed && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 204);
        const QByteArray body = failed ? QByteArray() : reply->read(maxReply);
        if (failed || !parse(body, page)) {
            m_error = missing || !failed ? QStringLiteral("missing") : QStringLiteral("offline");
            qInfo().noquote() << "NOS Teletekst:" << wanted << m_error << (failed ? reply->errorString() : QString());
            if (missing) {
                m_cache.remove(wanted);
            }
            Q_EMIT changed();
            return;
        }
        if (m_cache.size() >= maxCache) {
            m_cache.clear();
        }
        m_cache.insert(wanted, page);
        m_data = page;
        m_contentPage = wanted;
        m_error.clear();
        qInfo().noquote() << "NOS Teletekst:" << wanted << "links" << page.links.size() << "next" << page.next << "sub" << page.nextSub;
        Q_EMIT changed();
    });
}

bool NosTeletext::parse(const QByteArray &json, Page &page)
{
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    const QString content = o.value(QStringLiteral("content")).toString();
    if (content.trimmed().isEmpty()) {
        return false;
    }
    const auto target = [&o](const QString &key) {
        const QString value = o.value(key).toVariant().toString();
        return validPage(value) ? value : QString();
    };
    page.next = target(QStringLiteral("nextPage"));
    page.prev = target(QStringLiteral("prevPage"));
    page.nextSub = target(QStringLiteral("nextSubPage"));
    page.prevSub = target(QStringLiteral("prevSubPage"));
    const QJsonArray fast = o.value(QStringLiteral("fastTextLinks")).toArray();
    for (const QJsonValue &value : fast) {
        const QJsonObject link = value.toObject();
        const QString to = link.value(QStringLiteral("page")).toVariant().toString();
        if (page.colours.size() < 4) {
            page.colours.append(QVariantMap{{QStringLiteral("title"), link.value(QStringLiteral("title")).toString().simplified().left(40)},
                                            {QStringLiteral("page"), validPage(to) ? to : QString()}});
        }
    }

    page.cells = QList<Cell>(rowCount * columns);
    struct Style { quint8 fg = 7, bg = 0; bool link = false; };
    QList<Style> stack{Style{}};
    int row = 0, column = 0;
    int linkRow = -1, linkColumn = 0;
    QString linkTarget;
    const auto endLink = [&] {
        // (de kopregel noemt alleen het nummer van de pagina zelf)
        if (!linkTarget.isEmpty() && linkRow == row && row > 0 && column > linkColumn && row < rowCount) {
            page.links.append(QVariantMap{{QStringLiteral("page"), linkTarget}, {QStringLiteral("row"), linkRow},
                                          {QStringLiteral("column"), linkColumn}, {QStringLiteral("length"), std::min(column, columns) - linkColumn}});
        }
        linkTarget.clear();
    };
    const auto put = [&](QChar c) {
        if (row < rowCount && column < columns) {
            Cell &cell = page.cells[row * columns + column];
            cell.foreground = stack.last().fg;
            cell.background = stack.last().bg;
            const char16_t u = c.unicode();
            if (u >= 0xF000 && u <= 0xF0FF) {
                // Bit 5 (0x20) hoort bij het teken, bit 6 is het zesde blokje; F0A0 en hoger: losse blokjes
                const int bits = u & 0x7F;
                cell.mosaic = qint8((bits & 0x1F) | ((bits & 0x40) >> 1));
            } else {
                cell.character = c.isPrint() ? u : u' ';
            }
        }
        ++column;
    };

    static const QRegularExpression classPattern(QStringLiteral("\\bclass\\s*=\\s*[\"']([^\"']*)[\"']"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression hrefPattern(QStringLiteral("\\bhref\\s*=\\s*[\"'][^\"']*?([1-8]\\d\\d(?:-\\d{1,2})?)[\"']"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression spaces(QStringLiteral("\\s+"));
    for (qsizetype i = 0; i < content.size() && row < rowCount; ++i) {
        const QChar c = content.at(i);
        if (c == QLatin1Char('\r')) {
            continue;
        }
        if (c == QLatin1Char('\n')) {
            endLink();
            ++row;
            column = 0;
            continue;
        }
        if (c == QLatin1Char('<')) {
            const qsizetype end = content.indexOf(QLatin1Char('>'), i);
            if (end < 0) {
                break;
            }
            const QString tag = content.mid(i + 1, end - i - 1).trimmed();
            i = end;
            if (tag.startsWith(QLatin1Char('/'))) {
                if (stack.size() > 1) {
                    if (stack.last().link) {
                        endLink();
                    }
                    stack.removeLast();
                }
                continue;
            }
            const QString name = tag.section(spaces, 0, 0).toLower();
            if (name == QLatin1String("br") || name == QLatin1String("br/")) {
                endLink();
                ++row;
                column = 0;
                continue;
            }
            if (tag.endsWith(QLatin1Char('/')) || tag.startsWith(QLatin1Char('!'))) {
                continue;
            }
            Style style = stack.last();
            style.link = name == QLatin1String("a");
            const QStringList classes = classPattern.match(tag).captured(1).toLower().split(spaces, Qt::SkipEmptyParts);
            for (const QString &cls : classes) {
                const bool background = cls.startsWith(QLatin1String("bg-"));
                const int colour = int(colourNames.indexOf(background ? cls.mid(3) : cls));
                if (colour >= 0) {
                    (background ? style.bg : style.fg) = quint8(colour);
                }
            }
            if (style.link) {
                endLink();
                linkTarget = hrefPattern.match(tag).captured(1);
                linkRow = row;
                linkColumn = column;
            }
            if (stack.size() < 64) {
                stack.append(style);
            }
            continue;
        }
        if (c == QLatin1Char('&')) {
            const qsizetype end = content.indexOf(QLatin1Char(';'), i);
            if (end > i && end - i <= 10) {
                const QString text = decodeEntity(content.mid(i + 1, end - i - 1));
                if (!text.isEmpty()) {
                    i = end;
                    if (text.at(0) != QLatin1Char('\n') && text.at(0) != QLatin1Char('\r')) {
                        put(text.at(0));
                    }
                    continue;
                }
            }
        }
        put(c);
    }

    // Geen koppelingen in de tekst: losse getallen van drie cijfers zijn paginanummers
    if (page.links.isEmpty()) {
        static const QRegularExpression number(QStringLiteral("(?<![\\d.,:/-])[1-8]\\d\\d(?![\\d.,:%-])"));
        for (int r = 1; r < rowCount; ++r) {
            QString line;
            for (int k = 0; k < columns; ++k) {
                const Cell &cell = page.cells.at(r * columns + k);
                line.append(cell.mosaic >= 0 ? QChar(u' ') : QChar(cell.character));
            }
            for (auto it = number.globalMatch(line); it.hasNext();) {
                const QRegularExpressionMatch m = it.next();
                page.links.append(QVariantMap{{QStringLiteral("page"), m.captured(0)}, {QStringLiteral("row"), r},
                                              {QStringLiteral("column"), int(m.capturedStart(0))}, {QStringLiteral("length"), 3}});
            }
        }
    }
    return true;
}

QString NosTeletext::rowText(int row) const
{
    QString line;
    for (int k = 0; k < columns && row >= 0 && (row + 1) * columns <= m_data.cells.size(); ++k) {
        const Cell &cell = m_data.cells.at(row * columns + k);
        line.append(cell.mosaic >= 0 ? QChar(u' ') : QChar(cell.character));
    }
    return line;
}

TeletextPage::TeletextPage(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
}

void TeletextPage::setSource(NosTeletext *source)
{
    if (m_source == source) {
        return;
    }
    if (m_source) {
        m_source->disconnect(this);
    }
    m_source = source;
    if (source) {
        connect(source, &NosTeletext::changed, this, [this] { update(); });
    }
    update();
    Q_EMIT sourceChanged();
}

void TeletextPage::setSeeThrough(bool on)
{
    if (m_seeThrough != on) {
        m_seeThrough = on;
        update();
        Q_EMIT seeThroughChanged();
    }
}

void TeletextPage::paint(QPainter *painter)
{
    const qreal w = width(), h = height();
    if (!m_source || w < 40 || h < 25) {
        return;
    }
    if (!m_seeThrough) {
        painter->fillRect(QRectF(0, 0, w, h), QColor::fromRgb(colours[0]));
    }
    const QList<NosTeletext::Cell> &cells = m_source->cells();
    // Hele pixels, zodat er geen naden tussen de blokjes komen
    const auto left = [w](qreal column) { return int(std::lround(column * w / NosTeletext::columns)); };
    const auto top = [h](qreal row) { return int(std::lround(row * h / NosTeletext::rowCount)); };

    QFont font;
    font.setFamilies({QStringLiteral("Consolas"), QStringLiteral("Cascadia Mono"), QStringLiteral("DejaVu Sans Mono"), QStringLiteral("monospace")});
    font.setStyleHint(QFont::Monospace);
    font.setWeight(QFont::DemiBold);
    font.setPixelSize(std::max(6, int(h / NosTeletext::rowCount * 0.86)));
    const QFontMetricsF metrics(font);
    const qreal stretch = w / NosTeletext::columns / std::max(1.0, metrics.horizontalAdvance(QLatin1Char('0')));
    const qreal baseline = (h / NosTeletext::rowCount - metrics.height()) / 2 + metrics.ascent();
    painter->setFont(font);
    painter->setRenderHint(QPainter::TextAntialiasing);

    for (int row = 0; row < NosTeletext::rowCount; ++row) {
        for (int column = 0; column < NosTeletext::columns; ++column) {
            const NosTeletext::Cell &cell = cells.at(row * NosTeletext::columns + column);
            if (cell.background != 0) {
                painter->fillRect(QRect(QPoint(left(column), top(row)), QPoint(left(column + 1) - 1, top(row + 1) - 1)), QColor::fromRgb(colours[cell.background & 7]));
            }
            const QColor ink = QColor::fromRgb(colours[cell.foreground & 7]);
            if (cell.mosaic > 0) {
                for (int bit = 0; bit < 6; ++bit) {
                    if (cell.mosaic & (1 << bit)) {
                        const int x = bit % 2, y = bit / 2;
                        painter->fillRect(QRect(QPoint(left(column + x / 2.0), top(row + y / 3.0)), QPoint(left(column + (x + 1) / 2.0) - 1, top(row + (y + 1) / 3.0) - 1)), ink);
                    }
                }
            } else if (cell.mosaic < 0 && cell.character != u' ' && cell.character != 0xA0) {
                painter->save();
                painter->translate(left(column), top(row) + baseline);
                painter->scale(stretch, 1);
                if (m_seeThrough && cell.background == 0) {
                    painter->setPen(Qt::black);   // schaduw: leesbaar over het tv-beeld
                    painter->drawText(QPointF(1.5, 1.5), QString(QChar(cell.character)));
                }
                painter->setPen(ink);
                painter->drawText(QPointF(0, 0), QString(QChar(cell.character)));
                painter->restore();
            }
        }
    }
}
