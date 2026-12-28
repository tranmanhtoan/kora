#include "print_portal.h"

#include <QDir>
#include <QPagedPaintDevice>
#include <QPainter>
#include <QPdfWriter>
#include <QProcess>
#include <QStandardPaths>
#include <QUuid>

namespace Zalos::Core::Platform {

PrintPortal::PrintPortal(QObject* parent) : QObject(parent) {}

PrintPortal::~PrintPortal() {
    if (m_lp) {
        m_lp->kill();
        m_lp->deleteLater();
    }
    if (!m_pdfPath.isEmpty()) QFile::remove(m_pdfPath);
}

bool PrintPortal::writePdf(const QImage& image, const QString& path, const QString& title, const QVariantMap&) {
    if (image.isNull() || path.isEmpty()) return false;
    QPdfWriter writer(path);
    writer.setTitle(title);
    writer.setResolution(300);
    QPainter painter(&writer);
    if (!painter.isActive()) return false;
    const QRect page = writer.pageLayout().paintRectPixels(writer.resolution());
    const QSize fitted = image.size().scaled(page.size(), Qt::KeepAspectRatio);
    const QPoint topLeft(page.x() + (page.width() - fitted.width()) / 2,
                         page.y() + (page.height() - fitted.height()) / 2);
    painter.drawImage(QRect(topLeft, fitted), image);
    return painter.end();
}

PrintPortal::Result PrintPortal::classifyLpFailure(const QString& stderrText) {
    const QString lower = stderrText.toLower();
    if (lower.contains(QLatin1String("no default destination")) || lower.contains(QLatin1String("unknown destination"))) {
        return Result::NoPrinter;
    }
    return Result::Failed;
}

void PrintPortal::print(const QImage& image, const QString& title) {
    if (busy() || image.isNull()) {
        emit finished(Result::Failed);
        return;
    }
    m_image = image;
    m_title = title;
    m_pdfPath = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
                    .filePath(QStringLiteral("nola-print-%1.pdf").arg(QUuid::createUuid().toString(QUuid::Id128)));
    if (!writePdf(m_image, m_pdfPath, m_title, {})) {
        finish(Result::Failed);
        return;
    }
    m_lp = new QProcess(this);
    connect(m_lp, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        const QString err = QString::fromUtf8(m_lp->readAllStandardError());
        m_lp->deleteLater();
        m_lp = nullptr;
        finish((status == QProcess::NormalExit && code == 0) ? Result::Sent : classifyLpFailure(err));
    });
    m_lp->start(QStringLiteral("lp"), {m_pdfPath});
}

void PrintPortal::onPrepareResponse(uint, const QVariantMap&) {}
void PrintPortal::onPrintResponse(uint, const QVariantMap&) {}

void PrintPortal::finish(Result result) {
    if (!m_pdfPath.isEmpty()) {
        QFile::remove(m_pdfPath);
        m_pdfPath.clear();
    }
    m_image = {};
    emit finished(result);
}

}
