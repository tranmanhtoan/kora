#pragma once

#include <QString>
#include <QStringList>

namespace Zalos::Core::Backup {

enum class StoreError { None, Auth, ClockSkew, Quota, NotFound, Network, PreconditionFailed, Other };

struct StoreResult {
    bool ok{false};
    bool retryable{false};
    QString error;
    StoreError category{StoreError::None};
};

class BlobStore {
public:
    virtual ~BlobStore() = default;
    virtual StoreResult put(const QString& name, const QString& sourcePath) = 0;
    virtual StoreResult putIfAbsent(const QString& name, const QString& sourcePath) = 0;
    virtual StoreResult get(const QString& name, const QString& destPath) = 0;
    virtual StoreResult remove(const QString& name) = 0;
    virtual StoreResult list(const QString& prefix, QStringList* names) = 0;
    virtual bool delayedSync() const { return false; }
};

}
