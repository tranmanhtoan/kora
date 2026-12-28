#include <QCoreApplication>
#include <QFile>
#include <QNetworkProxy>
#include <QSet>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>
#include <QXmlStreamReader>

#include "network/message_scheduler.h"
#include "network/update_controller.h"
#include "platform/app_lock.h"
#include "platform/app_settings.h"
#include "platform/diagnostics.h"
#include "platform/notification_rules.h"
#include "platform/policy.h"

using Zalos::Core::Network::MessageScheduler;
using Zalos::Core::Network::UpdateController;
using Zalos::Core::Platform::AppLock;
using Zalos::Core::Platform::Diagnostics;
using Zalos::Core::Platform::NotificationRules;
using Zalos::Core::Platform::Policy;
namespace AppSettings = Zalos::Core::Platform::AppSettings;
namespace PolicyKey = Zalos::Core::Platform::PolicyKey;

namespace {

QDateTime at(int day, int hour, int minute) {
    return QDateTime(QDate(2026, 1, 5).addDays(day), QTime(hour, minute));
}

QString writeFile(const QTemporaryDir& dir, const QString& name, const QByteArray& data) {
    const QString path = dir.filePath(name);
    QFile file(path);
    if (file.open(QIODevice::WriteOnly)) file.write(data);
    return path;
}

QByteArray sourceFile(const QString& relative) {
    QFile file(QStringLiteral(ZALOS_SOURCE_DIR "/") + relative);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

}

class TestOffice : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        QCoreApplication::setOrganizationName(QStringLiteral("Nola"));
        QCoreApplication::setApplicationName(QStringLiteral("NolaOfficeTest"));
        QSettings().clear();
    }

    void cleanup() {
        Policy::load({});
        QSettings().clear();
    }

    void policyReadsKnownKeys() {
        QTemporaryDir dir;
        qputenv("NOLA_TEST_DIR", "C:/data");
        Policy::load({writeFile(dir, "policy.json", R"({"AppLockRequired":true,"AppLockMinutes":5,"CopyTextAllowed":false,
            "BackupStoreKinds":" s3 , folder ","DownloadFolder":"%NOLA_TEST_DIR%/in","Proxy":"socks5:\/\/10.0.0.1:1080","Other":1})")});

        QVERIFY(Policy::managed());
        QVERIFY(Policy::locked(PolicyKey::kAppLockRequired));
        QVERIFY(!Policy::locked(PolicyKey::kAutostart));
        QVERIFY(!Policy::value(QStringLiteral("Other")).isValid());
        QCOMPARE(Policy::allowed(PolicyKey::kCopyTextAllowed), false);
        QCOMPARE(Policy::allowed(PolicyKey::kMassSendAllowed), true);
        QCOMPARE(Policy::list(PolicyKey::kBackupStoreKinds), QStringList({"s3", "folder"}));
        QCOMPARE(Policy::downloadFolder(), QStringLiteral("C:/data/in"));

        AppSettings::writeInt(QStringLiteral("lock/autoMinutes"), 60);
        QCOMPARE(AppSettings::readInt(QStringLiteral("lock/autoMinutes")), 5);
        AppSettings::writeString(QStringLiteral("settings/downloadDir"), QStringLiteral("D:/mine"));
        QCOMPARE(AppSettings::readString(QStringLiteral("settings/downloadDir")), QStringLiteral("C:/data/in"));

        const auto proxy = Policy::proxy();
        QVERIFY(proxy.has_value());
        QCOMPARE(proxy->type(), QNetworkProxy::Socks5Proxy);
        QCOMPARE(proxy->port(), quint16(1080));
    }

    void policyFirstRootWins() {
        QTemporaryDir dir;
        Policy::load({writeFile(dir, "machine.json", R"({"AppLockMinutes":1,"Proxy":"ftp:\/\/nope"})"),
                      writeFile(dir, "user.json", R"({"AppLockMinutes":9,"Autostart":true,"Proxy":"direct"})")});
        QCOMPARE(Policy::value(PolicyKey::kAppLockMinutes).toInt(), 1);
        QCOMPARE(Policy::value(PolicyKey::kAutostart).toBool(), true);
        QVERIFY(!Policy::proxy().has_value());
    }

    void requiredAppLockStaysOn() {
        QTemporaryDir dir;
        Policy::load({writeFile(dir, "policy.json", R"({"AppLockRequired":true})")});
        AppLock lock;
        QVERIFY(lock.required());
        QVERIFY(lock.locked());
        QVERIFY(lock.setPasscode(QString(), QStringLiteral("482913")));
        QVERIFY(!lock.locked());
        QVERIFY(!lock.removePasscode(QStringLiteral("482913")));
        QVERIFY(lock.hasPasscode());
        lock.forgetPasscode();
        QVERIFY(lock.locked());
    }

    void quietScheduleCrossesMidnight() {
        NotificationRules::Config config;
        config.enabled = true;
        config.from = 22 * 60;
        config.to = 7 * 60;
        config.days = 1;
        QVERIFY(!NotificationRules::scheduled(config, at(0, 21, 59)));
        QVERIFY(NotificationRules::scheduled(config, at(0, 22, 0)));
        QVERIFY(NotificationRules::scheduled(config, at(1, 6, 59)));
        QVERIFY(!NotificationRules::scheduled(config, at(1, 7, 0)));
        QVERIFY(!NotificationRules::scheduled(config, at(1, 22, 0)));
        QVERIFY(!NotificationRules::scheduled(config, at(0, 6, 0)));

        config.from = 12 * 60;
        config.to = 13 * 60;
        config.days = 1 << 6;
        QVERIFY(NotificationRules::scheduled(config, at(6, 12, 0)));
        QVERIFY(!NotificationRules::scheduled(config, at(6, 13, 0)));
        QVERIFY(!NotificationRules::scheduled(config, at(5, 12, 30)));

        config.enabled = false;
        QVERIFY(!NotificationRules::scheduled(config, at(6, 12, 30)));
    }

    void quietScheduleUsesWallClock() {
        NotificationRules::Config config;
        config.enabled = true;
        const QDateTime night(QDate(2026, 1, 5), QTime(23, 0), QTimeZone("Asia/Ho_Chi_Minh"));
        QVERIFY(NotificationRules::scheduled(config, night));
        QVERIFY(!NotificationRules::scheduled(config, night.toTimeZone(QTimeZone("UTC"))));
    }

    void quietHoursFilterAlerts() {
        using Kind = NotificationRules::Kind;
        const QDateTime noon = at(0, 12, 0);
        NotificationRules::Config config;
        config.onUntil = noon.toMSecsSinceEpoch() + 3600000;

        QVERIFY(!NotificationRules::allowed(config, {Kind::Message, "g1", false}, noon));
        QVERIFY(NotificationRules::allowed(config, {Kind::Message, "g1", true}, noon));
        QVERIFY(!NotificationRules::allowed(config, {Kind::FriendRequest, {}, false}, noon));
        QVERIFY(NotificationRules::allowed(config, {Kind::Call, "u1", false}, noon));
        config.callsRing = false;
        QVERIFY(!NotificationRules::allowed(config, {Kind::Call, "u1", false}, noon));
        config.mentionsPass = false;
        QVERIFY(!NotificationRules::allowed(config, {Kind::Message, "g1", true}, noon));
        config.passChats = {"g1"};
        QVERIFY(NotificationRules::allowed(config, {Kind::Message, "g1", false}, noon));

        config.mentionOnly = {"g1"};
        QVERIFY(!NotificationRules::allowed(config, {Kind::Message, "g1", false}, noon));
        QVERIFY(!NotificationRules::allowed(config, {Kind::Reaction, "g1", false}, noon));

        config.offUntil = noon.toMSecsSinceEpoch() + 60000;
        QVERIFY(NotificationRules::allowed(config, {Kind::Message, "g2", false}, noon));
        QVERIFY(!NotificationRules::allowed(config, {Kind::Message, "g1", false}, noon));
        QVERIFY(NotificationRules::allowed(config, {Kind::Message, "g1", true}, noon));
    }

    void quietResumesInTheMorning() {
        QCOMPARE(NotificationRules::nextMorning(at(0, 7, 59)), at(0, 8, 0));
        QCOMPARE(NotificationRules::nextMorning(at(0, 8, 0)), at(1, 8, 0));
    }

    void updatesHeldByPolicy() {
        QVERIFY(UpdateController::updateHeld("1.9.0", true, {}, 0, 0, 0));
        QVERIFY(!UpdateController::updateHeld("1.9.0", false, "1.9.0", 0, 0, 0));
        QVERIFY(UpdateController::updateHeld("1.9.1", false, "1.9.0", 0, 0, 0));
        QVERIFY(UpdateController::updateHeld("2.0.0", false, {}, 7, 1000, 1000 + 7 * 86400 - 1));
        QVERIFY(!UpdateController::updateHeld("2.0.0", false, {}, 7, 1000, 1000 + 7 * 86400));
    }

    void diagnosticsDropPrivateText() {
        const QString log = QString::fromUtf8(
            "2026-01-05 send {\"name\":\"Trần Văn A\",\"uid\":123456789012} from 192.168.1.2\n"
            "open C:/Users/someone/AppData/x.db https://host.example/path?k=secret\n"
            "mail a.b@example.com id 9876543210 token AAAABBBBCCCCDDDDEEEEFFFFGGGGHHHH12 \"quoted words\"");
        const QString out = Diagnostics::filtered(log, QStringLiteral("C:/Users/someone"));
        for (const char* secret : {"Trần", "123456789012", "192.168.1.2", "someone", "secret", "a.b@example.com",
                                   "9876543210", "AAAABBBB", "quoted words"}) {
            QVERIFY2(!out.contains(QString::fromUtf8(secret)), secret);
        }
        QVERIFY(out.contains(QStringLiteral("name:str(")));
        QVERIFY(out.contains(QStringLiteral("https://host.example/...")));
        QVERIFY(out.startsWith(QStringLiteral("2026-01-05 send")));
    }

    void diagnosticsReportHidesPolicyValues() {
        QTemporaryDir dir;
        Policy::load({writeFile(dir, "policy.json", R"({"AppLockRequired":true,"Proxy":"http:\/\/10.0.0.1:3128"})")});
        const QString report = Diagnostics::policyReport();
        QVERIFY(report.contains(QStringLiteral("Managed: yes")));
        QVERIFY(report.contains(QStringLiteral("AppLockRequired: true")));
        QVERIFY(report.contains(QStringLiteral("Proxy: set")));
        QVERIFY(!report.contains(QStringLiteral("10.0.0.1")));
    }

    void diagnosticsZipLayout() {
        const QByteArray data = Diagnostics::zip({{"a.txt", "hello"}, {"b.txt", ""}});
        QVERIFY(data.startsWith("PK\x03\x04"));
        QCOMPARE(data.mid(14, 4), QByteArray::fromHex("86a61036"));
        const QByteArray end = data.right(22);
        QVERIFY(end.startsWith("PK\x05\x06"));
        QCOMPARE(int(end.at(10)), 2);
        QVERIFY(data.contains("a.txt") && data.contains("b.txt") && data.contains("hello"));
    }

    void admxMatchesPolicyKeys() {
        QXmlStreamReader admx(sourceFile("packaging/windows/policy/Nola.admx"));
        QSet<QString> values;
        QSet<QString> strings;
        QSet<QString> presentations;
        while (!admx.atEnd()) {
            if (admx.readNext() != QXmlStreamReader::StartElement) continue;
            for (const QXmlStreamAttribute& attribute : admx.attributes()) {
                const QString text = attribute.value().toString();
                if (attribute.name() == QLatin1String("valueName")) values.insert(text);
                if (text.startsWith(QLatin1String("$(string."))) strings.insert(text.mid(9).chopped(1));
                if (text.startsWith(QLatin1String("$(presentation."))) presentations.insert(text.mid(15).chopped(1));
            }
        }
        QVERIFY2(!admx.hasError(), qPrintable(admx.errorString()));
        const QStringList keys = Policy::keys();
        QCOMPARE(values, QSet<QString>(keys.cbegin(), keys.cend()));

        for (const char* language : {"vi-VN", "en-US"}) {
            QXmlStreamReader adml(sourceFile(QStringLiteral("packaging/windows/policy/%1/Nola.adml").arg(language)));
            QSet<QString> foundStrings;
            QSet<QString> foundPresentations;
            while (!adml.atEnd()) {
                if (adml.readNext() != QXmlStreamReader::StartElement) continue;
                const QString id = adml.attributes().value(QLatin1String("id")).toString();
                if (adml.name() == QLatin1String("string")) foundStrings.insert(id);
                if (adml.name() == QLatin1String("presentation")) foundPresentations.insert(id);
            }
            QVERIFY2(!adml.hasError(), qPrintable(adml.errorString()));
            QVERIFY2(foundStrings.contains(strings), language);
            QCOMPARE(foundPresentations, presentations);
        }
    }

    void schedulePresets() {
        QCOMPARE(MessageScheduler::presetAt("tonight", at(0, 10, 0)), at(0, 20, 0));
        QVERIFY(!MessageScheduler::presetAt("tonight", at(0, 20, 0)).isValid());
        QCOMPARE(MessageScheduler::presetAt("tomorrow", at(0, 23, 0)), at(1, 8, 0));
        QCOMPARE(MessageScheduler::presetAt("monday", at(0, 6, 0)), at(7, 8, 0));
        QCOMPARE(MessageScheduler::presetAt("monday", at(6, 6, 0)), at(7, 8, 0));
        QCOMPARE(MessageScheduler::parseMs("5/1/2026", "8:30"), double(at(0, 8, 30).toMSecsSinceEpoch()));
        QCOMPARE(MessageScheduler::parseMs("31/2/2026", "08:00"), 0.0);
        QCOMPARE(MessageScheduler::parseMs("5/1/2026", ""), 0.0);
    }

    void lateScheduledMessageWaitsForTheUser() {
        const QString uid = QStringLiteral("u-office-sched");
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        QStringList sent;
        const auto wire = [&sent](MessageScheduler& scheduler, const QString& account) {
            scheduler.setAccount(account);
            scheduler.setReadyCheck([]() { return true; });
            scheduler.setNameResolver([](const QString& convId) { return "name " + convId; });
            scheduler.setSender([&sent](const QString&, bool, const QString& text, const QJsonArray&,
                                        const std::function<void(bool, const QString&)>& done) {
                sent << text;
                done(true, QString());
            });
        };
        {
            MessageScheduler scheduler;
            wire(scheduler, uid);
            QVERIFY(scheduler.schedule("c1", false, "late", now + 60000));
            QVERIFY(scheduler.schedule("c2", false, "soon", now + 3600000));
            QSignalSpy missed(&scheduler, &MessageScheduler::missed);
            scheduler.runDue(now + 12 * 60000);
            QCOMPARE(missed.count(), 1);
            QCOMPARE(missed.at(0).at(0).toInt(), 1);
            QVERIFY(sent.isEmpty());
        }
        MessageScheduler scheduler;
        wire(scheduler, uid);
        QVariantList entries = scheduler.entries();
        QCOMPARE(entries.size(), 2);
        const QVariantMap late = entries.at(0).toMap();
        QCOMPARE(late.value("state").toString(), QStringLiteral("missed"));
        QCOMPARE(late.value("name").toString(), QStringLiteral("name c1"));
        const QString soon = entries.at(1).toMap().value("id").toString();

        QVERIFY(scheduler.update(soon, "changed", now + 7200000));
        QVERIFY(!scheduler.update(soon, "  ", now + 7200000));
        QVERIFY(!scheduler.update(soon, "past", now));
        QCOMPARE(scheduler.entries().at(1).toMap().value("text").toString(), QStringLiteral("changed"));

        QVERIFY(scheduler.sendNow(late.value("id").toString()));
        QCOMPARE(sent, QStringList{"late"});
        QCOMPARE(scheduler.entries().size(), 1);
        scheduler.cancel(soon);
        QVERIFY(scheduler.entries().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestOffice)
#include "test_office.moc"
