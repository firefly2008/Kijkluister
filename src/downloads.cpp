// SPDX-License-Identifier: GPL-2.0-or-later
#include "downloads.h"

#include <QDebug>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QUrl>

#include "securestore.h"
#include "streamoptions.h"
#include "vod.h"

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
constexpr qint64 kBuffer = 8 * 1024 * 1024;
constexpr qint64 kScan = 8 * 1024 * 1024;
constexpr qint64 kKeepFree = 1024LL * 1024 * 1024;   // een volle schijf laat Windows en opnames vastlopen
constexpr int kMaxTries = 6;
const QString kPart = QStringLiteral(".part");
}

// ---------------------------------------------------------------- ophalen

DownloadWorker::DownloadWorker()
    : m_network(this)
    , m_file(this)
{
}

void DownloadWorker::keepAwake(bool on)
{
#ifdef Q_OS_WIN
    // Geldt per thread, dus los van het opnemen
    SetThreadExecutionState(on ? (ES_CONTINUOUS | ES_SYSTEM_REQUIRED) : ES_CONTINUOUS);
#else
    Q_UNUSED(on)
#endif
}

void DownloadWorker::start(int run, const QString &url, const QString &part)
{
    stop();
    m_run = run;
    m_total = 0;
    m_headDone = false;
    m_file.setFileName(part);
    if (!QDir().mkpath(QFileInfo(part).absolutePath()) || !m_file.open(QIODevice::ReadWrite)) {
        fail(Disk);
        return;
    }
    m_file.seek(m_file.size());
    QNetworkRequest request{QUrl(url)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    request.setRawHeader("User-Agent", StreamOptions::defaultUserAgent());
    request.setRawHeader("Accept-Encoding", "identity");
    request.setTransferTimeout(60000);
    if (m_file.size() > 0) {
        request.setRawHeader("Range", "bytes=" + QByteArray::number(m_file.size()) + "-");
    }
    m_reply = m_network.get(request);
    m_reply->setReadBufferSize(kBuffer);
    m_shown.start();
    keepAwake(true);
    connect(m_reply, &QNetworkReply::readyRead, this, &DownloadWorker::readSome);
    connect(m_reply, &QNetworkReply::finished, this, &DownloadWorker::onFinished);
}

void DownloadWorker::stop()
{
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
        keepAwake(false);
    }
    m_file.close();
}

void DownloadWorker::fail(Error error)
{
    const int run = m_run;
    stop();
    Q_EMIT failed(run, error);
}

// Aan het begin kijken wat er binnenkomt: het vervolg, het hele bestand opnieuw, of helemaal geen video
void DownloadWorker::onHead()
{
    m_headDone = true;
    const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 200 && m_file.size() > 0) {
        m_file.resize(0);   // deze aanbieder kan niet hervatten
        m_file.seek(0);
    }
    const qint64 length = m_reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
    m_total = length > 0 ? m_file.size() + length : 0;
    const QStorageInfo disk(QFileInfo(m_file.fileName()).absolutePath());
    if (disk.isValid() && disk.bytesAvailable() - qMax<qint64>(0, length) < kKeepFree) {
        fail(NoSpace);
        return;
    }
    if (m_file.size() == 0) {
        const QByteArray start = m_reply->peek(1024).trimmed();
        // Een webpagina, foutmelding of afspeellijst (doorlopende stream) in plaats van een videobestand
        if (start.startsWith("#EXTM3U") || start.startsWith('<') || start.startsWith('{')) {
            fail(NotAFile);
        }
    }
}

void DownloadWorker::readSome()
{
    const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status != 200 && status != 206) {
        return;   // foutpagina niet bewaren
    }
    if (!m_headDone) {
        onHead();
        if (!m_reply) {
            return;
        }
    }
    const bool first = m_file.size() < kScan;
    while (m_reply->bytesAvailable() > 0) {
        const QByteArray data = m_reply->read(1024 * 1024);
        if (m_file.write(data) != data.size()) {
            fail(Disk);
            return;
        }
    }
    if (m_shown.elapsed() > 500) {
        m_shown.restart();
        if (first) {
            const qint64 at = m_file.pos();
            m_file.seek(0);
            const bool locked = isProtected(m_file.read(kScan));
            m_file.seek(at);
            if (locked) {
                fail(Protected);
                return;
            }
        } else if (QStorageInfo(QFileInfo(m_file.fileName()).absolutePath()).bytesAvailable() < kKeepFree / 2) {
            fail(NoSpace);
            return;
        }
        Q_EMIT progress(m_run, m_file.size(), m_total);
    }
}

void DownloadWorker::onFinished()
{
    const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError error = m_reply->error();
    if (status == 416 && m_file.size() > 0) {
        // Niets meer te halen: klaar als de lengte klopt, anders opnieuw beginnen
        const QByteArray range = m_reply->rawHeader("Content-Range");
        if (range.mid(range.lastIndexOf('/') + 1).toLongLong() != m_file.size()) {
            m_file.resize(0);
            fail(Network);
            return;
        }
        m_total = m_file.size();
    } else {
        if (status >= 400) {
            fail(status == 404 || status == 410 ? NotAFile : Refused);
            return;
        }
        readSome();
        if (!m_reply) {
            return;
        }
        if (error != QNetworkReply::NoError || m_file.size() == 0 || (m_total > 0 && m_file.size() < m_total)) {
            qWarning() << "Downloads: interrupted" << status << error;
            fail(Network);
            return;
        }
    }
    // Bij mp4 kan de inhoudsopgave (met het kenmerk van een beveiliging) ook aan het eind staan
    m_file.seek(0);
    bool locked = isProtected(m_file.read(kScan));
    if (!locked && m_file.size() > kScan) {
        m_file.seek(m_file.size() - kScan);
        locked = isProtected(m_file.read(kScan));
    }
    if (locked) {
        fail(Protected);
        return;
    }
    const qint64 size = m_file.size();
    const int run = m_run;
    stop();
    Q_EMIT finished(run, size);
}

// Versleutelde mp4 (Common Encryption): het spoor heet dan encv/enca en noemt het schema (schm) met cenc, cbcs, cens of cbc1
bool DownloadWorker::isProtected(const QByteArray &data)
{
    if (data.mid(4, 4) != "ftyp" && !data.contains("moov")) {
        return false;
    }
    if (!data.contains("encv") && !data.contains("enca")) {
        return false;
    }
    for (qsizetype at = data.indexOf("schm"); at >= 0; at = data.indexOf("schm", at + 4)) {
        const QByteArray scheme = data.mid(at + 8, 4);   // na versie en vlaggen
        if (scheme == "cenc" || scheme == "cbcs" || scheme == "cens" || scheme == "cbc1") {
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------- lijst

Downloads::Downloads(const QString &dataDir, Vod *vod, QObject *parent)
    : QAbstractListModel(parent)
    , m_dataDir(dataDir)
    , m_vod(vod)
    , m_worker(new DownloadWorker)
{
    const QJsonArray list = QJsonDocument::fromJson(SecureStore::readFile(m_dataDir + QStringLiteral("/downloads.json"))).array();
    for (const QJsonValue &v : list) {
        const QJsonObject o = v.toObject();
        Job job;
        job.item = o.value(QStringLiteral("item")).toObject().toVariantMap();
        job.episode = o.value(QStringLiteral("episode")).toObject().toVariantMap();
        job.key = keyOf(job.item, job.episode);
        job.path = o.value(QStringLiteral("path")).toString();
        job.state = o.value(QStringLiteral("state")).toString();
        job.error = o.value(QStringLiteral("error")).toString();
        job.size = qint64(o.value(QStringLiteral("size")).toDouble());
        job.total = qint64(o.value(QStringLiteral("total")).toDouble());
        if (job.state == QLatin1String("active")) {
            job.state = QStringLiteral("waiting");
        }
        if (!job.path.isEmpty()) {
            m_jobs.append(job);
        }
    }
    rebuild();

    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(m_worker, &DownloadWorker::progress, this, [this](int run, qint64 done, qint64 total) {
        if (run != m_run || m_active < 0) {
            return;
        }
        Job &job = m_jobs[m_active];
        job.size = done;
        job.total = total;
        job.tries = 0;
        touch(m_active);
    });
    connect(m_worker, &DownloadWorker::finished, this, [this](int run, qint64 size) {
        if (run != m_run || m_active < 0) {
            return;
        }
        const int n = std::exchange(m_active, -1);
        Job &job = m_jobs[n];
        job.size = job.total = size;
        const bool ok = QFile::rename(job.path + kPart, job.path);
        job.state = ok ? QStringLiteral("done") : QStringLiteral("failed");
        job.error = ok ? QString() : errorText(DownloadWorker::Disk);
        qInfo() << "Downloads: ready" << ok << size;
        save();
        touch(n);
        Q_EMIT changed();
        if (ok) {
            Q_EMIT done(labelOf(job));
        } else {
            Q_EMIT failed(labelOf(job), job.error);
        }
        next();
    });
    connect(m_worker, &DownloadWorker::failed, this, [this](int run, int error) {
        if (run != m_run || m_active < 0) {
            return;
        }
        const int n = std::exchange(m_active, -1);
        Job &job = m_jobs[n];
        qWarning() << "Downloads: failed" << DownloadWorker::Error(error) << "try" << job.tries;
        // Verbinding weg, of de aanbieder ziet nog een andere kijker: later vanzelf verder
        if ((error == DownloadWorker::Network || error == DownloadWorker::Refused) && ++job.tries < kMaxTries) {
            job.state = QStringLiteral("waiting");
            m_retry.start(10000 * job.tries);
        } else {
            job.state = QStringLiteral("failed");
            job.error = errorText(error);
            if (error == DownloadWorker::Protected || error == DownloadWorker::NotAFile) {
                QFile::remove(job.path + kPart);
                job.size = job.total = 0;
            }
            Q_EMIT failed(labelOf(job), job.error);
        }
        save();
        touch(n);
        Q_EMIT changed();
        next();
    });
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &Downloads::next);
    m_thread.start();
    // Niet meteen bij het opstarten: eerst mag het scherm er staan
    if (openCount() > 0) {
        m_retry.start(10000);
    }
}

Downloads::~Downloads()
{
    QMetaObject::invokeMethod(m_worker, [this] { m_worker->stop(); }, Qt::BlockingQueuedConnection);
    m_thread.quit();
    m_thread.wait();
    save();
}

QString Downloads::errorText(int error)
{
    switch (error) {
    case DownloadWorker::Refused:
        return tr("Je aanbieder weigert de download.");
    case DownloadWorker::NotAFile:
        return tr("Je aanbieder biedt deze titel niet als bestand aan.");
    case DownloadWorker::Protected:
        return tr("Deze titel is beveiligd en kan niet worden gedownload.");
    case DownloadWorker::NoSpace:
        return tr("Te weinig ruimte op de schijf.");
    case DownloadWorker::Disk:
        return tr("Schrijven naar de map lukt niet.");
    default:
        return tr("De verbinding viel steeds weg.");
    }
}

QString Downloads::keyOf(const QVariantMap &item, const QVariantMap &episode)
{
    const QString key = item.value(QStringLiteral("key")).toString(), id = episode.value(QStringLiteral("id")).toString();
    return id.isEmpty() ? key : key + QLatin1Char('/') + id;
}

// Naam van de aanbieder als bestandsnaam: geen paden, geen tekens of namen die Windows niet toestaat
QString Downloads::safeName(const QString &name)
{
    static const QRegularExpression bad(QStringLiteral("[<>:\"/\\\\|?*\\x{0000}-\\x{001f}]+"));
    static const QRegularExpression reserved(QStringLiteral("^(con|prn|aux|nul|com\\d|lpt\\d)(\\..*)?$"), QRegularExpression::CaseInsensitiveOption);
    QString out = QString(name).replace(bad, QStringLiteral(" ")).simplified().left(100).trimmed();
    while (out.endsWith(QLatin1Char('.')) || out.endsWith(QLatin1Char(' '))) {
        out.chop(1);
    }
    while (out.startsWith(QLatin1Char('.')) || out.startsWith(QLatin1Char(' '))) {
        out.remove(0, 1);
    }
    return out.isEmpty() ? QStringLiteral("video") : reserved.match(out).hasMatch() ? QLatin1Char('_') + out : out;
}

QString Downloads::fileFor(const QVariantMap &item, const QVariantMap &episode)
{
    static const QRegularExpression simple(QStringLiteral("^[a-z0-9]{1,5}$"));
    const QString title = safeName(item.value(QStringLiteral("title")).toString());
    const bool show = !episode.isEmpty();
    QString ext = (show ? episode : item).value(QStringLiteral("ext")).toString().toLower();
    if (!simple.match(ext).hasMatch()) {
        ext = QStringLiteral("mp4");
    }
    if (show) {
        const QString code = safeName(episode.value(QStringLiteral("code")).toString());
        const QString name = episode.value(QStringLiteral("title")).toString();
        return title + QLatin1Char('/') + safeName(title + QLatin1Char(' ') + code) + (name.isEmpty() ? QString() : QLatin1Char(' ') + safeName(name).left(60)) + QLatin1Char('.') + ext;
    }
    const int year = item.value(QStringLiteral("year")).toInt();
    return title + (year > 0 ? QStringLiteral(" (%1)").arg(year) : QString()) + QLatin1Char('.') + ext;
}

QString Downloads::labelOf(const Job &job)
{
    const QString code = job.episode.value(QStringLiteral("code")).toString(), title = job.item.value(QStringLiteral("title")).toString();
    return code.isEmpty() ? title : title + QStringLiteral("  ") + code;
}

int Downloads::find(const QString &key) const
{
    for (int n = 0; n < m_jobs.size(); ++n) {
        if (m_jobs.at(n).key == key) {
            return n;
        }
    }
    return -1;
}

int Downloads::openCount() const
{
    return int(std::count_if(m_jobs.begin(), m_jobs.end(), [](const Job &j) { return j.state == QLatin1String("waiting") || j.state == QLatin1String("active"); }));
}

QString Downloads::folder() const
{
    const QString own = QSettings().value(QStringLiteral("downloads/folder")).toString();
    if (!own.isEmpty()) {
        return own;
    }
    const QString videos = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    const QString base = videos.isEmpty() ? QDir::homePath() : videos;
    // Bestaat de map van vóór de nieuwe naam (4.35) al, dan blijft die in gebruik
    const QString old = base + QStringLiteral("/Kijkluister downloads");
    return QDir::toNativeSeparators(QDir(old).exists() ? old : base + QStringLiteral("/Mirasono downloads"));
}

void Downloads::setFolder(const QString &folder)
{
    if (!folder.trimmed().isEmpty() && folder != this->folder()) {
        QSettings().setValue(QStringLiteral("downloads/folder"), QDir::toNativeSeparators(folder.trimmed()));
        Q_EMIT folderChanged();
    }
}

QString Downloads::toPath(const QUrl &url) const
{
    return QDir::toNativeSeparators(url.toLocalFile());
}

void Downloads::openFolder()
{
    QDir().mkpath(folder());
    QDesktopServices::openUrl(QUrl::fromLocalFile(folder()));
}

bool Downloads::add(const QVariantMap &item, const QVariantMap &episode)
{
    const QString key = keyOf(item, episode);
    if (item.value(QStringLiteral("key")).toString().isEmpty() || (item.value(QStringLiteral("kind")) == QLatin1String("show") && episode.isEmpty())) {
        return false;
    }
    if (const int n = find(key); n >= 0) {
        if (const QString state = toMap(m_jobs.at(n)).value(QStringLiteral("state")).toString(); state != QLatin1String("failed") && state != QLatin1String("missing")) {
            return false;
        }
        m_jobs[n].state = QStringLiteral("waiting");
        m_jobs[n].error.clear();
        m_jobs[n].tries = 0;
    } else {
        Job job;
        job.key = key;
        for (const char *name : {"key", "kind", "account", "id", "title", "poster", "category", "ext", "year", "adult"}) {
            if (const QVariant v = item.value(QLatin1String(name)); v.isValid()) {
                job.item.insert(QLatin1String(name), v);
            }
        }
        for (const char *name : {"id", "season", "episode", "code", "title", "ext"}) {
            if (const QVariant v = episode.value(QLatin1String(name)); v.isValid()) {
                job.episode.insert(QLatin1String(name), v);
            }
        }
        const QFileInfo wanted(folder() + QLatin1Char('/') + fileFor(job.item, job.episode));
        // Een bestand dat er al staat nooit overschrijven
        const auto taken = [this](const QString &path) {
            return QFile::exists(path) || QFile::exists(path + kPart) || std::any_of(m_jobs.begin(), m_jobs.end(), [&path](const Job &j) { return j.path == path; });
        };
        job.path = wanted.filePath();
        for (int n = 2; taken(job.path); ++n) {
            job.path = wanted.path() + QLatin1Char('/') + wanted.completeBaseName() + QStringLiteral(" (%1).").arg(n) + wanted.suffix();
        }
        job.state = QStringLiteral("waiting");
        m_jobs.append(job);
    }
    save();
    rebuild();
    next();
    return true;
}

void Downloads::next()
{
    if (m_active >= 0 || m_hold || m_retry.isActive()) {
        return;
    }
    for (int n = 0; n < m_jobs.size(); ++n) {
        Job &job = m_jobs[n];
        if (job.state != QLatin1String("waiting")) {
            continue;
        }
        const QString url = m_vod->streamUrl(job.item, job.episode);
        if (url.isEmpty()) {
            job.state = QStringLiteral("failed");
            job.error = tr("Het abonnement van deze titel staat niet meer in Mirasono.");
            save();
            touch(n);
            continue;
        }
        job.state = QStringLiteral("active");
        m_active = n;
        const int run = ++m_run;
        qInfo() << "Downloads: start" << job.item.value(QStringLiteral("kind")).toString() << job.episode.value(QStringLiteral("code")).toString();
        QMetaObject::invokeMethod(m_worker, [this, run, url, part = job.path + kPart] { m_worker->start(run, url, part); }, Qt::QueuedConnection);
        touch(n);
        break;
    }
    Q_EMIT changed();
}

void Downloads::stopActive()
{
    if (m_active < 0) {
        return;
    }
    m_jobs[m_active].state = QStringLiteral("waiting");
    const int n = std::exchange(m_active, -1);
    ++m_run;
    // Wachten tot het bestand dicht is: daarna mag het weg
    QMetaObject::invokeMethod(m_worker, [this] { m_worker->stop(); }, Qt::BlockingQueuedConnection);
    touch(n);
}

void Downloads::setHold(bool hold)
{
    if (hold == m_hold) {
        return;
    }
    m_hold = hold;
    if (hold) {
        stopActive();
        save();
    }
    for (int n = 0; n < m_jobs.size(); ++n) {
        touch(n);
    }
    Q_EMIT changed();
    if (!hold) {
        next();
    }
}

void Downloads::setHideAdult(bool hide)
{
    if (hide != m_hideAdult) {
        m_hideAdult = hide;
        rebuild();
    }
}

void Downloads::retry(int row)
{
    if (row < 0 || row >= m_visible.size()) {
        return;
    }
    Job &job = m_jobs[m_visible.at(row)];
    if (job.state != QLatin1String("active")) {
        job.state = QStringLiteral("waiting");
        job.error.clear();
        job.tries = 0;
        m_retry.stop();
        save();
        touch(m_visible.at(row));
        next();
    }
}

void Downloads::remove(int row)
{
    if (row < 0 || row >= m_visible.size()) {
        return;
    }
    const int n = m_visible.at(row);
    if (n == m_active) {
        stopActive();
    } else if (m_active > n) {
        --m_active;
    }
    const Job job = m_jobs.takeAt(n);
    QFile::remove(job.path + kPart);
    QFile::remove(job.path);
    if (!job.episode.isEmpty()) {
        QDir().rmdir(QFileInfo(job.path).path());   // map van de serie, alleen als die leeg is
    }
    save();
    rebuild();
    next();
}

QVariantMap Downloads::toMap(const Job &job) const
{
    const QString state = job.state == QLatin1String("done") && !QFile::exists(job.path) ? QStringLiteral("missing") : job.state;
    const QLocale locale;
    QString detail;
    if (state == QLatin1String("done")) {
        detail = tr("Klaar") + QStringLiteral("  ·  ") + locale.formattedDataSize(job.size, 1, QLocale::DataSizeTraditionalFormat);
    } else if (state == QLatin1String("missing")) {
        detail = tr("Het bestand staat niet meer in de map");
    } else if (state == QLatin1String("failed")) {
        detail = job.error;
    } else {
        const QString size = job.total > 0 ? tr("%1 van %2").arg(locale.formattedDataSize(job.size, 1, QLocale::DataSizeTraditionalFormat), locale.formattedDataSize(job.total, 1, QLocale::DataSizeTraditionalFormat)) : job.size > 0 ? locale.formattedDataSize(job.size, 1, QLocale::DataSizeTraditionalFormat) : QString();
        detail = state == QLatin1String("active") ? tr("Bezig") : m_hold ? tr("Wacht tot het kijken, opnemen of testen van zenders klaar is") : tr("Wacht");
        if (!size.isEmpty()) {
            detail += QStringLiteral("  ·  ") + size;
        }
    }
    return {{QStringLiteral("key"), job.key}, {QStringLiteral("item"), job.item}, {QStringLiteral("episode"), job.episode}, {QStringLiteral("label"), labelOf(job)},
            {QStringLiteral("state"), state}, {QStringLiteral("detail"), detail},
            {QStringLiteral("fraction"), state == QLatin1String("done") ? 1.0 : job.total > 0 ? double(job.size) / double(job.total) : 0.0}};
}

QVariantMap Downloads::jobAt(int row) const
{
    return row >= 0 && row < m_visible.size() ? toMap(m_jobs.at(m_visible.at(row))) : QVariantMap();
}

QString Downloads::stateOf(const QVariantMap &item, const QVariantMap &episode) const
{
    const int n = find(keyOf(item, episode));
    return n < 0 ? QString() : toMap(m_jobs.at(n)).value(QStringLiteral("state")).toString();
}

QString Downloads::localPath(const QVariantMap &item, const QVariantMap &episode) const
{
    const int n = find(keyOf(item, episode));
    return n >= 0 && m_jobs.at(n).state == QLatin1String("done") && QFile::exists(m_jobs.at(n).path) ? QDir::toNativeSeparators(m_jobs.at(n).path) : QString();
}

QString Downloads::localUrl(const QVariantMap &item, const QVariantMap &episode) const
{
    const QString path = localPath(item, episode);
    return path.isEmpty() ? QString() : QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded);
}

int Downloads::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_visible.size());
}

QHash<int, QByteArray> Downloads::roleNames() const
{
    return {{JobRole, "modelData"}};
}

QVariant Downloads::data(const QModelIndex &index, int role) const
{
    return index.isValid() && role == JobRole ? jobAt(index.row()) : QVariant();
}

void Downloads::rebuild()
{
    beginResetModel();
    m_visible.clear();
    for (int n = 0; n < m_jobs.size(); ++n) {
        if (!m_hideAdult || !m_jobs.at(n).item.value(QStringLiteral("adult")).toBool()) {
            m_visible.append(n);
        }
    }
    endResetModel();
    Q_EMIT changed();
}

void Downloads::touch(int job)
{
    if (const qsizetype row = m_visible.indexOf(job); row >= 0) {
        Q_EMIT dataChanged(index(int(row)), index(int(row)));
    }
}

void Downloads::save() const
{
    QJsonArray list;
    for (const Job &job : m_jobs) {
        list.append(QJsonObject{{QStringLiteral("item"), QJsonObject::fromVariantMap(job.item)}, {QStringLiteral("episode"), QJsonObject::fromVariantMap(job.episode)},
                                {QStringLiteral("path"), job.path}, {QStringLiteral("state"), job.state}, {QStringLiteral("error"), job.error},
                                {QStringLiteral("size"), double(job.size)}, {QStringLiteral("total"), double(job.total)}});
    }
    SecureStore::writeFile(m_dataDir + QStringLiteral("/downloads.json"), QJsonDocument(list).toJson(QJsonDocument::Compact));
}

bool Downloads::selfTest()
{
    const auto film = [](const char *title, const char *ext) {
        return fileFor({{QStringLiteral("title"), QString::fromUtf8(title)}, {QStringLiteral("year"), 2021}, {QStringLiteral("ext"), QString::fromLatin1(ext)}}, {});
    };
    const bool names = film("NL: Wie/Wat? ..", "mkv") == QLatin1String("NL Wie Wat (2021).mkv") && film("..\\..\\Windows", "../x") == QLatin1String("Windows (2021).mp4")
                       && safeName(QStringLiteral("CON")) == QLatin1String("_CON") && safeName(QStringLiteral("///")) == QLatin1String("video")
                       && fileFor({{QStringLiteral("title"), QStringLiteral("Serie")}}, {{QStringLiteral("code"), QStringLiteral("S01E02")}, {QStringLiteral("title"), QStringLiteral("Deel 2")}, {QStringLiteral("ext"), QStringLiteral("mkv")}})
                              == QLatin1String("Serie/Serie S01E02 Deel 2.mkv");
    const QByteArray plain = QByteArray::fromHex("00000018") + "ftypisom" + "moov" + "avc1";
    const bool locked = DownloadWorker::isProtected(plain + "encv" + "sinf" + "schm" + QByteArray(4, '\0') + "cenc") && !DownloadWorker::isProtected(plain)
                        && !DownloadWorker::isProtected("willekeurige tekst met encv en schm" + QByteArray(4, '\0') + "cenc");
    qInfo() << "Downloads parse" << names << locked;
    return names && locked;
}
