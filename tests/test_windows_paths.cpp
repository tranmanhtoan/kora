#include "test_backup_support.h"
#include "test_blob_store.h"

#include "core/network/secret_store.h"
#include "core/network/session_vault.h"
#include "core/offline/media_archive.h"

#include <QDir>
#include <QProcess>
#include <QStandardPaths>

using namespace BackupTest;
using Offline::MediaArchive;
using TestSupport::readFile;
using TestSupport::writeFile;
namespace SecretStore = Zalos::Core::Network::SecretStore;
namespace SessionVault = Zalos::Core::Network::SessionVault;

class TestWindowsPaths : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_temp;

private slots:
    void initTestCase() { QVERIFY(m_temp.isValid()); }

    void storageWorks_data() {
        QTest::addColumn<QString>("relative");
        QTest::newRow("Vietnamese and spaces") << QStringLiteral("Thư mục có dấu và khoảng trắng/Nguyễn Thị Ánh");
        QStringList deep;
        for (int i = 0; i < 6; ++i) deep << QStringLiteral("Đường dẫn rất dài số %1 ").arg(i).repeated(2) + 'x';
        QTest::newRow("longer than 260 characters") << deep.join('/');
    }

    void storageWorks() {
        QFETCH(QString, relative);
        const QDir dir(m_temp.filePath(relative));
        QVERIFY(QDir().mkpath(dir.path()));

        const QString plain = writeFile(dir.filePath("tệp gốc.txt"), "nội dung");
        QVERIFY(!plain.isEmpty());

        {
            ZaloOfflineStore db(dir.filePath("offline.db"));
            db.bindOwner(kOwner);
            QVERIFY(save(db, message("1", at(2026, 1, 5), QStringLiteral("Chào bạn"))));
            QCOMPARE(texts(db.databasePath()), QStringList{QStringLiteral("1=Chào bạn")});
        }

        const Backup::SecretKey key = Backup::SecretKey::generate();
        QCOMPARE(Backup::sealFile(key, Backup::ObjectKind::Media, "b/thử", plain, dir.filePath("đã khóa")),
                 Backup::SealResult::Ok);
        QCOMPARE(Backup::openFile(key, Backup::ObjectKind::Media, "b/thử", dir.filePath("đã khóa"),
                                  dir.filePath("đã mở")),
                 Backup::SealResult::Ok);
        QCOMPARE(readFile(dir.filePath("đã mở")), readFile(plain));

        QVERIFY(SessionVault::writeFile(dir.filePath("phiên"), "phiên đăng nhập"));
        bool ok = false;
        QCOMPARE(SessionVault::readFile(dir.filePath("phiên"), &ok), QByteArray("phiên đăng nhập"));
        QVERIFY(ok);

        MediaArchive archive;
        archive.setBaseDirectoryForTesting(dir.filePath("kho ảnh"));
        archive.bindAccount(kOwner);
        const QString url = QStringLiteral("https://photo.zdn.vn/thu/duong-dan.jpg");
        const QString kept = archive.restoreFile(url, plain, "2", "1", "c1", "photos", {}, at(2026, 1, 5));
        QVERIFY(!kept.isEmpty());
        QCOMPARE(readFile(kept), QByteArray("nội dung"));
    }

    void userNameWithDiacritics() {
        const QString parent = m_temp.filePath("Người dùng Đặng Văn Ơn");
        QVERIFY(QDir().mkpath(parent));
        QProcess child;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert("TEMP", QDir::toNativeSeparators(parent));
        env.insert("TMP", QDir::toNativeSeparators(parent));
        env.insert("NOLA_PROFILE_PARENT", parent);
        child.setProcessEnvironment(env);
        child.setProcessChannelMode(QProcess::MergedChannels);
        child.start(QCoreApplication::applicationFilePath(), {"profileInside"});
        QVERIFY(child.waitForFinished());
        QVERIFY2(child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0, child.readAll().constData());
    }

    void profileInside() {
        const QString parent = qEnvironmentVariable("NOLA_PROFILE_PARENT");
        if (parent.isEmpty()) QSKIP("run by userNameWithDiacritics in its own profile");
        const QString data = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QVERIFY2(data.startsWith(QDir::fromNativeSeparators(parent)), qPrintable(data));
        const QByteArray secret(32, 's');
        QCOMPARE(SecretStore::store("thử", "thử", secret, false), SecretStore::Status::Ok);
        QByteArray loaded;
        QCOMPARE(SecretStore::load("thử", 32, &loaded), SecretStore::Status::Ok);
        QCOMPARE(loaded, secret);
        QCOMPARE(SecretStore::store("thử", "thử", secret, false), SecretStore::Status::Unavailable);
        QCOMPARE(SecretStore::remove("thử"), SecretStore::Status::Ok);
    }
};

QTEST_GUILESS_MAIN(TestWindowsPaths)
#include "test_windows_paths.moc"
