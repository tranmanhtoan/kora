#include "core/platform/window_geometry_manager.h"

#include <QTest>

using namespace Zalos::Core::Platform::WindowGeometryManager;

class TestWindowGeometry : public QObject {
    Q_OBJECT

private slots:
    void taskbar_data() {
        QTest::addColumn<QRect>("monitor");
        QTest::addColumn<QRect>("work");
        QTest::addColumn<QSize>("border");
        for (const int percent : {100, 125, 150, 175, 200}) {
            const int bar = 48 * percent / 100;
            const QSize frame(8 * percent / 100, 8 * percent / 100);
            for (const QPoint origin : {QPoint(0, 0), QPoint(-1920, -320), QPoint(1280, 240)}) {
                const QRect screen(origin, QSize(1920, 1080));
                const auto row = [&](const char* edge, QMargins margins) {
                    QTest::addRow("%s-%d-%d", edge, percent, origin.x())
                        << screen << screen.marginsRemoved(margins) << frame;
                };
                row("top", {0, bar, 0, 0});
                row("bottom", {0, 0, 0, bar});
                row("left", {bar, 0, 0, 0});
                row("right", {0, 0, bar, 0});
                row("unreserved", {});
            }
        }
    }

    void taskbar() {
        QFETCH(QRect, monitor);
        QFETCH(QRect, work);
        QFETCH(QSize, border);
        const QMargins frame(border.width(), border.height(), border.width(), border.height());
        QCOMPARE(maximizedClient(monitor, work, border), work);
        QCOMPARE(maximizedClient(work, work, border), work);
        QCOMPARE(maximizedClient(work.marginsAdded(frame), work, border), work);
        QCOMPARE(fittedFrame(monitor, monitor, work), work);

        // Snap: only the invisible system resize border lies outside the work area.
        const QRect half(work.topLeft(), QSize(work.width() / 2, work.height()));
        const QRect snapped = half.marginsAdded(frame);
        QCOMPARE(fittedFrame(snapped, half, work), snapped);
    }

    void restore() {
        const QRect work(0, 60, 1920, 1020);
        const QRect visible(230, 0, 1100, 800);
        const QMargins shadow(8, 0, 8, 8);
        const QRect outer = visible.marginsAdded(shadow);
        QCOMPARE(fittedFrame(outer, visible, work), outer.translated(0, 60));
        const QRect disconnected(-1800, -300, 1280, 720);
        QCOMPARE(fittedFrame(disconnected, disconnected, work), QRect(0, 60, 1280, 720));
        const QRect nearEdge(1400, 800, 800, 600);
        QCOMPARE(fittedFrame(nearEdge, nearEdge, work), QRect(1120, 480, 800, 600));
        QCOMPARE(fittedFrame(outer, visible, {}), outer);
    }

    void intermediateMaximize() {
        const QRect work(0, 60, 1920, 1020);
        const QRect partial(-10, 0, 1210, 800);
        QCOMPARE(maximizedClient(partial, work, QSize(10, 12)), QRect(0, 60, 1190, 728));
        QCOMPARE(maximizedClient(partial, {}, QSize(10, 12)), QRect(0, 12, 1190, 776));
        const QRect tiny(400, 400, 5, 5);
        QCOMPARE(maximizedClient(tiny, work, QSize(10, 12)), tiny);
    }
};

QTEST_APPLESS_MAIN(TestWindowGeometry)
#include "test_window_geometry.moc"
