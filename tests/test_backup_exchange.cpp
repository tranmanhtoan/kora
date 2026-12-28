#include "test_backup_support.h"
#include "test_blob_store.h"

#include "core/backup/backup_media.h"
#include "core/offline/media_archive.h"

#include <QCryptographicHash>
#include <QDir>
#include <QJsonArray>
#include <QJsonObject>
#include <QStandardPaths>

using namespace BackupTest;
using Offline::MediaArchive;
using TestSupport::readFile;
using TestSupport::writeFile;

namespace {

const QString kHiddenThread = QStringLiteral("7");
const QString kRows = QStringLiteral(
    "SELECT conv_id, id, text, sender_id, sender_name, ts, message_type, is_recalled, quote_msg_id, quote_sender, "
    "quote_text, href FROM messages WHERE conv_id <> '7' ORDER BY conv_id, id;");

class DirStore : public Backup::BlobStore {
public:
    explicit DirStore(const QString& root) : m_root(root + QStringLiteral("/objects/")) {}

    StoreResult put(const QString& name, const QString& sourcePath) override {
        QFile::remove(m_root + name);
        return copy(sourcePath, m_root + name);
    }

    StoreResult putIfAbsent(const QString& name, const QString& sourcePath) override {
        if (QFile::exists(m_root + name))
            return {false, false, QStringLiteral("PreconditionFailed"), StoreError::PreconditionFailed};
        return copy(sourcePath, m_root + name);
    }

    StoreResult get(const QString& name, const QString& destPath) override {
        if (!QFile::exists(m_root + name)) return {false, false, QStringLiteral("NoSuchKey"), StoreError::NotFound};
        QFile::remove(destPath);
        return copy(m_root + name, destPath);
    }

    StoreResult remove(const QString& name) override {
        QFile::remove(m_root + name);
        return {true, false, {}, StoreError::None};
    }

    StoreResult list(const QString& prefix, QStringList* names) override {
        names->clear();
        QDirIterator it(m_root, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString name = it.next().mid(m_root.size());
            if (name.startsWith(prefix)) names->append(name);
        }
        names->sort();
        return {true, false, {}, StoreError::None};
    }

private:
    static StoreResult copy(const QString& from, const QString& to) {
        if (!QDir().mkpath(QFileInfo(to).absolutePath()) || !QFile::copy(from, to))
            return {false, false, QStringLiteral("LocalWriteFailed"), StoreError::Other};
        return {true, false, {}, StoreError::None};
    }

    QString m_root;
};

QString sha256(const QByteArray& data) {
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

QString urlOf(int index) {
    return QStringLiteral("https://photo.zdn.vn/thu/exchange-%1.jpg").arg(index);
}

}

class TestBackupExchange : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_temp;

    QString setDirectory() const { return qEnvironmentVariable("NOLA_EXCHANGE_DIR", m_temp.filePath("set")); }

private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent");
    }

    void writeSet() {
        const QString root = setDirectory();
        QVERIFY(QDir().mkpath(root));
        QVERIFY2(QDir(root).isEmpty(), "the exchange directory has to be empty before writing");

        DirStore store(root);
        QTemporaryDir work;
        Backup::PendingKey pending;
        Backup::SecretKey master;
        QString recovery;
        QVERIFY(Backup::createKey(store, work.path(), kPassphrase, kCheapCost, pending, &master, &recovery).ok());

        Machine machine;
        MediaArchive archive;
        archive.setBaseDirectoryForTesting(work.filePath("media"));
        archive.bindAccount(kOwner);
        machine.hidden = {kHiddenThread};

        const QStringList texts{
            QStringLiteral("Chào buổi sáng, hôm nay trời đẹp quá"),
            QStringLiteral("Đi ăn phở không? \U0001F35C\U0001F60B"),
            QStringLiteral("Người ta bảo \"cứ từ từ\", 'đừng vội'"),
            QStringLiteral("Dòng một\nDòng hai có dấu: ắằẳẵặ ễểệ ỡợ ữự"),
        };
        int id = 100;
        for (int month = 1; month <= 4; ++month) {
            for (const QString& text : texts) {
                ++id;
                QVERIFY(save(*machine.db, message(QString::number(id), at(2026, month, id % 27 + 1), text)));
            }
        }

        Models::MessageItem reply = message("200", at(2026, 4, 20), QStringLiteral("Ừ, đi thôi"));
        reply.quoteMsgId = QStringLiteral("102");
        reply.quoteSender = QStringLiteral("Người 2");
        reply.quoteText = texts.at(1);
        QVERIFY(save(*machine.db, reply));
        QVERIFY(machine.db->recordRecall("2", "103", "undo", "2", QStringLiteral("Tin nhắn đã thu hồi"), at(2026, 4, 21)));
        QVERIFY(save(*machine.db, message("300", at(2026, 2, 3), QStringLiteral("Chuyện riêng")), kHiddenThread));

        QJsonArray media;
        for (int i = 0; i < 3; ++i) {
            const QByteArray content = QStringLiteral("ảnh thử %1;").arg(i).toUtf8().repeated(500 + i);
            const QString msgId = QString::number(400 + i);
            Models::MessageItem item = message(msgId, at(2026, i + 1, 15), {});
            item.messageType = QStringLiteral("image");
            item.href = urlOf(i);
            item.mediaUrl = urlOf(i);
            QVERIFY(save(*machine.db, item));
            const QString source = writeFile(work.filePath("source"), content);
            QVERIFY(!source.isEmpty());
            QVERIFY(!archive.restoreFile(urlOf(i), source, "2", msgId, "c" + msgId, "photos", {}, item.ts).isEmpty());
            media.append(QJsonObject{{"url", urlOf(i)}, {"sha256", sha256(content)}});
        }

        Backup::emptyPrivateDir(machine.temp());
        Backup::RunInput input{machine.account(), machine.path(), machine.db->ownerUid(), machine.hidden,
                               machine.confirmed, {}};
        input.mediaIndex = archive.indexDatabasePath();
        input.mediaDirectory = archive.accountDirectory();
        const Backup::RunResult result = Backup::runBackup(
            {store, master, machine.temp(), [] { return false; }}, machine.state, input);
        QVERIFY2(result.status.ok() && result.media.ok(),
                 qPrintable(result.status.detail + QLatin1Char(' ') + result.media.detail));

        const QJsonObject expected{{"rows", QJsonArray::fromStringList(query(machine.path(), kRows))},
                                   {"media", media}};
        QVERIFY(!writeFile(root + "/expected.json", QJsonDocument(expected).toJson()).isEmpty());
    }

    void readSet() {
        const QString root = setDirectory();
        const QJsonObject expected = QJsonDocument::fromJson(readFile(root + "/expected.json")).object();
        QStringList rows;
        for (const QJsonValue& row : expected.value("rows").toArray()) rows << row.toString();
        QCOMPARE(rows.size(), 20);

        DirStore store(root);
        QTemporaryDir work;
        Backup::SecretKey master;
        QVERIFY(Backup::unlockKey(store, work.path(), kPassphrase, &master).ok());

        ZaloOfflineStore db(work.filePath("offline.db"));
        db.bindOwner(kOwner);
        const QString temp = work.filePath("tmp");
        Backup::emptyPrivateDir(temp);
        const Backup::Vault vault{store, master, temp, [] { return false; }};
        const Backup::RestoreResult result = Backup::prepareRestore(vault, {}, {});
        QVERIFY2(result.status.ok(), qPrintable(result.status.detail));
        QCOMPARE(result.damaged, 0);
        for (const QString& slice : result.slices) QVERIFY(db.mergeFromSnapshot(slice).ok);

        QCOMPARE(query(db.databasePath(), kRows), rows);
        QCOMPARE(query(db.databasePath(), QStringLiteral("SELECT COUNT(*) FROM messages WHERE conv_id = '7';")),
                 QStringList{QStringLiteral("0")});

        const QJsonArray media = expected.value("media").toArray();
        QCOMPARE(media.size(), 3);
        for (const QJsonValue& value : media) {
            const QJsonObject file = value.toObject();
            const QString name =
                Backup::mediaObjectName(master, MediaArchive::urlHashOf(file.value("url").toString()));
            QVERIFY(Backup::downloadSealed(vault, Backup::ObjectKind::Media, name, work.filePath("plain")).ok());
            QCOMPARE(sha256(readFile(work.filePath("plain"))), file.value("sha256").toString());
        }
    }
};

QTEST_GUILESS_MAIN(TestBackupExchange)
#include "test_backup_exchange.moc"
