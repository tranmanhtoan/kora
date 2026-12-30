#include "mcp_stdio_bridge.h"

#include "app_identity.h"
#include "mcp_server.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>

#include <iostream>
#include <string>

namespace Zalos::Core::Mcp {

int runStdioBridge(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    Zalos::Core::applyAppIdentity();

    const int port = McpServerController::loadStoredPort();
    const QString token = McpServerController::loadStoredToken();
    const QUrl endpoint(QStringLiteral("http://127.0.0.1:%1/mcp").arg(port));

    QNetworkAccessManager nam;
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty()) continue;
        const QByteArray payload(line.data(), static_cast<qsizetype>(line.size()));

        QNetworkRequest req(endpoint);
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        if (!token.isEmpty()) {
            req.setRawHeader("Authorization", QByteArray("Bearer ") + token.toUtf8());
        }

        QEventLoop loop;
        QTimer timeout;
        timeout.setSingleShot(true);
        timeout.setInterval(65000); // > 60s Human-in-the-Loop approval window

        QNetworkReply* reply = nam.post(req, payload);
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
        timeout.start();
        loop.exec();

        if (!reply->isFinished()) {
            reply->abort();
            reply->deleteLater();
            std::cout << "{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32000,\"message\":\"Timed out waiting for Noza MCP server\"}}\n"
                      << std::flush;
            continue;
        }

        const QByteArray resp = reply->readAll();
        const auto err = reply->error();
        const QString errMsg = reply->errorString();
        reply->deleteLater();

        if (err != QNetworkReply::NoError && resp.isEmpty()) {
            QJsonObject errObj;
            errObj[QStringLiteral("code")] = -32001;
            errObj[QStringLiteral("message")] = QStringLiteral("Cannot reach Noza local MCP server (is Noza running with MCP enabled?): ") + errMsg;
            QJsonObject env;
            env[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
            env[QStringLiteral("id")] = QJsonValue::Null;
            env[QStringLiteral("error")] = errObj;
            std::cout << QJsonDocument(env).toJson(QJsonDocument::Compact).toStdString() << "\n" << std::flush;
            continue;
        }

        std::cout << resp.trimmed().toStdString() << "\n" << std::flush;
    }

    return 0;
}

} // namespace Zalos::Core::Mcp
