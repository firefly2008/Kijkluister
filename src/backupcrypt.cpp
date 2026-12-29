// SPDX-License-Identifier: GPL-2.0-or-later
#include "backupcrypt.h"

#include <QDebug>
#include <QRandomGenerator>
#include <QtEndian>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <bcrypt.h>
#else
#include <openssl/evp.h>
#endif

// Opbouw: kenmerk | aantal rondes (4 bytes, big endian) | salt (16) | nonce (12) | versleutelde gegevens | tag (16)
// Alles vóór de gegevens telt mee in de controle (tag), dus ook daaraan is niets te veranderen.
namespace {
const QByteArray kMagic = QByteArrayLiteral("KIJKLUISTER-BACKUP-1\n");
constexpr quint32 kRounds = 600000;
constexpr quint32 kMaxRounds = 5000000;    // een vreemd bestand mag Kijkluister niet minutenlang laten rekenen
constexpr int kSalt = 16;
constexpr int kNonce = 12;
constexpr int kTag = 16;
constexpr int kKey = 32;

QByteArray randomBytes(int n)
{
    QByteArray out(n, '\0');
    QRandomGenerator *source = QRandomGenerator::system();   // de cryptografische bron van het systeem
    for (char &c : out) {
        c = char(source->bounded(256));
    }
    return out;
}

unsigned char *raw(QByteArray &b) { return reinterpret_cast<unsigned char *>(b.data()); }
unsigned char *raw(const QByteArray &b) { return reinterpret_cast<unsigned char *>(const_cast<char *>(b.constData())); }

#ifdef Q_OS_WIN
QByteArray deriveKey(const QByteArray &password, const QByteArray &salt, quint32 rounds)
{
    QByteArray key(kKey, '\0');
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG))) {
        return {};
    }
    const bool ok = BCRYPT_SUCCESS(BCryptDeriveKeyPBKDF2(alg, raw(password), ULONG(password.size()), raw(salt), ULONG(salt.size()),
                                                        rounds, raw(key), ULONG(key.size()), 0));
    BCryptCloseAlgorithmProvider(alg, 0);
    return ok ? key : QByteArray();
}

bool gcm(bool encrypt, const QByteArray &key, const QByteArray &nonce, const QByteArray &header, const QByteArray &in, QByteArray &out, QByteArray &tag)
{
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_KEY_HANDLE handle = nullptr;
    bool ok = BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg, BCRYPT_AES_ALGORITHM, nullptr, 0))
              && BCRYPT_SUCCESS(BCryptSetProperty(alg, BCRYPT_CHAINING_MODE, reinterpret_cast<PUCHAR>(const_cast<wchar_t *>(BCRYPT_CHAIN_MODE_GCM)),
                                                  sizeof(BCRYPT_CHAIN_MODE_GCM), 0))
              && BCRYPT_SUCCESS(BCryptGenerateSymmetricKey(alg, &handle, nullptr, 0, raw(key), ULONG(key.size()), 0));
    if (ok) {
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
        BCRYPT_INIT_AUTH_MODE_INFO(info);
        info.pbNonce = raw(nonce);
        info.cbNonce = ULONG(nonce.size());
        info.pbAuthData = raw(header);
        info.cbAuthData = ULONG(header.size());
        info.pbTag = raw(tag);
        info.cbTag = ULONG(tag.size());
        out.resize(in.size());
        ULONG done = 0;
        ok = BCRYPT_SUCCESS(encrypt ? BCryptEncrypt(handle, raw(in), ULONG(in.size()), &info, nullptr, 0, raw(out), ULONG(out.size()), &done, 0)
                                    : BCryptDecrypt(handle, raw(in), ULONG(in.size()), &info, nullptr, 0, raw(out), ULONG(out.size()), &done, 0))
             && done == ULONG(in.size());
    }
    if (handle) {
        BCryptDestroyKey(handle);
    }
    if (alg) {
        BCryptCloseAlgorithmProvider(alg, 0);
    }
    return ok;
}
#else
QByteArray deriveKey(const QByteArray &password, const QByteArray &salt, quint32 rounds)
{
    QByteArray key(kKey, '\0');
    return PKCS5_PBKDF2_HMAC(password.constData(), int(password.size()), raw(salt), int(salt.size()), int(rounds), EVP_sha256(), kKey, raw(key)) == 1
               ? key : QByteArray();
}

bool gcm(bool encrypt, const QByteArray &key, const QByteArray &nonce, const QByteArray &header, const QByteArray &in, QByteArray &out, QByteArray &tag)
{
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    int n = 0, last = 0;
    out.resize(in.size());
    bool ok = ctx && EVP_CipherInit_ex(ctx, EVP_aes_256_gcm(), nullptr, raw(key), raw(nonce), encrypt ? 1 : 0) == 1      // nonce van 12 bytes is de standaard
              && (header.isEmpty() || EVP_CipherUpdate(ctx, nullptr, &n, raw(header), int(header.size())) == 1)
              && EVP_CipherUpdate(ctx, raw(out), &n, raw(in), int(in.size())) == 1
              && (encrypt || EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, kTag, raw(tag)) == 1)
              && EVP_CipherFinal_ex(ctx, raw(out) + n, &last) == 1
              && (!encrypt || EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, kTag, raw(tag)) == 1);
    EVP_CIPHER_CTX_free(ctx);
    return ok;
}
#endif

// é kan op twee manieren gecodeerd zijn: altijd dezelfde vorm gebruiken
QByteArray passwordBytes(const QString &password)
{
    return password.normalized(QString::NormalizationForm_C).toUtf8();
}
}

bool BackupCrypt::isSealed(const QByteArray &data)
{
    return data.startsWith(kMagic);
}

QByteArray BackupCrypt::seal(const QByteArray &plain, const QString &password)
{
    if (plain.isEmpty() || password.isEmpty()) {
        return {};
    }
    QByteArray rounds(4, '\0');
    qToBigEndian(kRounds, rounds.data());
    const QByteArray salt = randomBytes(kSalt);
    const QByteArray nonce = randomBytes(kNonce);
    const QByteArray header = kMagic + rounds + salt + nonce;
    const QByteArray key = deriveKey(passwordBytes(password), salt, kRounds);
    QByteArray out, tag(kTag, '\0');
    if (key.isEmpty() || !gcm(true, key, nonce, header, plain, out, tag)) {
        qWarning() << "Backup: encrypting failed";
        return {};
    }
    return header + out + tag;
}

QByteArray BackupCrypt::open(const QByteArray &sealed, const QString &password)
{
    const qsizetype head = kMagic.size() + 4 + kSalt + kNonce;
    if (!isSealed(sealed) || sealed.size() <= head + kTag || password.isEmpty()) {
        return {};
    }
    const quint32 rounds = qFromBigEndian<quint32>(sealed.constData() + kMagic.size());
    if (rounds < 1 || rounds > kMaxRounds) {
        return {};
    }
    const QByteArray key = deriveKey(passwordBytes(password), sealed.mid(kMagic.size() + 4, kSalt), rounds);
    QByteArray out, tag = sealed.right(kTag);
    if (key.isEmpty() || !gcm(false, key, sealed.mid(head - kNonce, kNonce), sealed.left(head), sealed.mid(head, sealed.size() - head - kTag), out, tag)) {
        return {};
    }
    return out;
}

bool BackupCrypt::selfTest()
{
    const auto hex = [](const char *s) { return QByteArray::fromHex(s); };
    // Bekende uitkomsten: zo is zeker dat Windows en andere systemen elkaars bestanden kunnen lezen
    // AES-256-GCM, testgeval 16 uit de GCM-specificatie (McGrew en Viega)
    QByteArray out, tag(kTag, '\0');
    bool ok = gcm(true, hex("feffe9928665731c6d6a8f9467308308feffe9928665731c6d6a8f9467308308"), hex("cafebabefacedbaddecaf888"),
                  hex("feedfacedeadbeeffeedfacedeadbeefabaddad2"),
                  hex("d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a721c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b39"), out, tag);
    const bool aes = ok && out == hex("522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa8cb08e48590dbb3da7b08b1056828838c5f61e6393ba7a0abcc9f662")
                     && tag == hex("76fc6ece0f4e1768cddf8853bb2d551b");
    // PBKDF2-HMAC-SHA256, "password" / "salt", 4096 rondes
    const bool kdf = deriveKey("password", "salt", 4096) == hex("c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a");
    const QByteArray plain = "inloggegevens van de aanbieder";
    const QByteArray sealed = seal(plain, QStringLiteral("gehe\u00efm woord"));
    const bool round = isSealed(sealed) && !sealed.contains("inloggegevens") && open(sealed, QStringLiteral("gehei\u0308m woord")) == plain;
    QByteArray changed = sealed;
    changed[changed.size() - kTag - 1] = char(changed.at(changed.size() - kTag - 1) ^ 1);
    const bool refused = open(sealed, QStringLiteral("geheim woord")).isEmpty() && open(changed, QStringLiteral("gehe\u00efm woord")).isEmpty()
                         && open(sealed.left(40), QStringLiteral("gehe\u00efm woord")).isEmpty() && seal(plain, QStringLiteral("gehe\u00efm woord")) != sealed;
    qInfo() << "Backup crypt" << aes << kdf << round << refused;
    return aes && kdf && round && refused;
}
