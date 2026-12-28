#include "region_selector.h"

#include <QCursor>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QRasterWindow>
#include <QScreen>

#include <functional>

namespace Zalos::Core::Platform {

namespace {

class Overlay : public QRasterWindow {
public:
    Overlay(const QImage& image, std::function<void(const QImage&, const QRect&)> done)
        : m_image(image), m_done(std::move(done)) {
        setFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
        setCursor(Qt::CrossCursor);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        const QRect all(QPoint(0, 0), size());
        painter.drawImage(all, m_image);
        painter.fillRect(all, QColor(0, 0, 0, 110));
        if (!m_dragging) return;
        const QRectF selection = selectionRect();
        painter.drawImage(selection, m_image, QRectF(RegionSelector::pixelRect(selection, size(), m_image.size())));
        painter.setPen(QPen(QColor(0x00, 0x68, 0xFF), 2));
        painter.drawRect(selection);
    }

    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::RightButton) {
            m_done({}, {});
            return;
        }
        if (event->button() != Qt::LeftButton) return;
        m_dragging = true;
        m_start = m_end = event->position();
        update();
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        if (!m_dragging) return;
        m_end = event->position();
        update();
    }

    void mouseReleaseEvent(QMouseEvent* event) override {
        if (!m_dragging || event->button() != Qt::LeftButton) return;
        m_end = event->position();
        const QRect area = RegionSelector::pixelRect(selectionRect(), size(), m_image.size());
        m_dragging = false;
        if (area.width() <= 4 || area.height() <= 4) {
            update();
            return;
        }
        QImage picked = m_image.copy(area);
        picked.setDevicePixelRatio(1.0);
        m_done(picked, area);
    }

    void keyPressEvent(QKeyEvent* event) override {
        if (event->key() == Qt::Key_Escape) m_done({}, {});
    }

    void closeEvent(QCloseEvent*) override { m_done({}, {}); }

private:
    QRectF selectionRect() const { return QRectF(m_start, m_end).normalized(); }

    QImage m_image;
    std::function<void(const QImage&, const QRect&)> m_done;
    QPointF m_start;
    QPointF m_end;
    bool m_dragging{false};
};

}

RegionSelector::RegionSelector(const QList<Shot>& shots, QObject* parent) : QObject(parent) {
    for (const Shot& shot : shots) {
        auto* window = new Overlay(shot.image, [this, screen = shot.screen](const QImage& image, const QRect& area) {
            done(image, screen, area);
        });
        if (shot.screen) window->setScreen(shot.screen);
        window->setGeometry(shot.geometry);
        window->show();
        if (shot.geometry.contains(QCursor::pos())) window->requestActivate();
        m_windows << window;
    }
}

RegionSelector::~RegionSelector() {
    qDeleteAll(m_windows);
}

QList<RegionSelector::Shot> RegionSelector::grabScreens() {
    QList<Shot> shots;
    for (QScreen* screen : QGuiApplication::screens()) {
        const QImage image = screen->grabWindow(0).toImage();
        if (!image.isNull()) shots << Shot{screen, screen->geometry(), image};
    }
    return shots;
}

QRect RegionSelector::pixelRect(const QRectF& selection, const QSizeF& windowSize, const QSize& imageSize) {
    if (windowSize.isEmpty()) return {};
    const qreal sx = imageSize.width() / windowSize.width();
    const qreal sy = imageSize.height() / windowSize.height();
    const QPoint topLeft(qRound(selection.left() * sx), qRound(selection.top() * sy));
    const QPoint end(qRound(selection.right() * sx), qRound(selection.bottom() * sy));
    return QRect(topLeft, QSize(end.x() - topLeft.x(), end.y() - topLeft.y())).intersected(QRect(QPoint(0, 0), imageSize));
}

void RegionSelector::done(const QImage& image, QScreen* screen, const QRect& area) {
    if (m_done) return;
    m_done = true;
    for (QRasterWindow* window : std::as_const(m_windows)) window->hide();
    if (image.isNull()) {
        emit cancelled();
        return;
    }
    emit areaSelected(screen, area);
    emit selected(image);
}

}
