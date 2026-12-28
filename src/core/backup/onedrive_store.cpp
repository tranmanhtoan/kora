#include "onedrive_store.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>

namespace Zalos::Core::Backup {

namespace {

constexpr qint64 kSimpleLimit = 4 * 1024 * 1024;
constexpr qint64 kChunkSize = 16 * 320 * 1024;
const QByteArray kAppFolder = QByteArrayLiteral("/me/drive/special/approot");

QJsonObject jsonOf(const WebResponse& response) {
    return QJsonDocument::fromJson(response.body).object();
}

QByteArray json(const QJsonObject& object) {
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

StoreResult invalidResponse() {
    return storeFailure(StoreError::Other, QStringLiteral("InvalidResponse"));
}

StoreResult invalidName() {
    return storeFailure(StoreError::Other, QStringLiteral("InvalidName"));
}

qint64 nextExpected(const WebResponse& response) {
    const QJsonArray ranges = jsonOf(response).value(QLatin1String("nextExpectedRanges")).toArray();
    return ranges.isEmpty() ? -1 : ranges.first().toString().section(QLatin1Char('-'), 0, 0).toLongLong();
}

}

OneDriveStore::OneDriveStore(std::shared_ptr<CloudSession> session, QByteArray proxy, QString account,
                             std::function<bool()> cancelled)
    : CloudStore(std::move(session), std::move(proxy), std::move(cancelled)), m_account(std::move(account)) {}

StoreResult OneDriveStore::get(const QString& name, const QString& destPath) {
    if (!isValidObjectName(name)) return invalidName();
    WebRequest request;
    request.url = api(item(name) + ":/content");
    request.destPath = destPath;
    WebResponse response;
    const StoreResult result = call(request, &response);
    if (!result.ok || response.status != 302) return result;
    WebRequest download;
    download.url = response.headers.value("location");
    download.destPath = destPath;
    return call(download, &response, false, {});
}

StoreResult OneDriveStore::remove(const QString& name) {
    if (!isValidObjectName(name)) return invalidName();
    WebRequest request;
    request.url = api(item(name) + "?$select=id,parentReference");
    WebResponse response;
    StoreResult result = call(request, &response);
    if (result.category == StoreError::NotFound) return storeSuccess();
    if (!result.ok) return result;
    const QJsonObject found = jsonOf(response);
    const QJsonObject parent = found.value(QLatin1String("parentReference")).toObject();
    const QByteArray id = QUrl::toPercentEncoding(found.value(QLatin1String("id")).toString());
    if (id.isEmpty()) return invalidResponse();
    if (parent.value(QLatin1String("driveType")).toString() != QLatin1String("personal")) {
        const QByteArray drive = QUrl::toPercentEncoding(parent.value(QLatin1String("driveId")).toString());
        result = sendBody("POST", api("/drives/" + drive + "/items/" + id + "/permanentDelete"), {}, {}, &response);
        if (result.ok || result.category == StoreError::NotFound) return storeSuccess();
        if (response.status != 400 && response.status != 403 && response.status != 405 && response.status != 501)
            return result;
    }
    WebRequest recycle;
    recycle.method = "DELETE";
    recycle.url = api("/me/drive/items/" + id);
    result = call(recycle, &response);
    return result.category == StoreError::NotFound ? storeSuccess() : result;
}

StoreResult OneDriveStore::list(const QString& prefix, QStringList* names) {
    names->clear();
    QByteArray url = api(kAppFolder + ":/" + QUrl::toPercentEncoding(m_account) + ":/children?$select=name,file&$top=200");
    QStringList found;
    for (bool first = true; !url.isEmpty(); first = false) {
        WebRequest request;
        request.url = url;
        WebResponse response;
        const StoreResult result = call(request, &response);
        if (first && result.category == StoreError::NotFound) break;
        if (!result.ok) return result;
        const QJsonObject page = jsonOf(response);
        if (!page.value(QLatin1String("value")).isArray()) return invalidResponse();
        const QJsonArray rows = page.value(QLatin1String("value")).toArray();
        for (const QJsonValue& row : rows) {
            if (!row.toObject().contains(QLatin1String("file"))) continue;
            const QString name = row[QLatin1String("name")].toString().replace(QLatin1Char('~'), QLatin1Char('/'));
            if (name.startsWith(prefix)) found.append(name);
        }
        url = page.value(QLatin1String("@odata.nextLink")).toString().toUtf8();
        if (!url.isEmpty() && !trusted(url)) return invalidResponse();
    }
    *names = found;
    return storeSuccess();
}

StoreResult OneDriveStore::driveType(QString* type) {
    WebRequest request;
    request.url = api(kAppFolder + "?$select=parentReference");
    WebResponse response;
    const StoreResult result = call(request, &response);
    if (result.ok)
        *type = jsonOf(response).value(QLatin1String("parentReference")).toObject().value(QLatin1String("driveType")).toString();
    return result;
}

StoreResult OneDriveStore::upload(const QString& name, const QString& sourcePath, bool createOnly) {
    if (!isValidObjectName(name)) return invalidName();
    QFile file(sourcePath);
    if (!file.open(QIODevice::ReadOnly)) return storeFailure(StoreError::Other, QStringLiteral("LocalReadFailed"));
    const QString behavior = createOnly ? QStringLiteral("fail") : QStringLiteral("replace");
    const bool simple = file.size() <= kSimpleLimit;
    const QByteArray content = simple ? file.readAll() : QByteArray();
    if (simple && content.size() != file.size()) return storeFailure(StoreError::Other, QStringLiteral("LocalReadFailed"));

    for (int attempt = 0;; ++attempt) {
        WebResponse response;
        StoreResult result =
            simple ? sendBody("PUT", api(item(name) + ":/content?@microsoft.graph.conflictBehavior=" + behavior.toUtf8()),
                             {"Content-Type: application/octet-stream"}, content, &response)
                  : sendBody("POST", api(item(name) + ":/createUploadSession"), {"Content-Type: application/json"},
                             json({{"item", QJsonObject{{"@microsoft.graph.conflictBehavior", behavior}}}}), &response);
        if (result.ok && !simple) {
            const QByteArray session = jsonOf(response).value(QLatin1String("uploadUrl")).toString().toUtf8();
            if (session.isEmpty()) return invalidResponse();
            WebRequest progress;
            progress.url = session;
            result = uploadChunks(session, false, file, kChunkSize, progress, nextExpected);
        }
        if (result.category != StoreError::NotFound || attempt > 0) return result;
        result = createFolder();
        if (!result.ok) return result;
    }
}

StoreResult OneDriveStore::serverFailure(const WebResponse& response) const {
    const int status = response.status;
    const QString reason = jsonOf(response).value(QLatin1String("error")).toObject().value(QLatin1String("code")).toString();
    const QString code = reason.isEmpty() ? QStringLiteral("HTTP %1").arg(status) : reason;
    if (status == 507 || status == 413 || reason == QLatin1String("quotaLimitReached"))
        return storeFailure(StoreError::Quota, code);
    if (status == 408 || status == 429 || (status >= 500 && status != 501)) return storeFailure(StoreError::Other, code, true);
    if (status == 401 || status == 403) return storeFailure(StoreError::Auth, code);
    if (status == 404) return storeFailure(StoreError::NotFound, code);
    if (status == 412 || reason == QLatin1String("nameAlreadyExists"))
        return storeFailure(StoreError::PreconditionFailed, code);
    return storeFailure(StoreError::Other, code);
}

QByteArray OneDriveStore::item(const QString& name) const {
    QString flat = name;
    flat.replace(QLatin1Char('/'), QLatin1Char('~'));
    return kAppFolder + ":/" + QUrl::toPercentEncoding(m_account) + '/' + QUrl::toPercentEncoding(flat);
}

StoreResult OneDriveStore::createFolder() {
    WebResponse response;
    const StoreResult result = sendBody("POST", api(kAppFolder + "/children"), {"Content-Type: application/json"},
                                        json({{"name", m_account}, {"folder", QJsonObject()},
                                              {"@microsoft.graph.conflictBehavior", QStringLiteral("fail")}}),
                                        &response);
    return result.category == StoreError::PreconditionFailed ? storeSuccess() : result;
}

}
