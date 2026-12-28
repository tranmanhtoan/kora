#pragma once

#include "backup_media.h"
#include "backup_restore.h"
#include "backup_run.h"
#include "oauth_loopback.h"
#include "s3_store.h"

#include <QHash>
#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QThread>
#include <QTimer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <atomic>
#include <functional>
#include <memory>

namespace Zalos::Core::Offline {
class MediaArchive;
class ZaloOfflineStore;
}

namespace Zalos::Core::Backup {

struct CloudApps {
    CloudApp google;
    CloudApp microsoft;

    const CloudApp& of(const QString& kind) const { return kind == kStoreDrive ? google : microsoft; }
};

struct StoreTarget {
    StoreSettings settings;
    QString secret;
    std::shared_ptr<CloudSession> session;
    QByteArray proxy;
};

class BackupEngine : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(State state READ state NOTIFY changed FINAL)
    Q_PROPERTY(bool busy READ busy NOTIFY changed FINAL)
    Q_PROPERTY(qreal progress READ progress NOTIFY progressChanged FINAL)
    Q_PROPERTY(qint64 lastSuccessTime READ lastSuccessTime NOTIFY changed FINAL)
    Q_PROPERTY(QString lastError READ lastError NOTIFY changed FINAL)
    Q_PROPERTY(int messageCount READ messageCount NOTIFY changed FINAL)
    Q_PROPERTY(int damagedCount READ damagedCount NOTIFY changed FINAL)
    Q_PROPERTY(int skippedMediaCount READ skippedMediaCount NOTIFY changed FINAL)
    Q_PROPERTY(bool pendingChanges READ pendingChanges NOTIFY changed FINAL)
    Q_PROPERTY(int machineCount READ machineCount NOTIFY changed FINAL)
    Q_PROPERTY(int waitingDeletedChats READ waitingDeletedChats NOTIFY changed FINAL)
    Q_PROPERTY(QVariantList suspiciousMonths READ suspiciousMonths NOTIFY changed FINAL)
    Q_PROPERTY(bool keyringAvailable READ keyringAvailable NOTIFY changed FINAL)
    Q_PROPERTY(bool versioningEnabled READ versioningEnabled NOTIFY changed FINAL)
    Q_PROPERTY(QString endpoint READ endpoint NOTIFY changed FINAL)
    Q_PROPERTY(QString region READ region NOTIFY changed FINAL)
    Q_PROPERTY(QString bucket READ bucket NOTIFY changed FINAL)
    Q_PROPERTY(QString prefix READ prefix NOTIFY changed FINAL)
    Q_PROPERTY(QString accessKey READ accessKey NOTIFY changed FINAL)
    Q_PROPERTY(bool pathStyle READ pathStyle NOTIFY changed FINAL)
    Q_PROPERTY(QString kind READ kind NOTIFY changed FINAL)
    Q_PROPERTY(QString folder READ folder NOTIFY changed FINAL)
    Q_PROPERTY(QString accountName READ accountName NOTIFY changed FINAL)
    Q_PROPERTY(bool recycles READ recycles NOTIFY changed FINAL)
    Q_PROPERTY(QStringList allowedKinds READ allowedKinds NOTIFY changed FINAL)
    Q_PROPERTY(QVariantList syncFolders READ syncFolders NOTIFY changed FINAL)
    Q_PROPERTY(bool signingIn READ signingIn NOTIFY changed FINAL)
    Q_PROPERTY(bool googleReady READ googleReady NOTIFY changed FINAL)
    Q_PROPERTY(bool microsoftReady READ microsoftReady NOTIFY changed FINAL)

public:
    enum class State {
        Detached,
        Unsupported,
        NotConfigured,
        DatabaseUnavailable,
        NeedsCredentials,
        NeedsPassphrase,
        Locked,
        WaitingForChats,
        Offline,
        Ready,
        NeedsConfirmation,
        Working,
        BackingUp,
        Restoring,
        Moving,
        NotAllowed,
    };
    Q_ENUM(State)

    struct Host {
        Offline::ZaloOfflineStore* store{nullptr};
        std::function<bool()> online;
        std::function<QSet<QString>()> hidden;
        std::function<bool()> hiddenLoaded;
        std::function<QString()> language;
        std::function<void()> refreshViews;
        Offline::MediaArchive* archive{nullptr};
    };

    using StoreFactory = std::function<std::unique_ptr<BlobStore>(const StoreTarget& target, const QString& account,
                                                                  std::function<bool()> cancelled)>;

    explicit BackupEngine(QObject* parent = nullptr);
    ~BackupEngine() override;

    static inline BackupEngine* s_instance = nullptr;

    void setHost(Host host);
    void sessionChanged(bool loggedIn, const QString& uid);
    void hiddenChanged();
    void refresh();
    void mediaArchived();
    bool mediaStored(const QString& urlHash) const;
    void fetchMedia(const QString& url, std::function<void(const QString& localPath)> done);

    State state() const;
    bool busy() const { return !m_operation.isEmpty(); }
    qreal progress() const { return m_progress; }
    qint64 lastSuccessTime() const { return m_info.lastSuccess; }
    QString lastError() const;
    int messageCount() const { return m_info.messages; }
    int damagedCount() const { return m_damaged; }
    int skippedMediaCount() const { return m_skippedMedia; }
    int waitingDeletedChats() const { return m_waiting; }
    bool pendingChanges() const { return m_pendingChanges; }
    int machineCount() const { return m_machines; }
    QVariantList suspiciousMonths() const;
    bool keyringAvailable() const { return m_keyring; }
    bool versioningEnabled() const { return m_versioning; }
    QString endpoint() const { return m_info.store.endpoint; }
    QString region() const { return m_info.store.region; }
    QString bucket() const { return m_info.store.bucket; }
    QString prefix() const { return m_info.store.prefix; }
    QString accessKey() const { return m_info.store.accessKey; }
    bool pathStyle() const { return m_info.store.pathStyle; }
    QString kind() const { return m_info.configured ? m_info.store.kind : QString(); }
    QString folder() const;
    QString accountName() const { return m_info.store.account; }
    bool recycles() const { return m_info.store.recycles; }
    QStringList allowedKinds() const { return m_allowedKinds; }
    void setAllowedKinds(const QStringList& kinds);
    QVariantList syncFolders() const { return m_syncFolders; }
    bool signingIn() const { return !m_signIn.isNull(); }
    bool googleReady() const { return !m_apps.google.clientId.isEmpty(); }
    bool microsoftReady() const { return !m_apps.microsoft.clientId.isEmpty(); }

    Q_INVOKABLE void testConnection(const QVariantMap& config);
    Q_INVOKABLE void setupStore(const QVariantMap& config);
    Q_INVOKABLE void createPassphrase(const QString& passphrase);
    Q_INVOKABLE void unlock(const QString& passphrase);
    Q_INVOKABLE void useRecoveryKey(const QString& recoveryKey);
    Q_INVOKABLE void changePassphrase(const QString& passphrase);
    Q_INVOKABLE void backUpNow();
    Q_INVOKABLE void continueBackup();
    Q_INVOKABLE void answerDeletedChats(bool removeFromBackup);
    Q_INVOKABLE void restore();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void disconnectStore();
    Q_INVOKABLE void deleteRemoteBackup(bool confirmed);
    Q_INVOKABLE void moveStore(const QVariantMap& config);
    Q_INVOKABLE void signIn(const QString& kind, bool move);
    Q_INVOKABLE void lookForFolders();
    Q_INVOKABLE QString proposedFolder(const QUrl& url) const;

    void setBrowser(OAuthLoopback::Browser browser) { m_browser = std::move(browser); }

    void setDirectoryForTesting(const QString& directory) { m_directory = directory; }
    void setStoreFactoryForTesting(StoreFactory factory) { m_factory = std::move(factory); }
    void setCloudForTesting(const CloudApps& apps) { m_apps = apps; }
    void setPassphraseCostForTesting(PassphraseCost cost) { m_cost = cost; }
    void setSliceRowsForTesting(int rows) { m_sliceRows = rows; }
    void setMediaLimitsForTesting(qint64 maxBytes, qint64 budgetMs) {
        m_maxMediaBytes = maxBytes;
        m_mediaBudgetMs = budgetMs;
    }
    void advanceClockForTesting(qint64 ms) { m_clockOffset += ms; }
    qint64 longestMergeMsForTesting() const { return m_longestMerge; }

signals:
    void changed();
    void progressChanged();
    void operationFinished(const QString& operation, bool ok, const QString& message);
    void recoveryKeyReady(const QString& recoveryKey);
    void restoreFinished(bool ok, int messagesAdded, int damaged, const QString& message);

private:
    enum class Lock { NeedsCredentials, NeedsPassphrase, Locked, Unlocked };

    struct Account {
        QString uid;
        QString id;
        QString dbPath;
        QString directory;
        QString temp;
        AccountState state;
        SecretKey master;
        QString secret;
        std::shared_ptr<CloudSession> session;
        PendingKey pending;
        std::atomic<bool> gone{false};
    };

    struct FetchQueue {
        QMutex mutex;
        QStringList urls;
    };

    struct Outcome {
        Status status;
        AccountState state;
        std::optional<Lock> lock;
        std::optional<bool> keyring;
        std::optional<bool> versioning;
        QString recovery;
        QString kind;
        RunResult run;
        PollResult poll;
        RestoreResult restored;
    };

    struct Job {
        Account& account;
        std::function<bool()> cancelled;
        std::function<std::unique_ptr<BlobStore>(const StoreSettings&, const QString& secret)> open;
    };

    using Work = std::function<void(const Job& job, Outcome& outcome)>;
    using Done = std::function<void(const Outcome& outcome)>;

    static StoreSettings settingsFrom(const QVariantMap& config);
    static std::unique_ptr<BlobStore> openFor(Account& account, const StoreSettings& settings, const QString& secret,
                                              const CloudApps& apps, const QByteArray& proxy, const StoreFactory& factory,
                                              const std::function<bool()>& cancelled);
    static std::unique_ptr<BlobStore> prepareStore(const Job& job, Outcome& outcome, StoreSettings& settings,
                                                   const QString& secret);
    static void adoptStore(const Job& job, Outcome& outcome, const StoreSettings& settings, const QString& secret);
    static void connectStore(const Job& job, Outcome& outcome, const StoreSettings& settings, const QString& secret);
    static void moveData(const Job& job, Outcome& outcome, const StoreSettings& settings, const QString& secret,
                         const std::function<void(double)>& progress);
    static void keepRotatedToken(Account& account);
    QUrl serviceUrl(const StoreSettings& settings) const;
    std::function<void(double)> progressReporter();
    void storeSet(const Outcome& outcome);
    void storeMoved(const Outcome& outcome);
    void signedIn(OAuthLoopback* flow, OAuthLoopback::Outcome result, const QString& kind, bool move);
    bool allowed(const StoreSettings& settings, const QString& operation);
    bool placeAllowed(const StoreSettings& settings) const;
    void post(const QUrl& service, Work work, Done done);
    void start(const QString& operation, const QUrl& service, Work work, Done done);
    bool available(const QString& operation, bool unlocked);
    void attach(const QString& uid);
    void detach();
    void report(const QString& operation, const Status& status, const QString& kind = {});
    void adopt(const Outcome& outcome);
    void ensureTracking();
    void tick();
    void startRun();
    std::function<void()> fetcher();
    void fetched(const QString& url, const QString& plainPath, const std::optional<MediaMessage>& message);
    void runFinished(const Outcome& outcome);
    void forgetStore(const QString& operation, bool deleteRemote);
    void mergeNextSlice();
    void finishRestore(const Status& status);
    void cleanTemp();
    QString message(const Status& status, bool retried = false, const QString& kind = {}) const;
    QString localized(const char* vi, const char* en) const;
    QString baseDirectory() const;
    QString fetchDirectory() const;
    qint64 currentTime() const;

    Host m_host;
    QString m_directory;
    StoreFactory m_factory;
    CloudApps m_apps;
    OAuthLoopback::Browser m_browser;
    QPointer<OAuthLoopback> m_signIn;
    QStringList m_allowedKinds;
    QVariantList m_syncFolders;
    PassphraseCost m_cost;
    QThread m_thread;
    QObject* m_worker{nullptr};
    QTimer m_timer;
    std::shared_ptr<Account> m_account;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    QString m_clearedUid;
    QString m_operation;
    bool m_polling{false};
    bool m_supported{true};
    bool m_keyring{true};
    bool m_versioning{false};
    Lock m_lock{Lock::Locked};
    AccountState m_info;
    Status m_error;
    bool m_errorRetried{false};
    bool m_pendingChanges{false};
    int m_machines{0};
    Schedule m_schedule;
    int m_failures{0};
    qint64 m_notBefore{0};
    qreal m_progress{0};
    int m_damaged{0};
    int m_waiting{0};
    QVector<Loss> m_losses;
    QHash<QString, int> m_confirmed;
    QSet<QString> m_runHidden;
    std::shared_ptr<FetchQueue> m_fetchQueue;
    QHash<QString, QVector<std::function<void(const QString&)>>> m_fetching;
    QSet<QString> m_notStored;
    int m_skippedMedia{0};
    int m_mediaFailures{0};
    qint64 m_mediaNotBefore{0};
    qint64 m_mediaSince{0};
    qint64 m_maxMediaBytes{kMaxPlainSize};
    qint64 m_mediaBudgetMs{60000};
    QStringList m_slices;
    int m_sliceCount{0};
    int m_sliceRows{kRestoreSliceRows};
    int m_restoreAdded{0};
    qint64 m_longestMerge{0};
    qint64 m_clockOffset{0};
};

}
