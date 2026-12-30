#include "sidecar_adapter.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QUrl>

namespace Zalos::Core::Platforms {

SidecarMessengerAdapter::SidecarMessengerAdapter(const QString& platformId,
                                                 const QString& displayName,
                                                 const QString& iconName,
                                                 const QString& accentColor,
                                                 const QString& binaryName,
                                                 const QString& engineLabel,
                                                 const QString& installHint,
                                                 QObject* parent)
    : IMessengerAdapter(platformId, displayName, iconName, accentColor, parent)
    , m_binaryName(binaryName)
    , m_engineLabel(engineLabel)
    , m_installHint(installHint)
    , m_bridge(new SidecarBridge(this))
    , m_typingClearTimer(new QTimer(this)) {
    m_typingClearTimer->setSingleShot(true);
    m_typingClearTimer->setInterval(5000);
    connect(m_typingClearTimer, &QTimer::timeout, this, [this]() {
        setTypingText(QString());
    });
    connect(m_bridge, &SidecarBridge::eventReceived, this, &SidecarMessengerAdapter::handleBridgeEvent);
    connect(m_bridge, &SidecarBridge::stopped, this, &SidecarMessengerAdapter::handleBridgeStopped);
    probeEngine();
}

SidecarMessengerAdapter::~SidecarMessengerAdapter() {
    m_bridge->stop();
}

QString SidecarMessengerAdapter::engineSummary() const {
    if (m_resolvedBinaryPath.isEmpty()) {
        return QStringLiteral("%1 (%2 chưa có)").arg(m_engineLabel, m_binaryName);
    }
    return QStringLiteral("%1 (%2)").arg(m_engineLabel, QFileInfo(m_resolvedBinaryPath).fileName());
}

void SidecarMessengerAdapter::probeEngine() {
    m_resolvedBinaryPath = SidecarBridge::findSidecarBinary(m_binaryName, m_enginePath);
#ifdef Q_OS_WIN
    // Our launcher is only usable together with the adjacent JS runtime.
    // A user-provided standalone executable may have a different layout.
    const QDir bundled(QCoreApplication::applicationDirPath() + QStringLiteral("/bridges"));
    if (m_binaryName == QLatin1String("noza-line-bridge") && !m_resolvedBinaryPath.isEmpty()
        && QFileInfo(m_resolvedBinaryPath) == QFileInfo(bundled.filePath(QStringLiteral("noza-line-bridge.exe")))) {
        for (const auto *part : {"line/node.exe", "line/bridge.mjs", "line/node_modules/@evex-dev/linejs/package.json"}) {
            if (!QFileInfo(bundled.filePath(QString::fromLatin1(part))).isFile()) {
                m_resolvedBinaryPath.clear();
                break;
            }
        }
    }
#endif
    if (!m_resolvedBinaryPath.isEmpty() && lastError() == m_installHint) {
        setLastError({});
        setConnectionState(QStringLiteral("disconnected"), QStringLiteral("Sẵn sàng kết nối"));
    }
    emit engineStatusChanged();
}

void SidecarMessengerAdapter::connectAdapter() {
    probeEngine();
    if (m_resolvedBinaryPath.isEmpty()) {
        setLastError(m_installHint);
        setConnectionState(QStringLiteral("error"), QStringLiteral("Chưa tìm thấy %1").arg(m_binaryName));
        return;
    }

    if (m_bridge->isRunning()) {
        m_bridge->call(QStringLiteral("connect"), {{QStringLiteral("data_dir"), dataDirectory()}});
        return;
    }

    setLastError(QString());
    setConnectionState(QStringLiteral("connecting"), QStringLiteral("Đang khởi động %1...").arg(m_displayName));

    if (!m_bridge->start(m_resolvedBinaryPath, {QStringLiteral("--data-dir"), dataDirectory()}, dataDirectory())) {
        setLastError(QStringLiteral("Không thể khởi động tiến trình %1.").arg(m_binaryName));
        setConnectionState(QStringLiteral("error"), QStringLiteral("Lỗi khởi động bridge"));
        return;
    }

    m_bridge->call(QStringLiteral("connect"), {{QStringLiteral("data_dir"), dataDirectory()}},
                   [this](const QJsonObject&, const QString& err) {
                       if (!err.isEmpty()) {
                           setLastError(err);
                           setConnectionState(QStringLiteral("error"), err);
                       }
                   });
}

void SidecarMessengerAdapter::disconnectAdapter() {
    if (m_bridge->isRunning()) {
        m_bridge->call(QStringLiteral("disconnect"));
        m_bridge->stop();
    }
    clearAuthChallenge();
    setTypingText(QString());
    setLoadingHistory(false);
    setConnectionState(QStringLiteral("disconnected"), QStringLiteral("Đã ngắt kết nối %1").arg(m_displayName));
}

void SidecarMessengerAdapter::logoutAdapter() {
    if (m_bridge->isRunning()) {
        m_bridge->call(QStringLiteral("logout"));
    }
    m_bridge->stop();
    IMessengerAdapter::logoutAdapter();
    setConnectionState(QStringLiteral("disconnected"), QStringLiteral("Đã đăng xuất %1").arg(m_displayName));
}

void SidecarMessengerAdapter::submitAuthInput(const QString& value) {
    const QString trimmed = value.trimmed();
    if (trimmed.isEmpty() || !m_bridge->isRunning()) return;

    m_bridge->call(QStringLiteral("submit_auth"), {
        {QStringLiteral("stage"), m_authStage},
        {QStringLiteral("value"), trimmed},
    }, [this](const QJsonObject&, const QString& err) {
        if (!err.isEmpty()) setLastError(err);
    });
}

void SidecarMessengerAdapter::requestQrAuth() {
    if (!m_bridge->isRunning()) {
        connectAdapter();
        return;
    }
    m_bridge->call(QStringLiteral("request_qr"), {}, [this](const QJsonObject&, const QString& err) {
        if (!err.isEmpty()) setLastError(err);
    });
}

void SidecarMessengerAdapter::refreshConversations() {
    if (!m_bridge->isRunning() || !isConnected()) return;
    m_bridge->call(QStringLiteral("list_conversations"), {{QStringLiteral("limit"), 60}},
                   [this](const QJsonObject& result, const QString& err) {
                       if (!err.isEmpty()) {
                           setLastError(err);
                           return;
                       }
                       const QJsonArray items = result.value(QStringLiteral("conversations")).toArray();
                       QVector<MessengerConversation> list;
                       list.reserve(items.size());
                       for (const QJsonValue& v : items) {
                           if (v.isObject()) list.push_back(parseConversation(v.toObject()));
                       }
                       m_conversations->setConversations(list);
                   });
}

void SidecarMessengerAdapter::selectConversation(const QString& conversationId) {
    IMessengerAdapter::selectConversation(conversationId);
    m_messages->clear();
    if (!m_bridge->isRunning() || !isConnected() || conversationId.isEmpty()) return;

    setLoadingHistory(true);
    m_bridge->call(QStringLiteral("get_messages"), {
        {QStringLiteral("conversation_id"), conversationId},
        {QStringLiteral("limit"), 60},
    }, [this, conversationId](const QJsonObject& result, const QString& err) {
        setLoadingHistory(false);
        if (conversationId != m_selectedConversationId) return;
        if (!err.isEmpty()) {
            setLastError(err);
            return;
        }
        const QJsonArray arr = result.value(QStringLiteral("messages")).toArray();
        QVector<MessengerMessage> parsed;
        parsed.reserve(arr.size());
        for (const QJsonValue& v : arr) {
            if (v.isObject()) parsed.push_back(parseMessage(v.toObject()));
        }
        m_messages->setMessages(parsed);
        markConversationRead(conversationId);
    });
}

void SidecarMessengerAdapter::loadOlderMessages() {
    if (!m_bridge->isRunning() || !isConnected() || m_selectedConversationId.isEmpty() || m_loadingHistory) return;
    const QString oldestId = m_messages->oldestMessageId();
    if (oldestId.isEmpty()) return;

    const QString convId = m_selectedConversationId;
    setLoadingHistory(true);
    m_bridge->call(QStringLiteral("get_messages"), {
        {QStringLiteral("conversation_id"), convId},
        {QStringLiteral("before_id"), oldestId},
        {QStringLiteral("limit"), 40},
    }, [this, convId](const QJsonObject& result, const QString& err) {
        setLoadingHistory(false);
        if (convId != m_selectedConversationId) return;
        if (!err.isEmpty()) {
            setLastError(err);
            return;
        }
        const QJsonArray arr = result.value(QStringLiteral("messages")).toArray();
        QVector<MessengerMessage> parsed;
        parsed.reserve(arr.size());
        for (const QJsonValue& v : arr) {
            if (v.isObject()) parsed.push_back(parseMessage(v.toObject()));
        }
        m_messages->prependMessages(parsed);
    });
}

void SidecarMessengerAdapter::markConversationRead(const QString& conversationId) {
    IMessengerAdapter::markConversationRead(conversationId);
    if (!m_bridge->isRunning() || !isConnected() || conversationId.isEmpty()) return;
    m_bridge->call(QStringLiteral("mark_read"), {
        {QStringLiteral("conversation_id"), conversationId},
        {QStringLiteral("message_id"), m_messages->latestMessageId()},
    });
}

bool SidecarMessengerAdapter::sendMessage(const QString& conversationId,
                                          const QString& text,
                                          const QString& replyToMessageId) {
    const QString trimmed = text.trimmed();
    if (!m_bridge->isRunning() || !isConnected() || conversationId.isEmpty() || trimmed.isEmpty()) {
        return false;
    }

    QJsonObject params{
        {QStringLiteral("conversation_id"), conversationId},
        {QStringLiteral("text"), trimmed},
    };
    if (!replyToMessageId.isEmpty()) {
        params.insert(QStringLiteral("reply_to_id"), replyToMessageId);
    }

    m_bridge->call(QStringLiteral("send_message"), params,
                   [this](const QJsonObject& result, const QString& err) {
                       if (!err.isEmpty()) {
                           setLastError(err);
                           return;
                       }
                       if (result.contains(QStringLiteral("message")) && result.value(QStringLiteral("message")).isObject()) {
                           const auto msg = parseMessage(result.value(QStringLiteral("message")).toObject());
                           if (msg.conversationId == m_selectedConversationId) {
                               m_messages->appendOrUpdateMessage(msg);
                           }
                       }
                   });
    return true;
}

bool SidecarMessengerAdapter::sendAttachment(const QString& conversationId,
                                             const QString& filePath,
                                             const QString& caption) {
    const QString localPath = normalizeLocalPath(filePath);
    if (!m_bridge->isRunning() || !isConnected() || conversationId.isEmpty()
        || localPath.isEmpty() || !QFileInfo::exists(localPath)) {
        return false;
    }

    m_bridge->call(QStringLiteral("send_attachment"), {
        {QStringLiteral("conversation_id"), conversationId},
        {QStringLiteral("file_path"), localPath},
        {QStringLiteral("caption"), caption.trimmed()},
    }, [this](const QJsonObject& result, const QString& err) {
        if (!err.isEmpty()) {
            setLastError(err);
            return;
        }
        if (result.contains(QStringLiteral("message")) && result.value(QStringLiteral("message")).isObject()) {
            const auto msg = parseMessage(result.value(QStringLiteral("message")).toObject());
            if (msg.conversationId == m_selectedConversationId) {
                m_messages->appendOrUpdateMessage(msg);
            }
        }
    });
    return true;
}

void SidecarMessengerAdapter::handleBridgeEvent(const QString& eventName, const QJsonObject& params) {
    if (eventName == QLatin1String("auth.qr")) {
        const QString code = params.value(QStringLiteral("code")).toString();
        const QString prompt = params.value(QStringLiteral("prompt")).toString(
            QStringLiteral("Mở %1 trên điện thoại để quét mã QR liên kết thiết bị.").arg(m_displayName));
        setAuthChallenge(QStringLiteral("qr"), prompt, code);
        return;
    }

    if (eventName == QLatin1String("auth.pin")) {
        const QString pin = params.value(QStringLiteral("pin")).toString();
        const QString prompt = params.value(QStringLiteral("prompt")).toString(
            QStringLiteral("Nhập mã xác nhận %1 trên ứng dụng %2 điện thoại của bạn.").arg(pin, m_displayName));
        setAuthChallenge(QStringLiteral("pin_display"), prompt);
        return;
    }

    if (eventName == QLatin1String("auth.challenge")) {
        const QString stage = params.value(QStringLiteral("stage")).toString(QStringLiteral("code"));
        const QString prompt = params.value(QStringLiteral("prompt")).toString();
        setAuthChallenge(stage, prompt);
        return;
    }

    if (eventName == QLatin1String("typing")) {
        const QString convId = params.value(QStringLiteral("conversation_id")).toString();
        if (convId != m_selectedConversationId) return;
        const bool typing = params.value(QStringLiteral("typing")).toBool(true);
        const QString sender = params.value(QStringLiteral("sender_name")).toString();
        if (!typing) {
            m_typingClearTimer->stop();
            setTypingText(QString());
        } else {
            setTypingText(sender.isEmpty() ? QStringLiteral("Đang nhập...")
                                           : QStringLiteral("%1 đang nhập...").arg(sender));
            m_typingClearTimer->start();
        }
        return;
    }

    if (eventName == QLatin1String("state.changed")) {
        const QString state = params.value(QStringLiteral("state")).toString(QStringLiteral("disconnected"));
        const QString message = params.value(QStringLiteral("message")).toString();
        if (state == QLatin1String("connected")) {
            clearAuthChallenge();
            setAccountProfile(params.value(QStringLiteral("account_name")).toString(),
                              params.value(QStringLiteral("account_handle")).toString());
            setConnectionState(QStringLiteral("connected"),
                               message.isEmpty() ? QStringLiteral("Đã kết nối %1").arg(m_displayName) : message);
            refreshConversations();
        } else if (state == QLatin1String("error")) {
            clearAuthChallenge();
            setLastError(message);
            setConnectionState(QStringLiteral("error"), message);
        } else {
            setConnectionState(state, message);
        }
        return;
    }

    if (eventName == QLatin1String("conversations.sync")) {
        const QJsonArray arr = params.value(QStringLiteral("conversations")).toArray();
        QVector<MessengerConversation> list;
        list.reserve(arr.size());
        for (const QJsonValue& v : arr) {
            if (v.isObject()) list.push_back(parseConversation(v.toObject()));
        }
        m_conversations->setConversations(list);
        return;
    }

    if (eventName == QLatin1String("conversation.upsert")) {
        m_conversations->upsertConversation(parseConversation(params));
        return;
    }

    if (eventName == QLatin1String("message.new")) {
        const MessengerMessage msg = parseMessage(params);
        if (msg.conversationId == m_selectedConversationId) {
            m_messages->appendOrUpdateMessage(msg);
            if (!msg.isMine) {
                markConversationRead(msg.conversationId);
                m_typingClearTimer->stop();
                setTypingText(QString());
            }
        }
        auto conv = m_conversations->findById(msg.conversationId);
        if (conv.id.isEmpty()) {
            conv.id = msg.conversationId;
            conv.title = params.value(QStringLiteral("conversation_title")).toString(msg.senderName);
        }
        conv.lastMessage = msg.text;
        conv.lastTs = msg.ts;
        conv.timestampStr = formatTimestamp(msg.ts);
        if (!msg.isMine && msg.conversationId != m_selectedConversationId) {
            conv.unreadCount += 1;
        }
        m_conversations->upsertConversation(conv);
        if (!msg.isMine) {
            emitIncomingNotification(conv, msg);
        }
    }
}

void SidecarMessengerAdapter::handleBridgeStopped(int exitCode, const QString& reason) {
    Q_UNUSED(exitCode);
    clearAuthChallenge();
    setTypingText(QString());
    setLoadingHistory(false);
    if (m_connectionState != QLatin1String("disconnected")) {
        setLastError(reason);
        setConnectionState(QStringLiteral("disconnected"), reason);
    }
}

MessengerConversation SidecarMessengerAdapter::parseConversation(const QJsonObject& obj) {
    MessengerConversation c;
    c.id = obj.value(QStringLiteral("id")).toString();
    c.title = obj.value(QStringLiteral("title")).toString();
    c.subtitle = obj.value(QStringLiteral("subtitle")).toString();
    c.lastMessage = obj.value(QStringLiteral("last_message")).toString();
    c.avatarUrl = obj.value(QStringLiteral("avatar_url")).toString();
    c.lastTs = static_cast<qint64>(obj.value(QStringLiteral("last_ts")).toDouble());
    c.timestampStr = formatTimestamp(c.lastTs);
    c.unreadCount = obj.value(QStringLiteral("unread_count")).toInt();
    c.isGroup = obj.value(QStringLiteral("is_group")).toBool();
    c.isPinned = obj.value(QStringLiteral("is_pinned")).toBool();
    c.isMuted = obj.value(QStringLiteral("is_muted")).toBool();
    c.isOnline = obj.value(QStringLiteral("is_online")).toBool();
    return c;
}

MessengerMessage SidecarMessengerAdapter::parseMessage(const QJsonObject& obj) {
    MessengerMessage m;
    m.id = obj.value(QStringLiteral("id")).toString();
    m.conversationId = obj.value(QStringLiteral("conversation_id")).toString();
    m.senderId = obj.value(QStringLiteral("sender_id")).toString();
    m.senderName = obj.value(QStringLiteral("sender_name")).toString();
    m.text = obj.value(QStringLiteral("text")).toString();
    const QString rawMedia = obj.value(QStringLiteral("media_url")).toString();
    if (!rawMedia.isEmpty() && !rawMedia.startsWith(QLatin1String("file://"))
        && !rawMedia.startsWith(QLatin1String("http://")) && !rawMedia.startsWith(QLatin1String("https://"))
        && QFileInfo::exists(rawMedia)) {
        m.mediaUrl = QUrl::fromLocalFile(rawMedia).toString();
    } else {
        m.mediaUrl = rawMedia;
    }
    m.fileName = obj.value(QStringLiteral("file_name")).toString();
    m.replyToId = obj.value(QStringLiteral("reply_to_id")).toString();
    m.replyToSender = obj.value(QStringLiteral("reply_to_sender")).toString();
    m.replyToText = obj.value(QStringLiteral("reply_to_text")).toString();
    m.messageType = obj.value(QStringLiteral("message_type")).toString(QStringLiteral("text"));
    m.status = obj.value(QStringLiteral("status")).toString(QStringLiteral("sent"));
    m.ts = static_cast<qint64>(obj.value(QStringLiteral("ts")).toDouble());
    m.timeStr = formatTimestamp(m.ts);
    m.isMine = obj.value(QStringLiteral("is_mine")).toBool();
    return m;
}

} // namespace Zalos::Core::Platforms
