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
#ifdef Q_OS_MACOS
#include <sys/mount.h>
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

QString macAppBundlePath(const QString& exePath) {
    if (exePath.trimmed().isEmpty()) return {};
    const QString cleaned = QDir::cleanPath(QFileInfo(exePath).absoluteFilePath());
    if (cleaned.contains(QLatin1String("/AppTranslocation/"))) return {};

    const QFileInfo macOsInfo(QFileInfo(cleaned).path());
    if (macOsInfo.fileName() != QLatin1String("MacOS")) return {};
    const QFileInfo contentsInfo(macOsInfo.path());
    if (contentsInfo.fileName() != QLatin1String("Contents")) return {};
    const QString bundlePath = QDir::cleanPath(contentsInfo.path());
    if (!bundlePath.endsWith(QLatin1String(".app"), Qt::CaseInsensitive)) return {};
    return bundlePath;
}

std::optional<PackageKind> fastRuntimePackageKind() {
#ifdef Q_OS_WIN
    return windowsPackageKind(QCoreApplication::applicationDirPath());
#elif defined(Q_OS_MACOS)
    const QString bundle = macAppBundlePath(QCoreApplication::applicationFilePath());
    if (bundle.isEmpty()) return PackageKind::Unknown;
    struct statfs fs {};
    if (::statfs(QFile::encodeName(bundle).constData(), &fs) == 0 && (fs.f_flags & MNT_RDONLY) != 0)
        return PackageKind::Unknown;
    return PackageKind::MacAppBundle;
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
    case PackageKind::MacAppBundle: return QStringLiteral("macos");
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

QStringList macInstallArguments(const QString& zipPath, const QString& sha256, const QString& targetAppPath,
                                qint64 waitPid, bool relaunch) {
    const QString script = QStringLiteral(
        "set -eu\n"
        "zip_path=\"$1\"\n"
        "expected_sha=\"$2\"\n"
        "target_app=\"$3\"\n"
        "wait_pid=\"$4\"\n"
        "do_relaunch=\"$5\"\n"
        "if [ \"$wait_pid\" -gt 0 ] 2>/dev/null; then\n"
        "  i=0\n"
        "  while kill -0 \"$wait_pid\" 2>/dev/null; do\n"
        "    i=$((i + 1))\n"
        "    if [ \"$i\" -ge 300 ]; then exit 91; fi\n"
        "    sleep 0.2\n"
        "  done\n"
        "fi\n"
        "expected_lower=$(printf '%s' \"$expected_sha\" | /usr/bin/tr 'A-F' 'a-f')\n"
        "install_helper='\n"
        "set -eu\n"
        "zip_in=\"$1\"\n"
        "exp_sha=\"$2\"\n"
        "dst_app=\"$3\"\n"
        "parent_dir=$(/usr/bin/dirname -- \"$dst_app\")\n"
        "stage=$(/usr/bin/mktemp -d \"${TMPDIR:-/tmp}/noza-update.XXXXXX\")\n"
        "chmod 700 \"$stage\"\n"
        "tx_dir=\"\"\n"
        "keep_tx=0\n"
        "lock_dir=\"\"\n"
        "cleanup() {\n"
        "  if [ -n \"$lock_dir\" ]; then rm -rf -- \"$lock_dir\" 2>/dev/null || true; fi\n"
        "  if [ -n \"$tx_dir\" ] && [ \"$keep_tx\" = \"0\" ]; then rm -rf -- \"$tx_dir\"; fi\n"
        "  rm -rf -- \"$stage\"\n"
        "}\n"
        "trap cleanup EXIT\n"
        "cp -- \"$zip_in\" \"$stage/update.zip\"\n"
        "actual_sha=$(/usr/bin/shasum -a 256 -- \"$stage/update.zip\" | /usr/bin/awk \"{print \\$1}\")\n"
        "if [ \"$actual_sha\" != \"$exp_sha\" ]; then exit %1; fi\n"
        "mkdir -p \"$stage/extracted\"\n"
        "/usr/bin/ditto -x -k -- \"$stage/update.zip\" \"$stage/extracted\"\n"
        "new_app=\"\"\n"
        "for candidate in \"$stage/extracted\"/*.app; do\n"
        "  if [ -d \"$candidate\" ] && [ -f \"$candidate/Contents/Info.plist\" ] && [ -d \"$candidate/Contents/MacOS\" ]; then\n"
        "    new_app=\"$candidate\"\n"
        "    break\n"
        "  fi\n"
        "done\n"
        "if [ -z \"$new_app\" ]; then exit 92; fi\n"
        "/usr/bin/xattr -dr com.apple.quarantine \"$new_app\" 2>/dev/null || true\n"
        "tx_dir=$(/usr/bin/mktemp -d \"${parent_dir}/.noza-update.XXXXXX\")\n"
        "chmod 700 \"$tx_dir\"\n"
        "/usr/bin/ditto -- \"$new_app\" \"$tx_dir/new.app\"\n"
        "candidate_lock=\"${parent_dir}/.noza-update.lock\"\n"
        "li=0\n"
        "while ! mkdir -- \"$candidate_lock\" 2>/dev/null; do\n"
        "  if [ -f \"$candidate_lock/pid\" ]; then\n"
        "    holder=$(cat -- \"$candidate_lock/pid\" 2>/dev/null || true)\n"
        "    if [ -n \"$holder\" ] && ! kill -0 \"$holder\" 2>/dev/null; then\n"
        "      rm -rf -- \"$candidate_lock\" 2>/dev/null || true\n"
        "      continue\n"
        "    fi\n"
        "  fi\n"
        "  li=$((li + 1))\n"
        "  if [ \"$li\" -ge 100 ]; then exit 94; fi\n"
        "  sleep 0.1\n"
        "done\n"
        "lock_dir=\"$candidate_lock\"\n"
        "printf '%s' \"$$\" > \"$lock_dir/pid\"\n"
        "if [ -e \"$dst_app\" ]; then mv -- \"$dst_app\" \"$tx_dir/old.app\"; fi\n"
        "if ! mv -- \"$tx_dir/new.app\" \"$dst_app\"; then\n"
        "  if [ -e \"$tx_dir/old.app\" ]; then\n"
        "    if ! mv -- \"$tx_dir/old.app\" \"$dst_app\"; then keep_tx=1; fi\n"
        "  fi\n"
        "  exit 93\n"
        "fi\n"
        "'\n"
        "parent_dir=$(/usr/bin/dirname -- \"$target_app\")\n"
        "rc=0\n"
        "if [ -w \"$parent_dir\" ] && { [ ! -e \"$target_app\" ] || [ -w \"$target_app\" ]; }; then\n"
        "  /bin/sh -eu -c \"$install_helper\" noza-mac-install \"$zip_path\" \"$expected_lower\" \"$target_app\" || rc=$?\n"
        "else\n"
        "  /usr/bin/osascript - \"$zip_path\" \"$expected_lower\" \"$target_app\" \"$install_helper\" <<'APPLESCRIPT' || rc=$?\n"
        "on run argv\n"
        "  set zipPath to item 1 of argv\n"
        "  set expectedSha to item 2 of argv\n"
        "  set dstApp to item 3 of argv\n"
        "  set helperScript to item 4 of argv\n"
        "  set cmd to \"/bin/sh -eu -c \" & quoted form of helperScript & \" noza-mac-root \" & quoted form of zipPath & \" \" & quoted form of expectedSha & \" \" & quoted form of dstApp\n"
        "  do shell script cmd with administrator privileges\n"
        "end run\n"
        "APPLESCRIPT\n"
        "fi\n"
        "if [ \"$rc\" -eq %1 ]; then\n"
        "  rm -f -- \"$zip_path\"\n"
        "  exit %1\n"
        "fi\n"
        "if [ \"$rc\" -ne 0 ]; then exit \"$rc\"; fi\n"
        "rm -f -- \"$zip_path\"\n"
        "if [ \"$do_relaunch\" = \"1\" ]; then\n"
        "  /usr/bin/open -n \"$target_app\"\n"
        "fi\n").arg(kInstallHashMismatch);
    return QStringList{
        QStringLiteral("-c"),
        script,
        QStringLiteral("noza-mac-update"),
        zipPath,
        sha256,
        targetAppPath,
        QString::number(waitPid),
        relaunch ? QStringLiteral("1") : QStringLiteral("0"),
    };
}

}
