#include "single_instance.h"
#include "app_identity.h"

#include <QCryptographicHash>
#include <QDir>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QStandardPaths>
#include <QUrl>

#include <memory>

#ifdef Q_OS_WIN
#include <windows.h>
#include <sddl.h>
#else
#include <unistd.h>
#endif

namespace Zalos::Core::Platform {

namespace {

constexpr int kConnectTimeoutMs = 1500;
constexpr int kMaxOpenUrls = 8;
constexpr qint64 kMaxLineBytes = 8192;

QString userKey() {
#ifdef Q_OS_WIN
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return {};
    alignas(TOKEN_USER) unsigned char buffer[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
    DWORD size = 0;
    const bool read = GetTokenInformation(token, TokenUser, buffer, sizeof(buffer), &size);
    CloseHandle(token);
    wchar_t* text = nullptr;
    if (!read || !ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buffer)->User.Sid, &text)) return {};
    const QString sid = QString::fromWCharArray(text);
    LocalFree(text);
    return sid;
#else
    return QString::number(getuid());
#endif
}

}

SingleInstance::SingleInstance(const QString& id, const QString& runtimeDir, QObject* parent) : QObject(parent) {
    const QByteArray hash = QCryptographicHash::hash(id.toUtf8(), QCryptographicHash::Sha256).toHex().left(16);
    m_serverName = QStringLiteral(ZALOS_APP_SLUG "-%1-%2").arg(userKey(), QString::fromLatin1(hash));
    QString dir = runtimeDir;
#ifndef Q_OS_WIN
    if (dir.isEmpty()) dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
#endif
    if (dir.isEmpty()) dir = QDir::tempPath();
    m_lockPath = dir + QLatin1Char('/') + m_serverName + QStringLiteral(".lock");
#ifdef Q_OS_WIN
    const QByteArray dirHash = QCryptographicHash::hash(dir.toUtf8(), QCryptographicHash::Sha256).toHex().left(8);
    m_socketPath = m_serverName + QLatin1Char('-') + QString::fromLatin1(dirHash);
#else
    m_socketPath = dir + QLatin1Char('/') + m_serverName + QStringLiteral(".sock");
#endif
}

SingleInstance::~SingleInstance() { release(); }

QString SingleInstance::defaultId() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

bool SingleInstance::start(const QStringList& openUrls) {
    m_lock = std::make_unique<QLockFile>(m_lockPath);
    m_lock->setStaleLockTime(0);
    if (!m_lock->tryLock(0)) {
        if (notifyPrimary(openUrls)) {
            m_lock.reset();
            return false;
        }
        m_lock->removeStaleLockFile();
        if (!m_lock->tryLock(0)) {
            m_lock.reset();
            return false;
        }
    }
    m_primary = true;
    listen();
    return true;
}

void SingleInstance::release() {
    if (m_server) {
        m_server->close();
        delete m_server;
        m_server = nullptr;
    }
    if (m_lock) {
        m_lock->unlock();
        m_lock.reset();
    }
    m_primary = false;
}

void SingleInstance::ask(const QByteArray& request) const {
    QLocalSocket socket;
    socket.connectToServer(m_socketPath);
    if (!socket.waitForConnected(kConnectTimeoutMs)) return;
    socket.write(request + '\n');
    socket.flush();
    socket.waitForBytesWritten(kConnectTimeoutMs);
    socket.disconnectFromServer();
}

std::unique_ptr<QLockFile> SingleInstance::lockIfClosed(int timeoutMs) const {
    auto lock = std::make_unique<QLockFile>(m_lockPath);
    lock->setStaleLockTime(0);
    if (!lock->tryLock(timeoutMs)) return nullptr;
    return lock;
}

bool SingleInstance::notifyPrimary(const QStringList& openUrls) {
    QLocalSocket socket;
    socket.connectToServer(m_socketPath);
    if (!socket.waitForConnected(kConnectTimeoutMs)) return false;
#ifdef Q_OS_WIN
    qint64 primaryPid = 0;
    if (m_lock->getLockInfo(&primaryPid, nullptr, nullptr)) AllowSetForegroundWindow(DWORD(primaryPid));
#endif
    const QByteArray token = qgetenv("XDG_ACTIVATION_TOKEN");
    QByteArray payload = "activate " + token + '\n';
    for (const QString& url : openUrls.mid(0, kMaxOpenUrls)) {
        const QByteArray encoded = QUrl::toPercentEncoding(url);
        if (!encoded.isEmpty() && encoded.size() < kMaxLineBytes) payload += "open " + encoded + '\n';
    }
    payload += "end\n";
    socket.write(payload);
    socket.flush();
    socket.waitForBytesWritten(kConnectTimeoutMs);
    socket.waitForReadyRead(kConnectTimeoutMs);
    socket.disconnectFromServer();
    return true;
}

void SingleInstance::listen() {
    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    if (!m_server->listen(m_socketPath)) {
        QLocalServer::removeServer(m_socketPath);
        m_server->listen(m_socketPath);
    }
    connect(m_server, &QLocalServer::newConnection, this, [this]() {
        while (QLocalSocket* client = m_server->nextPendingConnection()) {
            connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
            auto opened = std::make_shared<int>(0);
            connect(client, &QLocalSocket::readyRead, client, [this, client, opened]() {
                while (client->canReadLine()) {
                    const QByteArray line = client->readLine(kMaxLineBytes).trimmed();
                    if (line == "activate" || line.startsWith("activate ")) {
                        emit activationRequested(QString::fromUtf8(line.mid(9)));
                    } else if (line.startsWith("open ") && *opened < kMaxOpenUrls) {
                        ++*opened;
                        const QString url = QUrl::fromPercentEncoding(line.mid(5));
                        if (!url.isEmpty()) emit openRequested(url);
                    } else if (line == "quit") {
                        emit quitRequested();
                    } else if (line == "leave") {
                        emit leaveRequested();
                    } else if (line == "end") {
                        client->write("ok\n");
                        client->flush();
                    }
                }
                if (client->bytesAvailable() > kMaxLineBytes) client->abort();
            });
        }
    });
}

}
