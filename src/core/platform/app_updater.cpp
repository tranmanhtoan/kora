#include "app_updater.h"
#include "fs/file_utils.h"
#include "app_identity.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>

#ifdef Q_OS_WIN
#include <io.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

#include <filesystem>

namespace Zalos::Core::Platform {

namespace {

bool probeInstalledDpkg() {
    if (QStandardPaths::findExecutable(QStringLiteral("dpkg-query")).isEmpty()) return false;
    QProcess p;
    p.setProcessEnvironment(Fs::FileUtils::launchEnvironment(QProcessEnvironment::systemEnvironment()));
    p.start(QStringLiteral("dpkg-query"), {QStringLiteral("-W"), QStringLiteral("-f=${Status}"), QStringLiteral(ZALOS_APP_SLUG)});
    if (!p.waitForFinished(1500)) return false;
    return p.exitCode() == 0 && QString::fromUtf8(p.readAllStandardOutput()).contains(QLatin1String("install ok installed"));
}

bool probeInstalledRpm() {
    if (QStandardPaths::findExecutable(QStringLiteral("rpm")).isEmpty()) return false;
    QProcess p;
    p.setProcessEnvironment(Fs::FileUtils::launchEnvironment(QProcessEnvironment::systemEnvironment()));
    p.start(QStringLiteral("rpm"), {QStringLiteral("-q"), QStringLiteral(ZALOS_APP_SLUG)});
    if (!p.waitForFinished(1500)) return false;
    return p.exitCode() == 0;
}

bool syncToDisk(int fd) {
#ifdef Q_OS_WIN
    return ::_commit(fd) == 0;
#else
    return ::fsync(fd) == 0;
#endif
}

std::filesystem::path nativePath(const QString& path) {
    return std::filesystem::path(path.toStdU16String());
}

}

PackageKind detectPackageKind(const QString& appImageEnv,
                              const QString& exePath,
                              bool hasDpkg,
                              bool hasRpm) {
    if (!appImageEnv.trimmed().isEmpty()) return PackageKind::AppImage;
    if (exePath.startsWith(QLatin1String("/nix/store/"))) return PackageKind::Nix;
    if (hasDpkg) return PackageKind::Deb;
    if (hasRpm) return PackageKind::Rpm;
    return PackageKind::Unknown;
}

PackageKind windowsPackageKind(const QString& programDir) {
    return QFileInfo::exists(QDir(programDir).filePath(QStringLiteral("uninstall.exe"))) ? PackageKind::WindowsSetup
                                                                                     : PackageKind::Unknown;
}

std::optional<PackageKind> fastRuntimePackageKind() {
#ifdef Q_OS_WIN
    return windowsPackageKind(QCoreApplication::applicationDirPath());
#endif
    if (!Fs::FileUtils::trustedAppImagePath().trimmed().isEmpty()) return PackageKind::AppImage;
    if (QCoreApplication::applicationFilePath().startsWith(QLatin1String("/nix/store/"))) return PackageKind::Nix;
    return std::nullopt;
}

PackageKind probeRuntimePackageKind() {
    return detectPackageKind(QString(), QString(), probeInstalledDpkg(), probeInstalledRpm());
}

QString packageKindKey(PackageKind kind) {
    switch (kind) {
    case PackageKind::AppImage: return QStringLiteral("appimage");
    case PackageKind::Deb: return QStringLiteral("deb");
    case PackageKind::Rpm: return QStringLiteral("rpm");
    case PackageKind::Nix: return QStringLiteral("nix");
    case PackageKind::WindowsSetup: return QStringLiteral("windows");
    case PackageKind::Unknown:
    default: return QStringLiteral("unknown");
    }
}

bool verifyFileSha256(const QString& filePath, const QString& expectedHex) {
    if (expectedHex.size() != 64) return false;
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) return false;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QByteArray buf;
    buf.resize(65536);
    while (!f.atEnd()) {
        const qint64 n = f.read(buf.data(), buf.size());
        if (n < 0) return false;
        if (n > 0) hash.addData(QByteArrayView(buf.constData(), n));
    }
    return QString::fromLatin1(hash.result().toHex()).compare(expectedHex, Qt::CaseInsensitive) == 0;
}

AppImageReplaceResult replaceAppImageFile(const QString& targetPath, const QString& downloadedPath,
                                          const QString& expectedSha256, QString* errorOut) {
    const QFileInfo targetInfo(targetPath);
    const QString stagedPath = targetPath + QStringLiteral(".new");
    QFile::remove(stagedPath);

    QFile src(downloadedPath);
    if (!src.open(QIODevice::ReadOnly)) {
        if (errorOut) *errorOut = src.errorString();
        return AppImageReplaceResult::Failed;
    }
    QFile dst(stagedPath);
    if (!dst.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        if (errorOut) *errorOut = dst.errorString();
        return AppImageReplaceResult::Failed;
    }

    QByteArray buf;
    buf.resize(65536);
    while (!src.atEnd()) {
        const qint64 n = src.read(buf.data(), buf.size());
        if (n < 0) {
            if (errorOut) *errorOut = src.errorString();
            dst.close();
            QFile::remove(stagedPath);
            return AppImageReplaceResult::Failed;
        }
        if (n > 0 && dst.write(buf.constData(), n) != n) {
            if (errorOut) *errorOut = dst.errorString();
            dst.close();
            QFile::remove(stagedPath);
            return AppImageReplaceResult::Failed;
        }
    }
    if (!dst.flush() || dst.error() != QFileDevice::NoError || !syncToDisk(dst.handle())) {
        if (errorOut) *errorOut = dst.errorString();
        dst.close();
        QFile::remove(stagedPath);
        return AppImageReplaceResult::Failed;
    }
    dst.close();
    src.close();

    if (!verifyFileSha256(stagedPath, expectedSha256)) {
        if (errorOut) *errorOut = QStringLiteral("staged update hash mismatch");
        QFile::remove(stagedPath);
        return AppImageReplaceResult::HashMismatch;
    }

    QFileDevice::Permissions perms = targetInfo.exists()
        ? targetInfo.permissions()
        : (QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner
           | QFileDevice::ReadGroup | QFileDevice::ExeGroup
           | QFileDevice::ReadOther | QFileDevice::ExeOther);
    perms |= QFileDevice::ExeOwner | QFileDevice::ReadOwner | QFileDevice::WriteOwner;
    QFile::setPermissions(stagedPath, perms);

    std::error_code renameError;
    std::filesystem::rename(nativePath(stagedPath), nativePath(targetPath), renameError);
    if (renameError) {
        if (errorOut) *errorOut = QString::fromLocal8Bit(renameError.message().c_str());
        QFile::remove(stagedPath);
        return AppImageReplaceResult::Failed;
    }
#ifndef Q_OS_WIN
    const int dirFd = ::open(QFile::encodeName(targetInfo.absolutePath()).constData(), O_RDONLY | O_DIRECTORY);
    if (dirFd >= 0) {
        ::fsync(dirFd);
        ::close(dirFd);
    }
#endif
    return AppImageReplaceResult::Replaced;
}

QString prepareUpdateDirectory(const QString& baseDir) {
    if (baseDir.isEmpty()) return {};
    const QString dir = QDir(baseDir).filePath(QStringLiteral("updates"));
    if (QFileInfo(dir).isSymLink() || !QDir().mkpath(dir)) return {};
    const QFileInfo info(dir);
    if (info.isSymLink() || !info.isDir()) return {};
    if (!QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)) return {};
    return info.absoluteFilePath();
}

QString updateFilePath(const QString& dir, const QString& assetName) {
    const QString name = QFileInfo(assetName.trimmed()).fileName();
    if (dir.isEmpty() || name.isEmpty() || name == QLatin1String(".") || name == QLatin1String("..")) return {};
    return QDir(dir).filePath(name);
}

QStringList verifiedInstallArguments(const QString& path, const QString& sha256, const QString& suffix,
                                     const QStringList& installer) {
    const QString script = QStringLiteral(
        "set -eu\n"
        "dir=$(mktemp -d)\n"
        "trap 'rm -rf \"$dir\"' EXIT\n"
        "file=\"$dir/update.$3\"\n"
        "cp -- \"$1\" \"$file\"\n"
        "printf '%s  %s\\n' \"$2\" \"$file\" | sha256sum -c --status || exit %1\n"
        "chmod 755 \"$dir\"\n"
        "chmod 644 \"$file\"\n"
        "shift 3\n"
        "\"$@\" \"$file\"\n").arg(kInstallHashMismatch);
    return QStringList{QStringLiteral("-c"), script, QStringLiteral("update"), path, sha256, suffix} + installer;
}

}
