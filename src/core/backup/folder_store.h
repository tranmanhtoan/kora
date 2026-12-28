#pragma once

#include "blob_store.h"

#include <QVector>

#include <functional>

namespace Zalos::Core::Backup {

struct SyncFolder {
    QString service;
    QString path;
};

QString backupFolderName();
QVector<SyncFolder> findSyncFolders();

class FolderStore : public BlobStore {
public:
    FolderStore(const QString& folder, const QString& account, std::function<bool()> cancelled = {});

    StoreResult put(const QString& name, const QString& sourcePath) override;
    StoreResult putIfAbsent(const QString& name, const QString& sourcePath) override;
    StoreResult get(const QString& name, const QString& destPath) override;
    StoreResult remove(const QString& name) override;
    StoreResult list(const QString& prefix, QStringList* names) override;
    bool delayedSync() const override { return true; }

private:
    StoreResult check(const QString& name) const;
    StoreResult folderReady() const;
    StoreResult write(const QString& name, const QString& sourcePath, bool createOnly);
    StoreResult writeOnce(const QString& name, const QString& sourcePath, bool createOnly) const;
    StoreResult failedWrite(qint64 size) const;
    QString path(const QString& name) const;
    bool cancelled() const;

    QString m_folder;
    QString m_root;
    std::function<bool()> m_cancelled;
};

}
