#pragma once

#include <QString>
#include <QStringList>

#include <optional>

namespace Zalos::Core::Platform {

enum class PackageKind {
    Unknown,
    AppImage,
    Deb,
    Rpm,
    Nix,
    WindowsSetup,
    MacAppBundle
};

PackageKind detectPackageKind(const QString& appImageEnv,
                              const QString& exePath,
                              bool hasDpkg,
                              bool hasRpm);
std::optional<PackageKind> fastRuntimePackageKind();
PackageKind probeRuntimePackageKind();
PackageKind windowsPackageKind(const QString& programDir);
QString macAppBundlePath(const QString& exePath);
QString packageKindKey(PackageKind kind);

enum class AppImageReplaceResult {
    Replaced,
    HashMismatch,
    Failed
};

bool verifyFileSha256(const QString& filePath, const QString& expectedHex);
AppImageReplaceResult replaceAppImageFile(const QString& targetPath, const QString& downloadedPath,
                                          const QString& expectedSha256, QString* errorOut = nullptr);
QString prepareUpdateDirectory(const QString& baseDir);
QString updateFilePath(const QString& dir, const QString& assetName);
inline constexpr int kInstallHashMismatch = 90;
QStringList verifiedInstallArguments(const QString& path, const QString& sha256, const QString& suffix,
                                     const QStringList& installer);
QStringList macInstallArguments(const QString& zipPath, const QString& sha256, const QString& targetAppPath,
                                qint64 waitPid, bool relaunch = true);

}
