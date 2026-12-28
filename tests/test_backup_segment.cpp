#include <QElapsedTimer>
#include <QJsonDocument>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QTimeZone>

#include <sqlite3.h>

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <memory>

#include "core/backup/segment.h"
#include "core/db/sqlite_db.h"
#include "core/offline/media_archive.h"
#include "core/offline/offline_store.h"

using namespace Zalos::Core;
using Offline::ZaloOfflineStore;
using Store = std::unique_ptr<ZaloOfflineStore>;

namespace {

const QString kOwner = QStringLiteral("900");
const QString kSecret = QStringLiteral("noi dung bi mat 4711");
const QString kGone = QStringLiteral("Tin nhắn đã thu hồi");

qint64 at(int year, int month, int day, int hour = 12, int minute = 0) {
    return QDateTime(QDate(year, month, day), QTime(hour, minute), QTimeZone::UTC).toMSecsSinceEpoch();
}

Models::MessageItem message(const QString& id, qint64 ts, const QString& text, const QString& sender = QStringLiteral("2")) {
    Models::MessageItem item;
    item.id = id;
    item.cliMsgId = QStringLiteral("c") + id;
    item.senderId = sender;
    item.senderName = QStringLiteral("Người ") + sender;
    item.text = text;
    item.messageType = QStringLiteral("text");
    item.ts = ts;
    return item;
}

QJsonObject wire(const Models::MessageItem& item) {
    return {{"msgId", item.id}, {"uidFrom", item.senderId}, {"ts", item.ts}, {"msgType", "webchat"}, {"content", item.text}};
}

bool save(ZaloOfflineStore& store, const Models::MessageItem& item, const QString& conv = QStringLiteral("2")) {
    return store.saveMessage(conv, item, wire(item));
}

QHash<QString, Backup::DirtyMark> marks(const ZaloOfflineStore& store) {
    QHash<QString, Backup::DirtyMark> out;
    for (const auto& mark : Backup::dirtyMarks(store.databasePath())) out.insert(mark.month, mark);
    return out;
}

QStringList marked(const ZaloOfflineStore& store) {
    QStringList months = marks(store).keys();
    months.sort();
    return months;
}

void drain(const ZaloOfflineStore& store) {
    for (const auto& mark : Backup::dirtyMarks(store.databasePath()))
        Backup::clearDirty(store.databasePath(), mark.month, mark.gen, mark.removed);
}

bool sql(const QString& path, const QString& statement) {
    Db::Database db = Db::Database::open(path, Db::OpenMode::ReadWriteCreate);
    Db::Query q(db);
    return q.exec(statement);
}

QStringList rows(const QString& path, const QString& select) {
    QStringList out;
    Db::Database db = Db::Database::open(path, Db::OpenMode::ReadWrite);
    Db::Query q(db);
    if (!q.exec(select)) return {QStringLiteral("query failed: ") + q.lastErrorText()};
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

const QString kMessageRows = QStringLiteral(
    "SELECT id, conv_id, sender_name, text, time_str, is_mine, is_e2ee, reaction, message_type, media_url, ts, sender_id, "
    "sender_avatar, status, is_recalled, cli_msg_id, quote_msg_id, quote_sender, quote_text, is_group, raw, href, file_size, "
    "expire_on, seen_uids FROM messages ORDER BY id;");

bool fileContains(const QString& path, const QString& needle) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) && file.readAll().contains(needle.toUtf8());
}

int exitDuringDelete(void*, int action, const char* table, const char*, const char*, const char*) {
    if (action == SQLITE_DELETE && table && std::strcmp(table, "profiles") == 0) std::_Exit(42);
    return SQLITE_OK;
}

}

class TestBackupSegment : public QObject {
    Q_OBJECT

private:
    std::unique_ptr<QTemporaryDir> m_dir;

    QString path(const QString& name) const { return m_dir->filePath(name); }

    Store open(const QString& name, const QString& owner = kOwner) {
        auto store = std::make_unique<ZaloOfflineStore>(path(name));
        store->bindOwner(owner);
        return store;
    }

    Store tracked(const QString& name) {
        Store store = open(name);
        store->enableBackupTracking(kOwner);
        drain(*store);
        return store;
    }

    QStringList exportDirty(const ZaloOfflineStore& store, const QString& prefix, const QSet<QString>& hidden = {}) {
        QStringList files;
        for (const auto& mark : Backup::dirtyMarks(store.databasePath())) {
            const QString file = path(prefix + mark.month);
            const auto result = mark.month == QLatin1String(ZaloOfflineStore::kBackupAuxMonth)
                ? Backup::exportAux(store.databasePath(), kOwner, hidden, file)
                : Backup::exportMonth(store.databasePath(), kOwner, mark.month, hidden, file);
            if (!result.ok) qWarning() << result.error;
            else files << file;
        }
        return files;
    }

private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }
    void init() { m_dir = std::make_unique<QTemporaryDir>(); }

    void trackingFollowsTheBoundAccount() {
        Store store = open("a.db");
        QVERIFY(save(*store, message("1", at(2026, 1, 5), "một")));
        QVERIFY(save(*store, message("2", at(2026, 3, 5), "hai")));
        QVERIFY(marks(*store).isEmpty());
        QVERIFY(!store->enableBackupTracking("someone else"));
        QVERIFY(store->enableBackupTracking(kOwner));
        QVERIFY(store->backupTrackingEnabled());
        QCOMPARE(marked(*store), (QStringList{"2026-01", "2026-03", "aux"}));
        drain(*store);
        QVERIFY(store->enableBackupTracking(kOwner));
        QVERIFY(marks(*store).isEmpty());

        store.reset();
        store = open("a.db");
        QVERIFY(marks(*store).isEmpty());
        QVERIFY(save(*store, message("3", at(2026, 4, 5), "ba")));
        QCOMPARE(marked(*store), QStringList{"2026-04"});

        QVERIFY(store->disableBackupTracking());
        QVERIFY(!store->backupTrackingEnabled());
        QVERIFY(save(*store, message("4", at(2026, 5, 5), "bốn")));
        QVERIFY(marks(*store).isEmpty());
        QVERIFY(!Backup::exportMonth(store->databasePath(), kOwner, "2026-05", {}, path("off")).ok);
        QVERIFY(store->enableBackupTracking(kOwner));
        QCOMPARE(marked(*store), (QStringList{"2026-01", "2026-03", "2026-04", "2026-05", "aux"}));
    }

    void recallExpiryAndDeletionAreUrgentAndCounted() {
        Store store = tracked("a.db");
        QVERIFY(save(*store, message("1", at(2026, 1, 5), "thu hồi")));
        QVERIFY(save(*store, message("2", at(2026, 2, 5), "tự xóa")));
        auto expiring = message("3", at(2026, 3, 5), "hết hạn");
        QVERIFY(store->saveMessage("2", expiring, {{"ttl", 1000}, {"msgType", "webchat"}}));
        QVERIFY(save(*store, message("4", at(2026, 4, 5), "cả hội thoại"), "7"));
        QVERIFY(save(*store, message("5", at(2026, 4, 6), "cả hội thoại"), "7"));
        drain(*store);

        QVERIFY(store->recordRecall("2", "1", "undo", "2", kGone, at(2026, 1, 6)));
        QCOMPARE(marked(*store), (QStringList{"2026-01", "aux"}));
        QVERIFY(marks(*store)["2026-01"].urgent);
        QCOMPARE(marks(*store)["2026-01"].removed, 1);
        QVERIFY(marks(*store)["aux"].urgent);
        drain(*store);

        QVERIFY(store->deleteMessage("2"));
        QVERIFY(marks(*store)["2026-02"].urgent);
        QCOMPARE(marks(*store)["2026-02"].removed, 1);
        drain(*store);

        QCOMPARE(store->purgeExpired(at(2026, 6, 1)).size(), 1);
        QVERIFY(marks(*store)["2026-03"].urgent);
        QCOMPARE(marks(*store)["2026-03"].removed, 1);
        drain(*store);

        QVERIFY(Backup::deletedChats(store->databasePath()).isEmpty());
        QVERIFY(ZaloOfflineStore::deleteConversationAt(store->databasePath(), "7"));
        QVERIFY(marks(*store)["2026-04"].urgent);
        QCOMPARE(marks(*store)["2026-04"].removed, 2);
        QCOMPARE(Backup::deletedChats(store->databasePath()), QStringList{"7"});
        QVERIFY(Backup::forgetDeletedChats(store->databasePath(), {"7"}));
        QVERIFY(Backup::deletedChats(store->databasePath()).isEmpty());
    }

    void clearingTheCacheIsNeverAChange() {
        Store store = tracked("a.db");
        QVERIFY(save(*store, message("1", at(2026, 1, 5), "một")));
        const QString epoch = store->metaValue("backup_epoch");
        QVERIFY(!epoch.isEmpty());
        bool stillTracked = false;
        connect(store.get(), &ZaloOfflineStore::cacheClearing, this,
                [&] { stillTracked = store->backupTrackingEnabled() && store->hasAnyMessages(); });
        store->clearCache();
        QVERIFY(stillTracked);
        QVERIFY(!store->hasAnyMessages());
        QVERIFY(!store->backupTrackingEnabled());
        QVERIFY(marks(*store).isEmpty());
        QVERIFY(rows(store->databasePath(), "SELECT name FROM sqlite_master WHERE name LIKE 'backup_mark%';").isEmpty());
        QVERIFY(!Backup::exportMonth(store->databasePath(), kOwner, "2026-01", {}, path("x")).ok);
        QVERIFY(!Backup::exportAux(store->databasePath(), kOwner, {}, path("y")).ok);

        QVERIFY(!store->bindOwner(kOwner));
        QVERIFY(store->enableBackupTracking(kOwner));
        QCOMPARE(marked(*store), QStringList{"aux"});
        QVERIFY(store->metaValue("backup_epoch") != epoch);
    }

    void accountSwitchAndReturn() {
        Store store = tracked("a.db");
        QVERIFY(save(*store, message("1", at(2026, 1, 5), "của A")));
        QSignalSpy clearing(store.get(), &ZaloOfflineStore::cacheClearing);
        QVERIFY(store->bindOwner("901"));
        QCOMPARE(clearing.size(), 1);
        QVERIFY(marks(*store).isEmpty());
        QVERIFY(save(*store, message("2", at(2026, 1, 6), "của B")));
        QVERIFY(marks(*store).isEmpty());
        QVERIFY(!Backup::exportMonth(store->databasePath(), kOwner, "2026-01", {}, path("x")).ok);
        QVERIFY(!Backup::exportMonth(store->databasePath(), "901", "2026-01", {}, path("x")).ok);
        QVERIFY(store->bindOwner(kOwner));
        QVERIFY(marks(*store).isEmpty());
        QVERIFY(store->enableBackupTracking(kOwner));
        QCOMPARE(marked(*store), QStringList{"aux"});
    }

    void lockedStoreNeverServesAnotherAccount() {
        Store store = tracked("a.db");
        QVERIFY(save(*store, message("1", at(2026, 1, 5), "của A")));
        Db::Query(store->databaseForTesting()).exec(QStringLiteral("PRAGMA busy_timeout = 50;"));
        Db::Database other = Db::Database::open(path("a.db"), Db::OpenMode::ReadWrite);
        QVERIFY(other.transaction());
        QVERIFY(Db::Query(other).exec(QStringLiteral("INSERT INTO meta (key, value) VALUES ('held', '1');")));

        QVERIFY(!store->clearCache());
        QCOMPARE(store->ownerUid(), kOwner);
        QVERIFY(store->hasAnyMessages());
        QVERIFY(store->backupTrackingEnabled());

        QVERIFY(store->bindOwner("901"));
        QVERIFY(!store->isDatabaseOpen());
        QVERIFY(store->databasePath().isEmpty());
        QVERIFY(!store->hasAnyMessages());
        QVERIFY(other.rollback());
        other.close();

        store = std::make_unique<ZaloOfflineStore>(path("a.db"));
        QCOMPARE(store->ownerUid(), kOwner);
        QVERIFY(store->bindOwner("901"));
        QVERIFY(!store->hasAnyMessages());
    }

    void interruptedClearCacheChild() {
        const QString target = qEnvironmentVariable("ZALOS_BACKUP_CRASH_DB");
        if (target.isEmpty()) QSKIP("runs only as a child process");
        ZaloOfflineStore store(target);
        sqlite3_set_authorizer(store.databaseForTesting().handle(), exitDuringDelete, nullptr);
        store.clearCache();
        QFAIL("the process should have died inside clearCache");
    }

    void interruptedClearCacheLosesNothing() {
        Store store = tracked("a.db");
        QVERIFY(save(*store, message("1", at(2026, 1, 5), "một")));
        QVERIFY(save(*store, message("2", at(2026, 2, 5), "hai")));
        drain(*store);
        store.reset();

        QProcess child;
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("ZALOS_BACKUP_CRASH_DB", path("a.db"));
        child.setProcessEnvironment(environment);
        child.start(QCoreApplication::applicationFilePath(), {"interruptedClearCacheChild"});
        QVERIFY(child.waitForFinished(60000));
        QCOMPARE(child.exitCode(), 42);

        store = open("a.db");
        QCOMPARE(store->countMessagesUpTo(10), 2);
        QVERIFY(store->backupTrackingEnabled());
        QVERIFY(marks(*store).isEmpty());
    }

    void mediaCleanupMarksNothing() {
        Store store = tracked("a.db");
        QVERIFY(save(*store, message("1", at(2026, 1, 5), "một")));
        drain(*store);
        Offline::MediaArchive archive;
        QVERIFY(archive.bindAccount(kOwner));
        archive.removeForConversation("2");
        archive.clearArchive();
        QVERIFY(marks(*store).isEmpty());
        QCOMPARE(store->countMessagesUpTo(10), 1);
    }

    void resyncOfUnchangedDataMarksNothing() {
        Store store = tracked("a.db");
        auto plain = message("1", at(2026, 1, 5), "một");
        plain.isMine = true;
        plain.status = "sent";
        const auto recalled = message("2", at(2026, 1, 6), "sẽ thu hồi");
        Models::ConversationItem conversation;
        conversation.id = "2";
        conversation.name = "Nhóm thử";
        conversation.lastMessage = "một";
        ZaloOfflineStore::CachedProfile profile{"2", "Người 2", "", false, 0, true, false};
        const auto sync = [&] {
            save(*store, plain);
            store->saveMessage("2", recalled, {{"msgId", "2"}, {"content", "sẽ thu hồi"}, {"href", "https://example.test/a"}});
            store->saveConversation(conversation);
            store->saveProfile(profile);
            store->saveReadPoint("2", "1");
        };
        sync();
        QVERIFY(store->recordRecall("2", "2", "undo", "2", kGone, at(2026, 1, 7)));
        drain(*store);

        sync();
        store->recordRecall("2", "2", "undo", "2", kGone, at(2026, 1, 7));
        QCOMPARE(marked(*store), QStringList{});

        plain.status = "seen";
        plain.seenUids = {"5"};
        plain.senderAvatar = "https://example.test/avatar";
        conversation.lastMessage = "khác";
        conversation.unreadCount = 3;
        sync();
        QVERIFY(store->recordGroupSeen("1", "6"));
        QCOMPARE(marked(*store), QStringList{});

        plain.text = "một, đã sửa";
        conversation.name = "Tên mới";
        sync();
        QCOMPARE(marked(*store), (QStringList{"2026-01", "aux"}));
        QCOMPARE(marks(*store)["2026-01"].removed, 0);
    }

    void startupMaintenanceMarksNothing() {
        Store store = tracked("a.db");
        QVERIFY(save(*store, message("1", at(2026, 1, 5), "một")));
        QVERIFY(store->saveMessage("2", message("2", at(2026, 2, 5), "hai"), {{"msgType", "webchat"}, {"ttl", 0}}));
        QVERIFY(sql(store->databasePath(), "UPDATE messages SET raw = '{\"msgId\":\"1\"}' WHERE id = '1';"));
        drain(*store);
        store.reset();
        QVERIFY(sql(path("a.db"), "DELETE FROM meta WHERE key IN ('dedup_cli_version', 'dedup_cursor', 'raw_codec', "
                                  "'raw_codec_cursor', 'media_label_cleanup', 'media_label_cursor', 'ttl_version', "
                                  "'ttl_cursor', 'recall_scrub_version', 'ts_index_version', 'fts_version', 'fts_cursor');"));
        store = open("a.db");
        QCOMPARE(store->metaValue("raw_codec"), QStringLiteral("z1"));
        QCOMPARE(rows(store->databasePath(), "SELECT typeof(raw) FROM messages WHERE id = '1';"), QStringList{"blob"});
        QVERIFY(marks(*store).isEmpty());
    }

    void reactionsAndOuterConflictClauses() {
        Store store = tracked("a.db");
        QVERIFY(save(*store, message("1", at(2026, 1, 5), "một")));
        drain(*store);
        QVERIFY(store->addReactionEvent("1", "5", "/-heart", "e1", 1));
        QCOMPARE(marked(*store), QStringList{"2026-01"});
        const qint64 first = marks(*store)["2026-01"].gen;
        QVERIFY(!store->addReactionEvent("1", "5", "/-heart", "e1", 1));
        QCOMPARE(marks(*store)["2026-01"].gen, first);
        QVERIFY(store->removeReactionEvent("1", "e1"));
        QCOMPARE(marks(*store)["2026-01"].gen, first + 1);

        Models::ConversationItem conversation;
        conversation.id = "2";
        conversation.name = "một";
        QVERIFY(store->saveConversation(conversation));
        const qint64 aux = marks(*store)["aux"].gen;
        conversation.name = "hai";
        QVERIFY(store->saveConversation(conversation));
        QCOMPARE(marks(*store)["aux"].gen, aux + 1);

        QVERIFY(sql(store->databasePath(), "INSERT OR IGNORE INTO reaction_events VALUES ('1', '5', 'x', 'e2', 1);"));
        QCOMPARE(marks(*store)["2026-01"].gen, first + 2);
        QVERIFY(sql(store->databasePath(), "INSERT OR REPLACE INTO messages (id, conv_id, ts) VALUES ('1', '2', 5);"));
        QVERIFY(marks(*store).contains("1970-01"));
        QCOMPARE(marks(*store)["2026-01"].gen, first + 2);
    }

    void missingTimestampsAndUtcMonthBoundaries() {
        Store store = tracked("a.db");
        QVERIFY(sql(store->databasePath(), "INSERT INTO messages (id, conv_id, ts, text) VALUES ('n', '2', NULL, 'a');"));
        QVERIFY(save(*store, message("0", 0, "b")));
        QVERIFY(save(*store, message("end", at(2026, 2, 1, 0) - 1, "c")));
        QVERIFY(save(*store, message("start", at(2026, 2, 1, 0), "d")));
        QCOMPARE(marked(*store), (QStringList{"1970-01", "2026-01", "2026-02"}));
        const auto ids = [&](const QString& month) {
            const QString file = path("m" + month);
            const auto result = Backup::exportMonth(store->databasePath(), kOwner, month, {}, file);
            return result.ok ? rows(file, "SELECT id FROM messages ORDER BY id;") : QStringList{result.error};
        };
        QCOMPARE(ids("1970-01"), (QStringList{"0", "n"}));
        QCOMPARE(ids("2026-01"), QStringList{"end"});
        QCOMPARE(ids("2026-02"), QStringList{"start"});

        drain(*store);
        QVERIFY(save(*store, message("end", at(2026, 3, 9), "c")));
        QCOMPARE(marked(*store), (QStringList{"2026-01", "2026-03"}));
        QCOMPARE(marks(*store)["2026-01"].removed, 1);
    }

    void clearDirtyKeepsMarksThatMoved() {
        Store store = tracked("a.db");
        QVERIFY(save(*store, message("1", at(2026, 1, 5), "một")));
        QVERIFY(save(*store, message("2", at(2026, 1, 6), "hai")));
        QVERIFY(store->deleteMessage("1"));
        const auto exported = Backup::exportMonth(store->databasePath(), kOwner, "2026-01", {}, path("m"));
        QVERIFY(exported.ok);
        QCOMPARE(exported.removed, 1);
        QCOMPARE(exported.messages, 1);
        QVERIFY(save(*store, message("3", at(2026, 1, 7), "ba")));
        QVERIFY(!Backup::clearDirty(store->databasePath(), "2026-01", exported.gen, exported.removed));
        QCOMPARE(marked(*store), (QStringList{"2026-01", "aux"}));
        QCOMPARE(marks(*store)["2026-01"].removed, 0);
        QVERIFY(Backup::clearDirty(store->databasePath(), "2026-01", marks(*store)["2026-01"].gen));
        QCOMPARE(marked(*store), QStringList{"aux"});
    }

    void hiddenChatsStayOutAndTogglingMarks() {
        Store store = tracked("a.db");
        QVERIFY(save(*store, message("1", at(2026, 1, 5), "thường")));
        QVERIFY(save(*store, message("2", at(2026, 2, 5), "kín", "7"), "7"));
        QVERIFY(store->addReactionEvent("2", "5", "/-heart", "e1", 1));
        Models::ConversationItem conversation;
        conversation.id = "7";
        conversation.name = "kín";
        QVERIFY(store->saveConversation(conversation));
        QVERIFY(store->saveProfile({"7", "kín", "", false, 0, false, false}));
        QVERIFY(store->saveReadPoint("7", "2"));
        QVERIFY(store->recordRecall("7", "9", "undo", "7", kGone, at(2026, 2, 6)));
        drain(*store);

        QVERIFY(Backup::markThreads(store->databasePath(), {"7"}, true));
        QCOMPARE(marked(*store), (QStringList{"2026-02", "aux"}));
        QCOMPARE(marks(*store)["2026-02"].removed, 2);
        const auto month = Backup::exportMonth(store->databasePath(), kOwner, "2026-02", {"7"}, path("m"));
        QVERIFY(month.ok);
        QCOMPARE(month.messages, 0);
        QCOMPARE(month.reactions, 0);
        const auto aux = Backup::exportAux(store->databasePath(), kOwner, {"7"}, path("x"));
        QVERIFY(aux.ok);
        QCOMPARE(aux.conversations + aux.profiles + aux.readPoints + aux.tombstones, 0);
        QVERIFY(!fileContains(path("m"), "kín"));
        QVERIFY(!fileContains(path("x"), "kín"));

        drain(*store);
        QVERIFY(Backup::markThreads(store->databasePath(), {"7"}, false));
        QCOMPARE(marks(*store)["2026-02"].removed, 0);
    }

    void roundTripIntoAnEmptyStore() {
        Store source = tracked("a.db");
        for (int i = 1; i <= 40; ++i) {
            auto item = message(QString::number(i), at(2026, 1 + i % 3, 1 + i % 27), QStringLiteral("tin %1").arg(i));
            if (i % 5 == 0) {
                item.quoteMsgId = QString::number(i - 1);
                item.quoteText = QStringLiteral("tin %1").arg(i - 1);
                item.quoteSender = "Người 2";
            }
            QVERIFY(save(*source, item));
        }
        QVERIFY(source->addReactionEvent("3", "5", "/-heart", "e1", 11));
        QVERIFY(source->addReactionEvent("3", "6", "/-strong", "e2", 12));
        QVERIFY(source->setMessageReaction("3", "/-heart /-strong"));
        Models::ConversationItem conversation;
        conversation.id = "2";
        conversation.name = "Bạn";
        conversation.lastMessage = "xem trước";
        conversation.lastTs = at(2026, 3, 1);
        QVERIFY(source->saveConversation(conversation));
        QVERIFY(source->saveProfile({"2", "Bạn", "https://example.test/a.jpg", false, 0, true, false}));
        QVERIFY(source->saveReadPoint("2", "40"));
        QVERIFY(source->recordRecall("2", "1", "undo", "2", kGone, at(2026, 2, 1)));

        QStringList files = exportDirty(*source, "s-");
        QCOMPARE(files.size(), 4);
        const auto assembled = Backup::assemble(files, {}, path("all.db"));
        QVERIFY2(assembled.ok, qPrintable(assembled.error));
        QCOMPARE(assembled.messages, 40);

        Store target = open("b.db");
        const auto merged = target->mergeFromSnapshot(path("all.db"));
        QVERIFY2(merged.ok, qPrintable(merged.error));
        QCOMPARE(merged.messagesAdded, 40);

        QStringList expected = rows(source->databasePath(), kMessageRows);
        const QStringList actual = rows(target->databasePath(), kMessageRows);
        QCOMPARE(actual.size(), expected.size());
        for (int i = 0; i < expected.size(); ++i) {
            if (expected[i].startsWith(QLatin1String("5|")) || expected[i].startsWith(QLatin1String("10|"))) continue;
            QCOMPARE(actual[i], expected[i]);
        }
        for (const char* select : {"SELECT * FROM reaction_events ORDER BY msg_id, event_id;", "SELECT * FROM profiles;",
                                   "SELECT * FROM read_points;", "SELECT * FROM message_tombstones;",
                                   "SELECT id, name, last_ts FROM conversations;"}) {
            QCOMPARE(rows(target->databasePath(), select), rows(source->databasePath(), select));
        }
        QCOMPARE(target->searchMessages("tin 7").size(), 1);
    }

    void recalledTextNeverComesBack_data() {
        QTest::addColumn<bool>("recallerFirst");
        QTest::addColumn<bool>("onlyTombstone");
        QTest::newRow("recaller first") << true << false;
        QTest::newRow("recaller last") << false << false;
        QTest::newRow("tombstone only") << false << true;
    }

    void recalledTextNeverComesBack() {
        QFETCH(bool, recallerFirst);
        QFETCH(bool, onlyTombstone);
        const auto original = message("100", at(2026, 1, 31), kSecret);
        auto reply = message("101", at(2026, 2, 2), "trả lời", "3");
        reply.quoteMsgId = "100";
        reply.quoteText = kSecret;
        const QJsonObject replyRaw{{"msgId", "101"}, {"quote", QJsonObject{{"globalMsgId", "100"}, {"msg", kSecret}}}};

        Store recaller = tracked("a.db");
        Store stale = tracked("b.db");
        for (ZaloOfflineStore* store : {recaller.get(), stale.get()}) {
            QVERIFY(save(*store, original));
            QVERIFY(store->saveMessage("2", reply, replyRaw));
            drain(*store);
        }
        QVERIFY(recaller->recordRecall("2", "100", "undo", "2", kGone, at(2026, 2, 3)));
        QCOMPARE(marked(*recaller), (QStringList{"2026-01", "2026-02", "aux"}));
        const QStringList fresh = exportDirty(*recaller, "a-");
        for (const QString& file : fresh) QVERIFY2(!fileContains(file, kSecret), qPrintable(file));
        for (const QString& file : fresh)
            QVERIFY(!rows(file, "SELECT raw, quote_text, text FROM messages;").join(' ').contains(kSecret));

        QVERIFY(Backup::markThreads(stale->databasePath(), {"2"}, false));
        const QStringList old = exportDirty(*stale, "b-");
        QVERIFY(rows(old.filter("b-2026-01").first(), "SELECT text FROM messages;").contains(kSecret));

        const QStringList recall = onlyTombstone ? fresh.filter("a-aux") : fresh;
        const QStringList files = recallerFirst ? recall + old : old + recall;
        const auto assembled = Backup::assemble(files, {}, path("all.db"));
        QVERIFY2(assembled.ok, qPrintable(assembled.error));
        QCOMPARE(assembled.messages, 2);
        QVERIFY(!fileContains(path("all.db"), kSecret));
        const QString everything = QStringLiteral("SELECT raw, quote_text, text FROM messages;");
        QVERIFY(!rows(path("all.db"), everything).join(' ').contains(kSecret));

        Store empty = open("c.db");
        QVERIFY(empty->mergeFromSnapshot(path("all.db")).ok);
        QVERIFY(!rows(empty->databasePath(), everything).join(' ').contains(kSecret));
        QCOMPARE(empty->messageText("100"), kGone);
        QVERIFY(empty->searchMessages("mat 4711").isEmpty());

        Store live = tracked("d.db");
        QVERIFY(save(*live, original));
        drain(*live);
        QVERIFY(live->mergeFromSnapshot(path("all.db")).ok);
        QCOMPARE(live->messageText("100"), kGone);
        QVERIFY(live->searchMessages("mat 4711").isEmpty());
        QVERIFY(!rows(live->databasePath(), everything).join(' ').contains(kSecret));
        QVERIFY(marks(*live).contains("2026-01"));
        save(*live, original);
        QCOMPARE(live->messageText("100"), kGone);
        drain(*live);
        QVERIFY(save(*live, message("200", at(2026, 3, 1), "sau khi khôi phục")));
        QCOMPARE(marked(*live), QStringList{"2026-03"});
    }

    void removalsApplyAcrossMachines() {
        Store deleter = tracked("a.db");
        Store stale = tracked("b.db");
        for (ZaloOfflineStore* store : {deleter.get(), stale.get()}) {
            QVERIFY(save(*store, message("1", at(2026, 1, 5), kSecret)));
            QVERIFY(save(*store, message("2", at(2026, 1, 6), "giữ")));
        }
        QVERIFY(deleter->deleteMessage("1"));
        const QStringList files = exportDirty(*stale, "b-") + exportDirty(*deleter, "a-");
        const auto assembled = Backup::assemble(files, {}, path("all.db"));
        QVERIFY(assembled.ok);
        QCOMPARE(rows(path("all.db"), "SELECT id FROM messages;"), QStringList{"2"});
        QVERIFY(!fileContains(path("all.db"), kSecret));
    }

    void twoMachinesMergeAndTheFullerCopyWins() {
        Store one = tracked("a.db");
        Store two = tracked("b.db");
        QVERIFY(save(*one, message("1", at(2026, 1, 5), "chung")));
        QVERIFY(one->saveMessage("2", message("3", at(2026, 1, 7), "bản đủ"), {{"msgId", "3"}, {"content", "bản đủ"}}));
        QVERIFY(save(*two, message("2", at(2026, 1, 6), "chỉ máy hai")));
        QVERIFY(two->saveMessage("2", message("3", at(2026, 1, 7), ""), {}));
        const QStringList files = exportDirty(*two, "b-") + exportDirty(*one, "a-");
        const auto assembled = Backup::assemble(files, {}, path("all.db"));
        QVERIFY(assembled.ok);
        QCOMPARE(rows(path("all.db"), "SELECT id, text FROM messages ORDER BY id;"),
                 (QStringList{"1|chung", "2|chỉ máy hai", "3|bản đủ"}));
    }

    void damagedOrHostileSegmentsAreRejected() {
        QFile garbage(path("garbage"));
        QVERIFY(garbage.open(QIODevice::WriteOnly));
        garbage.write(QByteArray(8192, 'x'));
        garbage.close();
        QVERIFY(!Backup::assemble({path("garbage")}, {}, path("out")).ok);
        QVERIFY(!Backup::assemble({path("missing")}, {}, path("out")).ok);
        QVERIFY(!QFile::exists(path("missing")));

        Store store = tracked("a.db");
        QVERIFY(save(*store, message("1", at(2026, 1, 5), "một")));
        const auto good = [&](const QString& name) {
            return Backup::exportMonth(store->databasePath(), kOwner, "2026-01", {}, path(name)).ok;
        };
        QVERIFY(good("view"));
        QVERIFY(sql(path("view"), "ALTER TABLE messages RENAME TO real;"));
        QVERIFY(sql(path("view"), "CREATE VIEW messages AS SELECT * FROM real;"));
        QVERIFY(!Backup::assemble({path("view")}, {}, path("out")).ok);
        QVERIFY(good("version"));
        QVERIFY(sql(path("version"), "PRAGMA user_version = 99;"));
        QVERIFY(!Backup::assemble({path("version")}, {}, path("out")).ok);

        QVERIFY(good("extra"));
        QVERIFY(sql(path("extra"), "CREATE TABLE surprise (x);"));
        QVERIFY(sql(path("extra"), "ALTER TABLE messages ADD COLUMN surprise TEXT;"));
        QVERIFY(sql(path("extra"), "CREATE TRIGGER t AFTER INSERT ON messages BEGIN DELETE FROM messages; END;"));
        const auto assembled = Backup::assemble({path("extra")}, {}, path("out"));
        QVERIFY2(assembled.ok, qPrintable(assembled.error));
        QCOMPARE(assembled.messages, 1);
        QVERIFY(rows(path("out"), "SELECT name FROM sqlite_master WHERE name = 'surprise' OR type = 'trigger';").isEmpty());
    }

    void exportsWhileTheMainThreadWrites() {
        Store store = tracked("a.db");
        QVERIFY(store->beginBatch());
        for (int i = 0; i < 5000; ++i)
            QVERIFY(save(*store, message(QString::number(i + 1), at(2026, 1, 1) + i * 1000, "tin")));
        QVERIFY(store->endBatch());

        std::atomic<bool> failed{false};
        const QString db = store->databasePath();
        const QString file = path("m");
        std::unique_ptr<QThread> worker(QThread::create([&] {
            int previous = 0;
            for (int i = 0; i < 15; ++i) {
                const auto result = Backup::exportMonth(db, kOwner, "2026-01", {}, file);
                if (!result.ok || result.messages < previous || result.gen == 0) failed = true;
                previous = result.messages;
            }
        }));
        worker->start();
        int next = 100000;
        while (!worker->isFinished()) QVERIFY(save(*store, message(QString::number(++next), at(2026, 1, 20), "mới")));
        QVERIFY(worker->wait());
        QVERIFY(!failed);
    }

    void halfAMillionMessages() {
        if (!qEnvironmentVariableIsSet("ZALOS_BACKUP_BENCH")) QSKIP("set ZALOS_BACKUP_BENCH to run");
        constexpr int kRows = 500000;
        constexpr int kMonths = 24;
        Store store = open("a.db");
        {
            const auto sample = message("123456789012", at(2026, 1, 1), "Một tin nhắn dài vừa phải để đo tốc độ sao lưu");
            QJsonObject raw = wire(sample);
            raw.insert("cliMsgId", "1796100000000");
            raw.insert("idTo", "1234567890123456789");
            raw.insert("propertyExt", QJsonObject{{"color", 0}, {"size", 0}, {"type", 0}, {"subType", 0}});
            Db::Query q(store->databaseForTesting());
            QVERIFY(q.prepare(QStringLiteral(
                "WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < %1) "
                "INSERT INTO messages (id, conv_id, sender_name, text, time_str, is_mine, is_e2ee, reaction, message_type, "
                "media_url, ts, sender_id, sender_avatar, status, is_recalled, cli_msg_id, is_group, raw, href, file_size, "
                "expire_on, seen_uids) SELECT CAST(1000000 + i AS TEXT), CAST(i % 300 AS TEXT), 'Người thử', "
                "'Một tin nhắn dài vừa phải để đo tốc độ sao lưu số ' || i, '12:00', 0, 0, '', 'text', '', "
                "%2 + CAST(i AS INTEGER) * %3, '2', '', '', 0, 'c' || i, 0, ?1, '', 0, 0, '' FROM n;")
                              .arg(kRows)
                              .arg(at(2024, 1, 1, 0))
                              .arg((at(2026, 1, 1, 0) - at(2024, 1, 1, 0)) / (kRows + 1))));
            q.addBindValue(ZaloOfflineStore::encodeRaw(raw));
            QVERIFY2(q.exec(), qPrintable(q.lastErrorText()));
        }
        QElapsedTimer timer;
        timer.start();
        QVERIFY(store->enableBackupTracking(kOwner));
        const qint64 enableMs = timer.elapsed();
        QCOMPARE(marks(*store).size(), kMonths + 1);

        const QString db = store->databasePath();
        const auto writes = [&](const std::function<bool()>& running, qint64* count) {
            double longest = 0;
            static int next = 0;
            while (running()) {
                const auto item = message(QString::number(9000000 + ++next), at(2025, 12, 31) + next, "tin mới");
                QElapsedTimer write;
                write.start();
                if (!save(*store, item)) return -1.0;
                longest = qMax(longest, write.nsecsElapsed() / 1e6);
                ++*count;
                QThread::msleep(2);
            }
            return longest;
        };
        qint64 baselineCount = 0;
        timer.restart();
        const double baseline = writes([&] { return timer.elapsed() < 3000; }, &baselineCount);

        QStringList files;
        QVector<qint64> times;
        std::atomic<bool> failed{false};
        std::atomic<qint64> exported{0};
        std::unique_ptr<QThread> worker(QThread::create([&] {
            for (int i = 0; i < kMonths; ++i) {
                const QString month = QStringLiteral("%1-%2").arg(2024 + i / 12).arg(1 + i % 12, 2, 10, QLatin1Char('0'));
                const QString file = path("m" + month);
                QElapsedTimer one;
                one.start();
                const auto result = Backup::exportMonth(db, kOwner, month, {}, file);
                times << one.elapsed();
                files << file;
                exported += result.messages;
                if (!result.ok) failed = true;
            }
        }));
        qint64 count = 0;
        timer.restart();
        worker->start();
        const double longest = writes([&] { return !worker->isFinished(); }, &count);
        QVERIFY(worker->wait());
        const qint64 allMs = timer.elapsed();
        QVERIFY(!failed);
        QVERIFY(longest >= 0 && baseline >= 0);
        QVERIFY(exported >= kRows);

        std::sort(times.begin(), times.end());
        qint64 bytes = 0;
        for (const QString& file : std::as_const(files)) bytes += QFileInfo(file).size();
        timer.restart();
        const auto assembled = Backup::assemble(files, {}, path("all.db"));
        const qint64 assembleMs = timer.elapsed();
        QVERIFY(assembled.ok);
        Store target = open("b.db");
        timer.restart();
        QVERIFY(target->mergeFromSnapshot(path("all.db")).ok);
        const qint64 mergeMs = timer.elapsed();

        qInfo().noquote() << QStringLiteral("enable %1 ms; export per month median %2 ms, max %3 ms; all %4 months %5 ms, %6 MB")
                                 .arg(enableMs).arg(times[times.size() / 2]).arg(times.last()).arg(kMonths).arg(allMs)
                                 .arg(bytes / 1048576);
        qInfo().noquote() << QStringLiteral("longest main-thread write: %1 ms without export (%2 writes), %3 ms during export (%4 writes)")
                                 .arg(baseline, 0, 'f', 1).arg(baselineCount).arg(longest, 0, 'f', 1).arg(count);
        qInfo().noquote() << QStringLiteral("assemble %1 ms, merge into an empty store %2 ms").arg(assembleMs).arg(mergeMs);
    }
};

QTEST_GUILESS_MAIN(TestBackupSegment)
#include "test_backup_segment.moc"
