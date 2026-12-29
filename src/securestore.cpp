// SPDX-License-Identifier: GPL-2.0-or-later
#include "securestore.h"

#include <QDataStream>
#include <QDebug>
#include <QFile>
#include <QIODevice>
#include <QRegularExpression>
#include <QSaveFile>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <wincrypt.h>
#include <dpapi.h>
#endif

namespace {
const QString suffix = QStringLiteral("_dpapi");
const QByteArray fileMagic = QByteArrayLiteral("KLDPAPI1\n");

QByteArray protect(const QByteArray &plain)
{
#ifdef Q_OS_WIN
    DATA_BLOB in{DWORD(plain.size()), reinterpret_cast<BYTE *>(const_cast<char *>(plain.constData()))};
    DATA_BLOB out{};
    if (!CryptProtectData(&in, L"Kijkluister", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) {
        return {};
    }
    QByteArray result(reinterpret_cast<const char *>(out.pbData), int(out.cbData));
    LocalFree(out.pbData);
    return result;
#else
    return plain;
#endif
}

QByteArray unprotect(const QByteArray &blob)
{
#ifdef Q_OS_WIN
    DATA_BLOB in{DWORD(blob.size()), reinterpret_cast<BYTE *>(const_cast<char *>(blob.constData()))};
    DATA_BLOB out{};
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) {
        return {};
    }
    QByteArray result(reinterpret_cast<const char *>(out.pbData), int(out.cbData));
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return result;
#else
    return blob;
#endif
}

QByteArray serialize(const QVariant &value)
{
    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream.setVersion(QDataStream::Qt_6_5);
    stream << value;
    return data;
}

QVariant deserialize(const QByteArray &data)
{
    QDataStream stream(data);
    stream.setVersion(QDataStream::Qt_6_5);
    QVariant value;
    stream >> value;
    return value;
}
} // namespace

QVariant SecureStore::value(QSettings &settings, const QString &key, const QVariant &fallback)
{
    const QString blob = settings.value(key + suffix).toString();
    if (!blob.isEmpty()) {
        const QByteArray plain = unprotect(QByteArray::fromBase64(blob.toLatin1()));
        if (plain.isEmpty()) {
            // Andere gebruiker of andere pc (bv. een gekopieerd settings.ini): niet te lezen
            qWarning() << "SecureStore: cannot decrypt" << key;
            return fallback;
        }
        return deserialize(plain);
    }
    if (settings.contains(key)) {
        // Oude, onversleutelde waarde: omzetten
        const QVariant old = settings.value(key);
        setValue(settings, key, old);
        qInfo() << "SecureStore: protected" << key;
        return old;
    }
    return fallback;
}

void SecureStore::setValue(QSettings &settings, const QString &key, const QVariant &value)
{
    const QByteArray blob = protect(serialize(value));
    if (blob.isEmpty()) {
        // Versleutelen lukt niet: liever onversleuteld bewaren dan gegevens kwijtraken
        qWarning() << "SecureStore: protect failed, storing plain" << key;
        settings.setValue(key, value);
        return;
    }
    settings.setValue(key + suffix, QString::fromLatin1(blob.toBase64()));
    settings.remove(key);
}

void SecureStore::remove(QSettings &settings, const QString &key)
{
    settings.remove(key + suffix);
    settings.remove(key);
}

QByteArray SecureStore::exportSettings(const QString &iniFile)
{
    QSettings file(iniFile, QSettings::IniFormat);
    QVariantMap plain, secret;
    const QStringList keys = file.allKeys();
    for (const QString &k : keys) {
        if (!k.endsWith(suffix)) {
            plain.insert(k, file.value(k));
            continue;
        }
        const QByteArray data = unprotect(QByteArray::fromBase64(file.value(k).toString().toLatin1()));
        if (data.isEmpty()) {
            qWarning() << "SecureStore: not in the backup, cannot decrypt" << k;
            continue;
        }
        secret.insert(k.left(k.size() - suffix.size()), deserialize(data));
    }
    return serialize(QVariantList{plain, secret});
}

bool SecureStore::importSettings(const QString &iniFile, const QByteArray &data)
{
    const QVariantList both = deserialize(data).toList();
    if (both.size() != 2 || both.first().toMap().isEmpty()) {
        return false;
    }
    QSettings file(iniFile, QSettings::IniFormat);
    const QVariantMap plain = both.at(0).toMap();
    for (auto it = plain.begin(); it != plain.end(); ++it) {
        file.setValue(it.key(), it.value());
    }
    const QVariantMap secret = both.at(1).toMap();
    for (auto it = secret.begin(); it != secret.end(); ++it) {
        setValue(file, it.key(), it.value());
    }
    file.sync();
    return file.status() == QSettings::NoError;
}

int SecureStore::unprotectFile(const QString &iniFile)
{
    QSettings file(iniFile, QSettings::IniFormat);
    int n = 0;
    const QStringList keys = file.allKeys();
    for (const QString &k : keys) {
        if (!k.endsWith(suffix)) {
            continue;
        }
        const QByteArray plain = unprotect(QByteArray::fromBase64(file.value(k).toString().toLatin1()));
        if (plain.isEmpty()) {
            continue;
        }
        file.setValue(k.left(k.size() - suffix.size()), deserialize(plain));
        file.remove(k);
        ++n;
    }
    file.sync();
    return n;
}

bool SecureStore::writeFile(const QString &path, const QByteArray &data)
{
    QByteArray blob = protect(data);
    if (blob.isEmpty() && !data.isEmpty()) {
        qWarning() << "SecureStore: protect failed, writing plain" << path;
        blob = data;
    } else {
        blob.prepend(fileMagic);
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write(blob);
    return file.commit();
}

QByteArray SecureStore::readFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QByteArray data = file.readAll();
    if (!data.startsWith(fileMagic)) {
        return data;   // oud bestand (onversleuteld): wordt bij de volgende keer opslaan versleuteld
    }
    const QByteArray plain = unprotect(data.mid(fileMagic.size()));
    if (plain.isEmpty()) {
        qWarning() << "SecureStore: cannot decrypt" << path;
    }
    return plain;
}

QString SecureStore::redact(QString text)
{
    static const QRegularExpression secrets(QStringLiteral(R"((password|passwd|pwd|username|user|token|api_key|apikey|key|access_token|auth)=[^&\s"']+)"),
                                            QRegularExpression::CaseInsensitiveOption);
    text.replace(secrets, QStringLiteral("\\1=***"));
    // Xtream-adressen: gebruiker en wachtwoord staan in het pad
    static const QRegularExpression xtream(QStringLiteral(R"((https?://[^/\s"']+)/((?:live|movie|series|timeshift)/)?[^/\s"']+/[^/\s"']+/(\d+(?:\.\w+)?))"),
                                           QRegularExpression::CaseInsensitiveOption);
    text.replace(xtream, QStringLiteral("\\1/\\2***/***/\\3"));
    // http://gebruiker:wachtwoord@server
    static const QRegularExpression userinfo(QStringLiteral(R"(://[^/\s"'@]+@)"));
    text.replace(userinfo, QStringLiteral("://***@"));
    return text;
}
