#include "secret_store.h"
#include "app_identity.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

#include <windows.h>
#include <wincrypt.h>

namespace Zalos::Core::Network::SecretStore {

namespace {

QString secretPath(const QString& name) {
    const QByteArray hash = QCryptographicHash::hash(name.toUtf8(), QCryptographicHash::Sha256).toHex().left(32);
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/secrets/")
           + QString::fromLatin1(hash);
}

QByteArray entropyFor(const QString& name) {
    return QByteArray(ZALOS_APP_ID) + '\n' + name.toUtf8();
}

DATA_BLOB blobOf(const QByteArray& bytes) {
    return {DWORD(bytes.size()), reinterpret_cast<BYTE*>(const_cast<char*>(bytes.constData()))};
}

QByteArray takeBlob(DATA_BLOB& blob) {
    const QByteArray out(reinterpret_cast<const char*>(blob.pbData), qsizetype(blob.cbData));
    SecureZeroMemory(blob.pbData, blob.cbData);
    LocalFree(blob.pbData);
    return out;
}

}

QMap<QString, QString> attributes(const QString& name) {
    return {{QStringLiteral("application"), QStringLiteral(ZALOS_APP_SLUG)}, {QStringLiteral("purpose"), name}};
}

Status load(const QString& name, int size, QByteArray* secret) {
    QFile file(secretPath(name));
    if (!file.exists()) return Status::Missing;
    if (!file.open(QIODevice::ReadOnly)) return Status::Unavailable;
    const QByteArray sealed = file.readAll();
    const QByteArray entropy = entropyFor(name);
    DATA_BLOB in = blobOf(sealed);
    DATA_BLOB salt = blobOf(entropy);
    DATA_BLOB out{};
    if (!CryptUnprotectData(&in, nullptr, &salt, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out))
        return Status::Unavailable;
    const QByteArray value = takeBlob(out);
    if (value.size() != size) return Status::Unavailable;
    *secret = value;
    return Status::Ok;
}

Status store(const QString& name, const QString& label, const QByteArray& secret, bool replace) {
    const QString path = secretPath(name);
    if (!replace && QFile::exists(path)) return Status::Unavailable;
    const QByteArray entropy = entropyFor(name);
    DATA_BLOB in = blobOf(secret);
    DATA_BLOB salt = blobOf(entropy);
    DATA_BLOB out{};
    if (!CryptProtectData(&in, reinterpret_cast<LPCWSTR>(label.utf16()), &salt, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &out))
        return Status::Unavailable;
    const QByteArray sealed = takeBlob(out);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(sealed) != sealed.size() || !file.commit())
        return Status::Unavailable;
    return Status::Ok;
}

Status remove(const QString& name) {
    const QString path = secretPath(name);
    if (!QFile::exists(path)) return Status::Missing;
    return QFile::remove(path) ? Status::Ok : Status::Unavailable;
}

}
