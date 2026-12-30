#include "sidecar_protocol.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QStandardPaths>

namespace Zalos::Core::Platforms {

SidecarBridge::SidecarBridge(QObject* parent)
    : QObject(parent) {}

SidecarBridge::~SidecarBridge() {
    stop();
}

bool SidecarBridge::isRunning() const {
    return m_process && m_process->state() != QProcess::NotRunning;
}

bool SidecarBridge::start(const QString& programPath, const QStringList& arguments, const QString& workingDir) {
    stop();
    if (programPath.isEmpty() || !QFileInfo::exists(programPath)) {
        return false;
    }

    m_programPath = programPath;
    m_stdoutBuffer.clear();
    m_stderrBuffer.clear();

    m_process = new QProcess(this);
    m_process->setProgram(programPath);
    m_process->setArguments(arguments);
    if (!workingDir.isEmpty()) {
        m_process->setWorkingDirectory(workingDir);
    }

    connect(m_process, &QProcess::readyReadStandardOutput, this, &SidecarBridge::handleStdout);
    connect(m_process, &QProcess::readyReadStandardError, this, &SidecarBridge::handleStderr);
    connect(m_process, &QProcess::finished, this, &SidecarBridge::handleFinished);
    connect(m_process, &QProcess::errorOccurred, this, &SidecarBridge::handleError);

    m_process->start(QIODevice::ReadWrite);
    if (!m_process->waitForStarted(3000)) {
        const QString err = m_process->errorString();
        m_process->deleteLater();
        m_process = nullptr;
        emit stopped(-1, err);
        return false;
    }

    emit started();
    return true;
}

void SidecarBridge::stop() {
    if (!m_process) return;
    QProcess* proc = m_process;
    m_process = nullptr;
    proc->disconnect(this);
    if (proc->state() != QProcess::NotRunning) {
        proc->closeWriteChannel();
        if (!proc->waitForFinished(1500)) {
            proc->terminate();
            if (!proc->waitForFinished(1000)) {
                proc->kill();
                proc->waitForFinished(500);
            }
        }
    }
    proc->deleteLater();
    failAllPending(QStringLiteral("Bridge stopped"));
}

int SidecarBridge::call(const QString& method, const QJsonObject& params, ResponseCallback cb) {
    if (!isRunning()) {
        if (cb) cb({}, QStringLiteral("Bridge process is not running"));
        return -1;
    }

    const int id = m_nextId++;
    if (cb) {
        m_pending.insert(id, std::move(cb));
    }

    QJsonObject req;
    req.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    req.insert(QStringLiteral("id"), id);
    req.insert(QStringLiteral("method"), method);
    req.insert(QStringLiteral("params"), params);

    QByteArray line = QJsonDocument(req).toJson(QJsonDocument::Compact);
    line.append('\n');
    m_process->write(line);
    return id;
}

void SidecarBridge::handleStdout() {
    if (!m_process) return;
    constexpr qsizetype kMaxBufferBytes = 16 * 1024 * 1024;
    m_stdoutBuffer.append(m_process->readAllStandardOutput());
    if (m_stdoutBuffer.size() > kMaxBufferBytes) {
        m_stdoutBuffer.clear();
        stop();
        emit stopped(-1, QStringLiteral("Sidecar stdout buffer exceeded limit"));
        return;
    }

    while (true) {
        const qsizetype nl = m_stdoutBuffer.indexOf('\n');
        if (nl < 0) break;
        const QByteArray rawLine = m_stdoutBuffer.left(nl).trimmed();
        m_stdoutBuffer.remove(0, nl + 1);
        if (rawLine.isEmpty()) continue;

        QJsonParseError err{};
        const QJsonDocument doc = QJsonDocument::fromJson(rawLine, &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) continue;
        const QJsonObject obj = doc.object();

        if (obj.contains(QStringLiteral("id")) && !obj.contains(QStringLiteral("method"))) {
            const int id = obj.value(QStringLiteral("id")).toInt(-1);
            const auto cb = m_pending.take(id);
            if (cb) {
                if (obj.contains(QStringLiteral("error")) && obj.value(QStringLiteral("error")).isObject()) {
                    const QString msg = obj.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString();
                    cb({}, msg.isEmpty() ? QStringLiteral("RPC error") : msg);
                } else {
                    cb(obj.value(QStringLiteral("result")).toObject(), QString());
                }
            }
        } else if (obj.contains(QStringLiteral("method"))) {
            const QString eventName = obj.value(QStringLiteral("method")).toString();
            const QJsonObject params = obj.value(QStringLiteral("params")).toObject();
            if (!eventName.isEmpty()) {
                emit eventReceived(eventName, params);
            }
        }
    }
}

void SidecarBridge::handleStderr() {
    if (!m_process) return;
    m_stderrBuffer.append(m_process->readAllStandardError());
    while (true) {
        const qsizetype nl = m_stderrBuffer.indexOf('\n');
        if (nl < 0) break;
        const QString line = QString::fromUtf8(m_stderrBuffer.left(nl).trimmed());
        m_stderrBuffer.remove(0, nl + 1);
        if (!line.isEmpty()) emit stderrMessage(line);
    }
}

void SidecarBridge::handleFinished(int exitCode, QProcess::ExitStatus status) {
    const QString reason = status == QProcess::CrashExit
        ? QStringLiteral("Bridge crashed (exit %1)").arg(exitCode)
        : QStringLiteral("Bridge exited (code %1)").arg(exitCode);
    if (m_process) {
        m_process->deleteLater();
        m_process = nullptr;
    }
    failAllPending(reason);
    emit stopped(exitCode, reason);
}

void SidecarBridge::handleError(QProcess::ProcessError error) {
    if (error == QProcess::FailedToStart && m_process) {
        failAllPending(m_process->errorString());
    }
}

void SidecarBridge::failAllPending(const QString& reason) {
    const auto callbacks = m_pending;
    m_pending.clear();
    for (auto it = callbacks.constBegin(); it != callbacks.constEnd(); ++it) {
        if (it.value()) it.value()({}, reason);
    }
}

QString SidecarBridge::findSidecarBinary(const QString& binaryBaseName, const QString& userOverride) {
    if (!userOverride.isEmpty()) {
        const QFileInfo custom(userOverride);
        if (custom.isFile() && custom.isExecutable()
#ifdef Q_OS_WIN
            && custom.suffix().compare(QLatin1String("exe"), Qt::CaseInsensitive) == 0
#endif
        ) return custom.absoluteFilePath();
    }

#ifdef Q_OS_WIN
    const QString exeName = binaryBaseName.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive)
        ? binaryBaseName
        : binaryBaseName + QStringLiteral(".exe");
#else
    const QString exeName = binaryBaseName;
#endif

    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir(appDir).filePath(QStringLiteral("bridges/%1").arg(exeName)),
        QDir(appDir).filePath(exeName),
#ifndef Q_OS_WIN
        QDir(appDir).filePath(QStringLiteral("../Helpers/%1").arg(exeName)),
        QDir(appDir).filePath(QStringLiteral("../Resources/bridges/%1").arg(exeName)),
        QDir(appDir).filePath(QStringLiteral("../bridges/whatsapp/%1").arg(exeName)),
        QDir(appDir).filePath(QStringLiteral("../bridges/line/%1").arg(exeName)),
#endif
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
            .filePath(QStringLiteral("bridges/%1").arg(exeName)),
    };

    for (const QString& candidate : candidates) {
        const QFileInfo fi(candidate);
        if (fi.exists() && fi.isFile() && fi.isExecutable()) {
            return fi.canonicalFilePath();
        }
    }

    const QString inPath = QStandardPaths::findExecutable(exeName);
    if (!inPath.isEmpty()) return inPath;

    return QString();
}

} // namespace Zalos::Core::Platforms
