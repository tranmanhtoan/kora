#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QQuickItem>

namespace Zalos::Core::Platform {

class WheelScroll : public QObject {
    Q_OBJECT
public:
    enum Feel { Instant, Crisp, Soft };
    enum Speed { Slow, Medium, Fast };

    static constexpr qreal kPixelsPerLine = 100.0 / 3.0;

    explicit WheelScroll(QObject* parent = nullptr);

    void configure(int feel, int speed);
    static int glideMs(int feel, qreal distance, bool precise);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void release();

private:
    bool scroll(QQuickItem* item, bool vertical, int delta);
    void glide(QQuickItem* item, bool vertical, qreal distance, bool precise);

    int m_feel{Crisp};
    int m_speed{Medium};
    QPointer<QQuickItem> m_item;
    QPointer<QQuickItem> m_gliding;
    bool m_vertical{true};
    qreal m_target{0};
    qreal m_ownDeceleration{0};
    qreal m_ownVelocity{0};
    QElapsedTimer m_lastNotch;
};

}
