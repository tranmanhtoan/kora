#include "teams_adapter.h"

#include "core/network/secret_store.h"
#include "core/platform/app_settings.h"

#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>

namespace Zalos::Core::Platforms {

namespace {

constexpr auto kSecretNameRefreshToken = "noza_teams_refresh_token";
constexpr auto kSecretLabelRefreshToken = "Noza Microsoft Teams Refresh Token";
constexpr auto kGraphScopes = "offline_access User.Read Chat.ReadWrite";
constexpr qint64 kMaxSimpleUploadBytes = 4 * 1024 * 1024; // 4 MB Graph simple upload

QString effectiveTenant(const QString& tenant) {
    QString t = tenant.trimmed();
    static const QRegularExpression kValidTenant(QStringLiteral("^[A-Za-z0-9._-]+$"));
    if (t.isEmpty() || !kValidTenant.match(t).hasMatch()) {
        return QStringLiteral("common");
    }
    return t;
}

bool isSafeGraphUrl(const QUrl& url) {
    return url.isValid()
        && url.scheme() == QLatin1String("https")
        && url.host().compare(QLatin1String("graph.microsoft.com"), Qt::CaseInsensitive) == 0;
}

} // namespace

TeamsAdapter::TeamsAdapter(QObject* parent)
    : IMessengerAdapter(QStringLiteral("teams"),
                        QStringLiteral("MS Teams"),
                        QStringLiteral("teams"),
                        QStringLiteral("#6264A7"),
                        parent)
    , m_nam(new QNetworkAccessManager(this))
    , m_devicePollTimer(new QTimer(this))
    , m_syncTimer(new QTimer(this)) {
    m_devicePollTimer->setSingleShot(true);
    connect(m_devicePollTimer, &QTimer::timeout, this, &TeamsAdapter::pollDeviceCodeToken);

    m_syncTimer->setInterval(6000);
    connect(m_syncTimer, &QTimer::timeout, this, &TeamsAdapter::performBackgroundSync);

    loadConfig();
    loadRefreshToken();
}

TeamsAdapter::~TeamsAdapter() {
    m_devicePollTimer->stop();
    m_syncTimer->stop();
}

QString TeamsAdapter::engineSummary() const {
    if (isWebMode()) {
#ifdef Q_OS_MACOS
        return QStringLiteral("Teams Web v2 (Native WKWebView · không cần Azure)");
#else
        return QStringLiteral("Teams Web v2 (Web Mode · không cần Azure)");
#endif
    }
    if (m_clientId.isEmpty()) {
        return QStringLiteral("Microsoft Graph API (chưa nhập Azure Client ID)");
    }
    return QStringLiteral("Microsoft Graph API Native (Tenant: %1)").arg(effectiveTenant(m_tenantId));
}

int TeamsAdapter::unreadCount() const {
    return isWebMode() ? m_webUnreadCount : IMessengerAdapter::unreadCount();
}

void TeamsAdapter::loadConfig() {
    m_clientId = Platform::AppSettings::readString(settingsKey(QStringLiteral("client_id")));
#ifdef ZALOS_MICROSOFT_CLIENT_ID
    if (m_clientId.isEmpty()) {
        const QString buildDefault = QStringLiteral(ZALOS_MICROSOFT_CLIENT_ID).trimmed();
        if (!buildDefault.isEmpty()) m_clientId = buildDefault;
    }
#endif
    m_tenantId = Platform::AppSettings::readString(settingsKey(QStringLiteral("tenant_id")), QStringLiteral("common"));
    if (m_tenantId.trimmed().isEmpty()) m_tenantId = QStringLiteral("common");

    const QString savedMode = Platform::AppSettings::readString(settingsKey(QStringLiteral("mode"))).trimmed().toLower();
    if (savedMode == QLatin1String("web") || savedMode == QLatin1String("graph")) {
        m_mode = savedMode;
    } else {
        m_mode = m_clientId.isEmpty() ? QStringLiteral("web") : QStringLiteral("graph");
    }

    const QString savedWebUrl = Platform::AppSettings::readString(settingsKey(QStringLiteral("web_url"))).trimmed();
    if (savedWebUrl.startsWith(QLatin1String("https://"))) {
        m_webUrl = savedWebUrl;
    } else {
        m_webUrl = QStringLiteral("https://teams.microsoft.com/v2/");
    }

    emit modeChanged();
    emit configChanged();
    emit engineStatusChanged();
}

void TeamsAdapter::setMode(const QString& mode) {
    const QString normalized = (mode.trimmed().toLower() == QLatin1String("graph"))
        ? QStringLiteral("graph")
        : QStringLiteral("web");
    if (m_mode == normalized) return;

    if (m_mode == QLatin1String("graph")) {
        disconnectAdapter();
    } else {
        setWebActive(false);
        if (m_webUnreadCount != 0) {
            m_webUnreadCount = 0;
            emit unreadCountChanged();
        }
    }

    m_mode = normalized;
    Platform::AppSettings::writeString(settingsKey(QStringLiteral("mode")), m_mode);
    setLastError(QString());
    setConnectionState(QStringLiteral("disconnected"),
                       isWebMode() ? QStringLiteral("Sẵn sàng mở Teams Web v2")
                                   : QStringLiteral("Chế độ Microsoft Graph API"));
    emit modeChanged();
    emit configChanged();
    emit engineStatusChanged();
    emit unreadCountChanged();
}

void TeamsAdapter::setWebUrl(const QString& url) {
    const QString trimmed = url.trimmed();
    const QString effective = trimmed.startsWith(QLatin1String("https://"))
        ? trimmed
        : QStringLiteral("https://teams.microsoft.com/v2/");
    if (m_webUrl == effective) return;
    m_webUrl = effective;
    Platform::AppSettings::writeString(settingsKey(QStringLiteral("web_url")), m_webUrl);
    emit configChanged();
}

void TeamsAdapter::setWebActive(bool active) {
    if (m_webActive == active) return;
    m_webActive = active;
    emit webActiveChanged();
    if (isWebMode()) {
        if (!m_webActive) {
            setLastError(QString());
            setConnectionState(QStringLiteral("disconnected"), QStringLiteral("Đang ngủ đông (0 MB RAM)"));
        } else if (!isConnected()) {
            setLastError(QString());
            setConnectionState(QStringLiteral("connecting"), QStringLiteral("Đang tải MS Teams Web..."));
        }
    }
}

void TeamsAdapter::reportWebState(bool loading, const QString& pageTitle, const QString& currentUrl) {
    if (!isWebMode() || !m_webActive) return;

    int parsedUnread = 0;
    static const QRegularExpression kUnreadRe(QStringLiteral(R"(^\s*\((\d+)\+?\)\s*)"));
    if (const QRegularExpressionMatch m = kUnreadRe.match(pageTitle); m.hasMatch()) {
        parsedUnread = m.captured(1).toInt();
    }
    if (m_webUnreadCount != parsedUnread) {
        m_webUnreadCount = parsedUnread;
        emit unreadCountChanged();
    }

    const QUrl url(currentUrl);
    const QString host = url.host().toLower();
    if (host.contains(QLatin1String("login.microsoftonline.com"))
        || host.contains(QLatin1String("login.live.com"))
        || host.contains(QLatin1String("login.microsoft.com"))
        || host.contains(QLatin1String("okta.com"))
        || host.contains(QLatin1String("duosecurity.com"))
        || host.contains(QLatin1String("auth0.com"))) {
        setLastError(QString());
        setConnectionState(QStringLiteral("waiting_auth"), QStringLiteral("Đang chờ đăng nhập Microsoft..."));
        return;
    }

    if (host.contains(QLatin1String("teams.microsoft.com"))
        || host.contains(QLatin1String("teams.live.com"))
        || host.contains(QLatin1String("teams.cloud.microsoft"))) {
        setLastError(QString());
        setConnectionState(QStringLiteral("connected"),
                           loading ? QStringLiteral("Đang tải MS Teams Web...")
                                   : QStringLiteral("Teams Web v2 · Đã kết nối"));
        return;
    }

    if (loading) {
        setConnectionState(QStringLiteral("connecting"), QStringLiteral("Đang tải MS Teams Web..."));
    }
}

void TeamsAdapter::reportWebLoadFailed(const QString& errorMessage) {
    if (!isWebMode()) return;
    setLastError(errorMessage);
    setConnectionState(QStringLiteral("error"), QStringLiteral("Không thể tải MS Teams Web"));
}

void TeamsAdapter::reportWebNotification(const QString& title, const QString& body) {
    if (!isWebMode() || !enabled()) return;
    const QString cleanTitle = title.trimmed().isEmpty() ? QStringLiteral("MS Teams") : title.trimmed();
    const QString cleanBody = body.trimmed();
    emit incomingMessage(m_platformId, QStringLiteral("web"), cleanTitle, cleanTitle, cleanBody);
}

void TeamsAdapter::setClientId(const QString& id) {
    const QString trimmed = id.trimmed();
    if (m_clientId == trimmed) return;
    m_clientId = trimmed;
    Platform::AppSettings::writeString(settingsKey(QStringLiteral("client_id")), m_clientId);
    emit configChanged();
    emit engineStatusChanged();
}

void TeamsAdapter::setTenantId(const QString& tenant) {
    const QString normalized = effectiveTenant(tenant);
    if (m_tenantId == normalized) return;
    m_tenantId = normalized;
    Platform::AppSettings::writeString(settingsKey(QStringLiteral("tenant_id")), m_tenantId);
    emit configChanged();
    emit engineStatusChanged();
}

void TeamsAdapter::loadRefreshToken() {
    QByteArray stored;
    if (Network::SecretStore::load(QString::fromLatin1(kSecretNameRefreshToken), 0, &stored)
        == Network::SecretStore::Status::Ok) {
        m_refreshToken = QString::fromUtf8(stored).trimmed();
    }
}

void TeamsAdapter::saveRefreshToken(const QString& token) {
    const QString trimmed = token.trimmed();
    if (trimmed.isEmpty()) return;
    m_refreshToken = trimmed;
    Network::SecretStore::store(QString::fromLatin1(kSecretNameRefreshToken),
                                QString::fromLatin1(kSecretLabelRefreshToken),
                                m_refreshToken.toUtf8(),
                                true);
}

void TeamsAdapter::clearRefreshToken() {
    m_refreshToken.clear();
    m_accessToken.clear();
    m_tokenExpiresAtMs = 0;
    Network::SecretStore::remove(QString::fromLatin1(kSecretNameRefreshToken));
}

void TeamsAdapter::openVerificationPage() const {
    if (m_verificationUri.isEmpty()) return;
    const QUrl url(m_verificationUri);
    if (url.isValid() && url.scheme() == QLatin1String("https")) {
        QDesktopServices::openUrl(url);
    }
}

void TeamsAdapter::copyUserCode() const {
    if (m_userCode.isEmpty()) return;
    if (auto* clip = QGuiApplication::clipboard()) {
        clip->setText(m_userCode);
    }
}

void TeamsAdapter::connectAdapter() {
    if (isWebMode()) {
        setWebActive(true);
        return;
    }

    if (m_clientId.isEmpty()) {
        setLastError(QStringLiteral("Chưa nhập Azure Application (Client) ID. Hãy chuyển sang chế độ Teams Web (không cần Azure) hoặc dán Client ID vào Cài đặt → Kết nối → MS Teams."));
        setConnectionState(QStringLiteral("error"), QStringLiteral("Chưa cấu hình Client ID"));
        return;
    }

    if (isConnected()) return;

    ++m_authGen;
    m_devicePollTimer->stop();
    setLastError(QString());
    setConnectionState(QStringLiteral("connecting"), QStringLiteral("Đang kết nối Microsoft Teams..."));

    if (!m_refreshToken.isEmpty()) {
        refreshAccessToken(m_refreshToken, true);
    } else {
        startDeviceCodeFlow();
    }
}

void TeamsAdapter::disconnectAdapter() {
    if (isWebMode()) {
        setWebActive(false);
        return;
    }

    ++m_authGen;
    m_devicePollTimer->stop();
    m_syncTimer->stop();
    m_deviceCode.clear();
    m_userCode.clear();
    m_verificationUri.clear();
    emit deviceAuthChanged();
    clearAuthChallenge();
    setLoadingHistory(false);
    setConnectionState(QStringLiteral("disconnected"), QStringLiteral("Đã ngắt kết nối MS Teams"));
}

void TeamsAdapter::logoutAdapter() {
    if (isWebMode()) {
        if (m_webUnreadCount != 0) {
            m_webUnreadCount = 0;
            emit unreadCountChanged();
        }
        emit webSessionClearRequested();
        setLastError(QString());
        setConnectionState(QStringLiteral("disconnected"), QStringLiteral("Đã đăng xuất MS Teams Web"));
        return;
    }

    ++m_authGen;
    m_devicePollTimer->stop();
    m_syncTimer->stop();
    m_deviceCode.clear();
    m_userCode.clear();
    m_verificationUri.clear();
    emit deviceAuthChanged();
    clearRefreshToken();
    m_myUserId.clear();
    m_myEmail.clear();
    m_nextLinkByChat.clear();
    m_lastSeenMsgIdByChat.clear();
    IMessengerAdapter::logoutAdapter();
    setConnectionState(QStringLiteral("disconnected"), QStringLiteral("Đã đăng xuất MS Teams"));
}

void TeamsAdapter::submitAuthInput(const QString& value) {
    Q_UNUSED(value);
    if (!m_verificationUri.isEmpty()) {
        copyUserCode();
        openVerificationPage();
    }
}

void TeamsAdapter::startDeviceCodeFlow() {
    const quint64 gen = m_authGen;
    const QUrl url(QStringLiteral("https://login.microsoftonline.com/%1/oauth2/v2.0/devicecode")
                       .arg(effectiveTenant(m_tenantId)));

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QByteArrayLiteral("application/x-www-form-urlencoded"));

    QUrlQuery form;
    form.addQueryItem(QStringLiteral("client_id"), m_clientId);
    form.addQueryItem(QStringLiteral("scope"), QString::fromLatin1(kGraphScopes));

    QNetworkReply* reply = m_nam->post(req, form.toString(QUrl::FullyEncoded).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen]() {
        reply->deleteLater();
        if (gen != m_authGen) return;

        const QByteArray body = reply->readAll();
        const QJsonObject obj = QJsonDocument::fromJson(body).object();

        if (reply->error() != QNetworkReply::NoError || obj.contains(QStringLiteral("error"))) {
            const QString desc = obj.value(QStringLiteral("error_description")).toString(
                obj.value(QStringLiteral("error")).toString(reply->errorString()));
            clearAuthChallenge();
            setLastError(QStringLiteral("Lỗi khởi tạo đăng nhập Microsoft: %1").arg(desc));
            setConnectionState(QStringLiteral("error"), QStringLiteral("Lỗi Device Code"));
            return;
        }

        m_deviceCode = obj.value(QStringLiteral("device_code")).toString();
        m_userCode = obj.value(QStringLiteral("user_code")).toString();
        m_verificationUri = obj.value(QStringLiteral("verification_uri")).toString(
            QStringLiteral("https://microsoft.com/devicelogin"));
        m_devicePollIntervalSec = qMax(3, obj.value(QStringLiteral("interval")).toInt(5));
        const int expiresIn = obj.value(QStringLiteral("expires_in")).toInt(900);
        m_deviceCodeExpiresAtMs = QDateTime::currentMSecsSinceEpoch() + static_cast<qint64>(expiresIn) * 1000;
        emit deviceAuthChanged();

        const QString prompt = QStringLiteral("Mở %1 (hoặc quét mã QR) rồi nhập mã xác nhận bên dưới để đăng nhập MS Teams.")
                                   .arg(m_verificationUri);
        setAuthChallenge(QStringLiteral("device_code"), prompt, m_verificationUri);
        m_devicePollTimer->start(m_devicePollIntervalSec * 1000);
    });
}

void TeamsAdapter::pollDeviceCodeToken() {
    if (m_deviceCode.isEmpty()) return;
    if (QDateTime::currentMSecsSinceEpoch() >= m_deviceCodeExpiresAtMs) {
        m_deviceCode.clear();
        clearAuthChallenge();
        setLastError(QStringLiteral("Mã đăng nhập Microsoft đã hết hạn. Nhấn Kết nối ngay để tạo mã mới."));
        setConnectionState(QStringLiteral("error"), QStringLiteral("Hết hạn mã đăng nhập"));
        return;
    }

    const quint64 gen = m_authGen;
    const QUrl url(QStringLiteral("https://login.microsoftonline.com/%1/oauth2/v2.0/token")
                       .arg(effectiveTenant(m_tenantId)));

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QByteArrayLiteral("application/x-www-form-urlencoded"));

    QUrlQuery form;
    form.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("urn:ietf:params:oauth:grant-type:device_code"));
    form.addQueryItem(QStringLiteral("client_id"), m_clientId);
    form.addQueryItem(QStringLiteral("device_code"), m_deviceCode);

    QNetworkReply* reply = m_nam->post(req, form.toString(QUrl::FullyEncoded).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen]() {
        reply->deleteLater();
        if (gen != m_authGen) return;

        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        const QString errCode = obj.value(QStringLiteral("error")).toString();

        if (!errCode.isEmpty()) {
            if (errCode == QLatin1String("authorization_pending")) {
                m_devicePollTimer->start(m_devicePollIntervalSec * 1000);
                return;
            }
            if (errCode == QLatin1String("slow_down")) {
                m_devicePollIntervalSec += 5;
                m_devicePollTimer->start(m_devicePollIntervalSec * 1000);
                return;
            }
            m_deviceCode.clear();
            clearAuthChallenge();
            const QString desc = obj.value(QStringLiteral("error_description")).toString(errCode);
            setLastError(QStringLiteral("Đăng nhập MS Teams thất bại: %1").arg(desc));
            setConnectionState(QStringLiteral("error"), QStringLiteral("Đăng nhập thất bại"));
            return;
        }

        if (obj.contains(QStringLiteral("access_token"))) {
            m_deviceCode.clear();
            m_userCode.clear();
            m_verificationUri.clear();
            emit deviceAuthChanged();
            applyTokenResponse(obj);
            fetchMyProfile();
            return;
        }

        m_devicePollTimer->start(m_devicePollIntervalSec * 1000);
    });
}

void TeamsAdapter::refreshAccessToken(const QString& refreshToken, bool fallbackToDeviceCode) {
    const quint64 gen = m_authGen;
    const QUrl url(QStringLiteral("https://login.microsoftonline.com/%1/oauth2/v2.0/token")
                       .arg(effectiveTenant(m_tenantId)));

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QByteArrayLiteral("application/x-www-form-urlencoded"));

    QUrlQuery form;
    form.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("refresh_token"));
    form.addQueryItem(QStringLiteral("client_id"), m_clientId);
    form.addQueryItem(QStringLiteral("refresh_token"), refreshToken);
    form.addQueryItem(QStringLiteral("scope"), QString::fromLatin1(kGraphScopes));

    QNetworkReply* reply = m_nam->post(req, form.toString(QUrl::FullyEncoded).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen, fallbackToDeviceCode]() {
        reply->deleteLater();
        if (gen != m_authGen) return;

        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError || !obj.contains(QStringLiteral("access_token"))) {
            clearRefreshToken();
            if (fallbackToDeviceCode) {
                startDeviceCodeFlow();
            } else {
                setLastError(QStringLiteral("Phiên MS Teams đã hết hạn, vui lòng đăng nhập lại."));
                setConnectionState(QStringLiteral("error"), QStringLiteral("Phiên hết hạn"));
            }
            return;
        }

        applyTokenResponse(obj);
        if (!isConnected()) {
            fetchMyProfile();
        }
    });
}

void TeamsAdapter::applyTokenResponse(const QJsonObject& obj) {
    m_accessToken = obj.value(QStringLiteral("access_token")).toString();
    const int expiresIn = obj.value(QStringLiteral("expires_in")).toInt(3600);
    m_tokenExpiresAtMs = QDateTime::currentMSecsSinceEpoch() + static_cast<qint64>(qMax(60, expiresIn - 120)) * 1000;
    const QString nextRefresh = obj.value(QStringLiteral("refresh_token")).toString();
    if (!nextRefresh.isEmpty()) {
        saveRefreshToken(nextRefresh);
    }
}

QNetworkRequest TeamsAdapter::makeGraphRequest(const QUrl& url, const QByteArray& contentType) const {
    QNetworkRequest req(url);
    req.setRawHeader("Authorization", "Bearer " + m_accessToken.toUtf8());
    req.setRawHeader("Accept", "application/json");
    if (!contentType.isEmpty()) {
        req.setHeader(QNetworkRequest::ContentTypeHeader, contentType);
    }
    return req;
}

void TeamsAdapter::fetchMyProfile() {
    const quint64 gen = m_authGen;
    QNetworkReply* reply = m_nam->get(makeGraphRequest(QUrl(QStringLiteral("https://graph.microsoft.com/v1.0/me"))));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen]() {
        reply->deleteLater();
        if (gen != m_authGen) return;

        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError) {
            const QString errMsg = obj.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString(reply->errorString());
            setLastError(QStringLiteral("Không lấy được hồ sơ Microsoft: %1").arg(errMsg));
            setConnectionState(QStringLiteral("error"), QStringLiteral("Lỗi Graph API"));
            return;
        }

        m_myUserId = obj.value(QStringLiteral("id")).toString();
        m_myEmail = obj.value(QStringLiteral("mail")).toString();
        if (m_myEmail.isEmpty()) m_myEmail = obj.value(QStringLiteral("userPrincipalName")).toString();
        const QString displayName = obj.value(QStringLiteral("displayName")).toString(QStringLiteral("MS Teams User"));

        clearAuthChallenge();
        setAccountProfile(displayName, m_myEmail);
        setConnectionState(QStringLiteral("connected"), QStringLiteral("Đã kết nối MS Teams"));
        m_syncTimer->start();
        fetchChats(false);
    });
}

void TeamsAdapter::refreshConversations() {
    if (!isConnected()) return;
    fetchChats(false);
}

void TeamsAdapter::fetchChats(bool silent) {
    if (m_accessToken.isEmpty() || m_chatsFetchInFlight) return;
    m_chatsFetchInFlight = true;
    const quint64 gen = m_authGen;

    const QUrl url(QStringLiteral("https://graph.microsoft.com/v1.0/me/chats?$expand=members,lastMessagePreview&$top=50"));
    QNetworkReply* reply = m_nam->get(makeGraphRequest(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen, silent]() {
        reply->deleteLater();
        m_chatsFetchInFlight = false;
        if (gen != m_authGen) return;

        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (httpStatus == 401 && !m_refreshToken.isEmpty()) {
            refreshAccessToken(m_refreshToken, false);
            return;
        }

        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError) {
            if (!silent) {
                const QString errMsg = obj.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString(reply->errorString());
                setLastError(QStringLiteral("Lỗi tải danh sách chat Teams: %1").arg(errMsg));
            }
            return;
        }

        const QJsonArray arr = obj.value(QStringLiteral("value")).toArray();
        QVector<MessengerConversation> list;
        list.reserve(arr.size());

        for (const QJsonValue& v : arr) {
            const QJsonObject chatObj = v.toObject();
            MessengerConversation conv = parseGraphChat(chatObj);
            if (conv.id.isEmpty()) continue;

            const QJsonObject preview = chatObj.value(QStringLiteral("lastMessagePreview")).toObject();
            const QString lastMsgId = preview.value(QStringLiteral("id")).toString();
            const QString prevSeenId = m_lastSeenMsgIdByChat.value(conv.id);

            const QJsonObject fromUser = preview.value(QStringLiteral("from")).toObject().value(QStringLiteral("user")).toObject();
            const QString senderId = fromUser.value(QStringLiteral("id")).toString();
            const QString senderName = fromUser.value(QStringLiteral("displayName")).toString();
            const bool isMine = (!m_myUserId.isEmpty() && senderId == m_myUserId);

            if (!lastMsgId.isEmpty()) {
                if (!prevSeenId.isEmpty() && prevSeenId != lastMsgId && !isMine) {
                    const auto existing = m_conversations->findById(conv.id);
                    if (conv.id != m_selectedConversationId) {
                        conv.unreadCount = existing.unreadCount + 1;
                    }
                    MessengerMessage notifMsg;
                    notifMsg.id = lastMsgId;
                    notifMsg.conversationId = conv.id;
                    notifMsg.senderId = senderId;
                    notifMsg.senderName = senderName.isEmpty() ? conv.title : senderName;
                    notifMsg.text = conv.lastMessage;
                    notifMsg.ts = conv.lastTs;
                    notifMsg.isMine = false;
                    emitIncomingNotification(conv, notifMsg);
                } else {
                    conv.unreadCount = m_conversations->findById(conv.id).unreadCount;
                }
                m_lastSeenMsgIdByChat.insert(conv.id, lastMsgId);
            } else {
                conv.unreadCount = m_conversations->findById(conv.id).unreadCount;
            }
            list.push_back(conv);
        }
        m_conversations->setConversations(list);
    });
}

void TeamsAdapter::selectConversation(const QString& conversationId) {
    IMessengerAdapter::selectConversation(conversationId);
    m_messages->clear();
    m_nextLinkByChat.remove(conversationId);
    if (!isConnected() || conversationId.isEmpty()) return;
    fetchMessagesForChat(conversationId, QString(), false, false);
    markConversationRead(conversationId);
}

void TeamsAdapter::loadOlderMessages() {
    if (!isConnected() || m_selectedConversationId.isEmpty() || m_loadingHistory) return;
    const QString nextLink = m_nextLinkByChat.value(m_selectedConversationId);
    if (nextLink.isEmpty()) return;
    fetchMessagesForChat(m_selectedConversationId, nextLink, true, false);
}

void TeamsAdapter::fetchMessagesForChat(const QString& chatId,
                                        const QString& nextLinkUrl,
                                        bool appendOlder,
                                        bool silent) {
    if (m_accessToken.isEmpty() || chatId.isEmpty()) return;
    const quint64 gen = m_authGen;
    if (!silent) setLoadingHistory(true);

    const QUrl url = nextLinkUrl.isEmpty()
        ? QUrl(QStringLiteral("https://graph.microsoft.com/v1.0/me/chats/%1/messages?$top=50")
                   .arg(QString::fromUtf8(QUrl::toPercentEncoding(chatId))))
        : QUrl(nextLinkUrl);
    if (!isSafeGraphUrl(url)) {
        if (!silent) setLoadingHistory(false);
        return;
    }

    QNetworkReply* reply = m_nam->get(makeGraphRequest(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen, chatId, appendOlder, silent]() {
        reply->deleteLater();
        if (!silent) setLoadingHistory(false);
        if (gen != m_authGen || chatId != m_selectedConversationId) return;

        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError) {
            if (!silent) {
                const QString errMsg = obj.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString(reply->errorString());
                setLastError(QStringLiteral("Lỗi tải tin nhắn Teams: %1").arg(errMsg));
            }
            return;
        }

        const QString nextLink = obj.value(QStringLiteral("@odata.nextLink")).toString();
        if (appendOlder || !silent) {
            m_nextLinkByChat.insert(chatId, nextLink);
        }

        const QJsonArray arr = obj.value(QStringLiteral("value")).toArray();
        QVector<MessengerMessage> parsed;
        parsed.reserve(arr.size());
        for (const QJsonValue& v : arr) {
            const QJsonObject m = v.toObject();
            if (m.value(QStringLiteral("messageType")).toString() != QLatin1String("message")) continue;
            if (!m.value(QStringLiteral("deletedDateTime")).isNull()) continue;
            const MessengerMessage item = parseGraphMessage(m, chatId);
            if (!item.text.isEmpty() || !item.fileName.isEmpty()) {
                parsed.push_back(item);
            }
        }

        if (appendOlder) {
            m_messages->prependMessages(parsed);
        } else if (silent) {
            for (int i = parsed.size() - 1; i >= 0; --i) {
                m_messages->appendOrUpdateMessage(parsed[i]);
            }
        } else {
            m_messages->setMessages(parsed);
        }
    });
}

void TeamsAdapter::markConversationRead(const QString& conversationId) {
    IMessengerAdapter::markConversationRead(conversationId);
    if (!isConnected() || conversationId.isEmpty() || m_myUserId.isEmpty()) return;

    const QUrl url(QStringLiteral("https://graph.microsoft.com/v1.0/me/chats/%1/markChatReadForUser")
                       .arg(QString::fromUtf8(QUrl::toPercentEncoding(conversationId))));
    const QJsonObject body{
        {QStringLiteral("user"), QJsonObject{
            {QStringLiteral("id"), m_myUserId},
            {QStringLiteral("tenantId"), effectiveTenant(m_tenantId)},
        }},
    };
    QNetworkReply* reply = m_nam->post(makeGraphRequest(url, QByteArrayLiteral("application/json")),
                                       QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
}

bool TeamsAdapter::sendMessage(const QString& conversationId,
                               const QString& text,
                               const QString& replyToMessageId) {
    const QString trimmed = text.trimmed();
    if (!isConnected() || m_accessToken.isEmpty() || conversationId.isEmpty() || trimmed.isEmpty()) {
        return false;
    }

    QString contentType = QStringLiteral("text");
    QString content = trimmed;

    if (!replyToMessageId.isEmpty()) {
        const auto quoted = m_messages->findById(replyToMessageId);
        if (!quoted.id.isEmpty()) {
            contentType = QStringLiteral("html");
            content = QStringLiteral("<blockquote><strong>%1</strong><br/>%2</blockquote><p>%3</p>")
                          .arg(quoted.senderName.toHtmlEscaped(),
                               quoted.text.left(200).toHtmlEscaped(),
                               trimmed.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br/>")));
        }
    }

    const QUrl url(QStringLiteral("https://graph.microsoft.com/v1.0/me/chats/%1/messages")
                       .arg(QString::fromUtf8(QUrl::toPercentEncoding(conversationId))));
    const QJsonObject body{
        {QStringLiteral("body"), QJsonObject{
            {QStringLiteral("contentType"), contentType},
            {QStringLiteral("content"), content},
        }},
    };

    const quint64 gen = m_authGen;
    QNetworkReply* reply = m_nam->post(makeGraphRequest(url, QByteArrayLiteral("application/json")),
                                       QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, gen, conversationId]() {
        reply->deleteLater();
        if (gen != m_authGen) return;

        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError) {
            const QString errMsg = obj.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString(reply->errorString());
            setLastError(QStringLiteral("Gửi tin nhắn Teams thất bại: %1").arg(errMsg));
            return;
        }
        const MessengerMessage msg = parseGraphMessage(obj, conversationId);
        if (conversationId == m_selectedConversationId) {
            m_messages->appendOrUpdateMessage(msg);
        }
        m_lastSeenMsgIdByChat.insert(conversationId, msg.id);
        fetchChats(true);
    });
    return true;
}

bool TeamsAdapter::sendAttachment(const QString& conversationId,
                                  const QString& filePath,
                                  const QString& caption) {
    const QString localPath = normalizeLocalPath(filePath);
    if (!isConnected() || m_accessToken.isEmpty() || conversationId.isEmpty() || localPath.isEmpty()) {
        return false;
    }

    const QFileInfo fi(localPath);
    if (!fi.exists() || !fi.isFile()) return false;
    if (fi.size() > kMaxSimpleUploadBytes) {
        setLastError(QStringLiteral("MS Teams hiện hỗ trợ gửi trực tiếp tệp tối đa 4 MB (tệp của bạn vượt giới hạn)."));
        return false;
    }

    QFile f(localPath);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray bytes = f.readAll();
    const QString fileName = fi.fileName();
    const QString ext = fi.suffix().toLower();

    // For images, embed inline hostedContent directly into Teams message (no extra OneDrive scope needed!)
    if (ext == QLatin1String("jpg") || ext == QLatin1String("jpeg")
        || ext == QLatin1String("png") || ext == QLatin1String("gif") || ext == QLatin1String("webp")) {
        const QString mime = (ext == QLatin1String("png")) ? QStringLiteral("image/png")
            : (ext == QLatin1String("gif")) ? QStringLiteral("image/gif")
            : (ext == QLatin1String("webp")) ? QStringLiteral("image/webp")
            : QStringLiteral("image/jpeg");

        const QString html = (caption.trimmed().isEmpty()
                                  ? QString()
                                  : QStringLiteral("<p>%1</p>").arg(caption.trimmed().toHtmlEscaped()))
                             + QStringLiteral("<img src=\"../hostedContents/1/$value\" alt=\"%1\" />")
                                   .arg(fileName.toHtmlEscaped());

        const QJsonObject body{
            {QStringLiteral("body"), QJsonObject{
                {QStringLiteral("contentType"), QStringLiteral("html")},
                {QStringLiteral("content"), html},
            }},
            {QStringLiteral("hostedContents"), QJsonArray{
                QJsonObject{
                    {QStringLiteral("@microsoft.graph.temporaryId"), QStringLiteral("1")},
                    {QStringLiteral("contentBytes"), QString::fromLatin1(bytes.toBase64())},
                    {QStringLiteral("contentType"), mime},
                },
            }},
        };

        const QUrl url(QStringLiteral("https://graph.microsoft.com/v1.0/me/chats/%1/messages")
                           .arg(QString::fromUtf8(QUrl::toPercentEncoding(conversationId))));
        const quint64 gen = m_authGen;
        QNetworkReply* reply = m_nam->post(makeGraphRequest(url, QByteArrayLiteral("application/json")),
                                           QJsonDocument(body).toJson(QJsonDocument::Compact));
        connect(reply, &QNetworkReply::finished, this, [this, reply, gen, conversationId, localPath, fileName]() {
            reply->deleteLater();
            if (gen != m_authGen) return;

            const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
            if (reply->error() != QNetworkReply::NoError) {
                const QString errMsg = obj.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString(reply->errorString());
                setLastError(QStringLiteral("Gửi ảnh Teams thất bại: %1").arg(errMsg));
                return;
            }
            MessengerMessage msg = parseGraphMessage(obj, conversationId);
            msg.messageType = QStringLiteral("image");
            msg.mediaUrl = QUrl::fromLocalFile(localPath).toString();
            msg.fileName = fileName;
            if (conversationId == m_selectedConversationId) {
                m_messages->appendOrUpdateMessage(msg);
            }
            fetchChats(true);
        });
        return true;
    }

    setLastError(QStringLiteral("MS Teams hiện hỗ trợ gửi trực tiếp ảnh (PNG/JPG/GIF/WebP ≤ 4 MB). Tệp tài liệu cần quyền Files.ReadWrite trên OneDrive."));
    return false;
}

void TeamsAdapter::performBackgroundSync() {
    if (!isConnected()) return;
    if (m_tokenExpiresAtMs > 0 && QDateTime::currentMSecsSinceEpoch() >= m_tokenExpiresAtMs && !m_refreshToken.isEmpty()) {
        refreshAccessToken(m_refreshToken, false);
        return;
    }
    fetchChats(true);
    if (!m_selectedConversationId.isEmpty()) {
        fetchMessagesForChat(m_selectedConversationId, QString(), false, true);
    }
}

QString TeamsAdapter::stripHtml(const QString& html) {
    if (html.isEmpty()) return QString();
    QString out = html;
    out.replace(QRegularExpression(QStringLiteral("<br\\s*/?>"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("\n"));
    out.replace(QRegularExpression(QStringLiteral("</p>\\s*<p[^>]*>"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("\n"));
    out.replace(QRegularExpression(QStringLiteral("<img[^>]*>"), QRegularExpression::CaseInsensitiveOption), QStringLiteral(" [Hình ảnh] "));
    out.replace(QRegularExpression(QStringLiteral("<[^>]+>")), QString());
    out.replace(QStringLiteral("&nbsp;"), QStringLiteral(" "));
    out.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    out.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
    out.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
    out.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
    out.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
    return out.trimmed();
}

qint64 TeamsAdapter::parseIsoTimestamp(const QString& iso) {
    if (iso.isEmpty()) return 0;
    const QDateTime dt = QDateTime::fromString(iso, Qt::ISODateWithMs);
    if (dt.isValid()) return dt.toMSecsSinceEpoch();
    const QDateTime fallback = QDateTime::fromString(iso, Qt::ISODate);
    return fallback.isValid() ? fallback.toMSecsSinceEpoch() : 0;
}

MessengerConversation TeamsAdapter::parseGraphChat(const QJsonObject& obj) const {
    MessengerConversation c;
    c.id = obj.value(QStringLiteral("id")).toString();
    const QString chatType = obj.value(QStringLiteral("chatType")).toString();
    c.isGroup = (chatType != QLatin1String("oneOnOne"));

    QString title = obj.value(QStringLiteral("topic")).toString().trimmed();
    if (title.isEmpty()) {
        QStringList others;
        const QJsonArray members = obj.value(QStringLiteral("members")).toArray();
        for (const QJsonValue& mv : members) {
            const QJsonObject m = mv.toObject();
            const QString uid = m.value(QStringLiteral("userId")).toString();
            const QString name = m.value(QStringLiteral("displayName")).toString().trimmed();
            if (name.isEmpty()) continue;
            if (!m_myUserId.isEmpty() && uid == m_myUserId) continue;
            others.push_back(name);
        }
        if (!others.isEmpty()) {
            title = others.join(QStringLiteral(", "));
        }
    }
    if (title.isEmpty()) {
        title = c.isGroup ? QStringLiteral("Nhóm MS Teams") : QStringLiteral("Chat MS Teams");
    }
    c.title = title;
    c.subtitle = (chatType == QLatin1String("meeting"))
        ? QStringLiteral("Cuộc họp MS Teams")
        : (c.isGroup ? QStringLiteral("Nhóm MS Teams") : QStringLiteral("MS Teams"));

    const QJsonObject preview = obj.value(QStringLiteral("lastMessagePreview")).toObject();
    if (!preview.isEmpty()) {
        const QJsonObject body = preview.value(QStringLiteral("body")).toObject();
        const QString rawContent = body.value(QStringLiteral("content")).toString();
        c.lastMessage = body.value(QStringLiteral("contentType")).toString() == QLatin1String("html")
            ? stripHtml(rawContent)
            : rawContent.trimmed();
        c.lastTs = parseIsoTimestamp(preview.value(QStringLiteral("createdDateTime")).toString());
    }
    if (c.lastTs <= 0) {
        c.lastTs = parseIsoTimestamp(obj.value(QStringLiteral("lastUpdatedDateTime")).toString());
    }
    c.timestampStr = formatTimestamp(c.lastTs);
    return c;
}

MessengerMessage TeamsAdapter::parseGraphMessage(const QJsonObject& obj, const QString& fallbackConvId) const {
    MessengerMessage m;
    m.id = obj.value(QStringLiteral("id")).toString();
    m.conversationId = obj.value(QStringLiteral("chatId")).toString();
    if (m.conversationId.isEmpty()) m.conversationId = fallbackConvId;

    const QJsonObject fromObj = obj.value(QStringLiteral("from")).toObject();
    const QJsonObject fromUser = fromObj.value(QStringLiteral("user")).toObject();
    const QJsonObject fromApp = fromObj.value(QStringLiteral("application")).toObject();
    const QJsonObject fromDevice = fromObj.value(QStringLiteral("device")).toObject();
    m.senderId = fromUser.value(QStringLiteral("id")).toString();
    if (m.senderId.isEmpty()) m.senderId = fromApp.value(QStringLiteral("id")).toString();
    m.isMine = (!m_myUserId.isEmpty() && m.senderId == m_myUserId);
    QString resolvedName = fromUser.value(QStringLiteral("displayName")).toString().trimmed();
    if (resolvedName.isEmpty()) resolvedName = fromApp.value(QStringLiteral("displayName")).toString().trimmed();
    if (resolvedName.isEmpty()) resolvedName = fromDevice.value(QStringLiteral("displayName")).toString().trimmed();
    if (resolvedName.isEmpty()) {
        resolvedName = m.isMine
            ? (m_accountName.isEmpty() ? QStringLiteral("Bạn") : m_accountName)
            : QStringLiteral("MS Teams");
    }
    m.senderName = resolvedName;

    const QJsonObject body = obj.value(QStringLiteral("body")).toObject();
    const QString rawContent = body.value(QStringLiteral("content")).toString();
    m.text = body.value(QStringLiteral("contentType")).toString() == QLatin1String("html")
        ? stripHtml(rawContent)
        : rawContent.trimmed();

    const QJsonArray attachments = obj.value(QStringLiteral("attachments")).toArray();
    if (!attachments.isEmpty()) {
        const QJsonObject first = attachments.first().toObject();
        const QString name = first.value(QStringLiteral("name")).toString();
        if (!name.isEmpty()) {
            m.messageType = QStringLiteral("file");
            m.fileName = name;
            if (m.text.isEmpty()) m.text = QStringLiteral("[Tệp] ") + name;
        }
    }

    m.ts = parseIsoTimestamp(obj.value(QStringLiteral("createdDateTime")).toString());
    if (m.ts <= 0) m.ts = QDateTime::currentMSecsSinceEpoch();
    m.timeStr = formatTimestamp(m.ts);
    m.status = QStringLiteral("sent");
    return m;
}

} // namespace Zalos::Core::Platforms
