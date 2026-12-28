#include "backup_objects.h"

#include <QDir>
#include <QFile>

#include <cstring>

namespace Zalos::Core::Backup {

namespace {

const QString kKeyName = QStringLiteral("key");

QString scratch(const QString& temp, const char* name) {
    return QDir(temp).filePath(QLatin1String(name));
}

bool writeAll(const QString& path, const QByteArray& content) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return file.write(content) == content.size() && file.flush();
}

Status sealStatus(SealResult result) {
    switch (result) {
    case SealResult::Ok: return {};
    case SealResult::Corrupted:
    case SealResult::TooLarge: return {Cause::Damaged, {}};
    case SealResult::Unsupported: return {Cause::NewerFormat, {}};
    case SealResult::WrongKey: return {Cause::WrongSecret, {}};
    default: return {Cause::Local, {}};
    }
}

SecretKey copyOf(const SecretKey& key) {
    SecretKey copy = SecretKey::allocate();
    if (copy) std::memcpy(copy.data(), key.data(), SecretKey::kSize);
    return copy;
}

Status reusableMaster(BlobStore& store, const QString& temp, const SecretKey& master, SecretKey* chosen) {
    QStringList existing;
    const StoreResult listed = store.list(QStringLiteral("d/"), &existing);
    if (!listed.ok) return storeStatus(listed);
    if (existing.isEmpty()) {
        *chosen = SecretKey::generate();
        return {};
    }
    if (!master) return {Cause::KeyLost, {}};
    bool manifests = false;
    for (const QString& name : std::as_const(existing)) {
        if (machineOfManifest(name).isEmpty()) continue;
        manifests = true;
        const Status status = downloadSealed({store, master, temp, [] { return false; }}, ObjectKind::Manifest, name,
                                             scratch(temp, "manifest"));
        if (status.ok()) {
            manifests = false;
            break;
        }
        if (status.cause != Cause::Damaged && status.cause != Cause::NothingFound && status.cause != Cause::NewerFormat)
            return status;
    }
    if (manifests) return {Cause::KeyLost, {}};
    *chosen = copyOf(master);
    return {};
}

Status existingKey(BlobStore& store, const QString& temp, QByteArray* object) {
    const Status status = fetchKeyObject(store, temp, object);
    return status.ok() && object->isEmpty() ? Status{Cause::KeyMissing, {}} : status;
}

}

Status storeStatus(const StoreResult& result) {
    if (result.ok) return {};
    Cause cause = Cause::Store;
    switch (result.category) {
    case StoreError::Auth: cause = Cause::Auth; break;
    case StoreError::ClockSkew: cause = Cause::ClockSkew; break;
    case StoreError::Quota: cause = Cause::Quota; break;
    case StoreError::Network: cause = Cause::Offline; break;
    default:
        if (result.error == QLatin1String("NoSuchBucket")) cause = Cause::NoBucket;
        if (result.error == QLatin1String("Cancelled")) cause = Cause::Cancelled;
        if (result.error == QLatin1String("FolderMissing")) cause = Cause::NoFolder;
        if (result.error == QLatin1String("ReadOnly")) cause = Cause::ReadOnly;
    }
    return {cause, result.error};
}

Status uploadSealed(const Vault& vault, ObjectKind kind, const QString& name, const QString& plainPath) {
    if (vault.cancelled()) return {Cause::Cancelled, {}};
    const QString sealed = scratch(vault.temp, "upload");
    const Status status = sealStatus(sealFile(vault.master, kind, name, plainPath, sealed));
    if (!status.ok()) return {Cause::Local, {}};
    const StoreResult result = vault.store.put(name, sealed);
    QFile::remove(sealed);
    if (vault.cancelled()) return {Cause::Cancelled, {}};
    return storeStatus(result);
}

Status downloadSealed(const Vault& vault, ObjectKind kind, const QString& name, const QString& plainPath) {
    if (vault.cancelled()) return {Cause::Cancelled, {}};
    const QString sealed = scratch(vault.temp, "download");
    const StoreResult result = vault.store.get(name, sealed);
    if (vault.cancelled()) return {Cause::Cancelled, {}};
    if (!result.ok)
        return result.category == StoreError::NotFound ? Status{Cause::NothingFound, result.error} : storeStatus(result);
    const Status status = sealStatus(openFile(vault.master, kind, name, sealed, plainPath));
    QFile::remove(sealed);
    return status.cause == Cause::WrongSecret ? Status{Cause::Damaged, {}} : status;
}

Status readManifest(const Vault& vault, const QString& machine, std::optional<Manifest>* manifest) {
    manifest->reset();
    const QString plain = scratch(vault.temp, "manifest");
    const Status status = downloadSealed(vault, ObjectKind::Manifest, manifestName(machine), plain);
    if (status.cause == Cause::NothingFound) return {};
    if (status.cause == Cause::Damaged) return {Cause::ManifestUnreadable, {}};
    if (!status.ok()) return status;
    QFile file(plain);
    if (!file.open(QIODevice::ReadOnly)) return {Cause::Local, {}};
    Manifest parsed;
    const ManifestParse result = parseManifest(file.readAll(), &parsed);
    if (result == ManifestParse::Newer) return {Cause::NewerFormat, {}};
    if (result != ManifestParse::Ok || parsed.machine != machine) return {Cause::ManifestUnreadable, {}};
    *manifest = parsed;
    return {};
}

Status writeManifest(const Vault& vault, const Manifest& manifest) {
    const QString plain = scratch(vault.temp, "manifest");
    if (!writeAll(plain, encodeManifest(manifest))) return {Cause::Local, {}};
    return uploadSealed(vault, ObjectKind::Manifest, manifestName(manifest.machine), plain);
}

Status fetchKeyObject(BlobStore& store, const QString& temp, QByteArray* object) {
    object->clear();
    const QString path = scratch(temp, "key");
    const StoreResult result = store.get(kKeyName, path);
    if (!result.ok) return result.category == StoreError::NotFound ? Status{} : storeStatus(result);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {Cause::Local, {}};
    *object = file.readAll();
    return object->isEmpty() ? Status{Cause::Damaged, {}} : Status{};
}

Status createKey(BlobStore& store, const QString& temp, const QString& passphrase, PassphraseCost cost,
                 PendingKey& pending, SecretKey* master, QString* recoveryText) {
    recoveryText->clear();
    QByteArray stored;
    Status status = fetchKeyObject(store, temp, &stored);
    if (!status.ok()) return status;
    StoreResult put;
    put.ok = true;
    if (stored.isEmpty()) {
        SecretKey chosen;
        status = reusableMaster(store, temp, *master, &chosen);
        if (!status.ok()) return status;
        pending = {{}, std::move(chosen), SecretKey::generate()};
        QByteArray object;
        if (createKeyObject(pending.master, passphrase, pending.recovery, &object, cost) != SealResult::Ok)
            return {Cause::Local, {}};
        SecretKey check;
        const QString path = scratch(temp, "key-new");
        if (unlockWithPassphrase(object, passphrase, &check) != SealResult::Ok || !writeAll(path, object))
            return {Cause::Local, {}};
        pending.object = object;
        put = store.putIfAbsent(kKeyName, path);
        if (!put.ok && (put.error == QLatin1String("NotImplemented") || put.error == QLatin1String("HTTP 501")))
            put = store.put(kKeyName, path);
        status = fetchKeyObject(store, temp, &stored);
        if (!status.ok()) return status;
        if (stored.isEmpty()) return put.ok ? Status{Cause::Store, {}} : storeStatus(put);
    }
    const bool ours = stored == pending.object;
    SecretKey opened;
    const SealResult unlocked = unlockWithPassphrase(stored, passphrase, &opened);
    if (ours && unlocked == SealResult::Ok) {
        *recoveryText = formatRecoveryKey(pending.recovery);
        pending = {};
    } else if (unlocked != SealResult::Ok) {
        return {Cause::KeyExists, {}};
    }
    *master = std::move(opened);
    return {};
}

Status unlockKey(BlobStore& store, const QString& temp, const QString& passphrase, SecretKey* master) {
    QByteArray object;
    const Status status = existingKey(store, temp, &object);
    return status.ok() ? sealStatus(unlockWithPassphrase(object, passphrase, master)) : status;
}

Status recoverKey(BlobStore& store, const QString& temp, const QString& recoveryText, SecretKey* master) {
    SecretKey recovery;
    if (parseRecoveryKey(recoveryText, &recovery) != SealResult::Ok) return {Cause::WrongSecret, {}};
    QByteArray object;
    const Status status = existingKey(store, temp, &object);
    return status.ok() ? sealStatus(unlockWithRecoveryKey(object, recovery, master)) : status;
}

Status changeKeyPassphrase(BlobStore& store, const QString& temp, const SecretKey& master, const QString& passphrase,
                           PassphraseCost cost) {
    QByteArray object;
    const Status status = existingKey(store, temp, &object);
    if (!status.ok()) return status;
    QByteArray changed;
    const SealResult result = changePassphrase(object, master, passphrase, &changed, cost);
    if (result == SealResult::WrongKey) return {Cause::KeyChanged, {}};
    if (result != SealResult::Ok) return sealStatus(result);
    SecretKey check;
    const QString path = scratch(temp, "key-new");
    if (unlockWithPassphrase(changed, passphrase, &check) != SealResult::Ok || !writeAll(path, changed))
        return {Cause::Local, {}};
    return storeStatus(store.put(kKeyName, path));
}

}
