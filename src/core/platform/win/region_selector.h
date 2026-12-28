#pragma once

#include <QImage>
#include <QList>
#include <QObject>
#include <QRect>
#include <QRectF>

class QRasterWindow;
class QScreen;

namespace Zalos::Core::Platform {

class RegionSelector : public QObject {
    Q_OBJECT

public:
    struct Shot {
        QScreen* screen;
        QRect geometry;
        QImage image;
    };

    explicit RegionSelector(const QList<Shot>& shots, QObject* parent = nullptr);
    ~RegionSelector() override;

    static QList<Shot> grabScreens();
    static QRect pixelRect(const QRectF& selection, const QSizeF& windowSize, const QSize& imageSize);

    QList<QRasterWindow*> windows() const { return m_windows; }

signals:
    void areaSelected(QScreen* screen, const QRect& pixels);
    void selected(const QImage& image);
    void cancelled();

private:
    void done(const QImage& image, QScreen* screen, const QRect& area);

    QList<QRasterWindow*> m_windows;
    bool m_done{false};
};

}
