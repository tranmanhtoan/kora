#include "messenger_adapter.h"

#include "core/network/qr_encoder.h"
#include "core/platform/app_settings.h"
#include "core/platform/qr_image_provider.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>

namespace Zalos::Core::Platforms {

namespace {

QString singleLinePreview(const QString& text) {
    return text.simplified();
}

} // namespace

// ─── MessengerConversationModel ───────────────────────────────────────────────

MessengerConversationModel::MessengerConversationModel(QObject* parent)
    : QAbstractListModel(parent) {}

int MessengerConversationModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return m_visibleIndices.size();
}

QVariant MessengerConversationModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_visibleIndices.size()) return {};
    const auto& item = m_allItems[m_visibleIndices[index.row()]];
    switch (role) {
    case IdRole: return item.id;
    case TitleRole: return singleLinePreview(item.title);
    case SubtitleRole: return singleLinePreview(item.subtitle);
    case LastMessageRole: return singleLinePreview(item.lastMessage);
    case TimestampRole: return item.timestampStr;
    case AvatarUrlRole: return item.avatarUrl;
    case LastTsRole: return item.lastTs;
    case UnreadCountRole: return item.unreadCount;
    case IsGroupRole: return item.isGroup;
    case IsPinnedRole: return item.isPinned;
    case IsMutedRole: return item.isMuted;
    case IsOnlineRole: return item.isOnline;
    default: return {};
    }
}

QHash<int, QByteArray> MessengerConversationModel::roleNames() const {
    return {
        {IdRole, "convId"},
        {TitleRole, "title"},
        {SubtitleRole, "subtitle"},
        {LastMessageRole, "lastMessage"},
        {TimestampRole, "timestampStr"},
        {AvatarUrlRole, "avatarUrl"},
        {LastTsRole, "lastTs"},
        {UnreadCountRole, "unreadCount"},
        {IsGroupRole, "isGroup"},
        {IsPinnedRole, "isPinned"},
        {IsMutedRole, "isMuted"},
        {IsOnlineRole, "isOnline"},
    };
}

void MessengerConversationModel::setSearchQuery(const QString& query) {
    const QString trimmed = query.trimmed();
    if (m_searchQuery == trimmed) return;
    m_searchQuery = trimmed;
    rebuildVisible();
    emit filterChanged();
}

int MessengerConversationModel::totalUnreadCount() const {
    int total = 0;
    for (const auto& item : m_allItems) {
        if (!item.isMuted && item.unreadCount > 0) total += item.unreadCount;
    }
    return total;
}

void MessengerConversationModel::setConversations(const QVector<MessengerConversation>& items) {
    beginResetModel();
    m_allItems = items;
    std::stable_sort(m_allItems.begin(), m_allItems.end(),
                     [](const MessengerConversation& a, const MessengerConversation& b) {
                         if (a.isPinned != b.isPinned) return a.isPinned;
                         return a.lastTs > b.lastTs;
                     });
    rebuildVisibleLocked();
    endResetModel();
    emit countChanged();
    emit unreadCountChanged();
}

void MessengerConversationModel::upsertConversation(const MessengerConversation& item) {
    beginResetModel();
    int existing = -1;
    for (int i = 0; i < m_allItems.size(); ++i) {
        if (m_allItems[i].id == item.id) {
            existing = i;
            break;
        }
    }
    if (existing >= 0) {
        m_allItems[existing] = item;
    } else {
        m_allItems.push_back(item);
    }
    std::stable_sort(m_allItems.begin(), m_allItems.end(),
                     [](const MessengerConversation& a, const MessengerConversation& b) {
                         if (a.isPinned != b.isPinned) return a.isPinned;
                         return a.lastTs > b.lastTs;
                     });
    rebuildVisibleLocked();
    endResetModel();
    emit countChanged();
    emit unreadCountChanged();
}

void MessengerConversationModel::updateAvatar(const QString& convId, const QString& avatarUrl) {
    for (int i = 0; i < m_allItems.size(); ++i) {
        if (m_allItems[i].id == convId) {
            if (m_allItems[i].avatarUrl == avatarUrl) return;
            m_allItems[i].avatarUrl = avatarUrl;
            for (int row = 0; row < m_visibleIndices.size(); ++row) {
                if (m_visibleIndices[row] == i) {
                    const QModelIndex idx = index(row);
                    emit dataChanged(idx, idx, {AvatarUrlRole});
                    break;
                }
            }
            return;
        }
    }
}

void MessengerConversationModel::clearUnread(const QString& convId) {
    int target = -1;
    for (int i = 0; i < m_allItems.size(); ++i) {
        if (m_allItems[i].id == convId && m_allItems[i].unreadCount > 0) {
            target = i;
            break;
        }
    }
    if (target < 0) return;
    beginResetModel();
    m_allItems[target].unreadCount = 0;
    rebuildVisibleLocked();
    endResetModel();
    emit countChanged();
    emit unreadCountChanged();
}

void MessengerConversationModel::clear() {
    if (m_allItems.isEmpty()) return;
    beginResetModel();
    m_allItems.clear();
    m_visibleIndices.clear();
    endResetModel();
    emit countChanged();
    emit unreadCountChanged();
}

MessengerConversation MessengerConversationModel::findById(const QString& convId) const {
    for (const auto& item : m_allItems) {
        if (item.id == convId) return item;
    }
    return {};
}

void MessengerConversationModel::rebuildVisibleLocked() {
    m_visibleIndices.clear();
    m_visibleIndices.reserve(m_allItems.size());
    for (int i = 0; i < m_allItems.size(); ++i) {
        const auto& item = m_allItems[i];
        if (!m_searchQuery.isEmpty()) {
            const bool matchTitle = item.title.contains(m_searchQuery, Qt::CaseInsensitive);
            const bool matchMsg = item.lastMessage.contains(m_searchQuery, Qt::CaseInsensitive);
            const bool matchSub = item.subtitle.contains(m_searchQuery, Qt::CaseInsensitive);
            if (!matchTitle && !matchMsg && !matchSub) continue;
        }
        m_visibleIndices.push_back(i);
    }
}

void MessengerConversationModel::rebuildVisible() {
    beginResetModel();
    rebuildVisibleLocked();
    endResetModel();
    emit countChanged();
}

// ─── MessengerMessageModel ────────────────────────────────────────────────────

MessengerMessageModel::MessengerMessageModel(QObject* parent)
    : QAbstractListModel(parent) {}

int MessengerMessageModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return m_items.size();
}

QVariant MessengerMessageModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) return {};
    const auto& item = m_items[index.row()];
    switch (role) {
    case IdRole: return item.id;
    case ConversationIdRole: return item.conversationId;
    case SenderIdRole: return item.senderId;
    case SenderNameRole: return item.senderName;
    case TextRole: return item.text;
    case TimeRole: return item.timeStr;
    case MediaUrlRole: return item.mediaUrl;
    case FileNameRole: return item.fileName;
    case ReplyToIdRole: return item.replyToId;
    case ReplyToSenderRole: return item.replyToSender;
    case ReplyToTextRole: return item.replyToText;
    case MessageTypeRole: return item.messageType;
    case StatusRole: return item.status;
    case TimestampRole: return item.ts;
    case IsMineRole: return item.isMine;
    default: return {};
    }
}

QHash<int, QByteArray> MessengerMessageModel::roleNames() const {
    return {
        {IdRole, "msgId"},
        {ConversationIdRole, "conversationId"},
        {SenderIdRole, "senderId"},
        {SenderNameRole, "senderName"},
        {TextRole, "text"},
        {TimeRole, "timeStr"},
        {MediaUrlRole, "mediaUrl"},
        {FileNameRole, "fileName"},
        {ReplyToIdRole, "replyToId"},
        {ReplyToSenderRole, "replyToSender"},
        {ReplyToTextRole, "replyToText"},
        {MessageTypeRole, "messageType"},
        {StatusRole, "status"},
        {TimestampRole, "ts"},
        {IsMineRole, "isMine"},
    };
}

void MessengerMessageModel::setMessages(const QVector<MessengerMessage>& items) {
    beginResetModel();
    m_items = items;
    std::stable_sort(m_items.begin(), m_items.end(),
                     [](const MessengerMessage& a, const MessengerMessage& b) {
                         return a.ts < b.ts;
                     });
    endResetModel();
    emit countChanged();
}

void MessengerMessageModel::prependMessages(const QVector<MessengerMessage>& items) {
    if (items.isEmpty()) return;
    QSet<QString> existingIds;
    existingIds.reserve(m_items.size());
    for (const auto& m : m_items) {
        if (!m.id.isEmpty()) existingIds.insert(m.id);
    }
    QVector<MessengerMessage> fresh;
    fresh.reserve(items.size());
    for (const auto& m : items) {
        if (m.id.isEmpty() || !existingIds.contains(m.id)) {
            fresh.push_back(m);
            if (!m.id.isEmpty()) existingIds.insert(m.id);
        }
    }
    if (fresh.isEmpty()) return;
    std::stable_sort(fresh.begin(), fresh.end(),
                     [](const MessengerMessage& a, const MessengerMessage& b) {
                         return a.ts < b.ts;
                     });
    beginInsertRows(QModelIndex(), 0, fresh.size() - 1);
    for (int i = fresh.size() - 1; i >= 0; --i) {
        m_items.prepend(fresh[i]);
    }
    endInsertRows();
    emit countChanged();
}

void MessengerMessageModel::appendOrUpdateMessage(const MessengerMessage& item) {
    for (int i = m_items.size() - 1; i >= 0; --i) {
        if (!item.id.isEmpty() && m_items[i].id == item.id) {
            m_items[i] = item;
            const QModelIndex idx = index(i);
            emit dataChanged(idx, idx);
            return;
        }
    }
    const int row = m_items.size();
    beginInsertRows(QModelIndex(), row, row);
    m_items.push_back(item);
    endInsertRows();
    emit countChanged();
}

void MessengerMessageModel::replaceMessage(const QString& oldId, const MessengerMessage& replacement) {
    for (int i = m_items.size() - 1; i >= 0; --i) {
        if (m_items[i].id == oldId) {
            m_items[i] = replacement;
            const QModelIndex idx = index(i);
            emit dataChanged(idx, idx);
            return;
        }
    }
    appendOrUpdateMessage(replacement);
}

void MessengerMessageModel::updateMediaUrl(const QString& msgId, const QString& mediaUrl) {
    for (int i = m_items.size() - 1; i >= 0; --i) {
        if (m_items[i].id == msgId) {
            if (m_items[i].mediaUrl == mediaUrl) return;
            m_items[i].mediaUrl = mediaUrl;
            const QModelIndex idx = index(i);
            emit dataChanged(idx, idx, {MediaUrlRole});
            return;
        }
    }
}

void MessengerMessageModel::updateStatus(const QString& msgId, const QString& status) {
    for (int i = m_items.size() - 1; i >= 0; --i) {
        if (m_items[i].id == msgId) {
            if (m_items[i].status == status) return;
            m_items[i].status = status;
            const QModelIndex idx = index(i);
            emit dataChanged(idx, idx, {StatusRole});
            return;
        }
    }
}

void MessengerMessageModel::updateSenderName(const QString& senderId, const QString& senderName) {
    if (senderId.isEmpty() || senderName.isEmpty()) return;
    for (int i = 0; i < m_items.size(); ++i) {
        if (!m_items[i].isMine && m_items[i].senderId == senderId && m_items[i].senderName != senderName) {
            m_items[i].senderName = senderName;
            const QModelIndex idx = index(i);
            emit dataChanged(idx, idx, {SenderNameRole});
        }
    }
}

QString MessengerMessageModel::oldestMessageId() const {
    return m_items.isEmpty() ? QString() : m_items.first().id;
}

QString MessengerMessageModel::latestMessageId() const {
    return m_items.isEmpty() ? QString() : m_items.last().id;
}

MessengerMessage MessengerMessageModel::findById(const QString& msgId) const {
    for (int i = m_items.size() - 1; i >= 0; --i) {
        if (m_items[i].id == msgId) return m_items[i];
    }
    return {};
}

void MessengerMessageModel::clear() {
    if (m_items.isEmpty()) return;
    beginResetModel();
    m_items.clear();
    endResetModel();
    emit countChanged();
}

// ─── IMessengerAdapter ────────────────────────────────────────────────────────

IMessengerAdapter::IMessengerAdapter(const QString& platformId,
                                     const QString& displayName,
                                     const QString& iconName,
                                     const QString& accentColor,
                                     QObject* parent)
    : QObject(parent)
    , m_platformId(platformId)
    , m_displayName(displayName)
    , m_iconName(iconName)
    , m_accentColor(accentColor)
    , m_conversations(new MessengerConversationModel(this))
    , m_messages(new MessengerMessageModel(this)) {
    m_enabled = Platform::AppSettings::readBool(settingsKey(QStringLiteral("enabled")), false);
    m_enginePath = Platform::AppSettings::readString(settingsKey(QStringLiteral("engine_path")));
    connect(m_conversations, &MessengerConversationModel::unreadCountChanged,
            this, &IMessengerAdapter::unreadCountChanged);
}

IMessengerAdapter::~IMessengerAdapter() = default;

QString IMessengerAdapter::settingsKey(const QString& suffix) const {
    return QStringLiteral("platforms/%1/%2").arg(m_platformId, suffix);
}

QString IMessengerAdapter::dataDirectory() const {
    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString dir = QDir(base).filePath(QStringLiteral("platforms/%1").arg(m_platformId));
    QDir().mkpath(dir);
    return dir;
}

void IMessengerAdapter::setEnginePath(const QString& path) {
    const QString trimmed = path.trimmed();
    if (m_enginePath == trimmed) return;
    m_enginePath = trimmed;
    Platform::AppSettings::writeString(settingsKey(QStringLiteral("engine_path")), m_enginePath);
    probeEngine();
}

void IMessengerAdapter::probeEngine() {
    emit engineStatusChanged();
}

void IMessengerAdapter::setEnabled(bool on) {
    if (m_enabled == on) return;
    m_enabled = on;
    Platform::AppSettings::writeBool(settingsKey(QStringLiteral("enabled")), m_enabled);
    emit enabledChanged();
    if (!m_enabled && m_connectionState != QLatin1String("disconnected")) {
        disconnectAdapter();
    }
}

void IMessengerAdapter::logoutAdapter() {
    disconnectAdapter();
    m_conversations->clear();
    m_messages->clear();
    m_selectedConversationId.clear();
    m_selectedConversationTitle.clear();
    m_selectedConversationSubtitle.clear();
    setTypingText(QString());
    setAccountProfile(QString(), QString());
    clearAuthChallenge();
    emit selectionChanged();
}

void IMessengerAdapter::requestQrAuth() {
    setLastError(QStringLiteral("%1 QR authentication is not active yet.").arg(m_displayName));
}

void IMessengerAdapter::refreshConversations() {}

void IMessengerAdapter::selectConversation(const QString& conversationId) {
    if (m_selectedConversationId == conversationId) return;
    m_selectedConversationId = conversationId;
    const auto conv = m_conversations->findById(conversationId);
    m_selectedConversationTitle = conv.title;
    m_selectedConversationSubtitle = conv.subtitle;
    setTypingText(QString());
    m_conversations->clearUnread(conversationId);
    emit selectionChanged();
}

void IMessengerAdapter::loadOlderMessages() {}

void IMessengerAdapter::markConversationRead(const QString& conversationId) {
    m_conversations->clearUnread(conversationId);
}

void IMessengerAdapter::openLocalMedia(const QString& mediaUrl) const {
    if (mediaUrl.isEmpty()) return;
    const QUrl url = mediaUrl.startsWith(QLatin1String("file://"))
        ? QUrl(mediaUrl)
        : QUrl::fromLocalFile(mediaUrl);
    if (url.isLocalFile() && QFileInfo::exists(url.toLocalFile())) {
        QDesktopServices::openUrl(url);
    }
}

void IMessengerAdapter::setConnectionState(const QString& state, const QString& statusMsg) {
    const bool errorCleared = (state == QLatin1String("connected") && !m_lastError.isEmpty());
    const bool changed = (m_connectionState != state)
                         || (!statusMsg.isNull() && m_statusMessage != statusMsg)
                         || errorCleared;
    m_connectionState = state;
    if (!statusMsg.isNull()) m_statusMessage = statusMsg;
    if (errorCleared) {
        m_lastError.clear();
    }
    if (changed) emit stateChanged();
}

void IMessengerAdapter::setLastError(const QString& error) {
    if (m_lastError == error) return;
    m_lastError = error;
    emit stateChanged();
}

void IMessengerAdapter::setAuthChallenge(const QString& stage, const QString& prompt, const QString& qrPayload) {
    m_authStage = stage;
    m_authPrompt = prompt;
    m_qrImageUrl = qrPayload.isEmpty() ? QString() : renderQrDataUrl(qrPayload);
    setConnectionState(QStringLiteral("waiting_auth"), prompt);
    emit authChanged();
}

void IMessengerAdapter::clearAuthChallenge() {
    if (m_authStage == QLatin1String("none") && m_authPrompt.isEmpty() && m_qrImageUrl.isEmpty()) return;
    m_authStage = QStringLiteral("none");
    m_authPrompt.clear();
    m_qrImageUrl.clear();
    emit authChanged();
}

void IMessengerAdapter::setAccountProfile(const QString& name, const QString& handle) {
    if (m_accountName == name && m_accountHandle == handle) return;
    m_accountName = name;
    m_accountHandle = handle;
    emit stateChanged();
}

void IMessengerAdapter::setTypingText(const QString& text) {
    if (m_typingText == text) return;
    m_typingText = text;
    emit typingChanged();
}

void IMessengerAdapter::setLoadingHistory(bool loading) {
    if (m_loadingHistory == loading) return;
    m_loadingHistory = loading;
    emit historyStateChanged();
}

void IMessengerAdapter::emitIncomingNotification(const MessengerConversation& conv, const MessengerMessage& msg) {
    if (msg.isMine || !m_enabled || conv.isMuted) return;
    emit incomingMessage(m_platformId, conv.id,
                         conv.title.isEmpty() ? msg.senderName : conv.title,
                         msg.senderName,
                         msg.text);
}

QString IMessengerAdapter::formatTimestamp(qint64 unixMs) {
    if (unixMs <= 0) return QString();
    const QDateTime dt = QDateTime::fromMSecsSinceEpoch(unixMs);
    const QDate today = QDate::currentDate();
    if (dt.date() == today) return dt.toString(QStringLiteral("HH:mm"));
    if (dt.date().year() == today.year()) return dt.toString(QStringLiteral("dd/MM"));
    return dt.toString(QStringLiteral("dd/MM/yy"));
}

QString IMessengerAdapter::renderQrDataUrl(const QString& rawPayload) {
    if (rawPayload.isEmpty()) return QString();
    const auto matrix = Network::QrEncoder::encodeBytes(rawPayload.toUtf8());
    if (!matrix || matrix->size <= 0) return QString();
    QList<bool> modules;
    modules.reserve(static_cast<qsizetype>(matrix->modules.size()));
    for (uint8_t bit : matrix->modules) {
        modules.push_back(bit != 0);
    }
    return Platform::QrImageProvider::publish(matrix->size, modules, Platform::QrImageProvider::Style::Plain);
}

QString IMessengerAdapter::normalizeLocalPath(const QString& pathOrUrl) {
    const QString trimmed = pathOrUrl.trimmed();
    if (trimmed.isEmpty()) return QString();
    if (trimmed.startsWith(QLatin1String("file://"))) {
        return QUrl(trimmed).toLocalFile();
    }
    return trimmed;
}

} // namespace Zalos::Core::Platforms
