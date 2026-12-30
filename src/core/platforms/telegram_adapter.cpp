#include "telegram_adapter.h"

#include "core/network/secret_store.h"
#include "core/platform/app_settings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QMetaObject>
#include <QStandardPaths>
#include <QSysInfo>
#include <QUrl>

namespace Zalos::Core::Platforms {

namespace {

constexpr auto kSecretNameApiHash = "noza_telegram_api_hash";
constexpr auto kSecretLabelApiHash = "Noza Telegram API Hash";

QString jsonIdToString(const QJsonValue& val) {
    if (val.isString()) return val.toString();
    if (val.isDouble()) return QString::number(static_cast<qint64>(val.toDouble()));
    return QString();
}

qint64 jsonToInt64(const QJsonValue& val) {
    if (val.isString()) return val.toString().toLongLong();
    if (val.isDouble()) return static_cast<qint64>(val.toDouble());
    return 0;
}

QString localFileUrlIfReady(const QJsonObject& fileObj, int* outFileId = nullptr) {
    if (outFileId) *outFileId = fileObj.value(QStringLiteral("id")).toInt(0);
    const QJsonObject local = fileObj.value(QStringLiteral("local")).toObject();
    const bool done = local.value(QStringLiteral("is_downloading_completed")).toBool();
    const QString path = local.value(QStringLiteral("path")).toString();
    if (done && !path.isEmpty() && QFileInfo::exists(path)) {
        return QUrl::fromLocalFile(path).toString();
    }
    return QString();
}

} // namespace

TelegramAdapter::TelegramAdapter(QObject* parent)
    : IMessengerAdapter(QStringLiteral("telegram"),
                        QStringLiteral("Telegram"),
                        QStringLiteral("telegram"),
                        QStringLiteral("#2AABEE"),
                        parent)
    , m_typingClearTimer(new QTimer(this))
    , m_qrValidityTimer(new QTimer(this)) {
    m_typingClearTimer->setSingleShot(true);
    m_typingClearTimer->setInterval(5000);
    connect(m_typingClearTimer, &QTimer::timeout, this, [this]() {
        setTypingText(QString());
    });
    m_qrValidityTimer->setInterval(1000);
    connect(m_qrValidityTimer, &QTimer::timeout, this, [this]() {
        if (m_qrSecondsRemaining > 0) --m_qrSecondsRemaining;
        emit qrValidityChanged();
        if (m_qrSecondsRemaining <= 0) refreshQrAuth();
    });
    loadCredentials();
    probeEngine();
}

TelegramAdapter::~TelegramAdapter() {
    stopClient();
}

QString TelegramAdapter::engineSummary() const {
    if (m_resolvedLibPath.isEmpty()) {
        return QStringLiteral("TDLib (libtdjson) chưa được cài đặt");
    }
    return QStringLiteral("TDLib Native (%1)").arg(QFileInfo(m_resolvedLibPath).fileName());
}

void TelegramAdapter::probeEngine() {
    const QString found = findTdjsonLibrary(m_enginePath);
    if (found != m_resolvedLibPath) {
        m_resolvedLibPath = found;
    }
    emit engineStatusChanged();
}

QString TelegramAdapter::findTdjsonLibrary(const QString& userOverride) {
    if (!userOverride.isEmpty()) {
        const QFileInfo fi(userOverride);
        if (fi.exists() && fi.isFile()) return fi.absoluteFilePath();
    }

#ifdef Q_OS_MACOS
    const QStringList libNames = {QStringLiteral("libtdjson.dylib")};
    const QStringList searchDirs = {
        QCoreApplication::applicationDirPath(),
        QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("../Frameworks")),
        QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("../Helpers")),
        QStringLiteral("/opt/homebrew/lib"),
        QStringLiteral("/usr/local/lib"),
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("engines")),
    };
#elif defined(Q_OS_WIN)
    const QStringList libNames = {QStringLiteral("tdjson.dll"), QStringLiteral("libtdjson.dll")};
    const QStringList searchDirs = {
        QCoreApplication::applicationDirPath(),
        QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("engines")),
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("engines")),
    };
#else
    const QStringList libNames = {QStringLiteral("libtdjson.so"), QStringLiteral("libtdjson.so.1.8.0")};
    const QStringList searchDirs = {
        QCoreApplication::applicationDirPath(),
        QStringLiteral("/usr/lib"),
        QStringLiteral("/usr/local/lib"),
        QStringLiteral("/usr/lib/x86_64-linux-gnu"),
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("engines")),
    };
#endif

    for (const QString& dir : searchDirs) {
        for (const QString& name : libNames) {
            const QFileInfo fi(QDir(dir).filePath(name));
            if (fi.exists() && fi.isFile()) {
                return fi.canonicalFilePath();
            }
        }
    }
    return QString();
}

void TelegramAdapter::loadCredentials() {
    m_apiId = Platform::AppSettings::readString(settingsKey(QStringLiteral("api_id")));
    QByteArray stored;
    if (Network::SecretStore::load(QString::fromLatin1(kSecretNameApiHash), 0, &stored)
        == Network::SecretStore::Status::Ok) {
        m_apiHash = QString::fromUtf8(stored).trimmed();
    }
    emit credentialsChanged();
}

void TelegramAdapter::setApiId(const QString& id) {
    const QString trimmed = id.trimmed();
    if (m_apiId == trimmed) return;
    m_apiId = trimmed;
    Platform::AppSettings::writeString(settingsKey(QStringLiteral("api_id")), m_apiId);
    emit credentialsChanged();
}

QString TelegramAdapter::maskedApiHash() const {
    if (m_apiHash.isEmpty()) return QString();
    if (m_apiHash.size() <= 8) return QString(m_apiHash.size(), QLatin1Char('*'));
    return m_apiHash.left(4) + QStringLiteral("••••••••") + m_apiHash.right(4);
}

void TelegramAdapter::setApiHash(const QString& hash) {
    const QString trimmed = hash.trimmed();
    if (trimmed.isEmpty()) return;
    m_apiHash = trimmed;
    Network::SecretStore::store(QString::fromLatin1(kSecretNameApiHash),
                                QString::fromLatin1(kSecretLabelApiHash),
                                m_apiHash.toUtf8(),
                                true);
    emit credentialsChanged();
}

void TelegramAdapter::clearCredentials() {
    m_apiId.clear();
    m_apiHash.clear();
    Platform::AppSettings::removeKey(settingsKey(QStringLiteral("api_id")));
    Network::SecretStore::remove(QString::fromLatin1(kSecretNameApiHash));
    emit credentialsChanged();
}

void TelegramAdapter::connectAdapter() {
    probeEngine();
    if (m_resolvedLibPath.isEmpty()) {
        setLastError(QStringLiteral("Thiếu TDLib. Cài lại bản Noza đầy đủ hoặc chọn thư viện TDLib trong Cài đặt → Kết nối."));
        setConnectionState(QStringLiteral("error"), QStringLiteral("Thiếu thư viện TDLib"));
        return;
    }

    if (!credentialsConfigured()) {
        setLastError(QStringLiteral("Chưa nhập Telegram API ID / API Hash. Hãy làm theo hướng dẫn từng bước và dán vào Cài đặt → Kết nối → Telegram."));
        setConnectionState(QStringLiteral("error"), QStringLiteral("Chưa cấu hình API ID / API Hash"));
        return;
    }

    if (m_tdClient) return;

    m_tdLib.setFileName(m_resolvedLibPath);
    if (!m_tdLib.load()) {
        setLastError(QStringLiteral("Không thể nạp TDLib: %1").arg(m_tdLib.errorString()));
        setConnectionState(QStringLiteral("error"), QStringLiteral("Lỗi nạp TDLib"));
        return;
    }

    m_tdCreate = reinterpret_cast<TdCreateFn>(m_tdLib.resolve("td_json_client_create"));
    m_tdSend = reinterpret_cast<TdSendFn>(m_tdLib.resolve("td_json_client_send"));
    m_tdReceive = reinterpret_cast<TdReceiveFn>(m_tdLib.resolve("td_json_client_receive"));
    m_tdDestroy = reinterpret_cast<TdDestroyFn>(m_tdLib.resolve("td_json_client_destroy"));

    if (!m_tdCreate || !m_tdSend || !m_tdReceive || !m_tdDestroy) {
        m_tdLib.unload();
        setLastError(QStringLiteral("Thư viện libtdjson không có đủ biểu tượng C API (td_json_client_*)."));
        setConnectionState(QStringLiteral("error"), QStringLiteral("TDLib không tương thích"));
        return;
    }

    m_tdClient = m_tdCreate();
    if (!m_tdClient) {
        m_tdLib.unload();
        setLastError(QStringLiteral("Không thể khởi tạo phiên TDLib."));
        setConnectionState(QStringLiteral("error"), QStringLiteral("Lỗi khởi tạo TDLib"));
        return;
    }

    setLastError(QString());
    setConnectionState(QStringLiteral("connecting"), QStringLiteral("Đang kết nối Telegram (TDLib)..."));

    sendTdRequest({
        {QStringLiteral("@type"), QStringLiteral("setLogVerbosityLevel")},
        {QStringLiteral("new_verbosity_level"), 1},
    });
    sendTdRequest({
        {QStringLiteral("@type"), QStringLiteral("getAuthorizationState")},
    });

    startReceiveLoop();
}

void TelegramAdapter::disconnectAdapter() {
    stopClient();
    stopQrValidity();
    m_pendingQrRequest = false;
    clearAuthChallenge();
    setTypingText(QString());
    setLoadingHistory(false);
    setConnectionState(QStringLiteral("disconnected"), QStringLiteral("Đã ngắt kết nối Telegram"));
}

void TelegramAdapter::logoutAdapter() {
    if (m_tdClient && m_tdSend) {
        sendTdRequest({{QStringLiteral("@type"), QStringLiteral("logOut")}});
    }
    stopClient();
    stopQrValidity();
    m_pendingQrRequest = false;
    m_chatCache.clear();
    m_userNames.clear();
    m_requestedUserIds.clear();
    m_fileToMessageId.clear();
    m_fileToChatAvatarId.clear();
    m_myUserId = 0;
    IMessengerAdapter::logoutAdapter();
    setConnectionState(QStringLiteral("disconnected"), QStringLiteral("Đã đăng xuất Telegram"));
}

void TelegramAdapter::startReceiveLoop() {
    if (m_pollThread) return;
    m_pollStop.store(false);
    void* client = m_tdClient;
    TdReceiveFn receiveFn = m_tdReceive;

    m_pollThread = QThread::create([this, client, receiveFn]() {
        while (!m_pollStop.load(std::memory_order_relaxed)) {
            const char* raw = receiveFn(client, 0.25);
            if (!raw) continue;
            const QByteArray payload(raw);
            QJsonParseError err{};
            const QJsonDocument doc = QJsonDocument::fromJson(payload, &err);
            if (err.error != QJsonParseError::NoError || !doc.isObject()) continue;
            const QJsonObject obj = doc.object();
            QMetaObject::invokeMethod(this, [this, obj]() {
                handleTdUpdate(obj);
            }, Qt::QueuedConnection);
        }
    });
    m_pollThread->start();
}

void TelegramAdapter::stopClient() {
    m_pollStop.store(true);
    if (m_pollThread) {
        m_pollThread->wait(5000);
        delete m_pollThread;
        m_pollThread = nullptr;
    }
    if (m_tdClient && m_tdDestroy) {
        m_tdDestroy(m_tdClient);
        m_tdClient = nullptr;
    }
    if (m_tdLib.isLoaded()) {
        m_tdLib.unload();
    }
    m_tdCreate = nullptr;
    m_tdSend = nullptr;
    m_tdReceive = nullptr;
    m_tdDestroy = nullptr;
}

void TelegramAdapter::sendTdRequest(const QJsonObject& request) {
    if (!m_tdClient || !m_tdSend) return;
    const QByteArray bytes = QJsonDocument(request).toJson(QJsonDocument::Compact);
    m_tdSend(m_tdClient, bytes.constData());
}

void TelegramAdapter::requestFileDownload(int fileId, int priority) {
    if (fileId <= 0 || !m_tdClient) return;
    sendTdRequest({
        {QStringLiteral("@type"), QStringLiteral("downloadFile")},
        {QStringLiteral("file_id"), fileId},
        {QStringLiteral("priority"), priority},
        {QStringLiteral("offset"), 0},
        {QStringLiteral("limit"), 0},
        {QStringLiteral("synchronous"), false},
    });
}

void TelegramAdapter::submitAuthInput(const QString& value) {
    const QString trimmed = value.trimmed();
    if (trimmed.isEmpty()) return;

    if (!m_tdClient) {
        connectAdapter();
        return;
    }

    if (m_authStage == QLatin1String("phone")) {
        sendTdRequest({
            {QStringLiteral("@type"), QStringLiteral("setAuthenticationPhoneNumber")},
            {QStringLiteral("phone_number"), trimmed},
        });
    } else if (m_authStage == QLatin1String("code")) {
        sendTdRequest({
            {QStringLiteral("@type"), QStringLiteral("checkAuthenticationCode")},
            {QStringLiteral("code"), trimmed},
        });
    } else if (m_authStage == QLatin1String("password")) {
        sendTdRequest({
            {QStringLiteral("@type"), QStringLiteral("checkAuthenticationPassword")},
            {QStringLiteral("password"), trimmed},
        });
    }
}

void TelegramAdapter::requestQrAuth() {
    if (!m_tdClient) {
        m_pendingQrRequest = true;
        connectAdapter();
        return;
    }
    sendTdRequest({
        {QStringLiteral("@type"), QStringLiteral("requestQrCodeAuthentication")},
        {QStringLiteral("other_user_ids"), QJsonArray{}},
    });
}

void TelegramAdapter::refreshQrAuth() {
    if (isConnected()) return;
    resetUnauthorizedSession(true);
}

void TelegramAdapter::usePhoneAuth() {
    if (isConnected()) return;
    resetUnauthorizedSession(false);
}

void TelegramAdapter::resetUnauthorizedSession(bool autoRequestQr) {
    stopClient();
    stopQrValidity();
    clearAuthChallenge();
    m_pendingQrRequest = autoRequestQr;
    // TDLib restores its last unfinished authorization state (including an
    // expired QR token) from tdlib_db, and rejects requestQrCodeAuthentication
    // while in authorizationStateWaitOtherDeviceConfirmation. Clear the
    // pre-login database so a new client starts in WaitPhoneNumber.
    const QString dbDir = QDir(dataDirectory()).filePath(QStringLiteral("tdlib_db"));
    if (QFileInfo::exists(dbDir)) {
        QDir(dbDir).removeRecursively();
    }
    setLastError(QString());
    connectAdapter();
}

void TelegramAdapter::stopQrValidity() {
    if (m_qrValidityTimer) m_qrValidityTimer->stop();
    if (m_qrSecondsRemaining != 0) {
        m_qrSecondsRemaining = 0;
        emit qrValidityChanged();
    }
}

void TelegramAdapter::refreshConversations() {
    if (!m_tdClient || !isConnected()) return;
    sendTdRequest({
        {QStringLiteral("@type"), QStringLiteral("loadChats")},
        {QStringLiteral("chat_list"), QJsonObject{{QStringLiteral("@type"), QStringLiteral("chatListMain")}}},
        {QStringLiteral("limit"), 50},
    });
    sendTdRequest({
        {QStringLiteral("@type"), QStringLiteral("getChats")},
        {QStringLiteral("chat_list"), QJsonObject{{QStringLiteral("@type"), QStringLiteral("chatListMain")}}},
        {QStringLiteral("limit"), 50},
    });
}

void TelegramAdapter::selectConversation(const QString& conversationId) {
    const QString prev = m_selectedConversationId;
    if (!prev.isEmpty() && prev != conversationId && m_tdClient && isConnected()) {
        sendTdRequest({
            {QStringLiteral("@type"), QStringLiteral("closeChat")},
            {QStringLiteral("chat_id"), prev.toLongLong()},
        });
    }

    IMessengerAdapter::selectConversation(conversationId);
    m_messages->clear();
    m_fileToMessageId.clear();
    if (!m_tdClient || !isConnected() || conversationId.isEmpty()) return;

    const qint64 chatId = conversationId.toLongLong();
    sendTdRequest({
        {QStringLiteral("@type"), QStringLiteral("openChat")},
        {QStringLiteral("chat_id"), chatId},
    });
    setLoadingHistory(true);
    sendTdRequest({
        {QStringLiteral("@type"), QStringLiteral("getChatHistory")},
        {QStringLiteral("chat_id"), chatId},
        {QStringLiteral("from_message_id"), 0},
        {QStringLiteral("offset"), 0},
        {QStringLiteral("limit"), 50},
        {QStringLiteral("only_local"), false},
        {QStringLiteral("@extra"), QStringLiteral("history:%1").arg(conversationId)},
    });
}

void TelegramAdapter::loadOlderMessages() {
    if (!m_tdClient || !isConnected() || m_selectedConversationId.isEmpty() || m_loadingHistory) return;
    const QString oldest = m_messages->oldestMessageId();
    if (oldest.isEmpty()) return;

    setLoadingHistory(true);
    sendTdRequest({
        {QStringLiteral("@type"), QStringLiteral("getChatHistory")},
        {QStringLiteral("chat_id"), m_selectedConversationId.toLongLong()},
        {QStringLiteral("from_message_id"), oldest.toLongLong()},
        {QStringLiteral("offset"), 0},
        {QStringLiteral("limit"), 40},
        {QStringLiteral("only_local"), false},
        {QStringLiteral("@extra"), QStringLiteral("older:%1").arg(m_selectedConversationId)},
    });
}

void TelegramAdapter::markConversationRead(const QString& conversationId) {
    IMessengerAdapter::markConversationRead(conversationId);
    if (!m_tdClient || !isConnected() || conversationId.isEmpty()) return;
    const QString latestId = (conversationId == m_selectedConversationId) ? m_messages->latestMessageId() : QString();
    if (latestId.isEmpty()) return;

    sendTdRequest({
        {QStringLiteral("@type"), QStringLiteral("viewMessages")},
        {QStringLiteral("chat_id"), conversationId.toLongLong()},
        {QStringLiteral("message_ids"), QJsonArray{latestId.toLongLong()}},
        {QStringLiteral("force_read"), true},
    });
}

bool TelegramAdapter::sendMessage(const QString& conversationId,
                                  const QString& text,
                                  const QString& replyToMessageId) {
    const QString trimmed = text.trimmed();
    if (!m_tdClient || !isConnected() || conversationId.isEmpty() || trimmed.isEmpty()) {
        return false;
    }

    const qint64 chatId = conversationId.toLongLong();
    const QJsonObject formattedText{
        {QStringLiteral("@type"), QStringLiteral("formattedText")},
        {QStringLiteral("text"), trimmed},
    };
    const QJsonObject content{
        {QStringLiteral("@type"), QStringLiteral("inputMessageText")},
        {QStringLiteral("text"), formattedText},
    };
    QJsonObject req{
        {QStringLiteral("@type"), QStringLiteral("sendMessage")},
        {QStringLiteral("chat_id"), chatId},
        {QStringLiteral("input_message_content"), content},
    };
    if (!replyToMessageId.isEmpty()) {
        req.insert(QStringLiteral("reply_to"), QJsonObject{
            {QStringLiteral("@type"), QStringLiteral("inputMessageReplyToMessage")},
            {QStringLiteral("message_id"), replyToMessageId.toLongLong()},
        });
    }
    sendTdRequest(req);
    return true;
}

bool TelegramAdapter::sendAttachment(const QString& conversationId,
                                     const QString& filePath,
                                     const QString& caption) {
    const QString localPath = normalizeLocalPath(filePath);
    if (!m_tdClient || !isConnected() || conversationId.isEmpty() || localPath.isEmpty()
        || !QFileInfo::exists(localPath)) {
        return false;
    }

    const QString ext = QFileInfo(localPath).suffix().toLower();
    const QJsonObject inputFile{
        {QStringLiteral("@type"), QStringLiteral("inputFileLocal")},
        {QStringLiteral("path"), localPath},
    };
    const QJsonObject formattedCaption{
        {QStringLiteral("@type"), QStringLiteral("formattedText")},
        {QStringLiteral("text"), caption.trimmed()},
    };

    QJsonObject content;
    if (ext == QLatin1String("jpg") || ext == QLatin1String("jpeg")
        || ext == QLatin1String("png") || ext == QLatin1String("webp")) {
        content = QJsonObject{
            {QStringLiteral("@type"), QStringLiteral("inputMessagePhoto")},
            {QStringLiteral("photo"), inputFile},
            {QStringLiteral("caption"), formattedCaption},
        };
    } else if (ext == QLatin1String("mp4") || ext == QLatin1String("mov")
               || ext == QLatin1String("mkv") || ext == QLatin1String("webm")) {
        content = QJsonObject{
            {QStringLiteral("@type"), QStringLiteral("inputMessageVideo")},
            {QStringLiteral("video"), inputFile},
            {QStringLiteral("caption"), formattedCaption},
            {QStringLiteral("supports_streaming"), true},
        };
    } else {
        content = QJsonObject{
            {QStringLiteral("@type"), QStringLiteral("inputMessageDocument")},
            {QStringLiteral("document"), inputFile},
            {QStringLiteral("caption"), formattedCaption},
        };
    }

    sendTdRequest({
        {QStringLiteral("@type"), QStringLiteral("sendMessage")},
        {QStringLiteral("chat_id"), conversationId.toLongLong()},
        {QStringLiteral("input_message_content"), content},
    });
    return true;
}

void TelegramAdapter::handleTdUpdate(const QJsonObject& obj) {
    const QString type = obj.value(QStringLiteral("@type")).toString();

    if (type == QLatin1String("updateAuthorizationState")) {
        handleAuthorizationState(obj.value(QStringLiteral("authorization_state")).toObject());
        return;
    }

    // Bare authorizationState* objects arrive as results of getAuthorizationState.
    if (type.startsWith(QLatin1String("authorizationState"))) {
        handleAuthorizationState(obj);
        return;
    }

    if (type == QLatin1String("error")) {
        setLoadingHistory(false);
        const QString msg = obj.value(QStringLiteral("message")).toString();
        if (!msg.isEmpty() && msg != QLatin1String("Not Found")) {
            setLastError(msg);
        }
        return;
    }

    if (type == QLatin1String("updateFile")) {
        const QJsonObject fileObj = obj.value(QStringLiteral("file")).toObject();
        int fileId = 0;
        const QString url = localFileUrlIfReady(fileObj, &fileId);
        if (!url.isEmpty() && fileId > 0) {
            if (m_fileToMessageId.contains(fileId)) {
                const QString msgId = m_fileToMessageId.take(fileId);
                m_messages->updateMediaUrl(msgId, url);
            }
            if (m_fileToChatAvatarId.contains(fileId)) {
                const QString chatId = m_fileToChatAvatarId.take(fileId);
                if (m_chatCache.contains(chatId)) {
                    m_chatCache[chatId].avatarUrl = url;
                }
                m_conversations->updateAvatar(chatId, url);
            }
        }
        return;
    }

    if (type == QLatin1String("updateChatAction")) {
        const QString chatId = jsonIdToString(obj.value(QStringLiteral("chat_id")));
        if (chatId != m_selectedConversationId) return;
        const QString actionType = obj.value(QStringLiteral("action")).toObject().value(QStringLiteral("@type")).toString();
        if (actionType == QLatin1String("chatActionCancel")) {
            m_typingClearTimer->stop();
            setTypingText(QString());
        } else if (actionType == QLatin1String("chatActionTyping")) {
            const QString who = resolveSenderName(obj.value(QStringLiteral("sender_id")).toObject(), false);
            setTypingText(QStringLiteral("%1 đang nhập...").arg(who));
            m_typingClearTimer->start();
        }
        return;
    }

    if (type == QLatin1String("user")) {
        const qint64 uid = jsonToInt64(obj.value(QStringLiteral("id")));
        const QString first = obj.value(QStringLiteral("first_name")).toString();
        const QString last = obj.value(QStringLiteral("last_name")).toString();
        QString fullName = (first + QLatin1Char(' ') + last).trimmed();
        const auto usernames = obj.value(QStringLiteral("usernames")).toObject();
        const auto active = usernames.value(QStringLiteral("active_usernames")).toArray();
        const QString activeUsername = active.isEmpty() ? QString() : active.first().toString();
        if (fullName.isEmpty() && !activeUsername.isEmpty()) {
            fullName = QStringLiteral("@") + activeUsername;
        }
        if (uid != 0 && !fullName.isEmpty()) {
            m_userNames.insert(uid, fullName);
            m_messages->updateSenderName(QString::number(uid), fullName);
        }
        if (obj.value(QStringLiteral("@extra")).toString() == QLatin1String("me")) {
            m_myUserId = uid;
            QString handle;
            if (!activeUsername.isEmpty()) handle = QStringLiteral("@") + activeUsername;
            setAccountProfile(fullName.isEmpty() ? QStringLiteral("Telegram User") : fullName, handle);
        }
        return;
    }

    if (type == QLatin1String("updateUser")) {
        handleTdUpdate(obj.value(QStringLiteral("user")).toObject());
        return;
    }

    if (type == QLatin1String("chats")) {
        const QJsonArray chatIds = obj.value(QStringLiteral("chat_ids")).toArray();
        for (const QJsonValue& v : chatIds) {
            sendTdRequest({
                {QStringLiteral("@type"), QStringLiteral("getChat")},
                {QStringLiteral("chat_id"), jsonToInt64(v)},
            });
        }
        return;
    }

    if (type == QLatin1String("chat")) {
        upsertTdChat(obj);
        return;
    }

    if (type == QLatin1String("updateNewChat")) {
        upsertTdChat(obj.value(QStringLiteral("chat")).toObject());
        return;
    }

    if (type == QLatin1String("updateChatLastMessage")) {
        const QString chatId = jsonIdToString(obj.value(QStringLiteral("chat_id")));
        if (m_chatCache.contains(chatId)) {
            auto conv = m_chatCache.value(chatId);
            const QJsonObject lastMsg = obj.value(QStringLiteral("last_message")).toObject();
            if (!lastMsg.isEmpty()) {
                conv.lastMessage = extractMessageText(lastMsg.value(QStringLiteral("content")).toObject());
                conv.lastTs = jsonToInt64(lastMsg.value(QStringLiteral("date"))) * 1000;
                conv.timestampStr = formatTimestamp(conv.lastTs);
            }
            m_chatCache.insert(chatId, conv);
            m_conversations->upsertConversation(conv);
        }
        return;
    }

    if (type == QLatin1String("updateChatReadInbox")) {
        const QString chatId = jsonIdToString(obj.value(QStringLiteral("chat_id")));
        if (m_chatCache.contains(chatId)) {
            auto conv = m_chatCache.value(chatId);
            conv.unreadCount = obj.value(QStringLiteral("unread_count")).toInt();
            m_chatCache.insert(chatId, conv);
            m_conversations->upsertConversation(conv);
        }
        return;
    }

    if (type == QLatin1String("updateMessageSendSucceeded")) {
        const QString oldId = jsonIdToString(obj.value(QStringLiteral("old_message_id")));
        const QJsonObject msgObj = obj.value(QStringLiteral("message")).toObject();
        const QString chatId = jsonIdToString(msgObj.value(QStringLiteral("chat_id")));
        if (chatId == m_selectedConversationId) {
            MessengerMessage parsed = parseTdMessage(msgObj, chatId);
            parsed.status = QStringLiteral("sent");
            m_messages->replaceMessage(oldId, parsed);
        }
        return;
    }

    if (type == QLatin1String("updateMessageSendFailed")) {
        const QString oldId = jsonIdToString(obj.value(QStringLiteral("old_message_id")));
        m_messages->updateStatus(oldId, QStringLiteral("failed"));
        const QString errMsg = obj.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString();
        if (!errMsg.isEmpty()) setLastError(errMsg);
        return;
    }

    if (type == QLatin1String("messages")) {
        setLoadingHistory(false);
        const QString extra = obj.value(QStringLiteral("@extra")).toString();
        const bool isOlder = extra.startsWith(QLatin1String("older:"));
        const QString targetConv = isOlder
            ? extra.mid(6)
            : (extra.startsWith(QLatin1String("history:")) ? extra.mid(8) : m_selectedConversationId);
        if (targetConv != m_selectedConversationId) return;

        const QJsonArray arr = obj.value(QStringLiteral("messages")).toArray();
        QVector<MessengerMessage> parsed;
        parsed.reserve(arr.size());
        for (const QJsonValue& v : arr) {
            const QJsonObject m = v.toObject();
            if (!m.isEmpty()) parsed.push_back(parseTdMessage(m, targetConv));
        }

        if (isOlder) {
            m_messages->prependMessages(parsed);
        } else {
            m_messages->setMessages(parsed);
            markConversationRead(targetConv);
        }
        return;
    }

    if (type == QLatin1String("updateNewMessage")) {
        const QJsonObject msgObj = obj.value(QStringLiteral("message")).toObject();
        const QString chatId = jsonIdToString(msgObj.value(QStringLiteral("chat_id")));
        const MessengerMessage parsed = parseTdMessage(msgObj, chatId);
        if (chatId == m_selectedConversationId) {
            m_messages->appendOrUpdateMessage(parsed);
            if (!parsed.isMine) {
                markConversationRead(chatId);
                m_typingClearTimer->stop();
                setTypingText(QString());
            }
        }
        if (m_chatCache.contains(chatId)) {
            auto conv = m_chatCache.value(chatId);
            conv.lastMessage = parsed.text;
            conv.lastTs = parsed.ts;
            conv.timestampStr = formatTimestamp(parsed.ts);
            if (!parsed.isMine && chatId != m_selectedConversationId) {
                conv.unreadCount += 1;
            }
            m_chatCache.insert(chatId, conv);
            m_conversations->upsertConversation(conv);
            if (!parsed.isMine) {
                emitIncomingNotification(conv, parsed);
            }
        }
    }
}

void TelegramAdapter::handleAuthorizationState(const QJsonObject& authState) {
    const QString stateType = authState.value(QStringLiteral("@type")).toString();

    if (stateType == QLatin1String("authorizationStateWaitTdlibParameters")) {
        const QString dbDir = QDir(dataDirectory()).filePath(QStringLiteral("tdlib_db"));
        const QString filesDir = QDir(dataDirectory()).filePath(QStringLiteral("tdlib_files"));
        QDir().mkpath(dbDir);
        QDir().mkpath(filesDir);

        sendTdRequest({
            {QStringLiteral("@type"), QStringLiteral("setTdlibParameters")},
            {QStringLiteral("use_test_dc"), false},
            {QStringLiteral("database_directory"), dbDir},
            {QStringLiteral("files_directory"), filesDir},
            {QStringLiteral("database_encryption_key"), QString()},
            {QStringLiteral("use_file_database"), true},
            {QStringLiteral("use_chat_info_database"), true},
            {QStringLiteral("use_message_database"), true},
            {QStringLiteral("use_secret_chats"), false},
            {QStringLiteral("api_id"), m_apiId.toInt()},
            {QStringLiteral("api_hash"), m_apiHash},
            {QStringLiteral("system_language_code"), QLocale::system().name()},
            {QStringLiteral("device_model"), QStringLiteral("Noza Desktop")},
            {QStringLiteral("system_version"), QSysInfo::prettyProductName()},
            {QStringLiteral("application_version"), QCoreApplication::applicationVersion()},
        });
        return;
    }

    if (stateType == QLatin1String("authorizationStateWaitPhoneNumber")) {
        if (m_pendingQrRequest) {
            m_pendingQrRequest = false;
            requestQrAuth();
            return;
        }
        setAuthChallenge(QStringLiteral("phone"),
                         QStringLiteral("Nhập số điện thoại Telegram (ví dụ: +84901234567) hoặc chuyển sang đăng nhập bằng mã QR."));
        return;
    }

    if (stateType == QLatin1String("authorizationStateWaitOtherDeviceConfirmation")) {
        const QString link = authState.value(QStringLiteral("link")).toString();
        setAuthChallenge(QStringLiteral("qr"),
                         QStringLiteral("Mở Telegram trên điện thoại → Cài đặt → Thiết bị → Liên kết thiết bị máy tính rồi quét mã QR."),
                         link);
        if (!link.isEmpty()) {
            // TDLib replaces the QR link frequently. Reset the renewal countdown
            // on every fresh link; if no fresh link arrives, force a new token.
            m_qrSecondsRemaining = 90;
            m_qrValidityTimer->start();
            emit qrValidityChanged();
        }
        return;
    }

    if (stateType == QLatin1String("authorizationStateWaitCode")) {
        setAuthChallenge(QStringLiteral("code"),
                         QStringLiteral("Nhập mã xác thực 5 số Telegram vừa gửi cho bạn."));
        return;
    }

    if (stateType == QLatin1String("authorizationStateWaitPassword")) {
        const QString hint = authState.value(QStringLiteral("password_hint")).toString();
        const QString prompt = hint.isEmpty()
            ? QStringLiteral("Nhập mật khẩu xác minh 2 bước (2FA) Telegram.")
            : QStringLiteral("Nhập mật khẩu 2FA Telegram (gợi ý: %1).").arg(hint);
        setAuthChallenge(QStringLiteral("password"), prompt);
        return;
    }

    if (stateType == QLatin1String("authorizationStateReady")) {
        stopQrValidity();
        m_pendingQrRequest = false;
        clearAuthChallenge();
        setConnectionState(QStringLiteral("connected"), QStringLiteral("Đã kết nối Telegram"));
        sendTdRequest({
            {QStringLiteral("@type"), QStringLiteral("getMe")},
            {QStringLiteral("@extra"), QStringLiteral("me")},
        });
        refreshConversations();
        return;
    }

    if (stateType == QLatin1String("authorizationStateClosed")
        || stateType == QLatin1String("authorizationStateLoggingOut")) {
        stopQrValidity();
        m_pendingQrRequest = false;
        clearAuthChallenge();
        setConnectionState(QStringLiteral("disconnected"), QStringLiteral("Phiên Telegram đã đóng"));
    }
}

void TelegramAdapter::upsertTdChat(const QJsonObject& chatObj) {
    const QString chatId = jsonIdToString(chatObj.value(QStringLiteral("id")));
    if (chatId.isEmpty()) return;

    MessengerConversation conv = m_chatCache.value(chatId);
    conv.id = chatId;
    conv.title = chatObj.value(QStringLiteral("title")).toString();
    conv.unreadCount = chatObj.value(QStringLiteral("unread_count")).toInt();

    const QJsonObject notifSettings = chatObj.value(QStringLiteral("notification_settings")).toObject();
    conv.isMuted = notifSettings.value(QStringLiteral("mute_for")).toInt() > 0;

    const QJsonObject photoSmall = chatObj.value(QStringLiteral("photo")).toObject().value(QStringLiteral("small")).toObject();
    if (!photoSmall.isEmpty()) {
        int fileId = 0;
        const QString localUrl = localFileUrlIfReady(photoSmall, &fileId);
        if (!localUrl.isEmpty()) {
            conv.avatarUrl = localUrl;
        } else if (fileId > 0) {
            m_fileToChatAvatarId.insert(fileId, chatId);
            requestFileDownload(fileId, 8);
        }
    }

    const QString chatType = chatObj.value(QStringLiteral("type")).toObject().value(QStringLiteral("@type")).toString();
    conv.isGroup = (chatType == QLatin1String("chatTypeBasicGroup") || chatType == QLatin1String("chatTypeSupergroup"));
    conv.subtitle = conv.isGroup ? QStringLiteral("Nhóm / Kênh Telegram") : QStringLiteral("Telegram");

    const QJsonObject lastMsg = chatObj.value(QStringLiteral("last_message")).toObject();
    if (!lastMsg.isEmpty()) {
        conv.lastMessage = extractMessageText(lastMsg.value(QStringLiteral("content")).toObject());
        conv.lastTs = jsonToInt64(lastMsg.value(QStringLiteral("date"))) * 1000;
        conv.timestampStr = formatTimestamp(conv.lastTs);
    }

    m_chatCache.insert(chatId, conv);
    m_conversations->upsertConversation(conv);
}

MessengerMessage TelegramAdapter::parseTdMessage(const QJsonObject& msgObj, const QString& fallbackConvId) {
    MessengerMessage m;
    m.id = jsonIdToString(msgObj.value(QStringLiteral("id")));
    m.conversationId = jsonIdToString(msgObj.value(QStringLiteral("chat_id")));
    if (m.conversationId.isEmpty()) m.conversationId = fallbackConvId;
    m.isMine = msgObj.value(QStringLiteral("is_outgoing")).toBool();
    m.ts = jsonToInt64(msgObj.value(QStringLiteral("date"))) * 1000;
    m.timeStr = formatTimestamp(m.ts);

    const QJsonObject sendState = msgObj.value(QStringLiteral("sending_state")).toObject();
    const QString sendType = sendState.value(QStringLiteral("@type")).toString();
    if (sendType == QLatin1String("messageSendingStatePending")) m.status = QStringLiteral("sending");
    else if (sendType == QLatin1String("messageSendingStateFailed")) m.status = QStringLiteral("failed");
    else m.status = QStringLiteral("sent");

    const QJsonObject replyTo = msgObj.value(QStringLiteral("reply_to")).toObject();
    if (replyTo.value(QStringLiteral("@type")).toString() == QLatin1String("messageReplyToMessage")) {
        m.replyToId = jsonIdToString(replyTo.value(QStringLiteral("message_id")));
        if (!m.replyToId.isEmpty()) {
            const auto quoted = m_messages->findById(m.replyToId);
            if (!quoted.id.isEmpty()) {
                m.replyToSender = quoted.senderName;
                m.replyToText = quoted.text;
            }
        }
    }

    const QJsonObject senderObj = msgObj.value(QStringLiteral("sender_id")).toObject();
    m.senderId = jsonIdToString(senderObj.value(QStringLiteral("user_id")));
    if (m.senderId.isEmpty()) {
        m.senderId = jsonIdToString(senderObj.value(QStringLiteral("chat_id")));
    }
    m.senderName = resolveSenderName(senderObj, m.isMine);

    const QJsonObject contentObj = msgObj.value(QStringLiteral("content")).toObject();
    const QString contentType = contentObj.value(QStringLiteral("@type")).toString();
    m.text = extractMessageText(contentObj);

    if (contentType == QLatin1String("messagePhoto")) {
        m.messageType = QStringLiteral("image");
        const QJsonArray sizes = contentObj.value(QStringLiteral("photo")).toObject().value(QStringLiteral("sizes")).toArray();
        if (!sizes.isEmpty()) {
            const QJsonObject best = sizes.last().toObject().value(QStringLiteral("photo")).toObject();
            int fileId = 0;
            const QString localUrl = localFileUrlIfReady(best, &fileId);
            if (!localUrl.isEmpty()) {
                m.mediaUrl = localUrl;
            } else if (fileId > 0) {
                m_fileToMessageId.insert(fileId, m.id);
                requestFileDownload(fileId, 16);
            }
        }
    } else if (contentType == QLatin1String("messageDocument")) {
        m.messageType = QStringLiteral("file");
        const QJsonObject doc = contentObj.value(QStringLiteral("document")).toObject();
        m.fileName = doc.value(QStringLiteral("file_name")).toString();
        const QJsonObject fileObj = doc.value(QStringLiteral("document")).toObject();
        int fileId = 0;
        const QString localUrl = localFileUrlIfReady(fileObj, &fileId);
        if (!localUrl.isEmpty()) m.mediaUrl = localUrl;
    } else if (contentType == QLatin1String("messageVideo")) {
        m.messageType = QStringLiteral("video");
        const QJsonObject vid = contentObj.value(QStringLiteral("video")).toObject();
        m.fileName = vid.value(QStringLiteral("file_name")).toString();
        const QJsonObject thumbFile = vid.value(QStringLiteral("thumbnail")).toObject().value(QStringLiteral("file")).toObject();
        int fileId = 0;
        const QString localUrl = localFileUrlIfReady(thumbFile, &fileId);
        if (!localUrl.isEmpty()) {
            m.mediaUrl = localUrl;
        } else if (fileId > 0) {
            m_fileToMessageId.insert(fileId, m.id);
            requestFileDownload(fileId, 12);
        }
    }
    return m;
}

QString TelegramAdapter::extractMessageText(const QJsonObject& contentObj) const {
    const QString contentType = contentObj.value(QStringLiteral("@type")).toString();
    if (contentType == QLatin1String("messageText")) {
        return contentObj.value(QStringLiteral("text")).toObject().value(QStringLiteral("text")).toString();
    }
    if (contentType == QLatin1String("messagePhoto")) {
        const QString cap = contentObj.value(QStringLiteral("caption")).toObject().value(QStringLiteral("text")).toString();
        return cap.isEmpty() ? QStringLiteral("[Hình ảnh]") : cap;
    }
    if (contentType == QLatin1String("messageVideo")) {
        const QString cap = contentObj.value(QStringLiteral("caption")).toObject().value(QStringLiteral("text")).toString();
        return cap.isEmpty() ? QStringLiteral("[Video]") : QStringLiteral("[Video] ") + cap;
    }
    if (contentType == QLatin1String("messageDocument")) {
        const QString name = contentObj.value(QStringLiteral("document")).toObject().value(QStringLiteral("file_name")).toString();
        const QString cap = contentObj.value(QStringLiteral("caption")).toObject().value(QStringLiteral("text")).toString();
        if (!cap.isEmpty()) return cap;
        return name.isEmpty() ? QStringLiteral("[Tệp đính kèm]") : QStringLiteral("[Tệp] ") + name;
    }
    if (contentType == QLatin1String("messageSticker")) return QStringLiteral("[Sticker]");
    if (contentType == QLatin1String("messageVoiceNote")) return QStringLiteral("[Tin nhắn thoại]");
    if (contentType == QLatin1String("messageAudio")) return QStringLiteral("[Âm thanh]");
    if (contentType == QLatin1String("messageLocation")) return QStringLiteral("[Vị trí]");
    if (contentType == QLatin1String("messageCall")) return QStringLiteral("[Cuộc gọi]");
    return QStringLiteral("[%1]").arg(contentType.isEmpty() ? QStringLiteral("Tin nhắn") : contentType);
}

QString TelegramAdapter::resolveSenderName(const QJsonObject& senderIdObj, bool isOutgoing) {
    if (isOutgoing) return m_accountName.isEmpty() ? QStringLiteral("Bạn") : m_accountName;
    const qint64 uid = jsonToInt64(senderIdObj.value(QStringLiteral("user_id")));
    if (uid != 0) {
        if (m_userNames.contains(uid)) {
            return m_userNames.value(uid);
        }
        if (m_tdClient && m_tdSend && !m_requestedUserIds.contains(uid)) {
            m_requestedUserIds.insert(uid);
            sendTdRequest({
                {QStringLiteral("@type"), QStringLiteral("getUser")},
                {QStringLiteral("user_id"), uid},
            });
        }
        return QStringLiteral("Telegram");
    }
    const QString cid = jsonIdToString(senderIdObj.value(QStringLiteral("chat_id")));
    if (!cid.isEmpty() && m_chatCache.contains(cid)) {
        const QString title = m_chatCache.value(cid).title;
        if (!title.isEmpty()) return title;
    }
    return QStringLiteral("Telegram");
}

} // namespace Zalos::Core::Platforms
