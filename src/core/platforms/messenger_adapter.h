#pragma once

#include <QtQml/qqmlregistration.h>

#include <QAbstractListModel>
#include <QDateTime>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

namespace Zalos::Core::Platforms {

struct MessengerConversation {
    QString id;
    QString title;
    QString subtitle;
    QString lastMessage;
    QString timestampStr;
    QString avatarUrl;
    qint64 lastTs{0};
    int unreadCount{0};
    bool isGroup{false};
    bool isPinned{false};
    bool isMuted{false};
    bool isOnline{false};
};

struct MessengerMessage {
    QString id;
    QString conversationId;
    QString senderId;
    QString senderName;
    QString text;
    QString timeStr;
    QString mediaUrl;
    QString fileName;
    QString replyToId;
    QString replyToSender;
    QString replyToText;
    QString messageType{QStringLiteral("text")};
    QString status{QStringLiteral("sent")};
    qint64 ts{0};
    bool isMine{false};
};

class MessengerConversationModel : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY filterChanged FINAL)
    Q_PROPERTY(int totalUnreadCount READ totalUnreadCount NOTIFY unreadCountChanged FINAL)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged FINAL)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        TitleRole,
        SubtitleRole,
        LastMessageRole,
        TimestampRole,
        AvatarUrlRole,
        LastTsRole,
        UnreadCountRole,
        IsGroupRole,
        IsPinnedRole,
        IsMutedRole,
        IsOnlineRole
    };

    explicit MessengerConversationModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString searchQuery() const { return m_searchQuery; }
    Q_INVOKABLE void setSearchQuery(const QString& query);

    int totalUnreadCount() const;

    void setConversations(const QVector<MessengerConversation>& items);
    void upsertConversation(const MessengerConversation& item);
    void updateAvatar(const QString& convId, const QString& avatarUrl);
    void clearUnread(const QString& convId);
    void clear();
    MessengerConversation findById(const QString& convId) const;
    const QVector<MessengerConversation>& allItems() const { return m_allItems; }

signals:
    void filterChanged();
    void unreadCountChanged();
    void countChanged();

private:
    void rebuildVisible();
    void rebuildVisibleLocked();

    QVector<MessengerConversation> m_allItems;
    QVector<int> m_visibleIndices;
    QString m_searchQuery;
};

class MessengerMessageModel : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(int count READ rowCount NOTIFY countChanged FINAL)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        ConversationIdRole,
        SenderIdRole,
        SenderNameRole,
        TextRole,
        TimeRole,
        MediaUrlRole,
        FileNameRole,
        ReplyToIdRole,
        ReplyToSenderRole,
        ReplyToTextRole,
        MessageTypeRole,
        StatusRole,
        TimestampRole,
        IsMineRole
    };

    explicit MessengerMessageModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setMessages(const QVector<MessengerMessage>& items);
    void prependMessages(const QVector<MessengerMessage>& items);
    void appendOrUpdateMessage(const MessengerMessage& item);
    void replaceMessage(const QString& oldId, const MessengerMessage& replacement);
    void updateMediaUrl(const QString& msgId, const QString& mediaUrl);
    void updateStatus(const QString& msgId, const QString& status);
    void updateSenderName(const QString& senderId, const QString& senderName);
    QString oldestMessageId() const;
    QString latestMessageId() const;
    MessengerMessage findById(const QString& msgId) const;
    void clear();

signals:
    void countChanged();

private:
    QVector<MessengerMessage> m_items;
};

class IMessengerAdapter : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(QString platformId READ platformId CONSTANT FINAL)
    Q_PROPERTY(QString displayName READ displayName CONSTANT FINAL)
    Q_PROPERTY(QString iconName READ iconName CONSTANT FINAL)
    Q_PROPERTY(QString accentColor READ accentColor CONSTANT FINAL)
    Q_PROPERTY(QString engineSummary READ engineSummary NOTIFY engineStatusChanged FINAL)
    Q_PROPERTY(bool engineAvailable READ engineAvailable NOTIFY engineStatusChanged FINAL)
    Q_PROPERTY(QString enginePath READ enginePath WRITE setEnginePath NOTIFY engineStatusChanged FINAL)

    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged FINAL)
    Q_PROPERTY(QString connectionState READ connectionState NOTIFY stateChanged FINAL)
    Q_PROPERTY(bool connected READ isConnected NOTIFY stateChanged FINAL)
    Q_PROPERTY(bool connecting READ isConnecting NOTIFY stateChanged FINAL)
    Q_PROPERTY(QString authStage READ authStage NOTIFY authChanged FINAL)
    Q_PROPERTY(QString authPrompt READ authPrompt NOTIFY authChanged FINAL)
    Q_PROPERTY(QString qrImageUrl READ qrImageUrl NOTIFY authChanged FINAL)
    Q_PROPERTY(QString accountName READ accountName NOTIFY stateChanged FINAL)
    Q_PROPERTY(QString accountHandle READ accountHandle NOTIFY stateChanged FINAL)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY stateChanged FINAL)
    Q_PROPERTY(QString lastError READ lastError NOTIFY stateChanged FINAL)
    Q_PROPERTY(int unreadCount READ unreadCount NOTIFY unreadCountChanged FINAL)

    Q_PROPERTY(QString selectedConversationId READ selectedConversationId NOTIFY selectionChanged FINAL)
    Q_PROPERTY(QString selectedConversationTitle READ selectedConversationTitle NOTIFY selectionChanged FINAL)
    Q_PROPERTY(QString selectedConversationSubtitle READ selectedConversationSubtitle NOTIFY selectionChanged FINAL)
    Q_PROPERTY(QString typingText READ typingText NOTIFY typingChanged FINAL)
    Q_PROPERTY(bool loadingHistory READ loadingHistory NOTIFY historyStateChanged FINAL)
    Q_PROPERTY(MessengerConversationModel* conversations READ conversations CONSTANT FINAL)
    Q_PROPERTY(MessengerMessageModel* messages READ messages CONSTANT FINAL)

public:
    explicit IMessengerAdapter(const QString& platformId,
                               const QString& displayName,
                               const QString& iconName,
                               const QString& accentColor,
                               QObject* parent = nullptr);
    ~IMessengerAdapter() override;

    QString platformId() const { return m_platformId; }
    QString displayName() const { return m_displayName; }
    QString iconName() const { return m_iconName; }
    QString accentColor() const { return m_accentColor; }

    virtual QString engineSummary() const = 0;
    virtual bool engineAvailable() const = 0;
    QString enginePath() const { return m_enginePath; }
    Q_INVOKABLE virtual void setEnginePath(const QString& path);
    Q_INVOKABLE virtual void probeEngine();

    bool enabled() const { return m_enabled; }
    Q_INVOKABLE void setEnabled(bool on);

    QString connectionState() const { return m_connectionState; }
    bool isConnected() const { return m_connectionState == QLatin1String("connected"); }
    bool isConnecting() const { return m_connectionState == QLatin1String("connecting"); }
    QString authStage() const { return m_authStage; }
    QString authPrompt() const { return m_authPrompt; }
    QString qrImageUrl() const { return m_qrImageUrl; }
    QString accountName() const { return m_accountName; }
    QString accountHandle() const { return m_accountHandle; }
    QString statusMessage() const { return m_statusMessage; }
    QString lastError() const { return m_lastError; }
    virtual int unreadCount() const { return m_conversations->totalUnreadCount(); }

    QString selectedConversationId() const { return m_selectedConversationId; }
    QString selectedConversationTitle() const { return m_selectedConversationTitle; }
    QString selectedConversationSubtitle() const { return m_selectedConversationSubtitle; }
    QString typingText() const { return m_typingText; }
    bool loadingHistory() const { return m_loadingHistory; }
    MessengerConversationModel* conversations() const { return m_conversations; }
    MessengerMessageModel* messages() const { return m_messages; }

    Q_INVOKABLE virtual void connectAdapter() = 0;
    Q_INVOKABLE virtual void disconnectAdapter() = 0;
    Q_INVOKABLE virtual void logoutAdapter();
    Q_INVOKABLE virtual void submitAuthInput(const QString& value) = 0;
    Q_INVOKABLE virtual void requestQrAuth();
    Q_INVOKABLE virtual void refreshConversations();
    Q_INVOKABLE virtual void selectConversation(const QString& conversationId);
    Q_INVOKABLE virtual void loadOlderMessages();
    Q_INVOKABLE virtual void markConversationRead(const QString& conversationId);
    Q_INVOKABLE virtual bool sendMessage(const QString& conversationId,
                                         const QString& text,
                                         const QString& replyToMessageId = QString()) = 0;
    Q_INVOKABLE virtual bool sendAttachment(const QString& conversationId,
                                            const QString& filePath,
                                            const QString& caption = QString()) = 0;
    Q_INVOKABLE void openLocalMedia(const QString& mediaUrl) const;

    static QString formatTimestamp(qint64 unixMs);
    static QString renderQrDataUrl(const QString& rawPayload);
    static QString normalizeLocalPath(const QString& pathOrUrl);

signals:
    void enabledChanged();
    void engineStatusChanged();
    void stateChanged();
    void authChanged();
    void unreadCountChanged();
    void selectionChanged();
    void typingChanged();
    void historyStateChanged();
    void incomingMessage(const QString& platformId,
                         const QString& conversationId,
                         const QString& conversationTitle,
                         const QString& senderName,
                         const QString& previewText);

protected:
    void setConnectionState(const QString& state, const QString& statusMsg = QString());
    void setLastError(const QString& error);
    void setAuthChallenge(const QString& stage, const QString& prompt, const QString& qrPayload = QString());
    void clearAuthChallenge();
    void setAccountProfile(const QString& name, const QString& handle = QString());
    void setTypingText(const QString& text);
    void setLoadingHistory(bool loading);
    void emitIncomingNotification(const MessengerConversation& conv, const MessengerMessage& msg);

    QString settingsKey(const QString& suffix) const;
    QString dataDirectory() const;

    QString m_platformId;
    QString m_displayName;
    QString m_iconName;
    QString m_accentColor;
    QString m_enginePath;
    bool m_enabled{false};

    QString m_connectionState{QStringLiteral("disconnected")};
    QString m_authStage{QStringLiteral("none")};
    QString m_authPrompt;
    QString m_qrImageUrl;
    QString m_accountName;
    QString m_accountHandle;
    QString m_statusMessage;
    QString m_lastError;

    QString m_selectedConversationId;
    QString m_selectedConversationTitle;
    QString m_selectedConversationSubtitle;
    QString m_typingText;
    bool m_loadingHistory{false};

    MessengerConversationModel* m_conversations{nullptr};
    MessengerMessageModel* m_messages{nullptr};
};

} // namespace Zalos::Core::Platforms
