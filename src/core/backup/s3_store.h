#pragma once

#include "blob_store.h"

#include <QByteArray>
#include <QUrl>

#include <functional>

class QIODevice;

namespace Zalos::Core::Backup {

struct S3Config {
    QUrl endpoint;
    QString region;
    QString bucket;
    QString prefix;
    QString accessKey;
    QString secretKey;
    bool pathStyle{true};
    bool allowPlainHttp{false};
    QByteArray proxy;
    int maxAttempts{4};
    int retryDelayMs{500};
    int retryWindowMs{600000};
    int connectTimeoutMs{30000};
    int stallTimeoutMs{120000};
};

enum class Versioning { Enabled, Suspended, Off, Unknown };

class S3Store : public BlobStore {
public:
    explicit S3Store(S3Config config);

    void setCancelCheck(std::function<bool()> cancelled);
    void setUploadProgress(std::function<void(qint64 sent, qint64 total)> progress);

    StoreResult put(const QString& name, const QString& sourcePath) override;
    StoreResult putIfAbsent(const QString& name, const QString& sourcePath) override;
    StoreResult get(const QString& name, const QString& destPath) override;
    StoreResult remove(const QString& name) override;
    StoreResult list(const QString& prefix, QStringList* names) override;

    StoreResult testConnection();
    Versioning versioning(StoreResult* result = nullptr);

private:
    struct Request {
        QByteArray method;
        QString key;
        QByteArray query;
        QIODevice* upload{nullptr};
        QByteArray payloadHash;
        bool createOnly{false};
        QString destPath;
    };

    StoreResult checkConfig() const;
    StoreResult upload(const QString& name, const QString& sourcePath, bool createOnly);
    StoreResult send(const Request& request, QByteArray* body = nullptr);
    StoreResult attempt(const Request& request, QByteArray* body);
    QByteArray url(const Request& request) const;
    QString objectKey(const QString& name) const;
    bool cancelled() const;

    S3Config m_config;
    std::function<bool()> m_cancelled;
    std::function<void(qint64, qint64)> m_progress;
};

}
