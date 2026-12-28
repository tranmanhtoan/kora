#include "window_frame.h"

#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QMouseEvent>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QtMath>

#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>

namespace Zalos::Core::Platform::WindowFrame {

namespace {

constexpr int kResizeBorder = 6;

QQuickItem* findItem(QQuickItem* parent, const QString& name) {
    if (!parent) return nullptr;
    if (parent->objectName() == name) return parent;
    const QList<QQuickItem*> children = parent->childItems();
    for (QQuickItem* child : children) {
        if (QQuickItem* found = findItem(child, name)) return found;
    }
    return nullptr;
}

class NativeFrame : public QObject, public QAbstractNativeEventFilter {
public:
    explicit NativeFrame(QWindow* window)
        : QObject(window), m_window(window), m_handle(reinterpret_cast<HWND>(window->winId())) {
        qApp->installNativeEventFilter(this);
    }

    bool nativeEventFilter(const QByteArray&, void* message, qintptr* result) override {
        const MSG& msg = *static_cast<MSG*>(message);
        if (msg.hwnd != m_handle || !m_window || m_window->visibility() == QWindow::FullScreen)
            return false;

        switch (msg.message) {
        case WM_NCCALCSIZE: {
            if (!msg.wParam) return false;
            if (IsZoomed(msg.hwnd)) {
                const UINT dpi = GetDpiForWindow(msg.hwnd);
                const int padding = GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
                const int x = GetSystemMetricsForDpi(SM_CXSIZEFRAME, dpi) + padding;
                const int y = GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + padding;
                RECT& area = reinterpret_cast<NCCALCSIZE_PARAMS*>(msg.lParam)->rgrc[0];
                InflateRect(&area, -x, -y);
            }
            *result = 0;
            return true;
        }
        case WM_NCHITTEST: {
            POINT point{GET_X_LPARAM(msg.lParam), GET_Y_LPARAM(msg.lParam)};
            ScreenToClient(msg.hwnd, &point);
            RECT client{};
            GetClientRect(msg.hwnd, &client);
            const qreal scale = m_window->devicePixelRatio();
            const int code = hitTest(QPoint(point.x, point.y), QSize(client.right, client.bottom),
                                     qRound(kResizeBorder * scale), maximizeButtonRect(), IsZoomed(msg.hwnd));
            if (code == HTCLIENT) return false;
            *result = code;
            return true;
        }
        case WM_NCMOUSEMOVE: {
            if (msg.wParam != HTMAXBUTTON) return false;
            hover(maximizeButtonRect().center());
            TRACKMOUSEEVENT track{sizeof(TRACKMOUSEEVENT), TME_LEAVE | TME_NONCLIENT, msg.hwnd, 0};
            TrackMouseEvent(&track);
            return false;
        }
        case WM_NCMOUSELEAVE: {
            QEvent leave(QEvent::Leave);
            QCoreApplication::sendEvent(m_window, &leave);
            return false;
        }
        case WM_NCLBUTTONDOWN:
        case WM_NCLBUTTONDBLCLK:
            if (msg.wParam != HTMAXBUTTON) return false;
            *result = 0;
            return true;
        case WM_NCLBUTTONUP:
            if (msg.wParam != HTMAXBUTTON) return false;
            if (IsZoomed(msg.hwnd)) m_window->showNormal();
            else m_window->showMaximized();
            *result = 0;
            return true;
        default:
            return false;
        }
    }

private:
    QRect maximizeButtonRect() {
        auto* quickWindow = qobject_cast<QQuickWindow*>(m_window.data());
        if (!m_maximize && quickWindow)
            m_maximize = findItem(quickWindow->contentItem()->parentItem()
                                      ? quickWindow->contentItem()->parentItem()
                                      : quickWindow->contentItem(),
                                  QStringLiteral("titleBarMaximize"));
        if (!m_maximize || !m_maximize->isVisible()) return {};
        const QRectF scene = m_maximize->mapRectToScene(QRectF(0, 0, m_maximize->width(), m_maximize->height()));
        const qreal scale = m_window->devicePixelRatio();
        return QRectF(scene.topLeft() * scale, scene.size() * scale).toAlignedRect();
    }

    void hover(const QPoint& nativePoint) {
        const QPointF local = QPointF(nativePoint) / m_window->devicePixelRatio();
        QMouseEvent move(QEvent::MouseMove, local, m_window->mapToGlobal(local), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(m_window, &move);
    }

    QPointer<QWindow> m_window;
    HWND m_handle;
    QPointer<QQuickItem> m_maximize;
};

}

int hitTest(const QPoint& pos, const QSize& size, int border, const QRect& maximizeButton, bool maximized) {
    if (!maximized) {
        const bool left = pos.x() < border;
        const bool right = pos.x() >= size.width() - border;
        const bool top = pos.y() < border;
        const bool bottom = pos.y() >= size.height() - border;
        if (top) return left ? HTTOPLEFT : (right ? HTTOPRIGHT : HTTOP);
        if (bottom) return left ? HTBOTTOMLEFT : (right ? HTBOTTOMRIGHT : HTBOTTOM);
        if (left) return HTLEFT;
        if (right) return HTRIGHT;
    }
    return maximizeButton.contains(pos) ? HTMAXBUTTON : HTCLIENT;
}

int titleBarHeight(const QScreen* screen) {
    const qreal scale = screen->devicePixelRatio();
    const UINT dpi = qRound(scale * USER_DEFAULT_SCREEN_DPI);
    return qCeil((GetSystemMetricsForDpi(SM_CYCAPTION, dpi) + GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi)
                  + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi)) / scale);
}

void attachNativeFrame(QWindow* window) {
    const HWND hwnd = reinterpret_cast<HWND>(window->winId());
    new NativeFrame(window);
    SetWindowLongPtrW(hwnd, GWL_STYLE,
                      GetWindowLongPtrW(hwnd, GWL_STYLE) | WS_THICKFRAME | WS_CAPTION | WS_SYSMENU | WS_MAXIMIZEBOX
                          | WS_MINIMIZEBOX);
    const MARGINS shadow{0, 0, 1, 0};
    DwmExtendFrameIntoClientArea(hwnd, &shadow);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    if (window->visibility() == QWindow::Maximized) {
        window->showNormal();
        window->showMaximized();
    }
}

}
