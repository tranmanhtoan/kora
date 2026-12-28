#include "ocr_reader.h"

#include "ocr_runtime.h"
#include "platform/helper_process.h"

#include <QCoreApplication>
#include <QPointer>

#include <utility>

namespace Zalos::Core::Ocr {

namespace {

constexpr int kIdleMs = 30000;

}

Reader::Reader(QObject* parent) : QObject(parent) {
    m_idle.setSingleShot(true);
    m_idle.setInterval(kIdleMs);
    connect(&m_idle, &QTimer::timeout, this, [this] { dropHelper(false); });
}

Reader* Reader::shared() {
    static QPointer<Reader> reader;
    if (!reader) reader = new Reader(QCoreApplication::instance());
    return reader;
}

bool Reader::isSupported() {
    static const bool supported = runtimeAvailable() && !modelDirectory().isEmpty();
    return supported;
}

int Reader::read(const QImage& picture, Done done) {
    const QImage sent = picture.convertToFormat(picture.hasAlphaChannel() ? QImage::Format_ARGB32
                                                                           : QImage::Format_BGR888);
    return enqueue({{QStringLiteral("width"), sent.width()},
                    {QStringLiteral("height"), sent.height()},
                    {QStringLiteral("stride"), qint64(sent.bytesPerLine())},
                    {QStringLiteral("format"), int(sent.format())},
                    {QStringLiteral("pixels"),
                     QByteArray(reinterpret_cast<const char*>(sent.constBits()), sent.sizeInBytes())}},
                   std::move(done));
}

int Reader::readFile(const QString& path, Done done) {
    return enqueue({{QStringLiteral("path"), path}}, std::move(done));
}

void Reader::cancel(int id) {
    if (m_running && m_jobs.first().id == id) {
        m_jobs.removeFirst();
        m_running = false;
        dropHelper(true);
        start();
        return;
    }
    m_jobs.removeIf([id](const Job& job) { return job.id == id; });
}

int Reader::enqueue(QCborMap request, Done done) {
    const int id = ++m_lastId;
    request[QStringLiteral("id")] = id;
    m_jobs.append({id, request, std::move(done)});
    if (!m_running) start();
    return id;
}

void Reader::start() {
    if (m_jobs.isEmpty()) {
        if (m_helper) m_idle.start();
        return;
    }
    m_idle.stop();
    if (!m_helper) {
        auto* const helper = new Platform::HelperProcess(QStringLiteral("ocr"), this);
        connect(helper, &Platform::HelperProcess::received, this, &Reader::receive);
        connect(helper, &Platform::HelperProcess::finished, this, [this, helper] {
            if (m_helper != helper) return;
            dropHelper(false);
            if (m_running) finish({}, QStringLiteral("failed"));
        }, Qt::QueuedConnection);
        m_helper = helper;
    }
    m_running = true;
    m_helper->send(m_jobs.first().request);
}

void Reader::receive(const QCborMap& message) {
    if (!m_running || message[QStringLiteral("id")].toInteger() != m_jobs.first().id) return;
    const QString error = message[QStringLiteral("error")].toString();
    finish(error.isEmpty() ? pageFromCbor(message[QStringLiteral("page")].toMap()) : Page{}, error);
}

void Reader::finish(const Page& page, const QString& error) {
    const Job job = m_jobs.takeFirst();
    m_running = false;
    job.done(page, error);
    if (!m_running) start();
}

void Reader::dropHelper(bool kill) {
    m_idle.stop();
    Platform::HelperProcess* const helper = std::exchange(m_helper, nullptr);
    if (!helper) return;
    if (kill) helper->kill();
    helper->retire();
}

}
