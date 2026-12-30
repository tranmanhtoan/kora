#include "window_geometry_manager.h"

#include <QEvent>
#include <QGuiApplication>
#include <QPointer>
#include <QRegion>
#include <QScreen>
#include <QTimer>
#include <QWindow>
#include <dwmapi.h>

namespace Zalos::Core::Platform::WindowGeometryManager {
namespace {

QRect rectOf(const RECT& r) {
    return QRect(r.left, r.top, r.right - r.left, r.bottom - r.top);
}

QRect workArea(HMONITOR monitor) {
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    return monitor && GetMonitorInfoW(monitor, &info) ? rectOf(info.rcWork) : QRect();
}

BOOL CALLBACK subtractScreen(HMONITOR monitor, HDC, LPRECT, LPARAM data) {
    auto& remaining = *reinterpret_cast<QRegion*>(data);
    remaining -= workArea(monitor);
    return !remaining.isEmpty();
}

bool spansUsableScreens(const QRect& visible) {
    if (QGuiApplication::screens().size() < 2) return false;
    QRegion remaining(visible);
    EnumDisplayMonitors(nullptr, nullptr, subtractScreen, reinterpret_cast<LPARAM>(&remaining));
    return remaining.isEmpty();
}

QSize resizeBorder(HWND hwnd) {
    const UINT dpi = GetDpiForWindow(hwnd);
    const int padding = GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
    return QSize(GetSystemMetricsForDpi(SM_CXSIZEFRAME, dpi) + padding,
                 GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + padding);
}

void checkPlacement(QWindow* window) {
    const bool maximized = window->visibility() == QWindow::Maximized;
    if (!maximized && window->visibility() != QWindow::Windowed) return;
    const HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!IsWindowVisible(hwnd) || IsIconic(hwnd) || bool(IsZoomed(hwnd)) != maximized) return;

    // Stay in native screen pixels throughout, including on negative-origin
    // monitors with a different scale from the primary display.
    const QRect work = workArea(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST));
    RECT bounds{};
    if (!work.isValid() || !GetWindowRect(hwnd, &bounds)) return;
    const QRect outer = rectOf(bounds);
    if (!outer.isValid()) return;

    QRect target;
    UINT flags = SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER;
    if (maximized) {
        const QSize border = resizeBorder(hwnd);
        const QMargins hidden(border.width(), border.height(), border.width(), border.height());
        // Keep the native caption visible while allowing the resize border
        // to overhang. A custom frame can also need a new WM_NCCALCSIZE
        // when the work area changed without a change to the outer bounds.
        if (window->flags().testFlag(Qt::FramelessWindowHint)) {
            RECT client{};
            POINT origin{};
            if (!GetClientRect(hwnd, &client) || !ClientToScreen(hwnd, &origin)) return;
            if (QRect(origin.x, origin.y, client.right, client.bottom) == work) return;
        } else if (outer.contains(work) && work.contains(outer.marginsRemoved(hidden))) {
            return;
        }
        target = work.marginsAdded(hidden);
        flags |= SWP_FRAMECHANGED;
    } else {
        RECT extended{};
        QRect visible = outer;
        if (!window->flags().testFlag(Qt::FramelessWindowHint)
            && SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &extended, sizeof(extended)))
            && outer.contains(rectOf(extended))) {
            visible = rectOf(extended);
        }
        target = fittedFrame(outer, visible, work);
        if (target == outer || spansUsableScreens(visible)) return;
    }
    SetWindowPos(hwnd, nullptr, target.x(), target.y(), target.width(), target.height(), flags);
}

// Coalesce Qt's show, screen and DPI notifications until Windows has applied
// its placement. Never reposition a window during an interactive move or snap.
class GeometryWatcher final : public QTimer {
public:
    explicit GeometryWatcher(QWindow* window) : QTimer(window), m_window(window) {
        setSingleShot(true);
        window->installEventFilter(this);
        connect(window, &QWindow::visibilityChanged, this, &GeometryWatcher::schedule);
        connect(window, &QWindow::screenChanged, this, &GeometryWatcher::watchScreen);
        connect(this, &QTimer::timeout, this, [this] {
            GUITHREADINFO state{};
            state.cbSize = sizeof(state);
            if (GetGUIThreadInfo(GetCurrentThreadId(), &state) && (state.flags & GUI_INMOVESIZE)) {
                start(100);
                return;
            }
            checkPlacement(m_window);
        });
        watchScreen(window->screen());
    }

private:
    void schedule() { start(0); }

    bool eventFilter(QObject*, QEvent* event) override {
        if (event->type() == QEvent::DevicePixelRatioChange) schedule();
        return false;
    }

    void watchScreen(QScreen* screen) {
        if (m_screen) disconnect(m_screen, nullptr, this, nullptr);
        m_screen = screen;
        if (screen) {
            connect(screen, &QScreen::availableGeometryChanged, this, &GeometryWatcher::schedule);
            connect(screen, &QScreen::geometryChanged, this, &GeometryWatcher::schedule);
            connect(screen, &QScreen::logicalDotsPerInchChanged, this, &GeometryWatcher::schedule);
        }
        schedule();
    }

    QWindow* const m_window;
    QPointer<QScreen> m_screen;
};

}

void attach(QWindow* window) {
    if (window && QGuiApplication::platformName() == QLatin1String("windows")) new GeometryWatcher(window);
}

void constrainMaximizedClient(HWND hwnd, RECT& proposed) {
    // During a monitor change the HWND may still belong to the previous screen.
    const QRect work = workArea(MonitorFromRect(&proposed, MONITOR_DEFAULTTONEAREST));
    const QRect client = maximizedClient(rectOf(proposed), work, resizeBorder(hwnd));
    proposed = {client.left(), client.top(), client.right() + 1, client.bottom() + 1};
}

}
