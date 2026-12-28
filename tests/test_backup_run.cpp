#include "test_backup_support.h"
#include "test_minio.h"

#include "core/backup/s3_store.h"

#include <QStandardPaths>
#include <QThread>

using namespace BackupTest;

namespace {

const QString kSecret = QStringLiteral("noi dung bi mat 4711");

QStringList objectNames(const std::shared_ptr<Bucket>& bucket) {
    QStringList names;
    for (const QString& name : bucket->objects.keys()) {
        if (name.startsWith("d/") && !name.endsWith("/manifest")) names << name;
    }
    return names;
}

bool containsAll(const QStringList& names, const QStringList& wanted) {
    return std::all_of(wanted.begin(), wanted.end(), [&names](const QString& name) { return names.contains(name); });
}

QString status(const Backup::RunResult& result) {
    return QStringLiteral("cause %1 %2, %3 losses").arg(int(result.status.cause)).arg(result.status.detail).arg(result.losses.size());
}

#define BACKUP_OK(machine)                                                                  \
    do {                                                                                    \
        const Backup::RunResult backupResult = (machine).backup(m_bucket, m_master);        \
        QVERIFY2(backupResult.status.ok() && backupResult.losses.isEmpty(), qPrintable(status(backupResult))); \
    } while (false)

void fill(Machine& machine) {
    for (int month = 1; month <= 3; ++month) {
        for (int i = 0; i < 4; ++i) {
            save(*machine.db, message(QString::number(month * 100 + i), at(2026, month, i + 1),
                                      QStringLiteral("tin %1-%2").arg(month).arg(i)));
        }
    }
}

void startOver(Machine& machine) {
    machine.db->clearCache();
    machine.login();
}

}

class TestBackupRun : public QObject {
    Q_OBJECT

private:
    std::shared_ptr<Bucket> m_bucket;
    Backup::SecretKey m_master;

    Restored restored() const { return restore(m_bucket, m_master); }

private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent");
    }

    void init() {
        m_bucket = std::make_shared<Bucket>();
        m_master = setUpKey(m_bucket);
        QVERIFY(bool(m_master));
    }

    void lossRule() {
        const Backup::ObjectRef before{{}, 100, 0, 0, {}};
        QVERIFY(!Backup::lostTooMuch(before, 100, 0, 0));
        QVERIFY(!Backup::lostTooMuch(before, 50, 0, 0));
        QVERIFY(Backup::lostTooMuch(before, 49, 0, 0));
        QVERIFY(Backup::lostTooMuch(before, 0, 99, 0));
        QVERIFY(!Backup::lostTooMuch(before, 0, 100, 0));
        QVERIFY(!Backup::lostTooMuch(before, 40, 30, 30));
        QVERIFY(Backup::lostTooMuch({{}, 4, 6, 0, {}}, 1, 0, 6));
        QVERIFY(!Backup::lostTooMuch({{}, 10, 0, 0, {}}, 0, 0, 10));
    }

    void garbageStaysInTheOwnDirectory() {
        const QString mine(32, 'a');
        const QString other(32, 'b');
        const QString live(32, '1');
        const QString journal(32, '2');
        const QString orphan(32, '3');
        Backup::Manifest manifest;
        manifest.machine = mine;
        manifest.months["2026-01"].current = Backup::ObjectRef{live, 1, 0, 1, "e"};
        const QStringList listing{"key", "b/ab/" + orphan, "d/" + other + "/" + orphan, "d/" + mine + "/manifest",
                                  "d/" + mine + "/" + live, "d/" + mine + "/" + journal, "d/" + mine + "/" + orphan,
                                  "d/" + mine + "/note"};
        QCOMPARE(Backup::garbage(listing, manifest, {journal}), QStringList{"d/" + mine + "/" + orphan});
    }

    void scheduleDelays() {
        Backup::Schedule schedule;
        schedule.observe({}, 1000);
        QCOMPARE(schedule.dueAt(), 0);
        schedule.observe({{"2026-01", 5, false, 0}}, 1000);
        QCOMPARE(schedule.dueAt(), 1000 + Backup::Schedule::kQuietMs);
        for (int i = 1; i <= 20; ++i) schedule.observe({{"2026-01", 5 + i, false, 0}}, 1000 + i * 120000);
        QCOMPARE(schedule.dueAt(), 1000 + Backup::Schedule::kMaxWaitMs);
        schedule.observe({{"2026-01", 25, false, 0}, {"aux", 3, true, 0}}, 5000);
        QCOMPARE(schedule.dueAt(), 5000 + Backup::Schedule::kUrgentMs);
        schedule.finished({{"2026-01", 25, false, 0}});
        schedule.observe({{"2026-01", 25, false, 0}}, 9000);
        QCOMPARE(schedule.dueAt(), 0);
        QCOMPARE(Backup::backoffMs(1), 60000);
        QCOMPARE(Backup::backoffMs(30), Backup::backoffMs(6));
    }

    void restoreOnACleanMachine() {
        Machine machine;
        fill(machine);
        BACKUP_OK(machine);
        QVERIFY(Backup::dirtyMarks(machine.path()).isEmpty());
        const Restored copy = restore(m_bucket, m_master, {}, 3);
        QVERIFY2(copy.result.status.ok(), qPrintable(copy.result.status.detail));
        QVERIFY(copy.result.slices.size() >= 4);
        QCOMPARE(texts(copy.path()), texts(machine.path()));
        QCOMPARE(copy.result.messages, 12);
    }

    void logoutAndLoginRemoveNothing() {
        Machine machine;
        fill(machine);
        BACKUP_OK(machine);
        const QStringList before = objectNames(m_bucket);
        const QStringList everything = ids(machine.path());

        startOver(machine);
        BACKUP_OK(machine);
        QVERIFY(containsAll(objectNames(m_bucket), before));
        save(*machine.db, message("900", at(2026, 3, 20), "tin mới"));
        save(*machine.db, message("901", at(2026, 3, 21), "tin mới nữa"));
        BACKUP_OK(machine);
        QVERIFY(containsAll(objectNames(m_bucket), before));
        QCOMPARE(ids(restored().path()), everything + QStringList({"900", "901"}));
    }

    void anotherAccountAndBack() {
        Machine machine;
        fill(machine);
        BACKUP_OK(machine);
        const auto first = m_bucket->objects;
        const Backup::AccountState state = machine.state;

        machine.db->bindOwner("901");
        machine.db->enableBackupTracking("901");
        auto other = std::make_shared<Bucket>();
        const Backup::SecretKey otherKey = setUpKey(other);
        save(*machine.db, message("7", at(2026, 1, 9), "của tài khoản khác"));
        machine.state = Backup::loadState(machine.dir->filePath("other-account"));
        FakeStore store(other);
        const Backup::Vault vault = machine.vault(store, otherKey);
        QVERIFY(Backup::runBackup(vault, machine.state,
                                  {machine.dir->filePath("other-account"), machine.path(), "901", {}, {}, {}}).status.ok());
        QCOMPARE(m_bucket->objects, first);
        QCOMPARE(restore(other, otherKey).result.messages, 1);

        startOver(machine);
        machine.state = state;
        BACKUP_OK(machine);
        QCOMPARE(restored().result.messages, 12);
    }

    void recallLeavesNoTextInAnyObject_data() {
        QTest::addColumn<bool>("newEpoch");
        QTest::addColumn<QString>("quoteBy");
        QTest::newRow("current month") << false << QString();
        QTest::newRow("base") << true << QString();
        QTest::newRow("current month, quoted by id") << false << QStringLiteral("10");
        QTest::newRow("base, quoted by id") << true << QStringLiteral("10");
        QTest::newRow("base, quoted by client id") << true << QStringLiteral("c10");
    }

    void recallLeavesNoTextInAnyObject() {
        QFETCH(bool, newEpoch);
        QFETCH(QString, quoteBy);
        Machine machine;
        fill(machine);
        save(*machine.db, message("10", at(2026, 1, 10), kSecret));
        if (!quoteBy.isEmpty()) {
            Models::MessageItem reply = message("20", at(2026, 2, 10), "trả lời");
            reply.quoteMsgId = quoteBy;
            reply.quoteText = kSecret;
            QVERIFY(save(*machine.db, reply));
        }
        BACKUP_OK(machine);
        QVERIFY(!leaks(m_bucket, m_master, kSecret).isEmpty());
        if (newEpoch) {
            startOver(machine);
            save(*machine.db, message("902", at(2026, 3, 22), "gần đây"));
            BACKUP_OK(machine);
        }

        QVERIFY(machine.db->recordRecall("2", "10", "undo", "2", "Tin nhắn đã thu hồi", at(2026, 3, 23)));
        BACKUP_OK(machine);
        QCOMPARE(leaks(m_bucket, m_master, kSecret), QStringList());
        const Restored copy = restored();
        QVERIFY(ids(copy.path()).contains("101"));
        QVERIFY(!texts(copy.path()).join(' ').contains(kSecret));

        const int calls = m_bucket->calls;
        const auto objects = m_bucket->objects;
        BACKUP_OK(machine);
        QCOMPARE(m_bucket->objects, objects);
        QVERIFY(m_bucket->calls - calls <= 3);
    }

    void deletedAndExpiredMessagesLeaveTheBases() {
        Machine machine;
        fill(machine);
        save(*machine.db, message("10", at(2026, 1, 10), kSecret));
        Models::MessageItem fading = message("11", at(2026, 2, 10), "sắp hết hạn 8128");
        const qint64 ttl = QDateTime::currentMSecsSinceEpoch() + 1500 - fading.ts;
        QVERIFY(machine.db->saveMessage("2", fading, {{"msgId", "11"}, {"uidFrom", "2"}, {"ts", fading.ts}, {"msgType", "webchat"}, {"ttl", ttl}}));
        BACKUP_OK(machine);
        startOver(machine);
        BACKUP_OK(machine);
        QVERIFY(!leaks(m_bucket, m_master, "sắp hết hạn 8128").isEmpty());

        save(*machine.db, message("10", at(2026, 1, 10), kSecret));
        QVERIFY(machine.db->deleteMessage("10"));
        QTest::qWait(1600);
        QVERIFY(machine.state.nextExpiry > 0 && machine.state.nextExpiry <= QDateTime::currentMSecsSinceEpoch());
        BACKUP_OK(machine);
        QCOMPARE(leaks(m_bucket, m_master, kSecret), QStringList());
        QCOMPARE(leaks(m_bucket, m_master, "sắp hết hạn 8128"), QStringList());
        QCOMPARE(restored().result.messages, 12);
    }

    void hiddenChatsAreNotKept() {
        Machine machine;
        fill(machine);
        save(*machine.db, message("10", at(2026, 1, 10), kSecret), "55");
        save(*machine.db, message("12", at(2026, 4, 10), "riêng " + kSecret), "55");
        BACKUP_OK(machine);
        startOver(machine);
        save(*machine.db, message("13", at(2026, 3, 10), "mới " + kSecret), "55");
        BACKUP_OK(machine);
        QVERIFY(!leaks(m_bucket, m_master, kSecret).isEmpty());

        machine.hidden = {"55"};
        BACKUP_OK(machine);
        QCOMPARE(leaks(m_bucket, m_master, kSecret), QStringList());
        QCOMPARE(restored().result.messages, 12);

        machine.hidden = {};
        BACKUP_OK(machine);
        QVERIFY(ids(restored().path()).contains("13"));
    }

    void deletedChatWaitsForTheAnswer_data() {
        QTest::addColumn<bool>("remove");
        QTest::newRow("delete from the backup too") << true;
        QTest::newRow("keep in the backup") << false;
    }

    void deletedChatWaitsForTheAnswer() {
        QFETCH(bool, remove);
        Machine machine;
        fill(machine);
        save(*machine.db, message("10", at(2026, 1, 10), kSecret), "55");
        BACKUP_OK(machine);
        const QStringList before = objectNames(m_bucket);
        const QString january = machine.state.machine;
        const Backup::ObjectRef kept = *manifestOf(m_bucket, m_master, january).months.value("2026-01").current;

        QVERIFY(ZaloOfflineStore::deleteConversationAt(machine.path(), "55"));
        const Backup::RunResult held = machine.backup(m_bucket, m_master);
        QVERIFY2(held.status.ok(), qPrintable(status(held)));
        QCOMPARE(held.waitingChats, 1);
        QCOMPARE(manifestOf(m_bucket, m_master, january).months.value("2026-01").current->object, kept.object);
        QCOMPARE(Backup::pollChanges(machine.state, machine.account(), machine.path(), {}).waitingChats, 1);

        if (remove) {
            machine.state.purge = {"55"};
            QVERIFY(Backup::forgetDeletedChats(machine.path(), {"55"}));
        } else {
            machine.state.keep = {"55"};
        }
        BACKUP_OK(machine);
        QVERIFY(Backup::deletedChats(machine.path()).isEmpty());
        if (remove) {
            QCOMPARE(leaks(m_bucket, m_master, kSecret), QStringList());
        } else {
            QVERIFY(ids(restored().path()).contains("10"));
            QVERIFY(objectNames(m_bucket).contains("d/" + january + "/" + kept.object));
        }
        QCOMPARE(restored().result.messages, remove ? 12 : 13);
    }

    void unexplainedLossStopsBeforeAnyUpload() {
        Machine machine;
        fill(machine);
        BACKUP_OK(machine);
        const auto objects = m_bucket->objects;
        QVERIFY(sql(machine.path(), "DELETE FROM messages WHERE id IN ('200','201','202');"));
        QVERIFY(sql(machine.path(), "UPDATE backup_dirty SET removed = 0;"));
        save(*machine.db, message("300", at(2026, 3, 1), "sửa"));

        const Backup::RunResult stopped = machine.backup(m_bucket, m_master);
        QCOMPARE(stopped.losses.size(), 1);
        QCOMPARE(stopped.losses.first().month, "2026-02");
        QCOMPARE(stopped.losses.first().before, 4);
        QCOMPARE(stopped.losses.first().after, 1);
        QCOMPARE(m_bucket->objects, objects);

        machine.confirmed = {{"2026-02", 1}};
        BACKUP_OK(machine);
        QCOMPARE(restored().result.messages, 9);
    }

    void vanishedMonthKeepsItsObject() {
        Machine machine;
        fill(machine);
        BACKUP_OK(machine);
        QVERIFY(machine.db->disableBackupTracking());
        QVERIFY(sql(machine.path(), "DELETE FROM messages WHERE id LIKE '2__';"));
        QVERIFY(machine.db->enableBackupTracking(kOwner));
        const auto objects = m_bucket->objects;
        const Backup::RunResult stopped = machine.backup(m_bucket, m_master);
        QCOMPARE(stopped.losses.size(), 1);
        QCOMPARE(stopped.losses.first().after, 0);
        QCOMPARE(m_bucket->objects, objects);
        machine.confirmed = {{"2026-02", 0}};
        BACKUP_OK(machine);
        QCOMPARE(restored().result.messages, 12);
    }

    void anUnreadableManifestStopsEverything_data() {
        QTest::addColumn<QString>("fault");
        QTest::newRow("corrupted") << "corrupted";
        QTest::newRow("network") << "network";
        QTest::newRow("denied") << "denied";
    }

    void anUnreadableManifestStopsEverything() {
        QFETCH(QString, fault);
        Machine machine;
        fill(machine);
        BACKUP_OK(machine);
        const QString manifest = Backup::manifestName(machine.state.machine);
        const QString machineId = machine.state.machine;
        save(*machine.db, message("400", at(2026, 4, 1), "mới"));
        m_bucket->objects.insert("d/" + machineId + "/" + QString(32, 'f'), "orphan");
        if (fault == "corrupted") m_bucket->objects[manifest][m_bucket->objects[manifest].size() / 2] ^= 1;
        const auto objects = m_bucket->objects;
        if (fault != "corrupted") {
            m_bucket->hook = [this, manifest](const QString& call) {
                if (call == "get " + manifest) m_bucket->failAt = m_bucket->calls + 1;
            };
            if (fault == "denied") m_bucket->failure = StoreError::Auth;
        }
        const Backup::RunResult result = machine.backup(m_bucket, m_master);
        QCOMPARE(result.status.cause, fault == "corrupted" ? Cause::ManifestUnreadable
                                      : fault == "denied"  ? Cause::Auth
                                                           : Cause::Offline);
        QCOMPARE(m_bucket->objects, objects);
        QCOMPARE(machine.state.machine, machineId);
    }

    void aClonedDiskTakesANewMachineId() {
        Machine machine;
        fill(machine);
        BACKUP_OK(machine);
        const Backup::AccountState cloned = machine.state;
        save(*machine.db, message("400", at(2026, 4, 1), "từ máy gốc"));
        BACKUP_OK(machine);
        const auto original = m_bucket->objects;

        Machine clone;
        fill(clone);
        save(*clone.db, message("500", at(2026, 5, 1), "từ máy sao"));
        clone.state = cloned;
        BACKUP_OK(clone);
        QVERIFY(clone.state.machine != machine.state.machine);
        for (auto it = original.cbegin(); it != original.cend(); ++it) QCOMPARE(m_bucket->objects.value(it.key()), it.value());
        const QStringList all = ids(restored().path());
        QVERIFY(all.contains("400") && all.contains("500"));
    }

    void anOldManifestIsNotOurs() {
        Machine machine;
        fill(machine);
        BACKUP_OK(machine);
        const auto old = m_bucket->objects;
        save(*machine.db, message("400", at(2026, 4, 1), "mới"));
        BACKUP_OK(machine);
        const QString first = machine.state.machine;
        const QString manifest = Backup::manifestName(first);
        const auto newer = m_bucket->objects;
        m_bucket->objects[manifest] = old.value(manifest);
        save(*machine.db, message("401", at(2026, 4, 2), "mới nữa"));
        BACKUP_OK(machine);
        QVERIFY(machine.state.machine != first);
        for (auto it = newer.cbegin(); it != newer.cend(); ++it) {
            if (it.key() != manifest) QVERIFY(m_bucket->objects.contains(it.key()));
        }
    }

    void aLostReplyKeepsTheMachineId() {
        Machine machine;
        fill(machine);
        BACKUP_OK(machine);
        const QString id = machine.state.machine;
        save(*machine.db, message("400", at(2026, 4, 1), "mới"));
        m_bucket->failAfterApply = true;
        m_bucket->hook = [this, id](const QString& call) {
            if (call == "put " + Backup::manifestName(id)) m_bucket->failAt = m_bucket->calls + 1;
        };
        QCOMPARE(machine.backup(m_bucket, m_master).status.cause, Cause::Offline);
        m_bucket->hook = {};
        BACKUP_OK(machine);
        QCOMPARE(machine.state.machine, id);
        QCOMPARE(restored().result.messages, 13);
    }

    void failingAnyCallKeepsACompleteBackup_data() {
        QTest::addColumn<bool>("afterApply");
        QTest::newRow("request lost") << false;
        QTest::newRow("reply lost") << true;
    }

    void failingAnyCallKeepsACompleteBackup() {
        QFETCH(bool, afterApply);
        Machine machine;
        fill(machine);
        save(*machine.db, message("10", at(2025, 12, 1), kSecret));
        BACKUP_OK(machine);
        startOver(machine);
        fill(machine);
        BACKUP_OK(machine);
        const QStringList previous = texts(restored().path());

        QVERIFY(machine.db->recordRecall("2", "10", "undo", "2", "Tin nhắn đã thu hồi", at(2026, 3, 23)));
        QVERIFY(machine.db->recordRecall("2", "101", "undo", "2", "Tin nhắn đã thu hồi", at(2026, 3, 23)));
        save(*machine.db, message("400", at(2026, 4, 1), "mới"));
        const auto bucket = m_bucket->objects;
        const Backup::AccountState state = machine.state;
        const QString snapshot = machine.dir->filePath("before.db");
        const QString index = machine.account() + "/index.db";
        QVERIFY(machine.db->snapshotTo(snapshot));
        QVERIFY(QFile::copy(index, index + ".before"));
        const auto marks = Backup::dirtyMarks(machine.path());

        const int start = m_bucket->calls;
        BACKUP_OK(machine);
        const int calls = m_bucket->calls - start;
        QVERIFY(calls >= 8);
        const QStringList next = texts(restored().path());
        QVERIFY(next != previous);

        for (int failing = 1; failing <= calls; ++failing) {
            m_bucket->objects = bucket;
            machine.state = state;
            QVERIFY(QFile::remove(index));
            QVERIFY(QFile::copy(index + ".before", index));
            QVERIFY(sql(machine.path(), "DELETE FROM backup_dirty;"));
            for (const auto& mark : marks) {
                QVERIFY(sql(machine.path(), QStringLiteral("INSERT INTO backup_dirty VALUES ('%1', %2, %3, %4);")
                                                .arg(mark.month).arg(mark.gen).arg(int(mark.urgent)).arg(mark.removed)));
            }
            m_bucket->failAfterApply = afterApply;
            m_bucket->failAt = m_bucket->calls + failing;
            const Backup::RunResult result = machine.backup(m_bucket, m_master);
            m_bucket->failAt = 0;
            QVERIFY2(!result.status.ok(), qPrintable(QString::number(failing)));

            const Restored copy = restored();
            QVERIFY2(copy.result.status.ok() && copy.result.damaged == 0, qPrintable(QString::number(failing)));
            const QStringList seen = texts(copy.path());
            QVERIFY2(seen == previous || seen == next,
                     qPrintable(QStringLiteral("call %1: %2").arg(failing).arg(seen.join(' '))));

            BACKUP_OK(machine);
            QCOMPARE(texts(restored().path()), next);
            QCOMPARE(leaks(m_bucket, m_master, kSecret), QStringList());
            QCOMPARE(objectNames(m_bucket).size(),
                     Backup::objectsOf(manifestOf(m_bucket, m_master, machine.state.machine)).size());
        }
    }

    void faultsAreNamed_data() {
        QTest::addColumn<int>("error");
        QTest::addColumn<int>("cause");
        QTest::newRow("full") << int(StoreError::Quota) << int(Cause::Quota);
        QTest::newRow("expired token") << int(StoreError::Auth) << int(Cause::Auth);
        QTest::newRow("wrong clock") << int(StoreError::ClockSkew) << int(Cause::ClockSkew);
    }

    void faultsAreNamed() {
        QFETCH(int, error);
        QFETCH(int, cause);
        Machine machine;
        fill(machine);
        BACKUP_OK(machine);
        const QStringList previous = texts(restored().path());
        save(*machine.db, message("400", at(2026, 4, 1), "mới"));
        m_bucket->hook = [this, error](const QString& call) {
            if (!call.startsWith("put ")) return;
            m_bucket->failure = StoreError(error);
            m_bucket->failAt = m_bucket->calls + 1;
        };
        QCOMPARE(int(machine.backup(m_bucket, m_master).status.cause), cause);
        m_bucket->hook = {};
        QCOMPARE(texts(restored().path()), previous);
        QVERIFY(!Backup::dirtyMarks(machine.path()).isEmpty());
    }

    void cancellingUploadsNoManifest() {
        Machine machine;
        fill(machine);
        BACKUP_OK(machine);
        const QString manifest = Backup::manifestName(machine.state.machine);
        const QByteArray before = m_bucket->objects.value(manifest);
        for (int month = 1; month <= 3; ++month) save(*machine.db, message(QString::number(month * 1000), at(2026, month, 9), "x"));
        bool cancelled = false;
        m_bucket->hook = [&cancelled](const QString& call) {
            if (call.startsWith("put ")) cancelled = true;
        };
        QCOMPARE(machine.backup(m_bucket, m_master, [&cancelled] { return cancelled; }).status.cause, Cause::Cancelled);
        QCOMPARE(m_bucket->objects.value(manifest), before);
    }

    void aMissingOrReplacedKeyStopsUploads() {
        Machine machine;
        fill(machine);
        const QByteArray key = m_bucket->objects.take("key");
        QCOMPARE(machine.backup(m_bucket, m_master).status.cause, Cause::KeyMissing);
        setUpKey(m_bucket);
        QCOMPARE(machine.backup(m_bucket, m_master).status.cause, Cause::KeyChanged);
        QCOMPARE(m_bucket->objects.size(), 1);
    }

    void aWrongPassphraseNeverReplacesTheKey() {
        const QByteArray key = m_bucket->objects.value("key");
        QTemporaryDir dir;
        FakeStore store(m_bucket);
        Backup::SecretKey other;
        QCOMPARE(Backup::unlockKey(store, dir.path(), "sai", &other).cause, Cause::WrongSecret);
        Backup::PendingKey pending;
        QString recovery;
        QCOMPARE(Backup::createKey(store, dir.path(), "sai", kCheapCost, pending, &other, &recovery).cause,
                 Cause::KeyExists);
        QCOMPARE(Backup::changeKeyPassphrase(store, dir.path(), Backup::SecretKey::generate(), "khác", kCheapCost).cause,
                 Cause::KeyChanged);
        QCOMPARE(m_bucket->objects.value("key"), key);
        QVERIFY(Backup::changeKeyPassphrase(store, dir.path(), m_master, "khác", kCheapCost).ok());
        QVERIFY(Backup::unlockKey(store, dir.path(), "khác", &other).ok());
    }

    void twoMachinesAtOnce() {
        Machine first;
        Machine second;
        fill(first);
        for (int i = 0; i < 200; ++i) save(*second.db, message(QString::number(5000 + i), at(2025, 1 + i % 12, 3), "máy hai"));
        Backup::RunResult results[2];
        std::unique_ptr<QThread> threads[2];
        Machine* machines[2] = {&first, &second};
        for (int i = 0; i < 2; ++i) {
            threads[i].reset(QThread::create([this, &results, &machines, i] { results[i] = machines[i]->backup(m_bucket, m_master); }));
            threads[i]->start();
        }
        for (auto& thread : threads) thread->wait();
        QVERIFY2(results[0].status.ok(), qPrintable(status(results[0])));
        QVERIFY2(results[1].status.ok(), qPrintable(status(results[1])));
        QCOMPARE(restored().result.messages, 212);
    }

    void aDamagedObjectDoesNotBlockTheRest() {
        Machine first;
        Machine second;
        fill(first);
        save(*second.db, message("5000", at(2025, 1, 3), "máy hai"));
        BACKUP_OK(first);
        BACKUP_OK(second);
        const QString victim = "d/" + first.state.machine + "/"
            + manifestOf(m_bucket, m_master, first.state.machine).months.value("2026-02").current->object;
        m_bucket->objects[victim][40] ^= 1;
        const Restored copy = restored();
        QVERIFY(copy.result.status.ok());
        QCOMPARE(copy.result.damaged, 1);
        QCOMPARE(copy.result.messages, 9);
    }

    void deletingRemovesOnlyThisMachine() {
        Machine first;
        Machine second;
        fill(first);
        fill(second);
        BACKUP_OK(first);
        BACKUP_OK(second);
        m_bucket->objects.insert("b/ab/abcd", "media");
        const QString gone = first.state.machine;
        FakeStore store(m_bucket);
        QVERIFY(Backup::deleteMachine(first.vault(store, m_master), first.state, first.account()).ok());
        for (const QString& name : m_bucket->objects.keys()) QVERIFY(!name.startsWith("d/" + gone));
        QVERIFY(m_bucket->objects.contains("key"));
        QVERIFY(m_bucket->objects.contains("b/ab/abcd"));
        QCOMPARE(restored().result.messages, 12);
    }

    void endToEndAgainstMinio() {
        if (TestSupport::MinioServer::binary().isEmpty()) QSKIP("MinIO is not installed");
        TestSupport::MinioServer server;
        const QString started = server.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        Backup::S3Config config = server.config("backup");
        config.prefix = "tin nhắn/account";
        Backup::S3Store store(config);
        QTemporaryDir work;
        const QString temp = work.filePath("minio-tmp");
        Backup::emptyPrivateDir(temp);
        const Backup::Vault open{store, {}, temp, [] { return false; }};

        Backup::PendingKey pending;
        Backup::SecretKey master;
        QString recovery;
        Backup::Status status = Backup::createKey(store, temp, kPassphrase, kCheapCost, pending, &master, &recovery);
        QVERIFY2(status.ok(), qPrintable(status.detail));
        const auto run = [&](Machine& machine) {
            Backup::emptyPrivateDir(temp);
            return Backup::runBackup({store, master, temp, open.cancelled}, machine.state,
                                     {machine.account(), machine.path(), kOwner, {}, {}, {}});
        };

        Machine first;
        Machine second;
        QVERIFY(save(*first.db, message("100", at(2026, 1, 2), "mot")));
        QVERIFY(save(*first.db, message("101", at(2026, 2, 2), "bi thu hoi")));
        QVERIFY(save(*second.db, message("200", at(2026, 1, 3), "may hai")));
        QVERIFY(run(first).status.ok());
        QVERIFY(run(second).status.ok());
        QVERIFY(first.db->recordRecall("2", "101", "undo", "2", "Tin nhắn đã thu hồi", at(2026, 3, 1)));
        const Backup::RunResult again = run(first);
        QVERIFY2(again.status.ok(), qPrintable(again.status.detail));

        QStringList names;
        QVERIFY(store.list({}, &names).ok);
        auto bucket = std::make_shared<Bucket>();
        for (const QString& name : std::as_const(names)) {
            const QString path = work.filePath("minio-object");
            QVERIFY(store.get(name, path).ok);
            QFile file(path);
            QVERIFY(file.open(QIODevice::ReadOnly));
            bucket->objects.insert(name, file.readAll());
        }
        QVERIFY(leaks(bucket, master, "bi thu hoi").isEmpty());
        QVERIFY(!leaks(bucket, master, "may hai").isEmpty());

        Restored restored;
        restored.db = std::make_unique<ZaloOfflineStore>(restored.dir->filePath("offline.db"));
        restored.db->bindOwner(kOwner);
        Backup::emptyPrivateDir(temp);
        restored.result = Backup::prepareRestore({store, master, temp, open.cancelled}, {}, {});
        QVERIFY2(restored.result.status.ok(), qPrintable(restored.result.status.detail));
        for (const QString& slice : std::as_const(restored.result.slices)) QVERIFY(restored.db->mergeFromSnapshot(slice).ok);
        QCOMPARE(texts(restored.path()), (QStringList{"100=mot", "101=Tin nhắn đã thu hồi", "200=may hai"}));
    }


    void coveredBasesAreDropped_data() {
        QTest::addColumn<bool>("oneMissing");
        QTest::newRow("everything restored") << false;
        QTest::newRow("one message missing") << true;
    }

    void coveredBasesAreDropped() {
        QFETCH(bool, oneMissing);
        Machine machine;
        fill(machine);
        BACKUP_OK(machine);
        const QStringList everything = ids(machine.path());
        startOver(machine);
        BACKUP_OK(machine);
        const Restored all = restored();
        const Restored source = restore(m_bucket, m_master);
        for (const QString& slice : source.result.slices) QVERIFY(machine.db->mergeFromSnapshot(slice).ok);
        QCOMPARE(ids(machine.path()), everything);
        if (oneMissing) QVERIFY(sql(machine.path(), "DELETE FROM messages WHERE id = '201';"));
        BACKUP_OK(machine);

        const Backup::Manifest manifest = manifestOf(m_bucket, m_master, machine.state.machine);
        for (const QString& month : {"2026-01", "2026-02", "2026-03"}) {
            QVERIFY(manifest.months.value(month).current.has_value());
            QCOMPARE(manifest.months.value(month).bases.size(), oneMissing && month == "2026-02" ? 1 : 0);
        }
        QVERIFY(!manifest.months.value("aux").bases.isEmpty());
        QCOMPARE(objectNames(m_bucket).size(), Backup::objectsOf(manifest).size());
        QCOMPARE(ids(restored().path()), everything);
    }

    void aDamagedCurrentObjectIsExportedAgain_data() {
        QTest::addColumn<bool>("removed");
        QTest::newRow("corrupted") << false;
        QTest::newRow("removed") << true;
    }

    void aDamagedCurrentObjectIsExportedAgain() {
        QFETCH(bool, removed);
        Machine machine;
        fill(machine);
        BACKUP_OK(machine);
        const QString victim = "d/" + machine.state.machine + "/"
            + manifestOf(m_bucket, m_master, machine.state.machine).months.value("2026-02").current->object;
        if (removed) {
            m_bucket->objects.remove(victim);
            save(*machine.db, message("999", at(2026, 3, 28), "thêm"));
            BACKUP_OK(machine);
            QCOMPARE(machine.state.damaged.size(), 1);
        } else {
            m_bucket->objects[victim][40] ^= 1;
            QVERIFY(QFile::remove(QDir(machine.account()).filePath("index.db")));
        }
        const Backup::RunResult repaired = machine.backup(m_bucket, m_master);
        QVERIFY2(repaired.status.ok(), qPrintable(status(repaired)));
        QCOMPARE(repaired.damaged, 0);
        const Restored copy = restored();
        QCOMPARE(copy.result.damaged, 0);
        QCOMPARE(ids(copy.path()), ids(machine.path()));
    }

    void aDamagedBaseIsFetchedOnce() {
        Machine machine;
        fill(machine);
        BACKUP_OK(machine);
        startOver(machine);
        BACKUP_OK(machine);
        const QString object = manifestOf(m_bucket, m_master, machine.state.machine).months.value("2026-02").bases.first().object;
        const QString victim = "d/" + machine.state.machine + "/" + object;
        m_bucket->objects[victim][40] ^= 1;
        QVERIFY(QFile::remove(QDir(machine.account()).filePath("index.db")));
        m_bucket->log.clear();
        for (int run = 0; run < 2; ++run) {
            const Backup::RunResult result = machine.backup(m_bucket, m_master);
            QVERIFY2(result.status.ok(), qPrintable(status(result)));
            QCOMPARE(result.damaged, 1);
        }
        QCOMPARE(m_bucket->log.count("get " + victim), 1);
        QVERIFY(m_bucket->objects.contains(victim));
        QCOMPARE(manifestOf(m_bucket, m_master, machine.state.machine).months.value("2026-02").bases.size(), 1);
    }

    void aCancelledRunStillForgetsThePurge_data() {
        QTest::addColumn<QString>("cancelAt");
        QTest::newRow("while collecting") << QStringLiteral("list d/");
        QTest::newRow("after the manifest was stored") << QStringLiteral("manifest");
    }

    void aCancelledRunStillForgetsThePurge() {
        QFETCH(QString, cancelAt);
        Machine machine;
        fill(machine);
        save(*machine.db, message("5500", at(2026, 2, 20), "cũ"), "55");
        BACKUP_OK(machine);
        QVERIFY(sql(machine.path(), "DELETE FROM messages WHERE conv_id = '55';"));
        machine.state.purge = {"55"};
        save(*machine.db, message("5501", at(2026, 2, 21), "mới"), "55");
        bool cancelled = false;
        m_bucket->hook = [&](const QString& call) {
            const bool hit = cancelAt == "manifest" ? call.startsWith("put ") && call.endsWith("manifest")
                                                    : call.startsWith(cancelAt);
            cancelled = cancelled || hit;
        };
        QCOMPARE(machine.backup(m_bucket, m_master, [&cancelled] { return cancelled; }).status.cause, Cause::Cancelled);
        m_bucket->hook = {};
        machine.state = Backup::loadState(machine.account());

        BACKUP_OK(machine);
        QVERIFY(machine.state.purge.isEmpty());
        QVERIFY(ids(restored().path()).contains("5501"));
        QVERIFY(!ids(restored().path()).contains("5500"));
    }

    void aHeldMasterThatOpensNothingMakesNoKey() {
        Machine machine;
        fill(machine);
        BACKUP_OK(machine);
        m_bucket->objects.remove("key");
        QTemporaryDir dir;
        FakeStore store(m_bucket);
        Backup::PendingKey pending;
        Backup::SecretKey wrong = Backup::SecretKey::generate();
        QString recovery;
        QCOMPARE(Backup::createKey(store, dir.path(), kPassphrase, kCheapCost, pending, &wrong, &recovery).cause,
                 Cause::KeyLost);
        QVERIFY(!m_bucket->objects.contains("key"));
    }

private:
    static bool sql(const QString& path, const QString& statement) {
        Db::Database db = Db::Database::open(path, Db::OpenMode::ReadWrite);
        Db::Query q(db);
        return q.exec(statement);
    }
};

QTEST_GUILESS_MAIN(TestBackupRun)
#include "test_backup_run.moc"
