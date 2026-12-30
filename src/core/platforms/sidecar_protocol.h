#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>

#include <functional>

namespace Zalos::Core::Platforms {

// Lightweight newline-delimited JSON-RPC 2.0 IPC bridge over QProcess stdin/stdout.
// Used by sidecar messenger bridges (e.g. Go whatsmeow for WhatsApp, LINE bridge).
class SidecarBridge : public QObject {
    Q_OBJECT

public:
    using ResponseCallback = std::function<void(const QJsonObject& result, const QString& error)>;

    explicit SidecarBridge(QObject* parent = nullptr);
    ~SidecarBridge() override;

    bool isRunning() const;
    QString programPath() const { return m_programPath; }

    bool start(const QString& programPath, const QStringList& arguments = {},
               const QString& workingDir = QString());
    void stop();

    int call(const QString& method, const QJsonObject& params = {}, ResponseCallback cb = nullptr);

    static QString findSidecarBinary(const QString& binaryBaseName, const QString& userOverride = QString());

signals:
    void started();
    void stopped(int exitCode, const QString& reason);
    void eventReceived(const QString& eventName, const QJsonObject& params);
    void stderrMessage(const QString& line);

private:
    void handleStdout();
    void handleStderr();
    void handleFinished(int exitCode, QProcess::ExitStatus status);
    void handleError(QProcess::ProcessError error);
    void failAllPending(const QString& reason);

    QProcess* m_process{nullptr};
    QString m_programPath;
    QByteArray m_stdoutBuffer;
    QByteArray m_stderrBuffer;
    int m_nextId{1};
    QHash<int, ResponseCallback> m_pending;
};

} // namespace Zalos::Core::Platforms
