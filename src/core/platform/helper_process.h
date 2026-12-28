#pragma once

#include <QCborMap>
#include <QObject>
#include <QProcess>

#include <cstdio>
#include <optional>

namespace Zalos::Core::Platform {

class HelperChannel {
public:
    HelperChannel();

    std::optional<QCborMap> read();
    bool write(const QCborMap& message);

private:
    std::FILE* m_in{nullptr};
    std::FILE* m_out{nullptr};
};

class HelperProcess : public QObject {
    Q_OBJECT
public:
    explicit HelperProcess(const QString& kind, QObject* parent = nullptr);
    ~HelperProcess() override;

    void send(const QCborMap& message);
    void closeInput();
    void stop();
    void kill();
    void retire();

    static void setProgramForTesting(const QString& program);

signals:
    void received(const QCborMap& message);
    void finished();

private:
    void readFrames();

    QString m_kind;
    QProcess m_process;
    QByteArray m_buffer;
};

}
