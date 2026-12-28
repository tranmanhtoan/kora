#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace Zalos::Core::Network {

inline constexpr qint64 kUpdateManifestLimit = 64 * 1024;
inline constexpr qint64 kUpdateSignatureSize = 64;

enum class UpdateError {
    None,
    Network,
    Url,
    TooLarge,
    Signature,
    Format,
    Rollback,
    Expired,
    Size,
    Hash,
    Storage,
    Install
};

struct UpdateFile {
    QString kind;
    QString arch;
    QUrl url;
    qint64 size{0};
    QString sha256;
};

struct UpdateManifest {
    qint64 sequence{0};
    qint64 expires{0};
    QString version;
    QString minimumVersion;
    QUrl page;
    QString notesVi;
    QString notesEn;
    QList<UpdateFile> files;
    QStringList disabledEndpoints;
};

UpdateError readUpdateManifest(const QByteArray& body, const QByteArray& signature, const QByteArray& publicKey,
                               UpdateManifest* out);
bool isAllowedUpdateUrl(const QUrl& url, bool allowLoopbackHttp);

}
