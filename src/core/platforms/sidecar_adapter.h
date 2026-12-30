#pragma once

#include "messenger_adapter.h"
#include "sidecar_protocol.h"

#include <QJsonObject>
#include <QTimer>

namespace Zalos::Core::Platforms {

// Generic adapter driven by a local Noza JSON-RPC 2.0 sidecar binary.
// Used for WhatsApp (noza-whatsapp-bridge / whatsmeow) and LINE (noza-line-bridge).
class SidecarMessengerAdapter : public IMessengerAdapter {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(QString binaryName READ binaryName CONSTANT FINAL)
    Q_PROPERTY(QString resolvedBinaryPath READ resolvedBinaryPath NOTIFY engineStatusChanged FINAL)
    Q_PROPERTY(QString engineLabel READ engineLabel CONSTANT FINAL)
    Q_PROPERTY(QString installHint READ installHint CONSTANT FINAL)

public:
    explicit SidecarMessengerAdapter(const QString& platformId,
                                     const QString& displayName,
                                     const QString& iconName,
                                     const QString& accentColor,
                                     const QString& binaryName,
                                     const QString& engineLabel,
                                     const QString& installHint,
                                     QObject* parent = nullptr);
    ~SidecarMessengerAdapter() override;

    QString binaryName() const { return m_binaryName; }
    QString resolvedBinaryPath() const { return m_resolvedBinaryPath; }
    QString engineLabel() const { return m_engineLabel; }
    QString installHint() const { return m_installHint; }

    QString engineSummary() const override;
    bool engineAvailable() const override { return !m_resolvedBinaryPath.isEmpty(); }
    Q_INVOKABLE void probeEngine() override;

    Q_INVOKABLE void connectAdapter() override;
    Q_INVOKABLE void disconnectAdapter() override;
    Q_INVOKABLE void logoutAdapter() override;
    Q_INVOKABLE void submitAuthInput(const QString& value) override;
    Q_INVOKABLE void requestQrAuth() override;
    Q_INVOKABLE void refreshConversations() override;
    Q_INVOKABLE void selectConversation(const QString& conversationId) override;
    Q_INVOKABLE void loadOlderMessages() override;
    Q_INVOKABLE void markConversationRead(const QString& conversationId) override;
    Q_INVOKABLE bool sendMessage(const QString& conversationId,
                                 const QString& text,
                                 const QString& replyToMessageId = QString()) override;
    Q_INVOKABLE bool sendAttachment(const QString& conversationId,
                                    const QString& filePath,
                                    const QString& caption = QString()) override;

private:
    void handleBridgeEvent(const QString& eventName, const QJsonObject& params);
    void handleBridgeStopped(int exitCode, const QString& reason);
    static MessengerConversation parseConversation(const QJsonObject& obj);
    static MessengerMessage parseMessage(const QJsonObject& obj);

    QString m_binaryName;
    QString m_engineLabel;
    QString m_installHint;
    QString m_resolvedBinaryPath;
    SidecarBridge* m_bridge{nullptr};
    QTimer* m_typingClearTimer{nullptr};
};

} // namespace Zalos::Core::Platforms
