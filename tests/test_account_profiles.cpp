#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <atomic>

#include "app_identity.h"
#include "core/platform/account_profiles.h"
#include "core/platform/policy.h"
#include "core/platform/single_instance.h"

using Zalos::Core::Platform::AccountProfiles;
using Zalos::Core::Platform::SingleInstance;

namespace {

constexpr QStandardPaths::StandardLocation kProfileLocations[] = {
    QStandardPaths::AppDataLocation, QStandardPaths::AppLocalDataLocation, QStandardPaths::CacheLocation};

bool isTemporary(const QString& path) {
    return QDir::cleanPath(QDir::fromNativeSeparators(path))
        .startsWith(QDir::cleanPath(QDir::tempPath()) + QLatin1Char('/'), Qt::CaseInsensitive);
}

QString folderOf(QStandardPaths::StandardLocation location, const QString& id) {
    Zalos::Core::applyAppIdentity(id);
    const QString path = QStandardPaths::writableLocation(location);
    Zalos::Core::applyAppIdentity();
    return path;
}

QString instanceOf(const QString& id) { return folderOf(QStandardPaths::AppDataLocation, id); }

QSettings settingsOf(const QString& id) {
    return QSettings(QSettings::defaultFormat(), QSettings::UserScope, QCoreApplication::organizationName(),
                     Zalos::Core::profileName(id));
}

bool writeMarker(const QString& folder) {
    QFile file(folder + QStringLiteral("/marker.txt"));
    return QDir().mkpath(folder) && file.open(QIODevice::WriteOnly) && file.write("x") == 1;
}

bool hasMarker(const QString& folder) { return QFile::exists(folder + QStringLiteral("/marker.txt")); }

QVariantMap rowOf(const AccountProfiles& accounts, const QString& id) {
    for (const QVariant& row : accounts.all()) {
        if (row.toMap().value(QStringLiteral("profile")).toString() == id) return row.toMap();
    }
    return {};
}

class OtherWindow {
public:
    explicit OtherWindow(const QString& id) : m_instance(instanceOf(id)) {
        m_instance.moveToThread(&m_thread);
        QObject::connect(&m_instance, &SingleInstance::leaveRequested, &m_instance, [this]() { ++leaves; });
        QObject::connect(&m_instance, &SingleInstance::quitRequested, &m_instance, [this]() { ++quits; });
        m_thread.start();
        inThread([this]() { started = m_instance.start(); });
    }
    ~OtherWindow() {
        inThread([this]() {
            m_instance.release();
            m_instance.moveToThread(QCoreApplication::instance()->thread());
        });
        m_thread.quit();
        m_thread.wait();
    }
    void close() {
        inThread([this]() { m_instance.release(); });
    }

    bool started{false};
    std::atomic<int> leaves{0};
    std::atomic<int> quits{0};

private:
    template <typename Work>
    void inThread(Work work) {
        QMetaObject::invokeMethod(&m_instance, work, Qt::BlockingQueuedConnection);
    }

    SingleInstance m_instance;
    QThread m_thread;
};

auto recordInto(QList<QStringList>& started) {
    return [&started](const QStringList& arguments) {
        started << arguments;
        return true;
    };
}

}

class TestAccountProfiles : public QObject {
    Q_OBJECT

private slots:
    void init() {
        Zalos::Core::applyAppIdentity();
        const QString settings = QSettings().fileName();
        QVERIFY2(isTemporary(settings), qPrintable(settings));
        for (const auto location : kProfileLocations) {
            const QString path = QStandardPaths::writableLocation(location);
            QVERIFY2(isTemporary(path), qPrintable(path));
        }
        m_dir = std::make_unique<QTemporaryDir>();
        QVERIFY(m_dir->isValid());
        QSettings().clear();
        for (int id = 2; id <= AccountProfiles::kMaxAccounts + 1; ++id) settingsOf(QString::number(id)).clear();
    }

    void argumentNamesTheProfile_data() {
        QTest::addColumn<QStringList>("arguments");
        QTest::addColumn<bool>("named");
        QTest::addColumn<QString>("id");
        QTest::newRow("none") << QStringList{"nola"} << false << QString();
        QTest::newRow("first") << QStringList{"nola", "--profile", "1"} << true << QString();
        QTest::newRow("two words") << QStringList{"nola", "--hidden", "--profile", "3"} << true << "3";
        QTest::newRow("one word") << QStringList{"nola", "--profile=12"} << true << "12";
        QTest::newRow("zero") << QStringList{"nola", "--profile", "0"} << false << QString();
        QTest::newRow("path") << QStringList{"nola", "--profile", "../x"} << false << QString();
        QTest::newRow("missing") << QStringList{"nola", "--profile"} << false << QString();
    }

    void argumentNamesTheProfile() {
        QFETCH(QStringList, arguments);
        QFETCH(bool, named);
        QFETCH(QString, id);
        QList<QByteArray> bytes;
        QList<char*> argv;
        for (const QString& argument : std::as_const(arguments)) bytes << argument.toUtf8();
        for (QByteArray& argument : bytes) argv << argument.data();
        const std::optional<QString> found = AccountProfiles::fromArguments(int(argv.size()), argv.data());
        QCOMPARE(found.has_value(), named);
        QCOMPARE(found.value_or(QString()), id);
    }

    void profileHasItsOwnPlace() {
        QCOMPARE(Zalos::Core::profileId(), QString());
        QCOMPARE(AccountProfiles::argumentsFor(QString()), (QStringList{"--profile", "1"}));
        const QString settings = QSettings().fileName();
        const QString instance = SingleInstance::defaultId();
        const QString shared = AccountProfiles::sharedDirectory();
        Zalos::Core::applyAppIdentity(QStringLiteral("2"));
        QCOMPARE(Zalos::Core::profileId(), QStringLiteral("2"));
        QVERIFY(QSettings().fileName() != settings);
        QVERIFY(SingleInstance::defaultId() != instance);
        QCOMPARE(QFileInfo(SingleInstance::defaultId()).path(), QFileInfo(instance).path());
        QCOMPARE(AccountProfiles::sharedDirectory(), shared);
    }

    void startPicksAnAccount_data() {
        QTest::addColumn<QStringList>("signedIn");
        QTest::addColumn<QStringList>("open");
        QTest::addColumn<QString>("last");
        QTest::addColumn<bool>("ask");
        QTest::addColumn<bool>("quiet");
        QTest::addColumn<QStringList>("running");
        QTest::addColumn<QString>("profile");
        QTest::addColumn<bool>("pick");
        QTest::addColumn<bool>("openOthers");

        const QStringList three{"", "2", "3"};
        QTest::newRow("nobody signed in")
            << QStringList() << QStringList() << QString() << true << false << QStringList() << QString() << false << false;
        QTest::newRow("only one account")
            << QStringList{"2"} << QStringList() << QString() << true << false << QStringList() << "2" << false << false;
        QTest::newRow("last used of the running ones")
            << three << three << "3" << true << false << QStringList{"2", "3"} << "3" << false << false;
        QTest::newRow("the one that is running")
            << three << three << "2" << true << false << QStringList{"3"} << "3" << false << false;
        QTest::newRow("asks")
            << three << three << "2" << true << false << QStringList() << QString() << true << false;
        QTest::newRow("a quiet start never asks")
            << three << three << "2" << true << true << QStringList() << "2" << false << true;
        QTest::newRow("last used of the open ones")
            << three << three << "3" << false << false << QStringList() << "3" << false << true;
        QTest::newRow("last used was closed")
            << three << QStringList{"3"} << "2" << false << false << QStringList() << "3" << false << true;
        QTest::newRow("all closed")
            << three << QStringList() << "2" << false << false << QStringList() << "2" << false << true;
    }

    void startPicksAnAccount() {
        QFETCH(QStringList, signedIn);
        QFETCH(QStringList, open);
        QFETCH(QString, last);
        QFETCH(bool, ask);
        QFETCH(bool, quiet);
        QFETCH(QStringList, running);
        QFETCH(QString, profile);
        QFETCH(bool, pick);
        QFETCH(bool, openOthers);
        QJsonArray rows{QJsonObject{{QStringLiteral("id"), QStringLiteral("9")}, {QStringLiteral("open"), true}}};
        for (const QString& id : std::as_const(signedIn)) {
            rows.append(QJsonObject{{QStringLiteral("id"), id},
                                    {QStringLiteral("uid"), QStringLiteral("u") + id},
                                    {QStringLiteral("open"), open.contains(id)}});
        }
        QFile file(m_dir->filePath(QStringLiteral("accounts.json")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QJsonDocument(QJsonObject{{QStringLiteral("accounts"), rows},
                                             {QStringLiteral("last"), last},
                                             {QStringLiteral("pick"), ask}})
                       .toJson());
        file.close();

        const auto start = AccountProfiles::chooseStart(m_dir->path(), quiet,
                                                        [&running](const QString& id) { return running.contains(id); });
        QCOMPARE(start.profile, profile);
        QCOMPARE(start.pick, pick);
        QCOMPARE(start.openOthers, openOthers);
    }

    void windowsSeeEachOther() {
        AccountProfiles first(m_dir->path(), QString());
        AccountProfiles second(m_dir->path(), QStringLiteral("2"));
        QSignalSpy changed(&first, &AccountProfiles::changed);
        first.signedIn(QStringLiteral("100"), QStringLiteral("An"), {});
        QCOMPARE(first.title(), QString());
        second.signedIn(QStringLiteral("200"), QStringLiteral("Bình"), QStringLiteral("a.jpg"));
        second.setUnread(4);
        QTRY_COMPARE(first.unreadElsewhere(), 4);
        QVERIFY(!changed.isEmpty());
        QCOMPARE(first.title(), QStringLiteral("An"));
        QCOMPARE(first.others().size(), 1);
        QCOMPARE(first.others().at(0).toMap().value(QStringLiteral("profile")).toString(), QStringLiteral("2"));
        QCOMPARE(first.others().at(0).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Bình"));
        QCOMPARE(first.all().size(), 2);
        QTRY_VERIFY(second.several());
        second.signedOut();
        QTRY_VERIFY(!first.several());
        QCOMPARE(first.unreadElsewhere(), 0);
    }

    void nameAndColorSetElsewhereAreKept() {
        AccountProfiles first(m_dir->path(), QString());
        AccountProfiles second(m_dir->path(), QStringLiteral("2"));
        first.signedIn(QStringLiteral("100"), QStringLiteral("An"), {});
        second.signedIn(QStringLiteral("200"), QStringLiteral("Bình"), {});
        const QString color = AccountProfiles::palette().at(3);
        second.decorate(QString(), QStringLiteral("  Công   việc "), color);
        first.setOpen(false);
        QCOMPARE(first.ownName(), QStringLiteral("Công việc"));
        QCOMPARE(first.color(), color);
        QTRY_COMPARE(rowOf(second, QString()).value(QStringLiteral("name")).toString(), QStringLiteral("Công việc"));
        QCOMPARE(rowOf(second, QString()).value(QStringLiteral("detail")).toString(), QStringLiteral("An"));
        QCOMPARE(rowOf(second, QString()).value(QStringLiteral("ringColor")).toString(), color);

        second.decorate(QString(), QStringLiteral("An"), QStringLiteral("red"));
        QCOMPARE(rowOf(second, QString()).value(QStringLiteral("label")).toString(), QString());
        QCOMPARE(rowOf(second, QString()).value(QStringLiteral("ringColor")).toString(), color);

        second.decorate(QString(), QStringLiteral("Công việc"), color);
        first.signedIn(QStringLiteral("101"), QStringLiteral("Dung"), {});
        QCOMPARE(first.ownName(), QStringLiteral("Dung"));
        QCOMPARE(first.color(), AccountProfiles::palette().at(0));
    }

    void sameAccountTwiceIsReported() {
        AccountProfiles first(m_dir->path(), QString());
        first.signedIn(QStringLiteral("100"), QStringLiteral("An"), {});
        AccountProfiles second(m_dir->path(), QStringLiteral("2"));
        QSignalSpy twice(&second, &AccountProfiles::alreadySignedIn);
        second.signedIn(QStringLiteral("100"), QStringLiteral("An"), {});
        QCOMPARE(twice.size(), 1);
        second.signedIn(QStringLiteral("100"), QStringLiteral("An B"), {});
        QCOMPARE(twice.size(), 1);
    }

    void addTakesAFreePlaceAndKeepsTheLook() {
        QSettings().setValue(QStringLiteral("appearance/themeMode"), QStringLiteral("dark"));
        QSettings().setValue(QStringLiteral("settings/language"), QStringLiteral("vi"));
        QSettings().setValue(QStringLiteral("auth/uid"), QStringLiteral("100"));
        QSettings().setValue(QStringLiteral("lock/hash"), QStringLiteral("secret"));
        QSettings().setValue(QStringLiteral("quiet/from"), 60);
        QSettings().setValue(QStringLiteral("quiet/passChats"), QStringList{QStringLiteral("100")});
        AccountProfiles first(m_dir->path(), QString());
        QList<QStringList> started;
        first.setLauncher(recordInto(started));
        first.signedIn(QStringLiteral("100"), QStringLiteral("An"), {});
        first.add();
        QCOMPARE(started, (QList<QStringList>{{"--profile", "2"}}));
        QCOMPARE(settingsOf(QStringLiteral("2")).value(QStringLiteral("appearance/themeMode")).toString(), QStringLiteral("dark"));
        QCOMPARE(settingsOf(QStringLiteral("2")).value(QStringLiteral("settings/language")).toString(), QStringLiteral("vi"));
        QVERIFY(!settingsOf(QStringLiteral("2")).contains(QStringLiteral("auth/uid")));
        QVERIFY(!settingsOf(QStringLiteral("2")).contains(QStringLiteral("lock/hash")));
        QCOMPARE(settingsOf(QStringLiteral("2")).value(QStringLiteral("quiet/from")).toInt(), 60);
        QVERIFY(!settingsOf(QStringLiteral("2")).contains(QStringLiteral("quiet/passChats")));

        AccountProfiles second(m_dir->path(), QStringLiteral("2"));
        second.signedIn(QStringLiteral("200"), QStringLiteral("Bình"), {});
        QTRY_VERIFY(first.several());
        first.add();
        QCOMPARE(started.last(), (QStringList{"--profile", "3"}));
        first.open(QStringLiteral("2"));
        QCOMPARE(started.last(), (QStringList{"--profile", "2"}));
        second.setLauncher(recordInto(started));
        second.open(QString());
        QCOMPARE(started.last(), (QStringList{"--profile", "1"}));
        second.signedOut();
        QTRY_VERIFY(!first.several());
        first.add();
        QCOMPARE(started.last(), (QStringList{"--profile", "2"}));
    }

    void policyKeepsOneAccount() {
        QFile policy(m_dir->filePath(QStringLiteral("policy.json")));
        QVERIFY(policy.open(QIODevice::WriteOnly));
        policy.write(R"({"MultipleAccountsAllowed":false})");
        policy.close();
        Zalos::Core::Platform::Policy::load({policy.fileName()});
        const auto restorePolicy = qScopeGuard([] { Zalos::Core::Platform::Policy::load({}); });
        AccountProfiles accounts(m_dir->path(), QString());
        QList<QStringList> started;
        accounts.setLauncher(recordInto(started));
        accounts.signedIn(QStringLiteral("100"), QStringLiteral("An"), {});
        QVERIFY(!accounts.canAdd());
        accounts.add();
        QVERIFY(started.isEmpty());
    }

    void openedAccountsStartAgain() {
        {
            AccountProfiles second(m_dir->path(), QStringLiteral("2"));
            second.signedIn(QStringLiteral("200"), QStringLiteral("Bình"), {});
            AccountProfiles third(m_dir->path(), QStringLiteral("3"));
            third.signedIn(QStringLiteral("300"), QStringLiteral("Chi"), {});
            third.setOpen(false);
        }
        AccountProfiles first(m_dir->path(), QString());
        QList<QStringList> started;
        first.setLauncher(recordInto(started));
        first.startOthers();
        QCOMPARE(started, (QList<QStringList>{{"--profile", "2", "--hidden"}}));
    }

    void pickingOneLeavesTheOthersClosed() {
        AccountProfiles second(m_dir->path(), QStringLiteral("2"));
        second.signedIn(QStringLiteral("200"), QStringLiteral("Bình"), {});
        AccountProfiles third(m_dir->path(), QStringLiteral("3"));
        third.signedIn(QStringLiteral("300"), QStringLiteral("Chi"), {});
        second.used();
        QCOMPARE(AccountProfiles::chooseStart(m_dir->path(), false, [](const QString&) { return true; }).profile,
                 QStringLiteral("2"));

        AccountProfiles picker(m_dir->path(), QStringLiteral("picker"));
        QVERIFY(AccountProfiles::palette().contains(picker.color()));
        QCOMPARE(picker.others().size(), 2);
        QList<QStringList> started;
        picker.setLauncher(recordInto(started));
        picker.openOnly(QStringLiteral("3"));
        QCOMPARE(started, (QList<QStringList>{{"--profile", "3"}}));
        QCOMPARE(rowOf(picker, QStringLiteral("2")).value(QStringLiteral("running")).toBool(), false);
        QCOMPARE(rowOf(picker, QStringLiteral("3")).value(QStringLiteral("running")).toBool(), true);
    }

    void removalDeletesOnlyThatProfile() {
        AccountProfiles first(m_dir->path(), QString());
        AccountProfiles second(m_dir->path(), QStringLiteral("2"));
        AccountProfiles third(m_dir->path(), QStringLiteral("3"));
        first.signedIn(QStringLiteral("100"), QStringLiteral("An"), {});
        second.signedIn(QStringLiteral("200"), QStringLiteral("Bình"), {});
        third.signedIn(QStringLiteral("300"), QStringLiteral("Chi"), {});
        second.setPicture(QImage(8, 8, QImage::Format_ARGB32));
        third.setPicture(QImage(8, 8, QImage::Format_ARGB32));
        const QString shared = AccountProfiles::sharedDirectory();
        QVERIFY2(isTemporary(shared), qPrintable(shared));
        QVERIFY(writeMarker(shared));
        for (const QString& id : {QString(), QStringLiteral("2"), QStringLiteral("3")}) {
            for (const auto location : kProfileLocations) {
                const QString folder = folderOf(location, id);
                QVERIFY2(isTemporary(folder), qPrintable(folder));
                QVERIFY(writeMarker(folder));
            }
            QSettings settings = settingsOf(id);
            settings.setValue(QStringLiteral("settings/language"), QStringLiteral("vi"));
        }
        QTRY_COMPARE(first.others().size(), 2);

        first.remove(QString());
        first.remove(QStringLiteral("7"));
        QCOMPARE(first.removing(), QString());

        OtherWindow running(QStringLiteral("2"));
        QVERIFY(running.started);
        QSignalSpy removed(&first, &AccountProfiles::removed);
        first.remove(QStringLiteral("2"));
        QCOMPARE(first.removing(), QStringLiteral("2"));
        QTRY_COMPARE(running.leaves.load(), 1);
        QVERIFY(removed.isEmpty());
        QVERIFY(hasMarker(folderOf(QStandardPaths::AppDataLocation, QStringLiteral("2"))));
        running.close();
        QTRY_COMPARE(removed.size(), 1);
        QVERIFY(removed.takeFirst().first().toBool());
        QCOMPARE(first.removing(), QString());
        for (const auto location : kProfileLocations) {
            QVERIFY(!QDir(folderOf(location, QStringLiteral("2"))).exists());
            QVERIFY(hasMarker(folderOf(location, QString())));
            QVERIFY(hasMarker(folderOf(location, QStringLiteral("3"))));
        }
        QVERIFY(hasMarker(shared));
        QVERIFY(!QFile::exists(settingsOf(QStringLiteral("2")).fileName()));
        QVERIFY(QFile::exists(settingsOf(QStringLiteral("3")).fileName()));
        QVERIFY(!QFile::exists(m_dir->filePath(QStringLiteral("2.png"))));
        QVERIFY(QFile::exists(m_dir->filePath(QStringLiteral("3.png"))));
        QVERIFY(rowOf(first, QStringLiteral("2")).isEmpty());
        QCOMPARE(first.others().size(), 1);

        QSignalSpy removedFirst(&third, &AccountProfiles::removed);
        QTRY_VERIFY(!rowOf(third, QString()).isEmpty());
        third.remove(QString());
        QCOMPARE(third.removing(), QStringLiteral("1"));
        QTRY_COMPARE(removedFirst.size(), 1);
        QVERIFY(removedFirst.first().first().toBool());
        for (const auto location : kProfileLocations) {
            QVERIFY(!hasMarker(folderOf(location, QString())));
            QVERIFY(hasMarker(folderOf(location, QStringLiteral("3"))));
        }
        QVERIFY(hasMarker(shared));
        QVERIFY(rowOf(third, QString()).isEmpty());
    }

    void brokenListIsIgnored() {
        QFile file(m_dir->path() + QStringLiteral("/accounts.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{\"accounts\":[{\"id\":\"../../x\",\"uid\":\"1\"},7");
        file.close();
        AccountProfiles first(m_dir->path(), QString());
        QVERIFY(!first.several());
        first.signedIn(QStringLiteral("100"), QStringLiteral("An"), {});
        QVERIFY(AccountProfiles(m_dir->path(), QStringLiteral("2")).several());
    }

    void otherWindowsAreAskedToQuit() {
        AccountProfiles first(m_dir->path(), QString());
        OtherWindow running(QStringLiteral("2"));
        QVERIFY(running.started);
        QVERIFY(AccountProfiles::isRunning(QStringLiteral("2")));
        QVERIFY(!AccountProfiles::isRunning(QStringLiteral("3")));
        first.quitOthers();
        QTRY_COMPARE(running.quits.load(), 1);
    }

    void updateWaitsUntilTheOtherAccountsClose() {
        AccountProfiles first(m_dir->path(), QString());
        QSignalSpy closed(&first, &AccountProfiles::othersClosed);
        first.closeOthers(30000);
        QCOMPARE(closed.size(), 1);
        QVERIFY(!first.closingOthers());

        OtherWindow running(QStringLiteral("2"));
        QVERIFY(running.started);
        first.closeOthers(30000);
        QTRY_COMPARE(running.quits.load(), 1);
        QVERIFY(first.closingOthers());
        QCOMPARE(closed.size(), 1);
        running.close();
        QTRY_COMPARE(closed.size(), 2);
    }

    void updateGoesOnWhenAnAccountStaysOpen() {
        AccountProfiles first(m_dir->path(), QString());
        SingleInstance running(instanceOf(QStringLiteral("2")));
        QVERIFY(running.start());
        QSignalSpy closed(&first, &AccountProfiles::othersClosed);
        first.closeOthers(300);
        QVERIFY(closed.isEmpty());
        QTRY_COMPARE(closed.size(), 1);
    }

    void onlyOneWindowLooksForUpdates() {
        auto first = std::make_unique<AccountProfiles>(m_dir->path(), QString());
        AccountProfiles second(m_dir->path(), QStringLiteral("2"));
        QVERIFY(first->leadsUpdates());
        QVERIFY(first->leadsUpdates());
        QVERIFY(!second.leadsUpdates());
        first.reset();
        QVERIFY(second.leadsUpdates());
    }

private:
    std::unique_ptr<QTemporaryDir> m_dir;
};

int main(int argc, char* argv[]) {
#ifndef Q_OS_WIN
    const QTemporaryDir home;
    qputenv("HOME", QFile::encodeName(home.path()));
    qputenv("XDG_CONFIG_HOME", QFile::encodeName(home.filePath(QStringLiteral("config"))));
    qputenv("XDG_DATA_HOME", QFile::encodeName(home.filePath(QStringLiteral("data"))));
    qputenv("XDG_CACHE_HOME", QFile::encodeName(home.filePath(QStringLiteral("cache"))));
#endif
    QCoreApplication app(argc, argv);
    TestAccountProfiles test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_account_profiles.moc"
