#pragma once

#include <QRect>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

class QWindow;

namespace Zalos::Core::Platform::WindowGeometryManager {

// Keep all three rectangles in the same coordinate system. The outer frame
// may include invisible resize borders that Windows intentionally puts outside
// the work area, particularly when snapped.
inline QRect fittedFrame(const QRect& outer, const QRect& visible, const QRect& work) {
    if (!visible.isValid() || !outer.contains(visible) || !work.isValid() || work.contains(visible)) return outer;
    const QSize size = visible.size().boundedTo(work.size());
    const int x = qBound(work.left(), visible.left(), work.right() - size.width() + 1);
    const int y = qBound(work.top(), visible.top(), work.bottom() - size.height() + 1);
    const QMargins hidden(visible.left() - outer.left(), visible.top() - outer.top(),
                          outer.right() - visible.right(), outer.bottom() - visible.bottom());
    return QRect(QPoint(x, y), size).marginsAdded(hidden);
}

// WM_NCCALCSIZE can propose either the work area itself or a rectangle
// extending beyond it. Only free edges still need the native frame inset.
inline QRect maximizedClient(const QRect& proposed, const QRect& work, const QSize& border) {
    const QRect overlap = proposed.intersected(work);
    const bool bounded = overlap.isValid();
    const QRect area = bounded ? overlap : proposed;
    const int x = border.width();
    const int y = border.height();
    const QRect client = area.adjusted(
        !bounded || area.left() > work.left() ? x : 0,
        !bounded || area.top() > work.top() ? y : 0,
        !bounded || area.right() < work.right() ? -x : 0,
        !bounded || area.bottom() < work.bottom() ? -y : 0);
    return client.isValid() ? client : area;
}

#ifdef Q_OS_WIN
void attach(QWindow* window);
void constrainMaximizedClient(HWND hwnd, RECT& proposed);
#endif

}
