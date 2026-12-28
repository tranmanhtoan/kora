#include "backup/drive_store.h"
#include "backup/folder_store.h"
#include "backup/onedrive_store.h"
#include "network/curl_runtime.h"
#include "test_blob_store.h"
#include "test_http_server.h"

#include <QCryptographicHash>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>
#include <QUrlQuery>

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>

using namespace Zalos::Core::Backup;
namespace Curl = Zalos::Core::Network::Curl;
using TestSupport::HttpReply;
using TestSupport::HttpRequest;
using TestSupport::HttpServer;
using TestSupport::readFile;
using TestSupport::writeFile;

namespace {

constexpr RetryPolicy kQuickRetry{4, 5, 600000};

HttpReply jsonReply(const QJsonObject& object, int status = 200) {
    return {status, QJsonDocument(object).toJson(QJsonDocument::Compact)};
}

QJsonObject jsonOf(const QByteArray& body) {
    return QJsonDocument::fromJson(body).object();
}

QByteArray patterned(qsizetype size) {
    QByteArray content(size, Qt::Uninitialized);
    for (qsizetype i = 0; i < size; ++i) content[i] = char((i * 7) ^ (i >> 9));
    return content;
}

class CloudFake {
public:
    QByteArray base;
    QByteArray access{"access-1"};
    int issued{0};
    bool refreshRefused{false};
    std::function<std::optional<HttpReply>(const HttpRequest&)> fault;
    std::function<bool(const HttpRequest&)> lose;

    virtual ~CloudFake() = default;

    HttpServer::Handler handler() {
        return [this](const HttpRequest& request, int) {
            if (fault) {
                if (const std::optional<HttpReply> reply = fault(request)) return *reply;
            }
            HttpReply reply = serve(request);
            if (lose && lose(request)) reply.drop = true;
            return reply;
        };
    }

protected:
    virtual HttpReply api(const HttpRequest& request, const QString& path, const QUrlQuery& query) = 0;
    virtual bool presigned(const QString& path) const = 0;

private:
    HttpReply serve(const HttpRequest& request) {
        const QUrl url = QUrl::fromEncoded("http://fake" + request.target);
        if (url.path() == QLatin1String("/token")) return token();
        const QByteArray authorization = request.headers.value("authorization");
        if (presigned(url.path())) {
            if (!authorization.isEmpty()) return {400};
        } else if (authorization != "Bearer " + access) {
            return {401};
        }
        return api(request, url.path(), QUrlQuery(url));
    }

    HttpReply token() {
        if (refreshRefused) return jsonReply({{"error", "invalid_grant"}}, 400);
        ++issued;
        access = "access-" + QByteArray::number(issued);
        return jsonReply({{"access_token", QString::fromLatin1(access)},
                          {"expires_in", 3600},
                          {"refresh_token", QStringLiteral("refresh-%1").arg(issued + 1)}});
    }
};

class DriveFake : public CloudFake {
public:
    struct Item {
        QString id;
        QString name;
        QString parent;
        QString created;
        bool folder{false};
        QByteArray content;
    };

    QList<Item> items;

    void add(const QString& id, const QString& name, const QString& parent, const QByteArray& content, int second,
             bool folder = false) {
        items.append({id, name, parent, QStringLiteral("2026-01-01T00:00:%1Z").arg(second, 2, 10, QLatin1Char('0')), folder,
                      content});
    }

    QList<Item> named(const QString& name) const {
        QList<Item> found;
        for (const Item& item : items) {
            if (item.name == name) found.append(item);
        }
        return found;
    }

protected:
    bool presigned(const QString&) const override { return false; }

    HttpReply api(const HttpRequest& request, const QString& path, const QUrlQuery& query) override {
        const auto value = [&query](const char* key) { return query.queryItemValue(QLatin1String(key), QUrl::FullyDecoded); };
        if (path == QLatin1String("/drive/v3/about"))
            return jsonReply({{"user", QJsonObject{{"emailAddress", "synthetic@example.com"}}}});
        if (path == QLatin1String("/drive/v3/files/generateIds"))
            return jsonReply({{"ids", QJsonArray{QStringLiteral("id-%1").arg(++m_ids)}}});
        if (path == QLatin1String("/drive/v3/files") && request.method == "GET") return search(value("q"), value("pageToken"));
        if (path == QLatin1String("/drive/v3/files")) return create(jsonOf(request.body), {}, true);
        if (path.startsWith(QLatin1String("/upload/session/"))) return chunk(request, path.section(QLatin1Char('/'), 3));
        if (path.startsWith(QLatin1String("/upload/drive/v3/files"))) return upload(request, path, value("uploadType"));
        const QString id = path.section(QLatin1Char('/'), 4);
        const auto item = std::find_if(items.begin(), items.end(), [&id](const Item& entry) { return entry.id == id; });
        if (item == items.end())
            return jsonReply({{"error", QJsonObject{{"errors", QJsonArray{QJsonObject{{"reason", "notFound"}}}}}}}, 404);
        if (request.method == "DELETE") {
            items.erase(item);
            return {204};
        }
        return {200, item->content};
    }

private:
    struct Session {
        QJsonObject metadata;
        QString target;
        QByteArray received;
    };

    HttpReply search(const QString& filter, const QString& page) {
        QString name;
        QString parent;
        bool folders = false;
        const QStringList clauses = filter.split(QStringLiteral(" and "));
        for (const QString& clause : clauses) {
            if (clause.startsWith(QLatin1String("name = "))) name = clause.section(QLatin1Char('\''), 1, 1);
            else if (clause.startsWith(QLatin1String("mimeType = "))) folders = true;
            else if (clause.endsWith(QLatin1String(" in parents"))) parent = clause.section(QLatin1Char('\''), 1, 1);
        }
        QJsonArray rows;
        for (const Item& item : std::as_const(items)) {
            if ((!name.isEmpty() && item.name != name) || (!parent.isEmpty() && item.parent != parent)
                || (folders && !item.folder))
                continue;
            rows.prepend(QJsonObject{{"id", item.id}, {"name", item.name}, {"createdTime", item.created}});
        }
        const int from = page.toInt();
        QJsonArray part;
        for (int i = from; i < rows.size() && i < from + 2; ++i) part.append(rows[i]);
        QJsonObject reply{{"files", part}};
        if (from + 2 < rows.size()) reply.insert(QStringLiteral("nextPageToken"), QString::number(from + 2));
        return jsonReply(reply);
    }

    HttpReply create(const QJsonObject& metadata, const QByteArray& content, bool folder) {
        const QString id = metadata.value(QLatin1String("id")).toString();
        if (std::any_of(items.cbegin(), items.cend(), [&id](const Item& item) { return item.id == id; }))
            return {409};
        add(id, metadata.value(QLatin1String("name")).toString(),
            metadata.value(QLatin1String("parents")).toArray().at(0).toString(), content, 10 + m_clock++, folder);
        return jsonReply({{"id", id}});
    }

    HttpReply store(const QString& target, const QJsonObject& metadata, const QByteArray& content) {
        if (target.isEmpty()) return create(metadata, content, false);
        for (Item& item : items) {
            if (item.id != target) continue;
            item.content = content;
            return jsonReply({{"id", target}});
        }
        return {404};
    }

    HttpReply upload(const HttpRequest& request, const QString& path, const QString& type) {
        const QString target = path.section(QLatin1Char('/'), 5);
        if (type == QLatin1String("resumable")) {
            m_sessions.append({jsonOf(request.body), target, {}});
            return {200, {}, "Location: " + base + "/upload/session/" + QByteArray::number(m_sessions.size() - 1) + "\r\n"};
        }
        const QByteArray kind = request.headers.value("content-type");
        const QByteArray boundary = "--" + kind.mid(kind.indexOf("boundary=") + 9);
        const qsizetype metaStart = request.body.indexOf("\r\n\r\n") + 4;
        const qsizetype metaEnd = request.body.indexOf("\r\n" + boundary, metaStart);
        const qsizetype start = request.body.indexOf("\r\n\r\n", metaEnd) + 4;
        const qsizetype end = request.body.lastIndexOf("\r\n" + boundary + "--");
        return store(target, jsonOf(request.body.mid(metaStart, metaEnd - metaStart)), request.body.mid(start, end - start));
    }

    HttpReply chunk(const HttpRequest& request, const QString& number) {
        Session& session = m_sessions[number.toInt()];
        const QByteArray range = request.headers.value("content-range");
        const qsizetype total = range.mid(range.indexOf('/') + 1).toLongLong();
        if (!range.startsWith("bytes *")) {
            if (range.mid(6, range.indexOf('-') - 6).toLongLong() != session.received.size()) return {400};
            session.received += request.body;
        }
        if (session.received.size() < total) {
            HttpReply reply{308};
            if (!session.received.isEmpty())
                reply.extraHeader = "Range: bytes=0-" + QByteArray::number(session.received.size() - 1) + "\r\n";
            return reply;
        }
        const HttpReply done = store(session.target, session.metadata, session.received);
        return done.status == 409 ? HttpReply{200} : done;
    }

    QList<Session> m_sessions;
    int m_ids{0};
    int m_clock{0};
};

class GraphFake : public CloudFake {
public:
    QString driveType{QStringLiteral("personal")};
    QSet<QString> folders;
    QMap<QString, QByteArray> files;
    QStringList purged;
    QStringList recycled;

protected:
    bool presigned(const QString& path) const override {
        return path.startsWith(QLatin1String("/upload/")) || path.startsWith(QLatin1String("/download/"));
    }

    HttpReply api(const HttpRequest& request, const QString& path, const QUrlQuery& query) override {
        const QString root = QStringLiteral("/me/drive/special/approot");
        const QJsonObject parent{{"driveType", driveType}, {"driveId", "drive-1"}};
        if (path == root) return jsonReply({{"parentReference", parent}});
        if (path == root + QStringLiteral("/children")) {
            const QString name = jsonOf(request.body).value(QLatin1String("name")).toString();
            if (folders.contains(name)) return failure(409, "nameAlreadyExists");
            folders.insert(name);
            return {201, "{}"};
        }
        if (path.startsWith(QLatin1String("/upload/"))) return chunk(request, path.section(QLatin1Char('/'), 2).toInt());
        if (path.startsWith(QLatin1String("/download/"))) return {200, files.value(keyOf(path.section(QLatin1Char('/'), 2)))};
        if (path.startsWith(QLatin1String("/drives/drive-1/items/")))
            return discard(path.section(QLatin1Char('/'), 4, 4), purged);
        if (path.startsWith(QLatin1String("/me/drive/items/"))) return discard(path.section(QLatin1Char('/'), 4), recycled);

        QString key = path.mid(root.size() + 2);
        const QString action = key.section(QStringLiteral(":/"), 1);
        key = key.section(QStringLiteral(":/"), 0, 0);
        const QString folder = key.section(QLatin1Char('/'), 0, 0);
        if (action == QLatin1String("children")) return children(key, query);
        if (action == QLatin1String("createUploadSession")) {
            if (!folders.contains(folder)) return failure(404, "itemNotFound");
            const QString behavior = jsonOf(request.body).value(QLatin1String("item")).toObject()
                                         .value(QLatin1String("@microsoft.graph.conflictBehavior")).toString();
            m_sessions.append({key, behavior == QLatin1String("fail"), {}});
            return jsonReply({{"uploadUrl",
                               QString::fromLatin1(base) + QStringLiteral("/upload/%1").arg(m_sessions.size() - 1)}});
        }
        if (request.method == "PUT") {
            if (!folders.contains(folder)) return failure(404, "itemNotFound");
            const bool fail = query.queryItemValue(QStringLiteral("@microsoft.graph.conflictBehavior")) == QLatin1String("fail");
            if (fail && files.contains(key)) return failure(409, "nameAlreadyExists");
            files.insert(key, request.body);
            return {201, "{}"};
        }
        if (!files.contains(key)) return failure(404, "itemNotFound");
        if (action == QLatin1String("content"))
            return {302, {}, "Location: " + base + "/download/" + idOf(key).toLatin1() + "\r\n"};
        return jsonReply({{"id", idOf(key)}, {"parentReference", parent}});
    }

private:
    struct Session {
        QString key;
        bool fail{false};
        QByteArray received;
        bool done{false};
    };

    static HttpReply failure(int status, const char* code) {
        return jsonReply({{"error", QJsonObject{{"code", code}}}}, status);
    }

    static QString idOf(const QString& key) { return QString::fromLatin1(key.toUtf8().toHex()); }
    static QString keyOf(const QString& id) { return QString::fromUtf8(QByteArray::fromHex(id.toLatin1())); }

    HttpReply discard(const QString& id, QStringList& log) {
        if (files.remove(keyOf(id)) == 0) return failure(404, "itemNotFound");
        log.append(keyOf(id));
        return {204};
    }

    HttpReply children(const QString& folder, const QUrlQuery& query) {
        if (!folders.contains(folder)) return failure(404, "itemNotFound");
        QJsonArray rows{QJsonObject{{"name", "a folder"}, {"folder", QJsonObject()}}};
        for (auto it = files.keyBegin(); it != files.keyEnd(); ++it) {
            if (it->section(QLatin1Char('/'), 0, 0) == folder)
                rows.append(QJsonObject{{"name", it->section(QLatin1Char('/'), 1)}, {"file", QJsonObject()}});
        }
        const int from = query.queryItemValue(QStringLiteral("$skiptoken")).toInt();
        QJsonArray part;
        for (int i = from; i < rows.size() && i < from + 2; ++i) part.append(rows[i]);
        QJsonObject reply{{"value", part}};
        if (from + 2 < rows.size())
            reply.insert(QStringLiteral("@odata.nextLink"),
                         QString::fromLatin1(base) + QStringLiteral("/me/drive/special/approot:/%1:/children?$skiptoken=%2")
                                                         .arg(folder).arg(from + 2));
        return jsonReply(reply);
    }

    HttpReply chunk(const HttpRequest& request, int number) {
        Session& session = m_sessions[number];
        if (session.done) return failure(404, "itemNotFound");
        const QByteArray range = request.headers.value("content-range");
        qsizetype total = -1;
        if (request.method == "PUT") {
            total = range.mid(range.indexOf('/') + 1).toLongLong();
            if (range.mid(6, range.indexOf('-') - 6).toLongLong() != session.received.size()) return {416};
            session.received += request.body;
        }
        if (session.received.size() != total)
            return jsonReply({{"nextExpectedRanges", QJsonArray{QStringLiteral("%1-").arg(session.received.size())}}}, 202);
        session.done = true;
        if (session.fail && files.contains(session.key)) return failure(409, "nameAlreadyExists");
        files.insert(session.key, session.received);
        return {201, "{}"};
    }

    QList<Session> m_sessions;
};

CloudApp appFor(const QUrl& server) {
    CloudApp app = googleApp(QStringLiteral("synthetic-client"), QStringLiteral("synthetic-secret"));
    app.tokenUrl = server.resolved(QUrl(QStringLiteral("/token")));
    app.apiUrl = server;
    return app;
}

template <typename Fake>
struct Cloud {
    Fake fake;
    HttpServer server{fake.handler()};
    std::shared_ptr<CloudSession> session;

    Cloud() {
        fake.base = server.url().toEncoded();
        session = std::make_shared<CloudSession>(appFor(server.url()), QStringLiteral("refresh-1"));
    }

    int requestsTo(const QByteArray& start) {
        const QList<HttpRequest> requests = server.requests();
        return int(std::count_if(requests.cbegin(), requests.cend(),
                                 [&start](const HttpRequest& request) { return request.target.startsWith(start); }));
    }
};

std::function<bool(const HttpRequest&)> once(const QByteArray& method, const QByteArray& start) {
    auto done = std::make_shared<bool>(false);
    return [method, start, done](const HttpRequest& request) {
        if (*done || request.method != method || !request.target.startsWith(start)) return false;
        *done = true;
        return true;
    };
}

QByteArray visit(const QString& redirect, const QByteArray& target) {
    QTcpSocket socket;
    socket.connectToHost(QHostAddress::LocalHost, quint16(QUrl(redirect).port()));
    if (!socket.waitForConnected(5000)) return {};
    socket.write("GET " + target + " HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
    QByteArray reply;
    const bool closed = QTest::qWaitFor([&socket, &reply] {
        reply += socket.readAll();
        return socket.state() == QAbstractSocket::UnconnectedState;
    }, 5000);
    return closed ? reply + socket.readAll() : QByteArray();
}

struct Flow {
    QUrl opened;
    std::optional<OAuthLoopback::Outcome> outcome;
    OAuthLoopback loopback;

    explicit Flow(const CloudApp& app, int timeoutMs = 60000)
        : loopback(app, true) {
        QObject::connect(&loopback, &OAuthLoopback::finished, &loopback,
                         [this](OAuthLoopback::Outcome result) { outcome = result; });
        loopback.start([this](const QUrl& url) {
            opened = url;
            return true;
        }, timeoutMs);
    }

    QString value(const char* key) const {
        return QUrlQuery(opened).queryItemValue(QLatin1String(key), QUrl::FullyDecoded);
    }
};

}

class TestCloudStore : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY2(Curl::available(), qPrintable(Curl::unavailableReason())); }

    void folderStoreConforms() {
        QTemporaryDir folder;
        QTemporaryDir scratch;
        FolderStore store(folder.path(), QStringLiteral("account"));
        TestSupport::blobStoreConformance(store, scratch.path());
        QVERIFY(!QDirIterator(folder.path(), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories).hasNext());
    }

    void folderStoreNeverCreatesItsFolder() {
        QTemporaryDir scratch;
        const QString gone = QDir(scratch.path()).filePath(QStringLiteral("unplugged"));
        FolderStore store(gone, QStringLiteral("account"));
        const StoreResult result = store.put("key", writeFile(scratch.filePath("in"), "k"));
        QCOMPARE(result.error, QString("FolderMissing"));
        QStringList names;
        QCOMPARE(store.list({}, &names).error, QString("FolderMissing"));
        QVERIFY(!QFile::exists(gone));
    }

    void folderStoreRefusesEscapingNames() {
        QTemporaryDir folder;
        FolderStore store(folder.path(), QStringLiteral("account"));
        for (const char* name : {"../a", "a\\..\\..\\b", "c:x", "a//b"})
            QCOMPARE(store.remove(name).error, QString("InvalidName"));
    }

    void syncFoldersAreProposed() {
        QTemporaryDir folder;
        const QByteArray previous = qgetenv("OneDriveConsumer");
        qputenv("OneDriveConsumer", QDir::toNativeSeparators(folder.path()).toLocal8Bit());
        const QVector<SyncFolder> found = findSyncFolders();
        if (previous.isEmpty()) qunsetenv("OneDriveConsumer");
        else qputenv("OneDriveConsumer", previous);
        const QString wanted = QDir(folder.path()).filePath(backupFolderName());
        QVERIFY(std::any_of(found.cbegin(), found.cend(), [&wanted](const SyncFolder& entry) {
            return entry.service == QLatin1String("onedrive") && QDir::cleanPath(entry.path) == QDir::cleanPath(wanted);
        }));
    }

    void driveStoreConforms() {
        Cloud<DriveFake> drive;
        DriveStore store(drive.session, {}, QStringLiteral("account"));
        store.setRetryForTesting(kQuickRetry);
        QTemporaryDir scratch;
        TestSupport::blobStoreConformance(store, scratch.path());
        QCOMPARE(drive.fake.items.size(), 2);
        QVERIFY(drive.requestsTo("/upload/session/") >= 4);
        QString name;
        QVERIFY(store.accountName(&name).ok);
        QCOMPARE(name, QString("synthetic@example.com"));
    }

    void driveStoreRenewsAccessToken() {
        Cloud<DriveFake> drive;
        QStringList rotated;
        drive.session->setRotationHandler([&rotated](const QString& token) { rotated << token; });
        DriveStore store(drive.session, {}, QStringLiteral("account"));
        QStringList names;
        QVERIFY(store.list({}, &names).ok);
        drive.fake.access = "revoked";
        QVERIFY(store.list({}, &names).ok);
        QCOMPARE(drive.requestsTo("/token"), 2);
        QCOMPARE(rotated, (QStringList{"refresh-2", "refresh-3"}));
        QVERIFY(drive.server.requests().last().headers.value("authorization").endsWith("access-2"));
    }

    void driveStoreReportsRefusedSignIn() {
        Cloud<DriveFake> drive;
        drive.fake.refreshRefused = true;
        DriveStore store(drive.session, {}, QStringLiteral("account"));
        QStringList names;
        const StoreResult result = store.list({}, &names);
        QCOMPARE(result.category, StoreError::Auth);
        QCOMPARE(result.error, QString("invalid_grant"));
        QVERIFY(!result.retryable);
        QCOMPARE(drive.server.count(), 1);
    }

    void driveStoreWaitsWhenThrottled() {
        Cloud<DriveFake> drive;
        const auto first = once("GET", "/drive/v3/files");
        drive.fake.fault = [first](const HttpRequest& request) -> std::optional<HttpReply> {
            if (!first(request)) return std::nullopt;
            return HttpReply{429, {}, "Retry-After: 1\r\n"};
        };
        DriveStore store(drive.session, {}, QStringLiteral("account"));
        store.setRetryForTesting(kQuickRetry);
        QStringList names;
        QElapsedTimer clock;
        clock.start();
        QVERIFY(store.list({}, &names).ok);
        QVERIFY2(clock.elapsed() >= 900, qPrintable(QString::number(clock.elapsed())));
    }

    void driveStoreMakesNoDuplicateAfterLostReply() {
        Cloud<DriveFake> drive;
        drive.fake.lose = once("POST", "/upload/drive/v3/files");
        DriveStore store(drive.session, {}, QStringLiteral("account"));
        store.setRetryForTesting(kQuickRetry);
        QTemporaryDir scratch;
        const StoreResult result = store.putIfAbsent("key", writeFile(scratch.filePath("in"), "payload"));
        QVERIFY2(result.ok, qPrintable(result.error));
        QCOMPARE(drive.requestsTo("/upload/drive/v3/files"), 2);
        QCOMPARE(drive.fake.named("key").size(), 1);
    }

    void driveStoreResumesAfterDroppedChunk() {
        Cloud<DriveFake> drive;
        drive.fake.lose = once("PUT", "/upload/session/");
        DriveStore store(drive.session, {}, QStringLiteral("account"));
        store.setRetryForTesting(kQuickRetry);
        QTemporaryDir scratch;
        const QByteArray content = patterned(9 * 1024 * 1024);
        const StoreResult result = store.put("key", writeFile(scratch.filePath("in"), content));
        QVERIFY2(result.ok, qPrintable(result.error));
        QCOMPARE(drive.fake.named("key").size(), 1);
        QVERIFY(drive.fake.named("key").first().content == content);
        QCOMPARE(drive.requestsTo("/upload/session/"), 3);
    }

    void driveStoreSettlesEqualNames() {
        Cloud<DriveFake> drive;
        DriveStore store(drive.session, {}, QStringLiteral("account"));
        QTemporaryDir scratch;
        const QString mine = writeFile(scratch.filePath("in"), "mine");
        QVERIFY(store.put("seed", mine).ok);
        const QString folder = drive.fake.named("seed").first().parent;

        drive.fake.add("newer", "twice", folder, "newer", 9);
        drive.fake.add("older", "twice", folder, "older", 1);
        const QString out = scratch.filePath("out");
        QVERIFY(store.get("twice", out).ok);
        QCOMPARE(readFile(out), QByteArray("older"));
        QStringList names;
        QVERIFY(store.list("tw", &names).ok);
        QCOMPARE(names, QStringList{"twice"});
        QVERIFY(store.remove("twice").ok);
        QVERIFY(drive.fake.named("twice").isEmpty());

        const auto first = once("POST", "/upload/drive/v3/files");
        drive.fake.fault = [first, &drive, folder](const HttpRequest& request) -> std::optional<HttpReply> {
            if (first(request)) drive.fake.add("theirs", "key", folder, "theirs", 1);
            return std::nullopt;
        };
        const StoreResult result = store.putIfAbsent("key", mine);
        QCOMPARE(result.category, StoreError::PreconditionFailed);
        QCOMPARE(drive.fake.named("key").size(), 1);
        QCOMPARE(drive.fake.named("key").first().id, QString("theirs"));
    }

    void oneDriveStoreConforms() {
        Cloud<GraphFake> graph;
        OneDriveStore store(graph.session, {}, QStringLiteral("account"));
        store.setRetryForTesting(kQuickRetry);
        QTemporaryDir scratch;
        TestSupport::blobStoreConformance(store, scratch.path());
        QVERIFY(graph.fake.files.isEmpty());
        QVERIFY(graph.fake.folders.contains(QStringLiteral("account")));
        QVERIFY(graph.requestsTo("/upload/") >= 4);
        QString type;
        QVERIFY(store.driveType(&type).ok);
        QCOMPARE(type, QString("personal"));
    }

    void oneDriveStoreDeletes_data() {
        QTest::addColumn<QString>("type");
        QTest::addColumn<bool>("forGood");
        QTest::addRow("personal") << "personal" << false;
        QTest::addRow("work") << "business" << true;
    }

    void oneDriveStoreDeletes() {
        QFETCH(QString, type);
        QFETCH(bool, forGood);
        Cloud<GraphFake> graph;
        graph.fake.driveType = type;
        OneDriveStore store(graph.session, {}, QStringLiteral("account"));
        QTemporaryDir scratch;
        QVERIFY(store.put("d/x", writeFile(scratch.filePath("in"), "x")).ok);
        QCOMPARE(graph.fake.files.keys(), QStringList{"account/d~x"});
        QVERIFY(store.remove("d/x").ok);
        QVERIFY(graph.fake.files.isEmpty());
        QCOMPARE(graph.fake.purged.size(), forGood ? 1 : 0);
        QCOMPARE(graph.fake.recycled.size(), forGood ? 0 : 1);
        QVERIFY(store.remove("d/x").ok);
    }

    void oneDriveStoreRecyclesWhenPurgeRefused() {
        Cloud<GraphFake> graph;
        graph.fake.driveType = QStringLiteral("business");
        graph.fake.fault = [](const HttpRequest& request) -> std::optional<HttpReply> {
            if (!request.target.endsWith("/permanentDelete")) return std::nullopt;
            return HttpReply{403};
        };
        OneDriveStore store(graph.session, {}, QStringLiteral("account"));
        QTemporaryDir scratch;
        QVERIFY(store.put("key", writeFile(scratch.filePath("in"), "x")).ok);
        QVERIFY(store.remove("key").ok);
        QCOMPARE(graph.fake.recycled, QStringList{"account/key"});
    }

    void oneDriveStoreRetries_data() {
        QTest::addColumn<bool>("large");
        QTest::addRow("simple") << false;
        QTest::addRow("chunks") << true;
    }

    void oneDriveStoreRetries() {
        QFETCH(bool, large);
        Cloud<GraphFake> graph;
        graph.fake.folders.insert(QStringLiteral("account"));
        graph.fake.lose = large ? once("PUT", "/upload/") : once("PUT", "/me/drive/");
        const auto first = once(large ? "POST" : "PUT", "/me/drive/");
        graph.fake.fault = [first](const HttpRequest& request) -> std::optional<HttpReply> {
            if (!first(request)) return std::nullopt;
            return HttpReply{429, {}, "Retry-After: 1\r\n"};
        };
        OneDriveStore store(graph.session, {}, QStringLiteral("account"));
        store.setRetryForTesting(kQuickRetry);
        QTemporaryDir scratch;
        const QByteArray content = patterned(large ? 6 * 1024 * 1024 : 1000);
        QElapsedTimer clock;
        clock.start();
        const StoreResult result = store.put("key", writeFile(scratch.filePath("in"), content));
        QVERIFY2(result.ok, qPrintable(result.error));
        QVERIFY2(clock.elapsed() >= 900, qPrintable(QString::number(clock.elapsed())));
        QVERIFY(graph.fake.files.value(QStringLiteral("account/key")) == content);
    }

    void signInReturnsCode() {
        Cloud<DriveFake> cloud;
        const CloudApp app = appFor(cloud.server.url());
        Flow flow(app);
        const QString redirect = flow.value("redirect_uri");
        QVERIFY(redirect.startsWith(QLatin1String("http://127.0.0.1:")));
        QCOMPARE(flow.value("client_id"), app.clientId);
        QCOMPARE(flow.value("response_type"), QString("code"));
        QCOMPARE(flow.value("scope"), app.scope);
        QCOMPARE(flow.value("code_challenge_method"), QString("S256"));
        QVERIFY(flow.value("state").size() >= 32);
        QVERIFY(!flow.opened.toString().contains(app.clientSecret));

        QVERIFY(visit(redirect, "/?state=wrong&code=stolen").startsWith("HTTP/1.1 404"));
        QVERIFY(!flow.outcome);
        const QByteArray page = visit(redirect, "/?code=the-code&state=" + flow.value("state").toLatin1());
        QVERIFY(page.startsWith("HTTP/1.1 200"));
        QVERIFY(page.contains("Signed in."));
        QVERIFY(flow.outcome == OAuthLoopback::Outcome::Code);

        const AuthCode code = flow.loopback.authCode();
        QCOMPARE(code.code, QString("the-code"));
        QCOMPARE(QCryptographicHash::hash(code.verifier.toLatin1(), QCryptographicHash::Sha256)
                     .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals),
                 flow.value("code_challenge").toLatin1());
        CloudTokens tokens;
        const StoreResult result = exchangeCode(app, {}, code, {}, &tokens);
        QVERIFY2(result.ok, qPrintable(result.error));
        QCOMPARE(tokens.refresh, QString("refresh-2"));
        const QByteArray body = cloud.server.requests().last().body;
        QVERIFY(body.contains("grant_type=authorization_code"));
        QVERIFY(body.contains("code_verifier=" + code.verifier.toLatin1()));
        QVERIFY(body.contains("client_secret=synthetic-secret"));
    }

    void signInEnds_data() {
        QTest::addColumn<QByteArray>("answer");
        QTest::addColumn<int>("expected");
        QTest::addRow("denied") << QByteArray("error=access_denied") << int(OAuthLoopback::Outcome::Denied);
        QTest::addRow("failed") << QByteArray("error=server_error") << int(OAuthLoopback::Outcome::Failed);
        QTest::addRow("no code") << QByteArray("x=1") << int(OAuthLoopback::Outcome::Failed);
    }

    void signInEnds() {
        QFETCH(QByteArray, answer);
        QFETCH(int, expected);
        Flow flow(microsoftApp(QStringLiteral("synthetic-client")));
        const QByteArray page = visit(flow.value("redirect_uri"), "/?" + answer + "&state=" + flow.value("state").toLatin1());
        QVERIFY(page.contains("Not signed in."));
        QVERIFY(flow.outcome);
        QCOMPARE(int(*flow.outcome), expected);
    }

    void signInTimesOut() {
        Flow flow(microsoftApp(QStringLiteral("synthetic-client")), 30);
        QTRY_VERIFY(flow.outcome == OAuthLoopback::Outcome::TimedOut);
    }

    void signInCancelsAndStopsListening() {
        Flow flow(microsoftApp(QStringLiteral("synthetic-client")));
        flow.loopback.cancel();
        QVERIFY(flow.outcome == OAuthLoopback::Outcome::Cancelled);
        QTcpSocket socket;
        socket.connectToHost(QHostAddress::LocalHost, quint16(QUrl(flow.value("redirect_uri")).port()));
        QVERIFY(!socket.waitForConnected(1000));
    }

    void idTokenNamesTheAccount() {
        const auto token = [](const QByteArray& claims) {
            return QString::fromLatin1("h." + claims.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals)
                                       + ".s");
        };
        QCOMPARE(accountOfIdToken(token(R"({"preferred_username":"synthetic@example.com"})")),
                 QString("synthetic@example.com"));
        QCOMPARE(accountOfIdToken(token(R"({"email":"other@example.com"})")), QString("other@example.com"));
        QCOMPARE(accountOfIdToken(QStringLiteral("garbage")), QString());
    }
};

QTEST_GUILESS_MAIN(TestCloudStore)
#include "test_cloud_store.moc"
