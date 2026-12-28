#pragma once

#include "backup/blob_store.h"

#include <QDir>
#include <QFile>
#include <QTest>

namespace TestSupport {

inline QString writeFile(const QString& path, const QByteArray& content) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size()) return {};
    return path;
}

inline QByteArray readFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("<unreadable>");
}

inline void blobStoreConformance(Zalos::Core::Backup::BlobStore& store, const QString& scratch) {
    using Zalos::Core::Backup::StoreError;
    using Zalos::Core::Backup::StoreResult;

    const QDir dir(scratch);
    const QString first = writeFile(dir.filePath("first"), QByteArray("first\0content", 13));
    const QString second = writeFile(dir.filePath("second"), "second");
    const QString empty = writeFile(dir.filePath("empty"), {});
    const QString out = dir.filePath("out");
    QFile::remove(out);

    QStringList names{"stale"};
    StoreResult result = store.list("conformance/", &names);
    QVERIFY2(result.ok, qPrintable(result.error));
    QVERIFY(names.isEmpty());

    result = store.get("conformance/missing", out);
    QVERIFY(!result.ok);
    QCOMPARE(result.category, StoreError::NotFound);
    QVERIFY(!QFile::exists(out));

    result = store.put("conformance/a", first);
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(result.category, StoreError::None);
    QVERIFY(store.get("conformance/a", out).ok);
    QCOMPARE(readFile(out), readFile(first));

    QVERIFY(store.put("conformance/a", second).ok);
    QVERIFY(store.get("conformance/a", out).ok);
    QCOMPARE(readFile(out), QByteArray("second"));

    result = store.putIfAbsent("conformance/a", first);
    QVERIFY(!result.ok);
    QVERIFY(!result.retryable);
    QCOMPARE(result.category, StoreError::PreconditionFailed);
    QVERIFY(store.get("conformance/a", out).ok);
    QCOMPARE(readFile(out), QByteArray("second"));

    result = store.putIfAbsent("conformance/sub/b", empty);
    QVERIFY2(result.ok, qPrintable(result.error));
    QVERIFY(store.get("conformance/sub/b", out).ok);
    QCOMPARE(readFile(out), QByteArray());

    QVERIFY(store.list("conformance/", &names).ok);
    names.sort();
    QCOMPARE(names, (QStringList{"conformance/a", "conformance/sub/b"}));
    QVERIFY(store.list("conformance/su", &names).ok);
    QCOMPARE(names, QStringList{"conformance/sub/b"});

    QByteArray content(9 * 1024 * 1024, Qt::Uninitialized);
    for (qsizetype i = 0; i < content.size(); ++i) content[i] = char((i * 31) ^ (i >> 11));
    const QString large = writeFile(dir.filePath("large"), content);
    result = store.putIfAbsent("conformance/large", large);
    QVERIFY2(result.ok, qPrintable(result.error));
    QVERIFY(store.get("conformance/large", out).ok);
    QVERIFY(readFile(out) == content);
    result = store.put("conformance/large", large);
    QVERIFY2(result.ok, qPrintable(result.error));

    QVERIFY(store.list({}, &names).ok);
    names.sort();
    QCOMPARE(names, (QStringList{"conformance/a", "conformance/large", "conformance/sub/b"}));

    QVERIFY(store.remove("conformance/large").ok);
    QVERIFY(store.remove("conformance/a").ok);
    QVERIFY(store.remove("conformance/sub/b").ok);
    QVERIFY(store.remove("conformance/a").ok);
    QVERIFY(store.list("conformance/", &names).ok);
    QVERIFY(names.isEmpty());
}

}
