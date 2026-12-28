#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "network/error_catalog.h"
#include "network/message_decoder.h"
#include "network/protocol_drift.h"
#include "network/safe_network_access_manager.h"
#include "network/zalo_api_client.h"
#include "network/zalo_client.h"
#include "network/zalo_crypto.h"
#include "network/zalo_session.h"
#include "platform/app_settings.h"
#include "test_support_loopback.h"

#include <memory>

using namespace Zalos::Core::Network;
using Zalos::Core::Models::MessageItem;
namespace AppSettings = Zalos::Core::Platform::AppSettings;

namespace {

QStringList g_warnings;
QtMessageHandler g_previousHandler = nullptr;

void collectDrift(QtMsgType type, const QMessageLogContext& context, const QString& message) {
    if (message.startsWith(QLatin1String("protocol drift:"))) g_warnings.append(message);
    else g_previousHandler(type, context, message);
}

QString wireDir() {
    return QStringLiteral(ZALOS_SOURCE_DIR) + QStringLiteral("/tests/data/wire");
}

QJsonObject readSample(const QString& name) {
    QFile file(wireDir() + QLatin1Char('/') + name + QStringLiteral(".json"));
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

enum class Mutation { Keep, Remove, Rename };

QJsonValue mutate(const QJsonValue& value, const QStringList& path, Mutation mutation) {
    if (value.isString()) {
        const QJsonObject parsed = QJsonDocument::fromJson(value.toString().toUtf8()).object();
        return QString::fromUtf8(QJsonDocument(mutate(parsed, path, mutation).toObject()).toJson(QJsonDocument::Compact));
    }
    QJsonObject object = value.toObject();
    const QString key = path.first();
    if (path.size() > 1) {
        object[key] = mutate(object.value(key), path.mid(1), mutation);
    } else {
        const QJsonValue removed = object.take(key);
        if (mutation == Mutation::Rename) object.insert(key + QStringLiteral("_renamed"), removed);
    }
    return object;
}

void collectPaths(const QJsonValue& value, const QString& prefix, QStringList* out) {
    const QJsonObject object = value.isString() ? QJsonDocument::fromJson(value.toString().toUtf8()).object() : value.toObject();
    for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
        const QString path = prefix.isEmpty() ? it.key() : prefix + QLatin1Char('.') + it.key();
        out->append(path);
        collectPaths(it.value(), path, out);
    }
}

MessageContext fixtureContext() {
    MessageContext context;
    context.myUid = QStringLiteral("u-me");
    context.language = QStringLiteral("vi");
    context.sticker = [](const QString&) { return QVariantMap{{"url", "https://f.invalid/sticker.png"}}; };
    return context;
}

QJsonObject actualOf(const MessageItem& item, const QString& threadId, const QString& preview) {
    return QJsonObject{
        {"id", item.id},
        {"cliMsgId", item.cliMsgId},
        {"threadId", threadId},
        {"senderId", item.senderId},
        {"isMine", item.isMine},
        {"type", item.messageType},
        {"text", item.text},
        {"mediaUrl", item.mediaUrl},
        {"href", item.href},
        {"fileSize", item.fileSize},
        {"quoteMsgId", item.quoteMsgId},
        {"quoteSender", item.quoteSender},
        {"quoteText", item.quoteText},
        {"isRecalled", item.isRecalled},
        {"isForwarded", item.isForwarded},
        {"reaction", item.reaction},
        {"mentions", item.mentions.size()},
        {"preview", preview},
        {"extra", QJsonObject::fromVariantMap(item.extra)},
    };
}

QString mismatch(const QJsonObject& expected, const QJsonObject& actual) {
    for (auto it = expected.constBegin(); it != expected.constEnd(); ++it) {
        const QJsonValue got = actual.value(it.key());
        if (it.value().isObject()) {
            const QString inner = mismatch(it.value().toObject(), got.toObject());
            if (!inner.isEmpty()) return it.key() + QLatin1Char('.') + inner;
        } else if (got != it.value()) {
            return it.key() + QStringLiteral(" = ")
                + QString::fromUtf8(QJsonDocument(QJsonObject{{"got", got}}).toJson(QJsonDocument::Compact));
        }
    }
    return {};
}

QString checkMessage(const QJsonObject& wire, bool isGroup, const QJsonObject& expected) {
    const MessageContext context = fixtureContext();
    reportMessageDrift(wire, isGroup, context.myUid);
    QString threadId;
    QString preview;
    const MessageItem item = decodeMessage(context, wire, isGroup, &threadId, &preview);
    return mismatch(expected, actualOf(item, threadId, preview));
}

QByteArray sealedEnvelope(const QJsonObject& wire, const QString& key) {
    QJsonObject envelope = wire;
    if (envelope.value("data").isObject()) {
        const QByteArray inner = QJsonDocument(envelope.value("data").toObject()).toJson(QJsonDocument::Compact);
        envelope["data"] = ZaloCrypto::encodeAES(key, inner);
    }
    return QJsonDocument(envelope).toJson(QJsonDocument::Compact);
}

struct Result {
    bool done{false};
    bool ok{false};
    QJsonValue data;
    QString error;
    int code{0};

    ZaloSession::Callback callback() {
        return [this](bool success, const QJsonValue& value, const QString& message, int errorCode) {
            done = true;
            ok = success;
            data = value;
            error = message;
            code = errorCode;
        };
    }
};

struct LoopbackSession {
    TestSupport::LoopbackApi api;
    SafeNetworkAccessManager nam;
    SessionCookieJar jar;
    ZaloSession session{&nam, &jar};

    LoopbackSession() { session.setLoginInfoForTesting(api.loginInfo(QStringLiteral("u-me"))); }
    QString key() const { return api.loginInfo(QStringLiteral("u-me")).value("zpw_enk").toString(); }
};

void call(ZaloSession& session, const QString& name, bool isGroup, ZaloSession::Callback cb) {
    const QString thread = isGroup ? QStringLiteral("g-team") : QStringLiteral("u-peer");
    const QJsonObject target{{"msgId", "6900"}, {"cliMsgId", "1699999999000"}};
    if (name == QLatin1String("sendText")) session.sendText(thread, isGroup, QStringLiteral("Fixture"), cb);
    else if (name == QLatin1String("undo")) session.undoMessage(thread, isGroup, target, cb);
    else if (name == QLatin1String("history")) session.fetchCloudHistory(thread, false, QString(), 50, cb, false);
    else if (name == QLatin1String("historyOld")) session.fetchCloudHistory(thread, false, QString(), 50, cb, true);
    else if (name == QLatin1String("lastMessages")) session.fetchLastMessages({}, {}, cb);
}

QStringList idsOf(const QJsonValue& data) {
    QStringList ids;
    for (const char* list : {"msgs", "groupMsgs"}) {
        for (const QJsonValue& v : data.toObject().value(QLatin1String(list)).toArray()) {
            ids.append(v.toObject().value("msgId").toString());
        }
    }
    return ids;
}

QString checkReplySample(const QJsonObject& sample, const QJsonObject& wire) {
    LoopbackSession loop;
    const QByteArray body = sealedEnvelope(wire, loop.key());
    loop.api.setResponder([body](const TestSupport::LoopbackApi::Request&) { return body; });
    Result result;
    call(loop.session, sample.value("call").toString(), sample.value("isGroup").toBool(), result.callback());
    if (!QTest::qWaitFor([&result] { return result.done; }, 5000)) return QStringLiteral("no reply");
    if (loop.api.count(sample.value("path").toString()) != 1) return QStringLiteral("wrong path ") + loop.api.lastRequest().target;
    if (!result.ok) return QStringLiteral("call failed: ") + result.error;
    const QJsonObject expected = sample.value("expect").toObject();
    if (expected.contains("msgId") && result.data.toObject().value("msgId") != expected.value("msgId")) return QStringLiteral("msgId");
    if (expected.contains("ids")) {
        QStringList want;
        for (const QJsonValue& v : expected.value("ids").toArray()) want.append(v.toString());
        if (idsOf(result.data) != want) return QStringLiteral("ids ") + idsOf(result.data).join(QLatin1Char(','));
    }
    return {};
}

QString checkLoginSample(const QJsonObject& sample, const QJsonObject& wire) {
    QJsonObject outer = wire;
    const QJsonObject inner = wire.value("data").toObject();
    const bool decrypted = wire.contains("data");
    if (decrypted) outer["data"] = QStringLiteral("sealed");
    ProtocolDrift::checkLogin(outer, decrypted, inner);

    const QJsonObject expected = sample.value("expect").toObject();
    SafeNetworkAccessManager nam;
    SessionCookieJar jar;
    ZaloSession session(&nam, &jar);
    session.setLoginInfoForTesting(inner.value("data").toObject());
    if (session.serviceUrls(QStringLiteral("chat")).value(0) != expected.value("chatHost").toString()) return QStringLiteral("chat host");
    if (inner.value("data").toObject().value("uid") != expected.value("uid")) return QStringLiteral("uid");
    return {};
}

QString checkSample(const QJsonObject& sample, const QJsonObject& wire) {
    const QString kind = sample.value("kind").toString();
    if (kind == QLatin1String("message")) {
        return checkMessage(wire, sample.value("isGroup").toBool(), sample.value("expect").toObject());
    }
    if (kind == QLatin1String("reply")) return checkReplySample(sample, wire);
    if (kind == QLatin1String("login")) return checkLoginSample(sample, wire);
    return QStringLiteral("unknown kind");
}

QByteArray wsFrame(int cmd, int subCmd, const QJsonObject& data) {
    QByteArray header(4, '\0');
    header[0] = 1;
    header[1] = static_cast<char>(cmd & 0xFF);
    header[2] = static_cast<char>((cmd >> 8) & 0xFF);
    header[3] = static_cast<char>(subCmd);
    const QByteArray inner = QJsonDocument(QJsonObject{{"data", data}}).toJson(QJsonDocument::Compact);
    return header + QJsonDocument(QJsonObject{{"encrypt", 0}, {"data", QString::fromUtf8(inner)}}).toJson(QJsonDocument::Compact);
}

}

class TestWire : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { g_previousHandler = qInstallMessageHandler(collectDrift); }
    void cleanupTestCase() { qInstallMessageHandler(g_previousHandler); }

    void init() {
        g_warnings.clear();
        ProtocolDrift::resetForTesting();
    }

    void sampleDecodes_data() {
        QTest::addColumn<QString>("name");
        const QStringList files = QDir(wireDir()).entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);
        QVERIFY(files.size() >= 30);
        for (const QString& file : files) {
            const QString name = file.chopped(5);
            QTest::newRow(qPrintable(name)) << name;
        }
    }

    void sampleDecodes() {
        QFETCH(QString, name);
        const QJsonObject sample = readSample(name);
        const QString failure = checkSample(sample, sample.value("wire").toObject());
        QVERIFY2(failure.isEmpty(), qPrintable(failure));
        if (!sample.value("required").toArray().isEmpty()) {
            QVERIFY2(g_warnings.isEmpty(), qPrintable(g_warnings.join(QLatin1Char('\n'))));
        }
    }

    void requiredFieldDriftWarnsOnce_data() { sampleDecodes_data(); }

    void requiredFieldDriftWarnsOnce() {
        QFETCH(QString, name);
        const QJsonObject sample = readSample(name);
        const QJsonObject wire = sample.value("wire").toObject();
        for (const QJsonValue& field : sample.value("required").toArray()) {
            for (const Mutation mutation : {Mutation::Remove, Mutation::Rename}) {
                ProtocolDrift::resetForTesting();
                g_warnings.clear();
                const QJsonObject changed = mutate(wire, field.toString().split(QLatin1Char('.')), mutation).toObject();
                QVERIFY2(changed != wire, qPrintable(field.toString()));
                checkSample(sample, changed);
                checkSample(sample, changed);
                QVERIFY2(g_warnings.size() == 1,
                         qPrintable(field.toString() + QStringLiteral(": ") + QString::number(g_warnings.size())
                                    + QLatin1Char('\n') + g_warnings.join(QLatin1Char('\n'))));
            }
        }
    }

    void optionalFieldsStaySilent_data() { sampleDecodes_data(); }

    void optionalFieldsStaySilent() {
        QFETCH(QString, name);
        const QJsonObject sample = readSample(name);
        const QJsonObject wire = sample.value("wire").toObject();
        QStringList required;
        for (const QJsonValue& field : sample.value("required").toArray()) required.append(field.toString());
        if (required.isEmpty()) return;
        QStringList paths;
        collectPaths(wire, QString(), &paths);
        for (const QString& path : std::as_const(paths)) {
            const bool holdsRequired = std::any_of(required.cbegin(), required.cend(), [&path](const QString& field) {
                return field == path || field.startsWith(path + QLatin1Char('.'));
            });
            if (holdsRequired) continue;
            ProtocolDrift::resetForTesting();
            g_warnings.clear();
            checkSample(sample, mutate(wire, path.split(QLatin1Char('.')), Mutation::Remove).toObject());
            QVERIFY2(g_warnings.isEmpty(), qPrintable(path + QStringLiteral(": ") + g_warnings.join(QLatin1Char('\n'))));
        }
    }

    void warningsNameTheFieldAndNeverTheValues() {
        QJsonObject msg = readSample(QStringLiteral("receive_text")).value("wire").toObject();
        msg.remove("ts");
        msg["msgType"] = QStringLiteral("Secret Value");
        reportMessageDrift(msg, false, QStringLiteral("u-me"));
        QCOMPARE(g_warnings.size(), 1);
        QVERIFY(g_warnings.first().contains(QStringLiteral("message field ts")));
        for (const char* value : {"Secret", "Fixture", "u-peer", "7001"}) {
            QVERIFY(!g_warnings.first().contains(QLatin1String(value)));
        }
    }

    void liveFramesAreChecked() {
        ZaloClient client;
        client.setLoggedInForTesting(true);
        client.setMyUidForTesting(QStringLiteral("u-me"));
        ZaloSession* session = client.apiClient()->session();
        QJsonObject msg = readSample(QStringLiteral("receive_text")).value("wire").toObject();
        session->injectWsBinaryForTesting(wsFrame(501, 0, {{"msgs", QJsonArray{msg}}}));
        QVERIFY2(g_warnings.isEmpty(), qPrintable(g_warnings.join(QLatin1Char('\n'))));

        msg.remove("ts");
        session->injectWsBinaryForTesting(wsFrame(501, 0, {{"msgs", QJsonArray{msg}}}));
        session->injectWsBinaryForTesting(wsFrame(501, 0, {{"msgs", QJsonArray{msg}}}));
        QCOMPARE(g_warnings.size(), 1);
        QVERIFY(g_warnings.first().contains(QStringLiteral("webchat field ts")));

        g_warnings.clear();
        session->injectWsBinaryForTesting(wsFrame(521, 0, {{"messages", QJsonArray{msg}}}));
        QCOMPARE(g_warnings.size(), 1);
        QVERIFY(g_warnings.first().contains(QStringLiteral("ws cmd 521 field groupMsgs")));
    }

    void disabledEndpointMakesNoRequest() {
        LoopbackSession loop;
        loop.session.endpointSwitch().setDisabled({QStringLiteral("/api/message/sms")});
        Result result;
        loop.session.sendText(QStringLiteral("u-peer"), false, QStringLiteral("Fixture"), result.callback());
        QVERIFY(!result.done);
        QTRY_VERIFY(result.done);
        QVERIFY(!result.ok);
        QCOMPARE(result.code, kEndpointDisabledCode);
        QCOMPARE(loop.api.total(), 0);
        QCOMPARE(ErrorCatalog::render(result.code, result.error, false), QStringLiteral("Tính năng này đang tạm ngừng"));
        QCOMPARE(ErrorCatalog::render(result.code, result.error, true), QStringLiteral("This feature is temporarily unavailable"));

        Result other;
        loop.session.sendText(QStringLiteral("g-team"), true, QStringLiteral("Fixture"), other.callback());
        QTRY_VERIFY(other.done);
        QCOMPARE(loop.api.count(QStringLiteral("/api/group/sendmsg")), 1);
    }

    void wildcardCoversUploadPaths() {
        QTemporaryDir dir;
        const QString image = dir.filePath(QStringLiteral("fixture.png"));
        QImage pixels(8, 8, QImage::Format_RGB32);
        pixels.fill(Qt::white);
        QVERIFY(pixels.save(image));
        const QString gif = dir.filePath(QStringLiteral("fixture.gif"));
        QVERIFY(QFile::copy(image, gif));

        LoopbackSession loop;
        loop.session.endpointSwitch().setDisabled({QStringLiteral("/api/*")});
        Result photo;
        Result animation;
        Result avatar;
        loop.session.sendAttachment(QStringLiteral("u-peer"), false, image, QString(), photo.callback());
        loop.session.sendAttachment(QStringLiteral("u-peer"), false, gif, QString(), animation.callback());
        loop.session.uploadProfileAvatar(image, avatar.callback());
        QTRY_VERIFY(photo.done && animation.done && avatar.done);
        QCOMPARE(photo.code, kEndpointDisabledCode);
        QCOMPARE(animation.code, kEndpointDisabledCode);
        QCOMPARE(avatar.code, kEndpointDisabledCode);
        QCOMPARE(loop.api.total(), 0);
    }

    void loginAndLogoutCannotBeDisabled() {
        EndpointSwitch endpoints;
        endpoints.setDisabled({QStringLiteral("*"), QStringLiteral("/api/login/getLoginInfo")});
        QVERIFY(endpoints.isDisabled(QStringLiteral("/api/message/sms")));
        QVERIFY(!endpoints.isDisabled(QStringLiteral("/api/login/getLoginInfo")));
        QVERIFY(!endpoints.isDisabled(QStringLiteral("/api/login/getServerInfo")));
        QVERIFY(!endpoints.isDisabled(QStringLiteral("/api/v2/login/logOut")));

        LoopbackSession loop;
        loop.session.endpointSwitch().setDisabled({QStringLiteral("*")});
        Result result;
        loop.session.logOutServer(result.callback());
        QTRY_VERIFY(result.done);
        QCOMPARE(loop.api.count(QStringLiteral("/api/v2/login/logOut")), 1);
    }

    void switchIsLoadedFromSettings() {
        AppSettings::setValue(QStringLiteral("api/disabledEndpoints"),
                              QStringList{QStringLiteral("/api/message/*"), QStringLiteral("/api/group/sendmsg")});
        SafeNetworkAccessManager nam;
        SessionCookieJar jar;
        ZaloSession session(&nam, &jar);
        AppSettings::removeKey(QStringLiteral("api/disabledEndpoints"));
        QVERIFY(session.endpointSwitch().isDisabled(QStringLiteral("/api/message/undo")));
        QVERIFY(session.endpointSwitch().isDisabled(QStringLiteral("/api/group/sendmsg?")));
        QVERIFY(!session.endpointSwitch().isDisabled(QStringLiteral("/api/group/undomsg")));
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", home.filePath(QStringLiteral("config")).toUtf8());
    qputenv("XDG_DATA_HOME", home.filePath(QStringLiteral("data")).toUtf8());
    qputenv("XDG_CACHE_HOME", home.filePath(QStringLiteral("cache")).toUtf8());
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    TestSupport::keepRequestsLocal();
    TestWire test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_wire.moc"
