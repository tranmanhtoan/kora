#pragma once

#include "messenger_adapter.h"

#include <QHash>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QTimer>

namespace Zalos::Core::Platforms {

// Native Microsoft Teams adapter supporting both:
// 1. Web Mode (default): embedded OS WebView (WKWebView on macOS) loading Teams Web v2
//    with zero Azure Portal / App Registration requirements, synced unread badge & notifications.
// 2. Graph API Mode: Microsoft Graph API v1.0 + OAuth 2.0 Device Code Flow.
class TeamsAdapter : public IMessengerAdapter {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY modeChanged FINAL)
    Q_PROPERTY(bool webMode READ isWebMode NOTIFY modeChanged FINAL)
    Q_PROPERTY(QString webUrl READ webUrl WRITE setWebUrl NOTIFY configChanged FINAL)
    Q_PROPERTY(bool webActive READ webActive WRITE setWebActive NOTIFY webActiveChanged FINAL)
    Q_PROPERTY(QString clientId READ clientId WRITE setClientId NOTIFY configChanged FINAL)
    Q_PROPERTY(QString tenantId READ tenantId WRITE setTenantId NOTIFY configChanged FINAL)
    Q_PROPERTY(QString verificationUri READ verificationUri NOTIFY deviceAuthChanged FINAL)
    Q_PROPERTY(QString userCode READ userCode NOTIFY deviceAuthChanged FINAL)
    Q_PROPERTY(bool configured READ isConfigured NOTIFY configChanged FINAL)

public:
    explicit TeamsAdapter(QObject* parent = nullptr);
    ~TeamsAdapter() override;

    QString engineSummary() const override;
    bool engineAvailable() const override { return true; }
    int unreadCount() const override;

    QString mode() const { return m_mode; }
    bool isWebMode() const { return m_mode == QLatin1String("web"); }
    Q_INVOKABLE void setMode(const QString& mode);

    QString webUrl() const { return m_webUrl; }
    Q_INVOKABLE void setWebUrl(const QString& url);

    bool webActive() const { return m_webActive; }
    Q_INVOKABLE void setWebActive(bool active);

    Q_INVOKABLE void reportWebState(bool loading, const QString& pageTitle, const QString& currentUrl);
    Q_INVOKABLE void reportWebLoadFailed(const QString& errorMessage);
    Q_INVOKABLE void reportWebNotification(const QString& title, const QString& body);

    QString clientId() const { return m_clientId; }
    Q_INVOKABLE void setClientId(const QString& id);

    QString tenantId() const { return m_tenantId; }
    Q_INVOKABLE void setTenantId(const QString& tenant);

    QString verificationUri() const { return m_verificationUri; }
    QString userCode() const { return m_userCode; }
    bool isConfigured() const { return isWebMode() || !m_clientId.isEmpty(); }

    Q_INVOKABLE void openVerificationPage() const;
    Q_INVOKABLE void copyUserCode() const;

    Q_INVOKABLE void connectAdapter() override;
    Q_INVOKABLE void disconnectAdapter() override;
    Q_INVOKABLE void logoutAdapter() override;
    Q_INVOKABLE void submitAuthInput(const QString& value) override;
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
    void modeChanged();
    void configChanged();
    void deviceAuthChanged();
    void webActiveChanged();
    void webSessionClearRequested();

private:
    void loadConfig();
    void loadRefreshToken();
    void saveRefreshToken(const QString& token);
    void clearRefreshToken();

    void startDeviceCodeFlow();
    void pollDeviceCodeToken();
    void refreshAccessToken(const QString& refreshToken, bool fallbackToDeviceCode);
    void applyTokenResponse(const QJsonObject& obj);

    void fetchMyProfile();
    void fetchChats(bool silent = false);
    void fetchMessagesForChat(const QString& chatId, const QString& nextLinkUrl, bool appendOlder, bool silent = false);
    void performBackgroundSync();

    QNetworkRequest makeGraphRequest(const QUrl& url, const QByteArray& contentType = QByteArray()) const;
    static QString stripHtml(const QString& html);
    static qint64 parseIsoTimestamp(const QString& iso);
    MessengerMessage parseGraphMessage(const QJsonObject& obj, const QString& fallbackConvId) const;
    MessengerConversation parseGraphChat(const QJsonObject& obj) const;

    QString m_mode{QStringLiteral("web")};
    QString m_webUrl{QStringLiteral("https://teams.microsoft.com/v2/")};
    bool m_webActive{false};
    int m_webUnreadCount{0};

    QString m_clientId;
    QString m_tenantId{QStringLiteral("common")};
    QString m_accessToken;
    QString m_refreshToken;
    qint64 m_tokenExpiresAtMs{0};

    QString m_myUserId;
    QString m_myEmail;

    QString m_deviceCode;
    QString m_userCode;
    QString m_verificationUri;
    qint64 m_deviceCodeExpiresAtMs{0};
    int m_devicePollIntervalSec{5};
    quint64 m_authGen{0};

    QNetworkAccessManager* m_nam{nullptr};
    QTimer* m_devicePollTimer{nullptr};
    QTimer* m_syncTimer{nullptr};

    QHash<QString, QString> m_nextLinkByChat;
    QHash<QString, QString> m_lastSeenMsgIdByChat;
    bool m_chatsFetchInFlight{false};
};

} // namespace Zalos::Core::Platforms
