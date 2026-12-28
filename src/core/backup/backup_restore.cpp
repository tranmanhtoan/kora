#include "backup_restore.h"

#include "../db/sqlite_db.h"

#include <QDir>
#include <QFile>

namespace Zalos::Core::Backup {

namespace {

constexpr int kManifestReads = 3;

struct Collected {
    QStringList segments;
    int damaged{0};
    int machines{0};
    QSet<QString> damagedObjects;
    QSet<QString> intactObjects;
};

Status downloadMachine(const Vault& vault, const QString& machine, Collected* collected,
                       const std::function<void(double)>& progress) {
    std::optional<Manifest> manifest;
    for (int attempt = 1;; ++attempt) {
        Status status = readManifest(vault, machine, &manifest);
        if (status.cause == Cause::ManifestUnreadable || status.cause == Cause::NewerFormat) {
            ++collected->damaged;
            return {};
        }
        if (!status.ok() || !manifest) return status;
        QStringList segments;
        int damaged = 0;
        QSet<QString> broken;
        QSet<QString> intact;
        bool replaced = false;
        const QStringList objects = objectsOf(*manifest).values();
        for (qsizetype i = 0; i < objects.size(); ++i) {
            const QString path = QDir(vault.temp).filePath(QStringLiteral("segment-%1-%2").arg(machine, objects[i]));
            status = downloadSealed(vault, ObjectKind::Segment, machinePrefix(machine) + objects[i], path);
            if (status.cause == Cause::NothingFound && attempt < kManifestReads) {
                std::optional<Manifest> latest;
                const Status reread = readManifest(vault, machine, &latest);
                if (!reread.ok()) return reread;
                replaced = latest && latest->nonce != manifest->nonce;
                if (replaced) break;
            }
            if (status.cause == Cause::Damaged || status.cause == Cause::NothingFound
                || status.cause == Cause::NewerFormat) {
                ++damaged;
                if (status.cause != Cause::NewerFormat) broken.insert(objects[i]);
            } else if (!status.ok()) {
                return status;
            } else if (assemble({path}, {}, QDir(vault.temp).filePath(QStringLiteral("check"))).ok) {
                segments << path;
                intact.insert(objects[i]);
            } else {
                ++damaged;
            }
            if (progress) progress(double(i + 1) / double(objects.size()));
        }
        if (replaced) continue;
        collected->segments << segments;
        collected->damaged += damaged;
        collected->damagedObjects += broken;
        collected->intactObjects += intact;
        ++collected->machines;
        return {};
    }
}

bool slice(const QString& merged, const QString& directory, int rows, QStringList* slices) {
    const QDir dir(directory);
    const QString empty = dir.filePath(QStringLiteral("slice-empty"));
    if (!assemble({}, {}, empty).ok) return false;
    Db::Database source = Db::Database::open(merged, Db::OpenMode::ReadWrite);
    if (!source.isOpen()) return false;
    for (const char* table : {"message_tombstones", "conversations", "profiles", "read_points", "messages"}) {
        const QString name = QLatin1String(table);
        Db::Query last(source);
        if (!last.exec(QStringLiteral("SELECT coalesce(max(rowid), 0) FROM %1;").arg(name)) || !last.next()) return false;
        const qint64 end = last.int64At(0);
        last.finish();
        for (qint64 from = 0; from < end; from += rows) {
            const QString path = dir.filePath(QStringLiteral("slice-%1").arg(slices->size()));
            if (!QFile::copy(empty, path)) return false;
            Db::Database out = Db::Database::open(path, Db::OpenMode::ReadWrite);
            Db::Query q(out);
            if (!out.isOpen() || !q.prepare(QStringLiteral("ATTACH DATABASE ?1 AS merged;"))) return false;
            q.bindText(1, merged);
            if (!q.exec() || !out.transaction()) return false;
            q.prepare(QStringLiteral("INSERT INTO main.%1 SELECT * FROM merged.%1 WHERE rowid > ?1 AND rowid <= ?2;").arg(name));
            q.bindInt64(1, from);
            q.bindInt64(2, from + rows);
            if (!q.exec()) return false;
            const bool copied = q.numRowsAffected() > 0;
            if (name == QLatin1String("messages")
                && !q.exec(QStringLiteral("INSERT INTO main.reaction_events SELECT * FROM merged.reaction_events "
                                          "WHERE msg_id IN (SELECT id FROM main.messages);")))
                return false;
            q.finish();
            if (!out.commit()) return false;
            if (copied) slices->append(path);
            else {
                out.close();
                QFile::remove(path);
            }
        }
    }
    return true;
}

}

RestoreResult prepareRestore(const Vault& vault, const QSet<QString>& hidden, const std::function<void(double)>& progress,
                             int sliceRows) {
    RestoreResult result;
    QStringList listing;
    const StoreResult listed = vault.store.list(QStringLiteral("d/"), &listing);
    if (!listed.ok) {
        result.status = storeStatus(listed);
        return result;
    }
    QStringList machines;
    for (const QString& name : std::as_const(listing)) {
        const QString machine = machineOfManifest(name);
        if (!machine.isEmpty()) machines << machine;
    }
    Collected collected;
    for (qsizetype i = 0; i < machines.size(); ++i) {
        result.status = downloadMachine(vault, machines[i], &collected, [&](double part) {
            if (progress) progress((double(i) + part) / double(machines.size()));
        });
        if (!result.status.ok()) return result;
    }
    result.damaged = collected.damaged;
    result.machines = collected.machines;
    result.damagedObjects = collected.damagedObjects;
    result.intactObjects = collected.intactObjects;
    if (collected.segments.isEmpty()) {
        result.status = {collected.damaged ? Cause::Damaged : Cause::NothingFound, {}};
        return result;
    }
    if (vault.cancelled()) {
        result.status = {Cause::Cancelled, {}};
        return result;
    }
    const QString merged = QDir(vault.temp).filePath(QStringLiteral("merged"));
    const AssembleResult assembled = assemble(collected.segments, hidden, merged);
    if (!assembled.ok || !slice(merged, vault.temp, sliceRows, &result.slices)) {
        result.status = {Cause::Local, assembled.error};
        return result;
    }
    for (const QString& segment : std::as_const(collected.segments)) QFile::remove(segment);
    QFile::remove(merged);
    result.messages = assembled.messages;
    return result;
}

}
