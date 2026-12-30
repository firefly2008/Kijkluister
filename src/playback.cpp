// SPDX-License-Identifier: GPL-2.0-or-later
#include "playback.h"

#include <QDebug>
#include <QFile>
#include <QLocale>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStringDecoder>
#include <QStringEncoder>

#include <algorithm>

namespace {
Playback *s_instance = nullptr;
const QList<double> kSpeeds{0.8, 1.0, 1.1, 1.25, 1.5, 1.75, 2.0};

double cleanSpeed(double speed)
{
    return speed >= 0.5 && speed <= 3 ? speed : 1.0;
}
}

Playback::Playback(const QString &dataDir, QObject *parent)
    : QObject(parent)
    , m_settings(dataDir + QStringLiteral("/settings.ini"), QSettings::IniFormat)
{
    s_instance = this;
    m_soundTimer.setSingleShot(true);
    m_soundTimer.setInterval(1200);
    connect(&m_soundTimer, &QTimer::timeout, this, [this] { applySound(m_soundWanted); });
}

Playback *Playback::instance()
{
    return s_instance;
}

void Playback::set(const QString &key, const QVariant &value)
{
    m_settings.setValue(key, value);
    m_settings.sync();
    qInfo() << "Playback:" << key << value.toString();
    Q_EMIT changed();
}

bool Playback::loudness() const { return m_settings.value(QStringLiteral("playback/loudness"), true).toBool(); }
void Playback::setLoudness(bool on) { set(QStringLiteral("playback/loudness"), on); }
bool Playback::liveBuffer() const { return m_settings.value(QStringLiteral("playback/liveBuffer"), true).toBool(); }
void Playback::setLiveBuffer(bool on) { set(QStringLiteral("playback/liveBuffer"), on); }
int Playback::liveBufferSeconds() const
{
    const int s = m_settings.value(QStringLiteral("playback/liveBufferSeconds"), 3).toInt();
    return s == 6 || s == 10 ? s : 3;
}
void Playback::setLiveBufferSeconds(int seconds) { set(QStringLiteral("playback/liveBufferSeconds"), seconds); }
bool Playback::dutchSubtitles() const { return m_settings.value(QStringLiteral("playback/dutchSubtitles"), true).toBool(); }
void Playback::setDutchSubtitles(bool on) { set(QStringLiteral("playback/dutchSubtitles"), on); }

// Namen zoals "S: Dutch [dut] (srt)", "Film.2020.nl.srt" of "Dutch (Volledig)"
bool Playback::isDutchTrack(const QString &name)
{
    static const QRegularExpression code(QStringLiteral(R"(\[([a-z]{2,3})\]|\.([a-z]{2,3})\.(?:srt|ass|ssa|sub|vtt)\b)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression word(QStringLiteral(R"((?<![a-z])(dutch|nederlands|nederlandse|vlaams|flemish|dut|nld|nl)(?![a-z]))"), QRegularExpression::CaseInsensitiveOption);
    // Een taalcode is zekerder dan een woord: dat kan ook in de titel van de film staan
    if (const auto m = code.match(name); m.hasMatch()) {
        const QString c = (m.captured(1) + m.captured(2)).toLower();
        if (c != QLatin1String("und")) {
            return c == QLatin1String("nl") || c == QLatin1String("nld") || c == QLatin1String("dut");
        }
    }
    return word.match(name).hasMatch();
}

int Playback::dutchTrack(const QStringList &audio, int activeAudio, const QStringList &subtitles, int activeSubtitle) const
{
    if (!dutchSubtitles() || isDutchTrack(audio.value(std::max(0, activeAudio)))) {
        return -1;
    }
    static const QRegularExpression partly(QStringLiteral("forced|geforceerd|signs|songs"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression deaf(QStringLiteral(R"((?<![a-z])(sdh|cc|hearing|doven|slechthorenden)(?![a-z]))"), QRegularExpression::CaseInsensitiveOption);
    int best = -1, bestScore = 0;
    for (int i = 0; i < subtitles.size(); ++i) {
        const QString &name = subtitles.at(i);
        // "Forced" vertaalt alleen losse stukjes: dat is geen ondertiteling van de hele film
        if (!isDutchTrack(name) || partly.match(name).hasMatch()) {
            continue;
        }
        if (i == activeSubtitle) {
            return -1;
        }
        const int score = deaf.match(name).hasMatch() ? 1 : 2;
        if (score > bestScore) {
            bestScore = score;
            best = i;
        }
    }
    return best;
}

bool Playback::muteSubtitles() const { return m_settings.value(QStringLiteral("playback/muteSubtitles"), true).toBool(); }

void Playback::setMuteSubtitles(bool on)
{
    const bool was = quiet();
    set(QStringLiteral("playback/muteSubtitles"), on);
    if (quiet() != was) {
        Q_EMIT quietChanged();
    }
}

void Playback::setWatching(bool on)
{
    if (on != m_watching) {
        m_watching = on;
        Q_EMIT changed();
    }
}

void Playback::setSoundOff(bool off)
{
    if (m_soundTest || off == m_soundWanted) {
        return;
    }
    m_soundWanted = off;
    m_soundTimer.start();
}

void Playback::testSoundOff(bool off)
{
    m_soundTest = true;
    m_soundWanted = off;
    m_soundTimer.stop();
    applySound(off);
}

void Playback::applySound(bool off)
{
    if (off == m_soundOff) {
        return;
    }
    const bool was = quiet();
    m_soundOff = off;
    if (quiet() != was) {
        qInfo() << "Playback: sound off, subtitles wanted" << quiet();
        Q_EMIT quietChanged();
    }
}

int Playback::muteTrack(const QStringList &subtitles, int activeSubtitle) const
{
    static const QRegularExpression partly(QStringLiteral("forced|geforceerd|signs|songs"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression english(QStringLiteral(R"((?<![a-z])(english|engels|eng|en)(?![a-z]))"), QRegularExpression::CaseInsensitiveOption);
    if (activeSubtitle >= 0 && !partly.match(subtitles.value(activeSubtitle)).hasMatch()) {
        return -1;
    }
    int best = -1, bestScore = 0;
    for (int i = 0; i < subtitles.size(); ++i) {
        const QString &name = subtitles.at(i);
        if (partly.match(name).hasMatch()) {
            continue;
        }
        const int score = isDutchTrack(name) ? 3 : english.match(name).hasMatch() ? 2 : 1;
        if (score > bestScore) {
            bestScore = score;
            best = i;
        }
    }
    return best;
}

void Playback::setPrivateViewing(bool on)
{
    if (on != m_private) {
        m_private = on;
        qInfo() << "Playback: private viewing" << on;
        Q_EMIT changed();
    }
}
QString Playback::subSize() const { return m_settings.value(QStringLiteral("playback/subSize"), QStringLiteral("normal")).toString(); }
QString Playback::subColor() const { return m_settings.value(QStringLiteral("playback/subColor"), QStringLiteral("white")).toString(); }
QString Playback::subBackground() const { return m_settings.value(QStringLiteral("playback/subBackground"), QStringLiteral("half")).toString(); }

void Playback::setSubtitle(const QString &part, const QString &value)
{
    const QString key = part == QLatin1String("size") ? QStringLiteral("playback/subSize")
                      : part == QLatin1String("color") ? QStringLiteral("playback/subColor")
                                                       : QStringLiteral("playback/subBackground");
    // Pas als iemand hier iets kiest krijgt MPC-HC een eigen stijl; tot dan blijft zijn eigen instelling staan
    m_settings.setValue(QStringLiteral("playback/subStyled"), true);
    set(key, value);
}

qreal Playback::subScale() const
{
    const QString s = subSize();
    return s == QLatin1String("small") ? 0.8 : s == QLatin1String("large") ? 1.3 : s == QLatin1String("xlarge") ? 1.65 : 1.0;
}

QColor Playback::subColorValue() const
{
    const QString c = subColor();
    return c == QLatin1String("yellow") ? QColor(255, 235, 59) : c == QLatin1String("green") ? QColor(120, 230, 130)
         : c == QLatin1String("cyan") ? QColor(110, 225, 255) : QColor(Qt::white);
}

QColor Playback::subBackgroundValue() const
{
    const QString b = subBackground();
    return b == QLatin1String("none") ? QColor(0, 0, 0, 0) : b == QLatin1String("black") ? QColor(0, 0, 0) : QColor(0, 0, 0, 176);
}

double Playback::recordingSpeed() const { return cleanSpeed(m_settings.value(QStringLiteral("playback/recordingSpeed"), 1.0).toDouble()); }
void Playback::setRecordingSpeed(double speed) { set(QStringLiteral("playback/recordingSpeed"), cleanSpeed(speed)); }
double Playback::podcastSpeed() const { return cleanSpeed(m_settings.value(QStringLiteral("playback/podcastSpeed"), 1.0).toDouble()); }
void Playback::setPodcastSpeed(double speed) { set(QStringLiteral("playback/podcastSpeed"), cleanSpeed(speed)); }

QVariantList Playback::speeds() const
{
    QVariantList list;
    for (double s : kSpeeds) {
        list.append(s);
    }
    return list;
}

double Playback::nextSpeed(double speed) const
{
    for (double s : kSpeeds) {
        if (s > speed + 0.01) {
            return s;
        }
    }
    return kSpeeds.first();
}

QString Playback::speedText(double speed)
{
    return QLocale().toString(speed, 'g', 3) + QStringLiteral("×");
}

// STSStyle van MPC-HC als tekst: marges, uitlijning, randstijl (0 = omlijning, 1 = vlak), schaduw, omlijning,
// vier kleuren (0xBBGGRR: tekst, karaoke, rand/vlak, schaduw), vier doorzichtigheden (0 = dicht), lettertype.
QString Playback::mpcSubtitleStyle() const
{
    const QColor c = subColorValue();
    const QString b = subBackground();
    const bool box = b != QLatin1String("none");
    const QString text = QStringLiteral("0x%1%2%3").arg(c.blue(), 2, 16, QLatin1Char('0')).arg(c.green(), 2, 16, QLatin1Char('0')).arg(c.red(), 2, 16, QLatin1Char('0'));
    const QString number = QStringLiteral("%1");
    const auto real = [](double v) { return QString::number(v, 'f', 6); };
    const QStringList items{
        QStringLiteral("20"), QStringLiteral("20"), QStringLiteral("20"), QStringLiteral("20"), QStringLiteral("2"),
        number.arg(box ? 1 : 0), real(box ? 0 : 2), real(box ? 0 : 2), real(box ? 3 : 2.5), real(box ? 2 : 2.5),
        text, QStringLiteral("0x00ffff"), QStringLiteral("0x000000"), QStringLiteral("0x000000"),
        QStringLiteral("0x00"), QStringLiteral("0x00"), b == QLatin1String("half") ? QStringLiteral("0x50") : QStringLiteral("0x00"), QStringLiteral("0x80"),
        QStringLiteral("1"), QStringLiteral("Arial"), real(18 * subScale()), real(100), real(100), real(0),
        QStringLiteral("700"), QStringLiteral("0"), QStringLiteral("0"), QStringLiteral("0"),
        QStringLiteral("0"), real(0), real(0), real(0), real(0), QStringLiteral("1"),
    };
    return items.join(QLatin1Char(';'));
}

QByteArray Playback::patchIni(const QByteArray &ini, const QList<QPair<QString, QString>> &values)
{
    // MPC-HC schrijft UTF-16 met BOM; wijzelf en oudere versies gewone tekst
    const bool wide = ini.startsWith("\xFF\xFE");
    QStringDecoder decoder(wide ? QStringDecoder::Utf16LE : QStringDecoder::Utf8);
    const QString text = decoder(wide ? ini.mid(2) : ini);
    QStringList lines = text.split(QLatin1Char('\n'));
    for (QString &line : lines) {
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }
    }
    while (!lines.isEmpty() && lines.last().isEmpty()) {
        lines.removeLast();
    }
    qsizetype section = -1;
    for (qsizetype i = 0; i < lines.size(); ++i) {
        if (lines.at(i).trimmed().compare(QLatin1String("[Settings]"), Qt::CaseInsensitive) == 0) {
            section = i;
            break;
        }
    }
    if (section < 0) {
        section = lines.size();
        lines << QStringLiteral("[Settings]");
    }
    for (const auto &[key, value] : values) {
        const QString line = key + QLatin1Char('=') + value;
        qsizetype at = section + 1;
        bool done = false;
        for (; at < lines.size() && !lines.at(at).startsWith(QLatin1Char('[')); ++at) {
            if (lines.at(at).section(QLatin1Char('='), 0, 0).trimmed().compare(key, Qt::CaseInsensitive) == 0) {
                lines[at] = line;
                done = true;
                break;
            }
        }
        if (!done) {
            lines.insert(section + 1, line);
        }
    }
    const QString out = lines.join(QLatin1String("\r\n")) + QLatin1String("\r\n");
    if (!wide) {
        return out.toUtf8();
    }
    QStringEncoder encoder(QStringEncoder::Utf16LE);
    return QByteArray("\xFF\xFE", 2) + QByteArray(encoder(out));
}

void Playback::applyToMpc(const QString &iniFile)
{
    QList<QPair<QString, QString>> values;
    if (loudness()) {
        // Ingebouwd in MPC-HC: zachte stukken harder zetten, harde stukken binnen de grens houden
        values << qMakePair(QStringLiteral("EnableAudioSwitcher"), QStringLiteral("1")) << qMakePair(QStringLiteral("AudioNormalize"), QStringLiteral("1"))
               << qMakePair(QStringLiteral("AudioNormalizeRecover"), QStringLiteral("1")) << qMakePair(QStringLiteral("AudioMaxNormFactor"), QStringLiteral("400"));
        m_settings.setValue(QStringLiteral("playback/mpcNormalize"), true);
    } else if (m_settings.value(QStringLiteral("playback/mpcNormalize")).toBool()) {
        // Alleen terugdraaien wat wij hebben aangezet
        values << qMakePair(QStringLiteral("AudioNormalize"), QStringLiteral("0"));
        m_settings.remove(QStringLiteral("playback/mpcNormalize"));
    }
    if (m_settings.value(QStringLiteral("playback/subStyled")).toBool()) {
        values << qMakePair(QStringLiteral("SPDefaultStyle"), mpcSubtitleStyle());
    }
    if (values.isEmpty()) {
        return;
    }
    QFile file(iniFile);
    QByteArray before;
    if (file.exists()) {
        if (!file.open(QIODevice::ReadOnly)) {
            return;
        }
        before = file.readAll();
        file.close();
    }
    const QByteArray after = patchIni(before, values);
    if (after == before) {
        return;
    }
    QSaveFile out(iniFile);
    if (out.open(QIODevice::WriteOnly) && out.write(after) == after.size() && out.commit()) {
        qInfo() << "MPC-HC: settings updated" << values.size();
    } else {
        qWarning() << "MPC-HC: could not update settings" << out.errorString();
    }
}

bool Playback::selfTest()
{
    const QList<QPair<QString, QString>> values{{QStringLiteral("AudioNormalize"), QStringLiteral("1")}, {QStringLiteral("SPDefaultStyle"), QStringLiteral("x")}};
    const QByteArray plain = patchIni("[Other]\r\nAudioNormalize=7\r\n[Settings]\r\naudionormalize=0\r\nVolume=80\r\n[Last]\r\nA=1\r\n", values);
    const bool okPlain = plain == "[Other]\r\nAudioNormalize=7\r\n[Settings]\r\nSPDefaultStyle=x\r\nAudioNormalize=1\r\nVolume=80\r\n[Last]\r\nA=1\r\n";
    QStringEncoder encoder(QStringEncoder::Utf16LE);
    const auto wide = [&encoder](const QString &s) { return QByteArray("\xFF\xFE", 2) + QByteArray(encoder(s)); };
    const bool okWide = patchIni(wide(QStringLiteral("[Settings]\r\nTitel=é\r\n")), {{QStringLiteral("A"), QStringLiteral("1")}}) == wide(QStringLiteral("[Settings]\r\nA=1\r\nTitel=é\r\n"));
    const bool okEmpty = patchIni({}, {{QStringLiteral("A"), QStringLiteral("1")}}) == "[Settings]\r\nA=1\r\n";
    const bool okStyle = mpcSubtitleStyle().count(QLatin1Char(';')) == 33;
    // 4.33: welk ondertitelspoor gaat vanzelf aan (met de instelling aan, ongeacht wat er nu gekozen is)
    const bool was = dutchSubtitles();
    m_settings.setValue(QStringLiteral("playback/dutchSubtitles"), true);
    const QString en = QStringLiteral("A: English [eng] (ac3)"), nl = QStringLiteral("A: Dutch [dut] (aac)");
    const QStringList subs{QStringLiteral("S: English [eng] (srt)"), QStringLiteral("S: Dutch [dut] (srt, forced)"), QStringLiteral("S: Dutch SDH [dut] (srt)"), QStringLiteral("S: Dutch [dut] (srt)")};
    const bool okTrack = dutchTrack({en}, 0, subs, 0) == 3 && dutchTrack({nl, en}, 0, subs, 0) == -1 && dutchTrack({nl, en}, 1, subs, -1) == 3
                         && dutchTrack({en}, 0, subs, 3) == -1 && dutchTrack({en}, 0, subs.mid(0, 2), 0) == -1 && dutchTrack({}, -1, subs.mid(0, 3), 0) == 2
                         && dutchTrack({en}, 0, {QStringLiteral("The.Dutch.2012.en.srt"), QStringLiteral("The.Dutch.2012.nl.srt")}, 0) == 1;
    m_settings.setValue(QStringLiteral("playback/dutchSubtitles"), false);
    const bool okOff = dutchTrack({en}, 0, subs, 0) == -1;
    m_settings.setValue(QStringLiteral("playback/dutchSubtitles"), was);
    const bool okMute = muteTrack(subs, -1) >= 2 && muteTrack(subs, 0) == -1 && muteTrack({QStringLiteral("French"), en}, -1) == 1
                        && muteTrack({QStringLiteral("French")}, -1) == 0 && muteTrack({}, -1) == -1
                        && muteTrack({QStringLiteral("Dutch (Forced)"), en}, 0) == 1;
    qInfo() << "Playback mute ok" << okMute;
    qInfo() << "Playback ini" << okPlain << okWide << okEmpty << okStyle << okTrack << okOff;
    return okPlain && okWide && okEmpty && okStyle && okTrack && okOff && okMute;
}
