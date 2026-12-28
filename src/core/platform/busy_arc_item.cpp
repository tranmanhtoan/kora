#include "busy_arc_item.h"

#include <QImage>
#include <QPainter>
#include <QPen>
#include <QQuickWindow>
#include <QSGImageNode>
#include <QSGTexture>
#include <QtMath>
#include <cmath>

namespace Zalos::Core::Platform {

namespace {

QImage renderArcImage(const QSizeF& itemSize, qreal dpr, const QColor& color, qreal strokeWidth, qreal phase) {
    const qreal w = itemSize.width();
    const qreal h = itemSize.height();
    const qreal scale = qMax<qreal>(2.0, dpr);
    const int pw = qMax(1, qRound(w * scale));
    const int ph = qMax(1, qRound(h * scale));
    QImage img(pw, ph, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);

    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.scale(qreal(pw) / w, qreal(ph) / h);

    const qreal stroke = qMax<qreal>(1.0, strokeWidth);
    const qreal radius = qMin(w, h) * 0.5 - stroke * 0.5;
    if (radius > 0.0) {
        const QRectF arcRect(w * 0.5 - radius, h * 0.5 - radius, radius * 2.0, radius * 2.0);
        painter.setBrush(Qt::NoBrush);
        QColor trackColor = color;
        trackColor.setAlpha(qRound(color.alpha() * 0.14));
        painter.setPen(QPen(trackColor, stroke, Qt::SolidLine, Qt::FlatCap));
        painter.drawEllipse(arcRect);

        qreal startDeg = 0.0;
        qreal spanDeg = 0.0;
        BusyArcItem::sweepForPhase(phase, &startDeg, &spanDeg);
        const int qtStart = qRound((90.0 - startDeg) * 16.0);
        const int qtSpan = -qRound(spanDeg * 16.0);
        painter.setPen(QPen(color, stroke, Qt::SolidLine, Qt::RoundCap));
        painter.drawArc(arcRect, qtStart, qtSpan);
    }
    painter.end();
    return img;
}

}

void BusyArcItem::sweepForPhase(qreal phase, qreal* startDeg, qreal* spanDeg) {
    constexpr qreal kMinSpan = 30.0;
    constexpr qreal kDeltaSpan = 230.0;
    constexpr qreal kBasePerBreath = 220.0;
    qreal p = std::fmod(phase, 4.0);
    if (p < 0.0) p += 4.0;
    const int k = int(std::floor(p));
    const qreal f = p - qreal(k);
    const auto ease = [](qreal u) {
        return u < 0.5 ? 4.0 * u * u * u : 1.0 - std::pow(-2.0 * u + 2.0, 3.0) * 0.5;
    };
    const qreal baseAngle = p * kBasePerBreath;
    qreal tail = qreal(k) * kDeltaSpan;
    qreal head = tail + kMinSpan;
    if (f < 0.5) {
        head += kDeltaSpan * ease(f * 2.0);
    } else {
        const qreal u = (f - 0.5) * 2.0;
        tail += kDeltaSpan * ease(u);
        head = qreal(k) * kDeltaSpan + kMinSpan + kDeltaSpan;
    }
    if (startDeg) *startDeg = baseAngle + tail;
    if (spanDeg) *spanDeg = head - tail;
}

BusyArcItem::BusyArcItem(QQuickItem* parent) : QQuickItem(parent) {
    setFlag(ItemHasContents, true);
    setImplicitSize(24.0, 24.0);
}

void BusyArcItem::setColor(const QColor& color) {
    if (m_color == color) return;
    m_color = color;
    m_dirty = true;
    emit colorChanged();
    update();
}

void BusyArcItem::setStrokeWidth(qreal strokeWidth) {
    if (qFuzzyCompare(1.0 + m_strokeWidth, 1.0 + strokeWidth)) return;
    m_strokeWidth = strokeWidth;
    m_dirty = true;
    emit strokeWidthChanged();
    update();
}

void BusyArcItem::setPhase(qreal phase) {
    if (qFuzzyCompare(1.0 + m_phase, 1.0 + phase)) return;
    m_phase = phase;
    m_dirty = true;
    emit phaseChanged();
    update();
}

void BusyArcItem::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        m_dirty = true;
        update();
    }
}

void BusyArcItem::itemChange(ItemChange change, const ItemChangeData& value) {
    QQuickItem::itemChange(change, value);
    if (change == ItemDevicePixelRatioHasChanged || change == ItemSceneChange) {
        m_dirty = true;
        update();
    }
}

QSGNode* BusyArcItem::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) {
    const qreal w = width();
    const qreal h = height();
    if (w <= 0.0 || h <= 0.0 || !window() || !m_color.isValid() || m_color.alpha() == 0 || m_strokeWidth <= 0.0) {
        delete oldNode;
        return nullptr;
    }

    auto* node = static_cast<QSGImageNode*>(oldNode);
    if (!node) {
        node = window()->createImageNode();
        if (!node) return nullptr;
        node->setFiltering(QSGTexture::Linear);
        node->setOwnsTexture(true);
        m_dirty = true;
    }

    const qreal dpr = qMax<qreal>(1.0, window()->effectiveDevicePixelRatio());
    const QSizeF curSize(w, h);
    if (m_dirty || !node->texture() || m_renderedSize != curSize || !qFuzzyCompare(m_renderedDpr, dpr)) {
        const QImage img = renderArcImage(curSize, dpr, m_color, m_strokeWidth, m_phase);
        QSGTexture* tex = window()->createTextureFromImage(img, QQuickWindow::TextureHasAlphaChannel);
        if (!tex) {
            delete node;
            return nullptr;
        }
        node->setTexture(tex);
        node->setSourceRect(QRectF(0.0, 0.0, qreal(img.width()), qreal(img.height())));
        m_renderedSize = curSize;
        m_renderedDpr = dpr;
        m_dirty = false;
    }
    node->setRect(QRectF(0.0, 0.0, w, h));
    return node;
}

}
