#pragma once

#include <QObject>
#include <QPointF>

namespace Zalos::Core::Platform {

class WheelBoost : public QObject {
    Q_OBJECT
public:
    static constexpr qreal kTouchpadFactor = 5.0 / 3.0;

    explicit WheelBoost(QObject* parent = nullptr);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    QPointF m_remainder;
    bool m_forwarding = false;
};

}
