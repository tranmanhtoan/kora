#include "backup_media.h"

#include "../db/sqlite_db.h"
#include "../offline/media_archive.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>

namespace Zalos::Core::Backup {

using Offline::MediaArchive;

namespace {

Status listedByOthers(const Vault& vault, const QString& machine, std::optional<QSet<QString>>* listed) {
    listed->reset();
    QStringList names;
    const StoreResult result = vault.store.list(QStringLiteral("d/"), &names);
    if (!result.ok) return storeStatus(result);
    const bool delayed = vault.store.delayedSync();
    const QString own = machinePrefix(machine);
    if (delayed && std::any_of(names.cbegin(), names.cend(), [&own](const QString& name) { return !name.startsWith(own); }))
        return {};
    QSet<QString> hashes;
    for (const QString& name : std::as_const(names)) {
        const QString other = machineOfManifest(name);
        if (other.isEmpty() || other == machine) continue;
        std::optional<Manifest> manifest;
        const Status status = readManifest(vault, other, &manifest);
        if (status.cause == Cause::ManifestUnreadable || status.cause == Cause::NewerFormat) return {};
        if (!status.ok()) return status;
        if (!manifest || (manifest->version < kManifestVersion && !manifest->months.isEmpty())) return {};
        if (!manifest->media) continue;
        std::optional<QSet<QString>> theirs;
        const Status read = readMediaList(vault, other, *manifest->media, &theirs);
        if (!read.ok() || !theirs) return read;
        hashes += *theirs;
    }
    *listed = hashes;
    return {};
}

Db::Database openMessages(const QString& dbPath) {
    Db::Database db = Db::Database::open(dbPath, Db::OpenMode::ReadWrite);
    if (db.isOpen() && !db.exec(QStringLiteral("PRAGMA query_only = ON;"))) db.close();
    return db;
}

MediaMessage mediaMessage(const Db::Query& row, const QString& url) {
    const QString type = row.textAt(3);
    MediaMessage message{row.textAt(0), row.textAt(1), row.textAt(2), {}, {}, row.int64At(5)};
    if (type == QLatin1String("voice")) {
        message.kind = QStringLiteral("voice");
    } else if (type == QLatin1String("file")) {
        message.kind = QStringLiteral("files");
        message.fileName = row.textAt(4);
    } else if (type == QLatin1String("video") && row.textAt(6) == url) {
        message.kind = QStringLiteral("videos");
        message.fileName = row.textAt(4);
    } else {
        message.kind = QStringLiteral("photos");
    }
    return message;
}

}

QByteArray encodeMediaList(const QSet<QString>& hashes) {
    QStringList sorted = hashes.values();
    sorted.sort();
    return QJsonDocument(QJsonArray::fromStringList(sorted)).toJson(QJsonDocument::Compact);
}

std::optional<QSet<QString>> parseMediaList(const QByteArray& json) {
    const QJsonDocument document = QJsonDocument::fromJson(json);
    if (!document.isArray()) return std::nullopt;
    QSet<QString> hashes;
    const QJsonArray rows = document.array();
    for (const QJsonValue& row : rows) {
        if (row.toString().isEmpty()) return std::nullopt;
        hashes.insert(row.toString());
    }
    return hashes;
}

QVector<MediaFile> archivedMedia(const QString& indexPath, const QString& directory) {
    QVector<MediaFile> files;
    if (indexPath.isEmpty() || !QFileInfo::exists(indexPath)) return files;
    const Db::Database db = Db::Database::open(indexPath, Db::OpenMode::ReadOnly, 5000);
    Db::Query q(db);
    if (!db.isOpen() || !q.exec(QStringLiteral("SELECT url_hash, local_path, size_bytes FROM media_items "
                                               "ORDER BY msg_ts DESC, url_hash;")))
        return files;
    while (q.next()) files.append({q.textAt(0), QDir(directory).absoluteFilePath(q.textAt(1)), q.int64At(2)});
    return files;
}

MediaPlan planUploads(const QVector<MediaFile>& files, const QSet<QString>& wanted, qint64 maxBytes) {
    MediaPlan plan;
    for (const MediaFile& file : files) {
        if (!wanted.contains(file.hash)) continue;
        const QFileInfo info(file.path);
        if (!info.isFile() || (file.size > 0 && info.size() != file.size)) continue;
        if (info.size() > maxBytes) ++plan.skipped;
        else plan.uploads.append({file.hash, file.path, info.size()});
    }
    return plan;
}

QSet<QString> deletableMedia(const QSet<QString>& released, const QSet<QString>& usedHere,
                             const std::optional<QSet<QString>>& listedElsewhere) {
    if (!listedElsewhere) return {};
    QSet<QString> out = released;
    out.subtract(usedHere);
    out.subtract(*listedElsewhere);
    return out;
}

QSet<QString> localMediaHashes(const QString& dbPath, const QSet<QString>& hidden) {
    QSet<QString> hashes;
    const Db::Database db = openMessages(dbPath);
    Db::Query q(db);
    q.prepare(QStringLiteral(
        "SELECT conv_id, coalesce(media_url, ''), coalesce(href, '') FROM messages "
        "WHERE message_type IN ('image', 'video', 'voice', 'file') AND coalesce(is_recalled, 0) = 0 "
        "AND (coalesce(expire_on, 0) <= 0 OR expire_on > ?1);"));
    q.bindInt64(1, QDateTime::currentMSecsSinceEpoch());
    if (!q.exec()) return hashes;
    while (q.next()) {
        if (hidden.contains(q.textAt(0))) continue;
        for (const QString& url : {q.textAt(1), q.textAt(2)}) {
            if (url.startsWith(QLatin1String("http"))) hashes.insert(MediaArchive::urlHashOf(url));
        }
    }
    return hashes;
}

QHash<QString, MediaMessage> messagesWithMedia(const QString& dbPath, const QString& indexPath,
                                               const QStringList& urls) {
    const QString select = QStringLiteral(
        "SELECT conv_id, id, coalesce(cli_msg_id, ''), message_type, coalesce(text, ''), ts, coalesce(href, ''), "
        "coalesce(media_url, '') FROM messages WHERE message_type IN ('image', 'video', 'voice', 'file') "
        "AND coalesce(is_recalled, 0) = 0 AND coalesce(expire_on, 0) <= 0");
    QHash<QString, MediaMessage> found;
    QSet<QString> missing(urls.begin(), urls.end());
    const Db::Database db = openMessages(dbPath);
    if (QFileInfo::exists(indexPath)) {
        const Db::Database index = Db::Database::open(indexPath, Db::OpenMode::ReadOnly, 5000);
        Db::Query ref(index);
        Db::Query row(db);
        if (ref.prepare(QStringLiteral("SELECT msg FROM media_refs WHERE hash = ?1;"))
            && row.prepare(select + QStringLiteral(" AND id = ?1;"))) {
            for (const QString& url : urls) {
                ref.bindText(1, MediaArchive::urlHashOf(url));
                if (!ref.exec()) continue;
                while (missing.contains(url) && ref.next()) {
                    row.bindText(1, ref.textAt(0));
                    if (!row.exec() || !row.next() || (row.textAt(6) != url && row.textAt(7) != url)) continue;
                    found.insert(url, mediaMessage(row, url));
                    missing.remove(url);
                }
            }
        }
    }
    if (missing.isEmpty()) return found;
    Db::Query scan(db);
    if (!scan.exec(select)) return found;
    while (!missing.isEmpty() && scan.next()) {
        for (const QString& url : {scan.textAt(6), scan.textAt(7)}) {
            if (missing.remove(url)) found.insert(url, mediaMessage(scan, url));
        }
    }
    return found;
}

Status readMediaList(const Vault& vault, const QString& machine, const MediaList& list,
                     std::optional<QSet<QString>>* hashes) {
    hashes->reset();
    const QString plain = QDir(vault.temp).filePath(QStringLiteral("media-list"));
    const Status status = downloadSealed(vault, ObjectKind::Segment, machinePrefix(machine) + list.object, plain);
    if (status.cause == Cause::Damaged || status.cause == Cause::NothingFound || status.cause == Cause::NewerFormat)
        return {};
    if (!status.ok()) return status;
    QFile file(plain);
    if (!file.open(QIODevice::ReadOnly)) return {Cause::Local, {}};
    *hashes = parseMediaList(file.readAll());
    return {};
}

Status sweepMedia(const Vault& vault, const QString& machine, const QSet<QString>& released, QSet<QString>* settled) {
    settled->clear();
    if (released.isEmpty()) return {};
    std::optional<QSet<QString>> listed;
    const Status status = listedByOthers(vault, machine, &listed);
    if (!status.ok() || !listed) return status;
    *settled = released;
    settled->intersect(*listed);
    const QSet<QString> unused = deletableMedia(released, {}, listed);
    for (const QString& hash : unused) {
        if (vault.cancelled()) return {Cause::Cancelled, {}};
        const StoreResult removed = vault.store.remove(mediaObjectName(vault.master, hash));
        if (!removed.ok && removed.category != StoreError::NotFound) return storeStatus(removed);
        settled->insert(hash);
    }
    return {};
}

}
