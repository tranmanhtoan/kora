#pragma once

#include <QList>
#include <QRect>
#include <QString>

#include <array>
#include <memory>

class QRasterWindow;
class QScreen;
class QWindow;

namespace Zalos::Core::Platform::Record {

struct Monitor {
    qint64 handle;
    QRect area;
    bool primary;
};

struct Window {
    qint64 handle;
    QString title;
};

QList<Monitor> monitors();
QList<Window> windows();
qint64 monitorOf(const QScreen* screen);
QRect windowRect(qint64 window);
void keepOutOfCapture(QWindow* window);

class Border {
public:
    Border();
    ~Border();

    void show(const QRect& area);

private:
    std::array<std::unique_ptr<QRasterWindow>, 4> m_sides;
};

}
