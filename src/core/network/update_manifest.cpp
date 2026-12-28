#include "update_manifest.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QVersionNumber>

#include <sodium.h>

namespace Zalos::Core::Network {

namespace {

constexpr int kFormat = 1;
constexpr qint64 kMaxPackageSize = qint64(2) * 1024 * 1024 * 1024;
constexpr qsizetype kMaxEndpoints = 256;

bool isVersion(const QString& text) {
    return !QVersionNumber::fromString(text).isNull();
}

}

bool isAllowedUpdateUrl(const QUrl& url, bool allowLoopbackHttp) {
    if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty()) return false;
    if (url.scheme() == QLatin1String("https")) return true;
    if (!allowLoopbackHttp || url.scheme() != QLatin1String("http")) return false;
    return url.host() == QLatin1String("127.0.0.1") || url.host() == QLatin1String("::1");
}

UpdateError readUpdateManifest(const QByteArray& body, const QByteArray& signature, const QByteArray& publicKey,
                               UpdateManifest* out) {
    if (sodium_init() < 0 || publicKey.size() != qsizetype(crypto_sign_PUBLICKEYBYTES)
        || signature.size() != qsizetype(crypto_sign_BYTES)
        || crypto_sign_verify_detached(reinterpret_cast<const unsigned char*>(signature.constData()),
                                       reinterpret_cast<const unsigned char*>(body.constData()), body.size(),
                                       reinterpret_cast<const unsigned char*>(publicKey.constData())) != 0) {
        return UpdateError::Signature;
    }

    const QJsonObject root = QJsonDocument::fromJson(body).object();
    if (root.value(QLatin1String("format")).toInteger() != kFormat) return UpdateError::Format;

    UpdateManifest manifest;
    manifest.sequence = root.value(QLatin1String("sequence")).toInteger();
    manifest.expires = root.value(QLatin1String("expires")).toInteger();
    manifest.version = root.value(QLatin1String("version")).toString();
    manifest.minimumVersion = root.value(QLatin1String("minimumVersion")).toString();
    manifest.page = QUrl(root.value(QLatin1String("page")).toString());
    const QJsonObject notes = root.value(QLatin1String("notes")).toObject();
    manifest.notesVi = notes.value(QLatin1String("vi")).toString();
    manifest.notesEn = notes.value(QLatin1String("en")).toString();
    const QJsonValue files = root.value(QLatin1String("files"));
    const QJsonValue endpoints = root.value(QLatin1String("disabledEndpoints"));
    if (manifest.sequence <= 0 || manifest.expires <= 0 || !isVersion(manifest.version)
        || !isVersion(manifest.minimumVersion) || !files.isArray() || !endpoints.isArray()
        || (!manifest.page.isEmpty() && !isAllowedUpdateUrl(manifest.page, false))) {
        return UpdateError::Format;
    }

    static const QRegularExpression sha256(QStringLiteral("^[0-9a-f]{64}$"));
    for (const QJsonValue& value : files.toArray()) {
        const QJsonObject entry = value.toObject();
        UpdateFile file{entry.value(QLatin1String("kind")).toString(), entry.value(QLatin1String("arch")).toString(),
                        QUrl(entry.value(QLatin1String("url")).toString()),
                        entry.value(QLatin1String("size")).toInteger(),
                        entry.value(QLatin1String("sha256")).toString()};
        if (file.kind.isEmpty() || file.arch.isEmpty() || !file.url.isValid() || file.size <= 0
            || file.size > kMaxPackageSize || !sha256.match(file.sha256).hasMatch()) {
            return UpdateError::Format;
        }
        manifest.files.append(file);
    }
    const QJsonArray disabled = endpoints.toArray();
    if (disabled.size() > kMaxEndpoints) return UpdateError::Format;
    for (const QJsonValue& value : disabled) {
        if (!value.isString()) return UpdateError::Format;
        manifest.disabledEndpoints.append(value.toString());
    }

    *out = manifest;
    return UpdateError::None;
}

}
