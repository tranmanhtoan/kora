#include "cloud_store.h"

#include <QBuffer>

namespace Zalos::Core::Backup {

namespace {

constexpr int kMaxRetryAfterSeconds = 600;

int retryAfterMs(const WebResponse& response) {
    return qBound(0, response.headers.value("retry-after").toInt(), kMaxRetryAfterSeconds) * 1000;
}

}

CloudStore::CloudStore(std::shared_ptr<CloudSession> session, QByteArray proxy, std::function<bool()> cancelled)
    : m_session(std::move(session)), m_proxy(std::move(proxy)), m_cancelled(std::move(cancelled)) {}

StoreResult CloudStore::call(WebRequest request, WebResponse* response, bool authorize, const RetryPolicy& policy) {
    request.proxy = m_proxy;
    const QList<QByteArray> headers = request.headers;
    return retryStore(policy, m_cancelled, [&](int* waitMs) {
        for (bool renewed = false;; renewed = true) {
            if (authorize) {
                QByteArray token;
                StoreResult signedIn = m_session->accessToken(m_proxy, m_cancelled, &token);
                signedIn.retryable = false;
                if (!signedIn.ok) return signedIn;
                request.headers = headers;
                request.headers << "Authorization: Bearer " + token;
            }
            *response = sendWeb(request, m_cancelled);
            if (!response->result.ok) return response->result;
            const int status = response->status;
            if (status / 100 == 2 || status == 302 || status == 308) return storeSuccess();
            if (status == 401 && authorize && !renewed) {
                m_session->dropAccessToken();
                continue;
            }
            *waitMs = retryAfterMs(*response);
            return serverFailure(*response);
        }
    });
}

StoreResult CloudStore::sendBody(const QByteArray& method, const QByteArray& url, const QList<QByteArray>& headers,
                                 const QByteArray& body, WebResponse* response) {
    QBuffer buffer;
    buffer.setData(body);
    buffer.open(QIODevice::ReadOnly);
    WebRequest request;
    request.method = method;
    request.url = url;
    request.headers = headers;
    request.body = &buffer;
    request.bodySize = body.size();
    return call(request, response);
}

StoreResult CloudStore::uploadChunks(const QByteArray& session, bool authorize, QIODevice& data, qint64 chunkSize,
                                     const WebRequest& progressQuery,
                                     const std::function<qint64(const WebResponse&)>& received) {
    const qint64 total = data.size();
    qint64 offset = 0;
    bool ask = false;
    for (int failures = 0;;) {
        WebRequest request = progressQuery;
        if (!ask) {
            const qint64 size = qMin(chunkSize, total - offset);
            request = {};
            request.method = "PUT";
            request.url = session;
            request.body = &data;
            request.bodyOffset = offset;
            request.bodySize = size;
            request.headers << "Content-Range: bytes " + QByteArray::number(offset) + '-'
                                   + QByteArray::number(offset + size - 1) + '/' + QByteArray::number(total);
        }
        WebResponse response;
        const StoreResult result = call(request, &response, authorize, {1, 0, 0});
        if (result.ok) {
            const qint64 next = received(response);
            if (next < 0) return result;
            if (next > offset) failures = 0;
            else if (++failures >= m_retry.maxAttempts)
                return storeFailure(StoreError::Other, QStringLiteral("InvalidResponse"));
            offset = next;
            ask = offset >= total;
            continue;
        }
        if (!result.retryable || ++failures >= m_retry.maxAttempts) return result;
        if (!waitUnlessCancelled(qMax(m_retry.delayMs, retryAfterMs(response)), m_cancelled)) return storeCancelled();
        ask = true;
    }
}

QByteArray CloudStore::api(const QByteArray& path) const {
    return m_session->app().apiUrl.toEncoded() + path;
}

}
