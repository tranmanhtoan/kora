#include <QDir>
#include <QTest>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>

#ifndef _WIN32
#include <unistd.h>
#endif

#include "app_identity.h"
#include "core/network/session_vault.h"
#include "core/network/zalo_client.h"
#include "core/platform/shortcut_map.h"
#include "core/platform/single_instance.h"
#include "core/platform/storage_manager.h"
#include "core/platform/system_tray.h"

using Zalos::Core::Platform::SingleInstance;

namespace {

struct Locations {
    QString settingsFile;
    QString data;
    QString cache;
};

Locations currentLocations() {
    return {QSettings().fileName(), QStandardPaths::writableLocation(QStandardPaths::AppDataLocation),
            QStandardPaths::writableLocation(QStandardPaths::CacheLocation)};
}

bool disjoint(const QString& a, const QString& b) {
    return a != b && !a.startsWith(b + QLatin1Char('/')) && !b.startsWith(a + QLatin1Char('/'));
}

}

class TestIdentity : public QObject {
    Q_OBJECT

    QTemporaryDir m_home;
    Locations m_upstream;

private slots:
    void initTestCase() {
        QVERIFY(m_home.isValid());
        qputenv("XDG_CONFIG_HOME", (m_home.path() + "/config").toUtf8());
        qputenv("XDG_DATA_HOME", (m_home.path() + "/data").toUtf8());
        qputenv("XDG_CACHE_HOME", (m_home.path() + "/cache").toUtf8());
        qunsetenv("SNAP");

        QCoreApplication::setOrganizationName(QStringLiteral("Zalos"));
        QCoreApplication::setApplicationName(QStringLiteral("Zalos"));
        m_upstream = currentLocations();
#ifdef _WIN32
        QVERIFY(m_upstream.data.startsWith(QDir::tempPath()));
#endif
        for (const auto* app : {"Zalos", "ZalosApp"}) {
            QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("Zalos"),
                               QString::fromLatin1(app));
            settings.setValue(QStringLiteral("fixture/upstream"), true);
        }
        Zalos::Core::applyAppIdentity();
    }

    void settingsAndDirectoriesAreDisjoint() {
        const Locations fork = currentLocations();
        QVERIFY(disjoint(fork.settingsFile, m_upstream.settingsFile));
        QVERIFY(disjoint(fork.data, m_upstream.data));
        QVERIFY(disjoint(fork.cache, m_upstream.cache));
        QVERIFY(!QSettings().contains(QStringLiteral("fixture/upstream")));
        QVERIFY(disjoint(Zalos::Core::Platform::StorageManager::privateTempDir(), m_upstream.data));

        Zalos::Core::Platform::ShortcutMap shortcuts;
        QVERIFY(disjoint(shortcuts.customPath(), m_home.path() + "/config/Zalos"));
    }

    void runtimeLockAndSocketAreDisjoint() {
        const SingleInstance instance(SingleInstance::defaultId(), m_home.path());
#ifdef _WIN32
        QVERIFY(instance.lockPath().startsWith(m_home.path() + QStringLiteral("/nola-S-1-")));
        QVERIFY(instance.socketPath().startsWith(QStringLiteral("nola-S-1-")));
#else
        const QString upstreamPrefix = m_home.path() + QStringLiteral("/zalos-%1-").arg(getuid());
        QVERIFY(!instance.lockPath().startsWith(upstreamPrefix));
        QVERIFY(!instance.socketPath().startsWith(upstreamPrefix));
        QVERIFY(instance.lockPath().startsWith(m_home.path() + QStringLiteral("/nola-%1-").arg(getuid())));
#endif
    }

    void keyringAttributesAreDisjoint() {
        const auto attributes = Zalos::Core::Network::SessionVault::keyAttributes();
        QCOMPARE(attributes.value(QStringLiteral("application")), QStringLiteral("nola"));
    }

    void autostartAndDesktopIdsAreDisjoint() {
#ifndef _WIN32
        using Zalos::Core::Network::ZaloClient;
        using Zalos::Core::Platform::SystemTrayController;
        QCOMPARE(ZaloClient::autostartFilePath(), m_home.path() + "/config/autostart/nola.desktop");
        QVERIFY(!SystemTrayController::launcherDesktopFiles().contains(QStringLiteral("zalos.desktop")));
#endif
        QCOMPARE(Zalos::Core::desktopFileId(false), QStringLiteral("nola"));
        QCOMPARE(Zalos::Core::desktopFileId(true), QStringLiteral("io.github.chocodev11.nola"));
    }
};

QTEST_GUILESS_MAIN(TestIdentity)
#include "test_identity.moc"
