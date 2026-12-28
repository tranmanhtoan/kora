#include "wheel_scroll.h"

#include <QGuiApplication>
#include <QStyleHints>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace Zalos::Core::Platform {

namespace {

constexpr int kNotch = 120;
constexpr int kMostLines = 100;
constexpr int kEdgeHoldMs = 250;
constexpr int kHorizontalOnly = 1;
constexpr int kVerticalOnly = 2;
constexpr qreal kPageShare = 0.875;
constexpr qreal kSpeedFactors[] = {0.6, 1.0, 1.6};

struct Range {
    qreal position;
    qreal first;
    qreal last;
    qreal page;
};

Range rangeOf(const QQuickItem* item, bool vertical) {
    const auto read = [item](const char* name) { return item->property(name).toReal(); };
    const qreal origin = read(vertical ? "originY" : "originX");
    const qreal page = vertical ? item->height() : item->width();
    const qreal end = origin + read(vertical ? "contentHeight" : "contentWidth") + read(vertical ? "bottomMargin" : "rightMargin");
    const qreal first = origin - read(vertical ? "topMargin" : "leftMargin");
    return {read(vertical ? "contentY" : "contentX"), first, std::max(first, end - page), page};
}

}

WheelScroll::WheelScroll(QObject* parent) : QObject(parent) {}

void WheelScroll::configure(int feel, int speed) {
    m_feel = std::clamp<int>(feel, Instant, Soft);
    m_speed = std::clamp<int>(speed, Slow, Fast);
}

int WheelScroll::glideMs(int feel, qreal distance, bool precise) {
    if (feel == Instant) return 16;
    const int longest = feel == Soft ? 200 : 130;
    const int shortest = feel == Soft ? 100 : 80;
    if (precise) return shortest / 2;
    const qreal share = std::clamp((distance - 120.0) / 360.0, 0.0, 1.0);
    return qRound(longest - share * (longest - shortest));
}

bool WheelScroll::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() != QEvent::Wheel || !watched->inherits("QQuickFlickable")) return false;
    auto* wheel = static_cast<QWheelEvent*>(event);
    auto* item = static_cast<QQuickItem*>(watched);
    if (wheel->phase() != Qt::NoScrollPhase || !item->property("interactive").toBool()) return false;
    const QPoint angle = wheel->angleDelta();
    const bool vertical = qAbs(angle.y()) >= qAbs(angle.x());
    event->setAccepted(scroll(item, vertical, vertical ? angle.y() : angle.x()));
    return true;
}

bool WheelScroll::scroll(QQuickItem* item, bool vertical, int delta) {
    const int direction = item->property("flickableDirection").toInt();
    if (delta == 0 || direction == (vertical ? kHorizontalOnly : kVerticalOnly)) return false;

    const Range range = rangeOf(item, vertical);
    const int lines = QGuiApplication::styleHints()->wheelScrollLines();
    const qreal notch = lines > 0 && lines <= kMostLines ? lines * kPixelsPerLine * kSpeedFactors[m_speed]
                                                         : range.page * kPageShare;
    const qreal step = -notch * delta / kNotch;

    const bool same = m_item == item && m_vertical == vertical;
    const bool gliding = same && m_gliding == item;
    const qreal pending = gliding || (same && qAbs(m_target - range.position) < 1.0) ? m_target - range.position : 0.0;
    const qreal from = pending * step > 0 ? m_target : range.position;
    const qreal target = std::clamp(from + step, range.first, range.last);
    const qreal distance = target - range.position;
    if (qAbs(distance) < 0.01) {
        const bool held = same && m_lastNotch.isValid() && !m_lastNotch.hasExpired(kEdgeHoldMs);
        if (held) m_lastNotch.start();
        return held;
    }

    const bool unchanged = gliding && target == m_target;
    m_item = item;
    m_vertical = vertical;
    m_target = target;
    m_lastNotch.start();
    if (unchanged) return true;
    if (qAbs(distance) >= 1.0) glide(item, vertical, distance, delta % kNotch != 0);
    else if (target == range.first || target == range.last) item->setProperty(vertical ? "contentY" : "contentX", target);
    return true;
}

void WheelScroll::glide(QQuickItem* item, bool vertical, qreal distance, bool precise) {
    const qreal seconds = glideMs(m_feel, qAbs(distance), precise) / 1000.0;
    const qreal velocity = -2.0 * distance / seconds;
    if (m_gliding != item) {
        release();
        m_gliding = item;
        m_ownDeceleration = item->property("flickDeceleration").toReal();
        m_ownVelocity = item->property("maximumFlickVelocity").toReal();
        connect(item, SIGNAL(movementEnded()), this, SLOT(release()));
    }
    item->setProperty("flickDeceleration", qAbs(velocity) / seconds);
    item->setProperty("maximumFlickVelocity", std::max(qAbs(velocity), m_ownVelocity));
    QMetaObject::invokeMethod(item, "flick", Q_ARG(qreal, vertical ? 0.0 : velocity), Q_ARG(qreal, vertical ? velocity : 0.0));
    if (!item->property("moving").toBool()) release();
}

void WheelScroll::release() {
    if (!m_gliding) return;
    QQuickItem* item = m_gliding;
    m_gliding.clear();
    disconnect(item, nullptr, this, nullptr);
    item->setProperty("flickDeceleration", m_ownDeceleration);
    item->setProperty("maximumFlickVelocity", m_ownVelocity);
}

}
