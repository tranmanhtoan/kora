#include "backup_engine.h"

#include "app_identity.h"
#include "drive_store.h"
#include "folder_store.h"
#include "onedrive_store.h"
#include "store_http.h"

#include "../network/background_job.h"
#include "../network/curl_reply.h"
#include "../network/curl_runtime.h"
#include "../offline/media_archive.h"
#include "../offline/offline_store.h"
#include "../platform/policy.h"

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

#include <tuple>

namespace Zalos::Core::Backup {

namespace SecretStore = Network::SecretStore;
namespace PolicyKey = Platform::PolicyKey;
using Platform::Policy;

namespace {

constexpr int kTickMs = 10000;
constexpr int kSecretSlot = 8192;
constexpr int kOldSecretSlot = 512;
constexpr int kSignInMs = 5 * 60 * 1000;
constexpr qreal kMergeShare = 0.4;
constexpr int kSliceGapMs = 10;
constexpr int kBusyRetryMs = 200;

QString secretName(const QString& account) {
    return QStringLiteral("backup-s3/") + account;
}

SecretStore::Status saveSecret(const QString& account, const QString& secret) {
    QByteArray slot = secret.toUtf8();
    slot.append(kSecretSlot - slot.size(), '\0');
    return SecretStore::store(secretName(account), QStringLiteral(ZALOS_APP_NAME " backup storage"), slot, true);
}

SecretStore::Status loadSecret(const QString& account, QString* secret) {
    QByteArray slot;
    SecretStore::Status status = SecretStore::load(secretName(account), kSecretSlot, &slot);
    if (status == SecretStore::Status::Unavailable)
        status = SecretStore::load(secretName(account), kOldSecretSlot, &slot);
    if (status == SecretStore::Status::Ok) *secret = QString::fromUtf8(slot.constData());
    return status;
}

bool isCloud(const QString& kind) {
    return kind == kStoreDrive || kind == kStoreOneDrive;
}

bool samePlace(const StoreSettings& a, const StoreSettings& b) {
    return std::tie(a.kind, a.endpoint, a.bucket, a.prefix, a.folder, a.account)
        == std::tie(b.kind, b.endpoint, b.bucket, b.prefix, b.folder, b.account);
}

StoreSettings withPolicy(StoreSettings settings) {
    if (settings.kind != kStoreS3) return settings;
    settings.endpoint = Policy::text(PolicyKey::kBackupS3Endpoint, settings.endpoint);
    settings.region = Policy::text(PolicyKey::kBackupS3Region, settings.region);
    settings.bucket = Policy::text(PolicyKey::kBackupS3Bucket, settings.bucket);
    settings.prefix = Policy::text(PolicyKey::kBackupS3Prefix, settings.prefix);
    return settings;
}

std::unique_ptr<BlobStore> openStore(const StoreTarget& target, const QString& account, std::function<bool()> cancelled) {
    const StoreSettings& settings = target.settings;
    if (settings.kind == kStoreFolder) return std::make_unique<FolderStore>(settings.folder, account, std::move(cancelled));
    if (settings.kind == kStoreDrive)
        return std::make_unique<DriveStore>(target.session, target.proxy, account, std::move(cancelled));
    if (settings.kind == kStoreOneDrive)
        return std::make_unique<OneDriveStore>(target.session, target.proxy, account, std::move(cancelled));
    S3Config config;
    config.endpoint = QUrl(settings.endpoint);
    config.region = settings.region;
    config.bucket = settings.bucket;
    config.prefix = settings.prefix;
    config.accessKey = settings.accessKey;
    config.secretKey = target.secret;
    config.pathStyle = settings.pathStyle;
    config.allowPlainHttp = settings.allowPlainHttp;
    config.proxy = target.proxy;
    while (config.prefix.endsWith(QLatin1Char('/'))) config.prefix.chop(1);
    config.prefix = config.prefix.isEmpty() ? account : config.prefix + QLatin1Char('/') + account;
    auto store = std::make_unique<S3Store>(config);
    store->setCancelCheck(std::move(cancelled));
    return store;
}

}

BackupEngine::BackupEngine(QObject* parent)
    : QObject(parent), m_factory(openStore),
      m_apps{googleApp(QStringLiteral(ZALOS_GOOGLE_CLIENT_ID), QStringLiteral(ZALOS_GOOGLE_CLIENT_SECRET)),
             microsoftApp(QStringLiteral(ZALOS_MICROSOFT_CLIENT_ID))},
      m_allowedKinds{kStoreS3, kStoreFolder, kStoreDrive, kStoreOneDrive}, m_worker(new QObject), m_timer(this) {
    s_instance = this;
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    m_thread.setObjectName(QStringLiteral(ZALOS_APP_SLUG "-backup"));
    m_thread.start(QThread::LowPriority);
    m_timer.setInterval(kTickMs);
    connect(&m_timer, &QTimer::timeout, this, &BackupEngine::tick);
    m_timer.start();
}

BackupEngine::~BackupEngine() {
    if (m_cancel) m_cancel->store(true);
    if (m_account) m_account->gone.store(true);
    m_thread.quit();
    m_thread.wait();
    if (s_instance == this) s_instance = nullptr;
}

void BackupEngine::setHost(Host host) {
    m_host = std::move(host);
    if (m_host.store) connect(m_host.store, &Offline::ZaloOfflineStore::cacheClearing, this, [this]() {
        const QJsonArray unsent = m_host.store->unsentBackupTombstones();
        if (!unsent.isEmpty()) {
            const QString account = Offline::MediaArchive::accountHashOf(m_host.store->ownerUid());
            if (!keepTombstones(QDir(baseDirectory()).filePath(account), unsent))
                qWarning() << "backup: recalled messages not kept for the next backup";
        }
        if (!m_account) return;
        m_clearedUid = m_account->uid;
        detach();
    });
    cleanTemp();
}

void BackupEngine::sessionChanged(bool loggedIn, const QString& uid) {
    if (!loggedIn) {
        m_clearedUid.clear();
        detach();
        return;
    }
    if (uid.isEmpty() || uid == m_clearedUid || (m_account && m_account->uid == uid)) return;
    detach();
    attach(uid);
}

qint64 BackupEngine::currentTime() const {
    return QDateTime::currentMSecsSinceEpoch() + m_clockOffset;
}

QString BackupEngine::baseDirectory() const {
    return m_directory.isEmpty()
               ? QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("backup"))
               : m_directory;
}

QString BackupEngine::fetchDirectory() const {
    return QDir(baseDirectory()).filePath(QStringLiteral("fetch"));
}

void BackupEngine::cleanTemp() {
    const QString temp = QDir(baseDirectory()).filePath(QStringLiteral("tmp"));
    QMetaObject::invokeMethod(m_worker, [temp, fetch = fetchDirectory()]() {
        emptyPrivateDir(temp);
        emptyPrivateDir(fetch);
    }, Qt::QueuedConnection);
}

std::unique_ptr<BlobStore> BackupEngine::openFor(Account& account, const StoreSettings& settings, const QString& secret,
                                                 const CloudApps& apps, const QByteArray& proxy,
                                                 const StoreFactory& factory, const std::function<bool()>& cancelled) {
    if (isCloud(settings.kind)) {
        const CloudApp& app = apps.of(settings.kind);
        if (!account.session || account.session->refreshToken() != secret || account.session->app().apiUrl != app.apiUrl)
            account.session = std::make_shared<CloudSession>(app, secret);
        if (secret == account.secret) keepRotatedToken(account);
    }
    return factory({settings, secret, account.session, proxy}, account.id, cancelled);
}

void BackupEngine::keepRotatedToken(Account& account) {
    account.session->setRotationHandler([&account](const QString& token) {
        account.secret = token;
        saveSecret(account.id, token);
    });
}

void BackupEngine::post(const QUrl& service, Work work, Done done) {
    const std::shared_ptr<Account> account = m_account;
    const auto cancel = std::make_shared<std::atomic<bool>>(false);
    m_cancel = cancel;
    const QByteArray proxy = service.isEmpty() ? QByteArray() : Network::curlProxyUrl(service);
    const StoreFactory factory = m_factory;
    const CloudApps apps = m_apps;
    QMetaObject::invokeMethod(m_worker, [this, account, cancel, proxy, factory, apps, work = std::move(work),
                                         done = std::move(done)]() {
        Outcome outcome;
        const std::function<bool()> cancelled = [cancel]() { return cancel->load(); };
        const Job job{*account, cancelled, [&](const StoreSettings& settings, const QString& secret) {
            return openFor(*account, settings, secret, apps, proxy, factory, cancelled);
        }};
        if (cancel->load() || !emptyPrivateDir(account->temp))
            outcome.status = {cancel->load() ? Cause::Cancelled : Cause::Local, {}};
        else
            work(job, outcome);
        if (outcome.restored.slices.isEmpty()) emptyPrivateDir(account->temp);
        outcome.state = account->state;
        QMetaObject::invokeMethod(this, [this, account, done, outcome]() {
            if (account == m_account) done(outcome);
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void BackupEngine::start(const QString& operation, const QUrl& service, Work work, Done done) {
    m_operation = operation;
    m_progress = 0;
    m_error = {};
    emit changed();
    emit progressChanged();
    post(service, std::move(work), [this, done = std::move(done)](const Outcome& outcome) {
        m_operation.clear();
        adopt(outcome);
        done(outcome);
        emit changed();
    });
}

QUrl BackupEngine::serviceUrl(const StoreSettings& settings) const {
    if (isCloud(settings.kind)) return m_apps.of(settings.kind).apiUrl;
    return settings.kind == kStoreS3 ? QUrl(settings.endpoint) : QUrl();
}

std::function<void(double)> BackupEngine::progressReporter() {
    return [this, account = m_account](double value) {
        QMetaObject::invokeMethod(this, [this, account, value]() {
            if (account != m_account) return;
            m_progress = value;
            emit progressChanged();
        }, Qt::QueuedConnection);
    };
}

void BackupEngine::adopt(const Outcome& outcome) {
    m_info = outcome.state;
    if (outcome.lock) m_lock = *outcome.lock;
    if (outcome.keyring) m_keyring = *outcome.keyring;
    if (outcome.versioning) m_versioning = *outcome.versioning;
}

void BackupEngine::report(const QString& operation, const Status& status, const QString& kind) {
    m_error = status.cause == Cause::Cancelled ? Status{} : status;
    m_errorRetried = operation == QLatin1String("backup");
    emit operationFinished(operation, status.ok(), message(status, m_errorRetried, kind));
}

bool BackupEngine::placeAllowed(const StoreSettings& settings) const {
    return m_allowedKinds.contains(settings.kind) && samePlace(settings, withPolicy(settings));
}

bool BackupEngine::allowed(const StoreSettings& settings, const QString& operation) {
    if (placeAllowed(settings)) return true;
    emit operationFinished(operation, false, localized("Công ty không cho phép sao lưu vào nơi này.",
                                                       "Your company does not allow backups to this place."));
    return false;
}

void BackupEngine::setAllowedKinds(const QStringList& kinds) {
    if (kinds == m_allowedKinds) return;
    m_allowedKinds = kinds;
    emit changed();
}

bool BackupEngine::available(const QString& operation, bool unlocked) {
    QString reason;
    if (!m_account) reason = localized("Bạn chưa đăng nhập.", "You are not signed in.");
    else if (!m_supported)
        reason = localized("Máy này dùng thư viện mạng quá cũ để sao lưu.", "This computer's network library is too old for backups.");
    else if (busy()) reason = localized("Đang bận, vui lòng đợi.", "Busy, please wait.");
    else if (unlocked && (!m_info.configured || m_lock != Lock::Unlocked))
        reason = localized("Bản sao lưu chưa được mở khóa.", "The backup is not unlocked yet.");
    if (reason.isEmpty()) return true;
    emit operationFinished(operation, false, reason);
    return false;
}

void BackupEngine::attach(const QString& uid) {
    if (!m_host.store) return;
    m_supported = Network::Curl::supportsSigning(Network::Curl::version());
    auto account = std::make_shared<Account>();
    account->uid = uid;
    account->id = Offline::MediaArchive::accountHashOf(uid);
    account->dbPath = m_host.store->databasePath();
    account->directory = QDir(baseDirectory()).filePath(account->id);
    account->temp = QDir(baseDirectory()).filePath(QStringLiteral("tmp"));
    m_account = account;
    m_lock = Lock::Locked;
    m_info = {};

    const QUrl service = serviceUrl(loadState(account->directory).store);
    start(QStringLiteral("attach"), service, [](const Job& job, Outcome& outcome) {
        Account& account = job.account;
        account.state = loadState(account.directory);
        saveState(account.directory, account.state);
        if (!account.state.configured) return;
        const QString kind = account.state.store.kind;
        if (kind != kStoreFolder) {
            const SecretStore::Status secret = loadSecret(account.id, &account.secret);
            if (secret != SecretStore::Status::Ok) {
                outcome.lock = Lock::NeedsCredentials;
                outcome.keyring = secret != SecretStore::Status::Unavailable;
                return;
            }
        }
        if (loadDeviceKey(account.id, &account.master) == SecretStore::Status::Ok) {
            outcome.lock = Lock::Unlocked;
            return;
        }
        const auto store = job.open(account.state.store, account.secret);
        QByteArray key;
        outcome.status = fetchKeyObject(*store, account.temp, &key);
        outcome.lock = outcome.status.ok() && key.isEmpty() ? Lock::NeedsPassphrase
                       : outcome.status.cause == Cause::Auth && isCloud(kind) ? Lock::NeedsCredentials
                                                                              : Lock::Locked;
    }, [this](const Outcome& outcome) {
        m_error = outcome.status;
        m_errorRetried = false;
        ensureTracking();
    });
}

void BackupEngine::detach() {
    if (!m_account) return;
    if (m_signIn) {
        m_signIn->disconnect(this);
        delete m_signIn;
    }
    if (m_cancel) m_cancel->store(true);
    m_account->gone.store(true);
    m_account.reset();
    m_fetchQueue.reset();
    m_notStored.clear();
    m_skippedMedia = 0;
    m_mediaFailures = 0;
    m_mediaNotBefore = 0;
    m_mediaSince = 0;
    for (const auto& waiting : std::exchange(m_fetching, {})) {
        for (const auto& done : waiting) done({});
    }
    m_operation.clear();
    m_polling = false;
    m_info = {};
    m_error = {};
    m_schedule = {};
    m_failures = 0;
    m_notBefore = 0;
    m_damaged = 0;
    m_waiting = 0;
    m_pendingChanges = false;
    m_machines = 0;
    m_losses.clear();
    m_confirmed.clear();
    m_slices.clear();
    m_versioning = false;
    cleanTemp();
    emit changed();
}

void BackupEngine::ensureTracking() {
    if (!m_account || !m_info.configured || !m_host.store || !m_host.store->isDatabaseOpen()
        || m_host.store->backupTrackingEnabled())
        return;
    m_host.store->enableBackupTracking(m_account->uid);
}

void BackupEngine::refresh() {
    tick();
    emit changed();
}

void BackupEngine::hiddenChanged() {
    if (!m_account) return;
    if (m_operation == QLatin1String("backup") && m_host.hidden && !(m_host.hidden() - m_runHidden).isEmpty())
        m_cancel->store(true);
    refresh();
}

BackupEngine::State BackupEngine::state() const {
    if (!m_account) return State::Detached;
    if (!m_supported) return State::Unsupported;
    if (m_operation == QLatin1String("backup")) return State::BackingUp;
    if (m_operation == QLatin1String("restore")) return State::Restoring;
    if (m_operation == QLatin1String("move")) return State::Moving;
    if (busy()) return State::Working;
    if (!m_info.configured) return State::NotConfigured;
    if (!m_host.store || !m_host.store->isDatabaseOpen()) return State::DatabaseUnavailable;
    if (m_lock == Lock::NeedsCredentials) return State::NeedsCredentials;
    if (m_lock == Lock::NeedsPassphrase) return State::NeedsPassphrase;
    if (m_lock == Lock::Locked) return State::Locked;
    if (!placeAllowed(m_info.store)) return State::NotAllowed;
    if (!m_losses.isEmpty()) return State::NeedsConfirmation;
    if (m_host.hiddenLoaded && !m_host.hiddenLoaded()) return State::WaitingForChats;
    if (m_host.online && !m_host.online()) return State::Offline;
    return State::Ready;
}

void BackupEngine::tick() {
    if (!m_account || busy() || m_polling || !m_info.configured || m_lock != Lock::Unlocked || !m_host.store
        || !m_host.store->isDatabaseOpen() || (m_host.hiddenLoaded && !m_host.hiddenLoaded())
        || !placeAllowed(m_info.store))
        return;
    ensureTracking();
    if (!m_host.store->backupTrackingEnabled()) return;
    m_polling = true;
    const QSet<QString> hidden = m_host.hidden ? m_host.hidden() : QSet<QString>();
    post({}, [hidden](const Job& job, Outcome& outcome) {
        outcome.poll = pollChanges(job.account.state, job.account.directory, job.account.dbPath, hidden);
    }, [this](const Outcome& outcome) {
        m_polling = false;
        adopt(outcome);
        const qint64 now = currentTime();
        m_schedule.observe(outcome.poll.marks, now);
        const bool pending = !outcome.poll.marks.isEmpty() || m_info.mediaPending;
        if (m_waiting != outcome.poll.waitingChats || m_pendingChanges != pending) {
            m_waiting = outcome.poll.waitingChats;
            m_pendingChanges = pending;
            emit changed();
        }
        const qint64 due = m_schedule.dueAt();
        const bool expired = m_info.nextExpiry > m_info.lastSuccess && m_info.nextExpiry <= now;
        const bool media = now >= m_mediaNotBefore
            && (m_info.mediaPending || (m_mediaSince && now - m_mediaSince >= Schedule::kQuietMs));
        if (!busy() && m_losses.isEmpty() && now >= m_notBefore && (!m_host.online || m_host.online())
            && ((due && now >= due) || expired || m_info.collectPending || media))
            startRun();
    });
}

void BackupEngine::startRun() {
    RunInput input;
    input.directory = m_account->directory;
    input.dbPath = m_account->dbPath;
    input.ownerUid = m_account->uid;
    input.hidden = m_runHidden = m_host.hidden ? m_host.hidden() : QSet<QString>();
    input.confirmed = m_confirmed;
    input.maxMediaBytes = m_maxMediaBytes;
    input.mediaBudgetMs = m_mediaBudgetMs;
    input.between = fetcher();
    m_mediaSince = 0;
    if (m_host.archive && m_host.archive->accountHash() == m_account->id) {
        input.mediaIndex = m_host.archive->indexDatabasePath();
        input.mediaDirectory = m_host.archive->accountDirectory();
    }
    input.progress = progressReporter();
    start(QStringLiteral("backup"), serviceUrl(m_info.store), [input](const Job& job, Outcome& outcome) {
        Account& account = job.account;
        const auto store = job.open(account.state.store, account.secret);
        outcome.run = runBackup({*store, account.master, account.temp, job.cancelled}, account.state, input);
        outcome.status = outcome.run.status;
        input.between();
    }, [this](const Outcome& outcome) { runFinished(outcome); });
}

void BackupEngine::runFinished(const Outcome& outcome) {
    const qint64 now = currentTime();
    m_damaged = outcome.run.damaged;
    m_waiting = outcome.run.waitingChats;
    m_losses = outcome.run.losses;
    Status status = outcome.status;
    if (status.cause == Cause::Cancelled) {
        m_schedule = {};
    } else if (!status.ok()) {
        if (status.cause == Cause::KeyMissing) m_lock = Lock::NeedsPassphrase;
        if (status.cause == Cause::KeyChanged) m_lock = Lock::Locked;
        if (status.cause == Cause::Auth && isCloud(m_info.store.kind)) m_lock = Lock::NeedsCredentials;
        m_notBefore = now + backoffMs(++m_failures);
    } else if (m_losses.isEmpty()) {
        m_failures = 0;
        m_notBefore = 0;
        m_confirmed.clear();
        m_schedule.finished(outcome.run.marks);
        m_pendingChanges = !dirtyMarks(m_account->dbPath).isEmpty() || m_info.mediaPending;
        m_progress = 1;
        emit progressChanged();
        m_notStored.clear();
        m_skippedMedia = outcome.run.skippedMedia;
        if (outcome.run.media.ok()) {
            m_mediaFailures = 0;
            m_mediaNotBefore = 0;
        } else if (outcome.run.media.cause != Cause::Cancelled) {
            m_mediaNotBefore = now + backoffMs(++m_mediaFailures);
            status = outcome.run.media;
        }
    }
    report(QStringLiteral("backup"), status);
}

QVariantList BackupEngine::suspiciousMonths() const {
    QVariantList months;
    for (const Loss& loss : m_losses)
        months.append(QVariantMap{{"month", loss.month}, {"before", loss.before}, {"after", loss.after}});
    return months;
}

StoreSettings BackupEngine::settingsFrom(const QVariantMap& config) {
    const auto text = [&config](const char* key) { return config.value(QLatin1String(key)).toString().trimmed(); };
    StoreSettings settings{text("endpoint"), text("region"), text("bucket"), text("prefix"), text("accessKey"),
                           config.value(QStringLiteral("pathStyle"), true).toBool(),
                           config.value(QStringLiteral("allowPlainHttp")).toBool()};
    const QString kind = text("kind");
    if (!kind.isEmpty()) settings.kind = kind;
    const QString folder = text("folder");
    if (!folder.isEmpty()) settings.folder = QDir::cleanPath(folder);
    return withPolicy(settings);
}

void BackupEngine::testConnection(const QVariantMap& config) {
    if (!available(QStringLiteral("test"), false)) return;
    const StoreSettings settings = settingsFrom(config);
    const QString secret = config.value(QStringLiteral("secretKey")).toString();
    start(QStringLiteral("test"), serviceUrl(settings), [settings, secret](const Job& job, Outcome& outcome) {
        const bool kept = secret.isEmpty() && settings.kind == job.account.state.store.kind;
        const auto store = job.open(settings, kept ? job.account.secret : secret);
        if (auto* s3 = dynamic_cast<S3Store*>(store.get())) {
            outcome.status = storeStatus(s3->testConnection());
            if (outcome.status.ok()) {
                const Versioning versioning = s3->versioning();
                outcome.versioning = versioning == Versioning::Enabled || versioning == Versioning::Suspended;
            }
        } else {
            QByteArray key;
            outcome.status = fetchKeyObject(*store, job.account.temp, &key);
        }
    }, [this, kind = settings.kind](const Outcome& outcome) { report(QStringLiteral("test"), outcome.status, kind); });
}

std::unique_ptr<BlobStore> BackupEngine::prepareStore(const Job& job, Outcome& outcome, StoreSettings& settings,
                                                      const QString& secret) {
    if (secret.toUtf8().size() >= kSecretSlot) {
        outcome.status = {Cause::Auth, {}};
        return {};
    }
    if (settings.kind == kStoreFolder) {
        if (!QDir::isAbsolutePath(settings.folder)) {
            outcome.status = {Cause::NoFolder, {}};
            return {};
        }
        if (!QDir(settings.folder).exists()) QDir().mkdir(settings.folder);
    }
    auto store = job.open(settings, secret);
    StoreResult result = storeSuccess();
    if (auto* s3 = dynamic_cast<S3Store*>(store.get())) {
        result = s3->testConnection();
        if (result.ok) {
            const Versioning versioning = s3->versioning();
            outcome.versioning = versioning == Versioning::Enabled || versioning == Versioning::Suspended;
        }
    } else {
        outcome.versioning = false;
        if (auto* drive = dynamic_cast<DriveStore*>(store.get())) {
            result = drive->accountName(&settings.account);
        } else if (auto* oneDrive = dynamic_cast<OneDriveStore*>(store.get())) {
            QString type;
            result = oneDrive->driveType(&type);
            settings.recycles = type == QLatin1String("personal");
        }
    }
    outcome.status = storeStatus(result);
    if (!outcome.status.ok()) return {};
    return store;
}

void BackupEngine::adoptStore(const Job& job, Outcome& outcome, const StoreSettings& settings, const QString& secret) {
    Account& account = job.account;
    account.state.configured = true;
    account.state.store = settings;
    if (isCloud(settings.kind)) {
        account.secret = account.session->refreshToken();
        keepRotatedToken(account);
    } else {
        account.secret = secret;
        account.session.reset();
    }
    if (settings.kind == kStoreFolder) SecretStore::remove(secretName(account.id));
    else outcome.keyring = saveSecret(account.id, account.secret) == SecretStore::Status::Ok;
    if (!saveState(account.directory, account.state)) outcome.status = {Cause::Local, {}};
}

void BackupEngine::connectStore(const Job& job, Outcome& outcome, const StoreSettings& settings, const QString& secret) {
    Account& account = job.account;
    StoreSettings chosen = settings;
    const auto store = prepareStore(job, outcome, chosen, secret);
    if (!store) return;
    QByteArray key;
    outcome.status = fetchKeyObject(*store, account.temp, &key);
    if (!outcome.status.ok()) return;
    if (!samePlace(account.state.store, chosen)) {
        account.state.lastSuccess = 0;
        account.state.messages = 0;
    }
    account.state.damaged.clear();
    adoptStore(job, outcome, chosen, secret);
    if (!account.master) loadDeviceKey(account.id, &account.master);
    if (account.master && !key.isEmpty() && checkKeyMaster(key, account.master) == SealResult::Ok) {
        outcome.lock = Lock::Unlocked;
    } else {
        if (!key.isEmpty()) account.master = {};
        outcome.lock = key.isEmpty() ? Lock::NeedsPassphrase : Lock::Locked;
    }
}

void BackupEngine::moveData(const Job& job, Outcome& outcome, const StoreSettings& settings, const QString& secret,
                            const std::function<void(double)>& progress) {
    Account& account = job.account;
    const auto source = job.open(account.state.store, account.secret);
    StoreSettings chosen = settings;
    const auto target = prepareStore(job, outcome, chosen, secret);
    if (!target) return;
    outcome.status = copyBackup({*source, account.master, account.temp, job.cancelled}, *target, account.state.machine,
                                progress);
    if (!outcome.status.ok()) return;
    account.state.mediaChecked = 0;
    account.state.mediaPending = true;
    adoptStore(job, outcome, chosen, secret);
}

void BackupEngine::storeSet(const Outcome& outcome) {
    if (outcome.status.ok()) {
        m_losses.clear();
        m_failures = 0;
        m_notBefore = 0;
        m_machines = 0;
        if (!m_info.lastSuccess && m_host.store && m_host.store->backupTrackingEnabled())
            m_host.store->disableBackupTracking();
        ensureTracking();
    }
    report(QStringLiteral("setup"), outcome.status, outcome.kind);
}

void BackupEngine::storeMoved(const Outcome& outcome) {
    if (outcome.status.ok()) {
        m_failures = 0;
        m_notBefore = 0;
        m_machines = 0;
    }
    report(QStringLiteral("move"), outcome.status, outcome.kind);
}

void BackupEngine::setupStore(const QVariantMap& config) {
    if (!available(QStringLiteral("setup"), false)) return;
    const StoreSettings settings = settingsFrom(config);
    if (!allowed(settings, QStringLiteral("setup"))) return;
    const QString secret = config.value(QStringLiteral("secretKey")).toString();
    start(QStringLiteral("setup"), serviceUrl(settings), [settings, secret](const Job& job, Outcome& outcome) {
        outcome.kind = settings.kind;
        const bool kept = secret.isEmpty() && settings.kind == job.account.state.store.kind;
        connectStore(job, outcome, settings, kept ? job.account.secret : secret);
    }, [this](const Outcome& outcome) { storeSet(outcome); });
}

void BackupEngine::moveStore(const QVariantMap& config) {
    if (!available(QStringLiteral("move"), true)) return;
    const StoreSettings settings = settingsFrom(config);
    if (!allowed(settings, QStringLiteral("move"))) return;
    const QString secret = config.value(QStringLiteral("secretKey")).toString();
    start(QStringLiteral("move"), serviceUrl(settings), [settings, secret, progress = progressReporter()](
                                                            const Job& job, Outcome& outcome) {
        outcome.kind = settings.kind;
        const bool kept = secret.isEmpty() && settings.kind == job.account.state.store.kind;
        moveData(job, outcome, settings, kept ? job.account.secret : secret, progress);
    }, [this](const Outcome& outcome) { storeMoved(outcome); });
}

void BackupEngine::signIn(const QString& kind, bool move) {
    const QString operation = move ? QStringLiteral("move") : QStringLiteral("setup");
    StoreSettings wanted;
    wanted.kind = kind;
    if (!available(operation, move) || !allowed(wanted, operation)) return;
    if (!isCloud(kind) || m_apps.of(kind).clientId.isEmpty()) return;
    m_operation = QStringLiteral("signin");
    m_error = {};
    auto* flow = new OAuthLoopback(m_apps.of(kind), m_host.language && m_host.language() == QLatin1String("en"), this);
    m_signIn = flow;
    connect(flow, &OAuthLoopback::finished, this, [this, flow, kind, move](OAuthLoopback::Outcome result) {
        signedIn(flow, result, kind, move);
    });
    emit changed();
    flow->start(m_browser, kSignInMs);
}

void BackupEngine::signedIn(OAuthLoopback* flow, OAuthLoopback::Outcome result, const QString& kind, bool move) {
    flow->deleteLater();
    m_signIn = nullptr;
    m_operation.clear();
    const QString operation = move ? QStringLiteral("move") : QStringLiteral("setup");
    if (result != OAuthLoopback::Outcome::Code) {
        const Cause cause = result == OAuthLoopback::Outcome::Denied     ? Cause::SignInDenied
                            : result == OAuthLoopback::Outcome::TimedOut  ? Cause::SignInTimedOut
                            : result == OAuthLoopback::Outcome::Cancelled ? Cause::Cancelled
                                                                          : Cause::SignInFailed;
        report(operation, {cause, {}}, kind);
        emit changed();
        return;
    }
    const CloudApp app = m_apps.of(kind);
    const QByteArray proxy = Network::curlProxyUrl(app.tokenUrl);
    StoreSettings settings;
    settings.kind = kind;
    start(operation, app.apiUrl, [app, proxy, settings, move, code = flow->authCode(), progress = progressReporter()](
                                     const Job& job, Outcome& outcome) {
        outcome.kind = settings.kind;
        CloudTokens tokens;
        const StoreResult exchanged = exchangeCode(app, proxy, code, job.cancelled, &tokens);
        outcome.status = storeStatus(exchanged);
        if (!exchanged.ok) return;
        job.account.session = std::make_shared<CloudSession>(app, tokens.refresh);
        job.account.session->adopt(tokens);
        StoreSettings chosen = settings;
        chosen.account = accountOfIdToken(tokens.idToken);
        if (move) moveData(job, outcome, chosen, tokens.refresh, progress);
        else connectStore(job, outcome, chosen, tokens.refresh);
    }, [this, move](const Outcome& outcome) {
        if (move) storeMoved(outcome);
        else storeSet(outcome);
    });
}

void BackupEngine::lookForFolders() {
    Network::runInBackground<QVector<SyncFolder>>(this, &findSyncFolders, [this](const QVector<SyncFolder>& found) {
        QVariantList folders;
        for (const SyncFolder& folder : found)
            folders.append(QVariantMap{{"service", folder.service}, {"path", QDir::toNativeSeparators(folder.path)}});
        if (folders == m_syncFolders) return;
        m_syncFolders = folders;
        emit changed();
    });
}

QString BackupEngine::proposedFolder(const QUrl& url) const {
    const QString chosen = QDir::cleanPath(url.toLocalFile());
    const bool named = QFileInfo(chosen).fileName() == backupFolderName();
    return QDir::toNativeSeparators(named ? chosen : QDir(chosen).filePath(backupFolderName()));
}

QString BackupEngine::folder() const {
    return QDir::toNativeSeparators(m_info.store.folder);
}

void BackupEngine::createPassphrase(const QString& passphrase) {
    if (!available(QStringLiteral("passphrase"), false) || !m_info.configured || passphrase.isEmpty()) return;
    start(QStringLiteral("passphrase"), serviceUrl(m_info.store), [passphrase, cost = m_cost](const Job& job, Outcome& outcome) {
        Account& account = job.account;
        const auto store = job.open(account.state.store, account.secret);
        if (!account.master) loadDeviceKey(account.id, &account.master);
        outcome.status = createKey(*store, account.temp, passphrase, cost, account.pending, &account.master,
                                   &outcome.recovery);
        if (outcome.status.cause == Cause::KeyExists) outcome.lock = Lock::Locked;
        if (!outcome.status.ok()) return;
        outcome.lock = Lock::Unlocked;
        outcome.keyring = saveDeviceKey(account.id, account.master) == SecretStore::Status::Ok;
    }, [this](const Outcome& outcome) {
        report(QStringLiteral("passphrase"), outcome.status);
        if (!outcome.recovery.isEmpty()) emit recoveryKeyReady(outcome.recovery);
    });
}

void BackupEngine::unlock(const QString& passphrase) {
    if (!available(QStringLiteral("unlock"), false) || !m_info.configured) return;
    start(QStringLiteral("unlock"), serviceUrl(m_info.store), [passphrase](const Job& job, Outcome& outcome) {
        Account& account = job.account;
        const auto store = job.open(account.state.store, account.secret);
        outcome.status = unlockKey(*store, account.temp, passphrase, &account.master);
        if (outcome.status.cause == Cause::KeyMissing) outcome.lock = Lock::NeedsPassphrase;
        if (!outcome.status.ok()) return;
        outcome.lock = Lock::Unlocked;
        outcome.keyring = saveDeviceKey(account.id, account.master) == SecretStore::Status::Ok;
    }, [this](const Outcome& outcome) {
        ensureTracking();
        report(QStringLiteral("unlock"), outcome.status);
    });
}

void BackupEngine::useRecoveryKey(const QString& recoveryKey) {
    if (!available(QStringLiteral("recovery"), false) || !m_info.configured) return;
    start(QStringLiteral("recovery"), serviceUrl(m_info.store), [recoveryKey](const Job& job, Outcome& outcome) {
        Account& account = job.account;
        const auto store = job.open(account.state.store, account.secret);
        outcome.status = recoverKey(*store, account.temp, recoveryKey, &account.master);
        if (!outcome.status.ok()) return;
        outcome.lock = Lock::Unlocked;
        outcome.keyring = saveDeviceKey(account.id, account.master) == SecretStore::Status::Ok;
    }, [this](const Outcome& outcome) {
        ensureTracking();
        report(QStringLiteral("recovery"), outcome.status);
    });
}

void BackupEngine::changePassphrase(const QString& passphrase) {
    if (!available(QStringLiteral("change"), true) || passphrase.isEmpty()) return;
    start(QStringLiteral("change"), serviceUrl(m_info.store), [passphrase, cost = m_cost](const Job& job, Outcome& outcome) {
        Account& account = job.account;
        const auto store = job.open(account.state.store, account.secret);
        outcome.status = changeKeyPassphrase(*store, account.temp, account.master, passphrase, cost);
    }, [this](const Outcome& outcome) { report(QStringLiteral("change"), outcome.status); });
}

void BackupEngine::backUpNow() {
    if (!available(QStringLiteral("backup"), true)) return;
    ensureTracking();
    const State now = state();
    if (now != State::Ready) {
        emit operationFinished(QStringLiteral("backup"), false,
                               now == State::Offline ? message({Cause::Offline, {}})
                               : now == State::WaitingForChats
                                   ? localized("Đang chờ tải danh sách trò chuyện ẩn.", "Waiting for the hidden chat list.")
                                   : localized("Chưa thể sao lưu lúc này.", "A backup is not possible right now."));
        return;
    }
    startRun();
}

void BackupEngine::continueBackup() {
    if (m_losses.isEmpty() || !available(QStringLiteral("backup"), true)) return;
    for (const Loss& loss : std::as_const(m_losses)) m_confirmed.insert(loss.month, loss.after);
    m_losses.clear();
    backUpNow();
}

void BackupEngine::answerDeletedChats(bool removeFromBackup) {
    if (!available(QStringLiteral("chats"), true)) return;
    start(QStringLiteral("chats"), {}, [removeFromBackup](const Job& job, Outcome& outcome) {
        Account& account = job.account;
        const QStringList deleted = deletedChats(account.dbPath);
        QSet<QString>& target = removeFromBackup ? account.state.purge : account.state.keep;
        for (const QString& id : deleted) {
            if (!account.state.keep.contains(id)) target.insert(id);
        }
        if (!saveState(account.directory, account.state)) {
            outcome.status = {Cause::Local, {}};
            return;
        }
        if (removeFromBackup) {
            const QStringList purged(account.state.purge.begin(), account.state.purge.end());
            if (!forgetDeletedChats(account.dbPath, purged)) outcome.status = {Cause::Database, {}};
        }
    }, [this](const Outcome& outcome) {
        report(QStringLiteral("chats"), outcome.status);
        if (!outcome.status.ok()) return;
        m_waiting = 0;
        if (state() == State::Ready) startRun();
    });
}

void BackupEngine::restore() {
    if (!available(QStringLiteral("restore"), true)) return;
    const State now = state();
    if (now != State::Ready && now != State::NeedsConfirmation && now != State::NotAllowed) {
        emit restoreFinished(false, 0, 0,
                             now == State::Offline ? message({Cause::Offline, {}})
                             : now == State::WaitingForChats
                                 ? localized("Đang chờ tải danh sách trò chuyện ẩn.", "Waiting for the hidden chat list.")
                                 : localized("Chưa thể khôi phục lúc này.", "A restore is not possible right now."));
        return;
    }
    const QSet<QString> hidden = m_host.hidden ? m_host.hidden() : QSet<QString>();
    const auto progress = [this, account = m_account, serve = fetcher()](double value) {
        serve();
        QMetaObject::invokeMethod(this, [this, account, value]() {
            if (account != m_account || m_operation != QLatin1String("restore") || !m_slices.isEmpty()) return;
            m_progress = value * (1 - kMergeShare);
            emit progressChanged();
        }, Qt::QueuedConnection);
    };
    m_operation = QStringLiteral("restore");
    m_progress = 0;
    m_error = {};
    emit changed();
    emit progressChanged();
    post(serviceUrl(m_info.store), [hidden, progress, rows = m_sliceRows](const Job& job, Outcome& outcome) {
        Account& account = job.account;
        const auto store = job.open(account.state.store, account.secret);
        const QJsonArray kept = keptTombstones(account.directory);
        if (!kept.isEmpty() && !addTombstones(account.dbPath, account.uid, kept)) {
            outcome.status = {Cause::Database, {}};
            return;
        }
        outcome.restored = prepareRestore({*store, account.master, account.temp, job.cancelled}, hidden, progress, rows);
        outcome.status = outcome.restored.status;
        account.state.damaged -= outcome.restored.intactObjects;
        account.state.damaged += outcome.restored.damagedObjects;
        saveState(account.directory, account.state);
    }, [this](const Outcome& outcome) {
        adopt(outcome);
        m_damaged = outcome.restored.damaged;
        m_machines = outcome.restored.machines;
        m_slices = outcome.restored.slices;
        m_sliceCount = static_cast<int>(m_slices.size());
        m_restoreAdded = 0;
        m_longestMerge = 0;
        if (outcome.status.ok()) mergeNextSlice();
        else finishRestore(outcome.status);
    });
}

void BackupEngine::mergeNextSlice() {
    if (!m_account || m_operation != QLatin1String("restore")) return;
    if (m_cancel->load()) return finishRestore({Cause::Cancelled, {}});
    if (m_slices.isEmpty()) return finishRestore({});
    if (!m_host.store->isDatabaseOpen() || m_host.store->ownerUid() != m_account->uid)
        return finishRestore({Cause::Database, {}});
    QElapsedTimer clock;
    clock.start();
    const auto merged = m_host.store->mergeFromSnapshot(m_slices.first());
    m_longestMerge = qMax(m_longestMerge, clock.elapsed());
    if (!merged.ok && !merged.busy) return finishRestore({Cause::Database, merged.error});
    if (merged.ok) {
        m_restoreAdded += merged.messagesAdded;
        m_slices.removeFirst();
        m_progress = 1 - kMergeShare * double(m_slices.size()) / double(m_sliceCount);
        emit progressChanged();
    }
    QTimer::singleShot(merged.busy ? kBusyRetryMs : kSliceGapMs, this, [this, account = m_account]() {
        if (account == m_account) mergeNextSlice();
    });
}

void BackupEngine::finishRestore(const Status& status) {
    const bool mergedSome = m_restoreAdded > 0 || (m_sliceCount > 0 && m_slices.size() < m_sliceCount);
    m_slices.clear();
    m_sliceCount = 0;
    m_operation.clear();
    cleanTemp();
    if (mergedSome && m_host.refreshViews) m_host.refreshViews();
    m_error = status.cause == Cause::Cancelled ? Status{} : status;
    m_errorRetried = false;
    if (status.cause == Cause::Auth && isCloud(m_info.store.kind)) m_lock = Lock::NeedsCredentials;
    emit changed();
    emit restoreFinished(status.ok(), m_restoreAdded, m_damaged, message(status));
    if (status.ok()) m_mediaSince = currentTime() - Schedule::kQuietMs;
}

void BackupEngine::cancel() {
    if (m_signIn) m_signIn->cancel();
    else if (busy() && m_cancel) m_cancel->store(true);
}

void BackupEngine::disconnectStore() {
    forgetStore(QStringLiteral("disconnect"), false);
}

void BackupEngine::deleteRemoteBackup(bool confirmed) {
    if (confirmed) forgetStore(QStringLiteral("delete"), true);
    else emit operationFinished(QStringLiteral("delete"), false,
                                localized("Cần xác nhận trước khi xóa.", "Confirm before deleting."));
}

void BackupEngine::forgetStore(const QString& operation, bool deleteRemote) {
    if (!available(operation, deleteRemote)) return;
    if (Policy::value(PolicyKey::kBackupRequired).toBool()) {
        emit operationFinished(operation, false, localized("Công ty yêu cầu luôn bật sao lưu.",
                                                           "Your company requires backup to stay on."));
        return;
    }
    start(operation, serviceUrl(m_info.store), [deleteRemote](const Job& job, Outcome& outcome) {
        Account& account = job.account;
        if (deleteRemote) {
            const auto store = job.open(account.state.store, account.secret);
            outcome.status = deleteMachine({*store, account.master, account.temp, job.cancelled}, account.state,
                                           account.directory);
            if (!outcome.status.ok()) return;
        }
        account.state.configured = false;
        account.state.store = {};
        account.state.lastSuccess = 0;
        account.state.messages = 0;
        account.state.nextExpiry = 0;
        account.state.collectPending = false;
        if (!saveState(account.directory, account.state)) {
            outcome.status = {Cause::Local, {}};
            return;
        }
        SecretStore::remove(secretName(account.id));
        removeDeviceKey(account.id);
        account.master = {};
        account.secret.clear();
        account.session.reset();
        outcome.lock = Lock::Locked;
        outcome.versioning = false;
    }, [this, operation](const Outcome& outcome) {
        if (outcome.status.ok()) {
            if (m_host.store && m_host.store->isDatabaseOpen()) m_host.store->disableBackupTracking();
            m_losses.clear();
            m_waiting = 0;
            m_pendingChanges = false;
            m_machines = 0;
            m_schedule = {};
        }
        report(operation, outcome.status);
    });
}

std::function<void()> BackupEngine::fetcher() {
    if (!m_fetchQueue) m_fetchQueue = std::make_shared<FetchQueue>();
    const QUrl service = serviceUrl(m_info.store);
    const QByteArray proxy = service.isEmpty() ? QByteArray() : Network::curlProxyUrl(service);
    const QString temp = fetchDirectory();
    return [this, account = m_account, queue = m_fetchQueue, factory = m_factory, apps = m_apps, proxy, temp]() {
        std::unique_ptr<BlobStore> store;
        const std::function<bool()> cancelled = [account]() { return account->gone.load(); };
        QStringList urls;
        QHash<QString, MediaMessage> messages;
        while (!cancelled()) {
            if (urls.isEmpty()) {
                {
                    const QMutexLocker lock(&queue->mutex);
                    urls = std::exchange(queue->urls, {});
                }
                if (urls.isEmpty()) break;
                messages = messagesWithMedia(account->dbPath, indexPath(account->directory), urls);
            }
            const QString url = urls.takeFirst();
            const auto message = messages.constFind(url);
            const std::optional<MediaMessage> found =
                message == messages.constEnd() ? std::nullopt : std::optional<MediaMessage>(*message);
            Status status{Cause::NothingFound, {}};
            QString plain;
            if (found && account->master && makePrivateDir(temp)) {
                if (!store)
                    store = openFor(*account, account->state.store, account->secret, apps, proxy, factory, cancelled);
                plain = QDir(temp).filePath(randomObjectName());
                status = downloadSealed({*store, account->master, temp, cancelled}, ObjectKind::Media,
                                        mediaObjectName(account->master, Offline::MediaArchive::urlHashOf(url)), plain);
            }
            const bool absent = status.cause == Cause::NothingFound || status.cause == Cause::Damaged;
            QMetaObject::invokeMethod(this, [this, account, url, found, absent, ok = status.ok(), plain]() {
                if (account != m_account) return;
                if (absent) m_notStored.insert(url);
                fetched(url, ok ? plain : QString(), found);
                QFile::remove(plain);
            }, Qt::QueuedConnection);
        }
    };
}

void BackupEngine::fetchMedia(const QString& url, std::function<void(const QString& localPath)> done) {
    const bool possible = m_account && m_info.configured && m_lock == Lock::Unlocked && m_host.archive
        && m_host.archive->accountHash() == m_account->id && (!m_host.online || m_host.online())
        && !url.isEmpty() && !m_notStored.contains(url);
    if (!possible) {
        if (done) done({});
        return;
    }
    auto waiting = m_fetching.find(url);
    const bool queued = waiting != m_fetching.end();
    if (!queued) waiting = m_fetching.insert(url, {});
    if (done) waiting->append(std::move(done));
    if (queued) return;
    const std::function<void()> serve = fetcher();
    {
        const QMutexLocker lock(&m_fetchQueue->mutex);
        m_fetchQueue->urls.append(url);
    }
    QMetaObject::invokeMethod(m_worker, serve, Qt::QueuedConnection);
}

void BackupEngine::fetched(const QString& url, const QString& plainPath, const std::optional<MediaMessage>& message) {
    QString restored;
    if (!plainPath.isEmpty() && message && m_host.archive && m_host.archive->accountHash() == m_account->id) {
        restored = m_host.archive->restoreFile(url, plainPath, message->convId, message->msgId, message->cliMsgId,
                                               message->kind, message->fileName, message->ts);
    }
    for (const auto& done : m_fetching.take(url)) done(restored);
}

void BackupEngine::mediaArchived() {
    if (m_account && m_info.configured && !m_mediaSince) m_mediaSince = currentTime();
}

bool BackupEngine::mediaStored(const QString& urlHash) const {
    if (!m_account || busy()) return false;
    if (!m_info.configured) return true;
    const Db::Database index = Db::Database::open(indexPath(m_account->directory), Db::OpenMode::ReadOnly, 1000);
    Db::Query q(index);
    q.prepare(QStringLiteral("SELECT 1 FROM media_present WHERE hash = ?1;"));
    q.bindText(1, urlHash);
    return q.exec() && q.next();
}

QString BackupEngine::localized(const char* vi, const char* en) const {
    return QString::fromUtf8(m_host.language && m_host.language() == QLatin1String("en") ? en : vi);
}

QString BackupEngine::lastError() const {
    return m_error.ok() ? QString() : message(m_error, m_errorRetried);
}

QString BackupEngine::message(const Status& status, bool retried, const QString& kind) const {
    const QString place = kind.isEmpty() ? m_info.store.kind : kind;
    const bool folder = place == kStoreFolder;
    switch (status.cause) {
    case Cause::None: return {};
    case Cause::Cancelled: return localized("Đã hủy.", "Cancelled.");
    case Cause::Offline:
        return folder && !status.detail.isEmpty()
                   ? localized("Không đọc được tệp trong thư mục sao lưu. Nếu tệp chỉ có trên mạng, hãy mở OneDrive hoặc "
                               "Google Drive và kiểm tra mạng.",
                               "Cannot read a file in the backup folder. If it is only online, open OneDrive or Google "
                               "Drive and check your network.")
                   : localized("Không kết nối được tới kho lưu trữ. Hãy kiểm tra mạng.",
                               "Cannot reach the storage. Check your network.");
    case Cause::Auth:
        return isCloud(place) ? localized("Phiên đăng nhập đã hết hạn hoặc bị gỡ quyền. Hãy đăng nhập lại.",
                                          "The sign-in expired or access was removed. Sign in again.")
                              : localized("Kho lưu trữ từ chối đăng nhập. Hãy kiểm tra khóa truy cập và khóa bí mật.",
                                          "The storage refused the sign-in. Check the access key and the secret key.");
    case Cause::ClockSkew: return localized("Đồng hồ máy bị sai. Hãy chỉnh lại ngày giờ.",
                                            "This computer's clock is wrong. Correct the date and time.");
    case Cause::Quota:
        return folder ? localized("Ổ đĩa chứa thư mục sao lưu đã đầy.", "The disk that holds the backup folder is full.")
                      : localized("Kho lưu trữ đã đầy.", "The storage is full.");
    case Cause::NoBucket: return localized("Không tìm thấy bucket.", "The bucket does not exist.");
    case Cause::Store:
        return retried ? localized("Kho lưu trữ báo lỗi. Sẽ thử lại sau.", "The storage reported an error. It will be retried.")
                       : localized("Kho lưu trữ báo lỗi.", "The storage reported an error.");
    case Cause::Local: return localized("Không ghi được tệp trên máy. Hãy kiểm tra dung lượng đĩa.",
                                        "Cannot write files on this computer. Check the free disk space.");
    case Cause::Database: return localized("Không đọc được tin nhắn trên máy.", "Cannot read the messages on this computer.");
    case Cause::KeyMissing: return localized("Kho lưu trữ không còn khóa của bản sao lưu. Hãy tạo cụm mật khẩu mới.",
                                             "The storage no longer has the backup key. Create a new passphrase.");
    case Cause::KeyChanged: return localized("Khóa trên kho đã đổi. Hãy mở khóa lại.",
                                             "The key in the storage has changed. Unlock again.");
    case Cause::KeyExists: return localized("Kho đã có bản sao lưu. Hãy nhập cụm mật khẩu đã dùng để mở.",
                                            "The storage already has a backup. Unlock it with the passphrase used for it.");
    case Cause::KeyLost:
        return folder ? localized("Chưa mở được bản sao lưu ở đó. Nếu máy khác vừa ghi vào, hãy đợi thư mục đồng bộ xong "
                                  "rồi thử lại, hoặc chọn thư mục khác.",
                                  "The backup there cannot be opened yet. If another computer just wrote to it, wait for the "
                                  "folder to finish syncing, or choose another folder.")
                      : localized("Bản sao lưu ở đó không còn mở được nữa. Hãy chọn thư mục khác.",
                                  "The backup there cannot be opened any more. Choose another folder.");
    case Cause::WrongSecret: return localized("Sai cụm mật khẩu hoặc khóa khôi phục.", "Wrong passphrase or recovery key.");
    case Cause::Damaged: return localized("Bản sao lưu bị hỏng.", "The backup is damaged.");
    case Cause::ManifestUnreadable:
        return localized("Không đọc được danh sách bản sao lưu nên chưa ghi gì thêm.",
                         "The backup list cannot be read, so nothing was written.");
    case Cause::NewerFormat: return localized("Bản sao lưu được tạo bởi phiên bản mới hơn. Hãy cập nhật ứng dụng.",
                                              "The backup was made by a newer version. Update the app.");
    case Cause::Conflict: return localized("Một bản cài đặt khác đang dùng chung dữ liệu sao lưu này.",
                                           "Another installation is using the same backup data.");
    case Cause::NothingFound: return localized("Không tìm thấy bản sao lưu nào.", "No backup was found.");
    case Cause::NoFolder:
        return localized("Không tìm thấy thư mục sao lưu. Hãy cắm lại ổ hoặc mở OneDrive, Google Drive rồi thử lại.",
                         "The backup folder cannot be found. Reconnect the drive or open OneDrive or Google Drive, then try "
                         "again.");
    case Cause::ReadOnly:
        return localized("Không ghi được vào thư mục sao lưu. Thư mục hoặc ổ đĩa chỉ cho đọc.",
                         "The backup folder cannot be written to. The folder or drive is read-only.");
    case Cause::OtherBackup:
        return localized("Nơi mới đã có một bản sao lưu khác. Hãy chọn nơi khác.",
                         "The new place already holds a different backup. Choose another place.");
    case Cause::SignInDenied:
        return localized("Bạn chưa cấp quyền nên chưa đăng nhập được.", "Access was not granted, so sign-in did not finish.");
    case Cause::SignInTimedOut:
        return localized("Hết thời gian chờ đăng nhập trên trình duyệt.", "Timed out waiting for the browser sign-in.");
    case Cause::SignInFailed: return localized("Không đăng nhập được. Hãy thử lại.", "Sign-in failed. Try again.");
    }
    return {};
}

}
