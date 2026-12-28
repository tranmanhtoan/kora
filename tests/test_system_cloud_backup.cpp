#include "test_system_support.h"
#include "test_settle.h"
#include "test_backup_support.h"
#include "core/backup/backup_engine.h"

using Zalos::Core::Backup::BackupEngine;
using State = Zalos::Core::Backup::BackupEngine::State;
using BackupTest::kOwner;
using BackupTest::kPassphrase;

namespace {

const QString kSecretKey = QStringLiteral("khoa-bi-mat-thu-nghiem-123456");

struct StorageServer {
    QMap<QByteArray, QByteArray> objects;
    bool versioned{false};
    QByteArray refusal;
    int refusalStatus{403};
    QByteArray holdMethod;
    QByteArray holdTarget;
    TestSupport::LoopbackApi api{[this](const TestSupport::LoopbackApi::Request& request) { return answer(request); }};

    static QByteArray http(int status, const QByteArray& body) {
        return "HTTP/1.1 " + QByteArray::number(status) + " X\r\nConnection: close\r\nContent-Length: "
               + QByteArray::number(body.size()) + "\r\n\r\n" + body;
    }

    static QByteArray error(int status, const QByteArray& code) {
        return http(status, "<?xml version=\"1.0\"?><Error><Code>" + code + "</Code></Error>");
    }

    void hold(const QByteArray& method, const QByteArray& target) {
        holdMethod = method;
        holdTarget = target;
    }

    void release() {
        holdMethod.clear();
        api.answerHeld(http(200, {}));
    }

    QByteArray answer(const TestSupport::LoopbackApi::Request& request) {
        if (!refusal.isEmpty()) return error(refusalStatus, refusal);
        const QUrl url = QUrl::fromEncoded("http://host" + request.target.toUtf8());
        const QByteArray key = url.path(QUrl::FullyEncoded).toUtf8().mid(QByteArray("/thu/").size());
        const bool held = request.method == holdMethod && request.target.toUtf8().contains(holdTarget);
        if (request.method == "PUT") {
            objects.insert(key, request.body);
            return held ? QByteArray() : http(200, {});
        }
        if (held) return {};
        const QUrlQuery query(url);
        if (query.hasQueryItem(QStringLiteral("versioning")))
            return http(200, versioned ? "<VersioningConfiguration><Status>Enabled</Status></VersioningConfiguration>"
                                       : "<VersioningConfiguration/>");
        if (query.hasQueryItem(QStringLiteral("list-type"))) {
            const QByteArray prefix = query.queryItemValue(QStringLiteral("prefix"), QUrl::FullyDecoded).toUtf8();
            QByteArray body = "<ListBucketResult>";
            for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
                if (it.key().startsWith(prefix)) body += "<Contents><Key>" + it.key() + "</Key></Contents>";
            }
            return http(200, body + "<IsTruncated>false</IsTruncated></ListBucketResult>");
        }
        if (request.method == "DELETE") {
            objects.remove(key);
            return http(204, {});
        }
        return objects.contains(key) ? http(200, objects.value(key)) : error(404, "NoSuchKey");
    }
};

struct Computer {
    QTemporaryDir dir;
    std::unique_ptr<ZaloOfflineStore> db;
    std::unique_ptr<BackupEngine> engine;
    QSet<QString> hidden;
    bool hiddenLoaded{true};
    bool online{true};
    QString language{QStringLiteral("vi")};
    QString recovery;

    explicit Computer(const QString& dbPath = {}) {
#ifdef Q_OS_WIN
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/secrets").removeRecursively();
#endif
        db = std::make_unique<ZaloOfflineStore>(dbPath.isEmpty() ? dir.filePath("offline.db") : dbPath);
        db->bindOwner(kOwner);
        start();
    }

    void start() {
        engine.reset();
        engine = std::make_unique<BackupEngine>();
        engine->setDirectoryForTesting(dir.filePath("backup"));
        engine->setPassphraseCostForTesting(BackupTest::kCheapCost);
        engine->setHost({db.get(), [this] { return online; }, [this] { return hidden; }, [this] { return hiddenLoaded; },
                         [this] { return language; }, [] {}});
        QObject::connect(engine.get(), &BackupEngine::recoveryKeyReady, engine.get(),
                         [this](const QString& key) { recovery = key; });
    }

    void fill() {
        for (int i = 0; i < 12; ++i)
            BackupTest::save(*db, BackupTest::message(QString::number(100 + i), BackupTest::at(2026, 1 + i % 3, 1 + i), "tin"));
    }
};

struct Screen {
    ZaloClient client;
    ThemeManager theme;
    SystemTrayController tray;
    std::unique_ptr<QQmlApplicationEngine> qml;
    QQuickWindow* window{nullptr};

    void open(const QString& language = QStringLiteral("vi")) {
        client.setLoggedInForTesting(true);
        client.setMyUidForTesting(kOwner);
        client.setAppLanguage(language);
        client.ui()->setShowSettingsModal(false);
        qml = std::make_unique<QQmlApplicationEngine>();
        qml->addImageProvider(QStringLiteral("avatar"), new AvatarImageProvider);
        qml->addImageProvider(QStringLiteral("media"), new AvatarImageProvider(false));
        qml->addImageProvider(QStringLiteral("icon"), new Zalos::Core::Platform::IconImageProvider);
        qml->addImportPath(QStringLiteral("qrc:/"));
        qml->addImportPath(QStringLiteral("qrc:/qt/qml"));
        loadMainWindow(*qml);
        window = qobject_cast<QQuickWindow*>(qml->rootObjects().value(0));
        QVERIFY(window);
        window->resize(1040, 820);
        client.openSettings(QStringLiteral("data"));
        QTRY_VERIFY(item("cloudBackupCard"));
    }

    QQuickItem* item(const char* name) const { return findVisible(window->contentItem(), QLatin1String(name)); }

    QObject* popup(const char* name) const { return window->findChild<QObject*>(QLatin1String(name)); }

    bool isOpen(const char* name) const {
        QObject* found = popup(name);
        return found && found->property("opened").toBool();
    }

    QString text(const char* name) const {
        QQuickItem* found = item(name);
        return found ? found->property("text").toString() : QString();
    }

    void settle() { TestSupport::waitForUiSettled(window, 300); }

    bool click(const char* name) {
        QQuickItem* target = nullptr;
        if (!QTest::qWaitFor([&] { return (target = item(name)) && target->isEnabled() && target->width() > 0; }, 5000))
            return false;
        settle();
        reveal(target);
        const QPointF center = target->mapToScene(QPointF(target->width() / 2, target->height() / 2));
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center.toPoint());
        return true;
    }

    void reveal(QQuickItem* target) {
        for (QQuickItem* parent = target->parentItem(); parent; parent = parent->parentItem()) {
            if (!parent->inherits("QQuickFlickable")) continue;
            auto* content = parent->property("contentItem").value<QQuickItem*>();
            const qreal top = target->mapToItem(content, QPointF()).y();
            const qreal view = parent->height();
            const qreal contentY = parent->property("contentY").toReal();
            if (top >= contentY && top + target->height() <= contentY + view) continue;
            const qreal last = qMax<qreal>(0, parent->property("contentHeight").toReal() - view);
            parent->setProperty("contentY", qBound<qreal>(0, top - 8, last));
            settle();
        }
    }

    void showCard() {
        client.openSettings(QStringLiteral("data"));
        QQuickItem* card = nullptr;
        QTRY_VERIFY((card = item("cloudBackupCard")));
        settle();
        for (QQuickItem* parent = card->parentItem(); parent; parent = parent->parentItem()) {
            if (!parent->inherits("QQuickFlickable")) continue;
            auto* content = parent->property("contentItem").value<QQuickItem*>();
            parent->setProperty("contentY", card->mapToItem(content, QPointF()).y() - 80);
        }
        settle();
    }

    void type(const char* name, const QString& value) {
        QQuickItem* field = nullptr;
        QTRY_VERIFY2((field = item(name)), name);
        field->setProperty("text", value);
    }

    QString focusName() const {
        QQuickItem* focus = window->activeFocusItem();
        return focus ? focus->objectName() : QString();
    }

    void shot(const QString& name) {
        const QString dir = qEnvironmentVariable("ZALOS_SHOTS_DIR", QStringLiteral(ZALOS_BUILD_DIR));
        for (const auto& [mode, suffix] : {std::pair{0, "light"}, std::pair{1, "dark"}}) {
            theme.setThemeMode(mode);
            settle();
            QTest::qWait(60);
            window->grabWindow().save(dir + QStringLiteral("/ui_cloud_%1_%2.png").arg(name, QLatin1String(suffix)));
        }
        theme.setThemeMode(0);
    }

    bool holds(const QStringList& secrets) const {
        const QList<QObject*> objects = window->findChildren<QObject*>();
        for (QObject* object : objects) {
            if (!object->inherits("QQuickTextInput") && !object->inherits("QQuickText")) continue;
            const QString shown = object->property("text").toString();
            for (const QString& secret : secrets)
                if (!secret.isEmpty() && shown.contains(secret)) return true;
        }
        return false;
    }
};

#define WAIT_STATE(computer, wanted) QTRY_COMPARE_WITH_TIMEOUT((computer).engine->state(), wanted, 20000)

void fillStore(Screen& ui, const StorageServer& server) {
    ui.type("cloudEndpointInput", server.api.baseUrl());
    ui.type("cloudBucketInput", "thu");
    ui.type("cloudAccessKeyInput", "AKIDTEST");
    ui.type("cloudSecretKeyInput", kSecretKey);
    QQuickItem* allow = nullptr;
    QTRY_VERIFY((allow = ui.item("cloudPlainHttpBox")));
    if (!allow->property("checked").toBool()) QVERIFY(ui.click("cloudPlainHttpBox"));
}

QVariantMap storeConfig(const StorageServer& server) {
    return {{"endpoint", server.api.baseUrl()}, {"region", "us-east-1"}, {"bucket", "thu"}, {"accessKey", "AKIDTEST"},
            {"secretKey", kSecretKey}, {"allowPlainHttp", true}};
}

}

class TestSystemCloudBackup : public QObject {
    Q_OBJECT

private:
    static void setUpStore(Computer& computer, const StorageServer& server) {
        computer.engine->sessionChanged(true, kOwner);
        QTRY_VERIFY(!computer.engine->busy());
        computer.engine->setupStore(storeConfig(server));
        QTRY_VERIFY_WITH_TIMEOUT(!computer.engine->busy(), 20000);
    }

    static void setUpKey(Computer& computer, const StorageServer& server) {
        setUpStore(computer, server);
        computer.engine->createPassphrase(kPassphrase);
        WAIT_STATE(computer, State::Ready);
    }

    static void backUp(Computer& computer) {
        computer.engine->backUpNow();
        QTRY_VERIFY_WITH_TIMEOUT(!computer.engine->busy(), 20000);
    }

private slots:
    void initTestCase() {
        systemTestSetup();
        qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent");
    }
    void init() { systemTestPerTest(); }
    void cleanupTestCase() {
        systemTestTeardown();
    }

    void testCloudBackupSetupFlow() {
        StorageServer server;
        Computer computer;
        computer.fill();
        Screen ui;
        ui.open();
        QCOMPARE(ui.text("cloudHeadline"), QString::fromUtf8("Sao lưu chưa hoạt động"));
        ui.showCard();
        ui.shot("card_detached");

        computer.engine->sessionChanged(true, kOwner);
        WAIT_STATE(computer, State::NotConfigured);
        ui.showCard();
        ui.shot("card_off");

        QVERIFY(ui.click("cloudPrimaryButton"));
        QTRY_VERIFY(ui.isOpen("cloudSetupDialog"));
        QTRY_COMPARE(ui.focusName(), QStringLiteral("cloudPlaceFolder"));
        for (const char* tile : {"cloudPlaceDrive", "cloudPlaceOneDrive", "cloudPlaceS3"}) QVERIFY(ui.item(tile));
        ui.shot("setup_place");
        QVERIFY(ui.click("cloudPlaceDrive"));
        if (!computer.engine->googleReady()) {
            QTRY_VERIFY(ui.item("cloudNoSignIn"));
            QVERIFY(!ui.item("cloudSignInButton"));
            ui.shot("setup_drive_unavailable");
        }
        QVERIFY(ui.click("cloudBackButton"));
        QVERIFY(ui.click("cloudPlaceS3"));
        QTRY_COMPARE(ui.focusName(), QStringLiteral("cloudEndpointInput"));
        ui.shot("setup_store_empty");
        for (const char* next : {"cloudBucketInput", "cloudRegionInput", "cloudPrefixInput", "cloudAccessKeyInput",
                                 "cloudSecretKeyInput", "cloudPathStyleBox"}) {
            QTest::keyClick(ui.window, Qt::Key_Tab);
            QCOMPARE(ui.focusName(), QLatin1String(next));
        }

        QVERIFY(ui.click("cloudContinueButton"));
        QTRY_VERIFY(ui.item("cloudSetupProblem"));
        ui.shot("setup_store_missing");

        fillStore(ui, server);
        server.refusal = "InvalidAccessKeyId";
        QVERIFY(ui.click("cloudTestButton"));
        QTRY_VERIFY_WITH_TIMEOUT(ui.item("cloudSetupProblem"), 20000);
        ui.shot("setup_store_refused");
        server.refusal.clear();

        server.versioned = true;
        QVERIFY(ui.click("cloudTestButton"));
        QTRY_VERIFY_WITH_TIMEOUT(ui.item("cloudTestPassed"), 20000);
        QVERIFY(ui.item("cloudSetupVersioning"));
        ui.reveal(ui.item("cloudSetupVersioning"));
        ui.shot("setup_store_passed_versioning");

        QVERIFY(ui.click("cloudContinueButton"));
        WAIT_STATE(computer, State::NeedsPassphrase);
        QTRY_VERIFY(ui.item("cloudPassphraseInput"));
        QTRY_COMPARE(ui.focusName(), QStringLiteral("cloudPassphraseInput"));
        QVERIFY(!ui.holds({kSecretKey}));
        ui.type("cloudPassphraseInput", "ngan");
        ui.type("cloudPassphraseRepeatInput", "khac");
        QVERIFY(!ui.item("cloudCreateButton")->isEnabled());
        ui.shot("setup_passphrase_weak");
        ui.type("cloudPassphraseInput", kPassphrase);
        ui.type("cloudPassphraseRepeatInput", kPassphrase);
        ui.shot("setup_passphrase_ready");

        server.hold("PUT", "/key");
        QVERIFY(ui.click("cloudCreateButton"));
        QTRY_COMPARE(server.api.held(), 1);
        ui.shot("setup_passphrase_busy");
        server.release();
        QTRY_VERIFY_WITH_TIMEOUT(ui.item("cloudRecoveryKey"), 20000);
        QVERIFY(!computer.recovery.isEmpty());
        QCOMPARE(ui.text("cloudRecoveryKey"), computer.recovery);
        QVERIFY(!ui.item("cloudRecoveryDoneButton")->isEnabled());
        ui.shot("setup_recovery");

        ui.client.ui()->setShowSettingsModal(false);
        QTest::keyClick(ui.window, Qt::Key_Escape);
        QTRY_VERIFY(ui.isOpen("cloudCloseAnywayDialog"));
        ui.shot("setup_recovery_close_warning");
        QTest::keyClick(ui.window, Qt::Key_Escape);
        QTRY_VERIFY(!ui.isOpen("cloudCloseAnywayDialog"));
        QCOMPARE(ui.text("cloudRecoveryKey"), computer.recovery);
        ui.client.openSettings(QStringLiteral("data"));

        QVERIFY(ui.click("cloudStoredBox"));
        QTRY_VERIFY(ui.item("cloudRecoveryDoneButton")->isEnabled());
        server.hold("PUT", "/d/");
        QVERIFY(ui.click("cloudRecoveryDoneButton"));
        QTRY_VERIFY(!ui.popup("cloudSetupDialog"));
        QTRY_COMPARE(server.api.held(), 1);
        QVERIFY(!ui.holds({kSecretKey, kPassphrase, computer.recovery}));
        ui.showCard();
        ui.shot("card_backing_up");
        server.release();
        WAIT_STATE(computer, State::Ready);
        QTRY_VERIFY(computer.engine->lastSuccessTime() > 0);
        QCOMPARE(ui.text("cloudHeadline"), QString::fromUtf8("Sao lưu đang bật"));
        ui.showCard();
        ui.shot("card_on_versioning");
    }

    void testCloudBackupStatusStates() {
        StorageServer server;
        Computer computer;
        computer.fill();
        setUpStore(computer, server);
        Screen ui;
        ui.open();
        const auto card = [&](const QString& name, const char* headline) {
            QTRY_COMPARE(ui.text("cloudHeadline"), QString::fromUtf8(headline));
            ui.showCard();
            ui.shot(name);
        };
        card("card_needs_passphrase", "Chưa bật xong sao lưu");

        computer.engine->createPassphrase(kPassphrase);
        WAIT_STATE(computer, State::Ready);
        QTRY_VERIFY(ui.item("cloudRecoveryKey"));
        QVERIFY(ui.click("cloudRecoveryCloseButton"));
        QTRY_VERIFY(ui.isOpen("cloudCloseAnywayDialog"));
        QTest::keyClick(ui.window, Qt::Key_Return, Qt::ControlModifier);
        QTRY_VERIFY(!ui.popup("cloudSetupDialog"));
        QVERIFY(!ui.holds({computer.recovery}));
        card("card_never", "Chưa có bản sao lưu nào từ máy này");

        computer.hiddenLoaded = false;
        computer.engine->refresh();
        card("card_waiting_chats", "Đang chờ, chưa sao lưu");
        QVERIFY(!ui.item("cloudPrimaryButton"));
        computer.hiddenLoaded = true;
        computer.online = false;
        computer.engine->refresh();
        card("card_offline", "Sao lưu đang tạm dừng");
        computer.online = true;
        computer.engine->refresh();

        server.refusal = "InvalidAccessKeyId";
        backUp(computer);
        card("card_failing", "Sao lưu đang gặp lỗi");
        QVERIFY(ui.item("cloudError"));
        server.refusal.clear();

#ifdef Q_OS_WIN
        computer.engine->sessionChanged(false, {});
        computer.start();
        ui.qml.reset();
        ui.open();
        computer.engine->sessionChanged(true, kOwner);
        WAIT_STATE(computer, State::Ready);
#else
        computer.engine->sessionChanged(false, {});
        computer.start();
        ui.qml.reset();
        ui.open();
        computer.engine->sessionChanged(true, kOwner);
        WAIT_STATE(computer, State::NeedsCredentials);
        QTRY_VERIFY(ui.item("cloudSecretAgainInput"));
        ui.shot("unlock_at_start_secret");
        QTest::keyClick(ui.window, Qt::Key_Escape);
        QTRY_VERIFY(!ui.popup("cloudSetupDialog"));
        card("card_needs_credentials", "Sao lưu đang tạm dừng");

        QVERIFY(ui.click("cloudPrimaryButton"));
        ui.type("cloudSecretAgainInput", kSecretKey);
        QTest::keyClick(ui.window, Qt::Key_Return);
        WAIT_STATE(computer, State::Locked);
        QTRY_VERIFY(ui.item("cloudUnlockInput"));
        QTRY_COMPARE(ui.focusName(), QStringLiteral("cloudUnlockInput"));
        ui.type("cloudUnlockInput", "sai cum mat khau");
        QTest::keyClick(ui.window, Qt::Key_Return);
        QTRY_VERIFY_WITH_TIMEOUT(ui.item("cloudSetupProblem"), 20000);
        ui.shot("unlock_wrong");
        QVERIFY(ui.click("cloudUseRecoveryButton"));
        QCOMPARE(ui.text("cloudUnlockInput"), QString());
        ui.shot("unlock_recovery");
        ui.type("cloudUnlockInput", "sai");
        QVERIFY(ui.click("dialogCloseButton"));
        QTRY_VERIFY(!ui.popup("cloudSetupDialog"));
        QVERIFY(!ui.holds({kSecretKey, "sai cum mat khau"}));
        card("card_locked", "Sao lưu đang tạm dừng");
#endif

#ifdef Q_OS_WIN
        Computer closed(QStringLiteral("NUL/nowhere/offline.db"));
#else
        Computer closed(QStringLiteral("/proc/nowhere/offline.db"));
#endif
        ui.qml.reset();
        ui.open();
        setUpStore(closed, server);
        QCOMPARE(closed.engine->state(), State::DatabaseUnavailable);
        card("card_database_unavailable", "Chưa sao lưu được");
    }

    void testCloudBackupRestoreAndQuestions() {
        StorageServer server;
        Computer first;
        first.fill();
        BackupTest::save(*first.db, BackupTest::message("900", BackupTest::at(2026, 1, 9), "rieng"), "55");
        setUpKey(first, server);
        backUp(first);
        QVERIFY(first.engine->lastSuccessTime() > 0);
        first.engine->sessionChanged(false, {});

        Computer second;
        Screen ui;
        ui.open();
        setUpStore(second, server);
        WAIT_STATE(second, State::Locked);
#ifdef Q_OS_WIN
        ui.showCard();
        QVERIFY(ui.click("cloudPrimaryButton"));
#endif
        QTRY_VERIFY(ui.item("cloudUnlockInput"));
        ui.type("cloudUnlockInput", kPassphrase);
        QTest::keyClick(ui.window, Qt::Key_Return);
        WAIT_STATE(second, State::Ready);
        QTRY_VERIFY(ui.item("cloudDoneRestoreButton"));
        ui.shot("unlock_done");

        QVERIFY(ui.click("cloudDoneRestoreButton"));
        QTRY_VERIFY(ui.isOpen("cloudRestoreDialog"));
        ui.shot("restore_confirm");
        server.hold("GET", "list-type");
        QVERIFY(ui.click("cloudStartRestoreButton"));
        QTRY_COMPARE(server.api.held(), 1);
        ui.shot("restore_running");
        QVERIFY(ui.click("cloudCancelRestoreButton"));
        QTRY_VERIFY_WITH_TIMEOUT(ui.item("cloudRestoreError"), 20000);
        ui.shot("restore_cancelled");
        server.holdMethod.clear();
        QVERIFY(ui.click("cloudRestoreCloseButton"));
        QTRY_VERIFY(!ui.popup("cloudRestoreDialog"));

        server.hold("GET", "list-type");
        second.engine->restore();
        QTRY_COMPARE(second.engine->state(), State::Restoring);
        ui.showCard();
        ui.shot("card_restoring");
        second.engine->cancel();
        QTRY_VERIFY_WITH_TIMEOUT(ui.isOpen("cloudRestoreDialog"), 20000);
        server.holdMethod.clear();
        QVERIFY(ui.click("cloudRestoreCloseButton"));
        QTRY_VERIFY(!ui.popup("cloudRestoreDialog"));

        second.engine->restore();
        QTRY_VERIFY_WITH_TIMEOUT(ui.item("cloudRestoreCount"), 20000);
        ui.shot("restore_done");
        QVERIFY(ui.click("cloudRestoreCloseButton"));

        const QStringList keys = [&] {
            QStringList out;
            for (const QByteArray& key : server.objects.keys())
                if (key.contains("/d/") && !key.endsWith("/manifest")) out << QString::fromUtf8(key);
            return out;
        }();
        QVERIFY(!keys.isEmpty());
        server.objects[keys.first().toUtf8()] = "hong";
        second.engine->restore();
        QTRY_VERIFY_WITH_TIMEOUT(ui.item("cloudRestoreDamaged"), 20000);
        QVERIFY(!ui.text("cloudRestoreCount").contains(QString::fromUtf8("đã có đủ")));
        ui.shot("restore_damaged");
        QVERIFY(ui.click("cloudRestoreCloseButton"));
        QTRY_VERIFY(!ui.popup("cloudRestoreDialog"));
        ui.showCard();
        ui.shot("card_damaged");

        backUp(second);
        {
            Db::Database db = Db::Database::open(second.db->databasePath(), Db::OpenMode::ReadWrite);
            Db::Query q(db);
            QVERIFY(q.exec(u"DELETE FROM messages WHERE ts >= 0 AND id IN (SELECT id FROM messages ORDER BY ts LIMIT 7);"));
            QVERIFY(q.exec(u"UPDATE backup_dirty SET removed = 0;"));
        }
        backUp(second);
        WAIT_STATE(second, State::NeedsConfirmation);
        QTRY_VERIFY(ui.isOpen("cloudLossDialog"));
        QTRY_VERIFY(ui.item("cloudLossMonth"));
        QVERIFY2(ui.text("cloudLossMonth").startsWith(QString::fromUtf8("Tháng 1/2026")), qPrintable(ui.text("cloudLossMonth")));
        ui.shot("loss_question");
        QTest::keyClick(ui.window, Qt::Key_Escape);
        QTRY_VERIFY(!ui.isOpen("cloudLossDialog"));
        ui.showCard();
        ui.shot("card_needs_confirmation");
        QVERIFY(ui.click("cloudPrimaryButton"));
        QTRY_VERIFY(ui.isOpen("cloudLossDialog"));
        QVERIFY(ui.click("cloudContinueBackupButton"));
        WAIT_STATE(second, State::Ready);

        QVERIFY(ZaloOfflineStore::deleteConversationAt(second.db->databasePath(), "55"));
        second.engine->refresh();
        QTRY_VERIFY(ui.isOpen("cloudDeletedChatsDialog"));
        ui.shot("deleted_chats_question");
        QTest::keyClick(ui.window, Qt::Key_Escape);
        QTRY_VERIFY(!ui.isOpen("cloudDeletedChatsDialog"));
        ui.showCard();
        ui.shot("card_deleted_chats");
        QVERIFY(ui.click("cloudPrimaryButton"));
        QVERIFY(ui.click("cloudKeepChatsButton"));
        QTRY_COMPARE_WITH_TIMEOUT(second.engine->waitingDeletedChats(), 0, 20000);
        QTRY_VERIFY_WITH_TIMEOUT(!second.engine->busy(), 20000);

        ui.showCard();
        QVERIFY(ui.click("cloudPassphraseButton"));
        QTRY_VERIFY(ui.isOpen("cloudPassphraseDialog"));
        ui.shot("passphrase_change");
        const QString changed = QStringLiteral("cum mat khau moi rat dai");
        ui.type("cloudPassphraseInput", changed);
        ui.type("cloudPassphraseRepeatInput", changed);
        QVERIFY(ui.click("cloudSavePassphraseButton"));
        QTRY_VERIFY_WITH_TIMEOUT(ui.item("cloudPassphraseChanged"), 20000);
        ui.shot("passphrase_changed");
        QVERIFY(ui.click("dialogCloseButton"));
        QTRY_VERIFY(!ui.popup("cloudPassphraseDialog"));
        QVERIFY(!ui.holds({kSecretKey, kPassphrase, changed}));

        ui.showCard();
        QVERIFY(ui.click("cloudDeleteButton"));
        QTRY_VERIFY(ui.isOpen("cloudDeleteDialog"));
        ui.shot("delete_remote");
        QTest::keyClick(ui.window, Qt::Key_Return, Qt::ControlModifier);
        QVERIFY(ui.isOpen("cloudDeleteDialog"));
        QTest::keyClick(ui.window, Qt::Key_Escape);
        QTRY_VERIFY(!ui.isOpen("cloudDeleteDialog"));

        QVERIFY(ui.click("cloudDisconnectButton"));
        QTRY_VERIFY(ui.isOpen("cloudDisconnectDialog"));
        ui.shot("disconnect");
        QTest::keyClick(ui.window, Qt::Key_Escape);
        QTRY_VERIFY(!ui.isOpen("cloudDisconnectDialog"));

        ui.client.ui()->setShowSettingsModal(false);
        QObject* confirm = ui.popup("bulkDeleteConfirm");
        QVERIFY(confirm);
        QVERIFY(QMetaObject::invokeMethod(confirm, "open"));
        QTRY_VERIFY(ui.item("cloudDeleteNote"));
        ui.shot("delete_conversation_note");
        QVERIFY(QMetaObject::invokeMethod(confirm, "close"));
    }

    void testCloudBackupFolderThenMove() {
        StorageServer server;
        QTemporaryDir place;
        Computer computer;
        computer.fill();
        computer.engine->sessionChanged(true, kOwner);
        QTRY_VERIFY(!computer.engine->busy());
        Screen ui;
        ui.open();
        ui.showCard();
        QVERIFY(ui.click("cloudPrimaryButton"));
        QVERIFY(ui.click("cloudPlaceFolder"));
        ui.type("cloudFolderInput", place.filePath("Nola backup"));
        ui.shot("setup_folder");
        QVERIFY(ui.click("cloudContinueButton"));
        WAIT_STATE(computer, State::NeedsPassphrase);
        QTRY_VERIFY(ui.item("cloudPassphraseInput"));
        ui.type("cloudPassphraseInput", kPassphrase);
        ui.type("cloudPassphraseRepeatInput", kPassphrase);
        QVERIFY(ui.click("cloudCreateButton"));
        QTRY_VERIFY_WITH_TIMEOUT(ui.item("cloudRecoveryKey"), 20000);
        QVERIFY(ui.click("cloudStoredBox"));
        QVERIFY(ui.click("cloudRecoveryDoneButton"));
        QTRY_VERIFY_WITH_TIMEOUT(computer.engine->lastSuccessTime() > 0, 20000);
        QTRY_VERIFY(!ui.popup("cloudSetupDialog"));
        ui.showCard();
        QVERIFY(ui.text("cloudPlace").contains(QStringLiteral("Nola backup")));
        ui.shot("card_folder");

        QVERIFY(ui.click("cloudMoveButton"));
        QTRY_VERIFY(ui.isOpen("cloudSetupDialog"));
        ui.shot("move_place");
        QVERIFY(ui.click("cloudPlaceS3"));
        fillStore(ui, server);
        QVERIFY(ui.click("cloudContinueButton"));
        QTRY_VERIFY_WITH_TIMEOUT(ui.item("cloudMovedText"), 20000);
        QCOMPARE(computer.engine->kind(), QStringLiteral("s3"));
        QVERIFY(!server.objects.isEmpty());
        ui.shot("move_done");
        QVERIFY(ui.click("cloudDoneButton"));
        QTRY_VERIFY(!ui.popup("cloudSetupDialog"));
    }

    void testCloudBackupLostKey() {
        StorageServer server;
        Computer first;
        first.fill();
        setUpKey(first, server);
        backUp(first);
        first.engine->sessionChanged(false, {});
        for (const QByteArray& key : server.objects.keys())
            if (key.endsWith("key")) server.objects.remove(key);

        Computer second;
        Screen ui;
        ui.open();
        setUpStore(second, server);
        WAIT_STATE(second, State::NeedsPassphrase);
        ui.showCard();
        QVERIFY(ui.click("cloudPrimaryButton"));
        ui.type("cloudPassphraseInput", kPassphrase);
        ui.type("cloudPassphraseRepeatInput", kPassphrase);
        QVERIFY(ui.click("cloudCreateButton"));
        QTRY_VERIFY_WITH_TIMEOUT(ui.item("cloudEditStoreButton"), 20000);
        ui.shot("setup_key_lost");
        QVERIFY(ui.click("cloudEditStoreButton"));
        QTRY_COMPARE(ui.focusName(), QStringLiteral("cloudPrefixInput"));
        QVERIFY(!ui.holds({kPassphrase}));
    }

    void testCloudBackupEnglish() {
        StorageServer server;
        server.versioned = true;
        Computer computer;
        computer.language = QStringLiteral("en");
        computer.fill();
        computer.engine->sessionChanged(true, kOwner);
        QTRY_VERIFY(!computer.engine->busy());
        Screen ui;
        ui.open(QStringLiteral("en"));
        QTRY_COMPARE(ui.text("cloudHeadline"), QStringLiteral("Backup is off"));
        QVERIFY(ui.click("cloudPrimaryButton"));
        QVERIFY(ui.click("cloudPlaceS3"));
        fillStore(ui, server);
        QVERIFY(ui.click("cloudTestButton"));
        QTRY_VERIFY_WITH_TIMEOUT(ui.item("cloudTestPassed"), 20000);
        ui.shot("en_setup_store");
        QVERIFY(ui.click("cloudContinueButton"));
        QTRY_VERIFY_WITH_TIMEOUT(ui.item("cloudPassphraseInput"), 20000);
        ui.shot("en_setup_passphrase");
        ui.type("cloudPassphraseInput", kPassphrase);
        ui.type("cloudPassphraseRepeatInput", kPassphrase);
        QVERIFY(ui.click("cloudCreateButton"));
        QTRY_VERIFY_WITH_TIMEOUT(ui.item("cloudRecoveryKey"), 20000);
        ui.shot("en_setup_recovery");
        QVERIFY(ui.click("cloudStoredBox"));
        QVERIFY(ui.click("cloudRecoveryDoneButton"));
        QTRY_VERIFY_WITH_TIMEOUT(computer.engine->lastSuccessTime() > 0, 20000);
        ui.showCard();
        ui.shot("en_card_on");
        ui.client.setAppLanguage(QStringLiteral("vi"));
    }
};

int runCloudBackupTests(int argc, char** argv) { return runSuite<TestSystemCloudBackup>(argc, argv); }

#include "test_system_cloud_backup.moc"
