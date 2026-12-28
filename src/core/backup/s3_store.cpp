#include "s3_store.h"

#include "store_http.h"
#include "network/url_policy.h"

#include <QCryptographicHash>
#include <QFile>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QXmlStreamReader>

#include <algorithm>

namespace Zalos::Core::Backup {

namespace {

constexpr qint64 kMaxObjectSize = 5LL * 1024 * 1024 * 1024;
constexpr qsizetype kHashChunk = 1024 * 1024;

QString xmlText(const QByteArray& body, QLatin1String element) {
    QXmlStreamReader xml(body);
    while (!xml.atEnd()) {
        if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == element) return xml.readElementText();
    }
    return {};
}

StoreResult serverFailure(int status, const QByteArray& body) {
    QString code = xmlText(body, QLatin1String("Code"));
    if (code.isEmpty()) code = QStringLiteral("HTTP %1").arg(status);
    const auto is = [&code](std::initializer_list<const char*> names) {
        return std::any_of(names.begin(), names.end(), [&code](const char* name) { return code == QLatin1String(name); });
    };
    if (is({"RequestTimeTooSkewed", "RequestExpired"})) return storeFailure(StoreError::ClockSkew, code);
    if (status == 507 || is({"QuotaExceeded", "EntityTooLarge", "XMinioStorageFull", "XMinioAdminBucketQuotaExceeded"}))
        return storeFailure(StoreError::Quota, code);
    if (status == 401 || status == 403
        || is({"ExpiredToken", "InvalidToken", "TokenRefreshRequired", "InvalidAccessKeyId", "SignatureDoesNotMatch",
               "AuthorizationHeaderMalformed"}))
        return storeFailure(StoreError::Auth, code);
    if (status == 404) return storeFailure(is({"NoSuchBucket"}) ? StoreError::Other : StoreError::NotFound, code);
    if (status == 412) return storeFailure(StoreError::PreconditionFailed, code);
    const bool retryable = status == 408 || status == 429 || (status >= 500 && status != 501)
                           || is({"RequestTimeout", "SlowDown", "OperationAborted", "ConditionalRequestConflict"});
    return storeFailure(StoreError::Other, code, retryable);
}

}

S3Store::S3Store(S3Config config)
    : m_config(std::move(config)) {
    if (m_config.region.isEmpty()) m_config.region = QStringLiteral("us-east-1");
    while (m_config.prefix.startsWith(QLatin1Char('/'))) m_config.prefix.remove(0, 1);
    while (m_config.prefix.endsWith(QLatin1Char('/'))) m_config.prefix.chop(1);
}

void S3Store::setCancelCheck(std::function<bool()> cancelled) {
    m_cancelled = std::move(cancelled);
}

void S3Store::setUploadProgress(std::function<void(qint64, qint64)> progress) {
    m_progress = std::move(progress);
}

StoreResult S3Store::put(const QString& name, const QString& sourcePath) {
    return upload(name, sourcePath, false);
}

StoreResult S3Store::putIfAbsent(const QString& name, const QString& sourcePath) {
    return upload(name, sourcePath, true);
}

StoreResult S3Store::upload(const QString& name, const QString& sourcePath, bool createOnly) {
    if (!isValidObjectName(name)) return storeFailure(StoreError::Other, QStringLiteral("InvalidName"));
    QFile file(sourcePath);
    if (!file.open(QIODevice::ReadOnly)) return storeFailure(StoreError::Other, QStringLiteral("LocalReadFailed"));
    if (file.size() > kMaxObjectSize) return storeFailure(StoreError::Quota, QStringLiteral("EntityTooLarge"));

    QCryptographicHash hash(QCryptographicHash::Sha256);
    QByteArray chunk(kHashChunk, Qt::Uninitialized);
    for (;;) {
        if (cancelled()) return storeCancelled();
        const qint64 read = file.read(chunk.data(), chunk.size());
        if (read < 0) return storeFailure(StoreError::Other, QStringLiteral("LocalReadFailed"));
        if (read == 0) break;
        hash.addData(QByteArrayView(chunk.constData(), read));
    }

    Request request;
    request.method = "PUT";
    request.key = objectKey(name);
    request.upload = &file;
    request.payloadHash = hash.result().toHex();
    request.createOnly = createOnly;
    return send(request);
}

StoreResult S3Store::get(const QString& name, const QString& destPath) {
    if (!isValidObjectName(name)) return storeFailure(StoreError::Other, QStringLiteral("InvalidName"));
    Request request;
    request.method = "GET";
    request.key = objectKey(name);
    request.destPath = destPath;
    return send(request);
}

StoreResult S3Store::remove(const QString& name) {
    if (!isValidObjectName(name)) return storeFailure(StoreError::Other, QStringLiteral("InvalidName"));
    Request request;
    request.method = "DELETE";
    request.key = objectKey(name);
    return send(request);
}

StoreResult S3Store::list(const QString& prefix, QStringList* names) {
    names->clear();
    const QString root = objectKey({});
    const QByteArray encodedPrefix = QUrl::toPercentEncoding(root + prefix);
    QStringList found;
    QString token;
    for (;;) {
        Request request;
        request.method = "GET";
        if (!token.isEmpty()) request.query = "continuation-token=" + QUrl::toPercentEncoding(token) + '&';
        request.query += "list-type=2&prefix=" + encodedPrefix;
        QByteArray body;
        const StoreResult result = send(request, &body);
        if (!result.ok) return result;

        QXmlStreamReader xml(body);
        bool truncated = false;
        QString next;
        if (!xml.readNextStartElement() || xml.name() != QLatin1String("ListBucketResult"))
            return storeFailure(StoreError::Other, QStringLiteral("InvalidResponse"));
        while (xml.readNextStartElement()) {
            if (xml.name() == QLatin1String("Contents")) {
                while (xml.readNextStartElement()) {
                    if (xml.name() != QLatin1String("Key")) {
                        xml.skipCurrentElement();
                        continue;
                    }
                    const QString key = xml.readElementText();
                    if (key.startsWith(root)) found << key.mid(root.size());
                }
            } else if (xml.name() == QLatin1String("IsTruncated")) {
                truncated = xml.readElementText() == QLatin1String("true");
            } else if (xml.name() == QLatin1String("NextContinuationToken")) {
                next = xml.readElementText();
            } else {
                xml.skipCurrentElement();
            }
        }
        if (xml.hasError() || (truncated && (next.isEmpty() || next == token)))
            return storeFailure(StoreError::Other, QStringLiteral("InvalidResponse"));
        if (!truncated) break;
        token = next;
    }
    *names = found;
    return storeSuccess();
}

StoreResult S3Store::testConnection() {
    QTemporaryDir dir;
    const QByteArray payload = QByteArray::number(QRandomGenerator::system()->generate64(), 16);
    const QString source = dir.filePath(QStringLiteral("out"));
    const QString copy = dir.filePath(QStringLiteral("in"));
    QFile file(source);
    if (!dir.isValid() || !file.open(QIODevice::WriteOnly) || file.write(payload) != payload.size())
        return storeFailure(StoreError::Other, QStringLiteral("LocalWriteFailed"));
    file.close();

    const QString folder = QStringLiteral("connection-test/");
    const QString name = folder + QString::number(QRandomGenerator::system()->generate64(), 16);
    StoreResult result = put(name, source);
    if (!result.ok) return result;

    result = get(name, copy);
    if (result.ok) {
        QFile received(copy);
        if (!received.open(QIODevice::ReadOnly) || received.readAll() != payload)
            result = storeFailure(StoreError::Other, QStringLiteral("InvalidResponse"));
    }
    if (result.ok) {
        QStringList names;
        result = list(folder, &names);
        if (result.ok && !names.contains(name)) result = storeFailure(StoreError::Other, QStringLiteral("InvalidResponse"));
    }
    const StoreResult removed = remove(name);
    return result.ok ? removed : result;
}

Versioning S3Store::versioning(StoreResult* result) {
    Request request;
    request.method = "GET";
    request.query = "versioning=";
    QByteArray body;
    StoreResult outcome = send(request, &body);
    Versioning state = Versioning::Unknown;
    if (outcome.ok) {
        QXmlStreamReader xml(body);
        if (xml.readNextStartElement() && xml.name() == QLatin1String("VersioningConfiguration")) {
            QString status;
            while (xml.readNextStartElement()) {
                if (xml.name() == QLatin1String("Status")) status = xml.readElementText();
                else xml.skipCurrentElement();
            }
            if (status == QLatin1String("Enabled")) state = Versioning::Enabled;
            else if (status == QLatin1String("Suspended")) state = Versioning::Suspended;
            else if (status.isEmpty() && !xml.hasError()) state = Versioning::Off;
        } else {
            outcome = storeFailure(StoreError::Other, QStringLiteral("InvalidResponse"));
        }
    }
    if (result) *result = outcome;
    return state;
}

StoreResult S3Store::checkConfig() const {
    const QUrl& endpoint = m_config.endpoint;
    static const QRegularExpression bucketRe(QStringLiteral(R"(^[A-Za-z0-9][A-Za-z0-9._-]*$)"));
    static const QRegularExpression regionRe(QStringLiteral(R"(^[A-Za-z0-9_-]+$)"));
    if (!Network::UrlPolicy::isWebUrl(endpoint) || !endpoint.userInfo().isEmpty() || endpoint.hasQuery() || endpoint.hasFragment()
        || !bucketRe.match(m_config.bucket).hasMatch() || !regionRe.match(m_config.region).hasMatch()
        || m_config.accessKey.isEmpty() || m_config.accessKey.contains(QLatin1Char(':')) || m_config.secretKey.isEmpty()
        || (!m_config.prefix.isEmpty() && !isValidObjectName(m_config.prefix)))
        return storeFailure(StoreError::Other, QStringLiteral("InvalidConfig"));
    if (endpoint.scheme() == QLatin1String("http")
        && (!m_config.allowPlainHttp || Network::UrlPolicy::isAllowedRemoteLiteral(endpoint)))
        return storeFailure(StoreError::Other, QStringLiteral("InsecureEndpoint"));
    return storeSuccess();
}

QString S3Store::objectKey(const QString& name) const {
    return m_config.prefix.isEmpty() ? name : m_config.prefix + QLatin1Char('/') + name;
}

QByteArray S3Store::url(const Request& request) const {
    const QUrl& endpoint = m_config.endpoint;
    QByteArray out = endpoint.scheme().toLatin1() + "://";
    if (!m_config.pathStyle) out += m_config.bucket.toLatin1() + '.';
    out += endpoint.authority(QUrl::FullyEncoded).toLatin1();
    QByteArray path = endpoint.path(QUrl::FullyEncoded).toLatin1();
    while (path.endsWith('/')) path.chop(1);
    if (m_config.pathStyle) path += '/' + m_config.bucket.toLatin1();
    if (!request.key.isEmpty()) path += '/' + QUrl::toPercentEncoding(request.key, "/");
    out += path.isEmpty() ? QByteArray("/") : path;
    if (!request.query.isEmpty()) out += '?' + request.query;
    return out;
}

bool S3Store::cancelled() const {
    return m_cancelled && m_cancelled();
}

StoreResult S3Store::send(const Request& request, QByteArray* body) {
    const StoreResult config = checkConfig();
    if (!config.ok) return config;
    return retryStore({m_config.maxAttempts, m_config.retryDelayMs, m_config.retryWindowMs}, m_cancelled,
                      [&](int*) { return attempt(request, body); });
}

StoreResult S3Store::attempt(const Request& request, QByteArray* body) {
    WebRequest call;
    call.method = request.method;
    call.url = url(request);
    call.proxy = m_config.proxy;
    call.connectTimeoutMs = m_config.connectTimeoutMs;
    call.stallTimeoutMs = m_config.stallTimeoutMs;
    call.awsSigV4 = "aws:amz:" + m_config.region.toLatin1() + ":s3";
    call.userPassword = (m_config.accessKey + QLatin1Char(':') + m_config.secretKey).toUtf8();
    const QByteArray hash = request.payloadHash.isEmpty()
                                ? QCryptographicHash::hash({}, QCryptographicHash::Sha256).toHex()
                                : request.payloadHash;
    call.headers << "x-amz-content-sha256: " + hash;
    if (request.createOnly) call.headers << "If-None-Match: *";
    if (request.upload) {
        call.body = request.upload;
        call.bodySize = request.upload->size();
    }
    call.destPath = request.destPath;

    const WebResponse response = sendWeb(call, m_cancelled, m_progress);
    if (!response.result.ok) return response.result;
    if (response.status >= 300) return serverFailure(response.status, response.body);
    if (response.status / 100 != 2) return storeFailure(StoreError::Other, QStringLiteral("InvalidResponse"));
    if (body) *body = response.body;
    return storeSuccess();
}

}
