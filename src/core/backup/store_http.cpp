#include "store_http.h"

#include "network/curl_runtime.h"

#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QIODevice>
#include <QSaveFile>
#include <QSemaphore>

#include <algorithm>

namespace Zalos::Core::Backup {

namespace Curl = Network::Curl;

namespace {

constexpr qsizetype kMaxReplySize = 16 * 1024 * 1024;

StoreResult transportFailure(const Curl::Result& result) {
    switch (result.code) {
    case Curl::CouldntResolveProxy:
    case Curl::CouldntResolveHost:
    case Curl::CouldntConnect:
        return storeFailure(StoreError::Network, QStringLiteral("Offline"), true);
    case Curl::SslConnectError:
    case Curl::SslCertProblem:
    case Curl::SslCipher:
    case Curl::PeerFailedVerification:
    case Curl::SslCacertBadFile:
    case Curl::SslIssuerError:
    case Curl::SslPinnedPubKeyNotMatch:
    case Curl::SslInvalidCertStatus:
        return storeFailure(StoreError::Network, QStringLiteral("TlsError"));
    case Curl::UnsupportedProtocol:
    case Curl::NotBuiltIn:
    case Curl::UnknownOption:
        return storeFailure(StoreError::Other, result.message);
    case Curl::UrlMalformat:
        return storeFailure(StoreError::Other, QStringLiteral("InvalidConfig"));
    default:
        return storeFailure(StoreError::Network, QStringLiteral("ConnectionLost"), true);
    }
}

}

StoreResult storeSuccess() {
    return {true, false, {}, StoreError::None};
}

StoreResult storeFailure(StoreError category, const QString& error, bool retryable) {
    return {false, retryable, error, category};
}

StoreResult storeCancelled() {
    return storeFailure(StoreError::Other, QStringLiteral("Cancelled"));
}

bool isValidObjectName(const QString& name) {
    const QStringList parts = name.split(QLatin1Char('/'));
    const bool badPart = std::any_of(parts.begin(), parts.end(), [](const QString& part) {
        return part.isEmpty() || part == QLatin1String(".") || part == QLatin1String("..");
    });
    return !badPart && std::none_of(name.begin(), name.end(), [](QChar c) { return c.unicode() < 0x20 || c.unicode() == 0x7f; });
}

WebResponse sendWeb(const WebRequest& request, const std::function<bool()>& cancelled,
                    const std::function<void(qint64, qint64)>& progress) {
    Curl::Transfer transfer;
    transfer.url = request.url;
    transfer.proxy = request.proxy;
    transfer.direct = request.url.startsWith("http://") && request.proxy.isEmpty();
    transfer.decodeContent = false;
    transfer.connectTimeoutMs = request.connectTimeoutMs;
    transfer.stallTimeoutMs = request.stallTimeoutMs;
    transfer.awsSigV4 = request.awsSigV4;
    transfer.userPassword = request.userPassword;
    transfer.headers = request.headers;

    WebResponse response;
    Curl::Callbacks callbacks;
    callbacks.cancelled = cancelled;
    bool localReadFailed = false;
    qint64 left = request.bodySize;
    QIODevice* source = request.body;
    if (source || request.method == "POST" || request.method == "PUT") {
        if (source && !source->seek(request.bodyOffset)) {
            response.result = storeFailure(StoreError::Other, QStringLiteral("LocalReadFailed"));
            return response;
        }
        transfer.uploadSize = source ? request.bodySize : 0;
        if (request.method != "PUT") transfer.method = request.method;
        callbacks.read = [source, &left, &localReadFailed](char* data, qint64 capacity) {
            if (!source || left == 0) return qint64(0);
            const qint64 read = source->read(data, qMin(capacity, left));
            localReadFailed = read <= 0;
            if (localReadFailed) return qint64(-1);
            left -= read;
            return read;
        };
        callbacks.seek = [source, &left, offset = request.bodyOffset, size = request.bodySize](qint64 position) {
            left = size - position;
            return !source || source->seek(offset + position);
        };
        callbacks.uploadProgress = progress;
    } else if (request.method != "GET") {
        transfer.method = request.method;
    }

    QSaveFile file(request.destPath);
    if (!request.destPath.isEmpty() && !file.open(QIODevice::WriteOnly)) {
        response.result = storeFailure(StoreError::Other, QStringLiteral("LocalWriteFailed"));
        return response;
    }

    int status = 0;
    bool localWriteFailed = false;
    bool replyTooLarge = false;
    callbacks.headerLine = [&status, &response](const QByteArray& line) {
        if (line.startsWith("HTTP/")) {
            status = line.split(' ').value(1).trimmed().toInt();
            response.headers.clear();
            return;
        }
        const qsizetype colon = line.indexOf(':');
        if (colon > 0) response.headers.insert(line.left(colon).toLower(), line.mid(colon + 1).trimmed());
    };
    callbacks.data = [&](const char* data, qsizetype size) {
        if (status / 100 == 2 && !request.destPath.isEmpty()) {
            localWriteFailed = file.write(data, size) != size;
            return !localWriteFailed;
        }
        replyTooLarge = response.body.size() + size > kMaxReplySize;
        if (!replyTooLarge) response.body.append(data, size);
        return !replyTooLarge;
    };

    const Curl::Result result = Curl::perform(transfer, callbacks);
    if (localReadFailed) {
        response.result = storeFailure(StoreError::Other, QStringLiteral("LocalReadFailed"));
    } else if (localWriteFailed) {
        response.result = storeFailure(StoreError::Other, QStringLiteral("LocalWriteFailed"));
    } else if (replyTooLarge) {
        response.result = storeFailure(StoreError::Other, QStringLiteral("InvalidResponse"));
    } else if (result.code != Curl::Ok && cancelled && cancelled()) {
        response.result = storeCancelled();
    } else {
        response.status = result.httpStatus;
        if (result.httpStatus >= 300) response.result = storeSuccess();
        else if (result.code != Curl::Ok) response.result = transportFailure(result);
        else if (result.httpStatus / 100 == 2 && !request.destPath.isEmpty() && !file.commit())
            response.result = storeFailure(StoreError::Other, QStringLiteral("LocalWriteFailed"));
        else response.result = storeSuccess();
    }
    return response;
}

bool waitUnlessCancelled(int ms, const std::function<bool()>& cancelled) {
    const auto stopped = [&cancelled] { return cancelled && cancelled(); };
    QSemaphore never;
    for (QDeadlineTimer deadline(ms); !deadline.hasExpired();) {
        if (stopped()) return false;
        never.tryAcquire(1, int(qBound(qint64(0), deadline.remainingTime(), qint64(50))));
    }
    return !stopped();
}

StoreResult retryStore(const RetryPolicy& policy, const std::function<bool()>& cancelled,
                       const std::function<StoreResult(int* waitMs)>& attempt) {
    QElapsedTimer elapsed;
    elapsed.start();
    int delay = policy.delayMs;
    for (int tries = 1;; ++tries) {
        if (cancelled && cancelled()) return storeCancelled();
        int asked = 0;
        const StoreResult result = attempt(&asked);
        const int wait = qMax(delay, asked);
        if (result.ok || !result.retryable || tries >= policy.maxAttempts || elapsed.elapsed() + wait > policy.windowMs)
            return result;
        if (!waitUnlessCancelled(wait, cancelled)) return storeCancelled();
        delay *= 2;
    }
}

}
