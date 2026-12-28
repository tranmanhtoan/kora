#include "session_vault.h"
#include "app_identity.h"

#include "secret_store.h"
#include "zalo_crypto.h"

#include <QFile>
#include <QFileDevice>
#include <QMap>
#include <QMutex>
#include <QMutexLocker>
#include <QSaveFile>

#include <openssl/rand.h>
#ifdef Q_OS_WIN
#include <io.h>
#else
#include <unistd.h>
#endif

namespace Zalos::Core::Network::SessionVault {

namespace {

constexpr int kKeySize = 32;
constexpr int kIvSize = 12;
constexpr int kTagSize = 16;

const QString kKeyName = QStringLiteral("session-key");

QByteArray magic() {
    return QByteArrayLiteral("ZLSESS01");
}

QMutex& vaultMutex() {
    static QMutex mutex;
    return mutex;
}

QByteArray& cachedKey() {
    static QByteArray key;
    return key;
}

void setOk(bool* ok, bool value) {
    if (ok) *ok = value;
}

QByteArray randomBytes(int size) {
    QByteArray bytes(size, Qt::Uninitialized);
    if (RAND_bytes(reinterpret_cast<unsigned char*>(bytes.data()), size) != 1) return {};
    return bytes;
}

QByteArray keyFor(bool create) {
    QByteArray& cached = cachedKey();
    if (!cached.isEmpty()) return cached;
    QByteArray found;
    const SecretStore::Status state = SecretStore::load(kKeyName, kKeySize, &found);
    if (state == SecretStore::Status::Ok) {
        cached = found;
        return cached;
    }
    if (state == SecretStore::Status::Missing && create) {
        const QByteArray fresh = randomBytes(kKeySize);
        if (!fresh.isEmpty()
            && SecretStore::store(kKeyName, QStringLiteral(ZALOS_APP_NAME " session key"), fresh, false)
                   == SecretStore::Status::Ok) {
            cached = fresh;
            return cached;
        }
    }
    return {};
}

QByteArray seal(const QByteArray& key, const QByteArray& plain) {
    const QByteArray iv = randomBytes(kIvSize);
    if (iv.isEmpty()) return {};
    bool encrypted = false;
    const QByteArray cipher = ZaloCrypto::aesGcmEncrypt(key, iv, magic(), plain, &encrypted);
    if (!encrypted) return {};
    return magic() + iv + cipher;
}

bool writeAtomic(const QString& path, const QByteArray& bytes) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (file.write(bytes) != bytes.size()) return false;
    if (!file.flush()) return false;
#ifdef Q_OS_WIN
    if (::_commit(file.handle()) != 0) return false;
#else
    if (::fsync(file.handle()) != 0) return false;
#endif
    return file.commit();
}

}

QMap<QString, QString> keyAttributes() {
    return SecretStore::attributes(kKeyName);
}

Protection protectionOf(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return Protection::PlainWithNotice;
    return file.read(magic().size()) == magic() ? Protection::Protected : Protection::PlainWithNotice;
}

QByteArray readFile(const QString& path, bool* ok) {
    QMutexLocker lock(&vaultMutex());
    setOk(ok, false);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    const QByteArray raw = file.readAll();
    file.close();
    if (raw.isEmpty()) return {};

    if (raw.startsWith(magic())) {
        const QByteArray key = keyFor(false);
        const qsizetype headerSize = magic().size() + kIvSize;
        if (key.isEmpty() || raw.size() < headerSize + kTagSize) return {};
        bool decrypted = false;
        const QByteArray plain = ZaloCrypto::aesGcmDecrypt(key, raw.mid(magic().size(), kIvSize), magic(),
                                                           raw.mid(headerSize), &decrypted);
        setOk(ok, decrypted);
        return plain;
    }

    const QByteArray key = keyFor(true);
    if (!key.isEmpty()) {
        const QByteArray sealed = seal(key, raw);
        if (!sealed.isEmpty()) writeAtomic(path, sealed);
    }
    setOk(ok, true);
    return raw;
}

bool writeFile(const QString& path, const QByteArray& plain) {
    QMutexLocker lock(&vaultMutex());
    const QByteArray key = keyFor(true);
    if (key.isEmpty()) return writeAtomic(path, plain);
    const QByteArray sealed = seal(key, plain);
    return !sealed.isEmpty() && writeAtomic(path, sealed);
}

}
