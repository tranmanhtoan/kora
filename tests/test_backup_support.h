#pragma once

#include "core/backup/backup_restore.h"
#include "core/backup/backup_run.h"
#include "core/offline/offline_store.h"

#include <QDateTime>
#include <QDirIterator>
#include <QFile>
#include <QJsonDocument>
#include <QMutex>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>

#include <memory>

namespace BackupTest {

using namespace Zalos::Core;
using Backup::Cause;
using Backup::StoreError;
using Backup::StoreResult;
using Offline::ZaloOfflineStore;

inline const QString kOwner = QStringLiteral("900");
inline const QString kPassphrase = QStringLiteral("mot cum mat khau thu nghiem");
inline const Backup::PassphraseCost kCheapCost{1, 8192};

struct Bucket {
    QMutex mutex;
    QMap<QString, QByteArray> objects;
    int calls{0};
    int failAt{0};
    bool failAfterApply{false};
    bool down{false};
    StoreError failure{StoreError::Network};
    QString failureCode{QStringLiteral("Offline")};
    QStringList log;
    std::function<void(const QString& call)> hook;
};

class FakeStore : public Backup::BlobStore {
public:
    FakeStore(std::shared_ptr<Bucket> bucket, QString root = {})
        : m_bucket(std::move(bucket)), m_root(std::move(root)) {}

    StoreResult put(const QString& name, const QString& sourcePath) override { return write(name, sourcePath, false); }
    StoreResult putIfAbsent(const QString& name, const QString& sourcePath) override { return write(name, sourcePath, true); }

    StoreResult get(const QString& name, const QString& destPath) override {
        const bool fail = enter("get", name);
        QMutexLocker lock(&m_bucket->mutex);
        if (fail) return failed();
        if (!m_bucket->objects.contains(m_root + name))
            return {false, false, QStringLiteral("NoSuchKey"), StoreError::NotFound};
        QFile file(destPath);
        if (!file.open(QIODevice::WriteOnly) || file.write(m_bucket->objects.value(m_root + name)) < 0)
            return {false, false, QStringLiteral("LocalWriteFailed"), StoreError::Other};
        return {true, false, {}, StoreError::None};
    }

    StoreResult remove(const QString& name) override {
        const bool fail = enter("remove", name);
        QMutexLocker lock(&m_bucket->mutex);
        if (!fail || m_bucket->failAfterApply) m_bucket->objects.remove(m_root + name);
        return fail ? failed() : StoreResult{true, false, {}, StoreError::None};
    }

    StoreResult list(const QString& prefix, QStringList* names) override {
        const bool fail = enter("list", prefix);
        QMutexLocker lock(&m_bucket->mutex);
        names->clear();
        if (fail) return failed();
        for (auto it = m_bucket->objects.cbegin(); it != m_bucket->objects.cend(); ++it) {
            if (it.key().startsWith(m_root + prefix)) names->append(it.key().mid(m_root.size()));
        }
        return {true, false, {}, StoreError::None};
    }

private:
    bool enter(const char* op, const QString& name) {
        const QString call = QLatin1String(op) + QLatin1Char(' ') + m_root + name;
        if (m_bucket->hook) m_bucket->hook(call);
        QMutexLocker lock(&m_bucket->mutex);
        m_bucket->log << call;
        ++m_bucket->calls;
        return m_bucket->down || m_bucket->calls == m_bucket->failAt;
    }

    StoreResult failed() const { return {false, true, m_bucket->failureCode, m_bucket->failure}; }

    StoreResult write(const QString& name, const QString& sourcePath, bool createOnly) {
        const bool fail = enter("put", name);
        QMutexLocker lock(&m_bucket->mutex);
        QFile file(sourcePath);
        if (!file.open(QIODevice::ReadOnly)) return {false, false, QStringLiteral("LocalReadFailed"), StoreError::Other};
        if (createOnly && m_bucket->objects.contains(m_root + name))
            return {false, false, QStringLiteral("PreconditionFailed"), StoreError::PreconditionFailed};
        if (!fail || m_bucket->failAfterApply) m_bucket->objects.insert(m_root + name, file.readAll());
        return fail ? failed() : StoreResult{true, false, {}, StoreError::None};
    }

    std::shared_ptr<Bucket> m_bucket;
    QString m_root;
};

inline qint64 at(int year, int month, int day) {
    return QDateTime(QDate(year, month, day), QTime(12, 0), QTimeZone::UTC).toMSecsSinceEpoch();
}

inline Models::MessageItem message(const QString& id, qint64 ts, const QString& text) {
    Models::MessageItem item;
    item.id = id;
    item.cliMsgId = QStringLiteral("c") + id;
    item.senderId = QStringLiteral("2");
    item.senderName = QStringLiteral("Người 2");
    item.text = text;
    item.messageType = QStringLiteral("text");
    item.ts = ts;
    return item;
}

inline bool save(ZaloOfflineStore& store, const Models::MessageItem& item, const QString& conv = QStringLiteral("2")) {
    const QJsonObject raw{{"msgId", item.id}, {"uidFrom", item.senderId}, {"ts", item.ts}, {"msgType", "webchat"},
                          {"content", item.text}};
    return store.saveMessage(conv, item, raw);
}

inline QStringList query(const QString& path, const QString& sql) {
    QStringList out;
    Db::Database db = Db::Database::open(path, Db::OpenMode::ReadWrite);
    Db::Query q(db);
    if (!q.exec(sql)) return {QStringLiteral("query failed: ") + q.lastErrorText()};
    while (q.next()) {
        QStringList cells;
        for (int i = 0; i < q.columnCount(); ++i) {
            cells << (q.columnName(i) == QLatin1String("raw")
                          ? QString::fromUtf8(QJsonDocument(ZaloOfflineStore::decodeRaw(q.value(i))).toJson(QJsonDocument::Compact))
                          : q.textAt(i));
        }
        out << cells.join(QLatin1Char('|'));
    }
    return out;
}

inline QStringList texts(const QString& dbPath) {
    return query(dbPath, QStringLiteral("SELECT id || '=' || text FROM messages ORDER BY id;"));
}

inline QStringList ids(const QString& dbPath) {
    return query(dbPath, QStringLiteral("SELECT id FROM messages ORDER BY id;"));
}

struct Machine {
    std::unique_ptr<QTemporaryDir> dir = std::make_unique<QTemporaryDir>();
    std::unique_ptr<ZaloOfflineStore> db;
    Backup::AccountState state;
    QSet<QString> hidden;
    QHash<QString, int> confirmed;

    Machine() {
        db = std::make_unique<ZaloOfflineStore>(dir->filePath("offline.db"));
        login();
        state = Backup::loadState(account());
    }

    void login(const QString& uid = kOwner) {
        db->bindOwner(uid);
        db->enableBackupTracking(uid);
    }

    QString account() const { return dir->filePath("account"); }
    QString temp() const { return dir->filePath("tmp"); }
    QString path() const { return db->databasePath(); }

    Backup::Vault vault(FakeStore& store, const Backup::SecretKey& master, std::function<bool()> cancelled = {}) {
        Backup::emptyPrivateDir(temp());
        return {store, master, temp(), cancelled ? std::move(cancelled) : [] { return false; }};
    }

    Backup::RunResult backup(const std::shared_ptr<Bucket>& bucket, const Backup::SecretKey& master,
                             std::function<bool()> cancelled = {}) {
        FakeStore store(bucket);
        const Backup::Vault open = vault(store, master, std::move(cancelled));
        return Backup::runBackup(open, state, {account(), path(), db->ownerUid(), hidden, confirmed, {}});
    }
};

struct Restored {
    std::unique_ptr<QTemporaryDir> dir = std::make_unique<QTemporaryDir>();
    std::unique_ptr<ZaloOfflineStore> db;
    Backup::RestoreResult result;
    QString path() const { return db->databasePath(); }
};

inline Restored restore(const std::shared_ptr<Bucket>& bucket, const Backup::SecretKey& master,
                        const QSet<QString>& hidden = {}, int sliceRows = Backup::kRestoreSliceRows) {
    Restored out;
    out.db = std::make_unique<ZaloOfflineStore>(out.dir->filePath("offline.db"));
    out.db->bindOwner(kOwner);
    FakeStore store(bucket);
    const QString temp = out.dir->filePath("tmp");
    Backup::emptyPrivateDir(temp);
    out.result = Backup::prepareRestore({store, master, temp, [] { return false; }}, hidden, {}, sliceRows);
    for (const QString& slice : std::as_const(out.result.slices)) {
        if (!out.db->mergeFromSnapshot(slice).ok) out.result.status = {Cause::Database, {}};
    }
    return out;
}

inline Backup::SecretKey setUpKey(const std::shared_ptr<Bucket>& bucket) {
    QTemporaryDir dir;
    FakeStore store(bucket);
    Backup::PendingKey pending;
    Backup::SecretKey master;
    QString recovery;
    Backup::createKey(store, dir.path(), kPassphrase, kCheapCost, pending, &master, &recovery);
    return master;
}

inline QStringList leaks(const std::shared_ptr<Bucket>& bucket, const Backup::SecretKey& master, const QString& needle) {
    QStringList found;
    QTemporaryDir dir;
    const auto objects = bucket->objects;
    for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
        if (it.key() == QLatin1String("key") || !it.key().startsWith("d/")) continue;
        const QString sealed = dir.filePath("sealed");
        const QString plain = dir.filePath("plain");
        QFile file(sealed);
        if (!file.open(QIODevice::WriteOnly) || file.write(it.value()) != it.value().size()) return {"unwritable"};
        file.close();
        const bool manifest = it.key().endsWith("/manifest");
        if (Backup::openFile(master, manifest ? Backup::ObjectKind::Manifest : Backup::ObjectKind::Segment, it.key(), sealed,
                             plain) != Backup::SealResult::Ok)
            return {"unreadable " + it.key()};
        QFile content(plain);
        if (!content.open(QIODevice::ReadOnly)) return {"unreadable " + it.key()};
        bool leaked = content.readAll().contains(needle.toUtf8());
        if (!manifest) {
            for (const char* table : {"messages", "message_tombstones", "conversations"}) {
                for (const QString& row : query(plain, QStringLiteral("SELECT * FROM %1;").arg(QLatin1String(table))))
                    leaked = leaked || row.contains(needle);
            }
        }
        if (leaked) found << it.key();
    }
    return found;
}

inline Backup::Manifest manifestOf(const std::shared_ptr<Bucket>& bucket, const Backup::SecretKey& master,
                                   const QString& machine) {
    QTemporaryDir dir;
    FakeStore store(bucket);
    std::optional<Backup::Manifest> manifest;
    Backup::readManifest({store, master, dir.path(), [] { return false; }}, machine, &manifest);
    return manifest.value_or(Backup::Manifest());
}

}
