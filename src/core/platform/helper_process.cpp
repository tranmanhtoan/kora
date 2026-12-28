#include "helper_process.h"

#include <QCborValue>
#include <QCoreApplication>
#include <QtEndian>

#ifdef Q_OS_WIN
#include <fcntl.h>
#include <io.h>
#else
#include <unistd.h>
#endif

namespace Zalos::Core::Platform {

namespace {

constexpr quint32 kMaxFrameBytes = 256u << 20;
constexpr int kHeaderBytes = 4;
constexpr int kStopTimeoutMs = 1500;

QString g_program;

QByteArray frame(const QCborMap& message) {
    const QByteArray body = message.toCborValue().toCbor();
    QByteArray bytes(kHeaderBytes, Qt::Uninitialized);
    qToLittleEndian(quint32(body.size()), bytes.data());
    return bytes + body;
}

}

HelperChannel::HelperChannel() : m_in(stdin) {
    std::fflush(stdout);
#ifdef Q_OS_WIN
    const int out = _dup(_fileno(stdout));
    _dup2(_fileno(stderr), _fileno(stdout));
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(out, _O_BINARY);
    m_out = _fdopen(out, "wb");
#else
    const int out = ::dup(STDOUT_FILENO);
    ::dup2(STDERR_FILENO, STDOUT_FILENO);
    m_out = ::fdopen(out, "wb");
#endif
}

std::optional<QCborMap> HelperChannel::read() {
    char header[kHeaderBytes];
    if (std::fread(header, 1, sizeof(header), m_in) != sizeof(header)) return std::nullopt;
    const quint32 size = qFromLittleEndian<quint32>(header);
    if (size > kMaxFrameBytes) return std::nullopt;
    QByteArray body(qsizetype(size), Qt::Uninitialized);
    if (std::fread(body.data(), 1, size, m_in) != size) return std::nullopt;
    return QCborValue::fromCbor(body).toMap();
}

bool HelperChannel::write(const QCborMap& message) {
    const QByteArray bytes = frame(message);
    return std::fwrite(bytes.constData(), 1, size_t(bytes.size()), m_out) == size_t(bytes.size()) && std::fflush(m_out) == 0;
}

HelperProcess::HelperProcess(const QString& kind, QObject* parent) : QObject(parent), m_kind(kind) {
    m_process.setProgram(g_program.isEmpty() ? QCoreApplication::applicationFilePath() : g_program);
    m_process.setArguments({QStringLiteral("--helper"), m_kind});
    m_process.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(&m_process, &QProcess::readyReadStandardOutput, this, &HelperProcess::readFrames);
    connect(&m_process, &QProcess::finished, this, &HelperProcess::finished);
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) emit finished();
    });
}

HelperProcess::~HelperProcess() {
    m_process.disconnect(this);
    stop();
}

void HelperProcess::send(const QCborMap& message) {
    if (m_process.state() == QProcess::NotRunning) {
        m_buffer.clear();
        m_process.start();
    }
    m_process.write(frame(message));
}

void HelperProcess::closeInput() {
    m_process.closeWriteChannel();
}

void HelperProcess::stop() {
    if (m_process.state() == QProcess::NotRunning) return;
    m_process.closeWriteChannel();
    if (!m_process.waitForFinished(kStopTimeoutMs)) {
        m_process.kill();
        m_process.waitForFinished(kStopTimeoutMs);
    }
}

void HelperProcess::kill() { m_process.kill(); }

void HelperProcess::retire() {
    disconnect();
    if (m_process.state() == QProcess::NotRunning) {
        deleteLater();
        return;
    }
    connect(&m_process, &QProcess::finished, this, &QObject::deleteLater);
    m_process.closeWriteChannel();
}

void HelperProcess::setProgramForTesting(const QString& program) { g_program = program; }

void HelperProcess::readFrames() {
    m_buffer += m_process.readAllStandardOutput();
    while (m_buffer.size() >= kHeaderBytes) {
        const quint32 size = qFromLittleEndian<quint32>(m_buffer.constData());
        if (size > kMaxFrameBytes) {
            m_process.kill();
            return;
        }
        if (m_buffer.size() - kHeaderBytes < qsizetype(size)) return;
        const QCborMap message = QCborValue::fromCbor(m_buffer.mid(kHeaderBytes, size)).toMap();
        m_buffer.remove(0, kHeaderBytes + size);
        emit received(message);
    }
}

}
