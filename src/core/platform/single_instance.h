#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <memory>

class QLocalServer;
class QLockFile;

namespace Zalos::Core::Platform {

class SingleInstance : public QObject {
    Q_OBJECT
public:
    explicit SingleInstance(const QString& id, const QString& runtimeDir = QString(), QObject* parent = nullptr);
    ~SingleInstance() override;

    bool start(const QStringList& openUrls = {});
    void release();
    void ask(const QByteArray& request) const;
    std::unique_ptr<QLockFile> lockIfClosed(int timeoutMs) const;
    bool isPrimary() const { return m_primary; }

    static QString defaultId();
    QString lockPath() const { return m_lockPath; }
    QString socketPath() const { return m_socketPath; }

signals:
    void activationRequested(const QString& activationToken);
    void openRequested(const QString& url);
    void quitRequested();
    void leaveRequested();

private:
    bool notifyPrimary(const QStringList& openUrls);
    void listen();

    QString m_serverName;
    QString m_lockPath;
    QString m_socketPath;
    std::unique_ptr<QLockFile> m_lock;
    QLocalServer* m_server{nullptr};
    bool m_primary{false};
};

}
