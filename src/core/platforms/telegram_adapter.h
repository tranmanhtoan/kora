#pragma once

#include "messenger_adapter.h"

#include <QHash>
#include <QJsonObject>
#include <QLibrary>
#include <QThread>
#include <QTimer>

#include <atomic>

namespace Zalos::Core::Platforms {

class TelegramAdapter : public IMessengerAdapter {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(QString apiId READ apiId WRITE setApiId NOTIFY credentialsChanged FINAL)
    Q_PROPERTY(bool hasApiHash READ hasApiHash NOTIFY credentialsChanged FINAL)
    Q_PROPERTY(QString maskedApiHash READ maskedApiHash NOTIFY credentialsChanged FINAL)
    Q_PROPERTY(bool credentialsConfigured READ credentialsConfigured NOTIFY credentialsChanged FINAL)
    Q_PROPERTY(QString resolvedLibraryPath READ resolvedLibraryPath NOTIFY engineStatusChanged FINAL)
    Q_PROPERTY(int qrSecondsRemaining READ qrSecondsRemaining NOTIFY qrValidityChanged FINAL)

public:
    explicit TelegramAdapter(QObject* parent = nullptr);
    ~TelegramAdapter() override;

    QString engineSummary() const override;
    bool engineAvailable() const override { return !m_resolvedLibPath.isEmpty(); }
    QString resolvedLibraryPath() const { return m_resolvedLibPath; }
    Q_INVOKABLE void probeEngine() override;

    QString apiId() const { return m_apiId; }
    Q_INVOKABLE void setApiId(const QString& id);

    bool hasApiHash() const { return !m_apiHash.isEmpty(); }
    QString maskedApiHash() const;
    bool credentialsConfigured() const { return !m_apiId.isEmpty() && !m_apiHash.isEmpty(); }
    Q_INVOKABLE void setApiHash(const QString& hash);
    Q_INVOKABLE void clearCredentials();

    Q_INVOKABLE void connectAdapter() override;
    Q_INVOKABLE void disconnectAdapter() override;
    Q_INVOKABLE void logoutAdapter() override;
    Q_INVOKABLE void submitAuthInput(const QString& value) override;
    Q_INVOKABLE void requestQrAuth() override;
    Q_INVOKABLE void refreshQrAuth();
    Q_INVOKABLE void usePhoneAuth();
    int qrSecondsRemaining() const { return m_qrSecondsRemaining; }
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

signals:
    void credentialsChanged();
    void qrValidityChanged();

private:
    using TdCreateFn = void* (*)();
    using TdSendFn = void (*)(void*, const char*);
    using TdReceiveFn = const char* (*)(void*, double);
    using TdDestroyFn = void (*)(void*);

    static QString findTdjsonLibrary(const QString& userOverride);
    void loadCredentials();
    void startReceiveLoop();
    void stopClient();
    void resetUnauthorizedSession(bool autoRequestQr);
    void stopQrValidity();
    void sendTdRequest(const QJsonObject& request);
    void handleTdUpdate(const QJsonObject& obj);
    void handleAuthorizationState(const QJsonObject& authState);
    void upsertTdChat(const QJsonObject& chatObj);
    MessengerMessage parseTdMessage(const QJsonObject& msgObj, const QString& fallbackConvId);
    void requestFileDownload(int fileId, int priority);
    QString extractMessageText(const QJsonObject& contentObj) const;
    QString resolveSenderName(const QJsonObject& senderIdObj, bool isOutgoing);

    QString m_apiId;
    QString m_apiHash;
    QString m_resolvedLibPath;

    QLibrary m_tdLib;
    TdCreateFn m_tdCreate{nullptr};
    TdSendFn m_tdSend{nullptr};
    TdReceiveFn m_tdReceive{nullptr};
    TdDestroyFn m_tdDestroy{nullptr};
    void* m_tdClient{nullptr};

    QThread* m_pollThread{nullptr};
    std::atomic<bool> m_pollStop{false};

    qint64 m_myUserId{0};
    QHash<qint64, QString> m_userNames;
    QSet<qint64> m_requestedUserIds;
    QHash<QString, MessengerConversation> m_chatCache;
    QHash<int, QString> m_fileToMessageId;
    QHash<int, QString> m_fileToChatAvatarId;
    QTimer* m_typingClearTimer{nullptr};
    QTimer* m_qrValidityTimer{nullptr};
    int m_qrSecondsRemaining{0};
    bool m_pendingQrRequest{false};
};

} // namespace Zalos::Core::Platforms
