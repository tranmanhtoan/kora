#pragma once

#include "blob_store.h"

#include <QByteArray>
#include <QDeadlineTimer>
#include <QObject>
#include <QTimer>
#include <QUrl>

#include <functional>

class QTcpServer;
class QTcpSocket;

namespace Zalos::Core::Backup {

struct CloudApp {
    QString clientId;
    QString clientSecret;
    QString scope;
    QUrl authorizeUrl;
    QUrl tokenUrl;
    QUrl apiUrl;
};

CloudApp googleApp(const QString& clientId, const QString& clientSecret);
CloudApp microsoftApp(const QString& clientId);

struct CloudTokens {
    QString access;
    QString refresh;
    QString idToken;
    int expiresIn{0};
};

struct AuthCode {
    QString code;
    QString redirectUri;
    QString verifier;
};

StoreResult exchangeCode(const CloudApp& app, const QByteArray& proxy, const AuthCode& code,
                         const std::function<bool()>& cancelled, CloudTokens* tokens);
QString accountOfIdToken(const QString& idToken);

class CloudSession {
public:
    CloudSession(CloudApp app, QString refreshToken);

    const CloudApp& app() const { return m_app; }
    const QString& refreshToken() const { return m_refresh; }
    void adopt(const CloudTokens& tokens);
    void dropAccessToken() { m_access.clear(); }
    void setRotationHandler(std::function<void(const QString&)> rotated) { m_rotated = std::move(rotated); }
    StoreResult accessToken(const QByteArray& proxy, const std::function<bool()>& cancelled, QByteArray* token);

private:
    CloudApp m_app;
    QString m_refresh;
    QByteArray m_access;
    QDeadlineTimer m_expiry;
    std::function<void(const QString&)> m_rotated;
};

class OAuthLoopback : public QObject {
    Q_OBJECT

public:
    enum class Outcome { Code, Denied, TimedOut, Cancelled, Failed };
    Q_ENUM(Outcome)

    using Browser = std::function<bool(const QUrl& url)>;

    OAuthLoopback(CloudApp app, bool english, QObject* parent = nullptr);

    void start(const Browser& openBrowser, int timeoutMs);
    void cancel() { finish(Outcome::Cancelled); }
    const AuthCode& authCode() const { return m_code; }

signals:
    void finished(Zalos::Core::Backup::OAuthLoopback::Outcome outcome);

private:
    void accept();
    void read(QTcpSocket* socket);
    void respond(QTcpSocket* socket, const QByteArray& status, const char* vi, const char* en) const;
    void finish(Outcome outcome);

    CloudApp m_app;
    bool m_english;
    QTcpServer* m_server;
    QTimer m_timeout;
    QString m_state;
    AuthCode m_code;
    bool m_done{false};
};

}
