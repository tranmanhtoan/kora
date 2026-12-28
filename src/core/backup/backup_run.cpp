#include "backup_run.h"

#include "backup_index.h"
#include "backup_media.h"
#include "../offline/offline_store.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QRegularExpression>

#include <algorithm>
#include <climits>

namespace Zalos::Core::Backup {

using Offline::ZaloOfflineStore;

namespace {

const QString kAux = QLatin1String(ZaloOfflineStore::kBackupAuxMonth);

struct LocalView {
    QString epoch;
    QStringList months;
};

bool applyHidden(AccountState& state, const QString& dbPath, const QSet<QString>& hidden) {
    const QSet<QString> added = hidden - state.hidden;
    const QSet<QString> removed = state.hidden - hidden;
    if (added.isEmpty() && removed.isEmpty()) return false;
    if (!added.isEmpty() && !markThreads(dbPath, added, true)) return false;
    if (!removed.isEmpty() && !markThreads(dbPath, removed, false)) return false;
    state.hidden = hidden;
    return true;
}

bool readLocal(const QString& dbPath, const QString& ownerUid, LocalView* local) {
    Db::Database db = Db::Database::open(dbPath, Db::OpenMode::ReadWrite);
    if (!db.isOpen() || !db.exec(QStringLiteral("PRAGMA query_only = ON;"))) return false;
    Db::Query q(db);
    q.prepare(QStringLiteral("SELECT e.value FROM meta b, meta e WHERE b.key = 'backup_owner' AND e.key = 'backup_epoch' "
                             "AND b.value = ?1;"));
    q.bindText(1, ownerUid);
    if (!q.exec() || !q.next()) return false;
    local->epoch = q.textAt(0);
    q.finish();
    if (!q.exec(QStringLiteral("SELECT DISTINCT %1 FROM messages;")
                    .arg(ZaloOfflineStore::backupMonthSql(QStringLiteral("ts")))))
        return false;
    while (q.next()) local->months << q.textAt(0);
    return q.lastErrorText().isEmpty();
}

bool finishAssembled(const QString& path, const QStringList& stubIds, bool month, int* rows) {
    Db::Database db = Db::Database::open(path, Db::OpenMode::ReadWrite);
    if (!db.isOpen() || !db.exec(QStringLiteral("PRAGMA secure_delete = ON;"))) return false;
    Db::Query q(db);
    if (month) {
        for (const QString& id : stubIds) {
            q.prepare(QStringLiteral("DELETE FROM messages WHERE id = ?1;"));
            q.bindText(1, id);
            if (!q.exec()) return false;
        }
        for (const char* table : {"conversations", "profiles", "read_points", "message_tombstones"}) {
            if (!q.exec(QStringLiteral("DELETE FROM %1;").arg(QLatin1String(table)))) return false;
        }
    }
    const QString count = month ? QStringLiteral("SELECT count(*) FROM messages;")
                                : QStringLiteral("SELECT (SELECT count(*) FROM conversations) + (SELECT count(*) FROM profiles) "
                                                 "+ (SELECT count(*) FROM read_points) + (SELECT count(*) FROM message_tombstones);");
    if (!q.exec(count) || !q.next()) return false;
    *rows = static_cast<int>(q.int64At(0));
    q.finish();
    return q.exec(QStringLiteral("VACUUM;"));
}

QStringList messageIds(const QString& path) {
    QStringList ids;
    Db::Database db = Db::Database::open(path, Db::OpenMode::ReadWrite);
    Db::Query q(db);
    if (!db.isOpen() || !q.exec(QStringLiteral("SELECT id FROM messages;"))) return ids;
    while (q.next()) ids << q.textAt(0);
    return ids;
}

class Run {
public:
    Run(const Vault& vault, AccountState& state, const RunInput& input)
        : m_vault(vault), m_state(state), m_input(input), m_index(indexPath(input.directory)) {}

    RunResult execute() {
        m_result.status = steps();
        if (m_result.status.ok() && m_result.losses.isEmpty()) m_result.media = media();
        m_result.damaged = static_cast<int>(m_state.damaged.size());
        return m_result;
    }

private:
    struct Export {
        QString month;
        QString path;
        ExportResult result;
    };

    Status steps() {
        if (!m_index.isOpen()) return {Cause::Local, {}};
        QByteArray key;
        Status status = fetchKeyObject(m_vault.store, m_vault.temp, &key);
        if (!status.ok()) return status;
        if (key.isEmpty()) return {Cause::KeyMissing, {}};
        if (checkKeyMaster(key, m_vault.master) != SealResult::Ok) return {Cause::KeyChanged, {}};
        status = loadManifest();
        if (!status.ok()) return status;

        LocalView local;
        const QJsonArray kept = keptTombstones(m_input.directory);
        if (!kept.isEmpty() && !addTombstones(m_input.dbPath, m_input.ownerUid, kept)) return {Cause::Database, {}};
        applyHidden(m_state, m_input.dbPath, m_input.hidden);
        m_result.marks = dirtyMarks(m_input.dbPath);
        if (!readLocal(m_input.dbPath, m_input.ownerUid, &local)) return {Cause::Database, {}};
        m_epoch = local.epoch;
        m_changed = demoteOtherEpochs(m_manifest, m_epoch) || m_changed;

        m_auxPath = temp("export-aux");
        const ExportResult aux = exportAux(m_input.dbPath, m_input.ownerUid, m_input.hidden, m_auxPath);
        if (!aux.ok || aux.epoch != m_epoch) return {Cause::Database, aux.error};

        status = completeIndex();
        if (!status.ok()) return status;
        const QSet<QString> held = settleDeletedChats();

        QVector<Export> exports;
        status = exportMonths(local, held, &exports);
        if (!status.ok() || !m_result.losses.isEmpty()) return status;
        if (m_vault.cancelled()) return {Cause::Cancelled, {}};

        status = uploadMonths(exports);
        if (!status.ok()) return status;
        status = uploadAux(aux, held, !kept.isEmpty());
        if (!status.ok()) return status;
        status = rewriteStale();
        if (!status.ok()) return status;
        status = dropCoveredBases();
        if (!status.ok()) return status;
        status = listMedia();
        if (!status.ok()) return status;
        status = publish();
        if (!status.ok()) return status;
        if (m_auxUploaded && !kept.isEmpty() && !dropTombstones(m_input.directory, kept)) return {Cause::Local, {}};
        settle(exports, aux);
        m_state.damaged &= objectsOf(m_manifest);
        status = save();
        if (!status.ok()) return status;
        status = collect();
        m_index.keepOnly(objectsOf(m_manifest));
        if (!status.ok()) {
            save();
            return status;
        }

        m_state.messages = m_index.messageCount();
        m_state.nextExpiry = m_index.nextExpiry();
        m_state.lastSuccess = QDateTime::currentMSecsSinceEpoch();
        return save();
    }

    QString temp(const QString& name) const { return QDir(m_vault.temp).filePath(name); }

    Status save() const {
        return saveState(m_input.directory, m_state) ? Status{} : Status{Cause::Local, {}};
    }

    Status loadManifest() {
        std::optional<Manifest> remote;
        const Status status = readManifest(m_vault, m_state.machine, &remote);
        if (!status.ok()) return status;
        if (!writtenByThisMachine(remote, m_state.writer)) {
            takeNewMachine(m_state);
            remote.reset();
        }
        if (!remote) m_state.mediaChecked = 0;
        if (remote) {
            m_manifest = *remote;
            m_changed = remote->version < kManifestVersion;
            m_state.writer = {remote->seq, remote->nonce, 0, {}};
        }
        m_manifest.machine = m_state.machine;
        return save();
    }

    Status completeIndex() {
        const QSet<QString> objects = objectsOf(m_manifest);
        if (!m_index.keepOnly(objects)) return {Cause::Local, {}};
        const QString path = temp("indexing");
        for (const QString& object : objects) {
            if (m_index.contains(object) || m_state.damaged.contains(object)) continue;
            const Status status =
                downloadSealed(m_vault, ObjectKind::Segment, machinePrefix(m_state.machine) + object, path);
            if (status.cause == Cause::Damaged || status.cause == Cause::NothingFound) {
                m_state.damaged.insert(object);
                continue;
            }
            if (!status.ok()) return status;
            if (!m_index.add(object, path, {})) return {Cause::Local, {}};
        }
        return {};
    }

    static bool refersTo(const MonthEntry& entry, const QSet<QString>& objects) {
        if (entry.current && objects.contains(entry.current->object)) return true;
        return std::any_of(entry.bases.begin(), entry.bases.end(),
                           [&objects](const ObjectRef& base) { return objects.contains(base.object); });
    }

    QSet<QString> settleDeletedChats() {
        QStringList forgotten;
        QSet<QString> held;
        QSet<QString> kept;
        const QStringList deleted = deletedChats(m_input.dbPath);
        for (const QString& id : deleted) {
            const QSet<QString> objects = m_index.objectsWith(id);
            const bool backedUp = std::any_of(m_manifest.months.cbegin(), m_manifest.months.cend(),
                                              [&objects](const MonthEntry& entry) { return refersTo(entry, objects); });
            const bool keep = m_state.keep.contains(id);
            if (!backedUp) {
                forgotten << id;
                continue;
            }
            if (!keep) ++m_result.waitingChats;
            for (auto it = m_manifest.months.begin(); it != m_manifest.months.end(); ++it) {
                if (!it->current || !objects.contains(it->current->object)) continue;
                if (keep) m_changed = demoteCurrent(*it) || m_changed;
                else held.insert(it.key());
            }
            if (keep) kept.insert(id);
        }
        m_state.keep = kept;
        if (!forgotten.isEmpty()) forgetDeletedChats(m_input.dbPath, forgotten);
        return held;
    }

    Status exportMonths(const LocalView& local, const QSet<QString>& held, QVector<Export>* exports) {
        QVector<DirtyMark> marks = m_result.marks;
        for (auto it = m_manifest.months.cbegin(); it != m_manifest.months.cend(); ++it) {
            if (needsRepair(*it)) marks.append({it.key()});
        }
        const QStringList months = monthsToExport(m_manifest, marks, local.months, held);
        for (const QString& month : months) {
            if (m_vault.cancelled()) return {Cause::Cancelled, {}};
            Export item{month, temp(QStringLiteral("export-") + month), {}};
            item.result = exportMonth(m_input.dbPath, m_input.ownerUid, month, m_input.hidden, item.path);
            if (!item.result.ok || item.result.epoch != m_epoch) return {Cause::Database, item.result.error};
            const std::optional<ObjectRef> current = m_manifest.months.value(month).current;
            if (current
                && lostTooMuch(*current, item.result.messages, item.result.removed, item.result.expired)) {
                if (item.result.messages < m_input.confirmed.value(month, INT_MAX)) {
                    m_result.losses.append({month, current->rows, item.result.messages});
                } else if (!local.months.contains(month)) {
                    m_changed = demoteCurrent(m_manifest.months[month]) || m_changed;
                    QFile::remove(item.path);
                }
            }
            exports->append(item);
        }
        return {};
    }

    Status upload(const QString& plainPath, QString* object) {
        *object = randomObjectName();
        const Status status =
            uploadSealed(m_vault, ObjectKind::Segment, machinePrefix(m_state.machine) + *object, plainPath);
        if (!status.ok()) return status;
        m_journal.insert(*object);
        return m_index.add(*object, plainPath, m_auxPath) ? Status{} : Status{Cause::Local, {}};
    }

    Status uploadMonths(const QVector<Export>& exports) {
        for (qsizetype i = 0; i < exports.size(); ++i) {
            const Export& item = exports[i];
            if (m_input.progress) m_input.progress(double(i) / double(exports.size() + 1));
            if (!QFile::exists(item.path)) continue;
            const MonthEntry entry = m_manifest.months.value(item.month);
            if (!entry.current && entry.bases.isEmpty() && item.result.messages == 0) continue;
            QString object;
            const Status status = upload(item.path, &object);
            if (!status.ok()) return status;
            m_manifest.months[item.month].current =
                ObjectRef{object, item.result.messages, item.result.expired, item.result.gen, m_epoch};
            m_changed = true;
            QFile::remove(item.path);
        }
        return {};
    }

    bool needsRepair(const MonthEntry& entry) const {
        return entry.current && entry.current->epoch == m_epoch && m_state.damaged.contains(entry.current->object);
    }

    Status uploadAux(const ExportResult& aux, const QSet<QString>& held, bool recovered) {
        const bool marked = std::any_of(m_result.marks.begin(), m_result.marks.end(),
                                        [](const DirtyMark& mark) { return mark.month == kAux; });
        const bool missing = !m_manifest.months.value(kAux).current;
        if (held.contains(kAux)
            || (!marked && !missing && !recovered && !needsRepair(m_manifest.months.value(kAux))))
            return {};
        QString object;
        const Status status = upload(m_auxPath, &object);
        if (!status.ok()) return status;
        const int rows = aux.conversations + aux.profiles + aux.readPoints + aux.tombstones;
        m_manifest.months[kAux].current = ObjectRef{object, rows, 0, aux.gen, m_epoch};
        m_auxUploaded = true;
        m_changed = true;
        return {};
    }

    Status rewrite(const QString& month, ObjectRef& ref, const QSet<QString>& excluded, bool* empty) {
        if (m_state.damaged.contains(ref.object)) return {};
        const QString base = temp("base");
        const QString stubs = temp("stubs");
        const QString out = temp("rewritten");
        Status status =
            downloadSealed(m_vault, ObjectKind::Segment, machinePrefix(m_state.machine) + ref.object, base);
        if (status.cause == Cause::Damaged || status.cause == Cause::NothingFound) {
            m_state.damaged.insert(ref.object);
            return {};
        }
        if (!status.ok()) return status;
        const bool isMonth = month != kAux;
        QStringList inputs{base};
        QStringList stubIds;
        if (isMonth) {
            if (!m_index.writeQuoteStubs(m_auxPath, base, stubs)) return {Cause::Local, {}};
            stubIds = messageIds(stubs);
            inputs << stubs << m_auxPath;
        }
        if (!assemble(inputs, excluded, out).ok) return {Cause::Local, {}};
        int rows = 0;
        if (!finishAssembled(out, stubIds, isMonth, &rows)) return {Cause::Local, {}};
        m_changed = true;
        *empty = rows == 0;
        if (*empty) return {};
        QString object;
        status = upload(out, &object);
        if (!status.ok()) return status;
        ref.object = object;
        ref.rows = rows;
        return {};
    }

    Status rewriteStale() {
        const QSet<QString> excluded = m_input.hidden + m_state.purge;
        QSet<QString> stale;
        if (!m_index.stale(m_auxPath, excluded, QDateTime::currentMSecsSinceEpoch(), &stale)) return {Cause::Local, {}};
        stale.subtract(m_journal);
        if (stale.isEmpty()) return {};
        const QStringList months = m_manifest.months.keys();
        for (const QString& month : months) {
            MonthEntry& entry = m_manifest.months[month];
            if (entry.current && stale.contains(entry.current->object)) {
                bool empty = false;
                const Status status = rewrite(month, *entry.current, excluded, &empty);
                if (!status.ok()) return status;
                if (empty) entry.current.reset();
            }
            for (qsizetype i = entry.bases.size() - 1; i >= 0; --i) {
                if (!stale.contains(entry.bases[i].object)) continue;
                bool empty = false;
                const Status status = rewrite(month, entry.bases[i], excluded, &empty);
                if (!status.ok()) return status;
                if (empty) entry.bases.removeAt(i);
            }
            if (!entry.current && entry.bases.isEmpty()) m_manifest.months.remove(month);
        }
        return {};
    }

    bool usable(const QString& object) const {
        return !m_state.damaged.contains(object) && m_index.contains(object);
    }

    Status dropCoveredBases() {
        for (auto it = m_manifest.months.begin(); it != m_manifest.months.end(); ++it) {
            if (it.key() == kAux || !it->current || it->current->epoch != m_epoch) continue;
            const QString current = it->current->object;
            if (!usable(current)) continue;
            QList<qsizetype> covered;
            for (qsizetype i = it->bases.size() - 1; i >= 0; --i) {
                const QString& base = it->bases[i].object;
                if (usable(base) && m_index.covers(current, base)) covered << i;
            }
            if (covered.isEmpty()) continue;
            if (!m_journal.contains(current)) {
                const Status status = downloadSealed(m_vault, ObjectKind::Segment,
                                                     machinePrefix(m_state.machine) + current, temp("current"));
                if (status.cause == Cause::Damaged || status.cause == Cause::NothingFound) {
                    m_state.damaged.insert(current);
                    continue;
                }
                if (!status.ok()) return status;
            }
            for (const qsizetype i : std::as_const(covered)) it->bases.removeAt(i);
            m_changed = true;
        }
        return {};
    }

    Status listMedia() {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (!m_index.releaseMedia(m_auxPath, m_input.hidden + m_state.purge, now)) return {Cause::Local, {}};
        const QSet<QString> hashes = m_index.mediaHashes();
        if (hashes.isEmpty()) {
            m_changed = m_manifest.media.has_value() || m_changed;
            m_manifest.media.reset();
            return {};
        }
        const QByteArray content = encodeMediaList(hashes);
        const QString digest = QString::fromLatin1(QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex());
        if (m_manifest.media && m_manifest.media->digest == digest) return {};
        QFile file(temp("media-rows"));
        if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size()) return {Cause::Local, {}};
        file.close();
        const QString object = randomObjectName();
        const Status status =
            uploadSealed(m_vault, ObjectKind::Segment, machinePrefix(m_state.machine) + object, file.fileName());
        if (!status.ok()) return status;
        m_journal.insert(object);
        m_manifest.media = MediaList{object, digest};
        m_changed = true;
        return {};
    }

    Status interruptible() {
        if (m_savedPending) return {};
        m_savedPending = m_state.mediaPending = true;
        return save();
    }

    Status media() {
        m_savedPending = m_state.mediaPending;
        Status status = removeMedia();
        bool finished = true;
        if (status.ok()) status = uploadMedia(&finished);
        m_state.mediaPending = !status.ok() || !finished;
        if (m_state.mediaPending != m_savedPending || m_listed) {
            const Status saved = save();
            if (status.ok()) status = saved;
        }
        return status;
    }

    Status removeMedia() {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        QSet<QString> released = m_index.releasedMedia(now - m_input.blockedRetryMs);
        if (released.isEmpty()) return {};
        QSet<QString> usedHere = released;
        usedHere.intersect(localMediaHashes(m_input.dbPath, m_input.hidden));
        released.subtract(usedHere);
        if (!m_index.postponeReleased(usedHere, now)) return {Cause::Local, {}};
        if (released.isEmpty()) return {};
        std::optional<Manifest> remote;
        Status status = readManifest(m_vault, m_state.machine, &remote);
        if (!status.ok()) return status;
        if (!remote || remote->nonce != m_state.writer.lastNonce) return {Cause::Conflict, {}};
        status = interruptible();
        if (!status.ok()) return status;
        QSet<QString> settled;
        status = sweepMedia(m_vault, m_state.machine, released, &settled);
        if (!m_index.forgetReleased(settled)) return {Cause::Local, {}};
        if (status.ok() && !m_index.postponeReleased(released - settled, now)) return {Cause::Local, {}};
        return status;
    }

    Status uploadMedia(bool* finished) {
        const QVector<MediaFile> files = archivedMedia(m_input.mediaIndex, m_input.mediaDirectory);
        if (files.isEmpty()) return {};
        const QSet<QString> wanted = m_index.mediaHashes();
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        const MediaPlan plan = planUploads(files, wanted, m_input.maxMediaBytes);
        m_result.skippedMedia = plan.skipped;
        const QSet<QString> present = m_index.presentMedia();
        const bool allPresent = std::all_of(plan.uploads.begin(), plan.uploads.end(),
                                            [&present](const MediaFile& file) { return present.contains(file.hash); });
        if (plan.uploads.isEmpty() || (allPresent && now - m_state.mediaChecked < m_input.fullCheckMs)) return {};
        QStringList listing;
        const StoreResult listed = m_vault.store.list(QStringLiteral("b/"), &listing);
        if (!listed.ok) return storeStatus(listed);
        const QSet<QString> objects(listing.begin(), listing.end());
        m_state.mediaChecked = now;
        m_listed = true;
        QVector<MediaFile> missing;
        QSet<QString> found;
        QSet<QString> lost;
        for (const MediaFile& file : plan.uploads) {
            const bool there = objects.contains(mediaObjectName(m_vault.master, file.hash));
            if (!there) missing.append(file);
            if (there != present.contains(file.hash)) (there ? found : lost).insert(file.hash);
        }
        if (!m_index.updatePresent(found, lost)) return {Cause::Local, {}};
        if (!missing.isEmpty()) {
            const Status saved = interruptible();
            if (!saved.ok()) return saved;
        }
        QElapsedTimer clock;
        clock.start();
        for (qsizetype i = 0; i < missing.size(); ++i) {
            if (m_input.between) m_input.between();
            if (i > 0 && (clock.elapsed() >= m_input.mediaBudgetMs || recallWaiting())) {
                *finished = false;
                return {};
            }
            if (m_input.progress) m_input.progress(double(i) / double(missing.size()));
            const MediaFile& file = missing[i];
            const Status status = uploadSealed(m_vault, ObjectKind::Media,
                                               mediaObjectName(m_vault.master, file.hash), file.path);
            if (status.cause == Cause::Local && !QFile::exists(file.path)) continue;
            if (!status.ok()) return status;
            if (!m_index.updatePresent({file.hash}, {})) return {Cause::Local, {}};
        }
        return {};
    }

    bool recallWaiting() const {
        const QVector<DirtyMark> marks = dirtyMarks(m_input.dbPath);
        return std::any_of(marks.begin(), marks.end(), [](const DirtyMark& mark) { return mark.urgent; });
    }

    Status publish() {
        if (!m_changed) return {};
        m_manifest.seq = m_state.writer.lastSeq + 1;
        m_manifest.nonce = randomObjectName();
        m_manifest.time = QDateTime::currentMSecsSinceEpoch();
        m_state.writer.pendingSeq = m_manifest.seq;
        m_state.writer.pendingNonce = m_manifest.nonce;
        Status status = save();
        if (!status.ok()) return status;
        if (m_vault.cancelled()) return {Cause::Cancelled, {}};
        status = writeManifest(m_vault, m_manifest);
        if (!status.ok()) return status;
        m_state.writer = {m_manifest.seq, m_manifest.nonce, 0, {}};
        return save();
    }

    void settle(const QVector<Export>& exports, const ExportResult& aux) {
        for (const Export& item : exports) clearDirty(m_input.dbPath, item.month, item.result.gen, item.result.removed);
        if (m_auxUploaded) clearDirty(m_input.dbPath, kAux, aux.gen, aux.removed);
        if (!m_state.keep.isEmpty()) forgetDeletedChats(m_input.dbPath, m_state.keep.values());
        m_state.keep.clear();
        m_state.purge.clear();
    }

    Status collect() {
        if (m_state.writer.lastSeq == 0) return {};
        if (m_vault.cancelled()) return {Cause::Cancelled, {}};
        m_state.collectPending = true;
        QStringList listing;
        const StoreResult listed = m_vault.store.list(machinePrefix(m_state.machine), &listing);
        if (!listed.ok) return storeStatus(listed);
        for (const QString& object : objectsOf(m_manifest)) {
            if (!listing.contains(machinePrefix(m_state.machine) + object)) m_state.damaged.insert(object);
        }
        const QStringList unused = garbage(listing, m_manifest, m_journal);
        if (!unused.isEmpty()) {
            std::optional<Manifest> remote;
            const Status status = readManifest(m_vault, m_state.machine, &remote);
            if (!status.ok()) return status;
            if (!remote || remote->nonce != m_state.writer.lastNonce) return {Cause::Conflict, {}};
        }
        for (const QString& name : unused) {
            if (m_vault.cancelled()) return {Cause::Cancelled, {}};
            const StoreResult removed = m_vault.store.remove(name);
            if (!removed.ok) return storeStatus(removed);
        }
        m_state.collectPending = false;
        return {};
    }

    const Vault& m_vault;
    AccountState& m_state;
    const RunInput& m_input;
    BackupIndex m_index;
    RunResult m_result;
    Manifest m_manifest;
    QString m_epoch;
    QString m_auxPath;
    QSet<QString> m_journal;
    bool m_changed{false};
    bool m_auxUploaded{false};
    bool m_listed{false};
    bool m_savedPending{false};
};

}

QString indexPath(const QString& directory) {
    return QDir(directory).filePath(QStringLiteral("index.db"));
}

PollResult pollChanges(AccountState& state, const QString& directory, const QString& dbPath, const QSet<QString>& hidden) {
    PollResult result;
    if (applyHidden(state, dbPath, hidden)) saveState(directory, state);
    result.marks = dirtyMarks(dbPath);
    const QStringList deleted = deletedChats(dbPath);
    if (deleted.isEmpty()) return result;
    const BackupIndex index(indexPath(directory));
    for (const QString& id : deleted) {
        if (!state.keep.contains(id) && !index.objectsWith(id).isEmpty()) ++result.waitingChats;
    }
    return result;
}

RunResult runBackup(const Vault& vault, AccountState& state, const RunInput& input) {
    return Run(vault, state, input).execute();
}

Status deleteMachine(const Vault& vault, AccountState& state, const QString& directory) {
    std::optional<Manifest> remote;
    Status status = readManifest(vault, state.machine, &remote);
    if (!status.ok() && status.cause != Cause::ManifestUnreadable && status.cause != Cause::NewerFormat) return status;
    if (remote && !writtenByThisMachine(remote, state.writer)) return {Cause::Conflict, {}};
    BackupIndex index(indexPath(directory));
    QSet<QString> released = index.releasedMedia(LLONG_MAX) + index.mediaHashes();
    if (remote && remote->media) {
        std::optional<QSet<QString>> theirs;
        status = readMediaList(vault, state.machine, *remote->media, &theirs);
        if (!status.ok()) return status;
        if (theirs) released += *theirs;
    }
    QStringList listing;
    const StoreResult listed = vault.store.list(machinePrefix(state.machine), &listing);
    if (!listed.ok) return storeStatus(listed);
    const QString manifest = manifestName(state.machine);
    if (listing.removeOne(manifest)) listing.prepend(manifest);
    for (const QString& name : std::as_const(listing)) {
        if (!name.startsWith(machinePrefix(state.machine))) continue;
        if (vault.cancelled()) return {Cause::Cancelled, {}};
        const StoreResult removed = vault.store.remove(name);
        if (!removed.ok) return storeStatus(removed);
    }
    QSet<QString> settled;
    status = sweepMedia(vault, state.machine, released, &settled);
    if (!status.ok()) return status;
    takeNewMachine(state);
    state.mediaPending = false;
    index.keepOnly({});
    index.clearMedia();
    return saveState(directory, state) ? Status{} : Status{Cause::Local, {}};
}

Status copyBackup(const Vault& source, BlobStore& target, const QString& machine,
                  const std::function<void(double)>& progress) {
    QByteArray key;
    Status status = fetchKeyObject(source.store, source.temp, &key);
    if (!status.ok()) return status;
    if (key.isEmpty()) return {Cause::KeyMissing, {}};
    QByteArray theirs;
    status = fetchKeyObject(target, source.temp, &theirs);
    if (!status.ok()) return status;
    if (!theirs.isEmpty() && checkKeyMaster(theirs, source.master) != SealResult::Ok) return {Cause::OtherBackup, {}};

    QStringList from;
    StoreResult result = source.store.list({}, &from);
    if (!result.ok) return storeStatus(result);
    QStringList there;
    result = target.list({}, &there);
    if (!result.ok) return storeStatus(result);

    static const QRegularExpression ours(
        QStringLiteral("^(key|d/[0-9a-f]{32}/(manifest|[0-9a-f]{32})|b/[0-9a-f]{2}/[0-9a-f]{64})$"));
    const QSet<QString> present(there.cbegin(), there.cend());
    const QString own = manifestName(machine);
    QStringList names;
    QStringList manifests;
    for (const QString& name : std::as_const(from)) {
        if (!ours.match(name).hasMatch() || (name != own && present.contains(name))) continue;
        if (!machineOfManifest(name).isEmpty()) manifests << name;
        else if (name == QLatin1String("key")) names.prepend(name);
        else names << name;
    }
    const QDir temp(source.temp);
    QHash<QString, QString> held;
    for (qsizetype i = 0; i < manifests.size(); ++i) {
        const QString path = temp.filePath(QStringLiteral("manifest-%1").arg(i));
        result = source.store.get(manifests[i], path);
        if (result.category == StoreError::NotFound) continue;
        if (!result.ok) return storeStatus(result);
        held.insert(manifests[i], path);
    }
    names << manifests;

    const QString copy = temp.filePath(QStringLiteral("copy"));
    for (qsizetype i = 0; i < names.size(); ++i) {
        if (source.cancelled()) return {Cause::Cancelled, {}};
        if (progress) progress(double(i) / double(names.size()));
        const QString& name = names[i];
        QString path = held.value(name);
        if (path.isEmpty()) {
            if (!machineOfManifest(name).isEmpty()) continue;
            result = source.store.get(name, copy);
            if (result.category == StoreError::NotFound) continue;
            if (!result.ok) return storeStatus(result);
            path = copy;
        }
        result = target.put(name, path);
        QFile::remove(path);
        if (!result.ok) return storeStatus(result);
    }
    return {};
}

}
