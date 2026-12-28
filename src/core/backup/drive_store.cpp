#include "drive_store.h"

#include "folder_store.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QUrl>

#include <algorithm>
#include <tuple>

namespace Zalos::Core::Backup {

namespace {

constexpr qint64 kMultipartLimit = 5 * 1024 * 1024;
constexpr qint64 kChunkSize = 8 * 1024 * 1024;
const QString kFolderType = QStringLiteral("application/vnd.google-apps.folder");

QString quoted(const QString& value) {
    QString out = value;
    out.replace(QLatin1Char('\\'), QLatin1String("\\\\")).replace(QLatin1Char('\''), QLatin1String("\\'"));
    return QLatin1Char('\'') + out + QLatin1Char('\'');
}

QJsonObject jsonOf(const WebResponse& response) {
    return QJsonDocument::fromJson(response.body).object();
}

StoreResult invalidResponse() {
    return storeFailure(StoreError::Other, QStringLiteral("InvalidResponse"));
}

StoreResult localReadFailed() {
    return storeFailure(StoreError::Other, QStringLiteral("LocalReadFailed"));
}

StoreResult invalidName() {
    return storeFailure(StoreError::Other, QStringLiteral("InvalidName"));
}

StoreResult alreadyThere() {
    return storeFailure(StoreError::PreconditionFailed, QStringLiteral("PreconditionFailed"));
}

qint64 receivedBytes(const WebResponse& response) {
    if (response.status != 308) return -1;
    const QByteArray range = response.headers.value("range");
    return range.isEmpty() ? 0 : range.mid(range.lastIndexOf('-') + 1).toLongLong() + 1;
}

}

DriveStore::DriveStore(std::shared_ptr<CloudSession> session, QByteArray proxy, QString account,
                       std::function<bool()> cancelled)
    : CloudStore(std::move(session), std::move(proxy), std::move(cancelled)), m_account(std::move(account)) {}

StoreResult DriveStore::get(const QString& name, const QString& destPath) {
    if (!isValidObjectName(name)) return invalidName();
    for (int attempt = 0;; ++attempt) {
        QStringList ids;
        const StoreResult found = lookup(name, &ids);
        if (!found.ok) return found;
        if (ids.isEmpty()) return storeFailure(StoreError::NotFound, QStringLiteral("NoSuchKey"));
        WebRequest request;
        request.url = api("/drive/v3/files/" + QUrl::toPercentEncoding(ids.first()) + "?alt=media");
        request.destPath = destPath;
        WebResponse response;
        const StoreResult result = call(request, &response);
        if (result.category != StoreError::NotFound || attempt > 0) return result;
        m_ids.remove(name);
    }
}

StoreResult DriveStore::remove(const QString& name) {
    if (!isValidObjectName(name)) return invalidName();
    m_ids.remove(name);
    QStringList ids;
    const StoreResult found = lookup(name, &ids);
    if (!found.ok) return found;
    for (const QString& id : std::as_const(ids)) {
        const StoreResult removed = removeId(id);
        if (!removed.ok) return removed;
    }
    m_ids.remove(name);
    return storeSuccess();
}

StoreResult DriveStore::list(const QString& prefix, QStringList* names) {
    names->clear();
    QString folder;
    const StoreResult found = accountFolder(false, &folder);
    if (!found.ok || folder.isEmpty()) return found;
    QVector<File> files;
    const StoreResult listed = query(quoted(folder) + QStringLiteral(" in parents"), &files);
    if (!listed.ok) return listed;
    m_ids.clear();
    for (const File& file : std::as_const(files)) m_ids[file.name].append(file.id);
    for (auto it = m_ids.keyBegin(); it != m_ids.keyEnd(); ++it) {
        if (it->startsWith(prefix)) names->append(*it);
    }
    return storeSuccess();
}

StoreResult DriveStore::accountName(QString* name) {
    WebRequest request;
    request.url = api("/drive/v3/about?fields=user(emailAddress,displayName)");
    WebResponse response;
    const StoreResult result = call(request, &response);
    if (!result.ok) return result;
    const QJsonObject user = jsonOf(response).value(QLatin1String("user")).toObject();
    *name = user.value(QLatin1String("emailAddress")).toString();
    if (name->isEmpty()) *name = user.value(QLatin1String("displayName")).toString();
    return result;
}

StoreResult DriveStore::upload(const QString& name, const QString& sourcePath, bool createOnly) {
    if (!isValidObjectName(name)) return invalidName();
    QFile file(sourcePath);
    if (!file.open(QIODevice::ReadOnly)) return localReadFailed();
    QString folder;
    StoreResult result = accountFolder(true, &folder);
    if (!result.ok) return result;
    if (createOnly) m_ids.remove(name);
    QStringList ids;
    result = lookup(name, &ids);
    if (!result.ok) return result;
    if (!ids.isEmpty()) {
        if (createOnly) return alreadyThere();
        return sendContent("PATCH", "/files/" + QUrl::toPercentEncoding(ids.first()), {}, file);
    }
    QString id;
    result = generateId(&id);
    if (!result.ok) return result;
    const QJsonObject metadata{{"id", id}, {"name", name}, {"parents", QJsonArray{folder}}};
    result = sendContent("POST", "/files", metadata, file);
    if (!result.ok && result.category != StoreError::PreconditionFailed) return result;
    if (createOnly) {
        m_ids.remove(name);
        result = lookup(name, &ids);
        if (!result.ok) return result;
        if (!ids.isEmpty() && ids.first() != id) {
            result = removeId(id);
            return result.ok ? alreadyThere() : result;
        }
    }
    m_ids.insert(name, {id});
    return storeSuccess();
}

StoreResult DriveStore::serverFailure(const WebResponse& response) const {
    const int status = response.status;
    const QString reason = jsonOf(response).value(QLatin1String("error")).toObject().value(QLatin1String("errors"))
                               .toArray().at(0).toObject().value(QLatin1String("reason")).toString();
    const QString code = reason.isEmpty() ? QStringLiteral("HTTP %1").arg(status) : reason;
    if (reason == QLatin1String("storageQuotaExceeded")) return storeFailure(StoreError::Quota, code);
    if (status == 408 || status == 429 || status >= 500 || reason == QLatin1String("rateLimitExceeded")
        || reason == QLatin1String("userRateLimitExceeded"))
        return storeFailure(StoreError::Other, code, true);
    if (status == 401 || status == 403) return storeFailure(StoreError::Auth, code);
    if (status == 404) return storeFailure(StoreError::NotFound, code);
    if (status == 409) return storeFailure(StoreError::PreconditionFailed, code);
    return storeFailure(StoreError::Other, code);
}

StoreResult DriveStore::query(const QString& filter, QVector<File>* files) {
    files->clear();
    const QByteArray encoded = QUrl::toPercentEncoding(filter + QStringLiteral(" and trashed = false"));
    QByteArray page;
    do {
        WebRequest request;
        request.url = api("/drive/v3/files?spaces=drive&pageSize=1000&fields=nextPageToken,files(id,name,createdTime)&q=")
                      + encoded;
        if (!page.isEmpty()) request.url += "&pageToken=" + page;
        WebResponse response;
        const StoreResult result = call(request, &response);
        if (!result.ok) return result;
        const QJsonObject json = jsonOf(response);
        if (!json.value(QLatin1String("files")).isArray()) return invalidResponse();
        const QJsonArray rows = json.value(QLatin1String("files")).toArray();
        for (const QJsonValue& row : rows) {
            files->append({row[QLatin1String("id")].toString(), row[QLatin1String("name")].toString(),
                           row[QLatin1String("createdTime")].toString()});
        }
        page = QUrl::toPercentEncoding(json.value(QLatin1String("nextPageToken")).toString());
    } while (!page.isEmpty());
    std::sort(files->begin(), files->end(),
              [](const File& a, const File& b) { return std::tie(a.created, a.id) < std::tie(b.created, b.id); });
    return storeSuccess();
}

StoreResult DriveStore::findFolder(const QString& parent, const QString& name, bool create, QString* id) {
    QString filter = QStringLiteral("name = %1 and mimeType = %2").arg(quoted(name), quoted(kFolderType));
    if (!parent.isEmpty()) filter += QStringLiteral(" and %1 in parents").arg(quoted(parent));
    QVector<File> files;
    StoreResult result = query(filter, &files);
    if (!result.ok) return result;
    id->clear();
    if (!files.isEmpty()) *id = files.first().id;
    if (!files.isEmpty() || !create) return result;

    QString fresh;
    result = generateId(&fresh);
    if (!result.ok) return result;
    QJsonObject metadata{{"id", fresh}, {"name", name}, {"mimeType", kFolderType}};
    if (!parent.isEmpty()) metadata.insert(QStringLiteral("parents"), QJsonArray{parent});
    WebResponse response;
    result = sendBody("POST", api("/drive/v3/files"), {"Content-Type: application/json; charset=UTF-8"},
                      QJsonDocument(metadata).toJson(QJsonDocument::Compact), &response);
    if (!result.ok && result.category != StoreError::PreconditionFailed) return result;
    result = query(filter, &files);
    if (!result.ok) return result;
    *id = files.isEmpty() ? fresh : files.first().id;
    return *id == fresh ? result : removeId(fresh);
}

StoreResult DriveStore::accountFolder(bool create, QString* id) {
    if (m_folder.isEmpty()) {
        QString root;
        StoreResult result = findFolder({}, backupFolderName(), create, &root);
        if (!result.ok || root.isEmpty()) return result;
        result = findFolder(root, m_account, create, &m_folder);
        if (!result.ok) return result;
    }
    *id = m_folder;
    return storeSuccess();
}

StoreResult DriveStore::lookup(const QString& name, QStringList* ids) {
    *ids = m_ids.value(name);
    if (!ids->isEmpty()) return storeSuccess();
    QString folder;
    StoreResult result = accountFolder(false, &folder);
    if (!result.ok || folder.isEmpty()) return result;
    QVector<File> files;
    result = query(QStringLiteral("name = %1 and %2 in parents").arg(quoted(name), quoted(folder)), &files);
    if (!result.ok) return result;
    for (const File& file : std::as_const(files)) ids->append(file.id);
    if (!ids->isEmpty()) m_ids.insert(name, *ids);
    return result;
}

StoreResult DriveStore::generateId(QString* id) {
    WebRequest request;
    request.url = api("/drive/v3/files/generateIds?count=1&space=drive");
    WebResponse response;
    const StoreResult result = call(request, &response);
    if (!result.ok) return result;
    *id = jsonOf(response).value(QLatin1String("ids")).toArray().at(0).toString();
    return id->isEmpty() ? invalidResponse() : result;
}

StoreResult DriveStore::sendContent(const QByteArray& method, const QByteArray& path, const QJsonObject& metadata,
                                    QFile& data) {
    const QByteArray url = api("/upload/drive/v3" + path);
    const QByteArray meta = QJsonDocument(metadata).toJson(QJsonDocument::Compact);
    const QByteArray total = QByteArray::number(data.size());
    WebResponse response;
    if (data.size() <= kMultipartLimit) {
        const QByteArray content = data.readAll();
        if (content.size() != data.size()) return localReadFailed();
        const QByteArray boundary = "nola-" + QByteArray::number(QRandomGenerator::global()->generate64(), 16);
        const QByteArray body = "--" + boundary + "\r\nContent-Type: application/json; charset=UTF-8\r\n\r\n" + meta
                                + "\r\n--" + boundary + "\r\nContent-Type: application/octet-stream\r\n\r\n" + content
                                + "\r\n--" + boundary + "--";
        return sendBody(method, url + "?uploadType=multipart",
                        {"Content-Type: multipart/related; boundary=" + boundary}, body, &response);
    }
    for (int attempt = 0;; ++attempt) {
        const StoreResult started = sendBody(method, url + "?uploadType=resumable",
                                             {"Content-Type: application/json; charset=UTF-8",
                                              "X-Upload-Content-Type: application/octet-stream",
                                              "X-Upload-Content-Length: " + total},
                                             meta, &response);
        if (!started.ok) return started;
        const QByteArray session = response.headers.value("location");
        if (!trusted(session)) return invalidResponse();
        WebRequest progress;
        progress.method = "PUT";
        progress.url = session;
        progress.headers << "Content-Range: bytes */" + total;
        const StoreResult result = uploadChunks(session, true, data, kChunkSize, progress, receivedBytes);
        if (result.category != StoreError::NotFound || attempt > 0) return result;
    }
}

StoreResult DriveStore::removeId(const QString& id) {
    WebRequest request;
    request.method = "DELETE";
    request.url = api("/drive/v3/files/" + QUrl::toPercentEncoding(id));
    WebResponse response;
    const StoreResult result = call(request, &response);
    return result.category == StoreError::NotFound ? storeSuccess() : result;
}

}
