#include "record_desktop.h"

#include <QPainter>
#include <QRasterWindow>
#include <QScreen>

#include <cwchar>

#include <windows.h>
#include <dwmapi.h>

namespace Zalos::Core::Platform::Record {

namespace {

constexpr int kBorderPx = 4;

QRect rectOf(const RECT& rect) {
    return QRect(rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top);
}

qint64 handleOf(const void* handle) {
    return static_cast<qint64>(reinterpret_cast<quintptr>(handle));
}

class Side : public QRasterWindow {
public:
    Side() {
        setFlags(Qt::FramelessWindowHint | Qt::Tool | Qt::WindowStaysOnTopHint | Qt::WindowTransparentForInput
                 | Qt::WindowDoesNotAcceptFocus);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.fillRect(QRect(QPoint(0, 0), size()), QColor(0xE5, 0x39, 0x35));
    }
};

BOOL CALLBACK addMonitor(HMONITOR monitor, HDC, LPRECT, LPARAM list) {
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(monitor, &info)) {
        reinterpret_cast<QList<Monitor>*>(list)->append(
            {handleOf(monitor), rectOf(info.rcMonitor), (info.dwFlags & MONITORINFOF_PRIMARY) != 0});
    }
    return TRUE;
}

BOOL CALLBACK addWindow(HWND window, LPARAM list) {
    if (!IsWindowVisible(window) || IsIconic(window)) return TRUE;
    const LONG_PTR style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if ((style & WS_EX_TOOLWINDOW) || (GetWindow(window, GW_OWNER) && !(style & WS_EX_APPWINDOW))) return TRUE;
    DWORD cloaked = 0;
    DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    wchar_t title[256];
    wchar_t kind[64];
    const int length = GetWindowTextW(window, title, 256);
    if (cloaked || length <= 0 || !GetClassNameW(window, kind, 64) || std::wcscmp(kind, L"Progman") == 0) return TRUE;
    reinterpret_cast<QList<Window>*>(list)->append({handleOf(window), QString::fromWCharArray(title, length)});
    return TRUE;
}

}

QList<Monitor> monitors() {
    QList<Monitor> found;
    EnumDisplayMonitors(nullptr, nullptr, addMonitor, reinterpret_cast<LPARAM>(&found));
    return found;
}

QList<Window> windows() {
    QList<Window> found;
    EnumWindows(addWindow, reinterpret_cast<LPARAM>(&found));
    return found;
}

qint64 monitorOf(const QScreen* screen) {
    const QPoint corner = screen->geometry().topLeft();
    return handleOf(MonitorFromPoint({corner.x() + 1, corner.y() + 1}, MONITOR_DEFAULTTONEAREST));
}

QRect windowRect(qint64 window) {
    const auto target = reinterpret_cast<HWND>(static_cast<quintptr>(window));
    RECT bounds{};
    if (!IsWindow(target) || IsIconic(target)
        || FAILED(DwmGetWindowAttribute(target, DWMWA_EXTENDED_FRAME_BOUNDS, &bounds, sizeof(bounds)))) {
        return {};
    }
    return rectOf(bounds);
}

void keepOutOfCapture(QWindow* window) {
    SetWindowDisplayAffinity(reinterpret_cast<HWND>(window->winId()), WDA_EXCLUDEFROMCAPTURE);
}

Border::Border() {
    for (auto& side : m_sides) side = std::make_unique<Side>();
}

Border::~Border() = default;

void Border::show(const QRect& area) {
    if (area.isEmpty()) {
        for (auto& side : m_sides) side->hide();
        return;
    }
    const std::array<QRect, 4> strips{QRect(area.x(), area.y(), area.width(), kBorderPx),
                                      QRect(area.x(), area.y() + area.height() - kBorderPx, area.width(), kBorderPx),
                                      QRect(area.x(), area.y(), kBorderPx, area.height()),
                                      QRect(area.x() + area.width() - kBorderPx, area.y(), kBorderPx, area.height())};
    for (size_t i = 0; i < m_sides.size(); ++i) {
        QRasterWindow* side = m_sides[i].get();
        const QRect& strip = strips[i];
        const auto handle = reinterpret_cast<HWND>(side->winId());
        RECT current{};
        if (side->isVisible() && GetWindowRect(handle, &current) && rectOf(current) == strip) continue;
        if (!side->isVisible()) {
            keepOutOfCapture(side);
            side->show();
        }
        for (int pass = 0; pass < 2; ++pass) {
            SetWindowPos(handle, HWND_TOPMOST, strip.x(), strip.y(), strip.width(), strip.height(), SWP_NOACTIVATE);
        }
    }
}

}
