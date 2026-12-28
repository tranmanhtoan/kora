#include "folder_store.h"

#include "store_http.h"
#include "app_identity.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QStorageInfo>
#include <QTemporaryFile>

#include <algorithm>

namespace Zalos::Core::Backup {

namespace {

constexpr qint64 kCopyChunk = 1024 * 1024;
constexpr qint64 kHeadroom = 1024 * 1024;
constexpr RetryPolicy kLockedRetry{4, 200, 10000};

}

QString backupFolderName() {
    return QStringLiteral(ZALOS_APP_NAME " backup");
}

QVector<SyncFolder> findSyncFolders() {
    QVector<SyncFolder> found;
    const auto add = [&found](const char* service, const QString& folder) {
        if (folder.isEmpty() || !QDir(folder).exists()) return;
        const QString proposed = QDir(QDir::cleanPath(folder)).filePath(backupFolderName());
        const bool known = std::any_of(found.cbegin(), found.cend(), [&proposed](const SyncFolder& other) {
            return other.path.compare(proposed, Qt::CaseInsensitive) == 0;
        });
        if (!known) found.append({QLatin1String(service), proposed});
    };
    for (const char* variable : {"OneDriveConsumer", "OneDriveCommercial", "OneDrive"})
        add("onedrive", qEnvironmentVariable(variable));
    const auto addDrive = [&add](const QDir& root) {
        add("drive", root.filePath(QStringLiteral("My Drive")));
        add("drive", root.filePath(QStringLiteral("Drive của tôi")));
    };
    const QList<QStorageInfo> volumes = QStorageInfo::mountedVolumes();
    for (const QStorageInfo& volume : volumes) {
        if (volume.name() == QLatin1String("Google Drive")) addDrive(QDir(volume.rootPath()));
    }
    addDrive(QDir::home());
    return found;
}

FolderStore::FolderStore(const QString& folder, const QString& account, std::function<bool()> cancelled)
    : m_folder(folder.isEmpty() ? QString() : QDir::cleanPath(folder)),
      m_root(account.isEmpty() ? m_folder : QDir(m_folder).filePath(account)),
      m_cancelled(std::move(cancelled)) {}

StoreResult FolderStore::put(const QString& name, const QString& sourcePath) {
    return write(name, sourcePath, false);
}

StoreResult FolderStore::putIfAbsent(const QString& name, const QString& sourcePath) {
    return write(name, sourcePath, true);
}

StoreResult FolderStore::get(const QString& name, const QString& destPath) {
    const StoreResult ready = check(name);
    if (!ready.ok) return ready;
    QFile source(path(name));
    if (!source.exists()) return storeFailure(StoreError::NotFound, QStringLiteral("NoSuchKey"));
    if (!source.open(QIODevice::ReadOnly)) return storeFailure(StoreError::Network, QStringLiteral("FileUnavailable"), true);
    QSaveFile file(destPath);
    if (!file.open(QIODevice::WriteOnly)) return storeFailure(StoreError::Other, QStringLiteral("LocalWriteFailed"));
    QByteArray chunk(kCopyChunk, Qt::Uninitialized);
    for (;;) {
        if (cancelled()) return storeCancelled();
        const qint64 read = source.read(chunk.data(), chunk.size());
        if (read < 0) return storeFailure(StoreError::Network, QStringLiteral("FileUnavailable"), true);
        if (read == 0) break;
        if (file.write(chunk.constData(), read) != read)
            return storeFailure(StoreError::Other, QStringLiteral("LocalWriteFailed"));
    }
    if (!file.commit()) return storeFailure(StoreError::Other, QStringLiteral("LocalWriteFailed"));
    return storeSuccess();
}

StoreResult FolderStore::remove(const QString& name) {
    const StoreResult ready = check(name);
    if (!ready.ok) return ready;
    const QString target = path(name);
    if (!QFile::exists(target) || QFile::remove(target)) return storeSuccess();
    return failedWrite(0);
}

StoreResult FolderStore::list(const QString& prefix, QStringList* names) {
    names->clear();
    const StoreResult ready = folderReady();
    if (!ready.ok) return ready;
    const qsizetype slash = prefix.lastIndexOf(QLatin1Char('/'));
    const QDir root(m_root);
    QDirIterator it(slash < 0 ? m_root : root.filePath(prefix.left(slash)), QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        if (cancelled()) return storeCancelled();
        const QString name = root.relativeFilePath(it.next());
        if (name.startsWith(prefix)) names->append(name);
    }
    return storeSuccess();
}

StoreResult FolderStore::check(const QString& name) const {
    if (!isValidObjectName(name) || name.contains(QLatin1Char('\\')) || name.contains(QLatin1Char(':')))
        return storeFailure(StoreError::Other, QStringLiteral("InvalidName"));
    return folderReady();
}

StoreResult FolderStore::folderReady() const {
    if (m_folder.isEmpty() || !QDir(m_folder).exists())
        return storeFailure(StoreError::Other, QStringLiteral("FolderMissing"));
    return storeSuccess();
}

StoreResult FolderStore::write(const QString& name, const QString& sourcePath, bool createOnly) {
    return retryStore(kLockedRetry, m_cancelled, [&](int*) { return writeOnce(name, sourcePath, createOnly); });
}

StoreResult FolderStore::writeOnce(const QString& name, const QString& sourcePath, bool createOnly) const {
    const StoreResult ready = check(name);
    if (!ready.ok) return ready;
    QFile source(sourcePath);
    if (!source.open(QIODevice::ReadOnly)) return storeFailure(StoreError::Other, QStringLiteral("LocalReadFailed"));
    const QString target = path(name);
    const StoreResult taken = storeFailure(StoreError::PreconditionFailed, QStringLiteral("PreconditionFailed"));
    if (createOnly && QFile::exists(target)) return taken;
    if (!QDir().mkpath(QFileInfo(target).absolutePath())) return failedWrite(source.size());

    const QString written = createOnly
        ? target + QLatin1Char('.') + QString::number(QRandomGenerator::system()->generate64(), 16) + QStringLiteral(".part")
        : target;
    QSaveFile file(written);
    if (!file.open(QIODevice::WriteOnly)) return failedWrite(source.size());
    QByteArray chunk(kCopyChunk, Qt::Uninitialized);
    for (;;) {
        if (cancelled()) return storeCancelled();
        const qint64 read = source.read(chunk.data(), chunk.size());
        if (read < 0) return storeFailure(StoreError::Other, QStringLiteral("LocalReadFailed"));
        if (read == 0) break;
        if (file.write(chunk.constData(), read) != read) return failedWrite(source.size());
    }
    if (!file.commit()) return failedWrite(source.size());
    if (createOnly && !QDir().rename(written, target)) {
        QFile::remove(written);
        return QFile::exists(target) ? taken : failedWrite(source.size());
    }
    return storeSuccess();
}

StoreResult FolderStore::failedWrite(qint64 size) const {
    const StoreResult ready = folderReady();
    if (!ready.ok) return ready;
    const qint64 free = QStorageInfo(m_folder).bytesAvailable();
    if (free >= 0 && free < size + kHeadroom) return storeFailure(StoreError::Quota, QStringLiteral("DiskFull"));
    QTemporaryFile probe(QDir(m_folder).filePath(QStringLiteral(".write-test-XXXXXX")));
    if (!probe.open()) return storeFailure(StoreError::Other, QStringLiteral("ReadOnly"));
    return storeFailure(StoreError::Other, QStringLiteral("FolderWriteFailed"), true);
}

QString FolderStore::path(const QString& name) const {
    return QDir(m_root).filePath(name);
}

bool FolderStore::cancelled() const {
    return m_cancelled && m_cancelled();
}

}
