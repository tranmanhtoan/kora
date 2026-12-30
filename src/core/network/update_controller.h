#pragma once

#include <QtQml/qqmlregistration.h>

#include "platform/app_updater.h"
#include "update_manifest.h"

#include <QDateTime>
#include <QObject>
#include <QString>

#include <functional>
#include <optional>

class QNetworkAccessManager;
class QTimer;

namespace Zalos::Core::Network {

class EndpointSwitch;

struct UpdateConfig {
    QByteArray publicKey;
    QUrl manifestUrl;
    QString currentVersion;
    QString directory;
    std::optional<Platform::PackageKind> packageKind;
    QString appImagePath;
    QString macBundlePath;
    QString elevator;
    bool allowLoopbackHttp{false};
    std::function<qint64()> now;
    std::function<bool(const QString& program, const QStringList& arguments)> launch;

    static UpdateConfig fromBuild();
};

class UpdateController : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(bool updatesEnabled READ updatesEnabled CONSTANT FINAL)
    Q_PROPERTY(bool updateAvailable READ updateAvailable NOTIFY updateCheckChanged FINAL)
    Q_PROPERTY(bool updateRequired READ updateRequired NOTIFY updateCheckChanged FINAL)
    Q_PROPERTY(int updateCheckHours READ updateCheckHours WRITE setUpdateCheckHours NOTIFY settingsChanged FINAL)
    Q_PROPERTY(bool autoInstallUpdates READ autoInstallUpdates WRITE setAutoInstallUpdates NOTIFY settingsChanged FINAL)
    Q_PROPERTY(QString lastUpdateCheckText READ lastUpdateCheckText NOTIFY updateCheckChanged FINAL)
    Q_PROPERTY(bool inAppUpdateSupported READ inAppUpdateSupported NOTIFY updateCheckChanged FINAL)
    Q_PROPERTY(QString latestVersion READ latestVersion NOTIFY updateCheckChanged FINAL)
    Q_PROPERTY(QString updateUrl READ updateUrl NOTIFY updateCheckChanged FINAL)
    Q_PROPERTY(QString updateStatus READ updateStatus NOTIFY updateCheckChanged FINAL)
    Q_PROPERTY(QString packageKind READ packageKind NOTIFY updateCheckChanged FINAL)
    Q_PROPERTY(bool canInAppUpdate READ canInAppUpdate NOTIFY updateCheckChanged FINAL)
    Q_PROPERTY(bool checkingForUpdates READ checkingForUpdates NOTIFY updateCheckChanged FINAL)
    Q_PROPERTY(bool updatingApp READ updatingApp NOTIFY updateCheckChanged FINAL)
    Q_PROPERTY(qreal updateProgress READ updateProgress NOTIFY updateCheckChanged FINAL)
    Q_PROPERTY(bool updateInstalledRestartRequired READ updateInstalledRestartRequired NOTIFY updateCheckChanged FINAL)
    Q_PROPERTY(bool updateReadyToInstall READ updateReadyToInstall NOTIFY updateCheckChanged FINAL)
    Q_PROPERTY(QString updateNotes READ updateNotes NOTIFY updateCheckChanged FINAL)
    Q_PROPERTY(bool updateBannerVisible READ updateBannerVisible NOTIFY updateCheckChanged FINAL)
    Q_PROPERTY(bool updateFailed READ updateFailed NOTIFY updateCheckChanged FINAL)
    Q_PROPERTY(bool updateManagedByStore READ updateManagedByStore CONSTANT FINAL)
    Q_PROPERTY(QString whatsNewVersion READ whatsNewVersion NOTIFY updateCheckChanged FINAL)
    Q_PROPERTY(QString whatsNewUrl READ whatsNewUrl NOTIFY updateCheckChanged FINAL)

public:
    explicit UpdateController(std::function<QString(const QString&, const QString&)> tr, QObject* parent = nullptr);
    UpdateController(std::function<QString(const QString&, const QString&)> tr, UpdateConfig config,
                     QObject* parent = nullptr);

    bool updatesEnabled() const;
    bool updateAvailable() const { return m_updateAvailable; }
    bool updateRequired() const;
    QString latestVersion() const;
    QString updateUrl() const;
    QString updateStatus() const;
    QString packageKind() const;
    bool canInAppUpdate() const;
    bool inAppUpdateSupported() const;
    bool checkingForUpdates() const { return m_checking; }
    bool updatingApp() const { return m_updatingApp; }
    qreal updateProgress() const { return m_updateProgress; }
    bool updateInstalledRestartRequired() const { return m_state == State::InstalledRestartRequired; }
    bool updateReadyToInstall() const { return m_state == State::ReadyToInstall; }
    QString updateNotes() const;
    bool updateBannerVisible() const;
    bool updateFailed() const;
    static bool updateManagedByStore();
    QString whatsNewVersion() const { return m_whatsNewVersion; }
    QString whatsNewUrl() const;
    QString lastUpdateCheckText() const;
    UpdateError lastError() const { return m_error; }

    Q_INVOKABLE void dismissUpdateBanner();
    Q_INVOKABLE void dismissWhatsNew();
    void checkForUpdates();
    Q_INVOKABLE void checkForUpdatesNow();
    Q_INVOKABLE void setUpdateCheckHours(int hours);
    Q_INVOKABLE void setAutoInstallUpdates(bool on);
    Q_INVOKABLE void installAvailableUpdate();
    Q_INVOKABLE void installAndRestart();

    void maybeAutoCheckUpdates(bool atStartup);
    void bindEndpointSwitch(EndpointSwitch* endpoints);

    static QString releaseNotesText(const QString& markdown);
    static bool updateBannerDue(bool available, bool busy, bool storeManaged, const QString& latest,
                                const QString& dismissedVersion, qint64 dismissedAtSec, qint64 nowSec);
    static QString whatsNewFor(const QString& lastRunVersion, const QString& currentVersion);
    static bool updateCheckDue(qint64 nowSec, qint64 lastSec, int hours, bool atStartup);
    static int compareVersions(const QString& a, const QString& b);
    static bool updateHeld(const QString& latest, bool disabled, const QString& pinned, int delayDays,
                           qint64 seenAtSec, qint64 nowSec);

    int updateCheckHours() const;
    bool autoInstallUpdates() const;

signals:
    void updateCheckChanged();
    void settingsChanged();
    void installerStarted();

private:
    enum class State {
        Idle,
        Checking,
        CheckFailed,
        Available,
        UpToDate,
        Held,
        Downloading,
        Verifying,
        Installing,
        ReadyToInstall,
        InstalledRestartRequired,
        DownloadFailed,
        VerifyFailed,
        InstallFailed,
        SavedToDownloads
    };

    using Sink = std::function<bool(const QByteArray& chunk)>;
    using Done = std::function<void(UpdateError error, const QDateTime& serverTime)>;

    QString L(const QString& vi, const QString& en) const;
    qint64 now() const;
    QString manifestPath() const;
    void loadStoredManifest();
    bool storedUpdateUsable() const;
    bool offers(const UpdateManifest& manifest) const;
    void applyEndpoints();
    void fetch(const QUrl& url, qint64 limit, int stallMs, int hop, Sink sink, Done done);
    UpdateError acceptManifest(const QByteArray& body, const QByteArray& signature, const QDateTime& serverTime);
    void startCheck(bool manual);
    void finishCheck(UpdateError error);
    const UpdateFile* packageFile() const;
    void handleUpdateFound();
    void verifyAndInstall(const QString& path, const UpdateFile& file);
    void installPackage(const QString& path, const UpdateFile& file);
    void finishInstall(State state, UpdateError error, const QString& savedPath = {});
    static QString saveToDownloads(const QString& path);

    std::function<QString(const QString&, const QString&)> m_tr;
    UpdateConfig m_config;
    std::optional<Platform::PackageKind> m_packageKind;
    std::optional<UpdateManifest> m_manifest;
    QByteArray m_signedManifest;
    EndpointSwitch* m_endpoints{nullptr};
    QNetworkAccessManager* m_nam{nullptr};
    QTimer* m_timer{nullptr};
    bool m_checking{false};
    bool m_updateAvailable{false};
    bool m_manualCheck{false};
    bool m_autoCheckCompleted{false};
    bool m_updatingApp{false};
    qreal m_updateProgress{0.0};
    QString m_savedPath;
    QString m_whatsNewVersion;
    State m_state{State::Idle};
    UpdateError m_error{UpdateError::None};
};

}
