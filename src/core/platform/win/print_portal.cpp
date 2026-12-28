#include "print_portal.h"

#include <QGuiApplication>
#include <QPainter>
#include <QThread>
#include <QTransform>
#include <QWindow>

#include <memory>

#include <windows.h>
#include <commdlg.h>
#include <objbase.h>
#include <winspool.h>

namespace Zalos::Core::Platform {

namespace {

PrintPortal::Result sendToPrinter(HWND owner, const QImage& image, const QString& title) {
    PRINTDLGW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.Flags = PD_RETURNDC | PD_NOPAGENUMS | PD_NOSELECTION | PD_HIDEPRINTTOFILE | PD_USEDEVMODECOPIESANDCOLLATE;
    if (!PrintDlgW(&dialog))
        return CommDlgExtendedError() == 0 ? PrintPortal::Result::Cancelled : PrintPortal::Result::Failed;

    const HDC dc = dialog.hDC;
    DOCINFOW document{};
    document.cbSize = sizeof(document);
    document.lpszDocName = reinterpret_cast<const wchar_t*>(title.utf16());
    bool sent = StartDocW(dc, &document) > 0 && StartPage(dc) > 0;
    if (sent) {
        sent = PrintPortal::drawOnPage(dc, image, QSize(GetDeviceCaps(dc, HORZRES), GetDeviceCaps(dc, VERTRES)),
                                       QSize(GetDeviceCaps(dc, LOGPIXELSX), GetDeviceCaps(dc, LOGPIXELSY)))
               && EndPage(dc) > 0;
        if (sent) sent = EndDoc(dc) > 0;
        else AbortDoc(dc);
    }
    DeleteDC(dc);
    GlobalFree(dialog.hDevMode);
    GlobalFree(dialog.hDevNames);
    return sent ? PrintPortal::Result::Sent : PrintPortal::Result::Failed;
}

}

PrintPortal::PrintPortal(QObject* parent) : QObject(parent) {}
PrintPortal::~PrintPortal() = default;

void PrintPortal::print(const QImage& image, const QString& title) {
    if (busy() || image.isNull() || QGuiApplication::platformName() != QLatin1String("windows")) {
        emit finished(Result::Failed);
        return;
    }
    DWORD needed = 0;
    DWORD printers = 0;
    EnumPrintersW(PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS, nullptr, 4, nullptr, 0, &needed, &printers);
    if (needed == 0) {
        emit finished(Result::NoPrinter);
        return;
    }
    m_image = image;
    QWindow* window = QGuiApplication::focusWindow();
    const HWND owner = window ? reinterpret_cast<HWND>(window->winId()) : nullptr;
    const auto result = std::make_shared<Result>(Result::Failed);
    QThread* thread = QThread::create([result, owner, image, title]() {
        if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE))) return;
        *result = sendToPrinter(owner, image, title);
        CoUninitialize();
    });
    connect(thread, &QThread::finished, this, [this, result]() { finish(*result); });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

QRect PrintPortal::fitOnPage(const QSize& image, const QSize& page) {
    const QSize fitted = image.scaled(page, Qt::KeepAspectRatio);
    return QRect(QPoint((page.width() - fitted.width()) / 2, (page.height() - fitted.height()) / 2), fitted);
}

bool PrintPortal::drawOnPage(HDC__* dc, const QImage& image, const QSize& page, const QSize& dpi) {
    if (image.isNull() || page.isEmpty() || dpi.isEmpty()) return false;
    const qreal stretch = qreal(dpi.height()) / dpi.width();
    const QSize square(page.width(), qRound(page.height() / stretch));
    const bool turn = (image.width() > image.height()) != (square.width() > square.height());
    const QImage source = turn ? image.transformed(QTransform().rotate(90)) : image;

    QImage flat(source.size(), QImage::Format_RGB32);
    flat.fill(Qt::white);
    QPainter(&flat).drawImage(QRect(QPoint(0, 0), source.size()), source);

    const QRect area = fitOnPage(flat.size(), square);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = flat.width();
    info.bmiHeader.biHeight = -flat.height();
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, nullptr);
    return StretchDIBits(dc, area.x(), qRound(area.y() * stretch), area.width(), qRound(area.height() * stretch), 0, 0,
                         flat.width(), flat.height(), flat.constBits(), &info, DIB_RGB_COLORS, SRCCOPY)
           != 0;
}

void PrintPortal::onPrepareResponse(uint, const QVariantMap&) {}
void PrintPortal::onPrintResponse(uint, const QVariantMap&) {}

void PrintPortal::finish(Result result) {
    m_image = {};
    emit finished(result);
}

}
