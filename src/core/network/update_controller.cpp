#include "update_controller.h"

#include "endpoint_switch.h"
#include "safe_network_access_manager.h"
#include "fs/file_utils.h"
#include "platform/account_profiles.h"
#include "platform/app_settings.h"
#include "platform/policy.h"
#include "platform/risk_notice.h"
#include "models/text_fold.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSysInfo>
#include <QThreadPool>
#include <QTimeZone>
#include <QTimer>
#include <QVersionNumber>

#include <memory>

namespace Zalos::Core::Network {

namespace {

constexpr int kMaxRedirectHops = 5;
constexpr int kManifestTimeoutMs = 30000;
constexpr int kPackageTimeoutMs = 120000;

QString buildArch() {
    const QString arch = QSysInfo::buildCpuArchitecture();
    return arch == QLatin1String("arm64") ? QStringLiteral("aarch64") : arch;
}

QDateTime serverDate(const QByteArray& header) {
    QDateTime date = QLocale::c().toDateTime(QString::fromLatin1(header),
                                             QStringLiteral("ddd, dd MMM yyyy HH:mm:ss 'GMT'"));
    date.setTimeZone(QTimeZone::UTC);
    return date;
}

}

UpdateConfig UpdateConfig::fromBuild() {
    UpdateConfig config;
    config.publicKey = QByteArray::fromBase64(QByteArrayLiteral(NOZA_UPDATE_PUBLIC_KEY));
    config.manifestUrl = QUrl(QStringLiteral(NOZA_UPDATE_MANIFEST_URL));
    config.currentVersion = QStringLiteral(ZALOS_APP_VERSION);
    if (config.publicKey.isEmpty() || config.manifestUrl.isEmpty()) return config;
    config.directory = Platform::prepareUpdateDirectory(
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    config.appImagePath = Fs::FileUtils::trustedAppImagePath();
#ifdef Q_OS_MACOS
    config.macBundlePath = Platform::macAppBundlePath(QCoreApplication::applicationFilePath());
#endif
    config.elevator = QStandardPaths::findExecutable(QStringLiteral("pkexec"));
    return config;
}

UpdateController::UpdateController(std::function<QString(const QString&, const QString&)> tr, QObject* parent)
    : UpdateController(std::move(tr), UpdateConfig::fromBuild(), parent) {}

UpdateController::UpdateController(std::function<QString(const QString&, const QString&)> tr, UpdateConfig config,
                                   QObject* parent)
    : QObject(parent), m_tr(std::move(tr)), m_config(std::move(config)), m_packageKind(m_config.packageKind) {
    if (!updatesEnabled()) return;
    m_nam = new SafeNetworkAccessManager(this);
    loadStoredManifest();
    m_updateAvailable = storedUpdateUsable();
    if (m_updateAvailable) m_state = State::Available;

    const QString lastRun = Platform::AppSettings::value(QStringLiteral("updates/lastRunVersion")).toString();
    Platform::AppSettings::setValue(QStringLiteral("updates/lastRunVersion"), m_config.currentVersion);
    if (m_manifest && !m_manifest->page.isEmpty() && m_manifest->version == m_config.currentVersion)
        m_whatsNewVersion = whatsNewFor(lastRun, m_config.currentVersion);

    if (!m_packageKind) m_packageKind = Platform::fastRuntimePackageKind();
    if (!m_packageKind) {
        const QPointer<UpdateController> guard(this);
        QThreadPool::globalInstance()->start([guard]() {
            const Platform::PackageKind kind = Platform::probeRuntimePackageKind();
            QObject* app = QCoreApplication::instance();
            if (!app) return;
            QMetaObject::invokeMethod(app, [guard, kind]() {
                if (!guard) return;
                guard->m_packageKind = kind;
                emit guard->updateCheckChanged();
                if (guard->m_autoCheckCompleted) guard->handleUpdateFound();
            }, Qt::QueuedConnection);
        });
    }

    m_timer = new QTimer(this);
    m_timer->setInterval(30 * 60 * 1000);
    connect(m_timer, &QTimer::timeout, this, [this]() { maybeAutoCheckUpdates(false); });
    Platform::RiskNotice::instance()->whenAccepted(this, [this]() {
        m_timer->start();
        QTimer::singleShot(20000, this, [this]() { maybeAutoCheckUpdates(true); });
    });
}

bool UpdateController::updatesEnabled() const {
    return !m_config.publicKey.isEmpty() && !m_config.directory.isEmpty()
           && isAllowedUpdateUrl(m_config.manifestUrl, m_config.allowLoopbackHttp);
}

QString UpdateController::L(const QString& vi, const QString& en) const {
    return m_tr ? m_tr(vi, en) : vi;
}

qint64 UpdateController::now() const {
    return m_config.now ? m_config.now() : QDateTime::currentSecsSinceEpoch();
}

QString UpdateController::manifestPath() const {
    return QDir(m_config.directory).filePath(QStringLiteral("manifest.signed"));
}

void UpdateController::loadStoredManifest() {
    QFile file(manifestPath());
    if (!file.open(QIODevice::ReadOnly)) return;
    const QByteArray stored = file.read(kUpdateSignatureSize + kUpdateManifestLimit + 1);
    UpdateManifest manifest;
    if (readUpdateManifest(stored.mid(kUpdateSignatureSize), stored.left(kUpdateSignatureSize), m_config.publicKey,
                           &manifest) != UpdateError::None) {
        qWarning("stored update manifest ignored: not valid for this build");
        return;
    }
    m_manifest = manifest;
    m_signedManifest = stored;
}

bool UpdateController::storedUpdateUsable() const {
    return m_manifest && m_manifest->expires > now() && offers(*m_manifest);
}

bool UpdateController::updateHeld(const QString& latest, bool disabled, const QString& pinned, int delayDays,
                                  qint64 seenAtSec, qint64 nowSec) {
    if (disabled) return true;
    if (!pinned.isEmpty() && compareVersions(latest, pinned) > 0) return true;
    return delayDays > 0 && nowSec - seenAtSec < qint64(delayDays) * 24 * 3600;
}

bool UpdateController::offers(const UpdateManifest& manifest) const {
    using Platform::Policy;
    namespace Key = Platform::PolicyKey;
    if (compareVersions(manifest.version, m_config.currentVersion) <= 0) return false;
    const Platform::AppSettings::Scope settings;
    const bool seen = settings.value(QStringLiteral("updates/seenVersion")).toString() == manifest.version;
    const qint64 seenAt = seen ? settings.value(QStringLiteral("updates/seenAt")).toLongLong() : now();
    return !updateHeld(manifest.version, Policy::value(Key::kUpdatesDisabled).toBool(),
                       Policy::value(Key::kUpdatePinnedVersion).toString(),
                       Policy::value(Key::kUpdateDelayDays).toInt(), seenAt, now());
}

void UpdateController::bindEndpointSwitch(EndpointSwitch* endpoints) {
    m_endpoints = endpoints;
    applyEndpoints();
}

void UpdateController::applyEndpoints() {
    if (!m_endpoints || !m_manifest) return;
    m_endpoints->setDisabled(Platform::AppSettings::value(QStringLiteral("api/disabledEndpoints")).toStringList()
                             + m_manifest->disabledEndpoints);
}

QString UpdateController::packageKind() const {
    return m_packageKind ? Platform::packageKindKey(*m_packageKind) : QString();
}

bool UpdateController::inAppUpdateSupported() const {
    return updatesEnabled() && !updateManagedByStore()
           && (m_packageKind == Platform::PackageKind::AppImage || m_packageKind == Platform::PackageKind::Deb
               || m_packageKind == Platform::PackageKind::Rpm
               || m_packageKind == Platform::PackageKind::WindowsSetup
               || m_packageKind == Platform::PackageKind::MacAppBundle);
}

const UpdateFile* UpdateController::packageFile() const {
    if (!m_manifest) return nullptr;
    const QString kind = packageKind();
    const QString arch = buildArch();
    for (const UpdateFile& file : m_manifest->files) {
        if (file.kind == kind && file.arch == arch) return &file;
    }
    return nullptr;
}

bool UpdateController::canInAppUpdate() const {
    return m_updateAvailable && inAppUpdateSupported() && packageFile()
           && (m_packageKind != Platform::PackageKind::AppImage || !m_config.appImagePath.isEmpty())
           && (m_packageKind != Platform::PackageKind::MacAppBundle || !m_config.macBundlePath.isEmpty());
}

bool UpdateController::updateRequired() const {
    return m_updateAvailable && compareVersions(m_config.currentVersion, m_manifest->minimumVersion) < 0;
}

QString UpdateController::latestVersion() const {
    return m_updateAvailable ? m_manifest->version : QString();
}

QString UpdateController::updateUrl() const {
    return m_updateAvailable ? m_manifest->page.toString() : QString();
}

QString UpdateController::updateNotes() const {
    return m_updateAvailable ? releaseNotesText(L(m_manifest->notesVi, m_manifest->notesEn)) : QString();
}

QString UpdateController::updateStatus() const {
    if (!updatesEnabled())
        return L("Bản này không tự kiểm tra bản cập nhật.", "This version doesn't check for updates.");
    if (Platform::Policy::value(Platform::PolicyKey::kUpdatesDisabled).toBool())
        return L("Tổ chức của bạn đã tắt cập nhật Noza.", "Your organisation has turned off Noza updates.");
    switch (m_state) {
    case State::Checking:
        return L("Đang kiểm tra bản cập nhật...", "Checking for updates...");
    case State::CheckFailed:
        if (m_error == UpdateError::Network && m_manualCheck)
            return L("Không thể kiểm tra cập nhật. Kiểm tra kết nối mạng rồi thử lại.",
                     "Unable to check for updates. Check your connection and try again.");
        if (m_error == UpdateError::Network)
            return L("Không kiểm tra được bản cập nhật. Noza sẽ tự thử lại sau.",
                     "Couldn't check for updates. Noza will try again later.");
        if (m_error == UpdateError::Expired)
            return L("Thông tin cập nhật đã quá hạn. Hãy xem lại ngày giờ trên máy.",
                     "The update information is out of date. Check your computer's date and time.");
        if (m_error == UpdateError::Storage)
            return L("Không lưu được thông tin cập nhật. Hãy xem lại dung lượng trống.",
                     "Couldn't save the update information. Check your free disk space.");
        return L("Thông tin cập nhật không đáng tin nên đã được bỏ qua.",
                 "The update information couldn't be trusted, so it was ignored.");
    case State::Available:
        return L("Đã có phiên bản mới: ", "New version available: ") + latestVersion();
    case State::UpToDate:
        return L("Bạn đang dùng phiên bản mới nhất (v", "You are on the latest version (v")
               + m_config.currentVersion + QStringLiteral(").");
    case State::Held:
        return L("Tổ chức của bạn đang giữ Noza ở phiên bản này.",
                 "Your organisation is keeping Noza on this version.");
    case State::Downloading:
        return L("Đang tải bản cập nhật (%1%)...", "Downloading update (%1%)...")
            .arg(qRound(m_updateProgress * 100.0));
    case State::Verifying:
        return L("Đang kiểm tra tệp cập nhật...", "Checking the update file...");
    case State::Installing:
        return L("Đang cài đặt bản cập nhật...", "Installing update...");
    case State::ReadyToInstall:
        return L("Đã tải xong bản cập nhật. Noza sẽ đóng lại để cài rồi tự mở lại.",
                 "The update is ready. Noza will close, install it and open again.");
    case State::InstalledRestartRequired:
        return L("Đã cập nhật xong. Khởi động lại Noza để dùng phiên bản mới.",
                 "Update installed. Restart Noza to use the new version.");
    case State::DownloadFailed:
        return L("Tải bản cập nhật không thành công. Hãy thử lại.", "The update didn't download. Please try again.");
    case State::VerifyFailed:
        return L("Tệp tải về không đúng với bản phát hành. Đã hủy cập nhật để an toàn.",
                 "The downloaded file doesn't match the release. The update was cancelled for safety.");
    case State::InstallFailed:
        return L("Không tự cài được bản cập nhật. Tệp đã tải nằm ở: ",
                 "Couldn't install the update. The downloaded file is at: ") + m_savedPath;
    case State::SavedToDownloads:
        return L("Không ghi được vào thư mục chứa Noza. Bản mới đã tải về: ",
                 "Noza's folder is read-only. The new version was saved to: ") + m_savedPath;
    case State::Idle:
        break;
    }
    return QString();
}

QString UpdateController::lastUpdateCheckText() const {
    const qint64 last = qMax(Platform::AppSettings::value(QStringLiteral("settings/updateLastCheck"), 0).toLongLong(),
                             Platform::AppSettings::value(QStringLiteral("updates/lastManualCheck"), 0).toLongLong());
    if (!updatesEnabled() || last <= 0) return QString();
    return L("Lần kiểm tra gần nhất: ", "Last checked: ")
           + QDateTime::fromSecsSinceEpoch(last).toString(QStringLiteral("HH:mm dd/MM/yyyy"));
}

void UpdateController::fetch(const QUrl& url, qint64 limit, int stallMs, int hop, Sink sink, Done done) {
    if (!isAllowedUpdateUrl(url, m_config.allowLoopbackHttp)) {
        done(UpdateError::Url, {});
        return;
    }
    QNetworkRequest request(url);
    request.setTransferTimeout(stallMs);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setRawHeader("User-Agent", "Mozilla/5.0");
    request.setRawHeader("Accept-Language", "en");
    QNetworkReply* reply = m_nam->get(request);

    struct Progress {
        qint64 received{0};
        UpdateError error{UpdateError::None};
    };
    auto progress = std::make_shared<Progress>();
    const auto drain = [reply, progress, limit, sink]() {
        const QByteArray chunk = reply->readAll();
        if (chunk.isEmpty() || progress->error != UpdateError::None
            || reply->attribute(QNetworkRequest::RedirectionTargetAttribute).isValid()) {
            return;
        }
        progress->received += chunk.size();
        if (progress->received > limit) progress->error = UpdateError::TooLarge;
        else if (!sink(chunk)) progress->error = UpdateError::Storage;
        if (progress->error != UpdateError::None) reply->abort();
    };
    connect(reply, &QNetworkReply::readyRead, this, drain);
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, progress, drain, url, limit, stallMs, hop, sink, done]() {
        drain();
        reply->deleteLater();
        const QVariant location = reply->attribute(QNetworkRequest::RedirectionTargetAttribute);
        if (progress->error != UpdateError::None) done(progress->error, {});
        else if (reply->error() != QNetworkReply::NoError) done(UpdateError::Network, {});
        else if (!location.isValid()) done(UpdateError::None, serverDate(reply->rawHeader("Date")));
        else if (hop >= kMaxRedirectHops) done(UpdateError::Network, {});
        else fetch(url.resolved(location.toUrl()), limit, stallMs, hop + 1, sink, done);
    });
}

void UpdateController::checkForUpdates() {
    startCheck(false);
}

void UpdateController::checkForUpdatesNow() {
    if (updateManagedByStore() || Platform::Policy::value(Platform::PolicyKey::kUpdatesDisabled).toBool()) return;
    startCheck(true);
}

void UpdateController::startCheck(bool manual) {
    if (!updatesEnabled() || m_checking || m_updatingApp || updateInstalledRestartRequired() || updateReadyToInstall())
        return;
    m_manualCheck = manual;
    m_checking = true;
    m_updateProgress = 0.0;
    m_savedPath.clear();
    m_error = UpdateError::None;
    m_state = State::Checking;
    emit updateCheckChanged();

    auto body = std::make_shared<QByteArray>();
    auto signature = std::make_shared<QByteArray>();
    const auto into = [](std::shared_ptr<QByteArray> target) {
        return [target](const QByteArray& chunk) {
            target->append(chunk);
            return true;
        };
    };
    fetch(m_config.manifestUrl, kUpdateManifestLimit, kManifestTimeoutMs, 0, into(body),
          [this, body, signature, into](UpdateError error, const QDateTime& serverTime) {
        if (error != UpdateError::None) {
            finishCheck(error);
            return;
        }
        QUrl signatureUrl = m_config.manifestUrl;
        signatureUrl.setPath(signatureUrl.path() + QStringLiteral(".sig"));
        fetch(signatureUrl, kUpdateSignatureSize, kManifestTimeoutMs, 0, into(signature),
              [this, body, signature, serverTime](UpdateError signatureError, const QDateTime&) {
            finishCheck(signatureError != UpdateError::None ? signatureError
                                                            : acceptManifest(*body, *signature, serverTime));
        });
    });
}

UpdateError UpdateController::acceptManifest(const QByteArray& body, const QByteArray& signature,
                                             const QDateTime& serverTime) {
    UpdateManifest manifest;
    const UpdateError error = readUpdateManifest(body, signature, m_config.publicKey, &manifest);
    if (error != UpdateError::None) return error;
    const qint64 latestKnownTime = serverTime.isValid() ? qMax(now(), serverTime.toSecsSinceEpoch()) : now();
    if (manifest.expires <= latestKnownTime) return UpdateError::Expired;
    const QByteArray signedManifest = signature + body;
    if (m_manifest && (manifest.sequence < m_manifest->sequence
                       || (manifest.sequence == m_manifest->sequence && signedManifest != m_signedManifest))) {
        return UpdateError::Rollback;
    }
    QSaveFile file(manifestPath());
    if (!file.open(QIODevice::WriteOnly) || file.write(signedManifest) != signedManifest.size() || !file.commit())
        return UpdateError::Storage;
    m_manifest = manifest;
    m_signedManifest = signedManifest;
    return UpdateError::None;
}

void UpdateController::finishCheck(UpdateError error) {
    m_checking = false;
    m_error = error;
    if (error != UpdateError::None) {
        m_updateAvailable = storedUpdateUsable();
        m_state = State::CheckFailed;
        emit updateCheckChanged();
        return;
    }
    // A user request should neither postpone the next scheduled check nor start an install.
    m_autoCheckCompleted = !m_manualCheck;
    if (m_manualCheck) {
        Platform::AppSettings::setValue(QStringLiteral("updates/lastManualCheck"), now());
    } else {
        Platform::AppSettings::setValue(QStringLiteral("settings/updateLastCheck"), now());
        Platform::AppSettings::setValue(QStringLiteral("updates/checkedVersion"), m_config.currentVersion);
    }
    applyEndpoints();
    if (Platform::AppSettings::value(QStringLiteral("updates/seenVersion")).toString() != m_manifest->version) {
        Platform::AppSettings::setValue(QStringLiteral("updates/seenVersion"), m_manifest->version);
        Platform::AppSettings::setValue(QStringLiteral("updates/seenAt"), now());
    }
    m_updateAvailable = offers(*m_manifest);
    if (m_updateAvailable) m_state = State::Available;
    else if (compareVersions(m_manifest->version, m_config.currentVersion) > 0) m_state = State::Held;
    else m_state = State::UpToDate;
    emit updateCheckChanged();
    if (m_autoCheckCompleted) handleUpdateFound();
}

int UpdateController::compareVersions(const QString& a, const QString& b) {
    auto clean = [](const QString& s) {
        QString t = s.trimmed();
        if (t.startsWith(QLatin1Char('v'), Qt::CaseInsensitive)) t = t.mid(1);
        const int dash = t.indexOf(QLatin1Char('-'));
        if (dash >= 0) t.truncate(dash);
        return QVersionNumber::fromString(t);
    };
    return QVersionNumber::compare(clean(a), clean(b));
}

bool UpdateController::updateCheckDue(qint64 nowSec, qint64 lastSec, int hours, bool atStartup) {
    if (hours <= 0) return false;
    if (hours == 1) return atStartup;
    return lastSec <= 0 || lastSec > nowSec || nowSec - lastSec >= qint64(hours) * 3600;
}

void UpdateController::maybeAutoCheckUpdates(bool atStartup) {
    if (auto* accounts = Platform::AccountProfiles::s_instance; accounts && !accounts->leadsUpdates()) return;
    const Platform::AppSettings::Scope settings;
    const bool sameVersion = settings.value(QStringLiteral("updates/checkedVersion")).toString() == m_config.currentVersion;
    const qint64 last = sameVersion ? settings.value(QStringLiteral("settings/updateLastCheck"), 0).toLongLong() : 0;
    if (updateCheckDue(now(), last, updateCheckHours(), atStartup)) checkForUpdates();
}

int UpdateController::updateCheckHours() const {
    return Platform::AppSettings::value(QStringLiteral("settings/updateCheckHours"), 24).toInt();
}

void UpdateController::setUpdateCheckHours(int hours) {
    if (hours != 0 && hours != 1 && hours != 24 && hours != 168) return;
    if (hours == updateCheckHours()) return;
    Platform::AppSettings::setValue(QStringLiteral("settings/updateCheckHours"), hours);
    emit settingsChanged();
    maybeAutoCheckUpdates(false);
}

bool UpdateController::autoInstallUpdates() const {
    return Platform::AppSettings::value(QStringLiteral("settings/autoInstallUpdates"), false).toBool();
}

void UpdateController::setAutoInstallUpdates(bool on) {
    if (on == autoInstallUpdates()) return;
    Platform::AppSettings::setValue(QStringLiteral("settings/autoInstallUpdates"), on);
    emit settingsChanged();
    if (on) handleUpdateFound();
}

bool UpdateController::updateManagedByStore() {
    return qEnvironmentVariableIsSet("SNAP") || qEnvironmentVariableIsSet("FLATPAK_ID");
}

bool UpdateController::updateBannerDue(bool available, bool busy, bool storeManaged, const QString& latest,
                                 const QString& dismissedVersion, qint64 dismissedAtSec, qint64 nowSec) {
    if (storeManaged) return false;
    if (busy) return true;
    if (!available || latest.isEmpty()) return false;
    return dismissedVersion != latest || nowSec - dismissedAtSec >= 3 * 24 * 3600;
}

QString UpdateController::whatsNewFor(const QString& lastRunVersion, const QString& currentVersion) {
    if (lastRunVersion.trimmed().isEmpty() || currentVersion.trimmed().isEmpty()) return QString();
    return compareVersions(currentVersion, lastRunVersion) > 0 ? currentVersion : QString();
}

bool UpdateController::updateFailed() const {
    return m_state == State::DownloadFailed || m_state == State::VerifyFailed || m_state == State::InstallFailed
           || m_state == State::SavedToDownloads;
}

bool UpdateController::updateBannerVisible() const {
    if (updateRequired() && !updateManagedByStore()) return true;
    const Platform::AppSettings::Scope settings;
    return updateBannerDue(m_updateAvailable,
                           m_updatingApp || updateInstalledRestartRequired() || updateReadyToInstall(), updateManagedByStore(),
                           latestVersion(), settings.value(QStringLiteral("settings/updateDismissedVersion")).toString(),
                           settings.value(QStringLiteral("settings/updateDismissedAt"), 0).toLongLong(), now());
}

void UpdateController::dismissUpdateBanner() {
    if (!m_updateAvailable) return;
    Platform::AppSettings::Scope settings;
    settings.setValue(QStringLiteral("settings/updateDismissedVersion"), latestVersion());
    settings.setValue(QStringLiteral("settings/updateDismissedAt"), now());
    emit updateCheckChanged();
}

QString UpdateController::whatsNewUrl() const {
    return m_whatsNewVersion.isEmpty() ? QString() : m_manifest->page.toString();
}

void UpdateController::dismissWhatsNew() {
    if (m_whatsNewVersion.isEmpty()) return;
    m_whatsNewVersion.clear();
    emit updateCheckChanged();
}

void UpdateController::handleUpdateFound() {
    if (autoInstallUpdates() && !updateInstalledRestartRequired()) installAvailableUpdate();
}

void UpdateController::installAvailableUpdate() {
    if (m_updatingApp || m_checking || updateReadyToInstall() || !canInAppUpdate()) return;
    if (m_manifest->expires <= now()) {
        m_updateAvailable = false;
        m_error = UpdateError::Expired;
        m_state = State::CheckFailed;
        emit updateCheckChanged();
        return;
    }

    const UpdateFile file = *packageFile();
    const QString path = Platform::updateFilePath(m_config.directory, file.url.fileName());
    auto out = std::make_shared<QFile>(path + QStringLiteral(".part"));
    m_updatingApp = true;
    m_updateProgress = 0.0;
    m_savedPath.clear();
    m_error = UpdateError::None;
    m_state = State::Downloading;
    if (path.isEmpty()) {
        finishInstall(State::DownloadFailed, UpdateError::Url);
        return;
    }
    if (!out->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        finishInstall(State::DownloadFailed, UpdateError::Storage);
        return;
    }
    emit updateCheckChanged();

    const auto write = [this, out, size = file.size](const QByteArray& chunk) {
        if (out->write(chunk) != chunk.size()) return false;
        const qreal next = qBound(0.0, qreal(out->pos()) / qreal(size), 1.0);
        if (next - m_updateProgress >= 0.02 || next >= 1.0) {
            m_updateProgress = next;
            emit updateCheckChanged();
        }
        return true;
    };
    fetch(file.url, file.size, kPackageTimeoutMs, 0, write,
          [this, out, path, file](UpdateError error, const QDateTime&) {
        if (error == UpdateError::None && !out->flush()) error = UpdateError::Storage;
        out->close();
        if (error == UpdateError::TooLarge || (error == UpdateError::None && out->size() != file.size))
            error = UpdateError::Size;
        if (error == UpdateError::None) {
            QFile::remove(path);
            if (!out->rename(path)) error = UpdateError::Storage;
        }
        if (error != UpdateError::None) {
            out->remove();
            finishInstall(State::DownloadFailed, error);
            return;
        }
        verifyAndInstall(path, file);
    });
}

void UpdateController::verifyAndInstall(const QString& path, const UpdateFile& file) {
    m_state = State::Verifying;
    emit updateCheckChanged();
    const QPointer<UpdateController> guard(this);
    QThreadPool::globalInstance()->start([guard, path, file]() {
        const bool verified = Platform::verifyFileSha256(path, file.sha256);
        if (!verified) QFile::remove(path);
        QObject* app = QCoreApplication::instance();
        if (!app) return;
        QMetaObject::invokeMethod(app, [guard, verified, path, file]() {
            if (!guard) return;
            if (!verified) {
                guard->finishInstall(State::VerifyFailed, UpdateError::Hash);
                return;
            }
            guard->installPackage(path, file);
        }, Qt::QueuedConnection);
    });
}

void UpdateController::installPackage(const QString& path, const UpdateFile& file) {
    m_state = State::Installing;
    emit updateCheckChanged();

    if (m_packageKind == Platform::PackageKind::WindowsSetup
        || m_packageKind == Platform::PackageKind::MacAppBundle) {
        finishInstall(State::ReadyToInstall, UpdateError::None, path);
        return;
    }

    if (m_packageKind == Platform::PackageKind::AppImage) {
        const QString target = m_config.appImagePath;
        if (!QFileInfo(QFileInfo(target).absolutePath()).isWritable()) {
            const QString saved = saveToDownloads(path);
            finishInstall(State::SavedToDownloads, UpdateError::Install, saved);
            Fs::FileUtils::openLocalPath(QFileInfo(saved).absolutePath());
            return;
        }
        const QPointer<UpdateController> guard(this);
        QThreadPool::globalInstance()->start([guard, target, path, sha = file.sha256]() {
            const Platform::AppImageReplaceResult result = Platform::replaceAppImageFile(target, path, sha);
            QString saved;
            if (result == Platform::AppImageReplaceResult::Failed) saved = saveToDownloads(path);
            else QFile::remove(path);
            QObject* app = QCoreApplication::instance();
            if (!app) return;
            QMetaObject::invokeMethod(app, [guard, result, saved]() {
                if (!guard) return;
                if (result == Platform::AppImageReplaceResult::Replaced)
                    guard->finishInstall(State::InstalledRestartRequired, UpdateError::None);
                else if (result == Platform::AppImageReplaceResult::HashMismatch)
                    guard->finishInstall(State::VerifyFailed, UpdateError::Hash);
                else
                    guard->finishInstall(State::InstallFailed, UpdateError::Install, saved);
            }, Qt::QueuedConnection);
        });
        return;
    }

    const auto fail = [this, path]() {
        const QString saved = saveToDownloads(path);
        finishInstall(State::InstallFailed, UpdateError::Install, saved);
        Fs::FileUtils::openLocalPath(QFileInfo(saved).absolutePath());
    };
    if (m_config.elevator.isEmpty()) {
        fail();
        return;
    }
    const bool deb = m_packageKind == Platform::PackageKind::Deb;
    const QStringList installer{deb ? QStringLiteral("apt-get") : QStringLiteral("dnf"), QStringLiteral("install"),
                                QStringLiteral("-y")};
    auto* process = new QProcess(this);
    connect(process, &QProcess::errorOccurred, this, [process, fail](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;
        process->deleteLater();
        fail();
    });
    connect(process, &QProcess::finished, this, [this, process, path, fail](int code, QProcess::ExitStatus status) {
        process->deleteLater();
        if (status == QProcess::NormalExit && code == 0) {
            QFile::remove(path);
            finishInstall(State::InstalledRestartRequired, UpdateError::None);
        } else if (status == QProcess::NormalExit && code == Platform::kInstallHashMismatch) {
            QFile::remove(path);
            finishInstall(State::VerifyFailed, UpdateError::Hash);
        } else {
            fail();
        }
    });
    process->start(m_config.elevator,
                   QStringList{QStringLiteral("/bin/sh")}
                       + Platform::verifiedInstallArguments(path, file.sha256, packageKind(), installer));
}

void UpdateController::installAndRestart() {
    if (!updateReadyToInstall()) return;
    const UpdateFile* file = packageFile();
    if (!file) {
        finishInstall(State::InstallFailed, UpdateError::Install, m_savedPath);
        return;
    }
    const QString path = m_savedPath;
    if (!Platform::verifyFileSha256(path, file->sha256)) {
        QFile::remove(path);
        finishInstall(State::VerifyFailed, UpdateError::Hash);
        return;
    }
    QString program;
    QStringList arguments;
    if (m_packageKind == Platform::PackageKind::MacAppBundle) {
        if (m_config.macBundlePath.isEmpty()) {
            const QString saved = saveToDownloads(path);
            finishInstall(State::InstallFailed, UpdateError::Install, saved);
            return;
        }
        program = QStringLiteral("/bin/sh");
        arguments = Platform::macInstallArguments(path, file->sha256, m_config.macBundlePath,
                                                  QCoreApplication::applicationPid());
    } else {
        program = path;
        arguments = QStringList{QStringLiteral("/UPDATE"),
                                QStringLiteral("/WAITPID=%1").arg(QCoreApplication::applicationPid())};
    }
    if (!(m_config.launch ? m_config.launch(program, arguments) : QProcess::startDetached(program, arguments))) {
        const QString saved = saveToDownloads(path);
        finishInstall(State::InstallFailed, UpdateError::Install, saved);
        return;
    }
    emit installerStarted();
}

void UpdateController::finishInstall(State state, UpdateError error, const QString& savedPath) {
    m_updatingApp = false;
    m_state = state;
    m_error = error;
    m_savedPath = savedPath;
    emit updateCheckChanged();
}

QString UpdateController::saveToDownloads(const QString& path) {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (dir.isEmpty() || !QDir().mkpath(dir)) return path;
    const QString target = Fs::FileUtils::uniqueFilePath(dir, QFileInfo(path).fileName());
    if (!QFile::copy(path, target)) return path;
    QFile::remove(path);
    return target;
}

QString UpdateController::releaseNotesText(const QString& markdown) {
    static const QRegularExpression link(QStringLiteral("\\[([^\\]]*)\\]\\([^)]*\\)"));
    static const QRegularExpression emphasis(QStringLiteral("(\\*\\*|__|`)"));
    static const QRegularExpression heading(QStringLiteral("^#{1,6}\\s*"));
    static const QRegularExpression bullet(QStringLiteral("^\\s*[-*+]\\s+"));
    static const QRegularExpression tag(QStringLiteral("<[^>]*>"));
    QStringList lines;
    bool lastBlank = true;
    for (QString line : markdown.split(QLatin1Char('\n'))) {
        line.remove(QLatin1Char('\r'));
        line.replace(link, QStringLiteral("\\1"));
        line.remove(tag);
        line.remove(emphasis);
        line.remove(heading);
        if (line.contains(bullet)) line.replace(bullet, QStringLiteral("• "));
        line = line.trimmed();
        if (line == QLatin1String("---") || line == QLatin1String("***")) line.clear();
        if (line.isEmpty()) {
            if (!lastBlank) lines.append(QString());
            lastBlank = true;
            continue;
        }
        lines.append(line);
        lastBlank = false;
    }
    while (!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
    QString text = lines.join(QLatin1Char('\n'));
    constexpr int kMaxChars = 4000;
    if (text.size() > kMaxChars) text = Models::leftWhole(text, kMaxChars).trimmed() + QStringLiteral("…");
    return text;
}

}
