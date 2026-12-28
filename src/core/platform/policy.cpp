#include "policy.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSettings>
#include <QUrl>

namespace Zalos::Core::Platform {

namespace {

QStringList systemRoots() {
#ifdef Q_OS_WIN
    return {QStringLiteral("HKEY_LOCAL_MACHINE\\Software\\Policies\\Kora"),
            QStringLiteral("HKEY_CURRENT_USER\\Software\\Policies\\Kora")};
#else
    return {QStringLiteral("/etc/nola/policy.json")};
#endif
}

QVariantMap readRoots(const QStringList& roots) {
    QVariantMap found;
    const QStringList known = Policy::keys();
    for (const QString& root : roots) {
        if (root.endsWith(QLatin1String(".json"))) {
            QFile file(root);
            if (!file.open(QIODevice::ReadOnly)) continue;
            const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
            for (const QString& key : known) {
                if (!found.contains(key) && object.contains(key)) found.insert(key, object.value(key).toVariant());
            }
            continue;
        }
        const QSettings registry(root, QSettings::NativeFormat);
        for (const QString& key : known) {
            if (!found.contains(key) && registry.contains(key)) found.insert(key, registry.value(key));
        }
    }
    return found;
}

QVariantMap& values() {
    static QVariantMap map = readRoots(systemRoots());
    return map;
}

QString expandVariables(QString text) {
    static const QRegularExpression pattern(QStringLiteral("%([^%]+)%"));
    qsizetype from = 0;
    while (true) {
        const QRegularExpressionMatch match = pattern.match(text, from);
        if (!match.hasMatch()) return text;
        const QByteArray name = match.captured(1).toLocal8Bit();
        if (!qEnvironmentVariableIsSet(name.constData())) {
            from = match.capturedEnd();
            continue;
        }
        const QString value = qEnvironmentVariable(name.constData());
        const qsizetype start = match.capturedStart();
        text.replace(start, match.capturedLength(), value);
        from = start + value.size();
    }
}

}

Policy::Policy(QObject* parent) : QObject(parent) {
    s_instance = this;
}

Policy::~Policy() {
    if (s_instance == this) s_instance = nullptr;
}

QStringList Policy::keys() {
    using namespace PolicyKey;
    return {kUpdatesDisabled, kUpdatePinnedVersion, kUpdateDelayDays, kNotificationPreview, kAppLockRequired,
            kAppLockMinutes, kAutostart, kScreenRecordingAllowed, kCopyTextAllowed, kMassSendAllowed,
            kMultipleAccountsAllowed, kDownloadFolder, kProxy, kBackupStoreKinds, kBackupS3Endpoint,
            kBackupS3Region, kBackupS3Bucket, kBackupS3Prefix, kBackupRequired};
}

QVariant Policy::value(const QString& key) {
    return values().value(key);
}

bool Policy::locked(const QString& key) {
    return values().contains(key);
}

bool Policy::managed() {
    return !values().isEmpty();
}

bool Policy::allowed(const QString& key) {
    return values().value(key, true).toBool();
}

QStringList Policy::list(const QString& key) {
    const QStringList parts = value(key).toStringList().join(QLatin1Char(',')).split(QLatin1Char(','), Qt::SkipEmptyParts);
    QStringList trimmed;
    for (const QString& part : parts) trimmed << part.trimmed();
    return trimmed;
}

QString Policy::text(const QString& key, const QString& own) {
    return locked(key) ? value(key).toString().trimmed() : own;
}

QVariant Policy::forcedSetting(const QString& settingsKey) {
    if (settingsKey == QLatin1String("settings/downloadDir")) {
        const QString folder = downloadFolder();
        return folder.isEmpty() ? QVariant() : QVariant(folder);
    }
    if (settingsKey == QLatin1String("lock/autoMinutes")) return value(PolicyKey::kAppLockMinutes);
    if (settingsKey == QLatin1String("settings/notifyPreview")) return value(PolicyKey::kNotificationPreview);
    return {};
}

QString Policy::downloadFolder() {
    const QString text = value(PolicyKey::kDownloadFolder).toString().trimmed();
    return text.isEmpty() ? QString() : QDir::fromNativeSeparators(expandVariables(text));
}

std::optional<QNetworkProxy> Policy::proxy() {
    const QString text = value(PolicyKey::kProxy).toString().trimmed();
    if (text.isEmpty()) return std::nullopt;
    if (text.compare(QLatin1String("direct"), Qt::CaseInsensitive) == 0) return QNetworkProxy(QNetworkProxy::NoProxy);
    const QUrl url(text);
    const bool socks = url.scheme() == QLatin1String("socks5");
    if ((!socks && url.scheme() != QLatin1String("http")) || url.host().isEmpty() || url.port() <= 0)
        return std::nullopt;
    return QNetworkProxy(socks ? QNetworkProxy::Socks5Proxy : QNetworkProxy::HttpProxy, url.host(),
                         static_cast<quint16>(url.port()));
}

void Policy::load(const QStringList& roots) {
    values() = readRoots(roots);
}

}
