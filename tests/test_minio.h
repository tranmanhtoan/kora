#pragma once

#include "backup/s3_store.h"
#include "network/curl_runtime.h"

#include <QCryptographicHash>
#include <QDeadlineTimer>
#include <QProcess>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QThread>

#ifdef Q_OS_LINUX
#include <csignal>
#include <sys/prctl.h>
#endif

namespace TestSupport {

class MinioServer {
public:
    ~MinioServer() {
        if (m_process.state() == QProcess::NotRunning) return;
        m_process.kill();
        m_process.waitForFinished();
    }

    static QString binary() {
        const QString configured = qEnvironmentVariable("ZALOS_MINIO");
        return configured.isEmpty() ? QStandardPaths::findExecutable("minio") : configured;
    }

    QString start() {
        namespace Curl = Zalos::Core::Network::Curl;
        if (!m_data.isValid()) return "no data directory";
        m_user = "u" + randomHex();
        m_password = "p" + randomHex() + randomHex();
        m_port = freePort();
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert("MINIO_ROOT_USER", m_user);
        environment.insert("MINIO_ROOT_PASSWORD", m_password);
        environment.insert("MINIO_DOMAIN", "localhost");
        environment.insert("MINIO_BROWSER", "off");
        environment.insert("MINIO_UPDATE", "off");
        m_process.setProcessEnvironment(environment);
        m_process.setStandardOutputFile(QProcess::nullDevice());
        m_process.setStandardErrorFile(QProcess::nullDevice());
#ifdef Q_OS_LINUX
        m_process.setChildProcessModifier([]() { prctl(PR_SET_PDEATHSIG, SIGKILL); });
#endif
        m_process.start(binary(), {"server", m_data.path(), "--quiet", "--address", "127.0.0.1:" + QString::number(m_port),
                                   "--console-address", "127.0.0.1:" + QString::number(freePort())});
        if (!m_process.waitForStarted()) return "MinIO did not start";

        Curl::Transfer health;
        health.url = "http://127.0.0.1:" + QByteArray::number(m_port) + "/minio/health/ready";
        health.direct = true;
        const QDeadlineTimer deadline(30000);
        while (Curl::perform(health, {}).httpStatus != 200) {
            if (deadline.hasExpired() || m_process.state() != QProcess::Running) return "MinIO did not start";
            QThread::msleep(100);
        }
        const QDeadlineTimer ready(30000);
        while (signedPut("/backup", {}) != 200) {
            if (ready.hasExpired()) return "could not create the bucket";
            QThread::msleep(200);
        }
        return {};
    }

    Zalos::Core::Backup::S3Config config(const QString& bucket) const {
        Zalos::Core::Backup::S3Config out;
        out.endpoint = QUrl(QStringLiteral("http://127.0.0.1:%1").arg(m_port));
        out.bucket = bucket;
        out.accessKey = m_user;
        out.secretKey = m_password;
        out.allowPlainHttp = true;
        return out;
    }

    int signedPut(const QByteArray& path, const QByteArray& body) {
        namespace Curl = Zalos::Core::Network::Curl;
        Curl::Transfer transfer;
        transfer.url = "http://127.0.0.1:" + QByteArray::number(m_port) + path;
        transfer.direct = true;
        transfer.awsSigV4 = "aws:amz:us-east-1:s3";
        transfer.userPassword = (m_user + ':' + m_password).toUtf8();
        transfer.uploadSize = body.size();
        transfer.headers << "x-amz-content-sha256: " + QCryptographicHash::hash(body, QCryptographicHash::Sha256).toHex();
        qsizetype sent = 0;
        Curl::Callbacks callbacks;
        callbacks.read = [&body, &sent](char* data, qint64 capacity) {
            const qsizetype size = qMin<qsizetype>(capacity, body.size() - sent);
            memcpy(data, body.constData() + sent, size_t(size));
            sent += size;
            return qint64(size);
        };
        return Curl::perform(transfer, callbacks).httpStatus;
    }

private:
    static quint16 freePort() {
        QTcpServer server;
        server.listen(QHostAddress::LocalHost, 0);
        return server.serverPort();
    }

    static QString randomHex() {
        return QString::number(QRandomGenerator::system()->generate64(), 16);
    }

    QTemporaryDir m_data;
    QProcess m_process;
    QString m_user;
    QString m_password;
    quint16 m_port{0};
};

}
