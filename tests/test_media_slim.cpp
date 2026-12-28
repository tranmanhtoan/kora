#include "backup/backup_media.h"
#include "db/sqlite_db.h"
#include "offline/media_archive.h"
#include "offline/media_slim.h"

#include <QBuffer>
#include <QGuiApplication>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include <filesystem>

using namespace Zalos::Core;
using Offline::MediaArchive;
namespace Slim = Offline::Slim;

namespace {

const QString kThread = QStringLiteral("c-1");

QString urlOf(const QString& name) {
    return QStringLiteral("https://f1.zdn.vn/thu/") + name;
}

QByteArray photo(int seed) {
    QImage image(320, 240, QImage::Format_RGB32);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x)
            image.setPixel(x, y, qRgb((x * seed) % 256, (y * 3 + seed) % 256, (x * y / (seed + 1)) % 256));
    }
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "JPEG", 90);
    return bytes;
}

QByteArray contentAt(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool sameFile(const QString& a, const QString& b) {
    std::error_code error;
    return std::filesystem::equivalent(QFileInfo(a).filesystemFilePath(), QFileInfo(b).filesystemFilePath(), error);
}

struct Kept {
    QTemporaryDir dir;
    MediaArchive archive;

    Kept() {
        archive.setBaseDirectoryForTesting(dir.filePath("media"));
        archive.setSlimVideos(false);
        archive.bindAccount(QStringLiteral("u-slim"));
    }
    ~Kept() { archive.setSlimVideos(false); }

    QString add(const QString& name, const QByteArray& bytes, const QString& kind = QStringLiteral("photos"),
                const QString& conv = kThread) {
        const QString source = dir.filePath("source");
        QFile file(source);
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) return {};
        file.close();
        return archive.restoreFile(urlOf(name), source, conv, "m-" + name, "c-" + name, kind, {}, 1700000000000LL);
    }

    qint64 number(const QString& name, const QString& column) const {
        const Db::Database db = Db::Database::open(archive.indexDatabasePath(), Db::OpenMode::ReadOnly, 5000);
        Db::Query q(db);
        q.prepare(QStringLiteral("SELECT %1 FROM media_items WHERE url_hash = ?1;").arg(column));
        q.bindText(1, MediaArchive::urlHashOf(urlOf(name)));
        return q.exec() && q.next() ? q.int64At(0) : -1;
    }

    bool settles(const QString& name, int state) {
        return QTest::qWaitFor([&]() {
            archive.slimNowForTesting();
            return number(name, "slim") == state;
        }, 60000);
    }
};

}

class TestMediaSlim : public QObject {
    Q_OBJECT

private slots:
    void aPhotoKeepsEveryPixel() {
        const QByteArray original = photo(7);
        const auto slim = Slim::optimizedJpeg(original);
#ifdef Q_OS_WIN
        QVERIFY(slim.has_value());
#else
        if (!slim) QSKIP("built without TurboJPEG 3");
#endif
        QVERIFY(slim->size() < original.size());
        QCOMPARE(QImage::fromData(*slim), QImage::fromData(original));
        QVERIFY(!Slim::optimizedJpeg(*slim).has_value());

        QVERIFY(!Slim::optimizedJpeg(original + QByteArray("a clip stored behind the picture")).has_value());
        QVERIFY(!Slim::optimizedJpeg(original.left(original.size() / 2)).has_value());
        QVERIFY(!Slim::optimizedJpeg(QByteArray("\xFF\xD8\xFF\xE0", 4)).has_value());
        QVERIFY(!Slim::optimizedJpeg(QByteArray("\x89PNG\r\n", 6)).has_value());
        QVERIFY(!Slim::optimizedJpeg({}).has_value());
    }

    void equalPhotosShareTheirSpace() {
        Kept kept;
        const QByteArray bytes = photo(5);
        const QString first = kept.add("a.jpg", bytes);
        const QString second = kept.add("b.jpg", bytes, "photos", "c-2");
        const QString other = kept.add("c.jpg", photo(9));
        const QString document = kept.add("d.pdf", bytes, "files");
        const QString copy = kept.add("e.pdf", bytes, "files");
        kept.archive.refreshStatsNow();
        const qint64 before = kept.archive.totalBytes();
        QVERIFY(kept.settles("a.jpg", Slim::Checked) && kept.settles("b.jpg", Slim::Checked) && kept.settles("c.jpg", Slim::Checked));

        QVERIFY(sameFile(first, second));
        QVERIFY(!sameFile(first, other));
        QVERIFY(!sameFile(document, copy));
        QCOMPARE(contentAt(document), bytes);
        QCOMPARE(QImage(second), QImage::fromData(bytes));
        for (const char* name : {"a.jpg", "b.jpg", "c.jpg"}) {
            QCOMPARE(kept.number(name, "size_bytes"), QFileInfo(kept.archive.localPathForUrl(urlOf(name))).size());
        }

        kept.archive.refreshStatsNow();
        QCOMPARE(kept.archive.totalFiles(), 5);
        QCOMPARE(kept.archive.totalBytes(), QFileInfo(first).size() + QFileInfo(other).size() + 2 * bytes.size());
        QCOMPARE(kept.archive.savedBytes(), before - kept.archive.totalBytes());

        kept.archive.removeForMessage(kThread, "m-a.jpg", "c-a.jpg");
        QVERIFY(!QFileInfo::exists(first));
        QCOMPARE(QImage(second), QImage::fromData(bytes));
        kept.archive.refreshStatsNow();
        QCOMPARE(kept.archive.totalBytes(), QFileInfo(second).size() + QFileInfo(other).size() + 2 * bytes.size());
    }

    void backupAndRestoreStillAcceptThePhoto() {
        Kept kept;
        const QByteArray bytes = photo(11);
        const QString path = kept.add("a.jpg", bytes);
        kept.add("b.pdf", bytes, "files");
        QVERIFY(kept.settles("a.jpg", Slim::Checked));

        const auto files = Backup::archivedMedia(kept.archive.indexDatabasePath(), kept.archive.accountDirectory());
        QCOMPARE(files.size(), 2);
        const auto plan = Backup::planUploads(files, {MediaArchive::urlHashOf(urlOf("a.jpg"))}, 1 << 30);
        QCOMPARE(plan.uploads.size(), 1);
        QCOMPARE(plan.uploads.first().size, QFileInfo(path).size());

        QVERIFY(QFile::remove(path));
        QCOMPARE(kept.add("a.jpg", bytes), path);
        QCOMPARE(kept.number("a.jpg", "slim"), qint64(Slim::Untouched));
        QVERIFY(QFile::remove(kept.archive.localPathForUrl(urlOf("b.pdf"))));
        QVERIFY(kept.add("b.pdf", bytes.left(100), "files").isEmpty());
    }

    void anInterruptedRewriteIsRepaired() {
        Kept kept;
        const QString path = kept.add("a.jpg", photo(13));
        const auto slim = Slim::optimizedJpeg(contentAt(path));
        if (!slim) QSKIP("built without TurboJPEG 3");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(*slim) == slim->size());
        file.close();
        QVERIFY(kept.number("a.jpg", "size_bytes") != slim->size());
        QVERIFY(kept.settles("a.jpg", Slim::Checked));
        QCOMPARE(kept.number("a.jpg", "size_bytes"), slim->size());
    }

    void anOldIndexIsUpgraded() {
        QTemporaryDir dir;
        MediaArchive archive;
        archive.setBaseDirectoryForTesting(dir.path());
        const QString account = dir.filePath(MediaArchive::accountHashOf("u-old"));
        QVERIFY(QDir().mkpath(account + "/photos"));
        const QByteArray bytes = photo(3);
        const QString hash = MediaArchive::urlHashOf(urlOf("old.jpg"));
        QFile file(account + "/photos/" + hash + ".jpg");
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size());
        file.close();
        {
            Db::Database db = Db::Database::open(account + "/media_index.db", Db::OpenMode::ReadWriteCreate);
            QVERIFY(db.execScript(QStringLiteral(
                "CREATE TABLE media_items (url_hash TEXT PRIMARY KEY, url TEXT NOT NULL, msg_id TEXT NOT NULL, "
                "cli_msg_id TEXT NOT NULL DEFAULT '', conv_id TEXT NOT NULL, kind TEXT NOT NULL, local_path TEXT NOT NULL, "
                "file_name TEXT NOT NULL DEFAULT '', size_bytes INTEGER NOT NULL DEFAULT 0, msg_ts INTEGER NOT NULL DEFAULT 0, "
                "created_at INTEGER NOT NULL DEFAULT 0);"
                "INSERT INTO media_items (url_hash, url, msg_id, conv_id, kind, local_path, size_bytes) "
                "VALUES ('%1', '%2', 'm', 'c', 'photos', 'photos/%1.jpg', %3);").arg(hash, urlOf("old.jpg")).arg(bytes.size())));
        }
        for (int round = 0; round < 2; ++round) {
            QVERIFY(archive.bindAccount("u-old"));
            QCOMPARE(archive.totalFiles(), 1);
            QCOMPARE(archive.localPathForUrl(urlOf("old.jpg")), QFileInfo(file.fileName()).absoluteFilePath());
            archive.unbindAccount();
        }
        if (!Slim::optimizedJpeg(bytes)) QSKIP("built without TurboJPEG 3");
        QVERIFY(archive.bindAccount("u-old"));
        archive.slimNowForTesting();
        QTRY_VERIFY_WITH_TIMEOUT((archive.refreshStatsNow(), archive.savedBytes() > 0), 10000);
        QCOMPARE(QImage(file.fileName()), QImage::fromData(bytes));
    }

    void videosGetSmallerOnlyOnceStoredElsewhere() {
        const Slim::VideoTools tools = Slim::findVideoTools();
        if (tools.encoder.isEmpty() || !tools.plays) QSKIP("needs ffmpeg with an H.265 encoder and VMAF");
        QTemporaryDir made;
        const QString clip = made.filePath("clip.mp4");
        QCOMPARE(QProcess::execute(tools.encoder, {"-v", "error", "-y", "-f", "lavfi", "-i", "testsrc2=s=640x360:r=30:d=2", "-f", "lavfi",
                                                   "-i", "sine=f=440:d=2", "-pix_fmt", "yuv420p", "-c:v", "libx264", "-crf", "12",
                                                   "-c:a", "aac", clip}), 0);
        const QByteArray bytes = contentAt(clip);
        Kept kept;
        const QString first = kept.add("a.mp4", bytes, "videos");
        const QString second = kept.add("b.mp4", bytes, "videos");
        QVERIFY(kept.settles("a.mp4", Slim::Checked) && kept.settles("b.mp4", Slim::Checked));
        QVERIFY(sameFile(first, second));
        QCOMPARE(contentAt(first), bytes);

        QSet<QString> stored;
        kept.archive.setStoredCheck([&stored](const QString& hash) { return stored.contains(hash); });
        kept.archive.setVideoToolsForTesting(tools);
        kept.archive.setSlimVideos(true);
        kept.archive.slimNowForTesting();
        QTest::qWait(400);
        QVERIFY(!kept.archive.isReencoded(urlOf("a.mp4")) && !kept.archive.isReencoded(urlOf("b.mp4")));

        stored.insert(MediaArchive::urlHashOf(urlOf("a.mp4")));
        QVERIFY(kept.settles("a.mp4", Slim::Reencoded));
        QVERIFY(kept.archive.isReencoded(urlOf("a.mp4")));
        QVERIFY(QFileInfo(first).size() < bytes.size() * 85 / 100);
        QCOMPARE(kept.number("a.mp4", "size_bytes"), QFileInfo(first).size());
        QCOMPARE(contentAt(second), bytes);
        QVERIFY(!kept.archive.isReencoded(urlOf("b.mp4")));

        stored.insert(MediaArchive::urlHashOf(urlOf("b.mp4")));
        QVERIFY(kept.settles("b.mp4", Slim::Reencoded));
        QVERIFY(sameFile(first, second));
        QCOMPARE(kept.add("a.mp4", bytes, "videos"), first);
        QCOMPARE(contentAt(first), bytes);
        QVERIFY(kept.archive.isReencoded(urlOf("b.mp4")));

        QProcess about;
        about.start(tools.encoder, {"-hide_banner", "-i", second});
        QVERIFY(about.waitForFinished());
        const QByteArray streams = about.readAllStandardError();
        QVERIFY2(streams.contains("Video: hevc") && streams.contains("Audio: aac"), streams.constData());
    }

    void aBrokenVideoStaysAsItIs() {
        const Slim::VideoTools tools = Slim::findVideoTools();
        if (tools.encoder.isEmpty() || !tools.plays) QSKIP("needs ffmpeg with an H.265 encoder and VMAF");
        Kept kept;
        const QByteArray bytes = QByteArray("not a video").repeated(5000);
        const QString path = kept.add("a.mp4", bytes, "videos");
        kept.archive.setVideoToolsForTesting(tools);
        kept.archive.setSlimVideos(true);
        QVERIFY(kept.settles("a.mp4", Slim::Kept));
        QCOMPARE(contentAt(path), bytes);
        QVERIFY(!kept.archive.isReencoded(urlOf("a.mp4")));
        QVERIFY(QDir(kept.archive.accountDirectory() + "/slim").isEmpty());
    }
};

QTEST_MAIN(TestMediaSlim)
#include "test_media_slim.moc"
