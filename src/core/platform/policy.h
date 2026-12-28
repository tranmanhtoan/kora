#pragma once

#include <QtQml/qqmlregistration.h>

#include <QNetworkProxy>
#include <QObject>
#include <QStringList>
#include <QVariant>

#include <optional>

namespace Zalos::Core::Platform {

namespace PolicyKey {
inline constexpr QLatin1StringView kUpdatesDisabled{"UpdatesDisabled"};
inline constexpr QLatin1StringView kUpdatePinnedVersion{"UpdatePinnedVersion"};
inline constexpr QLatin1StringView kUpdateDelayDays{"UpdateDelayDays"};
inline constexpr QLatin1StringView kNotificationPreview{"NotificationPreview"};
inline constexpr QLatin1StringView kAppLockRequired{"AppLockRequired"};
inline constexpr QLatin1StringView kAppLockMinutes{"AppLockMinutes"};
inline constexpr QLatin1StringView kAutostart{"Autostart"};
inline constexpr QLatin1StringView kScreenRecordingAllowed{"ScreenRecordingAllowed"};
inline constexpr QLatin1StringView kCopyTextAllowed{"CopyTextAllowed"};
inline constexpr QLatin1StringView kMassSendAllowed{"MassSendAllowed"};
inline constexpr QLatin1StringView kMultipleAccountsAllowed{"MultipleAccountsAllowed"};
inline constexpr QLatin1StringView kDownloadFolder{"DownloadFolder"};
inline constexpr QLatin1StringView kProxy{"Proxy"};
inline constexpr QLatin1StringView kBackupStoreKinds{"BackupStoreKinds"};
inline constexpr QLatin1StringView kBackupS3Endpoint{"BackupS3Endpoint"};
inline constexpr QLatin1StringView kBackupS3Region{"BackupS3Region"};
inline constexpr QLatin1StringView kBackupS3Bucket{"BackupS3Bucket"};
inline constexpr QLatin1StringView kBackupS3Prefix{"BackupS3Prefix"};
inline constexpr QLatin1StringView kBackupRequired{"BackupRequired"};
}

class Policy : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(bool managed READ managed CONSTANT FINAL)

public:
    static inline Policy* s_instance = nullptr;

    explicit Policy(QObject* parent = nullptr);
    ~Policy() override;

    static QStringList keys();
    static QVariant value(const QString& key);
    static bool locked(const QString& key);
    static bool managed();
    static bool allowed(const QString& key);
    static QStringList list(const QString& key);
    static QString text(const QString& key, const QString& own);
    static QVariant forcedSetting(const QString& settingsKey);
    static QString downloadFolder();
    static std::optional<QNetworkProxy> proxy();
    static void load(const QStringList& roots);

    Q_INVOKABLE bool isLocked(const QString& key) const { return locked(key); }
    Q_INVOKABLE bool allows(const QString& key) const { return allowed(key); }
    Q_INVOKABLE bool demands(const QString& key) const { return value(key).toBool(); }
    Q_INVOKABLE QString fixed(const QString& key, const QString& own) const { return text(key, own); }
};

}
