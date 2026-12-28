#pragma once

#include <QtQml/qqmlregistration.h>

#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include <functional>

namespace Zalos::Core::Mcp {

class McpServerController : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY stateChanged FINAL)
    Q_PROPERTY(bool running READ running NOTIFY stateChanged FINAL)
    Q_PROPERTY(int port READ port WRITE setPort NOTIFY stateChanged FINAL)
    Q_PROPERTY(QString bearerToken READ bearerToken NOTIFY tokenChanged FINAL)
    Q_PROPERTY(QString lastError READ lastError NOTIFY stateChanged FINAL)

    // Active Human-in-the-Loop send_message approval request
    Q_PROPERTY(bool hasPendingApproval READ hasPendingApproval NOTIFY pendingApprovalChanged FINAL)
    Q_PROPERTY(QString pendingRequestId READ pendingRequestId NOTIFY pendingApprovalChanged FINAL)
    Q_PROPERTY(QString pendingConversationId READ pendingConversationId NOTIFY pendingApprovalChanged FINAL)
    Q_PROPERTY(QString pendingRecipientName READ pendingRecipientName NOTIFY pendingApprovalChanged FINAL)
    Q_PROPERTY(QString pendingMessageText READ pendingMessageText NOTIFY pendingApprovalChanged FINAL)
    Q_PROPERTY(QString pendingReason READ pendingReason NOTIFY pendingApprovalChanged FINAL)

public:
    explicit McpServerController(QObject* parent = nullptr);
    ~McpServerController() override;

    static McpServerController* instance();
    static inline McpServerController* s_instance = nullptr;

    static constexpr int kDefaultPort = 17432;
    static QString loadStoredToken();
    static int loadStoredPort();

    bool enabled() const { return m_enabled; }
    Q_INVOKABLE void setEnabled(bool on);

    bool running() const { return m_server && m_server->isListening(); }

    int port() const { return m_port; }
    Q_INVOKABLE void setPort(int port);

    QString bearerToken() const { return m_token; }
    Q_INVOKABLE void regenerateToken();
    Q_INVOKABLE QString clientConfigJson() const;

    QString lastError() const { return m_lastError; }

    bool hasPendingApproval() const { return !m_pendingId.isEmpty(); }
    QString pendingRequestId() const { return m_pendingId; }
    QString pendingConversationId() const { return m_pendingConvId; }
    QString pendingRecipientName() const { return m_pendingRecipient; }
    QString pendingMessageText() const { return m_pendingText; }
    QString pendingReason() const { return m_pendingReason; }

    // Decoupled callbacks wired in main.cpp (keeps MCP independent of ZaloClient internals)
    void setDraftHandler(std::function<bool(const QString& convId, const QString& text)> fn);
    void setSendHandler(std::function<bool(const QString& convId, const QString& text)> fn);

    // Called from McpApprovalDialog.qml
    Q_INVOKABLE void approvePending(const QString& requestId);
    Q_INVOKABLE void rejectPending(const QString& requestId);

signals:
    void stateChanged();
    void tokenChanged();
    void pendingApprovalChanged();

private:
    struct PendingRequest {
        QString requestId;
        QJsonValue rpcId;
        QString convId;
        QString recipientName;
        QString text;
        QString reason;
        QPointer<QTcpSocket> socket;
        QPointer<QTimer> timer;
    };

    void loadSettings();
    void ensureToken();
    void startServer();
    void stopServer();
    void handleConnection();
    void processHttpRequest(QTcpSocket* socket, const QByteArray& raw);
    void handleRpc(QTcpSocket* socket, const QJsonObject& req);
    void handleToolCall(QTcpSocket* socket, const QJsonValue& rpcId, const QString& name, const QJsonObject& args);
    void sendHttpJson(QTcpSocket* socket, int statusCode, const QByteArray& statusText, const QJsonObject& body);
    void sendRpcResult(QTcpSocket* socket, const QJsonValue& rpcId, const QJsonObject& result);
    void sendRpcError(QTcpSocket* socket, const QJsonValue& rpcId, int code, const QString& message);
    void finishPending(const QString& requestId, bool approved, const QString& note);
    void syncPendingProperties();

    bool m_enabled{false};
    int m_port{kDefaultPort};
    QString m_token;
    QString m_lastError;
    QTcpServer* m_server{nullptr};
    QHash<QTcpSocket*, QByteArray> m_buffers;
    QHash<QString, PendingRequest> m_pending;

    QString m_pendingId;
    QString m_pendingConvId;
    QString m_pendingRecipient;
    QString m_pendingText;
    QString m_pendingReason;

    std::function<bool(const QString&, const QString&)> m_draftHandler;
    std::function<bool(const QString&, const QString&)> m_sendHandler;
};

} // namespace Zalos::Core::Mcp
