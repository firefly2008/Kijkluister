// SPDX-License-Identifier: GPL-2.0-or-later
#include "teletext.h"
#include "streamoptions.h"

#include <QDebug>
#include <QProcess>

#include "components.h"
#include "paths.h"
#include "streamprobe.h"

namespace {
quint8 reverseBits(quint8 v)
{
    v = quint8((v & 0xF0) >> 4 | (v & 0x0F) << 4);
    v = quint8((v & 0xCC) >> 2 | (v & 0x33) << 2);
    return quint8((v & 0xAA) >> 1 | (v & 0x55) << 1);
}

int bitCount(quint32 v)
{
    int n = 0;
    for (; v; v &= v - 1) {
        ++n;
    }
    return n;
}

constexpr quint8 hammingCodes[16] = {0x15, 0x02, 0x49, 0x5E, 0x64, 0x73, 0x38, 0x2F, 0xD0, 0xC7, 0x8C, 0x9B, 0xA1, 0xB6, 0xFD, 0xEA};

// Hamming 24/18: 18 gegevensbits met herstel van één fout; -1 = niet te herstellen
int unham2418(quint32 v)
{
    int syndrome = 0;
    for (int bit = 0; bit < 23; ++bit) {
        if (v >> bit & 1) {
            syndrome ^= bit + 1;
        }
    }
    // Oneven pariteit per groep: een foutloos woord geeft 31
    syndrome ^= 0x1F;
    const bool parityOk = bitCount(v & 0xFFFFFF) % 2 == 1;
    if (syndrome != 0) {
        if (parityOk || syndrome > 23) {
            return -1;
        }
        v ^= 1u << (syndrome - 1);
    }
    return int((v & 0x04) >> 2 | (v & 0x70) >> 3 | (v & 0x7F00) >> 4 | (v & 0x7F0000) >> 5);
}

// Tekens die per land verschillen, op de plaatsen 23 24 40 5B 5C 5D 5E 5F 60 7B 7C 7D 7E
const char16_t *nationalSet(int charset)
{
    switch (charset) {
    case 1: return u"#$§ÄÖÜ^_°äöüß";       // Duits
    case 3: return u"£$é°ç→↑#ùàòèì";       // Italiaans
    case 4: return u"éïàëêùî#èâôûç";       // Frans
    case 5: return u"ç$¡áéíóú¿üñèà";       // Spaans/Portugees
    default: return u"£$@←½→↑#—¼‖¾÷";      // Engels, ook voor Nederlands
    }
}

QChar latin(quint8 c, int charset)
{
    static constexpr quint8 places[] = {0x23, 0x24, 0x40, 0x5B, 0x5C, 0x5D, 0x5E, 0x5F, 0x60, 0x7B, 0x7C, 0x7D, 0x7E};
    for (int i = 0; i < 13; ++i) {
        if (places[i] == c) {
            return QChar(nationalSet(charset)[i]);
        }
    }
    return c == 0x7F ? QChar(0x25A0) : QChar(c);
}

// G2, Latijn (0x20-0x7F): valuta, aanhalingstekens, Æ, Ø, ...
QChar g2(int c)
{
    static const char16_t table[] = u" ¡¢£$¥#§¤‘“«←↑→↓°±²³×µ¶·÷’”»¼½¾¿ \u0300\u0301\u0302\u0303\u0304\u0306\u0307\u0308 \u030A\u0327 \u030B\u0328\u030C"
                                    u"―¹®©™♪₠‰α   ⅛⅜⅝⅞ΩÆĐªĦ ĲĿŁØŒºÞŦŊŉĸæđðħıĳŀłøœßþŧŋ■";
    const int i = c - 0x20;
    return i >= 0 && i < int(std::size(table)) - 1 ? QChar(table[i]) : QChar(u' ');
}

QChar withAccent(QChar base, int accent)
{
    static constexpr char16_t marks[16] = {0, 0x0300, 0x0301, 0x0302, 0x0303, 0x0304, 0x0306, 0x0307, 0x0308, 0x0323, 0x030A, 0x0327, 0, 0x030B, 0x0328, 0x030C};
    const char16_t mark = marks[accent & 15];
    if (!mark) {
        return base;
    }
    const QString composed = (QString(base) + QChar(mark)).normalized(QString::NormalizationForm_C);
    return composed.size() == 1 ? composed.at(0) : base;
}
}

int TeletextDecoder::unham84(quint8 value)
{
    for (int i = 0; i < 16; ++i) {
        if (bitCount(value ^ hammingCodes[i]) <= 1) {
            return i;
        }
    }
    return -1;
}

TeletextDecoder::TeletextDecoder(int page, std::function<void(const QString &)> onPage)
    : m_page(page)
    , m_onPage(std::move(onPage))
{
}

// Ruwe DVB-gegevens: een kenmerk (0x10-0x1F), daarna blokken van 46 bytes (soort, lengte 0x2C, 44 bytes).
// ffmpeg plakt de pakketten aan elkaar; na een storing zoeken we vanzelf het volgende blok op.
void TeletextDecoder::feed(const QByteArray &data)
{
    m_buffer += data;
    qsizetype at = 0;
    while (m_buffer.size() - at >= 46) {
        const auto *b = reinterpret_cast<const quint8 *>(m_buffer.constData()) + at;
        const bool unit = b[1] == 0x2C && (b[0] == 0x02 || b[0] == 0x03 || b[0] == 0xFF);
        if (!unit) {
            ++at;
            continue;
        }
        if (b[0] != 0xFF) {
            quint8 p[42];
            for (int i = 0; i < 42; ++i) {
                p[i] = reverseBits(b[4 + i]);
            }
            packet(p);
        }
        at += 46;
    }
    m_buffer.remove(0, at);
}

void TeletextDecoder::packet(const quint8 *p)
{
    const int low = unham84(p[0]);
    const int high = unham84(p[1]);
    if (low < 0 || high < 0) {
        return;
    }
    const int magazine = (low & 7) == 0 ? 8 : low & 7;
    const int row = low >> 3 | high << 1;
    const quint8 *d = p + 2;

    if (row == 0) {
        int h[8];
        for (int i = 0; i < 8; ++i) {
            h[i] = unham84(d[i]);
            if (h[i] < 0) {
                return;
            }
        }
        const int page = magazine << 8 | h[1] << 4 | h[0];
        const bool serial = h[7] & 1;
        // Een nieuwe kop sluit onze pagina af (serieel: elke kop; anders alleen in hetzelfde magazijn)
        if (m_receiving && (serial || magazine == m_page >> 8)) {
            finish();
        }
        if (page == m_page) {
            m_receiving = true;
            m_charset = (h[7] & 2) << 1 | (h[7] & 4) >> 1 | (h[7] & 8) >> 3;   // C12, C13, C14
            // Ondertitels worden steeds compleet uitgezonden: altijd met een lege pagina beginnen
            m_rows = {};
            m_enhanced.clear();
        }
        return;
    }
    if (!m_receiving || magazine != m_page >> 8) {
        return;
    }
    if (row <= 24) {
        for (int i = 0; i < 40; ++i) {
            m_rows[size_t(row)][size_t(i)] = bitCount(d[i]) % 2 == 1 ? quint8(d[i] & 0x7F) : quint8(0x20);
        }
    } else if (row == 26) {
        // Letters met accenten: 13 groepjes van adres, soort en teken
        int activeRow = 0;
        for (int i = 1; i < 40; i += 3) {
            const int t = unham2418(quint32(d[i]) | quint32(d[i + 1]) << 8 | quint32(d[i + 2]) << 16);
            if (t < 0) {
                continue;
            }
            const int address = t & 0x3F;
            const int mode = t >> 6 & 0x1F;
            const int value = t >> 11 & 0x7F;
            if (address >= 40) {
                if (mode == 0x04) {
                    activeRow = address == 40 ? 24 : address - 40;
                } else if (mode == 0x1F) {
                    break;   // einde van de lijst
                }
            } else if (activeRow > 0 && value >= 0x20) {
                if (mode == 0x0F) {
                    m_enhanced.insert(activeRow * 40 + address, g2(value));
                } else if (mode >= 0x10) {
                    m_enhanced.insert(activeRow * 40 + address, withAccent(value == 0x2A && mode == 0x10 ? QChar(u'@') : latin(quint8(value), 0), mode & 0x0F));
                }
            }
        }
    }
}

void TeletextDecoder::finish()
{
    m_receiving = false;
    const QString text = render();
    if (text != m_last) {
        m_last = text;
        m_onPage(text);
    }
}

QString TeletextDecoder::render() const
{
    static const char *colours[8] = {"#ffffff", "#ff5555", "#55ff55", "#ffff55", "#7799ff", "#ff77ff", "#55ffff", "#ffffff"};
    QStringList lines;
    for (int r = 1; r <= 23; ++r) {
        const auto &row = m_rows[size_t(r)];
        const bool boxed = std::find(row.begin(), row.end(), quint8(0x0B)) != row.end();
        bool visible = !boxed;
        int colour = 7;
        QString line;
        QString part;
        auto flush = [&] {
            if (!part.trimmed().isEmpty()) {
                if (line.isEmpty()) {
                    part = part.trimmed() + (part.endsWith(QLatin1Char(' ')) ? QStringLiteral(" ") : QString());
                }
                line += colour == 7 ? part.toHtmlEscaped() : QStringLiteral("<font color=\"%1\">%2</font>").arg(QLatin1String(colours[colour]), part.toHtmlEscaped());
            } else if (!line.isEmpty()) {
                line += part;
            }
            part.clear();
        };
        for (int c = 0; c < 40; ++c) {
            const quint8 v = row[size_t(c)];
            if (v < 0x20) {
                if (v == 0x0B) {
                    visible = true;
                } else if (v == 0x0A) {
                    visible = false;
                } else if (v >= 0x01 && v <= 0x07 && v != colour) {
                    flush();
                    colour = v;
                }
                if (visible) {
                    part += QLatin1Char(' ');
                }
                continue;
            }
            if (visible) {
                part += m_enhanced.value(r * 40 + c, latin(v, m_charset));
            }
        }
        flush();
        line = line.simplified();
        if (!line.isEmpty()) {
            lines << line;
        }
    }
    return lines.join(QStringLiteral("<br>"));
}

// ---------------------------------------------------------------------------

TeletextSubtitles::TeletextSubtitles(QObject *parent)
    : QObject(parent)
{
    m_delay = QSettings(appSettingsFile(), QSettings::IniFormat).value(QStringLiteral("iptv/teletextDelay"), 900).toInt();
    // Vangnet: valt de zender weg, dan blijft een ondertitel niet eeuwig staan
    m_clear.setSingleShot(true);
    m_clear.setInterval(20000);
    connect(&m_clear, &QTimer::timeout, this, [this] { show(QString()); });
}

TeletextSubtitles::~TeletextSubtitles()
{
    stop();
}

void TeletextSubtitles::setDelayMs(int ms)
{
    m_delay = qBound(0, ms, 10000);
    QSettings(appSettingsFile(), QSettings::IniFormat).setValue(QStringLiteral("iptv/teletextDelay"), m_delay);
    Q_EMIT delayChanged();
}

void TeletextSubtitles::show(const QString &text)
{
    if (text == m_text) {
        return;
    }
    m_text = text;
    if (!text.isEmpty()) {
        m_clear.start();
    }
    Q_EMIT textChanged();
}

void TeletextSubtitles::start(const QString &url)
{
    stop();
    if (Components::ffmpegPath().isEmpty() && !url.isEmpty() && Components::instance()) {
        // Eerst ffmpeg ophalen (eenmalig); intussen naar een andere zender: dan niet meer beginnen
        const int run = m_run;
        Components::instance()->ensure(Components::Ffmpeg, [this, run, url](bool ok) {
            if (run != m_run) {
                return;
            }
            if (ok && !Components::ffmpegPath().isEmpty()) {
                start(url);
            } else {
                Q_EMIT unavailable(url, QStringLiteral("error"));
            }
        });
        return;
    }
    if (Components::ffmpegPath().isEmpty() || url.isEmpty()) {
        Q_EMIT unavailable(url, QStringLiteral("error"));
        return;
    }
    m_probe = new QObject(this);
    StreamProbe::run(url, m_probe, [this, url](const QList<StreamInfo> &streams) {
        m_probe->deleteLater();
        m_probe = nullptr;
        // Nederlandse teletekst heeft voorrang als er meer zijn
        int chosen = -1;
        for (const StreamInfo &s : streams) {
            if (s.codec == QLatin1String("dvb_teletext") && (chosen < 0 || s.language == QLatin1String("dut") || s.language == QLatin1String("nld"))) {
                chosen = s.index;
            }
        }
        qInfo() << "Teletext: streams" << streams.size() << "teletext stream" << chosen;
        if (chosen < 0) {
            Q_EMIT unavailable(url, streams.isEmpty() ? QStringLiteral("error") : QStringLiteral("none"));
            return;
        }
        launch(url, chosen);
    });
}

void TeletextSubtitles::launch(const QString &url, int stream)
{
    const QString relay = QStringLiteral("udp://127.0.0.1:%1").arg(Components::freeUdpPort());
    const QString target = relay + QStringLiteral("?pkt_size=1316&localport=") + QString::number(Components::freeUdpPort());
    const QStringList args = QStringList{
        QStringLiteral("-hide_banner"), QStringLiteral("-loglevel"), QStringLiteral("error")} + StreamOptions::ffmpegArgs(url) + QStringList{
        QStringLiteral("-reconnect"), QStringLiteral("1"), QStringLiteral("-reconnect_streamed"), QStringLiteral("1"),
        QStringLiteral("-reconnect_delay_max"), QStringLiteral("10"),
        QStringLiteral("-rw_timeout"), QStringLiteral("20000000"),
        QStringLiteral("-protocol_whitelist"), QString::fromLatin1(Components::kStreamProtocols),
        QStringLiteral("-i"), url,
        // 1: beeld en geluid naar de speler
        QStringLiteral("-map"), QStringLiteral("0:v?"), QStringLiteral("-map"), QStringLiteral("0:a?"),
        QStringLiteral("-c"), QStringLiteral("copy"),
        QStringLiteral("-f"), QStringLiteral("fifo"), QStringLiteral("-fifo_format"), QStringLiteral("mpegts"),
        QStringLiteral("-drop_pkts_on_overflow"), QStringLiteral("1"),
        QStringLiteral("-attempt_recovery"), QStringLiteral("1"), QStringLiteral("-recover_any_error"), QStringLiteral("1"),
        QStringLiteral("-recovery_wait_time"), QStringLiteral("1"),
        target,
        // 2: de teletekst, ruw, naar ons
        QStringLiteral("-map"), QStringLiteral("0:%1").arg(stream), QStringLiteral("-c"), QStringLiteral("copy"),
        QStringLiteral("-flush_packets"), QStringLiteral("1"), QStringLiteral("-f"), QStringLiteral("data"), QStringLiteral("pipe:1"),
    };
    const int run = ++m_run;
    auto decoder = std::make_shared<TeletextDecoder>(0x888, [this, run](const QString &text) {
        QTimer::singleShot(m_delay, this, [this, run, text] {
            if (run == m_run && m_process) {
                qInfo() << "Teletext subtitle" << text.size() << "characters";
                show(text);
            }
        });
    });
    m_process = new QProcess(this);
    connect(m_process, &QProcess::readyReadStandardOutput, this, [this, decoder] { decoder->feed(m_process->readAllStandardOutput()); });
    connect(m_process, &QProcess::finished, this, [this](int code) {
        qWarning() << "Teletext: ffmpeg stopped" << code;
        show(QString());
    });
    m_process->start(Components::ffmpegPath(), args);
    if (!m_process->waitForStarted(5000)) {
        stop();
        Q_EMIT unavailable(url, QStringLiteral("error"));
        return;
    }
    qInfo() << "Teletext: relay started";
    Q_EMIT activeChanged();
    Q_EMIT ready(url, relay + QStringLiteral("?overrun_nonfatal=1&fifo_size=1000000&timeout=15000000"));
}

void TeletextSubtitles::stop()
{
    ++m_run;
    if (m_probe) {
        // Nog aan het zoeken: vraag afbreken (QProcess wordt met de eigenaar opgeruimd)
        const auto running = m_probe->findChildren<QProcess *>();
        for (QProcess *p : running) {
            p->disconnect();
            p->kill();
            p->waitForFinished(1000);
        }
        delete m_probe;
        m_probe = nullptr;
    }
    if (m_process) {
        m_process->disconnect(this);
        if (m_process->state() != QProcess::NotRunning) {
            m_process->kill();
            m_process->waitForFinished(2000);
        }
        m_process->deleteLater();
        m_process = nullptr;
        Q_EMIT activeChanged();
    }
    show(QString());
}
