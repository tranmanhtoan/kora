#include "test_backup_support.h"
#include "test_http_server.h"
#include "test_permissions.h"

#include "core/backup/backup_engine.h"
#include "core/backup/folder_store.h"
#ifdef Q_OS_WIN
#include "core/network/secret_store.h"
#endif

#include "core/offline/media_archive.h"
#include "core/platform/policy.h"

#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSemaphore>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QUrlQuery>

using namespace BackupTest;
using Backup::BackupEngine;
using State = Backup::BackupEngine::State;

namespace {

const QString kSecretKey = QStringLiteral("khoa-bi-mat-thu-nghiem-123456");

QVariantMap config() {
    return {{"endpoint", "https://storage.example"}, {"bucket", "thu"}, {"accessKey", "AKIDTEST"}, {"secretKey", kSecretKey}};
}

QString prefixOf(const QString& uid) {
    return Offline::MediaArchive::accountHashOf(uid) + "/";
}

QString urlOf(const QString& id) {
    return QStringLiteral("https://photo.zdn.vn/thu/%1.jpg").arg(id);
}

QByteArray contentOf(const QString& id) {
    return id.toUtf8().repeated(400);
}

QByteArray fileContent(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

struct App {
    std::unique_ptr<QTemporaryDir> dir = std::make_unique<QTemporaryDir>();
    std::unique_ptr<ZaloOfflineStore> db;
    std::unique_ptr<Offline::MediaArchive> media = std::make_unique<Offline::MediaArchive>();
    std::shared_ptr<Bucket> bucket;
    QSet<QString> hidden;
    bool hiddenLoaded{true};
    bool online{true};
    int refreshed{0};
    std::unique_ptr<BackupEngine> engine;
    std::unique_ptr<QSignalSpy> finished;
    std::unique_ptr<QSignalSpy> recovery;
    std::unique_ptr<QSignalSpy> restored;

    explicit App(std::shared_ptr<Bucket> shared) : bucket(std::move(shared)) {
#ifdef Q_OS_WIN
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/secrets").removeRecursively();
#endif
        db = std::make_unique<ZaloOfflineStore>(dir->filePath("offline.db"));
        db->bindOwner(kOwner);
        media->setBaseDirectoryForTesting(dir->filePath("media"));
        media->bindAccount(kOwner);
        start();
    }

    void start() {
        engine = std::make_unique<BackupEngine>();
        engine->setDirectoryForTesting(dir->filePath("backup"));
        engine->setPassphraseCostForTesting(kCheapCost);
        engine->setStoreFactoryForTesting([bucket = bucket](const Backup::StoreTarget& target, const QString& account,
                                                            auto cancelled) -> std::unique_ptr<Backup::BlobStore> {
            if (target.settings.kind == Backup::kStoreFolder)
                return std::make_unique<Backup::FolderStore>(target.settings.folder, account, std::move(cancelled));
            const QString prefix = target.settings.prefix.isEmpty() ? QString() : target.settings.prefix + "/";
            return std::make_unique<FakeStore>(bucket, prefix + account + "/");
        });
        engine->setHost({db.get(), [this] { return online; }, [this] { return hidden; }, [this] { return hiddenLoaded; },
                         [] { return QStringLiteral("en"); }, [this] { ++refreshed; }, media.get()});
        media->setBackupFetcher([this](const QString& url, std::function<void(const QString&)> done) {
            engine->fetchMedia(url, std::move(done));
        });
        QObject::connect(media.get(), &Offline::MediaArchive::mediaArchived, engine.get(), &BackupEngine::mediaArchived);
        finished = std::make_unique<QSignalSpy>(engine.get(), &BackupEngine::operationFinished);
        recovery = std::make_unique<QSignalSpy>(engine.get(), &BackupEngine::recoveryKeyReady);
        restored = std::make_unique<QSignalSpy>(engine.get(), &BackupEngine::restoreFinished);
    }

    void login(const QString& uid = kOwner) {
        db->bindOwner(uid);
        media->bindAccount(uid);
        engine->sessionChanged(true, uid);
        QTRY_VERIFY(!engine->busy());
    }

    bool wait(const QString& operation) {
        for (QElapsedTimer clock; clock.elapsed() < timeout; QTest::qWait(5)) {
            for (int i = 0; i < finished->size(); ++i) {
                const QList<QVariant> args = finished->at(i);
                if (args.at(0).toString() != operation) continue;
                const bool ok = args.at(1).toBool();
                if (!ok) lastMessage = args.at(2).toString();
                finished->removeAt(i);
                return ok;
            }
        }
        lastMessage = "timed out";
        return false;
    }

    QString lastMessage;
    int timeout{20000};

    bool setUp() {
        login();
        engine->setupStore(config());
        if (!wait("setup")) return false;
        engine->createPassphrase(kPassphrase);
        return wait("passphrase");
    }

    bool join() {
        login();
        engine->setupStore(config());
        if (!wait("setup")) return false;
        engine->unlock(kPassphrase);
        return wait("unlock");
    }

    bool backUp() {
        engine->backUpNow();
        return wait("backup");
    }

    bool restore() {
        engine->restore();
        for (QElapsedTimer clock; restored->isEmpty() && clock.elapsed() < timeout;) QTest::qWait(5);
        return !restored->isEmpty() && restored->takeFirst().at(0).toBool();
    }

    void fill(const QString& prefix = {}) {
        for (int i = 0; i < 12; ++i) save(*db, message(prefix + QString::number(100 + i), at(2026, 1 + i % 3, 1 + i), "tin"));
    }

    int manifests(const QString& uid = kOwner) const {
        QMutexLocker lock(&bucket->mutex);
        int count = 0;
        for (const QString& name : bucket->objects.keys())
            count += name.startsWith(prefixOf(uid) + "d/") && name.endsWith("/manifest");
        return count;
    }

    void photo(const QString& id) {
        Models::MessageItem item = message(id, at(2026, 1, 5), {});
        item.messageType = QStringLiteral("image");
        item.href = urlOf(id);
        save(*db, item);
        QFile source(dir->filePath("source"));
        if (!source.open(QIODevice::WriteOnly) || source.write(contentOf(id)) < 0) return;
        source.close();
        media->restoreFile(item.href, source.fileName(), "2", id, "c" + id, "photos", {}, item.ts);
    }

    QString fetch(const QString& url) {
        QString path;
        bool answered = false;
        media->fetchFromBackup(url, [&](const QString& local) {
            path = local;
            answered = true;
        });
        for (QElapsedTimer clock; !answered && clock.elapsed() < timeout;) QTest::qWait(5);
        return answered ? path : QStringLiteral("no answer");
    }

    int stored() const {
        QMutexLocker lock(&bucket->mutex);
        return int(bucket->objects.keys().filter("/b/").size());
    }

    int uploads() const {
        QMutexLocker lock(&bucket->mutex);
        return int(bucket->log.filter(QRegularExpression("^put ")).size());
    }
};

struct Heartbeat {
    QTimer timer;
    QElapsedTimer gap;
    qint64 longest{0};

    Heartbeat() {
        timer.setTimerType(Qt::PreciseTimer);
        QObject::connect(&timer, &QTimer::timeout, &timer, [this] { longest = qMax(longest, gap.restart()); });
        gap.start();
        timer.start(1);
    }

    qint64 take() {
        QTest::qWait(20);
        return std::exchange(longest, 0);
    }
};

std::shared_ptr<Bucket> accountBucket(const std::shared_ptr<Bucket>& bucket) {
    auto out = std::make_shared<Bucket>();
    QMutexLocker lock(&bucket->mutex);
    for (auto it = bucket->objects.cbegin(); it != bucket->objects.cend(); ++it) {
        if (it.key().startsWith(prefixOf(kOwner))) out->objects.insert(it.key().mid(prefixOf(kOwner).size()), it.value());
    }
    return out;
}

bool anyFileContains(const QString& root, const QByteArray& needle) {
    QDirIterator it(root, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        QFile file(it.next());
        if (file.open(QIODevice::ReadOnly) && file.readAll().contains(needle)) return true;
    }
    return false;
}

}

class TestBackupEngine : public QObject {
    Q_OBJECT

private:
    std::shared_ptr<Bucket> m_bucket;

private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent");
    }

    void init() { m_bucket = std::make_shared<Bucket>(); }

    void mediaComesBackOnDemand() {
        App first(m_bucket);
        QVERIFY(first.setUp());
        first.photo("1");
        first.photo("2");
        QVERIFY2(first.backUp(), qPrintable(first.lastMessage));
        QCOMPARE(first.stored(), 2);

        App second(m_bucket);
        QVERIFY2(second.join(), qPrintable(second.lastMessage));
        QVERIFY(second.restore());
        QCOMPARE(second.media->totalFiles(), 0);
        second.media->refreshStatsNow();
        const QString path = second.fetch(urlOf("1"));
        QCOMPARE(fileContent(path), contentOf("1"));
        QCOMPARE(second.media->localPathForUrl(urlOf("1")), path);
        const int calls = m_bucket->calls;
        QCOMPARE(second.fetch(urlOf("1")), path);
        QCOMPARE(second.fetch("https://photo.zdn.vn/thu/khong-co.jpg"), QString());
        QCOMPARE(m_bucket->calls, calls);
        QTRY_VERIFY(QDir(second.dir->filePath("backup/fetch")).isEmpty());

        second.online = false;
        QCOMPARE(second.fetch(urlOf("2")), QString());
        QCOMPARE(m_bucket->calls, calls);
    }

    void aDamagedObjectIsRefused() {
        App app(m_bucket);
        QVERIFY(app.setUp());
        app.photo("1");
        QVERIFY(app.backUp());
        {
            QMutexLocker lock(&m_bucket->mutex);
            const QString name = m_bucket->objects.keys().filter("/b/").first();
            QByteArray& bytes = m_bucket->objects[name];
            bytes[bytes.size() / 2] ^= 1;
        }
        app.media->clearArchive();
        QCOMPARE(app.fetch(urlOf("1")), QString());
        QCOMPARE(app.media->localPathForUrl(urlOf("1")), QString());
        QCOMPARE(app.stored(), 1);
    }

    void aRequestIsServedBetweenTwoUploads() {
        App app(m_bucket);
        QVERIFY(app.setUp());
        app.photo("1");
        QVERIFY(app.backUp());
        app.media->clearArchive();
        app.photo("2");
        app.photo("3");
        app.photo("4");

        QSemaphore reached;
        QSemaphore resume;
        std::atomic<bool> held{false};
        m_bucket->hook = [&](const QString& call) {
            if (!call.startsWith("put ") || !call.contains("/b/") || held.exchange(true)) return;
            reached.release();
            resume.tryAcquire(1, 10000);
        };
        app.engine->backUpNow();
        QVERIFY(reached.tryAcquire(1, 10000));
        QString path;
        app.media->fetchFromBackup(urlOf("1"), [&path](const QString& local) { path = local; });
        resume.release();
        QVERIFY(app.wait("backup"));
        QTRY_VERIFY(!path.isEmpty());
        m_bucket->hook = {};
        const QStringList media = m_bucket->log.filter("/b/");
        const qsizetype got = media.indexOf(QRegularExpression("^get .*"));
        QVERIFY(got >= 0);
        QVERIFY(media.mid(got).filter(QRegularExpression("^put ")).size() >= 2);
    }

    void largeFilesAreReportedAndTheRestContinues() {
        App app(m_bucket);
        QVERIFY(app.setUp());
        app.engine->setMediaLimitsForTesting(contentOf("1").size(), 0);
        app.photo("1");
        app.photo("2");
        app.photo("3");
        app.photo("much-too-large");
        QVERIFY(app.backUp());
        QCOMPARE(app.engine->skippedMediaCount(), 1);
        QCOMPARE(app.stored(), 1);
        QVERIFY(app.engine->pendingChanges());
        for (int files = 2; files <= 3; ++files) {
            app.engine->refresh();
            QVERIFY(app.wait("backup"));
            QCOMPARE(app.stored(), files);
        }
        QVERIFY(!app.engine->pendingChanges());
    }

    void aRecalledPhotoLeavesAfterAMinute() {
        App app(m_bucket);
        QVERIFY(app.setUp());
        app.photo("1");
        QVERIFY(app.backUp());
        QCOMPARE(app.stored(), 1);
        QVERIFY(app.db->recordRecall("2", "1", "undo", "2", "Tin nhắn đã thu hồi", at(2026, 1, 6)));
        app.engine->refresh();
        QTest::qWait(100);
        app.engine->advanceClockForTesting(61000);
        app.engine->refresh();
        QVERIFY2(app.wait("backup"), qPrintable(app.lastMessage));
        QCOMPARE(app.stored(), 0);
    }

    void loggingOutDuringAnUploadIsNotAnError() {
        App app(m_bucket);
        QVERIFY(app.setUp());
        app.photo("1");
        app.photo("2");
        QSemaphore reached;
        QSemaphore resume;
        m_bucket->hook = [&](const QString& call) {
            if (!call.startsWith("put ") || !call.contains("/b/")) return;
            reached.release();
            resume.tryAcquire(1, 10000);
        };
        app.engine->backUpNow();
        QVERIFY(reached.tryAcquire(1, 10000));
        app.media->clearArchive();
        app.engine->sessionChanged(false, {});
        resume.release(10);
        QCOMPARE(app.engine->state(), State::Detached);
        QVERIFY(app.engine->lastError().isEmpty());
        m_bucket->hook = {};
        app.login();
        QVERIFY(app.engine->lastError().isEmpty());
        QCOMPARE(m_bucket->log.filter(QRegularExpression("^remove .*/b/")).size(), 0);
    }

    void setUpBackUpAndRestoreElsewhere() {
        App first(m_bucket);
        QCOMPARE(first.engine->state(), State::Detached);
        first.login();
        QCOMPARE(first.engine->state(), State::NotConfigured);
        first.engine->setupStore(config());
        QVERIFY2(first.wait("setup"), qPrintable(first.lastMessage));
        QCOMPARE(first.engine->state(), State::NeedsPassphrase);
        QVERIFY(first.db->backupTrackingEnabled());
        first.fill();
        first.engine->createPassphrase(kPassphrase);
        QVERIFY2(first.wait("passphrase"), qPrintable(first.lastMessage));
        QCOMPARE(first.engine->state(), State::Ready);
        QCOMPARE(first.recovery->size(), 1);
        const QString recovery = first.recovery->first().first().toString();
        QVERIFY(!recovery.isEmpty());
#ifdef Q_OS_WIN
        QVERIFY(first.engine->keyringAvailable());
#else
        QVERIFY(!first.engine->keyringAvailable());
#endif
        QVERIFY2(first.backUp(), qPrintable(first.lastMessage));
        QCOMPARE(first.engine->messageCount(), 12);
        QVERIFY(first.engine->lastSuccessTime() > 0);
        QVERIFY(first.engine->lastError().isEmpty());
        for (const QString& secret : {kSecretKey, kPassphrase, recovery})
            QVERIFY(!anyFileContains(first.dir->path(), secret.toUtf8()));
        QVERIFY(QDir(first.dir->filePath("backup/tmp")).isEmpty());

        const QByteArray key = m_bucket->objects.value(prefixOf(kOwner) + "key");
        App second(m_bucket);
        second.login();
        second.engine->setupStore(config());
        QVERIFY(second.wait("setup"));
        QCOMPARE(second.engine->state(), State::Locked);
        second.engine->createPassphrase("khac");
        QVERIFY(!second.wait("passphrase"));
        second.engine->unlock("sai");
        QVERIFY(!second.wait("unlock"));
        QCOMPARE(second.lastMessage, "Wrong passphrase or recovery key.");
        QCOMPARE(second.engine->state(), State::Locked);
        QCOMPARE(m_bucket->objects.value(prefixOf(kOwner) + "key"), key);
        second.engine->useRecoveryKey(recovery);
        QVERIFY2(second.wait("recovery"), qPrintable(second.lastMessage));
        second.engine->setSliceRowsForTesting(5);
        QVERIFY(second.restore());
        QCOMPARE(ids(second.db->databasePath()), ids(first.db->databasePath()));
        QCOMPARE(second.refreshed, 1);
        QCOMPARE(second.engine->state(), State::Ready);

        second.engine->changePassphrase("cum moi");
        QVERIFY2(second.wait("change"), qPrintable(second.lastMessage));
        first.engine->unlock("cum moi");
        QVERIFY2(first.wait("unlock"), qPrintable(first.lastMessage));
    }

#ifdef Q_OS_WIN
    void theProtectedDeviceKeyUnlocksAfterARestart() {
        App app(m_bucket);
        QVERIFY(app.setUp());
        app.engine.reset();
        app.start();
        app.login();
        QCOMPARE(app.engine->state(), State::Ready);
        app.fill();
        QVERIFY2(app.backUp(), qPrintable(app.lastMessage));
    }
#else
    void withoutAKeyringNothingUnlocksByItself() {
        App app(m_bucket);
        QVERIFY(app.setUp());
        app.engine.reset();
        app.start();
        app.login();
        QCOMPARE(app.engine->state(), State::NeedsCredentials);
        QCOMPARE(app.engine->bucket(), "thu");
        app.engine->backUpNow();
        QVERIFY(!app.wait("backup"));
        QVERIFY(app.join());
        QCOMPARE(app.engine->state(), State::Ready);
    }
#endif

    void noUploadBeforeTheHiddenListOrWhileOffline() {
        App app(m_bucket);
        QVERIFY(app.setUp());
        app.fill();
        const int uploads = app.uploads();
        app.hiddenLoaded = false;
        QCOMPARE(app.engine->state(), State::WaitingForChats);
        app.engine->backUpNow();
        QVERIFY(!app.wait("backup"));
        app.engine->restore();
        QCOMPARE(app.restored->size(), 1);
        for (int i = 0; i < 2; ++i) {
            app.engine->advanceClockForTesting(3600000);
            app.engine->refresh();
            QTest::qWait(100);
        }
        app.hiddenLoaded = true;
        app.online = false;
        QCOMPARE(app.engine->state(), State::Offline);
        app.engine->advanceClockForTesting(3600000);
        app.engine->refresh();
        QTest::qWait(200);
        QCOMPARE(app.uploads(), uploads);
    }

    void changesAreBackedUpOnSchedule() {
        App app(m_bucket);
        QVERIFY(app.setUp());
        app.fill();
        app.engine->refresh();
        QTest::qWait(300);
        QCOMPARE(app.manifests(), 0);
        app.engine->advanceClockForTesting(Backup::Schedule::kQuietMs + 1000);
        app.engine->refresh();
        QVERIFY2(app.wait("backup"), qPrintable(app.lastMessage));
        QCOMPARE(app.manifests(), 1);

        QVERIFY(app.db->recordRecall("2", "100", "undo", "2", "Tin nhắn đã thu hồi", at(2026, 3, 1)));
        app.engine->refresh();
        QTest::qWait(300);
        QCOMPARE(app.finished->size(), 0);
        app.engine->advanceClockForTesting(Backup::Schedule::kUrgentMs + 1000);
        app.engine->refresh();
        QVERIFY2(app.wait("backup"), qPrintable(app.lastMessage));
    }

    void clearingTheCacheAbortsTheRun() {
        App app(m_bucket);
        QVERIFY(app.setUp());
        app.fill();
        QSemaphore reached;
        QSemaphore resume;
        std::atomic<bool> held{false};
        m_bucket->hook = [&](const QString& call) {
            if (!call.startsWith("put ") || held.exchange(true)) return;
            reached.release();
            resume.tryAcquire(1, 10000);
        };
        app.engine->backUpNow();
        QVERIFY(reached.tryAcquire(1, 10000));
        QVERIFY(app.db->clearCache());
        QCOMPARE(app.engine->state(), State::Detached);
        resume.release();
        app.engine->sessionChanged(true, kOwner);
        QCOMPARE(app.engine->state(), State::Detached);
        app.engine.reset();
        QCOMPARE(app.manifests(), 0);
        m_bucket->hook = {};

        app.start();
        app.engine->sessionChanged(false, {});
        QVERIFY(app.join());
        QVERIFY(app.db->backupTrackingEnabled());
    }

    void hidingAChatDuringARunKeepsItOut() {
        App app(m_bucket);
        QVERIFY(app.setUp());
        app.fill();
        save(*app.db, message("900", at(2026, 1, 9), "rieng"), "55");
        QSemaphore reached;
        QSemaphore resume;
        std::atomic<bool> held{false};
        m_bucket->hook = [&](const QString& call) {
            if (!call.startsWith("put ") || held.exchange(true)) return;
            reached.release();
            resume.tryAcquire(1, 10000);
        };
        app.engine->backUpNow();
        QVERIFY(reached.tryAcquire(1, 10000));
        app.hidden = {"55"};
        app.engine->hiddenChanged();
        resume.release();
        QVERIFY(!app.wait("backup"));
        QCOMPARE(app.manifests(), 0);
        QVERIFY2(app.backUp(), qPrintable(app.lastMessage));
        QCOMPARE(app.engine->messageCount(), 12);
    }

    void theLossStopAsksThenContinues() {
        App app(m_bucket);
        QVERIFY(app.setUp());
        app.fill();
        QVERIFY(app.backUp());
        {
            Db::Database db = Db::Database::open(app.db->databasePath(), Db::OpenMode::ReadWrite);
            Db::Query q(db);
            QVERIFY(q.exec(u"DELETE FROM messages WHERE id IN ('100','103','106');"));
            QVERIFY(q.exec(u"UPDATE backup_dirty SET removed = 0;"));
        }
        const int uploads = app.uploads();
        QVERIFY(app.backUp());
        QCOMPARE(app.engine->state(), State::NeedsConfirmation);
        QCOMPARE(app.engine->suspiciousMonths().size(), 1);
        QCOMPARE(app.engine->suspiciousMonths().first().toMap().value("after").toInt(), 1);
        QCOMPARE(app.uploads(), uploads);
        app.engine->advanceClockForTesting(3600000);
        app.engine->refresh();
        QTest::qWait(200);
        QCOMPARE(app.uploads(), uploads);
        app.engine->continueBackup();
        QVERIFY2(app.wait("backup"), qPrintable(app.lastMessage));
        QCOMPARE(app.engine->state(), State::Ready);
        QCOMPARE(app.engine->messageCount(), 9);
    }

    void deletedChatsAreAskedAbout() {
        App app(m_bucket);
        QVERIFY(app.setUp());
        app.fill();
        save(*app.db, message("900", at(2026, 1, 9), "rieng"), "55");
        QVERIFY(app.backUp());
        QVERIFY(ZaloOfflineStore::deleteConversationAt(app.db->databasePath(), "55"));
        app.engine->refresh();
        QTRY_COMPARE(app.engine->waitingDeletedChats(), 1);
        app.engine->answerDeletedChats(true);
        QVERIFY2(app.wait("chats"), qPrintable(app.lastMessage));
        QVERIFY2(app.wait("backup"), qPrintable(app.lastMessage));
        QCOMPARE(app.engine->waitingDeletedChats(), 0);
        QCOMPARE(app.engine->messageCount(), 12);
    }

    void accountsStayApart() {
        App app(m_bucket);
        QVERIFY(app.setUp());
        app.fill();
        QVERIFY(app.backUp());
        const auto first = m_bucket->objects;

        app.db->bindOwner("901");
        QCOMPARE(app.engine->state(), State::Detached);
        app.login("901");
        QCOMPARE(app.engine->state(), State::NotConfigured);
        app.engine->setupStore(config());
        QVERIFY(app.wait("setup"));
        QCOMPARE(app.engine->state(), State::NeedsPassphrase);
        app.engine->createPassphrase(kPassphrase);
        QVERIFY(app.wait("passphrase"));
        app.fill("9");
        QVERIFY(app.backUp());
        QCOMPARE(app.manifests("901"), 1);
        for (auto it = first.cbegin(); it != first.cend(); ++it) QCOMPARE(m_bucket->objects.value(it.key()), it.value());

        app.engine->sessionChanged(false, {});
        QVERIFY(app.db->clearCache());
        QVERIFY(app.join());
        QVERIFY(app.restore());
        QCOMPARE(ids(app.db->databasePath()).size(), 12);
        QVERIFY(!ids(app.db->databasePath()).contains("9100"));
    }

    void disconnectKeepsAndDeleteNeedsConfirmation() {
        App app(m_bucket);
        QVERIFY(app.setUp());
        app.fill();
        QVERIFY(app.backUp());
        const auto objects = m_bucket->objects;
        app.engine->disconnectStore();
        QVERIFY2(app.wait("disconnect"), qPrintable(app.lastMessage));
        QCOMPARE(app.engine->state(), State::NotConfigured);
        QVERIFY(!app.db->backupTrackingEnabled());
        QCOMPARE(m_bucket->objects, objects);

        QVERIFY(app.join());
        QVERIFY2(app.backUp(), qPrintable(app.lastMessage));
        QCOMPARE(app.manifests(), 1);
        app.engine->deleteRemoteBackup(false);
        QVERIFY(!app.wait("delete"));
        QCOMPARE(app.manifests(), 1);
        app.engine->deleteRemoteBackup(true);
        QVERIFY2(app.wait("delete"), qPrintable(app.lastMessage));
        QCOMPARE(app.manifests(), 0);
        QVERIFY(m_bucket->objects.contains(prefixOf(kOwner) + "key"));
        QCOMPARE(app.engine->state(), State::NotConfigured);
    }
    void aRecallIsNotLostAtLogout_data() {
        QTest::addColumn<bool>("inBase");
        QTest::addColumn<bool>("failedRun");
        QTest::newRow("current month") << false << false;
        QTest::newRow("current month, one failed run") << false << true;
        QTest::newRow("base") << true << false;
        QTest::newRow("base, one failed run") << true << true;
    }

    void aRecallIsNotLostAtLogout() {
        QFETCH(bool, inBase);
        QFETCH(bool, failedRun);
        const QString secret = QStringLiteral("noi dung se thu hoi 5521");
        App app(m_bucket);
        QVERIFY(app.setUp());
        app.fill();
        QVERIFY(save(*app.db, message("555", at(2026, 2, 9), secret)));
        QVERIFY2(app.backUp(), qPrintable(app.lastMessage));
        const auto logOut = [&app] {
            QVERIFY(app.db->clearCache());
            app.engine->sessionChanged(false, {});
        };
        if (inBase) {
            logOut();
            QVERIFY2(app.join(), qPrintable(app.lastMessage));
            QVERIFY2(app.backUp(), qPrintable(app.lastMessage));
        }

        QVERIFY(app.db->recordRecall("2", "555", "undo", "2", "Tin nhắn đã thu hồi", at(2026, 3, 1)));
        logOut();
        const QString file = app.dir->filePath("backup/" + Offline::MediaArchive::accountHashOf(kOwner) + "/tombstones.json");
        QVERIFY(QFile::exists(file));
        QCOMPARE(QFile::permissions(file) & (QFile::ReadGroup | QFile::ReadOther), TestSupport::kReadableByOthers);
        QVERIFY(!anyFileContains(app.dir->filePath("backup"), secret.toUtf8()));
        app.engine.reset();
        app.start();
        QVERIFY2(app.join(), qPrintable(app.lastMessage));
        if (failedRun) {
            m_bucket->down = true;
            QVERIFY(!app.backUp());
            m_bucket->down = false;
            QVERIFY(QFile::exists(file));
        }
        QVERIFY2(app.backUp(), qPrintable(app.lastMessage));
        QVERIFY(!QFile::exists(file));

        const auto stored = accountBucket(m_bucket);
        FakeStore store(stored);
        Backup::SecretKey master;
        QTemporaryDir temp;
        QVERIFY(Backup::unlockKey(store, temp.path(), kPassphrase, &master).ok());
        QCOMPARE(leaks(stored, master, secret), QStringList());
        QVERIFY(app.restore());
        QVERIFY(texts(app.db->databasePath()).contains("555=Tin nhắn đã thu hồi"));
    }

    void aLostKeyObjectIsWrittenAgain() {
        App app(m_bucket);
        QVERIFY(app.setUp());
        app.fill();
        QVERIFY(app.backUp());
        m_bucket->objects.remove(prefixOf(kOwner) + "key");
        save(*app.db, message("700", at(2026, 1, 20), "sau khi mat khoa"));
        QVERIFY(!app.backUp());
        QCOMPARE(app.engine->state(), State::NeedsPassphrase);
        app.engine->createPassphrase("cum moi");
        QVERIFY2(app.wait("passphrase"), qPrintable(app.lastMessage));
        QVERIFY2(app.backUp(), qPrintable(app.lastMessage));

        App other(m_bucket);
        other.login();
        other.engine->setupStore(config());
        QVERIFY(other.wait("setup"));
        other.engine->unlock("cum moi");
        QVERIFY2(other.wait("unlock"), qPrintable(other.lastMessage));
        QCOMPARE(other.engine->machineCount(), 0);
        QVERIFY(other.restore());
        QCOMPARE(other.engine->machineCount(), 1);
        QCOMPARE(ids(other.db->databasePath()).size(), 13);
    }

    void withoutTheMasterKeyAnotherFolderIsTheWayOn() {
        App first(m_bucket);
        QVERIFY(first.setUp());
        first.fill();
        QVERIFY(first.backUp());
        m_bucket->objects.remove(prefixOf(kOwner) + "key");
        const auto before = m_bucket->objects;

        App app(m_bucket);
        app.login();
        app.engine->setupStore(config());
        QVERIFY(app.wait("setup"));
        QCOMPARE(app.engine->state(), State::NeedsPassphrase);
        app.engine->createPassphrase(kPassphrase);
        QVERIFY(!app.wait("passphrase"));
        QCOMPARE(app.lastMessage, "The backup there cannot be opened any more. Choose another folder.");
        QCOMPARE(app.recovery->size(), 0);
        QCOMPARE(m_bucket->objects, before);

        QVariantMap elsewhere = config();
        elsewhere.insert("prefix", "khac");
        app.engine->setupStore(elsewhere);
        QVERIFY2(app.wait("setup"), qPrintable(app.lastMessage));
        app.engine->createPassphrase(kPassphrase);
        QVERIFY2(app.wait("passphrase"), qPrintable(app.lastMessage));
        app.fill();
        QVERIFY2(app.backUp(), qPrintable(app.lastMessage));
        for (auto it = before.cbegin(); it != before.cend(); ++it) QCOMPARE(m_bucket->objects.value(it.key()), it.value());
    }

    void pendingChangesAndStorageErrors() {
        App app(m_bucket);
        QVERIFY(app.setUp());
        app.fill();
        app.engine->refresh();
        QTRY_VERIFY(app.engine->pendingChanges());
        QVERIFY(app.backUp());
        QVERIFY(!app.engine->pendingChanges());

        m_bucket->failure = StoreError::Other;
        m_bucket->failureCode = "InternalError";
        m_bucket->down = true;
        app.engine->testConnection(config());
        QVERIFY(!app.wait("test"));
        QCOMPARE(app.lastMessage, "The storage reported an error.");
        QCOMPARE(app.engine->lastError(), app.lastMessage);
        QVERIFY(!app.backUp());
        QCOMPARE(app.lastMessage, "The storage reported an error. It will be retried.");
        QCOMPARE(app.engine->lastError(), app.lastMessage);
    }

    void movingToAFolderCopiesTheBackup() {
        App app(m_bucket);
        QVERIFY(app.setUp());
        app.fill();
        QVERIFY(app.backUp());
        const auto before = m_bucket->objects;

        QTemporaryDir place;
        const QVariantMap folder{{"kind", "folder"}, {"folder", place.filePath("Nola backup")}};
        app.engine->moveStore(folder);
        QVERIFY2(app.wait("move"), qPrintable(app.lastMessage));
        QCOMPARE(app.engine->kind(), "folder");
        QCOMPARE(app.engine->state(), State::Ready);
        QCOMPARE(m_bucket->objects, before);
        save(*app.db, message("700", at(2026, 1, 20), "sau khi chuyen"));
        QVERIFY2(app.backUp(), qPrintable(app.lastMessage));
        QCOMPARE(m_bucket->objects, before);

        App other(m_bucket);
        other.login();
        other.engine->setupStore(folder);
        QVERIFY2(other.wait("setup"), qPrintable(other.lastMessage));
        other.engine->unlock(kPassphrase);
        QVERIFY2(other.wait("unlock"), qPrintable(other.lastMessage));
        QVERIFY(other.restore());
        QCOMPARE(ids(other.db->databasePath()).size(), 13);
    }

    void aDisallowedPlaceStopsBackingUp() {
        App app(m_bucket);
        QVERIFY(app.setUp());
        app.fill();
        QVERIFY(app.backUp());
        app.engine->setAllowedKinds({"folder"});
        QCOMPARE(app.engine->state(), State::NotAllowed);
        const auto before = m_bucket->objects;
        save(*app.db, message("700", at(2026, 1, 20), "khong duoc len"));
        app.engine->backUpNow();
        QVERIFY(!app.wait("backup"));
        app.engine->setupStore(config());
        QVERIFY(!app.wait("setup"));
        QCOMPARE(app.lastMessage, "Your company does not allow backups to this place.");
        QCOMPARE(m_bucket->objects, before);
        QVERIFY(app.restore());

        QTemporaryDir place;
        app.engine->moveStore({{"kind", "folder"}, {"folder", place.filePath("Nola backup")}});
        QVERIFY2(app.wait("move"), qPrintable(app.lastMessage));
        QCOMPARE(app.engine->state(), State::Ready);
    }

    void policyFixesTheStoreAndKeepsBackupOn() {
        QTemporaryDir dir;
        QFile file(dir.filePath("policy.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({"BackupS3Bucket":"company-bucket","BackupRequired":true})");
        file.close();
        const auto restorePolicy = qScopeGuard([] { Platform::Policy::load({}); });
        App app(m_bucket);
        QVERIFY(app.setUp());
        Platform::Policy::load({file.fileName()});
        QCOMPARE(app.engine->state(), State::NotAllowed);
        app.engine->disconnectStore();
        QVERIFY(!app.wait("disconnect"));
        QCOMPARE(app.lastMessage, "Your company requires backup to stay on.");
        app.engine->moveStore(config());
        QVERIFY2(app.wait("move"), qPrintable(app.lastMessage));
        QCOMPARE(app.engine->bucket(), "company-bucket");
        QCOMPARE(app.engine->state(), State::Ready);
    }

    void signingInConnectsTheDrive() {
        TestSupport::HttpServer server([](const TestSupport::HttpRequest&, int) {
            return TestSupport::HttpReply{200, R"({"access_token":"a-1","refresh_token":"r-1","expires_in":3600})"};
        });
        Backup::CloudApps apps;
        apps.google = Backup::googleApp("synthetic-client", "synthetic-secret");
        apps.google.tokenUrl = server.url().resolved(QUrl("/token"));
        apps.google.apiUrl = server.url();
        QUrl opened;
        const auto browser = [&opened](const QUrl& url) {
            opened = url;
            return true;
        };
        App app(m_bucket);
        app.engine->setCloudForTesting(apps);
        app.engine->setBrowser(browser);
        app.login();

        app.engine->signIn("drive", false);
        QVERIFY(app.engine->signingIn());
        app.engine->cancel();
        QVERIFY(!app.wait("setup"));
        QCOMPARE(app.engine->state(), State::NotConfigured);

        app.engine->signIn("drive", false);
        const QUrlQuery query(opened);
        const QUrl redirect(query.queryItemValue("redirect_uri", QUrl::FullyDecoded));
        QTcpSocket browserSocket;
        browserSocket.connectToHost(QHostAddress::LocalHost, quint16(redirect.port()));
        QVERIFY(browserSocket.waitForConnected(5000));
        browserSocket.write("GET /?code=c&state=" + query.queryItemValue("state", QUrl::FullyDecoded).toLatin1()
                            + " HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
        QVERIFY2(app.wait("setup"), qPrintable(app.lastMessage));
        QCOMPARE(app.engine->kind(), "drive");
        QCOMPARE(app.engine->state(), State::NeedsPassphrase);

        QFile state(app.dir->filePath("backup/" + Offline::MediaArchive::accountHashOf(kOwner) + "/state.json"));
        QVERIFY(state.open(QIODevice::ReadOnly));
        const QByteArray saved = state.readAll();
        QVERIFY(saved.contains("\"drive\""));
        QVERIFY(!saved.contains("r-1"));
        QVERIFY(!saved.contains("a-1"));
    }

#ifdef Q_OS_WIN
    void anOlderStateAndSecretStillLoad() {
        App app(m_bucket);
        QVERIFY(app.setUp());
        app.engine.reset();

        const QString account = Offline::MediaArchive::accountHashOf(kOwner);
        QFile file(app.dir->filePath("backup/" + account + "/state.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
        file.close();
        QJsonObject store = root.value("store").toObject();
        for (const char* key : {"kind", "folder", "account", "recycles"}) store.remove(QLatin1String(key));
        root.insert("store", store);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(QJsonDocument(root).toJson());
        file.close();
        QByteArray slot = kSecretKey.toUtf8();
        slot.append(512 - slot.size(), '\0');
        namespace SecretStore = Zalos::Core::Network::SecretStore;
        QCOMPARE(SecretStore::store("backup-s3/" + account, "Nola backup storage", slot, true), SecretStore::Status::Ok);

        app.start();
        app.login();
        QCOMPARE(app.engine->kind(), "s3");
        QCOMPARE(app.engine->state(), State::Ready);
    }
#endif

    void longestMainThreadStall() {
        const int total = qEnvironmentVariableIntValue("ZALOS_BACKUP_MEASURE");
        if (total <= 0) QSKIP("set ZALOS_BACKUP_MEASURE to a message count, for example 500000");

        App first(m_bucket);
        first.timeout = 600000;
        {
            Db::Database db = Db::Database::open(first.db->databasePath(), Db::OpenMode::ReadWrite);
            Db::Query q(db);
            QVERIFY(q.prepare(QStringLiteral(
                "WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < ?1) "
                "INSERT INTO messages (id, conv_id, sender_id, sender_name, text, ts, cli_msg_id, message_type, is_mine, status) "
                "SELECT CAST(1000000 + i AS TEXT), CAST(i % 200 AS TEXT), '2', 'Người 2', "
                "'tin nhắn thử nghiệm số ' || i || ' ' || lower(hex(randomblob(24))), "
                "?2 + i * (63072000000 / ?1), 'c' || i, 'text', i % 2, 'sent' FROM n;")));
            q.bindInt64(1, total);
            q.bindInt64(2, at(2024, 1, 1));
            QVERIFY2(q.exec(), qPrintable(q.lastErrorText()));
        }
        first.login();
        Heartbeat heartbeat;
        QElapsedTimer clock;
        const auto measure = [&](const char* step) {
            const qint64 took = clock.restart();
            qInfo("%s: longest main-thread stall %lld ms, took %lld ms", step, heartbeat.take(), took);
            clock.restart();
        };
        clock.start();
        first.engine->setupStore(config());
        QVERIFY2(first.wait("setup"), qPrintable(first.lastMessage));
        measure("setup (first tracking)");
        first.engine->createPassphrase(kPassphrase);
        QVERIFY2(first.wait("passphrase"), qPrintable(first.lastMessage));
        measure("passphrase");
        QVERIFY2(first.backUp(), qPrintable(first.lastMessage));
        measure("first backup");
        QCOMPARE(first.engine->messageCount(), total);
        save(*first.db, message("2000000", at(2025, 12, 30), "tin moi"));
        heartbeat.take();
        clock.restart();
        QVERIFY2(first.backUp(), qPrintable(first.lastMessage));
        measure("second backup");

        App second(m_bucket);
        second.timeout = 600000;
        QVERIFY(second.join());
        heartbeat.take();
        clock.restart();
        QVERIFY(second.restore());
        measure("restore into an empty database");
        qInfo("longest single merge call: %lld ms", second.engine->longestMergeMsForTesting());
        QVERIFY(second.restore());
        measure("restore again over the same messages");
        qInfo("longest single merge call: %lld ms", second.engine->longestMergeMsForTesting());
        QCOMPARE(query(second.db->databasePath(), QStringLiteral("SELECT count(*) FROM messages;")),
                 QStringList{QString::number(total + 1)});
    }

};

QTEST_GUILESS_MAIN(TestBackupEngine)
#include "test_backup_engine.moc"
