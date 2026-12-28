#include "pdf_opener.h"

#include "network/background_job.h"

#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include <utility>

namespace Zalos::Core::Pdf {

namespace {

constexpr qint64 kMaxViewedBytes = 300LL << 20;
constexpr qint64 kCopyChunkBytes = 1 << 20;

}

PdfOpener::PdfOpener(QObject* parent) : QObject(parent) { s_instance = this; }

PdfOpener::~PdfOpener() {
    if (s_instance == this) s_instance = nullptr;
}

bool PdfOpener::offer(const QString& path, const QString& title) {
    if (!s_instance) return false;
    const QString other = std::exchange(s_instance->m_otherApp, {});
    if (!other.isEmpty() && (other == path || other == title)) return false;
    const QFileInfo info(path);
    if (info.suffix().compare(QLatin1String("pdf"), Qt::CaseInsensitive) != 0 || !info.isFile() || info.size() > kMaxViewedBytes)
        return false;
    s_instance->m_path = path;
    s_instance->m_name = title.isEmpty() ? info.fileName() : title;
    emit s_instance->changed();
    return true;
}

void PdfOpener::close() {
    if (m_path.isEmpty()) return;
    m_path.clear();
    m_name.clear();
    emit changed();
}

void PdfOpener::saveCopy(const QUrl& destination) {
    const QString target = destination.toLocalFile();
    if (target.isEmpty() || m_path.isEmpty()) return;
    if (QFileInfo(target) == QFileInfo(m_path)) {
        emit saved(target, true);
        return;
    }
    Network::runInBackground<bool>(
        this,
        [source = m_path, target] {
            QFile in(source);
            QSaveFile out(target);
            if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly)) return false;
            while (!in.atEnd()) {
                const QByteArray chunk = in.read(kCopyChunkBytes);
                if (chunk.isEmpty() || out.write(chunk) != chunk.size()) return false;
            }
            return out.commit();
        },
        [this, target](bool ok) { emit saved(target, ok); });
}

}
