// SPDX-License-Identifier: GPL-2.0-or-later
#include "autobackup.h"
#include "backupcrypt.h"
#include "securestore.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QTemporaryDir>

namespace {
constexpr int kKeep = 4;
const QString kStaged = QStringLiteral("/terugzetten.kbak");

// Alleen wat niet opnieuw te downloaden is; caches (gids, posters, zenderlijsten van de aanbieder) niet
bool wanted(const QString &name)
{
    static const QRegularExpression names(QStringLiteral(
        "^(settings\\.ini|(iptv-states|recordings-schedule|vod-progress|vod-seen|vod-follow|downloads)\\.json|(watchlist|ratings|watch-history)(-[A-Za-z0-9_-]{1,40})?\\.json)$"));
    return names.match(name).hasMatch();
}

const QString kSettings = QStringLiteral("settings");   // back-up met wachtwoord: losse waarden in plaats van settings.ini zelf

QJsonObject parse(const QByteArray &packed)
{
    const QJsonObject all = QJsonDocument::fromJson(qUncompress(packed)).object();
    return all.value(QStringLiteral("app")) == QLatin1String("kijkluister") ? all : QJsonObject();
}

QByteArray pack(const QJsonObject &files, const QByteArray &settings = {})
{
    QJsonObject all{{QStringLiteral("app"), QStringLiteral("kijkluister")}, {QStringLiteral("files"), files}};
    if (!settings.isEmpty()) {
        all.insert(kSettings, QString::fromLatin1(settings.toBase64()));
    }
    return qCompress(QJsonDocument(all).toJson(QJsonDocument::Compact));
}

QJsonObject readBackup(const QString &path)
{
    return parse(SecureStore::readFile(path)).value(QStringLiteral("files")).toObject();
}

// De bestanden naast settings.ini, leesbaar
QJsonObject collect(const QString &dataDir)
{
    QJsonObject files;
    const QStringList names = QDir(dataDir).entryList(QDir::Files);
    for (const QString &name : names) {
        if (!wanted(name) || name.endsWith(QLatin1String(".ini"))) {
            continue;
        }
        if (const QByteArray data = SecureStore::readFile(dataDir + QLatin1Char('/') + name); !data.isEmpty()) {
            files.insert(name, QString::fromLatin1(data.toBase64()));
        }
    }
    return files;
}

// Hoort bij de pc zelf en niet bij de gebruiker: blijft zoals het op deze pc is
bool ofThisPc(const QString &key)
{
    return key.startsWith(QLatin1String("components/")) || key.startsWith(QLatin1String("update/"))
           || key == QLatin1String("global/syncId") || key == QLatin1String("cast/uuid");
}

bool writeSettings(const QString &settings, const QByteArray &data)
{
    // Eerst helemaal klaar in een los bestand, dan pas de oude vervangen
    const QString fresh = settings + QStringLiteral(".nieuw");
    QFile::remove(fresh);
    if (!SecureStore::importSettings(fresh, data)) {
        QFile::remove(fresh);
        return false;
    }
    {
        QSettings to(fresh, QSettings::IniFormat), from(settings, QSettings::IniFormat);
        const QStringList theirs = to.allKeys(), ours = from.allKeys();
        for (const QString &k : theirs) {
            if (ofThisPc(k)) {
                to.remove(k);
            }
        }
        for (const QString &k : ours) {
            if (ofThisPc(k)) {
                to.setValue(k, from.value(k));
            }
        }
        to.sync();
        if (to.status() != QSettings::NoError) {
            return false;
        }
    }
    QFile in(fresh);
    QSaveFile out(settings);
    const bool ok = in.open(QIODevice::ReadOnly) && out.open(QIODevice::WriteOnly) && out.write(in.readAll()) == in.size() && out.commit();
    in.close();
    QFile::remove(fresh);
    return ok;
}
}

QString AutoBackup::folder(const QString &dataDir)
{
    return dataDir + QStringLiteral("/backups");
}

QStringList AutoBackup::list(const QString &dataDir)
{
    return QDir(folder(dataDir)).entryList({QStringLiteral("kijkluister-*.kbak")}, QDir::Files, QDir::Name | QDir::Reversed);
}

bool AutoBackup::due(const QString &dataDir, int days)
{
    const QStringList files = list(dataDir);
    if (files.isEmpty()) {
        return true;
    }
    const QDateTime last = QFileInfo(folder(dataDir) + QLatin1Char('/') + files.first()).lastModified();
    // Ook als de klok is teruggezet weer beginnen
    return qAbs(last.secsTo(QDateTime::currentDateTime())) >= qint64(days) * 86400;
}

QString AutoBackup::make(const QString &dataDir)
{
    QSettings(dataDir + QStringLiteral("/settings.ini"), QSettings::IniFormat).sync();
    QJsonObject files = collect(dataDir);
    if (QFile f(dataDir + QStringLiteral("/settings.ini")); f.open(QIODevice::ReadOnly)) {
        files.insert(QStringLiteral("settings.ini"), QString::fromLatin1(f.readAll().toBase64()));
    }
    if (!files.contains(QStringLiteral("settings.ini")) || !QDir().mkpath(folder(dataDir))) {
        qWarning() << "Auto backup: nothing to save or no folder";
        return {};
    }
    const QString name = QStringLiteral("kijkluister-%1.kbak").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH.mm")));
    const QString path = folder(dataDir) + QLatin1Char('/') + name;
    if (!SecureStore::writeFile(path, pack(files))) {
        qWarning() << "Auto backup failed";
        return {};
    }
    // Pas opruimen als de nieuwe echt goed te lezen is
    if (readBackup(path).size() != files.size()) {
        qWarning() << "Auto backup: could not read it back";
        QFile::remove(path);
        return {};
    }
    const QStringList kept = list(dataDir);
    for (const QString &old : kept.mid(kKeep)) {
        QFile::remove(folder(dataDir) + QLatin1Char('/') + old);
    }
    qInfo() << "Auto backup made:" << files.size() << "files";
    return name;
}

bool AutoBackup::stage(const QString &dataDir, const QString &fileName)
{
    const QString source = folder(dataDir) + QLatin1Char('/') + QFileInfo(fileName).fileName();
    if (readBackup(source).isEmpty()) {
        qWarning() << "Auto backup: not readable";
        return false;
    }
    QFile::remove(dataDir + kStaged);
    return QFile::copy(source, dataDir + kStaged);
}

bool AutoBackup::makePortable(const QString &dataDir, const QString &target, const QString &password)
{
    const QString ini = dataDir + QStringLiteral("/settings.ini");
    QSettings(ini, QSettings::IniFormat).sync();
    if (!QFile::exists(ini)) {
        return false;
    }
    const QByteArray packed = pack(collect(dataDir), SecureStore::exportSettings(ini));
    const QByteArray sealed = BackupCrypt::seal(packed, password);
    QSaveFile out(target);
    if (sealed.isEmpty() || !out.open(QIODevice::WriteOnly) || out.write(sealed) != sealed.size() || !out.commit()) {
        qWarning() << "Backup with password failed";
        return false;
    }
    // Pas goed als hij van de schijf met dit wachtwoord weer opengaat
    QFile back(target);
    if (!back.open(QIODevice::ReadOnly) || BackupCrypt::open(back.readAll(), password) != packed) {
        qWarning() << "Backup with password: could not read it back";
        back.close();
        QFile::remove(target);
        return false;
    }
    qInfo() << "Backup with password made" << sealed.size() << "bytes";
    return true;
}

AutoBackup::Result AutoBackup::stagePortable(const QString &dataDir, const QString &source, const QString &password)
{
    QFile file(source);
    if (file.size() > 256 * 1024 * 1024 || !file.open(QIODevice::ReadOnly)) {
        return Result::NotABackup;
    }
    const QByteArray sealed = file.readAll();
    if (!BackupCrypt::isSealed(sealed)) {
        return Result::NotABackup;
    }
    const QByteArray packed = BackupCrypt::open(sealed, password);
    if (packed.isEmpty()) {
        return Result::WrongPassword;
    }
    // Klaargezet is hij weer versleuteld voor deze Windows-gebruiker
    if (parse(packed).value(kSettings).toString().isEmpty() || !SecureStore::writeFile(dataDir + kStaged, packed)) {
        return Result::NotABackup;
    }
    return Result::Ok;
}

bool AutoBackup::staged(const QString &dataDir)
{
    return QFile::exists(dataDir + kStaged);
}

bool AutoBackup::applyStaged(const QString &dataDir)
{
    const QString staged = dataDir + kStaged;
    if (!QFile::exists(staged)) {
        return false;
    }
    const QJsonObject all = parse(SecureStore::readFile(staged));
    const QJsonObject files = all.value(QStringLiteral("files")).toObject();
    const QByteArray values = QByteArray::fromBase64(all.value(kSettings).toString().toLatin1());
    QFile::remove(staged);       // hooguit één keer proberen: nooit in een lus terechtkomen
    if (values.isEmpty() && !files.contains(QStringLiteral("settings.ini"))) {
        qWarning() << "Auto backup: staged file not usable";
        return false;
    }
    const QString settings = dataDir + QStringLiteral("/settings.ini");
    QFile::remove(settings + QStringLiteral(".voor-terugzetten"));
    QFile::copy(settings, settings + QStringLiteral(".voor-terugzetten"));
    if (!values.isEmpty() && !writeSettings(settings, values)) {
        qWarning() << "Auto backup: settings not restored";
        return false;
    }
    bool ok = true;
    for (auto it = files.begin(); it != files.end(); ++it) {
        if (!wanted(it.key())) {
            continue;   // geen vreemde namen of paden
        }
        const QByteArray data = QByteArray::fromBase64(it.value().toString().toLatin1());
        const QString path = dataDir + QLatin1Char('/') + it.key();
        if (it.key().endsWith(QLatin1String(".ini"))) {
            QSaveFile f(path);
            ok = f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit() && ok;
        } else {
            ok = SecureStore::writeFile(path, data) && ok;
        }
    }
    qInfo() << "Auto backup restored:" << files.size() << "files" << ok;
    return ok;
}

bool AutoBackup::selfTest()
{
    QTemporaryDir dir;
    const QString d = dir.path();
    const auto put = [&d](const QString &name, const QByteArray &data) {
        QFile f(d + QLatin1Char('/') + name);
        return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
    };
    const auto get = [&d](const QString &name) {
        return SecureStore::readFile(d + QLatin1Char('/') + name);
    };
    bool ok = put(QStringLiteral("settings.ini"), "[iptv]\nbron=eerst\n") && SecureStore::writeFile(d + QStringLiteral("/vod-seen.json"), "{\"a\":1}")
              && put(QStringLiteral("iptv-epg.json"), "gids");
    ok = ok && due(d);
    const QString name = make(d);
    ok = ok && !name.isEmpty() && !due(d) && list(d) == QStringList{name};
    // Het bestand zelf mag niets leesbaars bevatten (op Linux is er geen DPAPI, maar wel compressie)
    QFile raw(folder(d) + QLatin1Char('/') + name);
    ok = ok && raw.open(QIODevice::ReadOnly) && !raw.readAll().contains("eerst");
    raw.close();   // Windows vervangt geen bestand dat nog open staat
    ok = ok && put(QStringLiteral("settings.ini"), "[iptv]\nbron=stuk\n") && SecureStore::writeFile(d + QStringLiteral("/vod-seen.json"), "{}");
    ok = ok && stage(d, QStringLiteral("../backups/") + name) && applyStaged(d) && !applyStaged(d);
    ok = ok && get(QStringLiteral("settings.ini")).contains("eerst") && get(QStringLiteral("vod-seen.json")) == "{\"a\":1}" && get(QStringLiteral("iptv-epg.json")) == "gids";
    ok = ok && !stage(d, QStringLiteral("bestaat-niet.kbak"));
    // Er blijven er vier over
    for (int n = 1; n <= 5; ++n) {
        ok = ok && QFile::copy(folder(d) + QLatin1Char('/') + name, folder(d) + QStringLiteral("/kijkluister-2020-01-0%1 10.00.kbak").arg(n));
    }
    make(d);
    ok = ok && list(d).size() == kKeep;

    // 4.32: met wachtwoord, van de ene pc (d) naar de andere (e)
    QTemporaryDir other;
    const QString e = other.path();
    const QString target = d + QStringLiteral("/overal.kijkluister"), password = QStringLiteral("Zomer in 2027");
    const QVariantList sources{QVariantMap{{QStringLiteral("name"), QStringLiteral("Aanbieder")}, {QStringLiteral("password"), QStringLiteral("geheim123")}}};
    {
        QSettings a(d + QStringLiteral("/settings.ini"), QSettings::IniFormat), b(e + QStringLiteral("/settings.ini"), QSettings::IniFormat);
        a.setValue(QStringLiteral("skin"), QStringLiteral("appletv"));
        a.setValue(QStringLiteral("components/ffmpeg"), QStringLiteral("oud"));
        a.setValue(QStringLiteral("global/syncId"), QStringLiteral("pc-a"));
        SecureStore::setValue(a, QStringLiteral("iptv/sources"), sources);
        b.setValue(QStringLiteral("skin"), QStringLiteral("standaard"));
        b.setValue(QStringLiteral("alleenhier"), 1);
        b.setValue(QStringLiteral("global/syncId"), QStringLiteral("pc-b"));
    }
    bool portable = BackupCrypt::selfTest() && makePortable(d, target, password);
    QFile sealed(target);
    portable = portable && sealed.open(QIODevice::ReadOnly);
    const QByteArray content = sealed.readAll();
    sealed.close();
    portable = portable && !content.contains("geheim123") && !content.contains("appletv");
    const bool refused = stagePortable(e, target, QStringLiteral("zomer in 2027")) == Result::WrongPassword && !staged(e)
                         && stagePortable(e, d + QStringLiteral("/settings.ini"), password) == Result::NotABackup;
    const bool applied = stagePortable(e, target, password) == Result::Ok && staged(e) && applyStaged(e) && !staged(e);
    QSettings b(e + QStringLiteral("/settings.ini"), QSettings::IniFormat);
    const bool same = b.value(QStringLiteral("skin")) == QLatin1String("appletv") && b.contains(QStringLiteral("iptv/sources_dpapi")) && !b.contains(QStringLiteral("iptv/sources"))
                      && SecureStore::value(b, QStringLiteral("iptv/sources")).toList() == sources && SecureStore::readFile(e + QStringLiteral("/vod-seen.json")) == "{\"a\":1}";
    const bool own = b.value(QStringLiteral("global/syncId")) == QLatin1String("pc-b") && !b.contains(QStringLiteral("components/ffmpeg")) && !b.contains(QStringLiteral("alleenhier"))
                     && !QFile::exists(e + QStringLiteral("/settings.ini.nieuw"));
    qInfo() << "Auto backup self-test" << ok << "with password" << portable << refused << applied << same << own;
    return ok && portable && refused && applied && same && own;
}
