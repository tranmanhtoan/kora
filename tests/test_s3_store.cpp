#include "backup/s3_store.h"
#include "network/curl_runtime.h"
#include "test_blob_store.h"
#include "test_http_server.h"

#include <QCryptographicHash>
#include <QDeadlineTimer>
#include <QTemporaryDir>
#include <QTest>

#include <atomic>
#include <memory>

using namespace Zalos::Core::Backup;
namespace Curl = Zalos::Core::Network::Curl;
using TestSupport::HttpReply;
using TestSupport::HttpRequest;
using TestSupport::HttpServer;
using TestSupport::readFile;
using TestSupport::writeFile;

namespace {

QByteArray errorXml(const char* code) {
    return QByteArray("<?xml version=\"1.0\"?><Error><Code>") + code + "</Code><Message>x</Message></Error>";
}

S3Config configFor(const QUrl& endpoint) {
    S3Config config;
    config.endpoint = endpoint;
    config.region = "eu-test-1";
    config.bucket = "bucket";
    config.accessKey = "AKIDEXAMPLE";
    config.secretKey = "synthetic-secret";
    config.allowPlainHttp = true;
    config.retryDelayMs = 5;
    return config;
}

HttpServer::Handler always(const HttpReply& reply) {
    return [reply](const HttpRequest&, int) { return reply; };
}

QByteArray listPage(const QStringList& keys, const QByteArray& next) {
    QByteArray xml = "<?xml version=\"1.0\"?><ListBucketResult><Name>bucket</Name>";
    for (const QString& key : keys)
        xml += "<Contents><Key>" + key.toHtmlEscaped().toUtf8() + "</Key><Size>1</Size></Contents>";
    xml += next.isEmpty() ? QByteArray("<IsTruncated>false</IsTruncated>")
                          : "<IsTruncated>true</IsTruncated><NextContinuationToken>" + next + "</NextContinuationToken>";
    return xml + "</ListBucketResult>";
}

}

class TestS3Store : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        QVERIFY2(Curl::available(), qPrintable(Curl::unavailableReason()));
        QVERIFY2(Curl::supportsSigning(Curl::version()), qPrintable(Curl::version()));
    }

    void libcurlVersionCheck() {
        QVERIFY(Curl::supportsSigning("libcurl/7.87.0 OpenSSL/3.0"));
        QVERIFY(Curl::supportsSigning("libcurl/8.5.0"));
        QVERIFY(!Curl::supportsSigning("libcurl/7.81.0 OpenSSL/3.0"));
        QVERIFY(!Curl::supportsSigning("libcurl/7.75.0"));
        QVERIFY(!Curl::supportsSigning({}));
    }

    void signsRequestsWithPayloadHash() {
        HttpServer server(always({}));
        S3Config config = configFor(server.url());
        config.prefix = "/pre fix/";
        S3Store store(config);
        QTemporaryDir dir;
        const QByteArray content(3 * 1024 * 1024, 'z');
        qint64 sent = 0;
        qint64 total = 0;
        store.setUploadProgress([&](qint64 now, qint64 all) {
            sent = now;
            total = all;
        });

        const StoreResult result = store.put("d/a b+c%d", writeFile(dir.filePath("in"), content));
        QVERIFY2(result.ok, qPrintable(result.error));
        QVERIFY(store.remove("d/x").ok);

        const QList<HttpRequest> requests = server.requests();
        QCOMPARE(requests.size(), 2);
        QCOMPARE(requests[0].method, QByteArray("PUT"));
        QCOMPARE(requests[0].target, QByteArray("/bucket/pre%20fix/d/a%20b%2Bc%25d"));
        QCOMPARE(requests[0].body, content);
        QCOMPARE(requests[0].headers.value("x-amz-content-sha256"),
                 QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex());
        const QByteArray authorization = requests[0].headers.value("authorization");
        QVERIFY(authorization.startsWith("AWS4-HMAC-SHA256 Credential=AKIDEXAMPLE/"));
        QVERIFY(authorization.contains("/eu-test-1/s3/aws4_request"));
        QVERIFY(authorization.contains("SignedHeaders=host;x-amz-content-sha256;x-amz-date"));
        QVERIFY(!requests[0].headers.contains("if-none-match"));
        QCOMPARE(requests[1].method, QByteArray("DELETE"));
        QCOMPARE(requests[1].headers.value("x-amz-content-sha256"),
                 QCryptographicHash::hash({}, QCryptographicHash::Sha256).toHex());
        QCOMPARE(total, qint64(content.size()));
        QCOMPARE(sent, total);
    }

    void conditionalCreateSendsIfNoneMatch() {
        HttpServer server(always({412, errorXml("PreconditionFailed")}));
        S3Store store(configFor(server.url()));
        QTemporaryDir dir;
        const StoreResult result = store.putIfAbsent("key", writeFile(dir.filePath("in"), "k"));
        QCOMPARE(result.category, StoreError::PreconditionFailed);
        QCOMPARE(server.count(), 1);
        QCOMPARE(server.requests().first().headers.value("if-none-match"), QByteArray("*"));
        QVERIFY(server.requests().first().headers.value("authorization").contains("if-none-match"));
    }

    void mapsErrors_data() {
        QTest::addColumn<int>("status");
        QTest::addColumn<QByteArray>("code");
        QTest::addColumn<int>("category");
        QTest::addColumn<bool>("retryable");
        const auto row = [](int status, const char* code, StoreError category, bool retryable) {
            QTest::addRow("%d %s", status, code) << status << QByteArray(code) << int(category) << retryable;
        };
        row(403, "InvalidAccessKeyId", StoreError::Auth, false);
        row(403, "SignatureDoesNotMatch", StoreError::Auth, false);
        row(403, "AccessDenied", StoreError::Auth, false);
        row(400, "ExpiredToken", StoreError::Auth, false);
        row(401, "", StoreError::Auth, false);
        row(403, "RequestTimeTooSkewed", StoreError::ClockSkew, false);
        row(403, "QuotaExceeded", StoreError::Quota, false);
        row(400, "EntityTooLarge", StoreError::Quota, false);
        row(507, "", StoreError::Quota, false);
        row(404, "NoSuchBucket", StoreError::Other, false);
        row(404, "NoSuchKey", StoreError::NotFound, false);
        row(400, "InvalidArgument", StoreError::Other, false);
        row(501, "NotImplemented", StoreError::Other, false);
        row(400, "RequestTimeout", StoreError::Other, true);
        row(409, "ConditionalRequestConflict", StoreError::Other, true);
        row(429, "", StoreError::Other, true);
        row(500, "InternalError", StoreError::Other, true);
        row(503, "SlowDown", StoreError::Other, true);
    }

    void mapsErrors() {
        QFETCH(int, status);
        QFETCH(QByteArray, code);
        QFETCH(int, category);
        QFETCH(bool, retryable);
        HttpServer server(always({status, code.isEmpty() ? QByteArray() : errorXml(code.constData())}));
        S3Config config = configFor(server.url());
        config.maxAttempts = 3;
        S3Store store(config);
        QTemporaryDir dir;

        const StoreResult result = store.put("key", writeFile(dir.filePath("in"), "payload"));
        QVERIFY(!result.ok);
        QCOMPARE(int(result.category), category);
        QCOMPARE(result.retryable, retryable);
        QCOMPARE(result.error, code.isEmpty() ? QStringLiteral("HTTP %1").arg(status) : QString::fromLatin1(code));
        QCOMPARE(server.count(), retryable ? 3 : 1);
    }

    void retriesUntilSuccess() {
        HttpServer server([](const HttpRequest&, int index) {
            return index < 2 ? HttpReply{503, errorXml("SlowDown")} : HttpReply{200, "body"};
        });
        S3Store store(configFor(server.url()));
        QTemporaryDir dir;
        const QString out = dir.filePath("out");
        const StoreResult result = store.get("key", out);
        QVERIFY2(result.ok, qPrintable(result.error));
        QCOMPARE(server.count(), 3);
        QCOMPARE(readFile(out), QByteArray("body"));
    }

    void retriedUploadSendsWholeFile() {
        HttpServer server([](const HttpRequest&, int index) { return HttpReply{index == 0 ? 500 : 200}; });
        S3Store store(configFor(server.url()));
        QTemporaryDir dir;
        const QByteArray content(200000, 'q');
        QVERIFY(store.put("key", writeFile(dir.filePath("in"), content)).ok);
        QCOMPARE(server.count(), 2);
        QCOMPARE(server.requests().last().body, content);
    }

    void retryWindowStopsRetries() {
        HttpServer server(always({503}));
        S3Config config = configFor(server.url());
        config.retryDelayMs = 1000;
        config.retryWindowMs = 500;
        S3Store store(config);
        QVERIFY(!store.remove("key").ok);
        QCOMPARE(server.count(), 1);
    }

    void truncatedBodyLeavesNoFile() {
        HttpReply reply{200, "half"};
        reply.declaredLength = 100;
        HttpServer server(always(reply));
        S3Store store(configFor(server.url()));
        QTemporaryDir dir;
        const QString out = writeFile(dir.filePath("out"), "previous");
        const StoreResult result = store.get("key", out);
        QVERIFY(!result.ok);
        QCOMPARE(result.category, StoreError::Network);
        QVERIFY(result.retryable);
        QCOMPARE(server.count(), 4);
        QCOMPARE(readFile(out), QByteArray("previous"));
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden), QStringList{"out"});
    }

    void redirectsAreNotFollowed_data() {
        QTest::addColumn<int>("status");
        for (const int status : {301, 302, 303, 307, 308}) QTest::addRow("%d", status) << status;
    }

    void redirectsAreNotFollowed() {
        QFETCH(int, status);
        HttpServer target(always({}));
        HttpReply reply{status, errorXml("TemporaryRedirect")};
        reply.extraHeader = "Location: " + target.url().toEncoded() + "/bucket/key\r\n";
        HttpServer server(always(reply));
        S3Store store(configFor(server.url()));
        QTemporaryDir dir;
        const QString in = writeFile(dir.filePath("in"), "payload");

        for (const StoreResult& result : {store.put("key", in), store.get("key", dir.filePath("out")), store.remove("key")}) {
            QVERIFY(!result.ok);
            QCOMPARE(result.category, StoreError::Other);
            QCOMPARE(result.error, QString("TemporaryRedirect"));
        }
        QCOMPARE(server.count(), 3);
        QCOMPARE(target.count(), 0);
        QVERIFY(!QFile::exists(dir.filePath("out")));
    }

    void cancelBeforeStart() {
        HttpServer server(always({}));
        S3Store store(configFor(server.url()));
        store.setCancelCheck([]() { return true; });
        const StoreResult result = store.remove("key");
        QCOMPARE(result.error, QString("Cancelled"));
        QCOMPARE(server.count(), 0);
    }

    void cancelDuringUpload() {
        HttpReply reply;
        reply.declaredLength = 10;
        reply.stall = true;
        HttpServer server(always(reply));
        S3Store store(configFor(server.url()));
        std::atomic<bool> stop{false};
        store.setCancelCheck([&stop]() { return stop.load(); });
        store.setUploadProgress([&stop](qint64 sent, qint64) {
            if (sent > 0) stop = true;
        });
        QTemporaryDir dir;
        const StoreResult result = store.put("key", writeFile(dir.filePath("in"), QByteArray(8 * 1024 * 1024, 'u')));
        QVERIFY(!result.ok);
        QVERIFY(!result.retryable);
        QCOMPARE(result.error, QString("Cancelled"));
    }

    void cancelDuringDownload() {
        HttpReply reply{200, "half"};
        reply.declaredLength = 100;
        reply.stall = true;
        HttpServer server(always(reply));
        S3Store store(configFor(server.url()));
        const QDeadlineTimer deadline(300);
        store.setCancelCheck([&deadline]() { return deadline.hasExpired(); });
        QTemporaryDir dir;
        const StoreResult result = store.get("key", dir.filePath("out"));
        QCOMPARE(result.error, QString("Cancelled"));
        QVERIFY(!QFile::exists(dir.filePath("out")));
    }

    void cancelDuringBackoff() {
        HttpServer server(always({503}));
        S3Config config = configFor(server.url());
        config.retryDelayMs = 60000;
        S3Store store(config);
        const QDeadlineTimer deadline(300);
        store.setCancelCheck([&deadline]() { return deadline.hasExpired(); });
        const StoreResult result = store.remove("key");
        QCOMPARE(result.error, QString("Cancelled"));
        QCOMPARE(server.count(), 1);
    }

    void listFollowsContinuationTokens() {
        HttpServer server([](const HttpRequest&, int index) {
            return index == 0 ? HttpReply{200, listPage({"p/d/a&b", "p/d/c"}, "to/ken+=")}
                              : HttpReply{200, listPage({"p/d/e"}, {})};
        });
        S3Config config = configFor(server.url());
        config.prefix = "p";
        S3Store store(config);
        QStringList names;
        const StoreResult result = store.list("d/", &names);
        QVERIFY2(result.ok, qPrintable(result.error));
        QCOMPARE(names, (QStringList{"d/a&b", "d/c", "d/e"}));
        const QList<HttpRequest> requests = server.requests();
        QCOMPARE(requests.size(), 2);
        QCOMPARE(requests[0].target, QByteArray("/bucket?list-type=2&prefix=p%2Fd%2F"));
        QCOMPARE(requests[1].target, QByteArray("/bucket?continuation-token=to%2Fken%2B%3D&list-type=2&prefix=p%2Fd%2F"));
    }

    void listRejectsBrokenReplies_data() {
        QTest::addColumn<QByteArray>("body");
        QTest::addRow("not xml") << QByteArray("<html>portal</html>");
        QTest::addRow("cut off") << QByteArray("<ListBucketResult><Contents><Key>a");
        QTest::addRow("no token") << QByteArray("<ListBucketResult><IsTruncated>true</IsTruncated></ListBucketResult>");
        QTest::addRow("same token") << listPage({"a"}, "again");
    }

    void listRejectsBrokenReplies() {
        QFETCH(QByteArray, body);
        HttpServer server(always({200, body}));
        S3Store store(configFor(server.url()));
        QStringList names{"stale"};
        const StoreResult result = store.list({}, &names);
        QVERIFY(!result.ok);
        QCOMPARE(result.error, QString("InvalidResponse"));
        QVERIFY(names.isEmpty());
    }

    void readsVersioning_data() {
        QTest::addColumn<int>("status");
        QTest::addColumn<QByteArray>("body");
        QTest::addColumn<int>("expected");
        const QByteArray open = "<VersioningConfiguration>";
        const QByteArray close = "</VersioningConfiguration>";
        QTest::addRow("enabled") << 200 << open + "<Status>Enabled</Status>" + close << int(Versioning::Enabled);
        QTest::addRow("suspended") << 200 << open + "<Status>Suspended</Status>" + close << int(Versioning::Suspended);
        QTest::addRow("off") << 200 << open + close << int(Versioning::Off);
        QTest::addRow("denied") << 403 << errorXml("AccessDenied") << int(Versioning::Unknown);
        QTest::addRow("garbage") << 200 << QByteArray("ok") << int(Versioning::Unknown);
    }

    void readsVersioning() {
        QFETCH(int, status);
        QFETCH(QByteArray, body);
        QFETCH(int, expected);
        HttpServer server(always({status, body}));
        S3Store store(configFor(server.url()));
        QCOMPARE(int(store.versioning()), expected);
        QCOMPARE(server.requests().first().target, QByteArray("/bucket?versioning="));
    }

    void refusesInsecureOrBrokenConfig() {
        HttpServer server(always({}));
        S3Config config = configFor(server.url());
        config.allowPlainHttp = false;
        QCOMPARE(S3Store(config).remove("key").error, QString("InsecureEndpoint"));

        config = configFor(QUrl("http://203.0.114.7:9000"));
        QCOMPARE(S3Store(config).remove("key").error, QString("InsecureEndpoint"));

        config = configFor(QUrl("http://storage.example.com"));
        QCOMPARE(S3Store(config).remove("key").error, QString("InsecureEndpoint"));

        config = configFor(server.url());
        config.accessKey = "a:b";
        QCOMPARE(S3Store(config).remove("key").error, QString("InvalidConfig"));
        config = configFor(server.url());
        config.bucket = "a/b";
        QCOMPARE(S3Store(config).remove("key").error, QString("InvalidConfig"));
        config = configFor(QUrl("ftp://127.0.0.1"));
        QCOMPARE(S3Store(config).remove("key").error, QString("InvalidConfig"));

        S3Store store(configFor(server.url()));
        for (const char* name : {"", "a//b", "../a", "a/.", "a\nb"}) QCOMPARE(store.remove(name).error, QString("InvalidName"));
        QCOMPARE(server.count(), 0);
    }

    void unreachableServerIsOffline() {
        QUrl closed;
        {
            HttpServer server(always({}));
            closed = server.url();
        }
        const StoreResult result = S3Store(configFor(closed)).remove("key");
        QCOMPARE(result.category, StoreError::Network);
        QCOMPARE(result.error, QString("Offline"));
        QVERIFY(result.retryable);
    }

    void tlsFailureIsNotRetried() {
        HttpServer server(always({}));
        QUrl url = server.url();
        url.setScheme("https");
        S3Config config = configFor(url);
        config.connectTimeoutMs = 2000;
        const StoreResult result = S3Store(config).remove("key");
        QCOMPARE(result.category, StoreError::Network);
        QCOMPARE(result.error, QString("TlsError"));
        QVERIFY(!result.retryable);
    }

    void missingSourceFile() {
        HttpServer server(always({}));
        const StoreResult result = S3Store(configFor(server.url())).put("key", "/nonexistent/file");
        QCOMPARE(result.error, QString("LocalReadFailed"));
        QCOMPARE(server.count(), 0);
    }

    void unwritableDestination() {
        HttpServer server(always({200, "body"}));
        const StoreResult result = S3Store(configFor(server.url())).get("key", "/nonexistent/file");
        QCOMPARE(result.error, QString("LocalWriteFailed"));
    }
};

QTEST_GUILESS_MAIN(TestS3Store)
#include "test_s3_store.moc"
