#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>

#include <sodium.h>

#include <memory>

#include "network/endpoint_switch.h"
#include "network/update_controller.h"
#include "platform/app_settings.h"

using namespace Zalos::Core::Network;
namespace AppSettings = Zalos::Core::Platform::AppSettings;
namespace Platform = Zalos::Core::Platform;

namespace {

constexpr qint64 kNow = 1800000000;

struct Response {
    QByteArray raw;
    bool keepOpen{false};
};

Response ok(const QByteArray& body, bool withLength = true, const QByteArray& extra = {}) {
    QByteArray raw = "HTTP/1.1 200 OK\r\nConnection: close\r\n" + extra;
    if (withLength) raw += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    return {raw + "\r\n" + body};
}

Response redirect(const QByteArray& target) {
    return {"HTTP/1.1 302 Found\r\nConnection: close\r\nContent-Length: 0\r\nLocation: " + target + "\r\n\r\n"};
}

class Server {
public:
    Server() {
        m_server.listen(QHostAddress::LocalHost, 0);
        QObject::connect(&m_server, &QTcpServer::newConnection, &m_server, [this]() {
            while (QTcpSocket* socket = m_server.nextPendingConnection()) {
                auto buffer = std::make_shared<QByteArray>();
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket, buffer]() {
                    buffer->append(socket->readAll());
                    if (!buffer->contains("\r\n\r\n")) return;
                    requests.append(*buffer);
                    const QByteArray path = buffer->split(' ').value(1);
                    buffer->clear();
                    const Response response = routes.value(
                        path, {"HTTP/1.1 404 Not Found\r\nConnection: close\r\nContent-Length: 0\r\n\r\n"});
                    socket->write(response.raw);
                    if (!response.keepOpen) socket->disconnectFromHost();
                });
            }
        });
    }

    QString url(const QString& path) const {
        return QStringLiteral("http://127.0.0.1:%1%2").arg(m_server.serverPort()).arg(path);
    }

    QHash<QByteArray, Response> routes;
    QList<QByteArray> requests;

private:
    QTcpServer m_server;
};

struct Keys {
    QByteArray publicKey{crypto_sign_PUBLICKEYBYTES, 0};
    QByteArray secretKey{crypto_sign_SECRETKEYBYTES, 0};

    Keys() {
        crypto_sign_keypair(reinterpret_cast<unsigned char*>(publicKey.data()),
                            reinterpret_cast<unsigned char*>(secretKey.data()));
    }

    QByteArray sign(const QByteArray& body) const {
        QByteArray signature(crypto_sign_BYTES, 0);
        crypto_sign_detached(reinterpret_cast<unsigned char*>(signature.data()), nullptr,
                             reinterpret_cast<const unsigned char*>(body.constData()), body.size(),
                             reinterpret_cast<const unsigned char*>(secretKey.constData()));
        return signature;
    }
};

QString hashOf(const QByteArray& data) {
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

QString arch() {
    const QString value = QSysInfo::buildCpuArchitecture();
    return value == QLatin1String("arm64") ? QStringLiteral("aarch64") : value;
}

bool write(const QString& path, const QByteArray& data) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(data) == data.size();
}

QByteArray read(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

struct Fixture {
    Server server;
    QTemporaryDir dir;
    Keys keys;
    QByteArray package{QByteArray("new-package-").repeated(4000)};
    qint64 clock{kNow};

    Fixture() { write(appPath(), "old-package"); }

    QString appPath() const { return dir.filePath(QStringLiteral("Nola.AppImage")); }
    QString updates() const { return dir.filePath(QStringLiteral("updates")); }
    QString downloaded() const { return updates() + QStringLiteral("/Nola-2.0.0.AppImage"); }

    UpdateConfig config() {
        UpdateConfig config;
        config.publicKey = keys.publicKey;
        config.manifestUrl = QUrl(server.url(QStringLiteral("/manifest.json")));
        config.currentVersion = QStringLiteral("1.0.0");
        config.directory = Platform::prepareUpdateDirectory(dir.path());
        config.packageKind = Platform::PackageKind::AppImage;
        config.appImagePath = appPath();
        config.allowLoopbackHttp = true;
        config.now = [this]() { return clock; };
        return config;
    }

    QJsonObject entry(const QString& kind = QStringLiteral("appimage")) const {
        return {{"kind", kind},
                {"arch", arch()},
                {"url", server.url(QStringLiteral("/Nola-2.0.0.AppImage"))},
                {"size", package.size()},
                {"sha256", hashOf(package)}};
    }

    QJsonObject manifest(qint64 sequence = 5) const {
        return {{"format", 1},
                {"sequence", sequence},
                {"expires", kNow + 1000},
                {"version", "2.0.0"},
                {"minimumVersion", "1.0.0"},
                {"page", "https://example.invalid/release"},
                {"notes", QJsonObject{{"vi", "- Sửa lỗi"}, {"en", "- Fixes"}}},
                {"files", QJsonArray{entry()}},
                {"disabledEndpoints", QJsonArray{}}};
    }

    void publishBytes(const QByteArray& body, const QByteArray& signature, const QByteArray& extraHeader = {}) {
        server.routes.insert("/manifest.json", ok(body, true, extraHeader));
        server.routes.insert("/manifest.json.sig", ok(signature));
        server.routes.insert("/Nola-2.0.0.AppImage", ok(package));
    }

    void publish(const QJsonObject& manifest, const QByteArray& extraHeader = {}) {
        const QByteArray body = QJsonDocument(manifest).toJson();
        publishBytes(body, keys.sign(body), extraHeader);
    }
};

void check(UpdateController& controller) {
    QSignalSpy spy(&controller, &UpdateController::updateCheckChanged);
    controller.checkForUpdates();
    QTRY_VERIFY(spy.count() >= 2);
}

void install(UpdateController& controller) {
    controller.installAvailableUpdate();
    QTRY_VERIFY(!controller.updatingApp());
}

UpdateError checkedError(Fixture& fixture) {
    UpdateController controller({}, fixture.config());
    check(controller);
    return controller.lastError();
}

UpdateError installError(Fixture& fixture) {
    UpdateController controller({}, fixture.config());
    check(controller);
    if (!controller.canInAppUpdate()) return controller.lastError();
    install(controller);
    return controller.lastError();
}

}

class TestUpdate : public QObject {
    Q_OBJECT

private slots:
    void init() {
        for (const char* key : {"settings/updateCheckHours", "settings/autoInstallUpdates", "settings/updateLastCheck", "updates/lastManualCheck",
                                "settings/updateDismissedVersion", "settings/updateDismissedAt",
                                "updates/checkedVersion", "updates/lastRunVersion", "api/disabledEndpoints"}) {
            AppSettings::removeKey(QLatin1String(key));
        }
        qunsetenv("SNAP");
        qunsetenv("FLATPAK_ID");
    }

    void installsAVerifiedUpdate() {
        Fixture fixture;
        fixture.publish(fixture.manifest());
        UpdateController controller({}, fixture.config());
        check(controller);
        QCOMPARE(controller.lastError(), UpdateError::None);
        QVERIFY(controller.updateAvailable());
        QVERIFY(controller.canInAppUpdate());
        QCOMPARE(controller.latestVersion(), QStringLiteral("2.0.0"));
        QCOMPARE(controller.updateNotes(), QStringLiteral("• Sửa lỗi"));
        QCOMPARE(controller.updateUrl(), QStringLiteral("https://example.invalid/release"));
        install(controller);
        QCOMPARE(controller.lastError(), UpdateError::None);
        QVERIFY(controller.updateInstalledRestartRequired());
        QCOMPARE(read(fixture.appPath()), fixture.package);
        QVERIFY(!QFile::exists(fixture.downloaded()));
    }

    void manualCheckDoesNotInstallOrChangeSchedule() {
        Fixture fixture;
        fixture.publish(fixture.manifest());
        AppSettings::setValue(QStringLiteral("settings/updateCheckHours"), 0);
        AppSettings::setValue(QStringLiteral("settings/autoInstallUpdates"), true);
        UpdateController controller({}, fixture.config());
        controller.checkForUpdatesNow();
        QVERIFY(controller.checkingForUpdates());
        controller.checkForUpdatesNow();
        QTRY_VERIFY(!controller.checkingForUpdates());
        QCOMPARE(fixture.server.requests.size(), 2); // one manifest and one signature
        QCOMPARE(controller.latestVersion(), QStringLiteral("2.0.0"));
        QVERIFY(!controller.lastUpdateCheckText().isEmpty());
        QVERIFY(!controller.updatingApp());
        QCOMPARE(read(fixture.appPath()), QByteArray("old-package"));
        QCOMPARE(controller.updateCheckHours(), 0);
        QVERIFY(!AppSettings::value(QStringLiteral("settings/updateLastCheck")).isValid());
        QVERIFY(controller.canInAppUpdate());
    }

    void manualCheckCanRetryBeforeNextScheduledCheck() {
        Fixture fixture;
        AppSettings::setValue(QStringLiteral("updates/checkedVersion"), QStringLiteral("1.0.0"));
        AppSettings::setValue(QStringLiteral("settings/updateLastCheck"), kNow - 60);
        UpdateController controller({}, fixture.config());
        controller.maybeAutoCheckUpdates(false);
        QVERIFY(!controller.checkingForUpdates());
        fixture.publishBytes("{}", QByteArray(64, 'x'));
        controller.checkForUpdatesNow();
        QTRY_VERIFY(!controller.checkingForUpdates());
        QCOMPARE(controller.lastError(), UpdateError::Signature);
        QVERIFY(!controller.updateAvailable());
        auto current = fixture.manifest();
        current["version"] = "1.0.0";
        fixture.publish(current);
        controller.checkForUpdatesNow();
        QTRY_VERIFY(!controller.checkingForUpdates());
        QCOMPARE(controller.lastError(), UpdateError::None);
        QVERIFY(!controller.updateAvailable());
        QVERIFY(controller.updateStatus().contains("1.0.0"));
        QCOMPARE(fixture.server.requests.size(), 4);
    }

    void installsAutomaticallyWhenAsked() {
        Fixture fixture;
        fixture.publish(fixture.manifest());
        AppSettings::setValue(QStringLiteral("settings/autoInstallUpdates"), true);
        UpdateController controller({}, fixture.config());
        controller.checkForUpdates();
        QTRY_VERIFY(controller.updateInstalledRestartRequired());
        QCOMPARE(read(fixture.appPath()), fixture.package);
    }

    void rejectsABadSignature() {
        Fixture fixture;
        const QByteArray body = QJsonDocument(fixture.manifest()).toJson();
        QByteArray changed = body;
        changed.replace("2.0.0\"", "2.0.1\"");
        fixture.publishBytes(changed, fixture.keys.sign(body));
        QCOMPARE(checkedError(fixture), UpdateError::Signature);
        QVERIFY(!QFile::exists(fixture.updates() + QStringLiteral("/manifest.signed")));
    }

    void rejectsAnotherKey() {
        Fixture fixture;
        const QByteArray body = QJsonDocument(fixture.manifest()).toJson();
        fixture.publishBytes(body, Keys().sign(body));
        QCOMPARE(checkedError(fixture), UpdateError::Signature);
    }

    void rejectsAnOlderSequence() {
        Fixture fixture;
        fixture.publish(fixture.manifest(5));
        QCOMPARE(checkedError(fixture), UpdateError::None);
        QCOMPARE(checkedError(fixture), UpdateError::None);

        fixture.publish(fixture.manifest(4));
        QCOMPARE(checkedError(fixture), UpdateError::Rollback);

        QJsonObject other = fixture.manifest(5);
        other["version"] = "3.0.0";
        fixture.publish(other);
        QCOMPARE(checkedError(fixture), UpdateError::Rollback);

        fixture.publish(fixture.manifest(6));
        QCOMPARE(checkedError(fixture), UpdateError::None);
    }

    void rejectsAnExpiredManifest() {
        Fixture fixture;
        fixture.publish(fixture.manifest());
        fixture.clock = kNow + 1000;
        QCOMPARE(checkedError(fixture), UpdateError::Expired);
        fixture.clock = kNow + 999;
        QCOMPARE(checkedError(fixture), UpdateError::None);
    }

    void trustsTheServerDateWhenTheClockIsBehind() {
        Fixture fixture;
        fixture.clock = 1000;
        const QByteArray date = "Date: " + QLocale::c().toString(QDateTime::fromSecsSinceEpoch(kNow + 2000).toUTC(),
                                                                 QStringLiteral("ddd, dd MMM yyyy HH:mm:ss 'GMT'"))
                                               .toLatin1() + "\r\n";
        fixture.publish(fixture.manifest(), date);
        QCOMPARE(checkedError(fixture), UpdateError::Expired);
    }

    void rejectsAnUnknownFormat() {
        Fixture fixture;
        QJsonObject manifest = fixture.manifest();
        manifest["format"] = 2;
        fixture.publish(manifest);
        QCOMPARE(checkedError(fixture), UpdateError::Format);
    }

    void rejectsAnOversizedManifest() {
        Fixture fixture;
        QJsonObject manifest = fixture.manifest();
        manifest["padding"] = QString(int(kUpdateManifestLimit), QLatin1Char('a'));
        fixture.publish(manifest);
        QCOMPARE(checkedError(fixture), UpdateError::TooLarge);
    }

    void rejectsATruncatedDownload() {
        Fixture fixture;
        fixture.publish(fixture.manifest());
        fixture.server.routes.insert("/Nola-2.0.0.AppImage", ok(fixture.package.left(100), false));
        QCOMPARE(installError(fixture), UpdateError::Size);

        Response cut = ok(fixture.package);
        cut.raw.chop(100);
        fixture.server.routes.insert("/Nola-2.0.0.AppImage", cut);
        QCOMPARE(installError(fixture), UpdateError::Network);
        QCOMPARE(read(fixture.appPath()), QByteArray("old-package"));
        QVERIFY(!QFile::exists(fixture.downloaded()));
        QVERIFY(!QFile::exists(fixture.downloaded() + QStringLiteral(".part")));
    }

    void rejectsAWrongSize() {
        Fixture fixture;
        QJsonObject entry = fixture.entry();
        entry["size"] = fixture.package.size() + 1;
        QJsonObject manifest = fixture.manifest();
        manifest["files"] = QJsonArray{entry};
        fixture.publish(manifest);
        QCOMPARE(installError(fixture), UpdateError::Size);
        QCOMPARE(read(fixture.appPath()), QByteArray("old-package"));
    }

    void stopsADownloadThatRunsPastItsSize() {
        Fixture fixture;
        fixture.publish(fixture.manifest());
        Response endless = ok(fixture.package + QByteArray(1000, 'x'), false);
        endless.keepOpen = true;
        fixture.server.routes.insert("/Nola-2.0.0.AppImage", endless);
        QCOMPARE(installError(fixture), UpdateError::Size);
    }

    void rejectsAWrongHash() {
        Fixture fixture;
        fixture.publish(fixture.manifest());
        fixture.server.routes.insert("/Nola-2.0.0.AppImage", ok(QByteArray(fixture.package.size(), 'x')));
        QCOMPARE(installError(fixture), UpdateError::Hash);
        QCOMPARE(read(fixture.appPath()), QByteArray("old-package"));
        QVERIFY(!QFile::exists(fixture.downloaded()));

        QJsonObject manifest = fixture.manifest(6);
        manifest["files"] = QJsonArray{fixture.entry(QStringLiteral("deb"))};
        fixture.publish(manifest);
        fixture.server.routes.insert("/Nola-2.0.0.AppImage", ok(QByteArray(fixture.package.size(), 'x')));
        UpdateConfig config = fixture.config();
        config.packageKind = Platform::PackageKind::Deb;
        UpdateController withoutInstaller({}, config);
        check(withoutInstaller);
        install(withoutInstaller);
        QCOMPARE(withoutInstaller.lastError(), UpdateError::Hash);
        const QString downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        QVERIFY(!QFile::exists(downloads + QStringLiteral("/Nola-2.0.0.AppImage")));
    }

    void rejectsAFileSwappedBeforeInstallation() {
        Fixture fixture;
        fixture.publish(fixture.manifest());
        UpdateController controller({}, fixture.config());
        check(controller);
        bool swapped = false;
        connect(&controller, &UpdateController::updateCheckChanged, this, [&]() {
            if (!swapped && controller.updateStatus().startsWith(QStringLiteral("Đang cài đặt")))
                swapped = write(fixture.downloaded(), QByteArray(fixture.package.size(), 'x'));
        });
        install(controller);
        QVERIFY(swapped);
        QCOMPARE(controller.lastError(), UpdateError::Hash);
        QCOMPARE(read(fixture.appPath()), QByteArray("old-package"));
    }

    void findsTheWindowsSetupByItsUninstaller() {
        QTemporaryDir dir;
        QCOMPARE(Platform::windowsPackageKind(dir.path()), Platform::PackageKind::Unknown);
        QVERIFY(write(dir.filePath(QStringLiteral("uninstall.exe")), "x"));
        QCOMPARE(Platform::windowsPackageKind(dir.path()), Platform::PackageKind::WindowsSetup);
    }

    void startsTheWindowsInstallerOnlyWhenAsked() {
        Fixture fixture;
        QJsonObject manifest = fixture.manifest();
        manifest["files"] = QJsonArray{fixture.entry(QStringLiteral("windows"))};
        fixture.publish(manifest);
        QStringList started;
        UpdateConfig config = fixture.config();
        config.packageKind = Platform::PackageKind::WindowsSetup;
        config.launch = [&](const QString& program, const QStringList& arguments) {
            started = QStringList{program} + arguments;
            return true;
        };
        UpdateController controller({}, config);
        QSignalSpy quit(&controller, &UpdateController::installerStarted);
        check(controller);
        install(controller);
        QVERIFY(controller.updateReadyToInstall());
        controller.installAvailableUpdate();
        controller.checkForUpdates();
        QVERIFY(controller.updateReadyToInstall());
        QVERIFY(started.isEmpty());

        controller.installAndRestart();
        QCOMPARE(started, (QStringList{fixture.downloaded(), QStringLiteral("/UPDATE"),
                                       QStringLiteral("/WAITPID=%1").arg(QCoreApplication::applicationPid())}));
        QCOMPARE(quit.count(), 1);
    }

    void neverStartsAChangedInstaller() {
        Fixture fixture;
        QJsonObject manifest = fixture.manifest();
        manifest["files"] = QJsonArray{fixture.entry(QStringLiteral("windows"))};
        fixture.publish(manifest);
        int starts = 0;
        UpdateConfig config = fixture.config();
        config.packageKind = Platform::PackageKind::WindowsSetup;
        config.launch = [&](const QString&, const QStringList&) { return ++starts > 0; };
        UpdateController controller({}, config);
        check(controller);
        install(controller);
        QVERIFY(write(fixture.downloaded(), QByteArray(fixture.package.size(), 'x')));
        controller.installAndRestart();
        QCOMPARE(starts, 0);
        QCOMPARE(controller.lastError(), UpdateError::Hash);
        QVERIFY(!QFile::exists(fixture.downloaded()));
    }

    void keepsTheDownloadWhenTheInstallerDoesNotStart() {
        Fixture fixture;
        QJsonObject manifest = fixture.manifest();
        manifest["files"] = QJsonArray{fixture.entry(QStringLiteral("windows"))};
        fixture.publish(manifest);
        UpdateConfig config = fixture.config();
        config.packageKind = Platform::PackageKind::WindowsSetup;
        config.launch = [](const QString&, const QStringList&) { return false; };
        UpdateController controller({}, config);
        QSignalSpy quit(&controller, &UpdateController::installerStarted);
        check(controller);
        install(controller);
        controller.installAndRestart();
        QCOMPARE(controller.lastError(), UpdateError::Install);
        QCOMPARE(quit.count(), 0);
        const QString saved = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)
                              + QStringLiteral("/Nola-2.0.0.AppImage");
        QCOMPARE(read(saved), fixture.package);
        QVERIFY(QFile::remove(saved));
    }

#ifdef Q_OS_LINUX
    void rootInstallChecksItsOwnCopy() {
        QTemporaryDir dir;
        const QString source = dir.filePath(QStringLiteral("download.deb"));
        const QString target = dir.filePath(QStringLiteral("installed"));
        QVERIFY(QDir().mkpath(target));
        QVERIFY(write(source, "package"));
        const QStringList args = Platform::verifiedInstallArguments(
            source, hashOf("package"), QStringLiteral("deb"), {QStringLiteral("cp"), QStringLiteral("-t"), target});

        QCOMPARE(QProcess::execute(QStringLiteral("/bin/sh"), args), 0);
        QCOMPARE(read(target + QStringLiteral("/update.deb")), QByteArray("package"));

        QVERIFY(QFile::remove(target + QStringLiteral("/update.deb")));
        QVERIFY(write(source, "swapped"));
        QCOMPARE(QProcess::execute(QStringLiteral("/bin/sh"), args), Platform::kInstallHashMismatch);
        QVERIFY(!QFile::exists(target + QStringLiteral("/update.deb")));
    }
#endif

#ifndef _WIN32
    void reportsWhatThePackageInstallerDid() {
        Fixture fixture;
        QJsonObject manifest = fixture.manifest();
        manifest["files"] = QJsonArray{fixture.entry(QStringLiteral("deb"))};
        fixture.publish(manifest);
        UpdateConfig config = fixture.config();
        config.packageKind = Platform::PackageKind::Deb;
        config.elevator = fixture.dir.filePath(QStringLiteral("elevator"));
        for (const int code : {0, Platform::kInstallHashMismatch}) {
            QVERIFY(write(config.elevator, "#!/bin/sh\nexit " + QByteArray::number(code) + "\n"));
            QVERIFY(QFile::setPermissions(config.elevator, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
            UpdateController controller({}, config);
            check(controller);
            install(controller);
            QCOMPARE(controller.updateInstalledRestartRequired(), code == 0);
            QCOMPARE(controller.lastError(), code == 0 ? UpdateError::None : UpdateError::Hash);
        }
    }
#endif

    void allowsOnlyHttps() {
        QVERIFY(isAllowedUpdateUrl(QUrl("https://example.invalid/a"), false));
        QVERIFY(!isAllowedUpdateUrl(QUrl("http://example.invalid/a"), false));
        QVERIFY(!isAllowedUpdateUrl(QUrl("http://example.invalid/a"), true));
        QVERIFY(!isAllowedUpdateUrl(QUrl("http://127.0.0.1:1/a"), false));
        QVERIFY(isAllowedUpdateUrl(QUrl("http://127.0.0.1:1/a"), true));
        QVERIFY(!isAllowedUpdateUrl(QUrl("https://user@example.invalid/a"), false));
        QVERIFY(!isAllowedUpdateUrl(QUrl("ftp://example.invalid/a"), false));
        QVERIFY(!isAllowedUpdateUrl(QUrl("file:///tmp/a"), true));
        QVERIFY(!isAllowedUpdateUrl(QUrl(), true));

        Fixture fixture;
        fixture.publish(fixture.manifest());
        UpdateConfig config = fixture.config();
        config.allowLoopbackHttp = false;
        UpdateController controller({}, config);
        QVERIFY(!controller.updatesEnabled());
        controller.checkForUpdates();
        QTest::qWait(100);
        QCOMPARE(fixture.server.requests.size(), 0);

        QJsonObject entry = fixture.entry();
        entry["url"] = "http://example.invalid/Nola-2.0.0.AppImage";
        QJsonObject manifest = fixture.manifest();
        manifest["files"] = QJsonArray{entry};
        fixture.publish(manifest);
        QCOMPARE(installError(fixture), UpdateError::Url);

        manifest = fixture.manifest(6);
        manifest["page"] = "http://example.invalid/release";
        fixture.publish(manifest);
        QCOMPARE(checkedError(fixture), UpdateError::Format);
    }

    void followsRedirectsOnlyWithinTheAllowedScheme() {
        Fixture fixture;
        const QByteArray body = QJsonDocument(fixture.manifest()).toJson();
        const QString local = fixture.dir.filePath(QStringLiteral("manifest.json"));
        QVERIFY(write(local, body));
        fixture.publishBytes(body, fixture.keys.sign(body));
        fixture.server.routes.insert("/real", ok(body));
        fixture.server.routes.insert("/manifest.json", redirect("/real"));
        QCOMPARE(checkedError(fixture), UpdateError::None);

        fixture.server.routes.insert("/manifest.json", redirect(QUrl::fromLocalFile(local).toEncoded()));
        QCOMPARE(checkedError(fixture), UpdateError::Url);

        const QString localPackage = fixture.dir.filePath(QStringLiteral("package"));
        QVERIFY(write(localPackage, fixture.package));
        fixture.server.routes.insert("/manifest.json", ok(body));
        fixture.server.routes.insert("/Nola-2.0.0.AppImage",
                                     redirect(QUrl::fromLocalFile(localPackage).toEncoded()));
        QCOMPARE(installError(fixture), UpdateError::Url);
        QCOMPARE(read(fixture.appPath()), QByteArray("old-package"));
    }

    void appliesTheEndpointListWithoutTouchingSignInOrOut() {
        Fixture fixture;
        AppSettings::setValue(QStringLiteral("api/disabledEndpoints"), QStringList{QStringLiteral("/api/local")});
        QJsonObject manifest = fixture.manifest();
        manifest["version"] = "1.0.0";
        manifest["disabledEndpoints"] = QJsonArray{"*", "/api/login/getLoginInfo", "/api/login/*",
                                                   "/api/v2/login/logOut"};
        fixture.publish(manifest);

        EndpointSwitch endpoints;
        UpdateController controller({}, fixture.config());
        controller.bindEndpointSwitch(&endpoints);
        QVERIFY(!endpoints.isDisabled(QStringLiteral("/api/message/sms")));
        check(controller);
        QVERIFY(!controller.updateAvailable());
        QVERIFY(endpoints.isDisabled(QStringLiteral("/api/message/sms")));
        QVERIFY(!endpoints.isDisabled(QStringLiteral("/api/login/getLoginInfo")));
        QVERIFY(!endpoints.isDisabled(QStringLiteral("/api/login/getServerInfo")));
        QVERIFY(!endpoints.isDisabled(QStringLiteral("/api/v2/login/logOut")));

        manifest = fixture.manifest(6);
        manifest["disabledEndpoints"] = QJsonArray{"/api/message/sms"};
        fixture.publish(manifest);
        check(controller);
        QVERIFY(endpoints.isDisabled(QStringLiteral("/api/message/sms")));
        QVERIFY(endpoints.isDisabled(QStringLiteral("/api/local")));
        QVERIFY(!endpoints.isDisabled(QStringLiteral("/api/message/undo")));

        const int requests = fixture.server.requests.size();
        EndpointSwitch afterRestart;
        UpdateController restarted({}, fixture.config());
        restarted.bindEndpointSwitch(&afterRestart);
        QVERIFY(afterRestart.isDisabled(QStringLiteral("/api/message/sms")));
        QVERIFY(afterRestart.isDisabled(QStringLiteral("/api/local")));
        QCOMPARE(fixture.server.requests.size(), requests);

        const QString stored = fixture.updates() + QStringLiteral("/manifest.signed");
        QByteArray tampered = read(stored);
        tampered.replace("/api/message/sms", "/api/message/und");
        QVERIFY(write(stored, tampered));
        EndpointSwitch afterTampering;
        UpdateController distrusting({}, fixture.config());
        distrusting.bindEndpointSwitch(&afterTampering);
        QVERIFY(!afterTampering.isDisabled(QStringLiteral("/api/message/und")));
        QVERIFY(!afterTampering.isDisabled(QStringLiteral("/api/message/sms")));
    }

    void makesNoRequestWhenSwitchedOff() {
        Fixture fixture;
        fixture.publish(fixture.manifest());
        UpdateConfig noKey = fixture.config();
        noKey.publicKey.clear();
        UpdateConfig noAddress = fixture.config();
        noAddress.manifestUrl.clear();
        for (const UpdateConfig& config : {noKey, noAddress}) {
            UpdateController controller({}, config);
            QVERIFY(!controller.updatesEnabled());
            QVERIFY(!controller.inAppUpdateSupported());
            controller.checkForUpdates();
            controller.maybeAutoCheckUpdates(true);
            controller.installAvailableUpdate();
            QCOMPARE(controller.updateStatus(), QStringLiteral("Bản này không tự kiểm tra bản cập nhật."));
        }

        UpdateController controller({}, fixture.config());
        controller.setUpdateCheckHours(0);
        controller.maybeAutoCheckUpdates(true);
        QTest::qWait(100);
        QCOMPARE(fixture.server.requests.size(), 0);

        controller.setUpdateCheckHours(24);
        QTRY_VERIFY(controller.updateAvailable());
    }

    void sendsNothingThatIdentifiesTheUser() {
        Fixture fixture;
        fixture.publish(fixture.manifest(), "Set-Cookie: id=fixture\r\n");
        UpdateController controller({}, fixture.config());
        check(controller);
        check(controller);
        QCOMPARE(fixture.server.requests.size(), 4);
        for (const QByteArray& request : std::as_const(fixture.server.requests)) {
            const QByteArray lower = request.toLower();
            QVERIFY(lower.contains("\r\nuser-agent: mozilla/5.0\r\n"));
            QVERIFY(!lower.contains("cookie"));
            QVERIFY(!request.contains('?'));
        }
    }

    void insistsWhenTheRunningVersionIsTooOld() {
        Fixture fixture;
        QJsonObject manifest = fixture.manifest();
        manifest["minimumVersion"] = "1.5.0";
        fixture.publish(manifest);
        UpdateController controller({}, fixture.config());
        check(controller);
        QVERIFY(controller.updateRequired());
        controller.dismissUpdateBanner();
        QVERIFY(controller.updateBannerVisible());
    }

    void remembersAKnownUpdateAfterRestart() {
        Fixture fixture;
        QJsonObject manifest = fixture.manifest();
        manifest["minimumVersion"] = "1.5.0";
        fixture.publish(manifest);
        AppSettings::setValue(QStringLiteral("settings/updateCheckHours"), 0);
        QCOMPARE(checkedError(fixture), UpdateError::None);
        const int requests = fixture.server.requests.size();
        AppSettings::setValue(QStringLiteral("settings/autoInstallUpdates"), true);

        UpdateController restarted({}, fixture.config());
        QVERIFY(restarted.updateAvailable());
        QVERIFY(restarted.updateRequired());
        QVERIFY(restarted.updateBannerVisible());
        QVERIFY(restarted.canInAppUpdate());
        QCOMPARE(restarted.latestVersion(), QStringLiteral("2.0.0"));
        QTest::qWait(100);
        QCOMPARE(fixture.server.requests.size(), requests);
        install(restarted);
        QVERIFY(restarted.updateInstalledRestartRequired());
        QCOMPARE(read(fixture.appPath()), fixture.package);
    }

    void offersNothingOnceTheUpdateIsRunning() {
        Fixture fixture;
        fixture.publish(fixture.manifest());
        QCOMPARE(checkedError(fixture), UpdateError::None);
        UpdateConfig config = fixture.config();
        config.currentVersion = QStringLiteral("2.0.0");
        UpdateController updated({}, config);
        QVERIFY(!updated.updateAvailable());
        QVERIFY(!updated.updateBannerVisible());
        QVERIFY(!updated.canInAppUpdate());
    }

    void offersNothingFromAnExpiredStoredManifest() {
        Fixture fixture;
        fixture.publish(fixture.manifest());
        QCOMPARE(checkedError(fixture), UpdateError::None);
        const int requests = fixture.server.requests.size();

        UpdateController beforeExpiry({}, fixture.config());
        QVERIFY(beforeExpiry.canInAppUpdate());
        fixture.clock = kNow + 1000;
        beforeExpiry.installAvailableUpdate();
        QVERIFY(!beforeExpiry.updatingApp());
        QCOMPARE(beforeExpiry.lastError(), UpdateError::Expired);
        QVERIFY(!beforeExpiry.updateAvailable());

        UpdateController afterExpiry({}, fixture.config());
        QVERIFY(!afterExpiry.updateAvailable());
        QVERIFY(!afterExpiry.canInAppUpdate());
        QTest::qWait(100);
        QCOMPARE(fixture.server.requests.size(), requests);
    }

    void keepsAKnownUpdateWhenACheckFails() {
        Fixture fixture;
        fixture.publish(fixture.manifest());
        QCOMPARE(checkedError(fixture), UpdateError::None);
        fixture.server.routes.clear();

        UpdateController restarted({}, fixture.config());
        check(restarted);
        QCOMPARE(restarted.lastError(), UpdateError::Network);
        QVERIFY(restarted.updateAvailable());

        fixture.clock = kNow + 1000;
        check(restarted);
        QVERIFY(!restarted.updateAvailable());
    }

    void leavesStorePackagesToTheStore() {
        Fixture fixture;
        fixture.publish(fixture.manifest());
        qputenv("SNAP", "/snap/fixture");
        UpdateController controller({}, fixture.config());
        check(controller);
        QVERIFY(controller.updateAvailable());
        QVERIFY(!controller.canInAppUpdate());
        QVERIFY(!controller.updateBannerVisible());
    }

    void acceptsWhatTheSigningScriptProduces() {
#ifdef _WIN32
        const QString python = QStandardPaths::findExecutable(QStringLiteral("python"));
#else
        const QString python = QStandardPaths::findExecutable(QStringLiteral("python3"));
#endif
        if (python.isEmpty() || QStandardPaths::findExecutable(QStringLiteral("openssl")).isEmpty())
            QSKIP("python3 and openssl are needed");
        QTemporaryDir dir;
        const QString script = QStringLiteral(ZALOS_SOURCE_DIR "/scripts/update_manifest.py");
        const QString key = dir.filePath(QStringLiteral("key.pem"));
        const QString manifest = dir.filePath(QStringLiteral("manifest.json"));
        const QString package = dir.filePath(QStringLiteral("package"));
        QVERIFY(write(package, "package"));

        const auto run = [&](const QStringList& args, QByteArray* output = nullptr) {
            QProcess process;
            process.start(python, QStringList{QStringLiteral("-B"), script} + args);
            if (!process.waitForFinished() || process.exitCode() != 0) return false;
            if (output) *output = process.readAllStandardOutput();
            return true;
        };
        QByteArray publicKey;
        QVERIFY(run({"keygen", "--out", key}, &publicKey));
        QVERIFY(!publicKey.contains("PRIVATE"));
#ifndef _WIN32
        QCOMPARE(QFile::permissions(key) & (QFile::ReadGroup | QFile::ReadOther), QFile::Permissions());
#endif
        QVERIFY(run({"create", "--out", manifest, "--sequence", "1", "--version", "2.0.0", "--minimum-version",
                     "1.0.0", "--page", "https://example.invalid/release", "--notes-vi", "Sửa lỗi", "--file",
                     "deb:x86_64:" + package + ":https://example.invalid/package.deb", "--disable",
                     "/api/message/sms"}));
        QVERIFY(run({"sign", "--key", key, "--manifest", manifest}));
        QVERIFY(!run({"keygen", "--out", QStringLiteral(ZALOS_SOURCE_DIR "/key.pem")}));

        UpdateManifest parsed;
        QCOMPARE(readUpdateManifest(read(manifest), read(manifest + QStringLiteral(".sig")),
                                    QByteArray::fromBase64(publicKey.trimmed()), &parsed),
                 UpdateError::None);
        QCOMPARE(parsed.files.value(0).sha256, hashOf("package"));
        QCOMPARE(parsed.disabledEndpoints, QStringList{QStringLiteral("/api/message/sms")});
        QCOMPARE(parsed.notesVi, QStringLiteral("Sửa lỗi"));
    }

    void findsTheMacAppBundle() {
        QCOMPARE(Platform::macAppBundlePath(QStringLiteral("/Applications/Noza.app/Contents/MacOS/Noza")),
                 QStringLiteral("/Applications/Noza.app"));
        QCOMPARE(Platform::macAppBundlePath(QStringLiteral("/Users/test/Applications/Noza.app/Contents/MacOS/Noza")),
                 QStringLiteral("/Users/test/Applications/Noza.app"));
        QCOMPARE(Platform::macAppBundlePath(QStringLiteral("/usr/local/bin/noza")), QString());
        QCOMPARE(Platform::macAppBundlePath(
                     QStringLiteral("/private/var/folders/xx/AppTranslocation/ABC/d/Noza.app/Contents/MacOS/Noza")),
                 QString());
    }

    void startsTheMacInstallerOnlyWhenAsked() {
        Fixture fixture;
        QJsonObject manifest = fixture.manifest();
        manifest["files"] = QJsonArray{fixture.entry(QStringLiteral("macos"))};
        fixture.publish(manifest);
        QString launchedProgram;
        QStringList launchedArgs;
        UpdateConfig config = fixture.config();
        config.packageKind = Platform::PackageKind::MacAppBundle;
        config.macBundlePath = fixture.dir.filePath(QStringLiteral("Noza.app"));
        config.launch = [&](const QString& program, const QStringList& arguments) {
            launchedProgram = program;
            launchedArgs = arguments;
            return true;
        };
        UpdateController controller({}, config);
        QSignalSpy quit(&controller, &UpdateController::installerStarted);
        check(controller);
        QVERIFY(controller.inAppUpdateSupported());
        QVERIFY(controller.canInAppUpdate());
        install(controller);
        QVERIFY(controller.updateReadyToInstall());
        QVERIFY(launchedProgram.isEmpty());

        controller.installAndRestart();
        QCOMPARE(launchedProgram, QStringLiteral("/bin/sh"));
        QCOMPARE(launchedArgs, Platform::macInstallArguments(fixture.downloaded(), hashOf(fixture.package),
                                                             config.macBundlePath,
                                                             QCoreApplication::applicationPid()));
        QCOMPARE(quit.count(), 1);
    }

    void neverStartsAChangedMacZip() {
        Fixture fixture;
        QJsonObject manifest = fixture.manifest();
        manifest["files"] = QJsonArray{fixture.entry(QStringLiteral("macos"))};
        fixture.publish(manifest);
        int starts = 0;
        UpdateConfig config = fixture.config();
        config.packageKind = Platform::PackageKind::MacAppBundle;
        config.macBundlePath = fixture.dir.filePath(QStringLiteral("Noza.app"));
        config.launch = [&](const QString&, const QStringList&) { return ++starts > 0; };
        UpdateController controller({}, config);
        check(controller);
        install(controller);
        QVERIFY(write(fixture.downloaded(), QByteArray(fixture.package.size(), 'x')));
        controller.installAndRestart();
        QCOMPARE(starts, 0);
        QCOMPARE(controller.lastError(), UpdateError::Hash);
        QVERIFY(!QFile::exists(fixture.downloaded()));
    }

#ifdef Q_OS_MACOS
    void macInstallerReplacesBundleAtomically() {
        QTemporaryDir dir;
        const QString targetApp = dir.filePath(QStringLiteral("Noza.app"));
        QVERIFY(QDir().mkpath(targetApp + QStringLiteral("/Contents/MacOS")));
        QVERIFY(write(targetApp + QStringLiteral("/Contents/Info.plist"), "v1-plist"));
        QVERIFY(write(targetApp + QStringLiteral("/Contents/MacOS/Noza"), "v1-bin"));

        const QString buildRoot = dir.filePath(QStringLiteral("build"));
        const QString srcApp = buildRoot + QStringLiteral("/Noza.app");
        QVERIFY(QDir().mkpath(srcApp + QStringLiteral("/Contents/MacOS")));
        QVERIFY(write(srcApp + QStringLiteral("/Contents/Info.plist"), "v2-plist"));
        QVERIFY(write(srcApp + QStringLiteral("/Contents/MacOS/Noza"), "v2-bin"));

        const QString zipPath = dir.filePath(QStringLiteral("Noza-2.0.0-macos-arm64.zip"));
        QCOMPARE(QProcess::execute(QStringLiteral("/usr/bin/ditto"),
                                   {QStringLiteral("-c"), QStringLiteral("-k"), QStringLiteral("--sequesterRsrc"),
                                    QStringLiteral("--keepParent"), srcApp, zipPath}),
                 0);
        const QString zipSha = hashOf(read(zipPath));

        // Bad hash must abort without modifying targetApp
        const QString badZip = dir.filePath(QStringLiteral("bad.zip"));
        QVERIFY(QFile::copy(zipPath, badZip));
        const QStringList badArgs = Platform::macInstallArguments(
            badZip, QString(64, QLatin1Char('0')), targetApp, 0, false);
        QCOMPARE(QProcess::execute(QStringLiteral("/bin/sh"), badArgs), Platform::kInstallHashMismatch);
        QCOMPARE(read(targetApp + QStringLiteral("/Contents/MacOS/Noza")), QByteArray("v1-bin"));
        QVERIFY(!QFile::exists(badZip));

        // Valid hash must replace targetApp atomically and remove zip
        const QStringList okArgs = Platform::macInstallArguments(zipPath, zipSha, targetApp, 0, false);
        QCOMPARE(QProcess::execute(QStringLiteral("/bin/sh"), okArgs), 0);
        QCOMPARE(read(targetApp + QStringLiteral("/Contents/Info.plist")), QByteArray("v2-plist"));
        QCOMPARE(read(targetApp + QStringLiteral("/Contents/MacOS/Noza")), QByteArray("v2-bin"));
        QVERIFY(!QFile::exists(zipPath));
    }
#endif
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", home.filePath(QStringLiteral("config")).toUtf8());
    qputenv("XDG_DATA_HOME", home.filePath(QStringLiteral("data")).toUtf8());
    qputenv("XDG_CACHE_HOME", home.filePath(QStringLiteral("cache")).toUtf8());
    QCoreApplication app(argc, argv);
    if (sodium_init() < 0) return 1;
    TestUpdate test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_update.moc"
