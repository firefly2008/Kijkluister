// SPDX-License-Identifier: GPL-2.0-or-later
#include "introskip.h"

#include <QCollator>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QTimer>
#include <QtConcurrent>

#include <algorithm>
#include <bit>
#include <cstring>

#include "components.h"
#include "paths.h"

namespace {
IntroSkip *s_instance = nullptr;
constexpr double kStep = 4096.0 / 3 / 11025;   // tijd tussen twee waarden van chromaprint
constexpr double kWindow = 1.5;                // een waarde beslaat ruim 2 seconden geluid; voorzichtig afronden
constexpr int kLookSeconds = 600;
constexpr double kShortest = 15;
constexpr double kLongest = 150;
constexpr int kBits = 6;                       // zoveel van de 32 bits mogen verschillen
constexpr int kGap = 28;                       // ~3,5 s haperen binnen de intro mag

const QRegularExpression &episodePattern()
{
    static const QRegularExpression re(QStringLiteral(R"((?:s(\d{1,2})[ ._-]*e\d{1,3}|\b(\d{1,2})x\d{2,3}\b))"), QRegularExpression::CaseInsensitiveOption);
    return re;
}

// Stilte en één aangehouden toon geven steeds dezelfde waarde: die tellen niet mee
QList<bool> usable(const QList<quint32> &p)
{
    QList<bool> ok(p.size(), true);
    for (qsizetype i = 0; i < p.size();) {
        qsizetype j = i + 1;
        while (j < p.size() && std::popcount(p.at(i) ^ p.at(j)) <= 1) {
            ++j;
        }
        if (j - i >= 12) {
            std::fill(ok.begin() + i, ok.begin() + j, false);
        }
        i = j;
    }
    return ok;
}

struct Pair {
    IntroSkip::Range a;
    IntroSkip::Range b;
};
}

IntroSkip::IntroSkip(const QString &dataDir, QObject *parent)
    : QObject(parent)
    , m_dataDir(dataDir)
{
    s_instance = this;
    QFile f(m_dataDir + QStringLiteral("/intros.json"));
    if (f.open(QIODevice::ReadOnly)) {
        m_known = QJsonDocument::fromJson(f.readAll()).object();
    }
}

IntroSkip *IntroSkip::instance()
{
    return s_instance;
}

QString IntroSkip::mode() const
{
    return QSettings(appSettingsFile(), QSettings::IniFormat).value(QStringLiteral("library/introSkip"), QStringLiteral("button")).toString();
}

void IntroSkip::setMode(const QString &mode)
{
    QSettings(appSettingsFile(), QSettings::IniFormat).setValue(QStringLiteral("library/introSkip"), mode);
    setShow(false);
    Q_EMIT changed();
}

QString IntroSkip::fileKey(const QString &path)
{
    // Vervangen bestand (andere grootte): opnieuw zoeken
    return QDir::fromNativeSeparators(path).toLower() + QLatin1Char('|') + QString::number(QFileInfo(path).size());
}

// Afleveringen van hetzelfde seizoen in dezelfde map, de dichtstbijzijnde eerst
QStringList IntroSkip::neighbours(const QString &path)
{
    static const QStringList filters{QStringLiteral("*.mkv"), QStringLiteral("*.mp4"), QStringLiteral("*.avi"), QStringLiteral("*.m4v"),
                                     QStringLiteral("*.ts"), QStringLiteral("*.m2ts"), QStringLiteral("*.wmv"), QStringLiteral("*.mov"), QStringLiteral("*.webm")};
    const QFileInfo own(path);
    const auto season = [](const QString &name) {
        const QRegularExpressionMatch m = episodePattern().match(name);
        return m.hasMatch() ? (m.captured(1) + m.captured(2)).toInt() : -1;
    };
    const int wanted = season(own.fileName());
    if (wanted < 0) {
        return {};
    }
    QStringList names;
    for (const QString &name : own.dir().entryList(filters, QDir::Files)) {
        if (season(name) == wanted) {
            names << name;
        }
    }
    QCollator order;
    order.setNumericMode(true);
    std::sort(names.begin(), names.end(), order);
    const qsizetype at = names.indexOf(own.fileName());
    QStringList result;
    for (qsizetype d = 1; at >= 0 && d < names.size() && result.size() < 2; ++d) {
        for (const qsizetype i : {at + d, at - d}) {
            if (i >= 0 && i < names.size() && result.size() < 2) {
                result << own.dir().filePath(names.at(i));
            }
        }
    }
    return result;
}

void IntroSkip::setFile(const QString &path)
{
    if (path == m_file) {
        return;
    }
    delete m_job;   // een lopende ffmpeg stopt mee
    m_job = nullptr;
    m_file = path;
    m_range = {};
    m_position = 0;
    m_skipped = false;
    setShow(false);
    Q_EMIT changed();
    if (path.isEmpty() || mode() == QLatin1String("off") || !episodePattern().match(QFileInfo(path).fileName()).hasMatch()) {
        return;
    }
    // Geen intro gevonden: pas opnieuw zoeken als er andere afleveringen naast staan
    const QJsonValue known = m_known.value(fileKey(path));
    if (known.isArray() || (known.isString() && known.toString() == neighbours(path).join(QLatin1Char('|')))) {
        apply(path);
        return;
    }
    if (Components::ffmpegPath().isEmpty()) {
        if (Components *c = Components::instance()) {
            c->ensure(Components::Ffmpeg, [this, path](bool ok) {
                if (ok && path == m_file && !Components::ffmpegPath().isEmpty()) {
                    readChapters(path);
                }
            });
        }
        return;
    }
    readChapters(path);
}

void IntroSkip::apply(const QString &path)
{
    if (path != m_file) {
        return;
    }
    const QJsonArray r = m_known.value(fileKey(path)).toArray();
    m_range = r.size() == 2 ? Range{r.at(0).toDouble(), r.at(1).toDouble()} : Range{};
    qInfo() << "Intro:" << (m_range.valid() ? "found" : "none") << m_range.start << m_range.end;
    Q_EMIT changed();
    Q_EMIT found();
}

void IntroSkip::remember(const QString &path, const Range &range)
{
    m_known[fileKey(path)] = QJsonArray{range.start, range.end};
    save();
}

void IntroSkip::rememberNone(const QString &path)
{
    m_known[fileKey(path)] = neighbours(path).join(QLatin1Char('|'));
    save();
}

void IntroSkip::save() const
{
    QSaveFile f(m_dataDir + QStringLiteral("/intros.json"));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(m_known).toJson(QJsonDocument::Compact));
        f.commit();
    }
}

IntroSkip::Range IntroSkip::fromChapters(const QString &out)
{
    // "    Chapter #0:1: start 61.500000, end 121.000000" en daaronder "title           : Intro"
    static const QRegularExpression chapter(QStringLiteral(R"(Chapter #\d+:\d+: start ([\d.]+), end ([\d.]+)\s+Metadata:\s+title\s*: ([^\r\n]+))"));
    static const QRegularExpression intro(QStringLiteral(R"(^\s*(intro|introduction|op|opening|opening credits|opening theme|main title|main titles|title sequence|titles|begintune|leader)\s*$)"),
                                          QRegularExpression::CaseInsensitiveOption);
    auto it = chapter.globalMatch(out);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        const Range r{m.captured(1).toDouble(), m.captured(2).toDouble()};
        if (intro.match(m.captured(3)).hasMatch() && r.end - r.start >= 5 && r.end - r.start <= kLongest * 2) {
            return r;
        }
    }
    return {};
}

void IntroSkip::readChapters(const QString &path)
{
    m_job = new QObject(this);
    auto *p = new QProcess(m_job);
    p->setProcessChannelMode(QProcess::MergedChannels);
    const auto next = [this, p, path] {
        const Range r = fromChapters(QString::fromUtf8(p->readAll()));
        p->deleteLater();
        if (r.valid()) {
            remember(path, r);
            apply(path);
        } else {
            compareNext(path, neighbours(path));
        }
    };
    connect(p, &QProcess::finished, m_job, next);
    connect(p, &QProcess::errorOccurred, m_job, [next](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            next();
        }
    });
    QTimer::singleShot(20000, p, [p] { p->kill(); });
    p->start(Components::ffmpegPath(), {QStringLiteral("-hide_banner"), QStringLiteral("-nostdin"), QStringLiteral("-i"), QDir::toNativeSeparators(path)});
}

void IntroSkip::fingerprint(const QString &path, std::function<void(const QList<quint32> &)> done)
{
    const QString key = fileKey(path);
    if (m_prints.contains(key)) {
        done(m_prints.value(key));
        return;
    }
    auto *p = new QProcess(m_job);
    connect(p, &QProcess::finished, m_job, [this, p, key, done] {
        p->deleteLater();
        const QByteArray raw = p->readAllStandardOutput();
        QList<quint32> values(raw.size() / 4);
        std::memcpy(values.data(), raw.constData(), size_t(values.size()) * 4);
        if (m_prints.size() > 6) {
            m_prints.clear();
        }
        if (!values.isEmpty()) {
            m_prints.insert(key, values);
        }
        done(values);
    });
    connect(p, &QProcess::errorOccurred, m_job, [p, done](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            p->deleteLater();
            done({});
        }
    });
    QTimer::singleShot(180000, p, [p] { p->kill(); });
    // Alleen geluid en één rekenkern: de film zelf mag er niets van merken
    p->start(Components::ffmpegPath(), {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-nostdin"), QStringLiteral("-threads"), QStringLiteral("1"),
                                        QStringLiteral("-t"), QString::number(kLookSeconds), QStringLiteral("-i"), QDir::toNativeSeparators(path),
                                        QStringLiteral("-map"), QStringLiteral("0:a:0"), QStringLiteral("-ac"), QStringLiteral("1"),
                                        QStringLiteral("-f"), QStringLiteral("chromaprint"), QStringLiteral("-fp_format"), QStringLiteral("raw"), QStringLiteral("-")});
}

void IntroSkip::compareNext(const QString &path, QStringList others)
{
    if (others.isEmpty()) {
        rememberNone(path);
        apply(path);
        return;
    }
    const QString other = others.takeFirst();
    fingerprint(path, [this, path, other, others](const QList<quint32> &mine) {
        fingerprint(other, [this, path, other, others, mine](const QList<quint32> &theirs) {
            if (mine.isEmpty() || theirs.isEmpty()) {
                qWarning() << "Intro: no audio fingerprint";   // bv. schijf weg: volgende keer opnieuw proberen
                return;
            }
            auto *watcher = new QFutureWatcher<Pair>(m_job);
            connect(watcher, &QFutureWatcher<Pair>::finished, m_job, [this, watcher, path, other, others] {
                const Pair r = watcher->result();
                watcher->deleteLater();
                if (r.a.valid()) {
                    remember(other, r.b);   // de volgende aflevering weet het dan meteen
                    remember(path, r.a);
                    apply(path);
                } else {
                    compareNext(path, others);
                }
            });
            watcher->setFuture(QtConcurrent::run([mine, theirs] {
                Pair r;
                compare(mine, theirs, r.a, r.b);
                return r;
            }));
        });
    });
}

bool IntroSkip::compare(const QList<quint32> &a, const QList<quint32> &b, Range &inA, Range &inB)
{
    const QList<bool> okA = usable(a);
    const QList<bool> okB = usable(b);
    qsizetype best = 0;
    qsizetype bestStart = 0;
    qsizetype bestShift = 0;
    for (qsizetype shift = 1 - b.size(); shift < a.size(); ++shift) {   // a[i] naast b[i - shift]
        qsizetype start = -1;
        qsizetype last = -1;
        qsizetype hits = 0;
        const auto close = [&] {
            // Minstens de helft moet echt gelijk zijn, anders is het toeval
            if (start >= 0 && last - start > best && hits * 2 > last - start) {
                best = last - start;
                bestStart = start;
                bestShift = shift;
            }
        };
        const qsizetype to = std::min(a.size(), b.size() + shift);
        for (qsizetype i = std::max<qsizetype>(0, shift); i < to; ++i) {
            if (std::popcount(a[i] ^ b[i - shift]) > kBits || !okA[i] || !okB[i - shift]) {
                continue;
            }
            if (start < 0 || i - last > kGap) {
                close();
                start = i;
                hits = 0;
            }
            last = i;
            ++hits;
        }
        close();
    }
    const double length = best * kStep + kWindow;
    if (length < kShortest || length > kLongest) {
        return false;   // te kort: een geluidje; te lang: twee keer dezelfde aflevering
    }
    inA = {bestStart * kStep, bestStart * kStep + length};
    inB = {(bestStart - bestShift) * kStep, (bestStart - bestShift) * kStep + length};
    return true;
}

void IntroSkip::setShow(bool show)
{
    if (show != m_show) {
        m_show = show;
        Q_EMIT changed();
    }
}

void IntroSkip::setPosition(double seconds)
{
    m_position = seconds;
    Q_EMIT positionChanged();
    const bool inside = m_range.valid() && seconds >= m_range.start && seconds < m_range.end - 2;
    const QString how = inside ? mode() : QString();
    if (how == QLatin1String("auto")) {
        if (!m_skipped) {
            skip();
        }
        return;
    }
    setShow(how == QLatin1String("button"));
}

void IntroSkip::skip()
{
    if (!m_range.valid()) {
        return;
    }
    m_skipped = true;
    setShow(false);
    qInfo() << "Intro: skipped to" << m_range.end;
    Q_EMIT seekRequested(m_range.end);
}
