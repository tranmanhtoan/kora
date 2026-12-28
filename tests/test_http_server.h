#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QMutex>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QUrl>

#include <atomic>
#include <functional>
#include <memory>

namespace TestSupport {

struct HttpRequest {
    QByteArray method;
    QByteArray target;
    QHash<QByteArray, QByteArray> headers;
    QByteArray body;
};

struct HttpReply {
    int status{200};
    QByteArray body;
    QByteArray extraHeader;
    qint64 declaredLength{-1};
    bool stall{false};
    bool drop{false};
};

class HttpServer {
public:
    using Handler = std::function<HttpReply(const HttpRequest&, int index)>;

    explicit HttpServer(Handler handler)
        : m_handler(std::move(handler)) {
        std::atomic<int> port{0};
        m_thread.reset(QThread::create([this, &port]() {
            QTcpServer server;
            port = server.listen(QHostAddress::LocalHost, 0) ? int(server.serverPort()) : -1;
            while (!m_stop && server.isListening()) {
                if (!server.waitForNewConnection(20)) continue;
                const std::unique_ptr<QTcpSocket> socket(server.nextPendingConnection());
                serve(*socket);
            }
        }));
        m_thread->start();
        while (port == 0) QThread::msleep(1);
        m_port = port;
    }

    ~HttpServer() {
        m_stop = true;
        m_thread->wait();
    }

    QUrl url() const { return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(m_port)); }

    QList<HttpRequest> requests() {
        QMutexLocker lock(&m_mutex);
        return m_requests;
    }

    int count() { return int(requests().size()); }

private:
    bool readMore(QTcpSocket& socket, QByteArray& buffer) {
        while (!m_stop) {
            if (socket.waitForReadyRead(20) || socket.bytesAvailable() > 0) {
                buffer += socket.readAll();
                return true;
            }
            if (socket.state() != QAbstractSocket::ConnectedState) return false;
        }
        return false;
    }

    void serve(QTcpSocket& socket) {
        QByteArray buffer;
        qsizetype end = -1;
        while ((end = buffer.indexOf("\r\n\r\n")) < 0) {
            if (!readMore(socket, buffer)) return;
            if (buffer.startsWith('\x16')) {
                socket.write("HTTP/1.1 400 X\r\n\r\n");
                socket.waitForBytesWritten(1000);
                return;
            }
        }
        HttpRequest request;
        const QList<QByteArray> lines = buffer.left(end).split('\n');
        const QList<QByteArray> start = lines.first().trimmed().split(' ');
        request.method = start.value(0);
        request.target = start.value(1);
        for (const QByteArray& line : lines.mid(1)) {
            const qsizetype colon = line.indexOf(':');
            request.headers.insert(line.left(colon).toLower(), line.mid(colon + 1).trimmed());
        }
        if (request.headers.value("expect") == "100-continue") {
            socket.write("HTTP/1.1 100 Continue\r\n\r\n");
            socket.waitForBytesWritten(1000);
        }
        request.body = buffer.mid(end + 4);
        while (request.body.size() < request.headers.value("content-length").toLongLong()) {
            if (!readMore(socket, request.body)) return;
        }
        int index = 0;
        {
            QMutexLocker lock(&m_mutex);
            index = int(m_requests.size());
            m_requests << request;
        }
        const HttpReply reply = m_handler(request, index);
        if (reply.drop) {
            socket.abort();
            return;
        }
        const qint64 length = reply.declaredLength >= 0 ? reply.declaredLength : reply.body.size();
        socket.write("HTTP/1.1 " + QByteArray::number(reply.status) + " X\r\nConnection: close\r\nContent-Length: "
                     + QByteArray::number(length) + "\r\n" + reply.extraHeader + "\r\n" + reply.body);
        while (socket.bytesToWrite() > 0 && socket.waitForBytesWritten(1000)) {
        }
        while (reply.stall && !m_stop && socket.state() == QAbstractSocket::ConnectedState) socket.waitForReadyRead(20);
        socket.disconnectFromHost();
        if (socket.state() != QAbstractSocket::UnconnectedState) socket.waitForDisconnected(1000);
    }

    Handler m_handler;
    std::unique_ptr<QThread> m_thread;
    QMutex m_mutex;
    QList<HttpRequest> m_requests;
    std::atomic<bool> m_stop{false};
    int m_port{0};
};

}
