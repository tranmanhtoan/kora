#include "secret_store.h"
#include "app_identity.h"
#include "zalo_crypto.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSysInfo>

#include <openssl/rand.h>
#include <sys/stat.h>
#include <unistd.h>

namespace Zalos::Core::Network::SecretStore {

namespace {

constexpr int kIvSize = 12;
constexpr int kTagSize = 16;

QByteArray magic() {
    return QByteArrayLiteral("KSEC01");
}

QString secretsDir() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/secrets");
}

QString secretPath(const QString& name) {
    const QByteArray hash = QCryptographicHash::hash(name.toUtf8(), QCryptographicHash::Sha256).toHex().left(32);
    return secretsDir() + QLatin1Char('/') + QString::fromLatin1(hash);
}

QByteArray machineIdentifier() {
    uuid_t uuid{};
    timespec timeout{1, 0};
    if (::gethostuuid(uuid, &timeout) == 0) {
        return QByteArray(reinterpret_cast<const char*>(uuid), sizeof(uuid_t));
    }
    return QSysInfo::machineUniqueId();
}

QByteArray keyFor(const QString& name) {
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(QByteArrayView("noza-mac-secret-v1\n"));
    hash.addData(machineIdentifier());
    hash.addData(QByteArrayView("\n"));
    hash.addData(QByteArray::number(static_cast<qulonglong>(::getuid())));
    hash.addData(QByteArrayView("\n"));
    hash.addData(QByteArrayView(ZALOS_APP_ID));
    hash.addData(QByteArrayView("\n"));
    hash.addData(name.toUtf8());
    return hash.result();
}

QByteArray aadFor(const QString& name) {
    return magic() + '\n' + QByteArray(ZALOS_APP_ID) + '\n' + name.toUtf8();
}

QByteArray randomBytes(int size) {
    QByteArray bytes(size, Qt::Uninitialized);
    if (RAND_bytes(reinterpret_cast<unsigned char*>(bytes.data()), size) != 1) return {};
    return bytes;
}

bool ensurePrivateDir(const QString& dirPath) {
    if (!QDir().mkpath(dirPath)) return false;
    const QByteArray utf8 = QFile::encodeName(dirPath);
    ::chmod(utf8.constData(), 0700);
    return true;
}

}

QMap<QString, QString> attributes(const QString& name) {
    return {{QStringLiteral("application"), QStringLiteral(ZALOS_APP_SLUG)}, {QStringLiteral("purpose"), name}};
}

Status load(const QString& name, int size, QByteArray* secret) {
    QFile file(secretPath(name));
    if (!file.exists()) return Status::Missing;
    if (!file.open(QIODevice::ReadOnly)) return Status::Unavailable;

    const QByteArray raw = file.readAll();
    file.close();

    const qsizetype headerSize = magic().size() + kIvSize;
    if (!raw.startsWith(magic()) || raw.size() < headerSize + kTagSize) return Status::Unavailable;

    bool decrypted = false;
    const QByteArray plain = ZaloCrypto::aesGcmDecrypt(
        keyFor(name), raw.mid(magic().size(), kIvSize), aadFor(name), raw.mid(headerSize), &decrypted);
    if (!decrypted || plain.size() != size) return Status::Unavailable;

    *secret = plain;
    return Status::Ok;
}

Status store(const QString& name, const QString& label, const QByteArray& secret, bool replace) {
    Q_UNUSED(label);
    const QString path = secretPath(name);
    if (!replace && QFile::exists(path)) return Status::Unavailable;
    if (!ensurePrivateDir(QFileInfo(path).absolutePath())) return Status::Unavailable;

    const QByteArray iv = randomBytes(kIvSize);
    if (iv.isEmpty()) return Status::Unavailable;

    bool encrypted = false;
    const QByteArray cipher = ZaloCrypto::aesGcmEncrypt(keyFor(name), iv, aadFor(name), secret, &encrypted);
    if (!encrypted || cipher.isEmpty()) return Status::Unavailable;

    const QByteArray payload = magic() + iv + cipher;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return Status::Unavailable;
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (file.write(payload) != payload.size() || !file.flush() || ::fsync(file.handle()) != 0 || !file.commit()) {
        return Status::Unavailable;
    }

    const QByteArray utf8 = QFile::encodeName(path);
    ::chmod(utf8.constData(), 0600);
    return Status::Ok;
}

Status remove(const QString& name) {
    const QString path = secretPath(name);
    if (!QFile::exists(path)) return Status::Missing;
    return QFile::remove(path) ? Status::Ok : Status::Unavailable;
}

}
