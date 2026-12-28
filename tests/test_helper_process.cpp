#include <QCoreApplication>
#include <QSignalSpy>
#include <QTest>

#include "core/helper_main.h"
#include "core/platform/helper_process.h"

using Zalos::Core::Platform::HelperProcess;

class TestHelperProcess : public QObject {
    Q_OBJECT

private slots:
    void messagesComeBackWhole() {
        HelperProcess helper(QStringLiteral("echo"));
        QSignalSpy received(&helper, &HelperProcess::received);
        const QByteArray large(5 << 20, '\n');
        helper.send({{QStringLiteral("id"), 1}, {QStringLiteral("data"), large}});
        helper.send({{QStringLiteral("id"), 2}});
        QTRY_COMPARE_WITH_TIMEOUT(received.size(), 2, 20000);
        QCOMPARE(received.at(0).at(0).value<QCborMap>().value(QStringLiteral("data")).toByteArray(), large);
        QCOMPARE(received.at(1).at(0).value<QCborMap>().value(QStringLiteral("id")).toInteger(), 2);
    }

    void startsAgainAfterStop() {
        HelperProcess helper(QStringLiteral("echo"));
        QSignalSpy received(&helper, &HelperProcess::received);
        QSignalSpy finished(&helper, &HelperProcess::finished);
        helper.send({{QStringLiteral("id"), 1}});
        QTRY_COMPARE_WITH_TIMEOUT(received.size(), 1, 20000);
        helper.stop();
        QCOMPARE(finished.size(), 1);
        helper.send({{QStringLiteral("id"), 2}});
        QTRY_COMPARE_WITH_TIMEOUT(received.size(), 2, 20000);
    }

    void unknownHelperFinishes() {
        HelperProcess helper(QStringLiteral("nothing"));
        QSignalSpy finished(&helper, &HelperProcess::finished);
        helper.send({});
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 20000);
    }
};

int main(int argc, char* argv[]) {
    if (Zalos::Core::isHelperRun(argc, argv)) return Zalos::Core::helperMain(argc, argv);
    QCoreApplication app(argc, argv);
    TestHelperProcess test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_helper_process.moc"
