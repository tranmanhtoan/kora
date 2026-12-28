#pragma once

#include "backup_plan.h"
#include "blob_store.h"
#include "seal.h"

#include <functional>

namespace Zalos::Core::Backup {

enum class Cause {
    None,
    Cancelled,
    Offline,
    Auth,
    ClockSkew,
    Quota,
    NoBucket,
    Store,
    Local,
    Database,
    KeyMissing,
    KeyChanged,
    KeyExists,
    KeyLost,
    WrongSecret,
    Damaged,
    ManifestUnreadable,
    NewerFormat,
    Conflict,
    NothingFound,
    NoFolder,
    ReadOnly,
    OtherBackup,
    SignInDenied,
    SignInTimedOut,
    SignInFailed,
};

struct Status {
    Cause cause{Cause::None};
    QString detail;

    bool ok() const { return cause == Cause::None; }
};

struct Vault {
    BlobStore& store;
    const SecretKey& master;
    QString temp;
    std::function<bool()> cancelled;
};

Status storeStatus(const StoreResult& result);
Status uploadSealed(const Vault& vault, ObjectKind kind, const QString& name, const QString& plainPath);
Status downloadSealed(const Vault& vault, ObjectKind kind, const QString& name, const QString& plainPath);
Status readManifest(const Vault& vault, const QString& machine, std::optional<Manifest>* manifest);
Status writeManifest(const Vault& vault, const Manifest& manifest);

struct PendingKey {
    QByteArray object;
    SecretKey master;
    SecretKey recovery;
};

Status fetchKeyObject(BlobStore& store, const QString& temp, QByteArray* object);
Status createKey(BlobStore& store, const QString& temp, const QString& passphrase, PassphraseCost cost,
                 PendingKey& pending, SecretKey* master, QString* recoveryText);
Status unlockKey(BlobStore& store, const QString& temp, const QString& passphrase, SecretKey* master);
Status recoverKey(BlobStore& store, const QString& temp, const QString& recoveryText, SecretKey* master);
Status changeKeyPassphrase(BlobStore& store, const QString& temp, const SecretKey& master, const QString& passphrase,
                           PassphraseCost cost);

}
