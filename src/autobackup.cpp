// SPDX-License-Identifier: GPL-2.0-or-later
#include "autobackup.h"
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

QJsonObject readBackup(const QString &path)
{
    const QJsonObject all = QJsonDocument::fromJson(qUncompress(SecureStore::readFile(path))).object();
    return all.value(QStringLiteral("app")) == QLatin1String("kijkluister") ? all.value(QStringLiteral("files")).toObject() : QJsonObject();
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
    QJsonObject files;
    const QStringList names = QDir(dataDir).entryList(QDir::Files);
    for (const QString &name : names) {
        if (!wanted(name)) {
            continue;
        }
        if (name.endsWith(QLatin1String(".ini"))) {
            QFile f(dataDir + QLatin1Char('/') + name);
            if (f.open(QIODevice::ReadOnly)) {
                files.insert(name, QString::fromLatin1(f.readAll().toBase64()));
            }
        } else if (const QByteArray data = SecureStore::readFile(dataDir + QLatin1Char('/') + name); !data.isEmpty()) {
            files.insert(name, QString::fromLatin1(data.toBase64()));
        }
    }
    if (!files.contains(QStringLiteral("settings.ini")) || !QDir().mkpath(folder(dataDir))) {
        qWarning() << "Auto backup: nothing to save or no folder";
        return {};
    }
    const QString name = QStringLiteral("kijkluister-%1.kbak").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH.mm")));
    const QJsonObject all{{QStringLiteral("app"), QStringLiteral("kijkluister")}, {QStringLiteral("files"), files}};
    const QString path = folder(dataDir) + QLatin1Char('/') + name;
    if (!SecureStore::writeFile(path, qCompress(QJsonDocument(all).toJson(QJsonDocument::Compact)))) {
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
    const QJsonObject files = readBackup(staged);
    QFile::remove(staged);       // hooguit één keer proberen: nooit in een lus terechtkomen
    if (!files.contains(QStringLiteral("settings.ini"))) {
        qWarning() << "Auto backup: staged file not usable";
        return false;
    }
    const QString settings = dataDir + QStringLiteral("/settings.ini");
    QFile::remove(settings + QStringLiteral(".voor-terugzetten"));
    QFile::copy(settings, settings + QStringLiteral(".voor-terugzetten"));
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
    qInfo() << "Auto backup self-test" << ok;
    return ok;
}
