// SPDX-License-Identifier: GPL-2.0-or-later
#include "parental.h"

#include "appmodel.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QRandomGenerator>
#include <QRegularExpression>

Parental::Parental(QObject *parent)
    : QObject(parent)
{
    m_relock.setSingleShot(true);
    connect(&m_relock, &QTimer::timeout, this, [this] {
        if (unlocked()) {
            // Net iets te vroeg, of de klok is verzet
            setUnlockedUntil(m_unlockedUntil);
            return;
        }
        qInfo() << "Parental: locked again";
        Q_EMIT changed();
    });
}

int Parental::openMinutes() const
{
    return qBound(1, sval(QStringLiteral("parental/openMinutes"), 60).toInt(), 24 * 60);
}

bool Parental::setOpenMinutes(int minutes, const QString &pin)
{
    if (minutes < 1 || minutes > 24 * 60 || !check(pin)) {
        return false;
    }
    sset(QStringLiteral("parental/openMinutes"), minutes);
    setUnlockedUntil(QDateTime::currentSecsSinceEpoch() + minutes * 60);
    qInfo() << "Parental: stays open for" << minutes << "min";
    Q_EMIT changed();
    return true;
}

void Parental::setUnlockedUntil(qint64 secs)
{
    m_unlockedUntil = secs;
    const qint64 left = secs - QDateTime::currentSecsSinceEpoch();
    if (left > 0) {
        m_relock.start(int(qMin<qint64>(left, 24 * 3600) * 1000 + 200));
    } else {
        m_relock.stop();
    }
}

QString Parental::hash(const QString &pin) const
{
    QString salt = sval(QStringLiteral("parental/salt")).toString();
    return QString::fromLatin1(QCryptographicHash::hash((salt + QLatin1Char(':') + pin).toUtf8(), QCryptographicHash::Sha256).toHex());
}

bool Parental::unlocked() const
{
    return QDateTime::currentSecsSinceEpoch() < m_unlockedUntil;
}

bool Parental::setPin(const QString &pin)
{
    static const QRegularExpression digits(QStringLiteral("^\\d{4}$"));
    if (!digits.match(pin).hasMatch()) {
        return false;
    }
    const bool first = !enabled();
    sset(QStringLiteral("parental/salt"), QString::number(QRandomGenerator::global()->generate64(), 36));
    sset(QStringLiteral("parental/pin"), hash(pin));
    if (first && !m_settings.contains(QStringLiteral("parental/locked_dpapi")) && !m_settings.contains(QStringLiteral("parental/locked"))) {
        sset(QStringLiteral("parental/locked"), QStringList{QStringLiteral("bigscreen:iptv"), QStringLiteral("bigscreen:movies"), QStringLiteral("bigscreen:shows")});
    }
    setUnlockedUntil(0);
    qInfo() << "Parental: pin set";
    Q_EMIT changed();
    return true;
}

int Parental::waitSeconds() const
{
    return int(qMax<qint64>(0, sval(QStringLiteral("parental/lockedUntil")).toLongLong() - QDateTime::currentSecsSinceEpoch()));
}

bool Parental::check(const QString &pin)
{
    if (!enabled()) {
        return true;
    }
    // Raden tegengaan: na 5 foute pogingen eerst 1 minuut wachten, daarna steeds langer (max. 15 min);
    // ook na herstarten van Kijkluister
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const qint64 lockedUntil = sval(QStringLiteral("parental/lockedUntil")).toLongLong();
    if (lockedUntil > now) {
        qInfo() << "Parental: locked for" << (lockedUntil - now) << "s";
        return false;
    }
    if (hash(pin) != sval(QStringLiteral("parental/pin")).toString()) {
        const int fails = sval(QStringLiteral("parental/fails")).toInt() + 1;
        sset(QStringLiteral("parental/fails"), fails);
        if (fails >= 5) {
            const qint64 wait = qMin<qint64>(900, 60LL << qMin(fails - 5, 4));
            sset(QStringLiteral("parental/lockedUntil"), qlonglong(now + wait));
            qInfo() << "Parental: too many wrong pins, waiting" << wait << "s";
        }
        qInfo() << "Parental: wrong pin";
        return false;
    }
    SecureStore::remove(m_settings, QStringLiteral("parental/fails"));
    SecureStore::remove(m_settings, QStringLiteral("parental/lockedUntil"));
    setUnlockedUntil(QDateTime::currentSecsSinceEpoch() + openMinutes() * 60);
    qInfo() << "Parental: unlocked";
    Q_EMIT changed();
    return true;
}

bool Parental::disable(const QString &pin)
{
    if (!check(pin)) {
        return false;
    }
    SecureStore::remove(m_settings, QStringLiteral("parental/pin"));
    SecureStore::remove(m_settings, QStringLiteral("parental/salt"));
    qInfo() << "Parental: disabled";
    Q_EMIT changed();
    return true;
}

void Parental::lockNow()
{
    setUnlockedUntil(0);
    Q_EMIT changed();
}

// Directe tegels (zoals NLZIET series) delen het slot met de gewone tegel van de dienst
static QString lockPath(const QString &path)
{
    if (path == QLatin1String(AppModel::kYoutubeFree)) {
        return AppModel::webDefaultUrl(QStringLiteral("YouTube"));   // één slot voor beide tegels
    }
    const QString base = AppModel::directBase(path);
    return base.isEmpty() ? path : base;
}

bool Parental::isLocked(const QString &path) const
{
    return !path.isEmpty() && locked().contains(lockPath(path));
}

void Parental::setLocked(const QString &path, bool on)
{
    QStringList list = locked();
    list.removeAll(lockPath(path));
    if (on) {
        list.append(lockPath(path));
    }
    sset(QStringLiteral("parental/locked"), list);
    Q_EMIT changed();
}

bool Parental::isAdultChannel(const QString &group, const QString &name) const
{
    static const QRegularExpression adult(QStringLiteral("(?<!\\w)(xxx|adult|adults|18\\+|porn|erotic|erotiek|playboy|hustler|brazzers|private tv)(?!\\w)"),
                                          QRegularExpression::CaseInsensitiveOption);
    return adult.match(group).hasMatch() || adult.match(name).hasMatch();
}
