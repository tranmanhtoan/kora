#include "oauth_loopback.h"

#include "store_http.h"
#include "app_identity.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrlQuery>

#include <array>

namespace Zalos::Core::Backup {

namespace {

constexpr qint64 kMaxRequest = 16 * 1024;
constexpr int kExpiryMarginSeconds = 60;
constexpr auto kBase64Url = QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals;

using Fields = QList<std::pair<QByteArray, QString>>;

QByteArray randomText() {
    std::array<quint32, 8> words{};
    QRandomGenerator::system()->fillRange(words.data(), qsizetype(words.size()));
    return QByteArray(reinterpret_cast<const char*>(words.data()), qsizetype(sizeof words)).toBase64(kBase64Url);
}

QByteArray formEncode(const Fields& fields) {
    QByteArray out;
    for (const auto& [name, value] : fields) {
        if (!out.isEmpty()) out += '&';
        out += name + '=' + QUrl::toPercentEncoding(value);
    }
    return out;
}

StoreResult postForm(const QUrl& url, const QByteArray& proxy, const Fields& fields, const std::function<bool()>& cancelled,
                     QByteArray* reply) {
    QByteArray body = formEncode(fields);
    QBuffer buffer(&body);
    buffer.open(QIODevice::ReadOnly);
    WebRequest request;
    request.method = "POST";
    request.url = url.toEncoded();
    request.headers << "Content-Type: application/x-www-form-urlencoded";
    request.proxy = proxy;
    request.body = &buffer;
    request.bodySize = body.size();
    return retryStore({}, cancelled, [&](int*) {
        const WebResponse response = sendWeb(request, cancelled);
        if (!response.result.ok) return response.result;
        *reply = response.body;
        if (response.status / 100 == 2) return storeSuccess();
        const QString code = QStringLiteral("HTTP %1").arg(response.status);
        if (response.status == 429 || response.status >= 500) return storeFailure(StoreError::Other, code, true);
        const QString error = QJsonDocument::fromJson(response.body).object().value(QLatin1String("error")).toString();
        return storeFailure(StoreError::Auth, error.isEmpty() ? code : error);
    });
}

StoreResult requestTokens(const CloudApp& app, const QByteArray& proxy, Fields fields, const std::function<bool()>& cancelled,
                          CloudTokens* tokens) {
    fields.append({"client_id", app.clientId});
    if (!app.clientSecret.isEmpty()) fields.append({"client_secret", app.clientSecret});
    QByteArray reply;
    const StoreResult result = postForm(app.tokenUrl, proxy, fields, cancelled, &reply);
    if (!result.ok) return result;
    const QJsonObject json = QJsonDocument::fromJson(reply).object();
    tokens->access = json.value(QLatin1String("access_token")).toString();
    tokens->refresh = json.value(QLatin1String("refresh_token")).toString();
    tokens->idToken = json.value(QLatin1String("id_token")).toString();
    tokens->expiresIn = json.value(QLatin1String("expires_in")).toInt();
    if (tokens->access.isEmpty()) return storeFailure(StoreError::Other, QStringLiteral("InvalidResponse"));
    return result;
}

}

CloudApp googleApp(const QString& clientId, const QString& clientSecret) {
    return {clientId, clientSecret, QStringLiteral("https://www.googleapis.com/auth/drive.file"),
            QUrl(QStringLiteral("https://accounts.google.com/o/oauth2/v2/auth")),
            QUrl(QStringLiteral("https://oauth2.googleapis.com/token")),
            QUrl(QStringLiteral("https://www.googleapis.com"))};
}

CloudApp microsoftApp(const QString& clientId) {
    return {clientId, {}, QStringLiteral("openid profile Files.ReadWrite.AppFolder offline_access"),
            QUrl(QStringLiteral("https://login.microsoftonline.com/common/oauth2/v2.0/authorize")),
            QUrl(QStringLiteral("https://login.microsoftonline.com/common/oauth2/v2.0/token")),
            QUrl(QStringLiteral("https://graph.microsoft.com/v1.0"))};
}

StoreResult exchangeCode(const CloudApp& app, const QByteArray& proxy, const AuthCode& code,
                         const std::function<bool()>& cancelled, CloudTokens* tokens) {
    const StoreResult result = requestTokens(app, proxy,
                                             {{"grant_type", QStringLiteral("authorization_code")}, {"code", code.code},
                                              {"redirect_uri", code.redirectUri}, {"code_verifier", code.verifier}},
                                             cancelled, tokens);
    if (result.ok && tokens->refresh.isEmpty()) return storeFailure(StoreError::Other, QStringLiteral("InvalidResponse"));
    return result;
}

QString accountOfIdToken(const QString& idToken) {
    const QByteArray payload = QByteArray::fromBase64(idToken.section(QLatin1Char('.'), 1, 1).toLatin1(), kBase64Url);
    const QJsonObject claims = QJsonDocument::fromJson(payload).object();
    const QString name = claims.value(QLatin1String("preferred_username")).toString();
    return name.isEmpty() ? claims.value(QLatin1String("email")).toString() : name;
}

CloudSession::CloudSession(CloudApp app, QString refreshToken)
    : m_app(std::move(app)), m_refresh(std::move(refreshToken)) {}

void CloudSession::adopt(const CloudTokens& tokens) {
    m_access = tokens.access.toUtf8();
    m_expiry.setRemainingTime(qMax(0, tokens.expiresIn - kExpiryMarginSeconds) * 1000LL);
    if (!tokens.refresh.isEmpty()) m_refresh = tokens.refresh;
}

StoreResult CloudSession::accessToken(const QByteArray& proxy, const std::function<bool()>& cancelled, QByteArray* token) {
    if (m_access.isEmpty() || m_expiry.hasExpired()) {
        CloudTokens tokens;
        const StoreResult result = requestTokens(
            m_app, proxy, {{"grant_type", QStringLiteral("refresh_token")}, {"refresh_token", m_refresh}}, cancelled, &tokens);
        if (!result.ok) return result;
        const QString previous = m_refresh;
        adopt(tokens);
        if (m_refresh != previous && m_rotated) m_rotated(m_refresh);
    }
    *token = m_access;
    return storeSuccess();
}

OAuthLoopback::OAuthLoopback(CloudApp app, bool english, QObject* parent)
    : QObject(parent), m_app(std::move(app)), m_english(english), m_server(new QTcpServer(this)), m_timeout(this) {
    m_timeout.setSingleShot(true);
    connect(&m_timeout, &QTimer::timeout, this, [this]() { finish(Outcome::TimedOut); });
    connect(m_server, &QTcpServer::newConnection, this, &OAuthLoopback::accept);
}

void OAuthLoopback::start(const Browser& openBrowser, int timeoutMs) {
    if (!m_server->listen(QHostAddress::LocalHost, 0)) return finish(Outcome::Failed);
    m_code.redirectUri = QStringLiteral("http://127.0.0.1:%1").arg(m_server->serverPort());
    m_code.verifier = QString::fromLatin1(randomText());
    m_state = QString::fromLatin1(randomText());
    const QByteArray challenge =
        QCryptographicHash::hash(m_code.verifier.toLatin1(), QCryptographicHash::Sha256).toBase64(kBase64Url);
    const QByteArray url = m_app.authorizeUrl.toEncoded() + '?'
        + formEncode({{"client_id", m_app.clientId}, {"redirect_uri", m_code.redirectUri},
                      {"response_type", QStringLiteral("code")}, {"scope", m_app.scope}, {"state", m_state},
                      {"code_challenge", QString::fromLatin1(challenge)},
                      {"code_challenge_method", QStringLiteral("S256")}, {"prompt", QStringLiteral("select_account")}});
    m_timeout.start(timeoutMs);
    if (!openBrowser(QUrl::fromEncoded(url))) finish(Outcome::Failed);
}

void OAuthLoopback::accept() {
    while (QTcpSocket* socket = m_server->nextPendingConnection()) {
        connect(socket, &QTcpSocket::readyRead, this, [this, socket]() { read(socket); });
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    }
}

void OAuthLoopback::read(QTcpSocket* socket) {
    if (m_done) return;
    const QByteArray head = socket->peek(kMaxRequest);
    if (!head.contains("\r\n\r\n")) {
        if (head.size() >= kMaxRequest) socket->abort();
        return;
    }
    socket->readAll();
    const QList<QByteArray> start = head.left(head.indexOf('\r')).split(' ');
    const QUrl target = QUrl::fromEncoded(start.value(1));
    const QUrlQuery query(target);
    const auto value = [&query](const char* key) {
        return query.queryItemValue(QLatin1String(key), QUrl::FullyDecoded);
    };
    if (start.value(0) != "GET" || target.path() != QLatin1String("/") || value("state") != m_state) {
        respond(socket, "404 Not Found", "Trang này không dùng được.", "This page cannot be used.");
        return;
    }
    const QString error = value("error");
    m_code.code = value("code");
    if (!error.isEmpty() || m_code.code.isEmpty()) {
        respond(socket, "200 OK", "Chưa đăng nhập. Bạn có thể đóng trang này và quay lại Kora.",
                "Not signed in. You can close this page and return to Kora.");
        finish(error == QLatin1String("access_denied") ? Outcome::Denied : Outcome::Failed);
        return;
    }
    respond(socket, "200 OK", "Đã đăng nhập. Bạn có thể đóng trang này và quay lại Kora.",
            "Signed in. You can close this page and return to Kora.");
    finish(Outcome::Code);
}

void OAuthLoopback::respond(QTcpSocket* socket, const QByteArray& status, const char* vi, const char* en) const {
    const QByteArray page = QStringLiteral("<!doctype html><html><head><meta charset=\"utf-8\"><title>%1</title></head>"
                                           "<body style=\"font-family:sans-serif;text-align:center;margin-top:20vh\">"
                                           "<p>%2</p></body></html>")
                                .arg(QStringLiteral(ZALOS_APP_NAME), QString::fromUtf8(m_english ? en : vi).toHtmlEscaped())
                                .toUtf8();
    socket->write("HTTP/1.1 " + status
                  + "\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: "
                  + QByteArray::number(page.size()) + "\r\n\r\n" + page);
    socket->flush();
    socket->disconnectFromHost();
}

void OAuthLoopback::finish(Outcome outcome) {
    if (m_done) return;
    m_done = true;
    m_timeout.stop();
    m_server->close();
    emit finished(outcome);
}

}
