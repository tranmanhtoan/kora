#pragma once

#include "blob_store.h"

#include <QByteArray>
#include <QHash>
#include <QList>

#include <functional>

class QIODevice;

namespace Zalos::Core::Backup {

struct WebRequest {
    QByteArray method{"GET"};
    QByteArray url;
    QList<QByteArray> headers;
    QByteArray proxy;
    QIODevice* body{nullptr};
    qint64 bodyOffset{0};
    qint64 bodySize{0};
    QString destPath;
    QByteArray awsSigV4;
    QByteArray userPassword;
    int connectTimeoutMs{30000};
    int stallTimeoutMs{120000};
};

struct WebResponse {
    StoreResult result;
    int status{0};
    QByteArray body;
    QHash<QByteArray, QByteArray> headers;
};

struct RetryPolicy {
    int maxAttempts{4};
    int delayMs{500};
    int windowMs{600000};
};

StoreResult storeSuccess();
StoreResult storeFailure(StoreError category, const QString& error, bool retryable = false);
StoreResult storeCancelled();
bool isValidObjectName(const QString& name);
WebResponse sendWeb(const WebRequest& request, const std::function<bool()>& cancelled,
                    const std::function<void(qint64 sent, qint64 total)>& progress = {});
bool waitUnlessCancelled(int ms, const std::function<bool()>& cancelled);
StoreResult retryStore(const RetryPolicy& policy, const std::function<bool()>& cancelled,
                       const std::function<StoreResult(int* waitMs)>& attempt);

}
