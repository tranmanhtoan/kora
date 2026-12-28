#include "test_backup_support.h"
#include "test_minio.h"

#include "core/backup/backup_media.h"
#include "core/backup/s3_store.h"
#include "core/offline/media_archive.h"
#include "core/platform/avatar_image_provider.h"

#include <QImage>
#include <QSignalSpy>
#include <QStandardPaths>

using namespace BackupTest;
using Offline::MediaArchive;

namespace {

const QString kThread = QStringLiteral("2");

QString urlOf(const QString& name) {
    return QStringLiteral("https://photo.zdn.vn/thu/%1.jpg").arg(name);
}

QByteArray contentOf(const QString& url) {
    return url.toUtf8().repeated(50);
}

struct Device {
    Machine machine;
    QTemporaryDir dir;
    MediaArchive archive;
    qint64 maxBytes{Backup::kMaxPlainSize};
    qint64 budgetMs{60000};
    qint64 retryMs{0};
    qint64 fullCheckMs{24 * 60 * 60 * 1000};

    Device() {
        archive.setBaseDirectoryForTesting(dir.filePath("media"));
        archive.bindAccount(kOwner);
    }

    ZaloOfflineStore& db() { return *machine.db; }

    void keep(const QString& id, const QString& url, const QString& conv = kThread) {
        const QString source = dir.filePath("source");
        QFile file(source);
        if (!file.open(QIODevice::WriteOnly) || file.write(contentOf(url)) < 0) return;
        file.close();
        archive.restoreFile(url, source, conv, id, "c" + id, "photos", {}, at(2026, 1, 5));
    }

    bool receive(const QString& id, const QString& url, const QString& conv = kThread) {
        Models::MessageItem item = message(id, at(2026, 1, 5), {});
        item.messageType = QStringLiteral("image");
        item.href = url;
        item.mediaUrl = url;
        return save(db(), item, conv);
    }

    void photo(const QString& id, const QString& url, const QString& conv = kThread) {
        receive(id, url, conv);
        keep(id, url, conv);
    }

    bool recall(const QString& id, const QString& conv = kThread) {
        return db().recordRecall(conv, id, "undo", "2", "Tin nhắn đã thu hồi", at(2026, 1, 6));
    }

    Backup::RunResult run(const std::shared_ptr<Bucket>& bucket, const Backup::SecretKey& master,
                          std::function<bool()> cancelled = {}) {
        FakeStore store(bucket);
        const Backup::Vault open = machine.vault(store, master, std::move(cancelled));
        Backup::RunInput input{machine.account(), machine.path(), machine.db->ownerUid(), machine.hidden,
                               machine.confirmed, {}};
        input.mediaIndex = archive.indexDatabasePath();
        input.mediaDirectory = archive.accountDirectory();
        input.maxMediaBytes = maxBytes;
        input.mediaBudgetMs = budgetMs;
        input.blockedRetryMs = retryMs;
        input.fullCheckMs = fullCheckMs;
        return Backup::runBackup(open, machine.state, input);
    }

    bool restoreFrom(const std::shared_ptr<Bucket>& bucket, const Backup::SecretKey& master) {
        FakeStore store(bucket);
        const Backup::RestoreResult result = Backup::prepareRestore(machine.vault(store, master), {}, {});
        for (const QString& slice : result.slices) {
            if (!db().mergeFromSnapshot(slice).ok) return false;
        }
        return result.status.ok();
    }
};

QString status(const Backup::RunResult& result) {
    return QStringLiteral("chat %1 %2, media %3 %4").arg(int(result.status.cause)).arg(result.status.detail)
        .arg(int(result.media.cause)).arg(result.media.detail);
}

#define RUN_OK(device)                                                                                      \
    do {                                                                                                    \
        const Backup::RunResult runResult = (device).run(m_bucket, m_master);                               \
        QVERIFY2(runResult.status.ok() && runResult.media.ok() && runResult.losses.isEmpty(),               \
                 qPrintable(status(runResult)));                                                            \
    } while (false)

}

class TestBackupMedia : public QObject {
    Q_OBJECT

private:
    std::shared_ptr<Bucket> m_bucket;
    Backup::SecretKey m_master;

    QString object(const QString& url) const {
        return Backup::mediaObjectName(m_master, MediaArchive::urlHashOf(url));
    }

    bool stored(const QString& url) const { return m_bucket->objects.contains(object(url)); }

    QStringList media() const {
        QStringList names;
        for (const QString& name : m_bucket->objects.keys()) {
            if (name.startsWith("b/")) names << name;
        }
        return names;
    }

    QByteArray open(const QString& url) const {
        QTemporaryDir dir;
        FakeStore store(m_bucket);
        const Backup::Vault vault{store, m_master, dir.path(), [] { return false; }};
        if (!Backup::downloadSealed(vault, Backup::ObjectKind::Media, object(url), dir.filePath("plain")).ok()) return {};
        QFile file(dir.filePath("plain"));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    int calls(const QString& pattern, int from = 0) const {
        return int(m_bucket->log.mid(from).filter(QRegularExpression(pattern)).size());
    }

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

    void onlyWhatNobodyNamesMayBeDeleted() {
        const QSet<QString> released{"a", "b", "c"};
        QCOMPARE(Backup::deletableMedia(released, {}, std::nullopt), QSet<QString>());
        QCOMPARE(Backup::deletableMedia(released, {"a"}, QSet<QString>{"b"}), QSet<QString>{"c"});
        QCOMPARE(Backup::deletableMedia(released, {}, QSet<QString>()), released);
        QVERIFY(!Backup::parseMediaList("{}"));
        QVERIFY(!Backup::parseMediaList("[1]"));
        QCOMPARE(*Backup::parseMediaList(Backup::encodeMediaList(released)), released);
    }

    void whatIsUploaded() {
        QTemporaryDir dir;
        QFile file(dir.filePath("f"));
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write("12345") == 5);
        file.close();
        const QVector<Backup::MediaFile> files{{"new", file.fileName(), 5},        {"there", file.fileName(), 5},
                                               {"unwanted", file.fileName(), 5},   {"cut", file.fileName(), 9},
                                               {"gone", dir.filePath("none"), 5}};
        const QSet<QString> wanted{"new", "there", "cut", "gone"};
        const Backup::MediaPlan plan = Backup::planUploads(files, wanted, 5);
        QCOMPARE(plan.uploads.size(), 2);
        QCOMPARE(plan.uploads.first().hash, QString("new"));
        QCOMPARE(plan.skipped, 0);
        const Backup::MediaPlan small = Backup::planUploads(files, wanted, 4);
        QVERIFY(small.uploads.isEmpty());
        QCOMPARE(small.skipped, 2);
    }

    void manifestKeepsItsList() {
        Backup::Manifest manifest;
        manifest.machine = QString(32, 'a');
        manifest.seq = 3;
        manifest.media = Backup::MediaList{QString(32, 'b'), "d"};
        Backup::Manifest parsed;
        QCOMPARE(Backup::parseManifest(Backup::encodeManifest(manifest), &parsed), Backup::ManifestParse::Ok);
        QCOMPARE(parsed.version, Backup::kManifestVersion);
        QCOMPARE(parsed.media->object, manifest.media->object);
        QCOMPARE(Backup::parseManifest(R"({"version":1,"machine":"m","seq":1,"months":{}})", &parsed),
                 Backup::ManifestParse::Ok);
        QCOMPARE(parsed.version, 1);
        QCOMPARE(Backup::parseManifest(R"({"version":3,"machine":"m","seq":1,"months":{}})", &parsed),
                 Backup::ManifestParse::Newer);
        const QString list = "d/" + manifest.machine + "/" + manifest.media->object;
        QVERIFY(Backup::garbage({list}, manifest, {}).isEmpty());
    }

    void uploadsOnceAndTextRunsAskNothingMore() {
        Device device;
        device.photo("1", urlOf("a"));
        device.photo("2", urlOf("b"));
        device.photo("3", urlOf("a"), "7");
        RUN_OK(device);
        QCOMPARE(media().size(), 2);
        QCOMPARE(open(urlOf("a")), contentOf(urlOf("a")));

        save(device.db(), message("9", at(2026, 1, 9), "chỉ có chữ"));
        const int from = m_bucket->log.size();
        RUN_OK(device);
        QCOMPARE(calls("^(put|get|list|remove) b/", from), 0);
        QCOMPARE(calls("^list d/$", from), 0);
        QCOMPARE(calls("^get d/.*manifest", from), 2);
        QVERIFY(!device.machine.state.mediaPending);

        const int later = m_bucket->log.size();
        device.fullCheckMs = 0;
        m_bucket->objects.remove(object(urlOf("b")));
        RUN_OK(device);
        QCOMPARE(calls("^list b/", later), 1);
        QCOMPARE(calls("^put b/", later), 1);
        QVERIFY(stored(urlOf("b")));
    }

    void anObjectLostFromTheStoreComesBackWithTheNextUpload() {
        Device device;
        device.photo("1", urlOf("a"));
        RUN_OK(device);
        m_bucket->objects.remove(object(urlOf("a")));
        device.photo("2", urlOf("b"));
        RUN_OK(device);
        QVERIFY(stored(urlOf("a")) && stored(urlOf("b")));
    }

    void aLargeArchiveContinuesWhereItStopped() {
        Device device;
        for (int i = 0; i < 4; ++i) device.photo(QString::number(i), urlOf(QString::number(i)));
        device.budgetMs = 0;
        for (int run = 1; run <= 4; ++run) {
            RUN_OK(device);
            QCOMPARE(media().size(), run);
            QCOMPARE(device.machine.state.mediaPending, run < 4);
        }
        QCOMPARE(calls("^put b/"), 4);
    }

    void largeFilesAreCounted() {
        Device device;
        device.photo("1", urlOf("a"));
        device.photo("2", urlOf("a-much-longer-name"));
        device.maxBytes = contentOf(urlOf("a")).size();
        const Backup::RunResult result = device.run(m_bucket, m_master);
        QVERIFY(result.status.ok() && result.media.ok());
        QCOMPARE(result.skippedMedia, 1);
        QCOMPARE(media(), QStringList{object(urlOf("a"))});
        QVERIFY(!device.machine.state.mediaPending);
    }

    void hiddenChatsAreNotUploadedAndLoseTheirs() {
        Device device;
        device.photo("1", urlOf("a"));
        device.photo("2", urlOf("b"), "7");
        device.photo("3", urlOf("shared"));
        device.photo("4", urlOf("shared"), "7");
        device.machine.hidden = {"7"};
        RUN_OK(device);
        QVERIFY(stored(urlOf("a")) && stored(urlOf("shared")));
        QVERIFY(!stored(urlOf("b")));

        device.machine.hidden = {kThread};
        RUN_OK(device);
        QVERIFY(!stored(urlOf("a")));
        QVERIFY(stored(urlOf("b")) && stored(urlOf("shared")));
    }

    void clearingAndLoggingOutDeleteNothing() {
        Device device;
        device.photo("1", urlOf("a"));
        device.photo("2", urlOf("b"));
        RUN_OK(device);
        const QStringList before = media();

        device.archive.clearArchive();
        device.fullCheckMs = 0;
        RUN_OK(device);
        QCOMPARE(media(), before);

        device.keep("1", urlOf("a"));
        device.archive.removeForConversations({kThread});
        RUN_OK(device);
        QCOMPARE(media(), before);

        device.db().clearCache();
        device.machine.login();
        RUN_OK(device);
        save(device.db(), message("9", at(2026, 1, 9), "sau khi đăng nhập lại"));
        RUN_OK(device);
        QCOMPARE(media(), before);

        device.db().bindOwner("901");
        device.db().enableBackupTracking("901");
        device.db().bindOwner(kOwner);
        device.db().enableBackupTracking(kOwner);
        RUN_OK(device);
        QCOMPARE(media(), before);
        QCOMPARE(calls("^remove b/"), 0);

        QVERIFY(device.recall("1"));
        RUN_OK(device);
        QCOMPARE(media(), QStringList{object(urlOf("b"))});
    }

    void removedMessagesLoseTheirMedia_data() {
        QTest::addColumn<QString>("way");
        for (const char* way : {"recall", "delete for me", "chat deleted", "new epoch"}) QTest::newRow(way) << QString(way);
    }

    void removedMessagesLoseTheirMedia() {
        QFETCH(QString, way);
        Device device;
        device.photo("1", urlOf("a"));
        device.photo("2", urlOf("b"), "7");
        RUN_OK(device);
        QCOMPARE(media().size(), 2);

        if (way == "recall") {
            QVERIFY(device.recall("1"));
        } else if (way == "delete for me") {
            QVERIFY(device.db().deleteMessage("1"));
        } else if (way == "chat deleted") {
            QVERIFY(ZaloOfflineStore::deleteConversationAt(device.machine.path(), kThread));
            RUN_OK(device);
            QCOMPARE(media().size(), 2);
            device.machine.state.purge = {kThread};
            QVERIFY(Backup::forgetDeletedChats(device.machine.path(), {kThread}));
        } else {
            device.db().clearCache();
            device.machine.login();
            save(device.db(), message("9", at(2026, 3, 9), "gần đây"));
            RUN_OK(device);
            QCOMPARE(media().size(), 2);
            QVERIFY(device.recall("1"));
        }
        RUN_OK(device);
        QCOMPARE(media(), QStringList{object(urlOf("b"))});
    }

    void expiredMessagesLoseTheirMedia() {
        Device device;
        Models::MessageItem item = message("1", QDateTime::currentMSecsSinceEpoch(), {});
        item.messageType = QStringLiteral("image");
        item.href = urlOf("a");
        item.expireOn = item.ts + 1500;
        const QJsonObject raw{{"msgId", item.id}, {"uidFrom", item.senderId}, {"ts", item.ts}, {"ttl", 1500}};
        QVERIFY(device.db().saveMessage(kThread, item, raw));
        device.keep("1", urlOf("a"));
        RUN_OK(device);
        QVERIFY(stored(urlOf("a")));
        QTest::qWait(1600);
        RUN_OK(device);
        QVERIFY(!stored(urlOf("a")));
    }

    void aForwardedPhotoStaysUntilTheLastCopyIsGone() {
        Device device;
        device.photo("1", urlOf("a"));
        RUN_OK(device);
        device.receive("2", urlOf("a"), "7");
        QVERIFY(device.recall("1"));
        RUN_OK(device);
        QVERIFY(stored(urlOf("a")));
        QVERIFY(device.recall("2", "7"));
        RUN_OK(device);
        QVERIFY(!stored(urlOf("a")));
    }

    void aCopyKnownOnlyToTheBackupKeepsTheObject() {
        Device device;
        device.photo("1", urlOf("a"));
        device.photo("2", urlOf("a"), "7");
        RUN_OK(device);
        device.db().clearCache();
        device.machine.login();
        save(device.db(), message("9", at(2026, 3, 9), "gần đây"));
        RUN_OK(device);

        QVERIFY(device.recall("1"));
        RUN_OK(device);
        QVERIFY(stored(urlOf("a")));
        QVERIFY(device.recall("2", "7"));
        RUN_OK(device);
        QVERIFY(!stored(urlOf("a")));
    }

    void twoMachinesShareOnePhoto() {
        Device first;
        Device second;
        first.photo("1", urlOf("a"));
        second.photo("1", urlOf("a"));
        RUN_OK(first);
        const int from = m_bucket->log.size();
        RUN_OK(second);
        QCOMPARE(calls("^put b/", from), 0);

        QVERIFY(first.db().deleteMessage("1"));
        RUN_OK(first);
        QVERIFY(stored(urlOf("a")));
        QVERIFY(second.recall("1"));
        RUN_OK(second);
        QVERIFY(!stored(urlOf("a")));
    }

    void aRecallSeenByBothEmptiesTheBucket() {
        Device first;
        Device second;
        first.photo("1", urlOf("a"));
        second.photo("1", urlOf("a"));
        RUN_OK(first);
        RUN_OK(second);
        QVERIFY(first.recall("1"));
        QVERIFY(second.recall("1"));
        RUN_OK(first);
        QVERIFY(stored(urlOf("a")));
        RUN_OK(second);
        QVERIFY(!stored(urlOf("a")));
    }

    void aRestoredMachineProtectsWhatItNeverFetched() {
        Device first;
        first.photo("1", urlOf("a"));
        first.photo("2", urlOf("b"));
        RUN_OK(first);
        Device second;
        QVERIFY(second.restoreFrom(m_bucket, m_master));
        RUN_OK(second);
        QCOMPARE(second.archive.totalFiles(), 0);

        QVERIFY(first.db().deleteMessage("1"));
        RUN_OK(first);
        QCOMPARE(open(urlOf("a")), contentOf(urlOf("a")));

        QVERIFY(first.recall("2"));
        QVERIFY(second.recall("2"));
        RUN_OK(first);
        QVERIFY(stored(urlOf("b")));
        RUN_OK(second);
        QVERIFY(!stored(urlOf("b")));
    }

    void doubtKeepsTheObject_data() {
        QTest::addColumn<QString>("doubt");
        for (const char* doubt : {"unreadable manifest", "old manifest", "missing list", "offline"})
            QTest::newRow(doubt) << QString(doubt);
    }

    void doubtKeepsTheObject() {
        QFETCH(QString, doubt);
        Device first;
        Device other;
        first.photo("1", urlOf("a"));
        other.receive("5", urlOf("other"));
        RUN_OK(first);
        RUN_OK(other);
        const QString id = other.machine.state.machine;
        const QString manifest = Backup::manifestName(id);
        const QByteArray good = m_bucket->objects.value(manifest);
        Backup::Manifest parsed = manifestOf(m_bucket, m_master, id);
        const QString list = "d/" + id + "/" + parsed.media->object;
        const QByteArray rows = m_bucket->objects.value(list);

        if (doubt == "unreadable manifest") {
            m_bucket->objects[manifest] = good.left(good.size() - 1);
        } else if (doubt == "old manifest") {
            QTemporaryDir dir;
            QFile plain(dir.filePath("plain"));
            QVERIFY(plain.open(QIODevice::WriteOnly));
            plain.write(Backup::encodeManifest(parsed).replace("\"version\":2", "\"version\":1"));
            plain.close();
            FakeStore store(m_bucket);
            QVERIFY(Backup::uploadSealed({store, m_master, dir.path(), [] { return false; }},
                                         Backup::ObjectKind::Manifest, manifest, plain.fileName()).ok());
        } else if (doubt == "missing list") {
            m_bucket->objects.remove(list);
        } else {
            m_bucket->hook = [this, manifest](const QString& call) {
                if (call == "get " + manifest) m_bucket->failAt = m_bucket->calls + 1;
            };
        }
        QVERIFY(first.recall("1"));
        const Backup::RunResult result = first.run(m_bucket, m_master);
        QVERIFY2(result.status.ok(), qPrintable(status(result)));
        QCOMPARE(result.media.ok(), doubt != "offline");
        QVERIFY(stored(urlOf("a")));

        m_bucket->hook = {};
        m_bucket->failAt = 0;
        m_bucket->objects[manifest] = good;
        m_bucket->objects[list] = rows;
        RUN_OK(first);
        QVERIFY(!stored(urlOf("a")));
    }

    void anInterruptedRunKeepsWhatIsNeeded_data() {
        QTest::addColumn<bool>("afterApply");
        QTest::newRow("request lost") << false;
        QTest::newRow("reply lost") << true;
    }

    void anInterruptedRunKeepsWhatIsNeeded() {
        QFETCH(bool, afterApply);
        int total = 1;
        for (int step = 1; step <= total; ++step) {
            m_bucket = std::make_shared<Bucket>();
            m_master = setUpKey(m_bucket);
            Device device;
            Device other;
            device.photo("1", urlOf("gone"));
            device.photo("2", urlOf("kept"));
            device.photo("3", urlOf("elsewhere"));
            other.receive("3", urlOf("elsewhere"));
            RUN_OK(device);
            RUN_OK(other);
            QVERIFY(device.recall("1"));
            QVERIFY(device.db().deleteMessage("3"));
            device.photo("4", urlOf("new"));
            device.photo("5", urlOf("newer"));

            m_bucket->failAfterApply = afterApply;
            const int from = m_bucket->calls;
            m_bucket->failAt = from + step;
            device.run(m_bucket, m_master);
            if (step == 1) {
                m_bucket->failAt = 0;
                const int clean = m_bucket->calls;
                RUN_OK(device);
                total = m_bucket->calls - clean + 1;
            }
            m_bucket->failAt = 0;
            for (const char* needed : {"kept", "elsewhere"})
                QVERIFY2(stored(urlOf(needed)), qPrintable(QStringLiteral("%1 lost at call %2").arg(needed).arg(step)));
            RUN_OK(device);
            RUN_OK(device);
            for (const char* needed : {"kept", "elsewhere", "new", "newer"})
                QCOMPARE(open(urlOf(needed)), contentOf(urlOf(needed)));
            QVERIFY2(!stored(urlOf("gone")), qPrintable(QStringLiteral("left at call %1").arg(step)));
        }
        QVERIFY2(total >= 12, qPrintable(QString::number(total)));
    }

    void deletingThisMachineReleasesItsMedia() {
        Device first;
        Device second;
        first.photo("1", urlOf("a"));
        first.photo("2", urlOf("both"));
        second.receive("2", urlOf("both"));
        RUN_OK(first);
        RUN_OK(second);
        FakeStore store(m_bucket);
        QVERIFY(Backup::deleteMachine(first.machine.vault(store, m_master), first.machine.state, first.machine.account())
                    .ok());
        QCOMPARE(media(), QStringList{object(urlOf("both"))});
    }

    void aPictureTheCdnLostComesFromTheBackup() {
        QTemporaryDir dir;
        QImage picture(32, 16, QImage::Format_RGB32);
        picture.fill(Qt::red);
        QVERIFY(picture.save(dir.filePath("kept.png")));
        QStringList asked;
        using Platform::AvatarImageProvider;
        AvatarImageProvider::setRemoteMediaResolver([&](const QString& url, std::function<void(const QString&)> done) {
            asked << url;
            done(url.endsWith("kept.png") ? dir.filePath("kept.png") : QString());
        });
        AvatarImageProvider provider(false);
        for (const QString& name : {QStringLiteral("kept.png"), QStringLiteral("lost.png")}) {
            const QString url = "http://127.0.0.1:1/" + name;
            std::unique_ptr<QQuickImageResponse> response(provider.requestImageResponse(
                QString::fromLatin1(QUrl::toPercentEncoding(url)), QSize(16, 0)));
            QSignalSpy finished(response.get(), &QQuickImageResponse::finished);
            QTRY_COMPARE(finished.size(), 1);
            QCOMPARE(response->errorString().isEmpty(), name == "kept.png");
        }
        QCOMPARE(asked.size(), 2);
        AvatarImageProvider::setRemoteMediaResolver({});
    }

    void deletingThisMachineCanBeRepeatedAfterAnyFailure() {
        int total = 1;
        for (int step = 1; step <= total; ++step) {
            m_bucket = std::make_shared<Bucket>();
            m_master = setUpKey(m_bucket);
            Device first;
            Device second;
            first.photo("1", urlOf("a"));
            first.photo("2", urlOf("both"));
            second.receive("2", urlOf("both"));
            RUN_OK(first);
            RUN_OK(second);
            const auto remove = [&] {
                FakeStore store(m_bucket);
                return Backup::deleteMachine(first.machine.vault(store, m_master), first.machine.state,
                                             first.machine.account());
            };
            const int from = m_bucket->calls;
            m_bucket->failAt = from + step;
            remove();
            if (step == 1) {
                m_bucket->failAt = 0;
                const int clean = m_bucket->calls;
                QVERIFY(remove().ok());
                total = m_bucket->calls - clean;
                continue;
            }
            m_bucket->failAt = 0;
            QVERIFY(stored(urlOf("both")));
            QVERIFY(remove().ok());
            QCOMPARE(media(), QStringList{object(urlOf("both"))});
        }
        QVERIFY2(total >= 6, qPrintable(QString::number(total)));
    }

    void anUploadKilledHalfWayIsResumedWithoutAChange() {
        Device device;
        device.photo("1", urlOf("a"));
        device.photo("2", urlOf("b"));
        Backup::AccountState atKill;
        m_bucket->hook = [&](const QString& call) {
            if (call.startsWith("put b/")) atKill = Backup::loadState(device.machine.account());
        };
        RUN_OK(device);
        QVERIFY(atKill.mediaPending);
        QVERIFY(!Backup::loadState(device.machine.account()).mediaPending);
    }

    void mediaRoundTripAgainstMinio() {
        if (TestSupport::MinioServer::binary().isEmpty()) QSKIP("MinIO is not installed");
        TestSupport::MinioServer server;
        const QString failed = server.start();
        QVERIFY2(failed.isEmpty(), qPrintable(failed));
        Backup::S3Store store(server.config("backup"));
        Device first;
        QTemporaryDir work;
        Backup::PendingKey pending;
        Backup::SecretKey master;
        QString recovery;
        QVERIFY(Backup::createKey(store, work.path(), kPassphrase, kCheapCost, pending, &master, &recovery).ok());
        first.photo("1", urlOf("a"));
        first.photo("2", urlOf("b"));
        const auto vault = [&](Device& device) {
            Backup::emptyPrivateDir(device.machine.temp());
            return Backup::Vault{store, master, device.machine.temp(), [] { return false; }};
        };
        const auto run = [&](Device& device) {
            Backup::RunInput input{device.machine.account(), device.machine.path(), kOwner, {}, {}, {}};
            input.mediaIndex = device.archive.indexDatabasePath();
            input.mediaDirectory = device.archive.accountDirectory();
            const Backup::RunResult result =
                Backup::runBackup(vault(device), device.machine.state, input);
            return result.status.ok() && result.media.ok() ? QString() : status(result);
        };
        QCOMPARE(run(first), QString());
        QStringList names;
        QVERIFY(store.list("b/", &names).ok);
        QCOMPARE(names.size(), 2);
        const QString name = Backup::mediaObjectName(master, MediaArchive::urlHashOf(urlOf("a")));
        QVERIFY(Backup::downloadSealed(vault(first), Backup::ObjectKind::Media, name,
                                       work.filePath("plain")).ok());
        QFile plain(work.filePath("plain"));
        QVERIFY(plain.open(QIODevice::ReadOnly));
        QCOMPARE(plain.readAll(), contentOf(urlOf("a")));

        QVERIFY(first.recall("1"));
        QCOMPARE(run(first), QString());
        QVERIFY(store.list("b/", &names).ok);
        QCOMPARE(names, QStringList{Backup::mediaObjectName(master, MediaArchive::urlHashOf(urlOf("b")))});
    }
};

QTEST_GUILESS_MAIN(TestBackupMedia)
#include "test_backup_media.moc"
