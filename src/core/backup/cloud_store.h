#pragma once

#include "blob_store.h"
#include "oauth_loopback.h"
#include "store_http.h"

#include <memory>

namespace Zalos::Core::Backup {

class CloudStore : public BlobStore {
public:
    StoreResult put(const QString& name, const QString& sourcePath) override { return upload(name, sourcePath, false); }
    StoreResult putIfAbsent(const QString& name, const QString& sourcePath) override { return upload(name, sourcePath, true); }
    void setRetryForTesting(const RetryPolicy& retry) { m_retry = retry; }

protected:
    CloudStore(std::shared_ptr<CloudSession> session, QByteArray proxy, std::function<bool()> cancelled);

    virtual StoreResult upload(const QString& name, const QString& sourcePath, bool createOnly) = 0;
    virtual StoreResult serverFailure(const WebResponse& response) const = 0;

    StoreResult call(WebRequest request, WebResponse* response, bool authorize, const RetryPolicy& policy);
    StoreResult call(const WebRequest& request, WebResponse* response) { return call(request, response, true, m_retry); }
    StoreResult sendBody(const QByteArray& method, const QByteArray& url, const QList<QByteArray>& headers,
                         const QByteArray& body, WebResponse* response);
    StoreResult uploadChunks(const QByteArray& session, bool authorize, QIODevice& data, qint64 chunkSize,
                             const WebRequest& progressQuery, const std::function<qint64(const WebResponse&)>& received);
    QByteArray api(const QByteArray& path) const;
    bool trusted(const QByteArray& url) const { return url.startsWith(api("/")); }

private:
    std::shared_ptr<CloudSession> m_session;
    QByteArray m_proxy;
    std::function<bool()> m_cancelled;
    RetryPolicy m_retry;
};

}
