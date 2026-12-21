// SPDX-License-Identifier: GPL-2.0-or-later
#include "updater.h"

#include <QCryptographicHash>
#include "paths.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>
#include <QVersionNumber>

#include <algorithm>

#ifndef KIJKLUISTER_VERSION
#define KIJKLUISTER_VERSION "0.0.0"
#endif

namespace {
const QString taskName = QStringLiteral("Kijkluister bijwerken");
const QString defaultRepo = QStringLiteral("firefly2008/kijkluister-releases");
// Na terugzetten naar een oudere versie: update/repo wijst naar een adres dat niet bestaat
// (onder dezelfde, eigen repo). Oudere versies kennen "hold" niet, maar vinden zo geen nieuwe
// versie en werken zichzelf dus niet meteen weer bij. Deze versie herkent het en gebruikt de echte repo.
const QString holdRepo = QStringLiteral("firefly2008/kijkluister-releases/hold");
QString dataFile(const QString &name)
{
    return appDataDir() + QLatin1Char('/') + name;
}
}

Updater::Updater(QObject *parent)
    : QObject(parent)
{
    // Geplande taak aanwezig (installer 4.0 of nieuwer)? Dan kan bijwerken stil
    QProcess query;
    query.start(QStringLiteral("schtasks.exe"), {QStringLiteral("/Query"), QStringLiteral("/TN"), taskName});
    m_silent = query.waitForFinished(5000) && query.exitStatus() == QProcess::NormalExit && query.exitCode() == 0;
    qInfo() << "Update: silent task" << (m_silent ? "present" : "missing");
    m_statusTimer = new QTimer(this);
    m_statusTimer->setInterval(5000);
    connect(m_statusTimer, &QTimer::timeout, this, &Updater::readTaskStatus);
}

void Updater::startAutomatic()
{
    m_checkTimer = new QTimer(this);
    m_checkTimer->setInterval(6 * 60 * 60 * 1000);
    connect(m_checkTimer, &QTimer::timeout, this, [this] { check(false); });
    m_checkTimer->start();
    QTimer::singleShot(60 * 1000, this, [this] { check(false); });
    // Was er al een download klaar (bv. Kijkluister was even dicht)? Dan die oppakken
    readTaskStatus();
}

void Updater::setPhase(const QString &phase)
{
    if (phase != m_phase) {
        m_phase = phase;
        qInfo() << "Update phase" << phase;
        Q_EMIT changed();
    }
}

void Updater::startSilentDownload()
{
    if (!m_phase.isEmpty()) {
        return;
    }
    QFile::remove(dataFile(QStringLiteral("update-now")));
    QFile::remove(dataFile(QStringLiteral("update-status.txt")));
    if (!QProcess::startDetached(QStringLiteral("schtasks.exe"), {QStringLiteral("/Run"), QStringLiteral("/TN"), taskName})) {
        qInfo() << "Update: could not start task";
        return;
    }
    setPhase(QStringLiteral("downloading"));
    m_statusTimer->start();
}

// Wat de geplande taak meldt (update-status.txt): downloading/ready/installing/current/error
void Updater::readTaskStatus()
{
    QFile file(dataFile(QStringLiteral("update-status.txt")));
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QString text = QString::fromUtf8(file.readAll()).trimmed();
    const QString word = text.section(QLatin1Char(' '), 0, 0).remove(QChar(0xFEFF));
    const QString version = text.section(QLatin1Char(' '), 1, 1);
    if (!version.isEmpty() && word != QLatin1String("error")) {
        m_latest = version;
    }
    if (word == QLatin1String("downloading")) {
        setPhase(QStringLiteral("downloading"));
        m_statusTimer->start();
    } else if (word == QLatin1String("ready") && compare(version, current()) > 0) {
        setPhase(QStringLiteral("ready"));
        m_statusTimer->start();
    } else if (word == QLatin1String("error")) {
        qInfo().noquote() << "Update task:" << text;
        m_statusTimer->stop();
        setPhase(QString());
    } else if (word == QLatin1String("current") || word == QLatin1String("installed") || word == QLatin1String("ready")) {
        m_statusTimer->stop();
        setPhase(QString());
    }
}

void Updater::installNow()
{
    if (m_phase != QLatin1String("ready")) {
        return;
    }
    QFile flag(dataFile(QStringLiteral("update-now")));
    if (flag.open(QIODevice::WriteOnly)) {
        flag.write(m_latest.toUtf8());
        flag.close();
    }
    setPhase(QStringLiteral("installing"));
    setStatus(tr("Kijkluister %1 wordt geïnstalleerd en start zo opnieuw…").arg(m_latest), true);
    qInfo() << "Update: install now" << m_latest;
    QTimer::singleShot(2500, qApp, &QCoreApplication::quit);
}

QString Updater::releaseNotesJson() const
{
    QFile file(QStringLiteral(":/releasenotes.json"));
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "releasenotes.json niet gevonden in de bronnen";
        return QStringLiteral("[]");
    }
    return QString::fromUtf8(file.readAll());
}

QString Updater::current() const
{
    return QStringLiteral(KIJKLUISTER_VERSION);
}

QString Updater::repo() const
{
    const QString r = m_settings.value(QStringLiteral("update/repo"), defaultRepo).toString();
    return r == holdRepo ? defaultRepo : r;
}

QString Updater::held() const
{
    return m_settings.value(QStringLiteral("update/hold")).toString();
}

int Updater::compare(const QString &a, const QString &b)
{
    return QVersionNumber::compare(QVersionNumber::fromString(a), QVersionNumber::fromString(b));
}

bool Updater::updateAvailable() const
{
    return !m_latest.isEmpty() && m_asset.isValid() && compare(m_latest, current()) > 0;
}

bool Updater::shouldOffer() const
{
    if (!held().isEmpty() && compare(m_latest, held()) <= 0) {
        return false;   // teruggezet: deze versie niet opnieuw aanbieden
    }
    return updateAvailable() && m_settings.value(QStringLiteral("update/dismissed")).toString() != m_latest;
}

void Updater::dismiss()
{
    m_settings.setValue(QStringLiteral("update/dismissed"), m_latest);
}

void Updater::setStatus(const QString &status, bool busy)
{
    m_status = status;
    m_busy = busy;
    Q_EMIT changed();
}

void Updater::check(bool manual)
{
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (m_busy) {
        return;
    }
    if (manual && !held().isEmpty()) {
        // Zelf zoeken naar een nieuwe versie = terugzetten is voorbij, gewoon weer bijwerken
        qInfo() << "Update: hold cleared" << held();
        m_settings.remove(QStringLiteral("update/hold"));
        if (m_settings.value(QStringLiteral("update/repo")).toString() == holdRepo) {
            m_settings.remove(QStringLiteral("update/repo"));
        }
    }
    setStatus(tr("Zoeken naar een nieuwe versie…"), true);
    QNetworkRequest request(QUrl(QStringLiteral("https://api.github.com/repos/%1/releases/latest").arg(repo())));
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Kijkluister/") + current());
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, manual, now] {
        reply->deleteLater();
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonObject o = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError || o.isEmpty()) {
            qInfo() << "Update check failed" << http << reply->errorString();
            setStatus(http == 404 ? tr("Nog geen versie gevonden op de downloadplek (github.com/firefly2008/kijkluister-releases).")
                                  : tr("Zoeken naar een nieuwe versie lukte niet. Is er internet?"), false);
            Q_EMIT checked(manual);
            return;
        }
        m_settings.setValue(QStringLiteral("update/lastCheck"), now);
        m_latest = o.value(QStringLiteral("tag_name")).toString();
        if (m_latest.startsWith(QLatin1Char('v'))) {
            m_latest.remove(0, 1);
        }
        m_notes = o.value(QStringLiteral("body")).toString().left(600);
        m_asset = QUrl();
        m_digest.clear();
        for (const QJsonValue &v : o.value(QStringLiteral("assets")).toArray()) {
            const QString name = v.toObject().value(QStringLiteral("name")).toString();
            if (name.endsWith(QLatin1String("-x64-setup.exe"), Qt::CaseInsensitive)) {
                m_asset = QUrl(v.toObject().value(QStringLiteral("browser_download_url")).toString());
                m_digest = v.toObject().value(QStringLiteral("digest")).toString();
            }
        }
        m_settings.setValue(QStringLiteral("update/latest"), m_latest);
        m_settings.setValue(QStringLiteral("update/asset"), m_asset);
        m_settings.setValue(QStringLiteral("update/digest"), m_digest);
        m_settings.setValue(QStringLiteral("update/notes"), m_notes);
        qInfo() << "Update check: current" << current() << "latest" << m_latest;
        setStatus(updateAvailable() ? tr("Kijkluister %1 is er.").arg(m_latest)
                                    : tr("Je hebt de nieuwste versie (%1).").arg(current()), false);
        const bool onHold = !held().isEmpty() && compare(m_latest, held()) <= 0;
        if (onHold) {
            qInfo() << "Update: on hold after going back, held" << held();
        } else if (!held().isEmpty()) {
            // Er is een versie ná de teruggezette: weer gewoon bijwerken
            m_settings.remove(QStringLiteral("update/hold"));
            m_settings.remove(QStringLiteral("update/repo"));
        }
        if (updateAvailable() && m_silent && !onHold) {
            startSilentDownload();   // geen vraag: op de achtergrond ophalen en installeren
        }
        Q_EMIT checked(manual);
    });
}

void Updater::install()
{
    if (!updateAvailable() || m_busy) {
        return;
    }
    download(m_latest, m_asset, m_digest);
}

void Updater::loadOlderVersions()
{
    QNetworkRequest request(QUrl(QStringLiteral("https://api.github.com/repos/%1/releases?per_page=30").arg(repo())));
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Kijkluister/") + current());
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const QJsonArray releases = QJsonDocument::fromJson(reply->readAll()).array();
        m_older.clear();
        m_olderAssets.clear();
        if (reply->error() == QNetworkReply::NoError) {
            for (const QJsonValue &rv : releases) {
                const QJsonObject r = rv.toObject();
                if (r.value(QStringLiteral("draft")).toBool() || r.value(QStringLiteral("prerelease")).toBool()) {
                    continue;
                }
                QString version = r.value(QStringLiteral("tag_name")).toString();
                if (version.startsWith(QLatin1Char('v'))) {
                    version.remove(0, 1);
                }
                // Proefversie ("dev"): alle versies tellen als eerder
                const bool devBuild = QVersionNumber::fromString(current()).isNull() || current() == QLatin1String("0.0.0");
                if (QVersionNumber::fromString(version).isNull() || (!devBuild && compare(version, current()) >= 0)) {
                    continue;
                }
                for (const QJsonValue &av : r.value(QStringLiteral("assets")).toArray()) {
                    const QJsonObject a = av.toObject();
                    const QString digest = a.value(QStringLiteral("digest")).toString();
                    if (a.value(QStringLiteral("name")).toString().endsWith(QLatin1String("-x64-setup.exe"), Qt::CaseInsensitive)
                        && digest.startsWith(QLatin1String("sha256:"))) {
                        m_olderAssets.insert(version, {QUrl(a.value(QStringLiteral("browser_download_url")).toString()), digest});
                        const QString date = QDateTime::fromString(r.value(QStringLiteral("published_at")).toString(), Qt::ISODate)
                                                 .toLocalTime().toString(QStringLiteral("d-M-yyyy"));
                        m_older.append(QVariantMap{{QStringLiteral("version"), version}, {QStringLiteral("date"), date}});
                        break;
                    }
                }
            }
            std::sort(m_older.begin(), m_older.end(), [](const QVariant &a, const QVariant &b) {
                return compare(a.toMap().value(QStringLiteral("version")).toString(), b.toMap().value(QStringLiteral("version")).toString()) > 0;
            });
            while (m_older.size() > 8) {
                m_older.removeLast();
            }
        }
        qInfo() << "Update: older versions" << m_older.size() << reply->errorString();
        Q_EMIT olderVersionsChanged(reply->error() == QNetworkReply::NoError);
    });
}

bool Updater::installVersion(const QString &version)
{
    if (m_busy || !m_olderAssets.contains(version)) {
        return false;
    }
    // Niet meteen weer bijwerken: de versie die je nu hebt geldt als "gezien"
    const QString hold = compare(m_latest, current()) > 0 ? m_latest : current();
    m_settings.setValue(QStringLiteral("update/hold"), hold);
    m_settings.setValue(QStringLiteral("update/repo"), holdRepo);
    m_settings.sync();
    qInfo() << "Update: going back to" << version << "hold" << hold;
    const auto asset = m_olderAssets.value(version);
    download(version, asset.first, asset.second);
    return true;
}

void Updater::download(const QString &version, const QUrl &asset, const QString &digestIn)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    const QString file = QDir(dir).filePath(QStringLiteral("Kijkluister-%1-x64-setup.exe").arg(version));
    m_progress = 0;
    m_digest = digestIn;
    setStatus(tr("Kijkluister %1 ophalen…").arg(version), true);
    QNetworkRequest request(asset);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply *reply = m_network.get(request);
    auto *out = new QFile(file, reply);
    if (!out->open(QIODevice::WriteOnly)) {
        reply->abort();
        setStatus(tr("Kon de nieuwe versie niet opslaan."), false);
        return;
    }
    connect(reply, &QNetworkReply::readyRead, this, [reply, out] { out->write(reply->readAll()); });
    connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 got, qint64 total) {
        m_progress = total > 0 ? double(got) / total : 0;
        Q_EMIT changed();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, out, file, version] {
        reply->deleteLater();
        // Terugzetten mislukt: dan ook niet blijven tegenhouden
        auto undoHold = [this, version] {
            if (compare(version, current()) < 0) {
                m_settings.remove(QStringLiteral("update/hold"));
                m_settings.remove(QStringLiteral("update/repo"));
            }
        };
        out->write(reply->readAll());
        out->close();
        if (reply->error() != QNetworkReply::NoError || out->size() < 1000000) {
            qInfo() << "Update download failed" << reply->errorString();
            QFile::remove(file);
            undoHold();
            setStatus(tr("Ophalen lukte niet. Probeer het later nog eens."), false);
            return;
        }
        // Controlegetal van GitHub verplicht: anders deze installer niet starten
        {
            QFile f(file);
            QCryptographicHash sha(QCryptographicHash::Sha256);
            const bool ok = m_digest.startsWith(QLatin1String("sha256:")) && f.open(QIODevice::ReadOnly) && sha.addData(&f)
                            && QString::fromLatin1(sha.result().toHex()) == m_digest.mid(7).toLower();
            f.close();
            if (!ok) {
                qWarning() << "Update: checksum missing or wrong";
                QFile::remove(file);
                undoHold();
                setStatus(tr("Ophalen lukte niet. Probeer het later nog eens."), false);
                return;
            }
        }
        qInfo() << "Update downloaded" << file;
        setStatus(tr("Bijwerken… Kijkluister start zo opnieuw."), true);
        // Installer stil laten lopen; /relaunch=1 start Kijkluister daarna weer (zie bigscreen-host.iss)
        if (QProcess::startDetached(file, {QStringLiteral("/SILENT"), QStringLiteral("/SUPPRESSMSGBOXES"),
                                           QStringLiteral("/NORESTART"), QStringLiteral("/relaunch=1")})) {
            QTimer::singleShot(800, qApp, &QCoreApplication::quit);
        } else {
            undoHold();
            setStatus(tr("De installer kon niet starten."), false);
        }
    });
}
