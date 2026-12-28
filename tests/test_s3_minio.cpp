#include "backup/s3_store.h"
#include "test_blob_store.h"
#include "test_minio.h"

#include <QCryptographicHash>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>

using namespace Zalos::Core::Backup;
using TestSupport::readFile;
using TestSupport::writeFile;

namespace {

qint64 memoryKiB(const char* field) {
    QFile status("/proc/self/status");
    if (!status.open(QIODevice::ReadOnly)) return -1;
    for (const QByteArray& line : status.readAll().split('\n')) {
        if (line.startsWith(field)) return line.simplified().split(' ').value(1).toLongLong();
    }
    return -1;
}

bool resetPeakMemory() {
    QFile file("/proc/self/clear_refs");
    return file.open(QIODevice::WriteOnly) && file.write("5") == 1;
}

QByteArray fileHash(const QString& path) {
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file)) return {};
    return hash.result();
}

}

class TestS3Minio : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_scratch;
    TestSupport::MinioServer m_minio;

    S3Config config(const QString& bucket) const { return m_minio.config(bucket); }

private slots:
    void initTestCase() {
        if (TestSupport::MinioServer::binary().isEmpty())
            QSKIP("MinIO is not installed: run scripts/ci/fetch-minio.sh or set ZALOS_MINIO");

        QVERIFY(m_scratch.isValid());
        const QString error = m_minio.start();
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(m_minio.signedPut("/versioned", {}), 200);
    }

    void conformancePathStyle() {
        S3Config out = config("backup");
        out.prefix = "path style/tin nhắn";
        S3Store store(out);
        TestSupport::blobStoreConformance(store, m_scratch.path());
    }

    void conformanceVirtualHost() {
        S3Config out = config("backup");
        out.endpoint.setHost("localhost");
        out.pathStyle = false;
        out.prefix = "virtual";
        S3Store store(out);
        TestSupport::blobStoreConformance(store, m_scratch.path());
    }

    void everyNameCharacter() {
        QString ascii;
        for (char c = 0x20; c < 0x7f; ++c) {
            if (c != '/') ascii += QLatin1Char(c);
        }
        const QStringList wanted{"chars/" + ascii, "chars/tin nhắn đã gửi 😀", "chars/ leading and trailing ",
                                 "chars/a+b c%20d=e&f?g#h", "chars/d/0f/AZaz09-_.~"};
        S3Config out = config("backup");
        out.prefix = "names +&=%";
        S3Store store(out);
        const QString in = writeFile(m_scratch.filePath("name-in"), "name");
        for (const QString& name : wanted) {
            StoreResult result = store.put(name, in);
            QVERIFY2(result.ok, qPrintable(name + ": " + result.error));
            result = store.get(name, m_scratch.filePath("name-out"));
            QVERIFY2(result.ok, qPrintable(name + ": " + result.error));
            QCOMPARE(readFile(m_scratch.filePath("name-out")), QByteArray("name"));
            QStringList names;
            result = store.list(name, &names);
            QVERIFY2(result.ok, qPrintable(name + ": " + result.error));
            QCOMPARE(names, QStringList{name});
        }
        QStringList names;
        QVERIFY(store.list("chars/", &names).ok);
        QStringList sorted = wanted;
        sorted.sort();
        names.sort();
        QCOMPARE(names, sorted);
        for (const QString& name : wanted) QVERIFY(store.remove(name).ok);
        QVERIFY(store.list("chars/", &names).ok);
        QVERIFY(names.isEmpty());
    }

    void listsMoreThanOnePage() {
        S3Store store(config("backup"));
        const QString in = writeFile(m_scratch.filePath("many-in"), "x");
        QStringList wanted;
        for (int i = 0; i < 1005; ++i) {
            wanted << QStringLiteral("many/%1").arg(i, 4, 10, QLatin1Char('0'));
            const StoreResult result = store.put(wanted.last(), in);
            QVERIFY2(result.ok, qPrintable(result.error));
        }
        QStringList names;
        const StoreResult result = store.list("many/", &names);
        QVERIFY2(result.ok, qPrintable(result.error));
        names.sort();
        QCOMPARE(names, wanted);
    }

    void largeFileUsesConstantMemory() {
        constexpr int kMiB = 100;
        const QString in = m_scratch.filePath("large-in");
        const QString out = m_scratch.filePath("large-out");
        {
            QFile file(in);
            QVERIFY(file.open(QIODevice::WriteOnly));
            QByteArray block(1024 * 1024, Qt::Uninitialized);
            for (int i = 0; i < kMiB; ++i) {
                QRandomGenerator::global()->fillRange(reinterpret_cast<quint32*>(block.data()), block.size() / 4);
                QCOMPARE(file.write(block), qint64(block.size()));
            }
        }
        S3Store store(config("backup"));
        QVERIFY(resetPeakMemory());
        const qint64 before = memoryKiB("VmRSS:");
        StoreResult result = store.put("large", in);
        QVERIFY2(result.ok, qPrintable(result.error));
        result = store.get("large", out);
        QVERIFY2(result.ok, qPrintable(result.error));
        const qint64 grown = memoryKiB("VmHWM:") - before;
        qInfo("peak memory growth for %d MiB: %lld KiB", kMiB, static_cast<long long>(grown));
        QVERIFY(before > 0);
        QVERIFY(grown < 24 * 1024);
        QCOMPARE(fileHash(out), fileHash(in));
        QVERIFY(store.remove("large").ok);
    }

    void reportsVersioning() {
        S3Store store(config("versioned"));
        StoreResult result;
        QCOMPARE(store.versioning(&result), Versioning::Off);
        QVERIFY2(result.ok, qPrintable(result.error));
        const auto set = [this](const char* status) {
            return m_minio.signedPut("/versioned?versioning=",
                             QByteArray("<VersioningConfiguration><Status>") + status + "</Status></VersioningConfiguration>");
        };
        QCOMPARE(set("Enabled"), 200);
        QCOMPARE(store.versioning(), Versioning::Enabled);
        TestSupport::blobStoreConformance(store, m_scratch.path());
        QCOMPARE(set("Suspended"), 200);
        QCOMPARE(store.versioning(), Versioning::Suspended);
    }

    void testsConnection() {
        S3Config out = config("backup");
        out.prefix = "probe";
        S3Store store(out);
        const StoreResult result = store.testConnection();
        QVERIFY2(result.ok, qPrintable(result.error));
        QStringList names;
        QVERIFY(store.list({}, &names).ok);
        QVERIFY(names.isEmpty());
    }

    void reportsRealErrors() {
        S3Config out = config("backup");
        out.secretKey = "wrong-secret";
        StoreResult result = S3Store(out).testConnection();
        QCOMPARE(result.category, StoreError::Auth);
        QCOMPARE(result.error, QString("SignatureDoesNotMatch"));

        out = config("backup");
        out.accessKey = "unknown-user";
        result = S3Store(out).testConnection();
        QCOMPARE(result.category, StoreError::Auth);
        QCOMPARE(result.error, QString("InvalidAccessKeyId"));

        result = S3Store(config("no-such-bucket")).testConnection();
        QCOMPARE(result.category, StoreError::Other);
        QCOMPARE(result.error, QString("NoSuchBucket"));
    }
};

QTEST_GUILESS_MAIN(TestS3Minio)
#include "test_s3_minio.moc"
