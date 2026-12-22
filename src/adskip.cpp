// SPDX-License-Identifier: GPL-2.0-or-later
#include "adskip.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>

#include <algorithm>
#include <cmath>

#include "components.h"
#include "paths.h"

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
AdSkip *s_instance = nullptr;
constexpr double kShortestSpot = 4;
constexpr double kLongestSpot = 65;
constexpr double kShortestBlock = 45;
constexpr double kLongestBlock = 900;
constexpr double kJump = 60;

// Spotjes duren (bijna) altijd een veelvoud van vijf seconden
bool spotLength(double seconds)
{
    return std::abs(seconds - std::round(seconds / 5) * 5) <= 0.9;
}
}

AdSkip::AdSkip(const QString &dataDir, QObject *parent)
    : QObject(parent)
    , m_dataDir(dataDir)
{
    s_instance = this;
    QFile f(m_dataDir + QStringLiteral("/adbreaks.json"));
    if (f.open(QIODevice::ReadOnly)) {
        m_known = QJsonDocument::fromJson(f.readAll()).object();
    }
}

AdSkip::~AdSkip()
{
    if (m_process) {
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(2000);
    }
    if (s_instance == this) {
        s_instance = nullptr;
    }
}

AdSkip *AdSkip::instance()
{
    return s_instance;
}

bool AdSkip::isRecording(const QString &path) const
{
    return !m_folder.isEmpty()
           && QDir::cleanPath(QDir::fromNativeSeparators(path)).startsWith(QDir::cleanPath(QDir::fromNativeSeparators(m_folder)) + QLatin1Char('/'), Qt::CaseInsensitive);
}

QString AdSkip::mode() const
{
    return QSettings(appSettingsFile(), QSettings::IniFormat).value(QStringLiteral("playback/adSkip"), QStringLiteral("button")).toString();
}

void AdSkip::setMode(const QString &mode)
{
    QSettings(appSettingsFile(), QSettings::IniFormat).setValue(QStringLiteral("playback/adSkip"), mode);
    setShow(false);
    Q_EMIT changed();
}

QString AdSkip::fileKey(const QString &path)
{
    return QDir::fromNativeSeparators(path).toLower() + QLatin1Char('|') + QString::number(QFileInfo(path).size());
}

QJsonValue AdSkip::toJson(const Blocks &blocks)
{
    QJsonArray list;
    for (const auto &b : blocks) {
        list.append(QJsonArray{b.first, b.second});
    }
    return list;
}

AdSkip::Blocks AdSkip::fromJson(const QJsonValue &value)
{
    Blocks blocks;
    for (const QJsonValue &v : value.toArray()) {
        blocks.append({v.toArray().at(0).toDouble(), v.toArray().at(1).toDouble()});
    }
    return blocks;
}

AdSkip::Blocks AdSkip::blocksFrom(QList<QPair<double, double>> cuts)
{
    std::sort(cuts.begin(), cuts.end());
    Blocks blocks;
    qsizetype from = 0;
    const auto close = [&](qsizetype to) {
        // Een zwart moment in het programma zelf valt aan de randen af: dat ligt zelden op een spotlengte
        while (from < to && !spotLength(cuts.at(from + 1).first - cuts.at(from).first)) {
            ++from;
        }
        while (to > from && !spotLength(cuts.at(to).first - cuts.at(to - 1).first)) {
            --to;
        }
        const double length = cuts.at(to).second - cuts.at(from).first;
        qsizetype fitting = 0;
        for (qsizetype i = from; i < to; ++i) {
            fitting += spotLength(cuts.at(i + 1).first - cuts.at(i).first) ? 1 : 0;
        }
        if (to - from >= 3 && fitting * 3 >= (to - from) * 2 && length >= kShortestBlock && length <= kLongestBlock) {
            blocks.append({cuts.at(from).first, cuts.at(to).second});
        }
    };
    for (qsizetype i = 1; i <= cuts.size(); ++i) {
        const double gap = i < cuts.size() ? cuts.at(i).first - cuts.at(i - 1).first : 1e9;
        if (gap < kShortestSpot) {
            cuts.removeAt(i--);   // zelfde overgang, in twee stukjes
        } else if (gap > kLongestSpot) {
            close(i - 1);
            from = i;
        }
    }
    return blocks;
}

void AdSkip::setFile(const QString &path)
{
    if (path == m_file) {
        return;
    }
    m_file = path;
    m_blocks.clear();
    m_position = 0;
    m_autoDone = -1;
    setShow(false);
    if (!path.isEmpty() && mode() != QLatin1String("off")) {
        const QJsonValue known = m_known.value(fileKey(path));
        if (known.isArray()) {
            m_blocks = fromJson(known);
            qInfo() << "Ads:" << m_blocks.size() << "blocks known";
        } else {
            scan(path);
        }
    }
    Q_EMIT changed();
}

void AdSkip::scan(const QString &path)
{
    if (mode() == QLatin1String("off") || m_known.contains(fileKey(path)) || path == m_scanning) {
        return;
    }
    // Wat je nu kijkt gaat voor
    m_queue.removeAll(path);
    path == m_file ? m_queue.prepend(path) : m_queue.append(path);
    startNext();
}

void AdSkip::startNext()
{
    if (m_process || m_queue.isEmpty()) {
        return;
    }
    const QString ffmpeg = Components::ffmpegPath();
    if (ffmpeg.isEmpty()) {
        if (Components *c = Components::instance()) {
            c->ensure(Components::Ffmpeg, [this](bool ok) {
                if (ok && !Components::ffmpegPath().isEmpty()) {
                    startNext();
                }
            });
        }
        return;
    }
    m_scanning = m_queue.takeFirst();
    m_rest.clear();
    m_black.clear();
    m_silent.clear();
    m_silentFrom = -1;
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
#ifdef Q_OS_WIN
    m_process->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) { args->flags |= IDLE_PRIORITY_CLASS; });
#endif
    connect(m_process, &QProcess::readyRead, this, [this] {
        m_rest += m_process->readAll().replace('\r', '\n');
        for (qsizetype at = m_rest.indexOf('\n'); at >= 0; at = m_rest.indexOf('\n')) {
            readLine(QString::fromUtf8(m_rest.first(at)));
            m_rest.remove(0, at + 1);
        }
    });
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) { finishScan(code == 0 && status == QProcess::NormalExit); });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            finishScan(false);
        }
    });
    qInfo() << "Ads: looking in" << QFileInfo(m_scanning).fileName();
    m_process->start(ffmpeg, {
        QStringLiteral("-hide_banner"), QStringLiteral("-nostats"), QStringLiteral("-nostdin"), QStringLiteral("-threads"), QStringLiteral("2"),
        QStringLiteral("-skip_loop_filter"), QStringLiteral("all"), QStringLiteral("-i"), QDir::toNativeSeparators(m_scanning),
        QStringLiteral("-map"), QStringLiteral("0:v:0"), QStringLiteral("-map"), QStringLiteral("0:a:0"),
        QStringLiteral("-vf"), QStringLiteral("scale=160:-2:flags=fast_bilinear,blackdetect=d=0.04:pix_th=0.10"),
        QStringLiteral("-af"), QStringLiteral("silencedetect=noise=-45dB:d=0.12"),
        QStringLiteral("-f"), QStringLiteral("null"), QStringLiteral("-"),
    });
}

void AdSkip::readLine(const QString &line)
{
    static const QRegularExpression black(QStringLiteral(R"(black_start:([\d.]+) black_end:([\d.]+))"));
    static const QRegularExpression silence(QStringLiteral(R"(silence_(start|end): (-?[\d.]+))"));
    if (const auto m = black.match(line); m.hasMatch()) {
        m_black.append({m.captured(1).toDouble(), m.captured(2).toDouble()});
    } else if (const auto m = silence.match(line); m.hasMatch()) {
        if (m.captured(1) == QLatin1String("start")) {
            m_silentFrom = m.captured(2).toDouble();
            return;
        }
        m_silent.append({m_silentFrom, m.captured(2).toDouble()});
        m_silentFrom = -1;
    } else {
        return;
    }
    // Opname die nu speelt: wat al gevonden is meteen gebruiken
    if (m_scanning == m_file) {
        const Blocks blocks = blocksFrom(quietCuts());
        if (blocks != m_blocks) {
            apply(blocks);
        }
    }
}

AdSkip::Blocks AdSkip::quietCuts() const
{
    Blocks cuts;
    for (const auto &b : m_black) {
        // Geluid en beeld lopen in een opname zelden precies gelijk: een kwart seconde speling
        if (std::any_of(m_silent.cbegin(), m_silent.cend(), [&b](const auto &s) { return s.first < b.second + 0.25 && s.second > b.first - 0.25; })
            || (m_silentFrom >= 0 && m_silentFrom < b.second + 0.25)) {
            cuts.append(b);
        }
    }
    return cuts;
}

void AdSkip::finishScan(bool ok)
{
    m_process->disconnect(this);
    m_process->deleteLater();
    m_process = nullptr;
    const QString path = m_scanning;
    m_scanning.clear();
    if (ok) {
        const Blocks cuts = quietCuts();
        const Blocks blocks = blocksFrom(cuts);
        qInfo() << "Ads: found" << blocks.size() << "blocks from" << cuts.size() << "cuts in" << QFileInfo(path).fileName();
        // Opnames die weg zijn niet blijven onthouden
        for (const QString &key : m_known.keys()) {
            if (!QFile::exists(key.section(QLatin1Char('|'), 0, -2))) {
                m_known.remove(key);
            }
        }
        m_known.insert(fileKey(path), toJson(blocks));
        QSaveFile f(m_dataDir + QStringLiteral("/adbreaks.json"));
        if (f.open(QIODevice::WriteOnly)) {
            f.write(QJsonDocument(m_known).toJson(QJsonDocument::Compact));
            f.commit();
        }
        if (path == m_file) {
            apply(blocks);
        }
        Q_EMIT scanned(path, int(blocks.size()));
    } else {
        qWarning() << "Ads: could not read" << QFileInfo(path).fileName();
    }
    startNext();
}

void AdSkip::apply(const Blocks &blocks)
{
    m_blocks = blocks;
    m_autoDone = -1;
    Q_EMIT changed();
}

int AdSkip::blockAt(double seconds) const
{
    for (int i = 0; i < m_blocks.size(); ++i) {
        if (seconds >= m_blocks.at(i).first && seconds < m_blocks.at(i).second - 2) {
            return i;
        }
    }
    return -1;
}

void AdSkip::setShow(bool show)
{
    if (show != m_show) {
        m_show = show;
        Q_EMIT changed();
    }
}

void AdSkip::setPosition(double seconds)
{
    m_position = seconds;
    const int block = blockAt(seconds);
    const QString how = block >= 0 ? mode() : QString();
    if (how == QLatin1String("auto")) {
        // Eén keer per blok: wie terugspoelt wil het kennelijk zien
        if (m_autoDone != block) {
            m_autoDone = block;
            skip();
        }
        return;
    }
    setShow(how == QLatin1String("button"));
}

void AdSkip::skip()
{
    const int block = blockAt(m_position);
    if (block < 0) {
        return;
    }
    setShow(false);
    const double end = m_blocks.at(block).second;
    m_position = end;
    qInfo() << "Ads: skipped to" << end;
    Q_EMIT seekRequested(end);
}

void AdSkip::jump()
{
    if (m_file.isEmpty()) {
        return;
    }
    if (blockAt(m_position) >= 0) {
        skip();
        return;
    }
    m_position += kJump;   // meteen bijhouden: twee keer drukken is twee minuten
    Q_EMIT seekRequested(m_position);
}

bool AdSkip::selfTest()
{
    const auto cuts = [](const QList<double> &at) {
        QList<QPair<double, double>> list;
        for (double t : at) {
            list.append({t, t + 0.2});
        }
        return list;
    };
    // Blok van 20 + 30 + 15 + 30 s met 12 s ervoor een zwart moment in het programma, en verderop losse overgangen
    const Blocks one = blocksFrom(cuts({588, 600, 620.1, 650, 665.2, 695, 1500, 1512, 2400}));
    const bool ok1 = one.size() == 1 && one.first().first == 600 && std::abs(one.first().second - 695.2) < 0.01;
    const bool ok2 = blocksFrom(cuts({10, 17.4, 29.8, 41.2, 48.8})).isEmpty();   // film met veel zwarte overgangen
    const bool ok3 = blocksFrom({}).isEmpty() && blocksFrom(cuts({5})).isEmpty();
    qInfo() << "Ad blocks" << ok1 << ok2 << ok3;
    return ok1 && ok2 && ok3;
}
