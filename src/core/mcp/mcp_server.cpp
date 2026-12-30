#include "mcp_server.h"

#include "app_identity.h"
#include "network/secret_store.h"
#include "platform/app_settings.h"
#include "search/semantic_search.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QUuid>

#include <algorithm>

namespace Zalos::Core::Mcp {

namespace {

constexpr const char* kSecretName = "noza_mcp_bearer_token";
constexpr const char* kSecretLabel = "Noza Local MCP Bearer Token";
constexpr int kTokenRawBytes = 32;

QString generateRandomHexToken() {
    QByteArray raw(kTokenRawBytes, Qt::Uninitialized);
    auto* rng = QRandomGenerator::system();
    for (int i = 0; i < kTokenRawBytes; i += 4) {
        const quint32 v = rng->generate();
        raw[i] = static_cast<char>(v & 0xFF);
        raw[i + 1] = static_cast<char>((v >> 8) & 0xFF);
        raw[i + 2] = static_cast<char>((v >> 16) & 0xFF);
        raw[i + 3] = static_cast<char>((v >> 24) & 0xFF);
    }
    return QString::fromLatin1(raw.toHex());
}

QJsonObject textToolContent(const QJsonObject& data) {
    QJsonObject item;
    item[QStringLiteral("type")] = QStringLiteral("text");
    item[QStringLiteral("text")] = QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact));
    QJsonObject result;
    result[QStringLiteral("content")] = QJsonArray{item};
    return result;
}

QJsonArray variantListToJsonArray(const QVariantList& list) {
    QJsonArray arr;
    for (const QVariant& v : list) {
        arr.append(QJsonValue::fromVariant(v));
    }
    return arr;
}

} // namespace

McpServerController* McpServerController::instance() {
    if (!s_instance) new McpServerController();
    return s_instance;
}

QString mcpTokenFilePath() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return dir + QStringLiteral("/mcp.token");
}

QString readTokenFile() {
    QFile f(mcpTokenFilePath());
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    return QString::fromUtf8(f.readAll()).trimmed();
}

bool writeTokenFile(const QString& token) {
    const QString path = mcpTokenFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) return false;
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    f.write(token.toUtf8());
    f.close();
    return true;
}

QString McpServerController::loadStoredToken() {
    if (const QString fromFile = readTokenFile(); !fromFile.isEmpty()) {
        return fromFile;
    }
    Platform::AppSettings::Scope settings;
    return settings.value("mcp/fallbackToken").toString();
}

int McpServerController::loadStoredPort() {
    Platform::AppSettings::Scope settings;
    return std::clamp(settings.value("mcp/port", kDefaultPort).toInt(), 1024, 65535);
}

McpServerController::McpServerController(QObject* parent) : QObject(parent) {
    s_instance = this;
    loadSettings();
    if (m_enabled) {
        ensureToken();
        startServer();
    }
}

McpServerController::~McpServerController() {
    stopServer();
    if (s_instance == this) s_instance = nullptr;
}

void McpServerController::loadSettings() {
    Platform::AppSettings::Scope settings;
    m_enabled = settings.value("mcp/enabled", false).toBool();
    m_port = std::clamp(settings.value("mcp/port", kDefaultPort).toInt(), 1024, 65535);
}

void McpServerController::ensureToken() {
    m_token = loadStoredToken();
    if (!m_token.isEmpty()) return;
    regenerateToken();
}

void McpServerController::regenerateToken() {
    m_token = generateRandomHexToken();
    Platform::AppSettings::Scope settings;
    if (writeTokenFile(m_token)) {
        settings.remove("mcp/fallbackToken");
    } else {
        settings.setValue("mcp/fallbackToken", m_token);
    }
    emit tokenChanged();
}

void McpServerController::setEnabled(bool on) {
    if (m_enabled == on) return;
    m_enabled = on;
    Platform::AppSettings::Scope().setValue("mcp/enabled", m_enabled);
    if (m_enabled) {
        ensureToken();
        startServer();
    } else {
        stopServer();
    }
    emit stateChanged();
}

void McpServerController::setPort(int port) {
    const int clamped = std::clamp(port, 1024, 65535);
    if (m_port == clamped) return;
    m_port = clamped;
    Platform::AppSettings::Scope().setValue("mcp/port", m_port);
    if (m_enabled) {
        stopServer();
        startServer();
    }
    emit stateChanged();
}

void McpServerController::setDraftHandler(std::function<bool(const QString&, const QString&)> fn) {
    m_draftHandler = std::move(fn);
}

void McpServerController::setSendHandler(std::function<bool(const QString&, const QString&)> fn) {
    m_sendHandler = std::move(fn);
}

QString McpServerController::clientConfigJson() const {
    const QString exe = QCoreApplication::applicationFilePath();
    QJsonObject nozaEntry;
    nozaEntry[QStringLiteral("command")] = exe;
    nozaEntry[QStringLiteral("args")] = QJsonArray{QStringLiteral("--mcp")};

    QJsonObject servers;
    servers[QStringLiteral("noza")] = nozaEntry;

    QJsonObject root;
    root[QStringLiteral("mcpServers")] = servers;
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
}

void McpServerController::startServer() {
    if (m_server && m_server->isListening()) return;
    if (!m_server) {
        m_server = new QTcpServer(this);
        connect(m_server, &QTcpServer::newConnection, this, &McpServerController::handleConnection);
    }
    // Security invariant: strictly bind to 127.0.0.1
    if (!m_server->listen(QHostAddress::LocalHost, static_cast<quint16>(m_port))) {
        m_lastError = m_server->errorString();
    } else {
        m_lastError.clear();
    }
    emit stateChanged();
}

void McpServerController::stopServer() {
    const QList<QString> ids = m_pending.keys();
    for (const QString& id : ids) {
        finishPending(id, false, QStringLiteral("MCP server stopped"));
    }
    if (m_server) {
        m_server->close();
    }
    m_buffers.clear();
    emit stateChanged();
}

void McpServerController::handleConnection() {
    while (QTcpSocket* socket = m_server->nextPendingConnection()) {
        connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
            QByteArray& buf = m_buffers[socket];
            buf.append(socket->readAll());
            const qsizetype hdrEnd = buf.indexOf("\r\n\r\n");
            if (hdrEnd < 0) return;

            const QByteArray headerPart = buf.left(hdrEnd);
            qsizetype contentLength = 0;
            for (const QByteArray& line : headerPart.split('\n')) {
                if (line.toLower().startsWith("content-length:")) {
                    contentLength = line.mid(15).trimmed().toLongLong();
                }
            }
            if (buf.size() < hdrEnd + 4 + contentLength) return;

            const QByteArray fullReq = buf.left(hdrEnd + 4 + contentLength);
            buf.remove(0, hdrEnd + 4 + contentLength);
            processHttpRequest(socket, fullReq);
        });
        connect(socket, &QTcpSocket::disconnected, this, [this, socket]() {
            m_buffers.remove(socket);
            socket->deleteLater();
        });
    }
}

void McpServerController::processHttpRequest(QTcpSocket* socket, const QByteArray& raw) {
    const qsizetype hdrEnd = raw.indexOf("\r\n\r\n");
    if (hdrEnd < 0) {
        sendHttpJson(socket, 400, "Bad Request", {{QStringLiteral("error"), QStringLiteral("Malformed HTTP request")}});
        return;
    }

    const QList<QByteArray> headerLines = raw.left(hdrEnd).split('\n');
    const QByteArray body = raw.mid(hdrEnd + 4);
    if (headerLines.isEmpty()) {
        sendHttpJson(socket, 400, "Bad Request", {{QStringLiteral("error"), QStringLiteral("Empty request")}});
        return;
    }

    const QList<QByteArray> reqLine = headerLines.first().trimmed().split(' ');
    const QByteArray method = reqLine.size() > 0 ? reqLine[0] : QByteArray();
    const QByteArray path = reqLine.size() > 1 ? reqLine[1] : QByteArray();

    QByteArray authHeader;
    for (int i = 1; i < headerLines.size(); ++i) {
        const QByteArray line = headerLines[i].trimmed();
        if (line.toLower().startsWith("authorization:")) {
            authHeader = line.mid(14).trimmed();
            break;
        }
    }

    const QByteArray expected = QByteArray("Bearer ") + m_token.toUtf8();
    if (authHeader.isEmpty() || authHeader != expected) {
        sendHttpJson(socket, 401, "Unauthorized", {{QStringLiteral("error"), QStringLiteral("Invalid or missing Bearer token")}});
        return;
    }

    if (method == "GET" && path == "/health") {
        sendHttpJson(socket, 200, "OK", {
            {QStringLiteral("status"), QStringLiteral("ok")},
            {QStringLiteral("app"), QStringLiteral(ZALOS_APP_NAME)},
            {QStringLiteral("port"), m_port}
        });
        return;
    }

    if (method != "POST" || (path != "/mcp" && path != "/")) {
        sendHttpJson(socket, 404, "Not Found", {{QStringLiteral("error"), QStringLiteral("Use POST /mcp")}});
        return;
    }

    QJsonParseError parseErr{};
    const QJsonDocument doc = QJsonDocument::fromJson(body, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        sendHttpJson(socket, 400, "Bad Request", {{QStringLiteral("error"), QStringLiteral("Invalid JSON-RPC payload")}});
        return;
    }
    handleRpc(socket, doc.object());
}

void McpServerController::handleRpc(QTcpSocket* socket, const QJsonObject& req) {
    const QJsonValue rpcId = req.value(QStringLiteral("id"));
    const QString method = req.value(QStringLiteral("method")).toString();
    const QJsonObject params = req.value(QStringLiteral("params")).toObject();

    if (method == QLatin1String("initialize")) {
        QJsonObject serverInfo;
        serverInfo[QStringLiteral("name")] = QStringLiteral("noza-local-mcp");
        serverInfo[QStringLiteral("version")] = QStringLiteral("1.0.0");

        QJsonObject toolsCap;
        toolsCap[QStringLiteral("listChanged")] = false;
        QJsonObject caps;
        caps[QStringLiteral("tools")] = toolsCap;

        QJsonObject res;
        res[QStringLiteral("protocolVersion")] = QStringLiteral("2024-11-05");
        res[QStringLiteral("serverInfo")] = serverInfo;
        res[QStringLiteral("capabilities")] = caps;
        sendRpcResult(socket, rpcId, res);
        return;
    }

    if (method == QLatin1String("notifications/initialized") || method == QLatin1String("ping")) {
        sendRpcResult(socket, rpcId, QJsonObject{});
        return;
    }

    if (method == QLatin1String("tools/list")) {
        auto makeTool = [](const QString& name, const QString& desc, const QJsonObject& props, const QJsonArray& reqFields) {
            QJsonObject schema;
            schema[QStringLiteral("type")] = QStringLiteral("object");
            schema[QStringLiteral("properties")] = props;
            if (!reqFields.isEmpty()) schema[QStringLiteral("required")] = reqFields;
            QJsonObject t;
            t[QStringLiteral("name")] = name;
            t[QStringLiteral("description")] = desc;
            t[QStringLiteral("inputSchema")] = schema;
            return t;
        };

        QJsonArray tools;
        tools.append(makeTool(
            QStringLiteral("list_conversations"),
            QStringLiteral("List recent conversations from Noza's local store (read-only)."),
            QJsonObject{
                {QStringLiteral("limit"), QJsonObject{{QStringLiteral("type"), QStringLiteral("integer")}}},
                {QStringLiteral("unread_only"), QJsonObject{{QStringLiteral("type"), QStringLiteral("boolean")}}}
            },
            {}));
        tools.append(makeTool(
            QStringLiteral("get_messages"),
            QStringLiteral("Fetch recent messages in a conversation (read-only)."),
            QJsonObject{
                {QStringLiteral("conversation_id"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}},
                {QStringLiteral("limit"), QJsonObject{{QStringLiteral("type"), QStringLiteral("integer")}}},
                {QStringLiteral("before_ts"), QJsonObject{{QStringLiteral("type"), QStringLiteral("integer")}}}
            },
            QJsonArray{QStringLiteral("conversation_id")}));
        tools.append(makeTool(
            QStringLiteral("search_messages"),
            QStringLiteral("Hybrid local search (SQLite FTS5 + semantic vector RRF) across messages (read-only)."),
            QJsonObject{
                {QStringLiteral("query"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}},
                {QStringLiteral("mode"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}},
                {QStringLiteral("limit"), QJsonObject{{QStringLiteral("type"), QStringLiteral("integer")}}}
            },
            QJsonArray{QStringLiteral("query")}));
        tools.append(makeTool(
            QStringLiteral("create_draft"),
            QStringLiteral("Insert a draft reply into Noza's composer for the user to review and send."),
            QJsonObject{
                {QStringLiteral("conversation_id"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}},
                {QStringLiteral("text"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}}
            },
            QJsonArray{QStringLiteral("conversation_id"), QStringLiteral("text")}));
        tools.append(makeTool(
            QStringLiteral("send_message"),
            QStringLiteral("Request to send a message. ALWAYS prompts the user in Noza for explicit Human-in-the-Loop approval before sending."),
            QJsonObject{
                {QStringLiteral("conversation_id"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}},
                {QStringLiteral("text"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}},
                {QStringLiteral("reason"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}}
            },
            QJsonArray{QStringLiteral("conversation_id"), QStringLiteral("text")}));

        sendRpcResult(socket, rpcId, QJsonObject{{QStringLiteral("tools"), tools}});
        return;
    }

    if (method == QLatin1String("tools/call")) {
        const QString name = params.value(QStringLiteral("name")).toString();
        const QJsonObject args = params.value(QStringLiteral("arguments")).toObject();
        handleToolCall(socket, rpcId, name, args);
        return;
    }

    sendRpcError(socket, rpcId, -32601, QStringLiteral("Method not found: ") + method);
}

void McpServerController::handleToolCall(QTcpSocket* socket, const QJsonValue& rpcId, const QString& name, const QJsonObject& args) {
    auto* searchEngine = Search::SemanticSearchEngine::instance();

    if (name == QLatin1String("list_conversations")) {
        const int limit = args.value(QStringLiteral("limit")).toInt(30);
        const bool unreadOnly = args.value(QStringLiteral("unread_only")).toBool(false);
        const QVariantList rows = searchEngine->listConversations(limit, unreadOnly);
        sendRpcResult(socket, rpcId, textToolContent({{QStringLiteral("conversations"), variantListToJsonArray(rows)}}));
        return;
    }

    if (name == QLatin1String("get_messages")) {
        const QString convId = args.value(QStringLiteral("conversation_id")).toString();
        const int limit = args.value(QStringLiteral("limit")).toInt(30);
        const qint64 beforeTs = static_cast<qint64>(args.value(QStringLiteral("before_ts")).toDouble(0));
        const QVariantList rows = searchEngine->getMessages(convId, limit, beforeTs);
        sendRpcResult(socket, rpcId, textToolContent({{QStringLiteral("messages"), variantListToJsonArray(rows)}}));
        return;
    }

    if (name == QLatin1String("search_messages")) {
        const QString query = args.value(QStringLiteral("query")).toString();
        const QString mode = args.value(QStringLiteral("mode")).toString(QStringLiteral("hybrid"));
        const int limit = args.value(QStringLiteral("limit")).toInt(20);
        const QVariantList rows = searchEngine->search(query, mode, limit);
        sendRpcResult(socket, rpcId, textToolContent({{QStringLiteral("results"), variantListToJsonArray(rows)}}));
        return;
    }

    if (name == QLatin1String("create_draft")) {
        const QString convId = args.value(QStringLiteral("conversation_id")).toString();
        const QString text = args.value(QStringLiteral("text")).toString();
        const bool ok = m_draftHandler ? m_draftHandler(convId, text) : false;
        sendRpcResult(socket, rpcId, textToolContent({
            {QStringLiteral("status"), ok ? QStringLiteral("draft_saved") : QStringLiteral("failed")},
            {QStringLiteral("conversation_id"), convId}
        }));
        return;
    }

    if (name == QLatin1String("send_message")) {
        const QString convId = args.value(QStringLiteral("conversation_id")).toString();
        const QString text = args.value(QStringLiteral("text")).toString();
        const QString reason = args.value(QStringLiteral("reason")).toString();
        if (convId.isEmpty() || text.isEmpty()) {
            sendRpcError(socket, rpcId, -32602, QStringLiteral("conversation_id and text are required"));
            return;
        }

        // Resolve human-readable recipient name if available
        QString recipientName = convId;
        const QVariantList convs = searchEngine->listConversations(100, false);
        for (const QVariant& v : convs) {
            const QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("id")).toString() == convId) {
                const QString n = m.value(QStringLiteral("name")).toString();
                if (!n.isEmpty()) recipientName = n;
                break;
            }
        }

        const QString reqId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        PendingRequest pr;
        pr.requestId = reqId;
        pr.rpcId = rpcId;
        pr.convId = convId;
        pr.recipientName = recipientName;
        pr.text = text;
        pr.reason = reason;
        pr.socket = socket;

        auto* timer = new QTimer(this);
        timer->setSingleShot(true);
        timer->setInterval(60000);
        connect(timer, &QTimer::timeout, this, [this, reqId]() {
            finishPending(reqId, false, QStringLiteral("Approval timed out (60s)"));
        });
        timer->start();
        pr.timer = timer;

        m_pending.insert(reqId, pr);
        syncPendingProperties();
        return;
    }

    sendRpcError(socket, rpcId, -32601, QStringLiteral("Unknown tool: ") + name);
}

void McpServerController::approvePending(const QString& requestId) {
    finishPending(requestId, true, QStringLiteral("Approved by user"));
}

void McpServerController::rejectPending(const QString& requestId) {
    finishPending(requestId, false, QStringLiteral("Rejected by user"));
}

void McpServerController::finishPending(const QString& requestId, bool approved, const QString& note) {
    if (!m_pending.contains(requestId)) return;
    PendingRequest pr = m_pending.take(requestId);
    if (pr.timer) {
        pr.timer->stop();
        pr.timer->deleteLater();
    }
    syncPendingProperties();

    QJsonObject payload;
    if (approved) {
        const bool sent = m_sendHandler ? m_sendHandler(pr.convId, pr.text) : false;
        payload[QStringLiteral("status")] = sent ? QStringLiteral("sent") : QStringLiteral("send_failed");
        payload[QStringLiteral("conversation_id")] = pr.convId;
        payload[QStringLiteral("note")] = note;
    } else {
        payload[QStringLiteral("status")] = QStringLiteral("denied");
        payload[QStringLiteral("conversation_id")] = pr.convId;
        payload[QStringLiteral("note")] = note;
    }

    if (pr.socket && pr.socket->state() == QAbstractSocket::ConnectedState) {
        sendRpcResult(pr.socket, pr.rpcId, textToolContent(payload));
    }
}

void McpServerController::syncPendingProperties() {
    if (m_pending.isEmpty()) {
        m_pendingId.clear();
        m_pendingConvId.clear();
        m_pendingRecipient.clear();
        m_pendingText.clear();
        m_pendingReason.clear();
    } else {
        const PendingRequest& pr = m_pending.begin().value();
        m_pendingId = pr.requestId;
        m_pendingConvId = pr.convId;
        m_pendingRecipient = pr.recipientName;
        m_pendingText = pr.text;
        m_pendingReason = pr.reason;
    }
    emit pendingApprovalChanged();
}

void McpServerController::sendHttpJson(QTcpSocket* socket, int statusCode, const QByteArray& statusText, const QJsonObject& body) {
    if (!socket || socket->state() != QAbstractSocket::ConnectedState) return;
    const QByteArray payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
    QByteArray resp;
    resp.append("HTTP/1.1 ");
    resp.append(QByteArray::number(statusCode));
    resp.append(' ');
    resp.append(statusText);
    resp.append("\r\nContent-Type: application/json\r\nContent-Length: ");
    resp.append(QByteArray::number(payload.size()));
    resp.append("\r\nConnection: close\r\n\r\n");
    resp.append(payload);
    socket->write(resp);
    socket->flush();
    socket->disconnectFromHost();
}

void McpServerController::sendRpcResult(QTcpSocket* socket, const QJsonValue& rpcId, const QJsonObject& result) {
    QJsonObject env;
    env[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    env[QStringLiteral("id")] = rpcId;
    env[QStringLiteral("result")] = result;
    sendHttpJson(socket, 200, "OK", env);
}

void McpServerController::sendRpcError(QTcpSocket* socket, const QJsonValue& rpcId, int code, const QString& message) {
    QJsonObject err;
    err[QStringLiteral("code")] = code;
    err[QStringLiteral("message")] = message;
    QJsonObject env;
    env[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    env[QStringLiteral("id")] = rpcId;
    env[QStringLiteral("error")] = err;
    sendHttpJson(socket, 200, "OK", env);
}

} // namespace Zalos::Core::Mcp
