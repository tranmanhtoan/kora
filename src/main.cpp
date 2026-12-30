#include <functional>
#include <csignal>
#if defined(__linux__) || defined(__APPLE__)
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#include <optional>
#include <QAbstractEventDispatcher>
#include <QGuiApplication>
#include <QNetworkProxyFactory>
#include <QSettings>
#include <QImageReader>
#include <QQmlApplicationEngine>
#include <QtQml/QQmlExtensionPlugin>
#include <QQmlContext>
#include <QIcon>
#include <QProcessEnvironment>
#include <QCommandLineParser>
#include <QElapsedTimer>
#include <QTimer>
#include <QEvent>
#include <QSocketNotifier>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QLibraryInfo>
#include <QPixmapCache>
#include <QQuickWindow>
#include <QImage>
#include <QProcess>
#include <QStandardPaths>
#include <QSet>
#include <iostream>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include "app_identity.h"
#include "core/helper_main.h"

#include "core/network/zalo_client.h"
#include "core/network/update_controller.h"
#include "core/call/call_bridge.h"
#include "core/platform/storage_manager.h"
#include "core/fs/file_utils.h"
#include "core/platform/theme_manager.h"
#include "core/platform/system_tray.h"
#include "core/platform/screen_recorder.h"
#include "core/crypto/db_cross.h"
#include "core/platform/avatar_image_provider.h"
#include "core/network/guarded_network_access_manager.h"
#include "core/platform/icon_image_provider.h"
#include "core/platform/qr_image_provider.h"
#include "core/platform/render_profile.h"
#include "core/platform/vulkan_probe.h"
#include "core/platform/window_frame.h"
#include "core/platform/window_geometry_manager.h"
#include "core/platform/wheel_boost.h"
#include "core/platform/wheel_scroll.h"
#include "core/platform/swipe_back.h"
#include "core/platform/wheel_zoom.h"
#include "core/platform/middle_autoscroll.h"
#include "core/platform/input_activity.h"
#include "core/ocr/ocr_reader.h"
#include "core/pdf/pdf_document.h"
#include "core/platform/account_desktop.h"
#include "core/platform/account_profiles.h"
#include "core/platform/app_lock.h"
#include "core/platform/policy.h"
#include "core/platform/app_settings.h"
#include "core/platform/notification_icon.h"
#include "core/platform/text_utils.h"
#include "core/platform/dependency_report.h"
#include "core/platform/memory_tuning.h"
#include "core/platform/single_instance.h"
#include "core/network/deep_link.h"
#include "core/network/protocol_health_check.h"
#include "core/network/hidden_chats.h"
#include "core/offline/data_transfer.h"
#include "core/offline/media_archive.h"
#include "core/backup/backup_engine.h"
#include "core/search/semantic_search.h"
#include "core/mcp/mcp_server.h"
#include "core/mcp/mcp_stdio_bridge.h"
#include "core/platforms/platform_manager.h"

Q_IMPORT_QML_PLUGIN(ZalosPlugin)

#ifdef __linux__
#include <dirent.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <unistd.h>
#include <cstring>
#endif
#ifndef Q_OS_WIN
#include <sys/stat.h>
#endif

#ifndef QT_NO_SESSIONMANAGER
#include <QSessionManager>
#endif
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

void scanRunningInputMethods(bool& fcitxRunning, bool& ibusRunning) {
#ifdef __linux__
    DIR* dir = ::opendir("/proc");
    if (!dir) return;
    char path[64];
    char buf[64];
    while (const struct dirent* ent = ::readdir(dir)) {
        const char* name = ent->d_name;
        if (name[0] < '0' || name[0] > '9') continue;
        bool numeric = true;
        size_t len = 0;
        for (; name[len] != '\0'; ++len) {
            if (name[len] < '0' || name[len] > '9') {
                numeric = false;
                break;
            }
        }
        if (!numeric || len == 0 || len + 12 >= sizeof(path)) continue;
        std::memcpy(path, "/proc/", 6);
        std::memcpy(path + 6, name, len);
        std::memcpy(path + 6 + len, "/comm", 6);
        const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
        if (fd < 0) continue;
        const ssize_t n = ::read(fd, buf, sizeof(buf) - 1);
        ::close(fd);
        if (n <= 0) continue;
        ssize_t end = n;
        while (end > 0 && (buf[end - 1] == '\n' || buf[end - 1] == '\r' || buf[end - 1] == ' ' || buf[end - 1] == '\t')) {
            --end;
        }
        const std::string_view comm(buf, static_cast<size_t>(end));
        if (comm == "fcitx5" || comm == "fcitx") fcitxRunning = true;
        else if (comm == "ibus-daemon") ibusRunning = true;
        if (fcitxRunning && ibusRunning) break;
    }
    ::closedir(dir);
#else
    Q_UNUSED(fcitxRunning);
    Q_UNUSED(ibusRunning);
#endif
}

bool hasInputContextPlugin(const QString& key) {
    QStringList dirs;
    dirs << QLibraryInfo::path(QLibraryInfo::PluginsPath);
    const QString extra = qEnvironmentVariable("QT_PLUGIN_PATH");
    if (!extra.isEmpty()) {
        dirs << extra.split(QDir::listSeparator(), Qt::SkipEmptyParts);
    }
    for (const QString& dir : dirs) {
        const QDir icDir(dir + "/platforminputcontexts");
        if (!icDir.entryList({"*" + key + "*platforminputcontext*"}, QDir::Files).isEmpty()) {
            return true;
        }
    }
    return false;
}

const QByteArray& sessionBusOwnedNames() {
    static const QByteArray names = [] {
        QProcess proc;
        proc.setProcessEnvironment(Zalos::Core::Fs::FileUtils::launchEnvironment(QProcessEnvironment::systemEnvironment()));
        proc.start("dbus-send", {"--session", "--print-reply", "--dest=org.freedesktop.DBus", "/org/freedesktop/DBus",
                                 "org.freedesktop.DBus.ListNames"});
        if (!proc.waitForFinished(300) || proc.exitCode() != 0) return QByteArray{};
        return proc.readAllStandardOutput();
    }();
    return names;
}

bool sessionBusHasName(const QString& name) {
    const QByteArray& reply = sessionBusOwnedNames();
    if (reply.isEmpty()) return false;
    return reply.contains('"' + name.toUtf8() + '"');
}

void configureInputMethod() {
    const QString forced = qEnvironmentVariable("ZALOS_IM_MODULE");
    if (!forced.isEmpty()) {
        if (forced == "native" || forced == "none") {
            qunsetenv("QT_IM_MODULE");
        } else {
            qputenv("QT_IM_MODULE", forced.toUtf8());
        }
        return;
    }

    const QString current = qEnvironmentVariable("QT_IM_MODULE").toLower();
    if (!current.isEmpty() && current != "ibus" && current != "fcitx" && current != "fcitx5" && current != "wayland") return;
    const bool hasFcitxPlugin = hasInputContextPlugin("fcitx");
    const bool hasIbusPlugin = hasInputContextPlugin("ibus");
    bool procFcitx = false;
    bool procIbus = false;
    scanRunningInputMethods(procFcitx, procIbus);
    std::optional<bool> fcitxKnown;
    std::optional<bool> ibusKnown;
    const auto fcitxRunning = [&]() {
        if (!fcitxKnown)
            fcitxKnown = procFcitx || sessionBusHasName("org.fcitx.Fcitx5") || sessionBusHasName("org.freedesktop.portal.Fcitx");
        return *fcitxKnown;
    };
    const auto ibusRunning = [&]() {
        if (!ibusKnown)
            ibusKnown = procIbus || sessionBusHasName("org.freedesktop.IBus") || sessionBusHasName("org.freedesktop.portal.IBus");
        return *ibusKnown;
    };

    if ((current == "ibus" && hasIbusPlugin && ibusRunning())
        || ((current == "fcitx" || current == "fcitx5") && hasFcitxPlugin && fcitxRunning())) {
        return;
    }

    QString chosen;
    if (hasFcitxPlugin && fcitxRunning()) {
        chosen = "fcitx";
    } else if (hasIbusPlugin && (ibusRunning() || fcitxRunning())) {
        chosen = "ibus";
    }

    if (chosen.isEmpty()) {
        if (!current.isEmpty() && current != "wayland") qunsetenv("QT_IM_MODULE");
        return;
    }

    qputenv("QT_IM_MODULE", chosen.toUtf8());
    qputenv("XMODIFIERS", QByteArray("@im=") + (fcitxRunning() ? "fcitx" : "ibus"));
    if (chosen == "ibus" && fcitxRunning() && (!ibusRunning() || sessionBusHasName("org.freedesktop.portal.IBus"))) {
        qputenv("IBUS_USE_PORTAL", "1");
    }
    if (QFile::exists("/.flatpak-info") || QFile::exists("/run/.containerenv") || QFile::exists("/.dockerenv")) {
        qputenv("IBUS_USE_PORTAL", "1");
    }
}

void ensureSymlink(const QString& target, const QString& linkPath) {
    const QFileInfo info(linkPath);
    if (info.isSymLink()) {
        if (QFileInfo::exists(info.symLinkTarget())) return;
        QFile::remove(linkPath);
    } else if (info.exists()) {
        return;
    }
    QFile::link(target, linkPath);
}

void setupMinimalPluginPath() {
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    return;
#endif
    if (qEnvironmentVariableIsSet("ZALOS_BUNDLED_QT")) {
        const QString bundledPlugins = qEnvironmentVariable("QT_PLUGIN_PATH");
        if (!bundledPlugins.isEmpty()) {
            QCoreApplication::setLibraryPaths(bundledPlugins.split(QDir::listSeparator(), Qt::SkipEmptyParts));
        }
        return;
    }

    QStringList srcDirs;
    const QString systemPlugins = QLibraryInfo::path(QLibraryInfo::PluginsPath);
    if (!systemPlugins.isEmpty() && QFileInfo::exists(systemPlugins)) {
        srcDirs << systemPlugins;
    }
    const QString extraPlugins = qEnvironmentVariable("QT_PLUGIN_PATH");
    if (!extraPlugins.isEmpty()) {
        for (const QString& dir : extraPlugins.split(QDir::listSeparator(), Qt::SkipEmptyParts)) {
            if (QFileInfo::exists(dir) && !srcDirs.contains(dir)) srcDirs << dir;
        }
    }
    if (srcDirs.isEmpty()) return;

    QString runtimeBase = qEnvironmentVariable("XDG_RUNTIME_DIR");
    bool usingTempFallback = false;
    if (runtimeBase.isEmpty() || !QFileInfo::exists(runtimeBase)) {
        runtimeBase = QDir::tempPath();
        usingTempFallback = true;
    }
#ifdef __linux__
    const quint64 selfUid = quint64(::getuid());
    const QString uidStr = QString::number(selfUid);
#else
    const QString uidStr = QStringLiteral("0");
#endif
    const QString runtimeDir = runtimeBase + QStringLiteral("/" ZALOS_APP_SLUG "-qt-plugins-%1-%2")
                                                 .arg(uidStr, QString::fromLatin1(qVersion()));
    QDir root(runtimeDir);
    if (!root.exists() && !root.mkpath(QStringLiteral("."))) return;
    if (usingTempFallback) {
#ifdef __linux__
        const QFileInfo rtInfo(runtimeDir);
        if (!rtInfo.isDir() || rtInfo.isSymLink() || quint64(rtInfo.ownerId()) != selfUid) return;
#endif
        QFile::setPermissions(runtimeDir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }

    const QSet<QString> allowedImagePlugins{
        QStringLiteral("libqjpeg.so"),
        QStringLiteral("libqgif.so"),
        QStringLiteral("libqwebp.so"),
        QStringLiteral("libqsvg.so"),
        QStringLiteral("libqico.so"),
        QStringLiteral("kimg_jxl.so"),
        QStringLiteral("libqjxl.so")
    };

    auto syncFilteredDir = [&](const QString& subName, const QSet<QString>& allowed) {
        QDir subDir(runtimeDir + QLatin1Char('/') + subName);
        if (!subDir.exists() && !subDir.mkpath(QStringLiteral("."))) return;
        for (const QFileInfo& entry : subDir.entryInfoList(QDir::Files | QDir::System | QDir::NoDotAndDotDot)) {
            if (!allowed.contains(entry.fileName()) || (entry.isSymLink() && !QFileInfo::exists(entry.symLinkTarget()))) {
                QFile::remove(entry.absoluteFilePath());
            }
        }
        for (const QString& base : srcDirs) {
            const QDir srcSub(base + QLatin1Char('/') + subName);
            if (!srcSub.exists()) continue;
            for (const QFileInfo& f : srcSub.entryInfoList(QDir::Files | QDir::NoDotAndDotDot)) {
                if (allowed.contains(f.fileName())) {
                    ensureSymlink(f.absoluteFilePath(), subDir.filePath(f.fileName()));
                }
            }
        }
    };

    syncFilteredDir(QStringLiteral("imageformats"), allowedImagePlugins);

    for (const QFileInfo& entry : root.entryInfoList(QDir::Dirs | QDir::System | QDir::NoDotAndDotDot)) {
        if (entry.isSymLink() && !QFileInfo::exists(entry.symLinkTarget())) {
            QFile::remove(entry.absoluteFilePath());
        }
    }

    for (const QString& base : srcDirs) {
        const QDir src(base);
        for (const QFileInfo& sub : src.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString name = sub.fileName();
            if (name == QLatin1String("styles") || name == QLatin1String("imageformats")
                || name == QLatin1String("platformthemes")) {
                continue;
            }
            ensureSymlink(sub.absoluteFilePath(), root.filePath(name));
        }
    }

    qputenv("QT_PLUGIN_PATH", runtimeDir.toUtf8());
    QCoreApplication::setLibraryPaths({runtimeDir});
}

void markColdAnonymousMappings() {
#ifdef __linux__
    constexpr int kMadvCold = 20;
    std::ifstream maps("/proc/self/maps");
    std::string line;
    while (std::getline(maps, line)) {
        const size_t sp1 = line.find(' ');
        if (sp1 == std::string::npos) continue;
        const size_t sp2 = line.find(' ', sp1 + 1);
        if (sp2 == std::string::npos) continue;
        if (sp2 - sp1 - 1 != 4 || line.compare(sp1 + 1, 4, "rw-p") != 0) continue;

        const size_t dash = line.find('-');
        if (dash == std::string::npos || dash >= sp1) continue;

        size_t pos = sp2 + 1;
        for (int field = 0; field < 3 && pos != std::string::npos; ++field) {
            while (pos < line.size() && line[pos] == ' ') ++pos;
            if (field == 2) break;
            pos = line.find(' ', pos);
        }
        if (pos == std::string::npos) continue;
        if (line[pos] != '0' || (pos + 1 < line.size() && line[pos + 1] != ' ')) continue;
        pos = line.find_first_not_of(' ', pos + 1);
        const std::string path = (pos != std::string::npos) ? line.substr(pos) : std::string();
        if (!path.empty() && path != "[heap]") continue;

        unsigned long start = 0;
        unsigned long end = 0;
        try {
            start = std::stoul(line.substr(0, dash), nullptr, 16);
            end = std::stoul(line.substr(dash + 1, sp1 - dash - 1), nullptr, 16);
        } catch (...) {
            continue;
        }
        if (end > start && end - start >= 65536UL) {
            ::madvise(reinterpret_cast<void*>(start), size_t(end - start), kMadvCold);
        }
    }
#endif
}

}

void configureBundledQtEnv() {
    const QString exeDir = QFileInfo(QStringLiteral("/proc/self/exe")).canonicalPath();
    if (exeDir.isEmpty()) return;
    const QStringList candidates{
        QDir::cleanPath(exeDir + QStringLiteral("/../lib/" ZALOS_APP_SLUG "/qt6")),
        QDir::cleanPath(exeDir + QStringLiteral("/../lib64/" ZALOS_APP_SLUG "/qt6")),
        QDir::cleanPath(exeDir + QStringLiteral("/../lib/qt6-fallback")),
    };
    for (const QString& cand : candidates) {
        if (!QFileInfo::exists(cand + QStringLiteral("/plugins/platforms"))) continue;
        qputenv("ZALOS_BUNDLED_QT", "1");
        qputenv("QT_PLUGIN_PATH", (cand + QStringLiteral("/plugins")).toUtf8());
        const QString qmlDir = cand + QStringLiteral("/qml");
        qputenv("QML_IMPORT_PATH", qmlDir.toUtf8());
        qputenv("QML2_IMPORT_PATH", qmlDir.toUtf8());
        QCoreApplication::setLibraryPaths({cand + QStringLiteral("/plugins")});
        return;
    }
}

namespace {

constexpr int kStartOthersDelayMs = 4000;
constexpr int kLeaveQuitDelayMs = 1500;
constexpr int kCloseOthersMs = 30000;
constexpr int kAvatarRetryMs = 8000;

struct AccountLook {
    QString drawn;
    QString shown;
    QImage picture;
};

void keepPrecompiledQml() {
#ifdef ZALOS_QML_SOURCES_DISCARDED
    qunsetenv("QML_DISABLE_DISK_CACHE");
    if (!qEnvironmentVariableIsSet("QML_DISK_CACHE")) return;
    QByteArray options = qgetenv("QML_DISK_CACHE");
    if (options.split(',').contains(QByteArrayLiteral("aot"))) return;
    if (!options.isEmpty()) options.append(',');
    qputenv("QML_DISK_CACHE", options.append("aot"));
#endif
}

void wireTrayController(Zalos::Core::Platform::SystemTrayController* trayController,
                        Zalos::Core::Network::ZaloClient* zaloClient,
                        Zalos::Core::Platform::ThemeManager* themeManager) {
    QObject::connect(trayController, &Zalos::Core::Platform::SystemTrayController::antiPeekingToggled,
                     zaloClient, &Zalos::Core::Network::ZaloClient::setAntiPeeking);
    QObject::connect(trayController, &Zalos::Core::Platform::SystemTrayController::hideStrangersToggled,
                     zaloClient, &Zalos::Core::Network::ZaloClient::setHideStrangers);
    QObject::connect(trayController, &Zalos::Core::Platform::SystemTrayController::notificationsToggled,
                     zaloClient, &Zalos::Core::Network::ZaloClient::setNotifyNewMessage);
    QObject::connect(zaloClient, &Zalos::Core::Network::ZaloClient::settingsChanged, trayController,
                     [zaloClient, trayController]() {
        trayController->setAntiPeeking(zaloClient->antiPeeking());
        trayController->setHideStrangers(zaloClient->hideStrangers());
        trayController->setNotificationsEnabled(zaloClient->notifyNewMessage());
    });
    trayController->setAntiPeeking(zaloClient->antiPeeking());
    trayController->setHideStrangers(zaloClient->hideStrangers());
    trayController->setNotificationsEnabled(zaloClient->notifyNewMessage());
    const auto applyTrayIconAppearance = [zaloClient, themeManager, trayController]() {
        trayController->setIconAppearance(zaloClient->trayMonochrome(), themeManager->isDarkMode());
    };
    QObject::connect(zaloClient, &Zalos::Core::Network::ZaloClient::settingsChanged, trayController, applyTrayIconAppearance);
    QObject::connect(themeManager, &Zalos::Core::Platform::ThemeManager::darkModeChanged, trayController, applyTrayIconAppearance);
    applyTrayIconAppearance();
    QObject::connect(zaloClient, &Zalos::Core::Network::ZaloClient::appLanguageChanged, trayController,
                     [zaloClient, trayController]() { trayController->setLanguage(zaloClient->appLanguage()); });
    trayController->setLanguage(zaloClient->appLanguage());

    QObject::connect(zaloClient->conversationModel(), &Zalos::Core::Models::ConversationModel::unreadCountChanged,
                     trayController, &Zalos::Core::Platform::SystemTrayController::setUnreadCount);
    trayController->setUnreadCount(zaloClient->conversationModel()->totalUnreadCount(),
                                   zaloClient->conversationModel()->hasAnyUnreadMention(),
                                   zaloClient->conversationModel()->allUnreadMuted());
    QObject::connect(trayController, &Zalos::Core::Platform::SystemTrayController::markAllReadRequested,
                     zaloClient, [zaloClient]() {
        if (!zaloClient->isLoggedIn()) return;
        if (zaloClient->appLock() && zaloClient->appLock()->locked()) return;
        zaloClient->markAllConversationsRead();
    });
    if (zaloClient->appLock()) {
        QObject::connect(zaloClient->appLock(), &Zalos::Core::Platform::AppLock::lockedChanged, trayController,
                         [zaloClient, trayController]() { trayController->setLocked(zaloClient->appLock()->locked()); });
        trayController->setLocked(zaloClient->appLock()->locked());
    }
    auto syncTrayOffline = [zaloClient, trayController]() {
        trayController->setOffline(zaloClient->isLoggedIn() && !zaloClient->isConnected());
    };
    QObject::connect(zaloClient, &Zalos::Core::Network::ZaloClient::connectionStateChanged, trayController, syncTrayOffline);
    QObject::connect(zaloClient, &Zalos::Core::Network::ZaloClient::loginStateChanged, trayController, syncTrayOffline);
    syncTrayOffline();
}

void wireRootObject(QObject* obj, Zalos::Core::Platform::SystemTrayController* trayController,
                    Zalos::Core::Network::ZaloClient* zaloClient, Zalos::Core::Platform::SingleInstance& singleInstance,
                    Zalos::Core::Platform::AccountProfiles* accounts) {
    QObject::connect(trayController, &Zalos::Core::Platform::SystemTrayController::toggleWindowRequested,
                     obj, [obj]() {
        QMetaObject::invokeMethod(obj, "toggleVisibility");
    });
    QObject::connect(trayController, &Zalos::Core::Platform::SystemTrayController::openSettingsRequested,
                     obj, [obj, zaloClient]() {
        QMetaObject::invokeMethod(obj, "showAndActivate");
        zaloClient->openSettings(QStringLiteral("general"));
    });
    const auto quit = [obj, zaloClient, trayController]() {
        obj->setProperty("forceQuit", true);
        if (zaloClient->calls()) {
            zaloClient->calls()->hangup();
            zaloClient->calls()->shutdown();
        }
        trayController->shutdown();
        QGuiApplication::quit();
    };
    QObject::connect(trayController, &Zalos::Core::Platform::SystemTrayController::quitRequested, obj, [accounts, quit]() {
        accounts->setOpen(false);
        quit();
    });
    QObject::connect(trayController, &Zalos::Core::Platform::SystemTrayController::quitAllRequested, obj, [accounts, quit]() {
        accounts->quitOthers();
        quit();
    });
    QObject::connect(zaloClient->updates(), &Zalos::Core::Network::UpdateController::installerStarted, obj, [accounts]() {
        accounts->closeOthers(kCloseOthersMs);
    });
    QObject::connect(accounts, &Zalos::Core::Platform::AccountProfiles::othersClosed, obj, quit);
    QObject::connect(qGuiApp, &QGuiApplication::lastWindowClosed, obj, [obj, accounts]() {
        if (!obj->property("forceQuit").toBool()) accounts->setOpen(false);
    });
    QObject::connect(&singleInstance, &Zalos::Core::Platform::SingleInstance::quitRequested, obj, quit);
    QObject::connect(&singleInstance, &Zalos::Core::Platform::SingleInstance::leaveRequested, obj, [obj, zaloClient, quit]() {
        zaloClient->logout(true);
        QTimer::singleShot(kLeaveQuitDelayMs, obj, quit);
    });
    auto activate = [obj](const QString& token) {
        if (!token.isEmpty()) qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
        QMetaObject::invokeMethod(obj, "showAndActivate");
    };
    QObject::connect(&singleInstance, &Zalos::Core::Platform::SingleInstance::activationRequested, obj, activate);
    QObject::connect(&singleInstance, &Zalos::Core::Platform::SingleInstance::openRequested, zaloClient,
                     [zaloClient](const QString& url) { zaloClient->openDeepLink(url); });
    QObject::connect(zaloClient, &Zalos::Core::Network::ZaloClient::windowActivationRequested, obj, activate);
}

QStringList restartArguments() {
    QStringList args;
    const QStringList given = QCoreApplication::arguments().mid(1);
    for (qsizetype i = 0; i < given.size(); ++i) {
        const QString& a = given.at(i);
        if (a == QLatin1String("--profile")) {
            ++i;
            continue;
        }
        if (a.startsWith(QLatin1String("--profile="))) continue;
        if (a == QLatin1String("--hidden") || a == QLatin1String("--autostart")) continue;
        if (Zalos::Core::Network::DeepLink::isLaunchUrl(a)) continue;
        args << a;
    }
    return args + Zalos::Core::Platform::AccountProfiles::argumentsFor(Zalos::Core::profileId());
}

bool startProgram(const QStringList& arguments, const QProcessEnvironment& environment) {
    const QString trustedAppImage = Zalos::Core::Fs::FileUtils::trustedAppImagePath();
    QProcess process;
    process.setProgram(trustedAppImage.isEmpty() ? QCoreApplication::applicationFilePath() : trustedAppImage);
    process.setArguments(arguments);
    process.setProcessEnvironment(environment);
    return process.startDetached();
}

int runAccountPicker(QGuiApplication& app, const QProcessEnvironment& environment) {
    using Zalos::Core::Platform::AccountProfiles;
    using Zalos::Core::Platform::SingleInstance;
    SingleInstance singleInstance(AccountProfiles::sharedDirectory() + QStringLiteral("/picker"));
    if (!singleInstance.start()) return EXIT_SUCCESS;
    Zalos::Core::Platform::ThemeManager::registerEmojiFallbackFont();
    Zalos::Core::Platform::ThemeManager themeManager;
    AccountProfiles accounts(AccountProfiles::sharedDirectory(), QStringLiteral("picker"));
    accounts.setLauncher([environment](const QStringList& arguments) { return startProgram(arguments, environment); });

    QQmlApplicationEngine engine;
    engine.addImageProvider("icon", new Zalos::Core::Platform::IconImageProvider);
    engine.addImportPath("qrc:/");
    engine.addImportPath("qrc:/qt/qml");
    engine.setInitialProperties({{QStringLiteral("language"),
                                  Zalos::Core::Platform::AppSettings::readString("settings/language", "en")}});
    engine.loadFromModule("Zalos", "AccountPicker");
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
    if (!window) return EXIT_FAILURE;
#ifdef Q_OS_WIN
    Zalos::Core::Platform::WindowGeometryManager::attach(window);
#endif
    QObject::connect(&singleInstance, &SingleInstance::activationRequested, window, [window](const QString& token) {
        if (!token.isEmpty()) qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
        window->showNormal();
        window->raise();
        window->requestActivate();
    });
    return app.exec();
}

void drawAccountPicture(Zalos::Core::Platform::AccountProfiles* accounts, const std::shared_ptr<AccountLook>& look,
                        const Zalos::Core::Platform::TextUtils* textUtils, const QString& avatar, const QString& key,
                        bool mayRetry, const std::function<void()>& show) {
    Zalos::Core::Platform::NotificationIcon::resolveAsync(avatar, accounts, [=](const QString& path) {
        if (look->drawn != key) return;
        if (path.isEmpty() && !avatar.isEmpty() && mayRetry) {
            QTimer::singleShot(kAvatarRetryMs, accounts, [=]() {
                drawAccountPicture(accounts, look, textUtils, avatar, key, false, show);
            });
            return;
        }
        look->picture = Zalos::Core::Platform::AccountDesktop::drawPicture(
            QImage(path), textUtils->avatarInitials(accounts->ownName()), QColor(accounts->color()));
        accounts->setPicture(look->picture);
        show();
    });
}

void wireAccounts(Zalos::Core::Platform::AccountProfiles* accounts, Zalos::Core::Network::ZaloClient* zaloClient,
                  Zalos::Core::Platform::SystemTrayController* trayController,
                  const Zalos::Core::Platform::TextUtils* textUtils, const QProcessEnvironment& environment) {
    using Zalos::Core::Network::ZaloClient;
    using Zalos::Core::Platform::AccountProfiles;
    accounts->setLauncher([environment](const QStringList& arguments) { return startProgram(arguments, environment); });
    const auto follow = [accounts, zaloClient, signedIn = std::make_shared<bool>(false)]() {
        if (zaloClient->isLoggedIn()) {
            *signedIn = true;
            accounts->signedIn(zaloClient->myUid(), zaloClient->currentUserName(), zaloClient->currentUserAvatar());
            if (QGuiApplication::focusWindow()) accounts->used();
        } else if (*signedIn && !zaloClient->isLoggingIn()) {
            *signedIn = false;
            accounts->signedOut();
        }
    };
    QObject::connect(zaloClient, &ZaloClient::loginStateChanged, accounts, follow);
    QObject::connect(zaloClient, &ZaloClient::userProfileChanged, accounts, follow);
    QObject::connect(zaloClient->conversationModel(), &Zalos::Core::Models::ConversationModel::unreadCountChanged, accounts,
                     [accounts](int count) { accounts->setUnread(count); });
    QObject::connect(qGuiApp, &QGuiApplication::focusWindowChanged, accounts, [accounts](QWindow* window) {
        if (window) accounts->used();
    });

    const auto look = std::make_shared<AccountLook>();
    look->picture = QImage(accounts->picturePath());
    const auto show = [accounts, trayController, look]() {
        const QString title = accounts->title();
        const QString shown = title.isEmpty() ? QString() : title + QString::number(look->picture.cacheKey());
        if (shown == look->shown) return;
        look->shown = shown;
        const QImage picture = title.isEmpty() ? QImage() : look->picture;
        trayController->setAccount(title, picture);
        QGuiApplication::setWindowIcon(Zalos::Core::Platform::AccountDesktop::windowIcon(picture));
        if (title.isEmpty()) return;
        for (QWindow* window : QGuiApplication::topLevelWindows()) {
            Zalos::Core::Platform::AccountDesktop::separateOnTaskbar(
                window, accounts->ownId(), AccountProfiles::argumentsFor(accounts->ownId()), title, accounts->iconPath());
        }
    };
    const auto refresh = [accounts, zaloClient, textUtils, look, show]() {
        if (!zaloClient->isLoggedIn()) {
            look->drawn.clear();
        } else {
            const QString avatar = zaloClient->currentUserAvatar();
            const QString key = QStringList{zaloClient->myUid(), avatar, accounts->ownName(), accounts->color()}
                                    .join(QLatin1Char('\n'));
            if (key != look->drawn) {
                look->drawn = key;
                drawAccountPicture(accounts, look, textUtils, avatar, key, true, show);
            }
        }
        show();
    };
    QObject::connect(accounts, &AccountProfiles::changed, trayController, refresh);
    QObject::connect(zaloClient, &ZaloClient::loginStateChanged, accounts, refresh);
    QObject::connect(zaloClient, &ZaloClient::userProfileChanged, accounts, refresh);
    QObject::connect(accounts, &AccountProfiles::alreadySignedIn, zaloClient, [zaloClient](const QString& name) {
        zaloClient->showNotice((zaloClient->appLanguage() == QLatin1String("en")
                                    ? QStringLiteral("%1 is already open in another Noza window. Sign out of one of them.")
                                    : QStringLiteral("%1 đang mở ở một cửa sổ Noza khác. Hãy đăng xuất ở một trong hai cửa sổ."))
                                   .arg(name));
    });
    follow();
    refresh();
}

void restartApplication(QQmlApplicationEngine& engine, Zalos::Core::Platform::SingleInstance& singleInstance,
                        const QProcessEnvironment& launchEnvironment, Zalos::Core::Network::ZaloClient* zaloClient,
                        Zalos::Core::Platform::SystemTrayController* trayController) {
    for (QObject* obj : engine.rootObjects()) {
        if (obj) obj->setProperty("forceQuit", true);
    }
    if (zaloClient->calls()) {
        zaloClient->calls()->hangup();
        zaloClient->calls()->shutdown();
    }
    trayController->shutdown();
    singleInstance.release();
    startProgram(restartArguments(), launchEnvironment);
    QCoreApplication::exit(0);
}

class AppQuitFilter final : public QObject {
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched == QCoreApplication::instance() && event->type() == QEvent::Quit) {
            for (QWindow* window : QGuiApplication::topLevelWindows()) {
                window->setProperty("forceQuit", true);
            }
        }
        return false;
    }
};

#if defined(__linux__) || defined(Q_OS_MACOS)
int g_quitSignalFds[2] = {-1, -1};

void onQuitSignal(int) {
    const char byte = 1;
    [[maybe_unused]] const ssize_t written = ::write(g_quitSignalFds[0], &byte, 1);
}

#endif
#ifdef Q_OS_WIN
std::function<void()> g_consoleQuit;

BOOL WINAPI onConsoleEvent(DWORD) {
    g_consoleQuit();
    Sleep(3000);
    return TRUE;
}
#endif
void installGracefulQuitOnTerm(QCoreApplication& app, const std::function<void()>& quitApp) {
#if defined(__linux__) || defined(Q_OS_MACOS)
#ifdef SOCK_CLOEXEC
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, g_quitSignalFds) != 0) return;
#else
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, g_quitSignalFds) != 0) return;
    ::fcntl(g_quitSignalFds[0], F_SETFD, FD_CLOEXEC);
    ::fcntl(g_quitSignalFds[1], F_SETFD, FD_CLOEXEC);
#endif
    auto* notifier = new QSocketNotifier(g_quitSignalFds[1], QSocketNotifier::Read, &app);
    QObject::connect(notifier, &QSocketNotifier::activated, &app, [notifier, quitApp]() {
        char byte = 0;
        [[maybe_unused]] const ssize_t got = ::read(g_quitSignalFds[1], &byte, 1);
        notifier->setEnabled(false);
        std::cerr << "[" ZALOS_APP_SLUG "] quit requested by SIGTERM" << std::endl;
        quitApp();
    });
    struct sigaction action {};
    action.sa_handler = onQuitSignal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESTART;
    ::sigaction(SIGTERM, &action, nullptr);
#elif defined(Q_OS_WIN)
    g_consoleQuit = [&app, quitApp]() { QMetaObject::invokeMethod(&app, quitApp, Qt::QueuedConnection); };
    SetConsoleCtrlHandler(onConsoleEvent, TRUE);
#else
    Q_UNUSED(app);
    Q_UNUSED(quitApp);
#endif
}

void wirePdfReader() {
    using namespace Zalos::Core;
    if (!Ocr::Reader::isSupported()) return;
    Pdf::PdfDocument::setPageReader([](const QImage& picture, const std::function<void(const Pdf::RecognizedLines&)>& done) {
        Ocr::Reader::shared()->read(picture, [done](const Ocr::Page& page, const QString&) {
            Pdf::RecognizedLines lines;
            for (const Ocr::Line& line : page.lines) {
                QList<Pdf::RecognizedWord> words;
                for (const Ocr::Word& word : line.words) words.append({word.text, word.box.bounds()});
                lines.append(words);
            }
            done(lines);
        });
    });
}

void wireScreenRecorder(Zalos::Core::Platform::ScreenRecorder* recorder, Zalos::Core::Network::ZaloClient* zaloClient,
                        Zalos::Core::Platform::SystemTrayController* trayController) {
    QObject::connect(recorder, &Zalos::Core::Platform::ScreenRecorder::stateChanged, trayController,
                     [recorder, trayController]() { trayController->setRecording(recorder->recording()); });
    QObject::connect(trayController, &Zalos::Core::Platform::SystemTrayController::stopRecordingRequested, recorder,
                     &Zalos::Core::Platform::ScreenRecorder::stop);
    QObject::connect(recorder, &Zalos::Core::Platform::ScreenRecorder::noticeRequested, zaloClient,
                     &Zalos::Core::Network::ZaloClient::notice);
    QObject::connect(zaloClient, &Zalos::Core::Network::ZaloClient::appLanguageChanged, recorder,
                     [recorder, zaloClient]() { recorder->setLanguage(zaloClient->appLanguage()); });
    recorder->setLanguage(zaloClient->appLanguage());
    if (auto* lock = zaloClient->appLock()) {
        QObject::connect(lock, &Zalos::Core::Platform::AppLock::lockedChanged, recorder,
                         [recorder, lock]() { recorder->setLocked(lock->locked()); });
        recorder->setLocked(lock->locked());
    }
}

void wireBackup(Zalos::Core::Backup::BackupEngine* backup, Zalos::Core::Network::ZaloClient* zaloClient) {
    using Zalos::Core::Platform::Policy;
    namespace PolicyKey = Zalos::Core::Platform::PolicyKey;
    if (Policy::locked(PolicyKey::kBackupStoreKinds)) backup->setAllowedKinds(Policy::list(PolicyKey::kBackupStoreKinds));
    auto* hidden = zaloClient->hiddenChats();
    backup->setHost({zaloClient->offlineStore(), [zaloClient]() { return zaloClient->isConnected(); },
                     [hidden]() { return hidden->threads(); }, [hidden]() { return hidden->loaded(); },
                     [zaloClient]() { return zaloClient->appLanguage(); },
                     [zaloClient]() { zaloClient->dataTransfer()->runImportRefreshHook(); }, zaloClient->mediaArchive()});
    backup->setBrowser([zaloClient](const QUrl& url) { return zaloClient->openExternalUrl(url.toString(QUrl::FullyEncoded)); });
    const auto fetch = [engine = QPointer<Zalos::Core::Backup::BackupEngine>(backup)](
                           const QString& url, std::function<void(const QString&)> done) {
        if (engine) engine->fetchMedia(url, std::move(done));
        else if (done) done({});
    };
    zaloClient->mediaArchive()->setBackupFetcher(fetch);
    zaloClient->mediaArchive()->setStoredCheck([engine = QPointer<Zalos::Core::Backup::BackupEngine>(backup)](const QString& hash) {
        return engine && engine->mediaStored(hash);
    });
    Zalos::Core::Platform::AvatarImageProvider::setRemoteMediaResolver(
        [archive = QPointer<Zalos::Core::Offline::MediaArchive>(zaloClient->mediaArchive())](
            const QString& url, std::function<void(const QString&)> done) {
            if (archive) archive->fetchFromBackup(url, std::move(done));
            else done({});
        });
    QObject::connect(zaloClient->mediaArchive(), &Zalos::Core::Offline::MediaArchive::mediaArchived, backup,
                     &Zalos::Core::Backup::BackupEngine::mediaArchived);
    const auto followSession = [backup, zaloClient]() {
        backup->sessionChanged(zaloClient->isLoggedIn(), zaloClient->myUid());
    };
    QObject::connect(zaloClient, &Zalos::Core::Network::ZaloClient::loginStateChanged, backup, followSession);
    QObject::connect(zaloClient, &Zalos::Core::Network::ZaloClient::connectionStateChanged, backup,
                     [backup, hidden](bool connected) {
        if (connected && !hidden->loaded()) hidden->load();
        backup->refresh();
    });
    QObject::connect(hidden, &Zalos::Core::Network::HiddenChats::threadsChanged, backup,
                     &Zalos::Core::Backup::BackupEngine::hiddenChanged);
    QObject::connect(hidden, &Zalos::Core::Network::HiddenChats::listLoaded, backup,
                     &Zalos::Core::Backup::BackupEngine::hiddenChanged);
    followSession();
}

class ExposeWatcher : public QObject {
public:
    ExposeWatcher(QWindow* window, std::function<void()> onChange)
        : QObject(window), m_onChange(std::move(onChange)) {
        window->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::Expose) QTimer::singleShot(0, this, m_onChange);
        return QObject::eventFilter(watched, event);
    }

private:
    std::function<void()> m_onChange;
};

bool callInProgress(Zalos::Core::Network::ZaloClient* zaloClient) {
    auto* calls = zaloClient->calls();
    return calls && !calls->phase().isEmpty() && calls->phase() != QLatin1String("ended");
}

void installIdleHeapDecay(Zalos::Core::Network::ZaloClient* zaloClient) {
    auto* dispatcher = QCoreApplication::eventDispatcher();
    if (!dispatcher) return;
    auto idleClock = std::make_shared<QElapsedTimer>();
    idleClock->start();
    QObject::connect(dispatcher, &QAbstractEventDispatcher::aboutToBlock, zaloClient, [idleClock, zaloClient]() {
        if (idleClock->elapsed() < 10000) return;
        if (callInProgress(zaloClient)) return;
        idleClock->restart();
        Zalos::Core::Platform::decayProcessHeap();
    });
}

void setupWindowLifecycle(QQuickWindow* window, QQmlApplicationEngine& engine, Zalos::Core::Network::ZaloClient* zaloClient,
                          const Zalos::Core::Platform::RenderProfile& renderProfile, const QElapsedTimer& startupClock,
                          const std::function<void()>& performRestart) {
    auto attemptMarked = std::make_shared<bool>(false);
    auto firstFrameSwapped = std::make_shared<bool>(false);
    if (renderProfile.backend != Zalos::Core::Platform::RenderProfile::Backend::Software) {
        window->setPersistentGraphics(false);
        window->setPersistentSceneGraph(false);
    }
    const auto isWindowInactive = [window]() {
        return !window->isVisible() || window->visibility() == QWindow::Minimized || !window->isExposed();
    };
    if (window->isVisible() && renderProfile.guarded()) {
        *attemptMarked = true;
        Zalos::Core::Platform::RenderGuard::markAttempt(renderProfile.backend);
    }
    QObject::connect(window, &QQuickWindow::sceneGraphInitialized, window,
                     []() { Zalos::Core::Platform::RenderGuard::setRenderThread(); }, Qt::DirectConnection);
    auto firstFrame = std::make_shared<QMetaObject::Connection>();
    *firstFrame = QObject::connect(window, &QQuickWindow::frameSwapped, window, [firstFrame, firstFrameSwapped, window, startupClock]() {
        *firstFrameSwapped = true;
        Zalos::Core::Platform::RenderGuard::markFirstFrame();
        QObject::disconnect(*firstFrame);
        const auto api = window->rendererInterface() ? window->rendererInterface()->graphicsApi()
                                                     : QSGRendererInterface::Unknown;
        const char* name = api == QSGRendererInterface::Vulkan ? "vulkan"
                         : api == QSGRendererInterface::OpenGL ? "opengl"
                         : api == QSGRendererInterface::Direct3D11 ? "d3d11"
                         : api == QSGRendererInterface::Software ? "software" : "other";
        std::cerr << "[" ZALOS_APP_SLUG "] renderer active: " << name << " (first frame " << startupClock.elapsed() << " ms)" << std::endl;
    });
    auto* bgTrimTimer = new QTimer(window);
    bgTrimTimer->setSingleShot(true);
    bgTrimTimer->setInterval(15000);
    QObject::connect(bgTrimTimer, &QTimer::timeout, window, [window, &engine, zaloClient, isWindowInactive]() {
        if (!isWindowInactive() || callInProgress(zaloClient)) return;
        zaloClient->trimMemoryForBackground();
        Zalos::Core::Platform::IconImageProvider::clearCaches();
        QPixmapCache::clear();
        engine.trimComponentCache();
        engine.collectGarbage();
        if (!window->isVisible()) window->releaseResources();
        Zalos::Core::Platform::trimProcessHeap();
        markColdAnonymousMappings();
        if (const QString usage = Zalos::Core::Platform::allocatorUsage(); !usage.isEmpty()) {
            std::cerr << "[" ZALOS_APP_SLUG "] heap after background trim: " << usage.toStdString() << std::endl;
        }
    });
    zaloClient->setWindowVisible(window->isVisible());
    const auto updateViewing = [window, zaloClient, bgTrimTimer, isWindowInactive]() {
        zaloClient->setWindowViewing(window->isVisible() && window->isActive()
                                     && window->visibility() != QWindow::Minimized);
        if (isWindowInactive()) bgTrimTimer->start();
        else bgTrimTimer->stop();
    };
    updateViewing();
    QObject::connect(window, &QWindow::activeChanged, zaloClient, updateViewing);
    QObject::connect(window, &QWindow::visibilityChanged, zaloClient, updateViewing);
    new ExposeWatcher(window, updateViewing);
    QObject::connect(window, &QWindow::visibleChanged, bgTrimTimer,
                     [bgTrimTimer, zaloClient, attemptMarked, firstFrameSwapped, renderProfile, isWindowInactive](bool visible) {
        if (visible && !*attemptMarked && !*firstFrameSwapped && renderProfile.guarded()) {
            *attemptMarked = true;
            Zalos::Core::Platform::RenderGuard::markAttempt(renderProfile.backend);
        }
        zaloClient->setWindowVisible(visible);
        if (isWindowInactive()) bgTrimTimer->start();
        else bgTrimTimer->stop();
    });
    if (!window->isVisible()) bgTrimTimer->start();
    QObject::connect(window, &QQuickWindow::sceneGraphError, window,
                     [renderProfile, performRestart](QQuickWindow::SceneGraphError, const QString& message) {
        std::cerr << "[" ZALOS_APP_SLUG "] scene graph error: " << message.toStdString() << std::endl;
        if (!renderProfile.guarded()) return;
        Zalos::Core::Platform::RenderGuard::recordFailure(renderProfile.backend);
        performRestart();
    });
}

}

int main(int argc, char* argv[]) {
    Zalos::Core::Platform::configureAllocator();
    QElapsedTimer startupClock;
    startupClock.start();
    const QProcessEnvironment launchEnvironment = QProcessEnvironment::systemEnvironment();
#ifndef Q_OS_WIN
    ::umask(077);
#endif
#ifdef __linux__
    constexpr int kPrSetMemoryMerge = 67;
    ::prctl(kPrSetMemoryMerge, 1, 0, 0, 0);
#endif

    configureBundledQtEnv();
    keepPrecompiledQml();
    using Zalos::Core::Platform::AccountProfiles;
    Zalos::Core::applyAppIdentity();
    Zalos::Core::Platform::AccountStart start;
    const bool severalAllowed = AccountProfiles::severalAllowed();
    if (const std::optional<QString> requested = AccountProfiles::fromArguments(argc, argv); requested && severalAllowed) {
        start.profile = *requested;
    } else if (!Zalos::Core::isHelperRun(argc, argv)) {
        start = AccountProfiles::chooseStart(AccountProfiles::sharedDirectory(), argc > 1 || !severalAllowed,
                                             &AccountProfiles::isRunning);
        start.openOthers = start.openOthers && severalAllowed;
    }
    Zalos::Core::applyAppIdentity(start.profile);
    for (int i = 1; i < argc; ++i) {
        if (QByteArray(argv[i]) == "--mcp") {
            return Zalos::Core::Mcp::runStdioBridge(argc, argv);
        }
    }
    if (Zalos::Core::isHelperRun(argc, argv)) return Zalos::Core::helperMain(argc, argv);
    if (qEnvironmentVariableIsSet("ZALOS_OWN_SCALE_FACTOR")) {
        qunsetenv("QT_SCALE_FACTOR");
        qunsetenv("ZALOS_OWN_SCALE_FACTOR");
    }
    for (int i = 1; i < argc; ++i) {
        if (QByteArray(argv[i]) != "--check-deps") continue;
        if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
        QGuiApplication probe(argc, argv);
        return Zalos::Core::Platform::DependencyReport::run();
    }
    for (int i = 1; i < argc; ++i) {
        if (QByteArray(argv[i]) != "--api-check") continue;
        QCoreApplication check(argc, argv);
        return Zalos::Core::Network::ProtocolHealth::run();
    }
    for (int i = 1; i < argc; ++i) {
        if (QByteArray(argv[i]) != "--probe-vulkan") continue;
        return Zalos::Core::Platform::VulkanProbe::runCli(i + 1 < argc ? argv[i + 1] : "");
    }
    Zalos::Core::Platform::configureJsHeapLimit();
    bool foregroundRun = qEnvironmentVariableIsSet("ZALOS_DEBUG");
    for (int i = 1; i < argc && !foregroundRun; ++i) {
        const QByteArray a(argv[i]);
        foregroundRun = a == "--debug" || a == "--test-gui" || a.startsWith("--screenshot")
                        || a == "-h" || a == "--help" || a == "--version" || a == "-v";
    }
#ifdef Q_OS_WIN
    if (foregroundRun && !GetStdHandle(STD_OUTPUT_HANDLE) && AttachConsole(ATTACH_PARENT_PROCESS)) {
        std::freopen("CONOUT$", "w", stdout);
        std::freopen("CONOUT$", "w", stderr);
    }
#endif
    if (!foregroundRun) {
        const QString logDir = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath("logs");
        QDir().mkpath(logDir);
        const QString logFile = QDir(logDir).filePath(ZALOS_APP_SLUG ".log");
        if (QFileInfo(logFile).size() > 2 * 1024 * 1024) {
            const QString backup = logFile + QStringLiteral(".1");
            QFile::remove(backup);
            QFile::rename(logFile, backup);
        }
#ifdef Q_OS_WIN
        const std::wstring logPath = logFile.toStdWString();
        if (_wfreopen(logPath.c_str(), L"a", stdout)) std::setvbuf(stdout, nullptr, _IONBF, 0);
        if (_wfreopen(logPath.c_str(), L"a", stderr)) std::setvbuf(stderr, nullptr, _IONBF, 0);
#else
        const QByteArray logPath = logFile.toLocal8Bit();
        if (std::freopen(logPath.constData(), "a", stdout)) std::setvbuf(stdout, nullptr, _IOLBF, 0);
        if (std::freopen(logPath.constData(), "a", stderr)) std::setvbuf(stderr, nullptr, _IOLBF, 0);
#endif
        QFile::setPermissions(logFile, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }

#ifdef Q_OS_WIN
    qputenv("QT_FORCE_STDERR_LOGGING", "1");
#endif
    if (qEnvironmentVariableIsEmpty("QT_MESSAGE_PATTERN")) {
        qputenv("QT_MESSAGE_PATTERN", "[%{time hh:mm:ss.zzz}] %{if-category}%{category}: %{endif}%{message}");
    }

    Zalos::Core::Platform::WindowFrame::applyPlatform();

    using Zalos::Core::Platform::RenderProfile;
    const QByteArray userRhiBackend = qgetenv("QSG_RHI_BACKEND");
    const QByteArray userQuickBackend = qgetenv("QT_QUICK_BACKEND");
    RenderProfile::Inputs renderInputs = RenderProfile::probeSystem();
    RenderProfile renderProfile = RenderProfile::decide(renderInputs);
    if (renderProfile.guarded() && renderProfile.backend == RenderProfile::Backend::Vulkan && userRhiBackend.isEmpty()
        && userQuickBackend.isEmpty()
        && !Zalos::Core::Platform::VulkanProbe::checkCached(renderInputs.wayland ? QStringLiteral("wayland")
                                                                                   : QStringLiteral("xcb"), 5000)) {
        renderInputs.vulkanProbeFailed = true;
        if (renderInputs.backendChoice == QLatin1String("vulkan")) Zalos::Core::Platform::RenderGuard::recordVulkanUnavailable();
        renderProfile = RenderProfile::decide(renderInputs);
    }
    renderProfile.apply();
    std::cerr << "[" ZALOS_APP_SLUG "] renderer: " << RenderProfile::backendName(renderProfile.backend).toStdString()
              << " (" << renderProfile.reason.toStdString() << ")";
    if (!userQuickBackend.isEmpty()) std::cerr << " [overridden by QT_QUICK_BACKEND=" << userQuickBackend.constData() << "]";
    else if (!userRhiBackend.isEmpty()) std::cerr << " [overridden by QSG_RHI_BACKEND=" << userRhiBackend.constData() << "]";
    std::cerr << std::endl;
    if (const QString allocator = Zalos::Core::Platform::allocatorReport(); !allocator.isEmpty()) {
        std::cerr << "[" ZALOS_APP_SLUG "] allocator: " << allocator.toStdString() << std::endl;
    }
    if (renderProfile.guarded() && userRhiBackend.isEmpty() && userQuickBackend.isEmpty()) {
        Zalos::Core::Platform::RenderGuard::armRenderCrashMarker(Zalos::Core::Platform::RenderGuard::crashMarkerPath(),
                                                                 renderProfile.backend);
    }

    configureInputMethod();
    setupMinimalPluginPath();

    QGuiApplication app(argc, argv);
#ifndef QT_NO_SESSIONMANAGER
    QObject::connect(
        &app, &QGuiApplication::commitDataRequest, &app,
        [](QSessionManager&) {
            for (QWindow* window : QGuiApplication::topLevelWindows()) window->setProperty("forceQuit", true);
        },
        Qt::DirectConnection);
#endif
    QNetworkProxyFactory::setUseSystemConfiguration(true);
    if (const auto proxy = Zalos::Core::Platform::Policy::proxy()) QNetworkProxy::setApplicationProxy(*proxy);
    QImageReader::setAllocationLimit(64);
    app.setApplicationVersion(QStringLiteral(ZALOS_APP_VERSION));
    app.setDesktopFileName(Zalos::Core::desktopFileId(QFile::exists(QStringLiteral("/.flatpak-info"))));
    app.setWindowIcon(QIcon(":/Zalos/assets/icons/" ZALOS_APP_SLUG ".svg"));
    QPixmapCache::setCacheLimit(4096);
    Zalos::Core::Platform::WheelBoost wheelBoost;
    Zalos::Core::Platform::WheelScroll wheelScroll;
    app.installEventFilter(&wheelScroll);
    Zalos::Core::Platform::MiddleAutoScroll middleAutoScroll;
    Zalos::Core::Platform::InputActivity inputActivity;
    Zalos::Core::Platform::SwipeBack swipeBack;
    Zalos::Core::Platform::WheelZoom wheelZoom;

    QCommandLineParser parser;
    parser.setApplicationDescription("Noza - Native Qt6 (C++/QML) messaging client for Zalo on Linux and Windows");
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption testGuiOption("test-gui", "Run headless GUI sanity check and exit automatically.");
    parser.addOption(testGuiOption);
    QCommandLineOption tabOption("tab", "Select default navigation tab (messages, contacts, cloud).", "name");
    parser.addOption(tabOption);
    QCommandLineOption screenshotOption("screenshot", "Render the main window to an image file and exit (headless verification).", "path");
    parser.addOption(screenshotOption);
    QCommandLineOption screenshotDelayOption("screenshot-delay", "Delay in milliseconds before capturing the screenshot (default 2500).", "ms", "2500");
    parser.addOption(screenshotDelayOption);
    QCommandLineOption hiddenOption("hidden", "Start hidden in the system tray.");
    parser.addOption(hiddenOption);
    QCommandLineOption autostartOption("autostart", "Launched by the desktop's autostart entry (honours \"start minimized\").");
    parser.addOption(autostartOption);
    QCommandLineOption debugOption("debug", "Keep logs on the terminal and let Ctrl+C quit (default: detach, log to file).");
    parser.addOption(debugOption);
    QCommandLineOption forceSyncV2Option("force-sync-v2", "Debug: use phone history Sync v2 directly (same as ZALOS_FORCE_SYNC_V2=1).");
    parser.addOption(forceSyncV2Option);
    QCommandLineOption profileOption("profile", "Open the window of another signed-in account.", "number");
    parser.addOption(profileOption);
    parser.addPositionalArgument("url", "zalo:// or zalo.me link to open.", "[url...]");
    parser.process(app);
    QStringList launchUrls;
    for (const QString& arg : parser.positionalArguments()) {
        if (Zalos::Core::Network::DeepLink::isLaunchUrl(arg)) launchUrls << arg;
    }

    const auto textRendering = qEnvironmentVariable("ZALOS_TEXT_RENDERING").toLower();
#ifdef Q_OS_WIN
    // Distance fields keep outlines smooth at fractional DPI and during transforms.
    const bool nativeText = textRendering == "native";
#else
    const bool nativeText = textRendering != "qt";
#endif
    QQuickWindow::setTextRenderType(nativeText ? QQuickWindow::NativeTextRendering
                                               : QQuickWindow::QtTextRendering);
    if (start.pick) return runAccountPicker(app, launchEnvironment);

    if (parser.isSet(testGuiOption)) {
        QTimer::singleShot(1000, &app, &QGuiApplication::quit);
    }

    Zalos::Core::Platform::SingleInstance singleInstance(Zalos::Core::Platform::SingleInstance::defaultId());
    const bool diagnosticRun = parser.isSet(testGuiOption) || parser.isSet(screenshotOption);
    if (!diagnosticRun && qEnvironmentVariable("ZALOS_ALLOW_MULTIPLE") != QLatin1String("1")
        && !singleInstance.start(launchUrls)) {
        std::cout << "Noza đang chạy: đã chuyển tới cửa sổ hiện có." << std::endl;
        return 0;
    }

    Zalos::Core::Platform::ThemeManager::registerEmojiFallbackFont();
    auto themeManager = new Zalos::Core::Platform::ThemeManager(&app);
    const auto zaloClientOwner = std::make_unique<Zalos::Core::Network::ZaloClient>();
    auto* zaloClient = zaloClientOwner.get();
    if (!diagnosticRun) {
        using Zalos::Core::Platform::Policy;
        namespace PolicyKey = Zalos::Core::Platform::PolicyKey;
        if (const QString folder = Policy::downloadFolder(); !folder.isEmpty()) QDir().mkpath(folder);
        if (Policy::locked(PolicyKey::kAutostart)
            && zaloClient->startWithSystem() != Policy::value(PolicyKey::kAutostart).toBool())
            zaloClient->setStartWithSystem(Policy::value(PolicyKey::kAutostart).toBool());
    }
    const auto backupEngine = std::make_unique<Zalos::Core::Backup::BackupEngine>();
    wireBackup(backupEngine.get(), zaloClient);
    wirePdfReader();
    auto* semanticSearch = Zalos::Core::Search::SemanticSearchEngine::instance();
    const auto syncSearchDb = [semanticSearch, zaloClient]() {
        if (auto* store = zaloClient->offlineStore(); store && !store->databasePath().isEmpty()) {
            semanticSearch->setDatabasePath(store->databasePath());
        }
    };
    syncSearchDb();
    QObject::connect(zaloClient->offlineStore(), &Zalos::Core::Offline::ZaloOfflineStore::offlineStateChanged,
                     semanticSearch, syncSearchDb);
    auto* mcpServer = Zalos::Core::Mcp::McpServerController::instance();
    const auto platformManagerOwner = std::make_unique<Zalos::Core::Platforms::PlatformManager>();
    mcpServer->setDraftHandler([zaloClient](const QString& convId, const QString& text) {
        if (convId.isEmpty()) return false;
        zaloClient->setDraft(convId, text);
        return true;
    });
    mcpServer->setSendHandler([zaloClient](const QString& convId, const QString& text) {
        if (convId.isEmpty() || text.isEmpty()) return false;
        zaloClient->selectConversation(convId, QString(), QString());
        zaloClient->sendMessage(text);
        return true;
    });
    QObject::connect(&inputActivity, &Zalos::Core::Platform::InputActivity::activity, zaloClient,
                     &Zalos::Core::Network::ZaloClient::userInputReceived);
    themeManager->setInterfaceScalePercent(zaloClient->interfaceScale());
    const auto scaleMessages = [zaloClient, themeManager]() {
        zaloClient->messageModel()->setUiScale(themeManager->messageScale());
    };
    scaleMessages();
    QObject::connect(themeManager, &Zalos::Core::Platform::ThemeManager::uiScaleChanged, zaloClient, scaleMessages);
    QObject::connect(themeManager, &Zalos::Core::Platform::ThemeManager::personalizationChanged, zaloClient, scaleMessages);
    const auto applyScrollStyle = [&wheelScroll, themeManager]() {
        wheelScroll.configure(themeManager->scrollFeel(), themeManager->scrollSpeed());
    };
    applyScrollStyle();
    QObject::connect(themeManager, &Zalos::Core::Platform::ThemeManager::personalizationChanged, &wheelScroll, applyScrollStyle);
    auto trayController = new Zalos::Core::Platform::SystemTrayController(&app);
    trayController->seedAvailabilitySync();
    QObject::connect(trayController, &Zalos::Core::Platform::SystemTrayController::availabilityChanged, zaloClient,
                     &Zalos::Core::Network::ZaloClient::trayAvailableChanged);
    auto accounts = new AccountProfiles(&app);
    auto textUtils = new Zalos::Core::Platform::TextUtils(&app);
    zaloClient->setLaunchHidden(zaloClient->trayAvailable()
                                && (parser.isSet(hiddenOption)
                                    || (parser.isSet(autostartOption) && zaloClient->startHiddenInTray())));
    zaloClient->storage()->setAvatarMemoryCleaner([]() { Zalos::Core::Platform::AvatarImageProvider::clearMemCache(); });

    wireTrayController(trayController, zaloClient, themeManager);
    const auto screenRecorder = std::make_unique<Zalos::Core::Platform::ScreenRecorder>();
    wireScreenRecorder(screenRecorder.get(), zaloClient, trayController);

    if (parser.isSet(tabOption)) {
        const QString tab = parser.value(tabOption);
        zaloClient->setCurrentNavigationTab(tab);
        if (tab == "contacts") {
            zaloClient->contactModel()->setCategoryFilter("friends");
        }
    }

    Zalos::Core::Network::GuardedNetworkAccessManagerFactory guardedNetworkFactory;
    QQmlApplicationEngine engine;
    engine.setNetworkAccessManagerFactory(&guardedNetworkFactory);
    engine.addImageProvider("avatar", new Zalos::Core::Platform::AvatarImageProvider);
    engine.addImageProvider("cover", new Zalos::Core::Platform::AvatarImageProvider(false));
    engine.addImageProvider("media", new Zalos::Core::Platform::AvatarImageProvider(false));
    engine.addImageProvider("ready", new Zalos::Core::Platform::ReadyImageProvider);
    engine.addImageProvider("icon", new Zalos::Core::Platform::IconImageProvider);
    engine.addImageProvider("qr", new Zalos::Core::Platform::QrImageProvider);
    engine.addImportPath("qrc:/");
    engine.addImportPath("qrc:/qt/qml");

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreated,
                     &app, [trayController, zaloClient, &singleInstance, accounts](QObject* obj, const QUrl& objUrl) {
        if (!obj) {
            std::cerr << "Failed to load QML root component: " << objUrl.toString().toStdString() << std::endl;
            QCoreApplication::exit(-1);
            return;
        }
        wireRootObject(obj, trayController, zaloClient, singleInstance, accounts);
    }, Qt::QueuedConnection);

    engine.loadFromModule("Zalos", "Main");
    AppQuitFilter appQuitFilter(&app);
    app.installEventFilter(&appQuitFilter);
    QTimer::singleShot(1000, themeManager, &Zalos::Core::Platform::ThemeManager::loadFontsInBackground);
    for (const QString& url : std::as_const(launchUrls)) zaloClient->openDeepLink(url);

    installGracefulQuitOnTerm(app, [&engine, zaloClient, trayController]() {
        for (QObject* obj : engine.rootObjects()) {
            if (obj) obj->setProperty("forceQuit", true);
        }
        if (zaloClient->calls()) {
            zaloClient->calls()->hangup();
            zaloClient->calls()->shutdown();
        }
        trayController->shutdown();
        QGuiApplication::quit();
    });
    QObject::connect(&app, &QCoreApplication::aboutToQuit, zaloClient, [zaloClient, trayController]() {
        Zalos::Core::Platform::RenderGuard::markFirstFrame();
        if (zaloClient->calls()) zaloClient->calls()->shutdown();
        trayController->shutdown();
    });

    auto restarting = std::make_shared<bool>(false);
    auto performRestart = [&engine, &singleInstance, &launchEnvironment, zaloClient, trayController, restarting]() {
        if (*restarting) return;
        *restarting = true;
        restartApplication(engine, singleInstance, launchEnvironment, zaloClient, trayController);
    };
    QObject::connect(zaloClient, &Zalos::Core::Network::ZaloClient::restartRequested, &app, performRestart);
    QObject::connect(&swipeBack, &Zalos::Core::Platform::SwipeBack::swipeBack, zaloClient,
                     &Zalos::Core::Network::ZaloClient::swipeBackRequested);
    QObject::connect(&wheelZoom, &Zalos::Core::Platform::WheelZoom::zoomStep, zaloClient,
                     &Zalos::Core::Network::ZaloClient::interfaceZoomRequested);

    for (QObject* obj : engine.rootObjects()) {
        auto* window = qobject_cast<QQuickWindow*>(obj);
        if (!window) continue;
        window->installEventFilter(&wheelBoost);
        window->installEventFilter(&middleAutoScroll);
        window->installEventFilter(&inputActivity);
        window->installEventFilter(&swipeBack);
        window->installEventFilter(&wheelZoom);
#ifdef Q_OS_WIN
        if (zaloClient->customWindowFrameActive()) Zalos::Core::Platform::WindowFrame::attachNativeFrame(window);
        Zalos::Core::Platform::WindowGeometryManager::attach(window);
#endif
        setupWindowLifecycle(window, engine, zaloClient, renderProfile, startupClock, performRestart);
    }
    installIdleHeapDecay(zaloClient);
    wireAccounts(accounts, zaloClient, trayController, textUtils, launchEnvironment);
    if (start.openOthers && !diagnosticRun) {
        QTimer::singleShot(kStartOthersDelayMs, accounts, &AccountProfiles::startOthers);
    }
    QObject::connect(zaloClient, &Zalos::Core::Network::ZaloClient::memoryTrimRequested, &engine, [&engine]() {
        engine.collectGarbage();
        engine.trimComponentCache();
    });

    const QString vulkanNotice = Zalos::Core::Platform::RenderGuard::takeVulkanNotice();
    if (!vulkanNotice.isEmpty()) {
        QTimer::singleShot(2000, zaloClient, [zaloClient, vulkanNotice]() { zaloClient->showRendererFallbackNotice(vulkanNotice); });
    }

    if (parser.isSet(screenshotOption)) {
        const QString shotPath = parser.value(screenshotOption);
        QTimer::singleShot(parser.value(screenshotDelayOption).toInt(), &app, [&engine, shotPath]() {
            for (QObject* obj : engine.rootObjects()) {
                if (auto* window = qobject_cast<QQuickWindow*>(obj)) {
                    window->grabWindow().save(shotPath);
                }
            }
            QGuiApplication::quit();
        });
    }

    return app.exec();
}
