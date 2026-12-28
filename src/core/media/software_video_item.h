#pragma once

#include <QImage>
#include <QMutex>
#include <QPointer>
#include <QQuickItem>
#include <QRectF>
#include <QSize>
#include <QSizeF>
#include <QVideoFrame>
#include <QVideoSink>
#include <QtQml/qqmlregistration.h>

namespace Zalos::Core::Media {

class SoftwareVideoItem : public QQuickItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(ZSoftwareVideoItem)
    Q_PROPERTY(int fillMode READ fillMode WRITE setFillMode NOTIFY fillModeChanged FINAL)
    Q_PROPERTY(QVideoSink* videoSink READ videoSink CONSTANT FINAL)
    Q_PROPERTY(bool hasFrame READ hasFrame NOTIFY hasFrameChanged FINAL)
    Q_PROPERTY(QSize frameSize READ frameSize NOTIFY frameSizeChanged FINAL)
    Q_PROPERTY(QRectF contentRect READ contentRect NOTIFY contentRectChanged FINAL)

public:
    explicit SoftwareVideoItem(QQuickItem* parent = nullptr);
    ~SoftwareVideoItem() override = default;

    int fillMode() const;
    void setFillMode(int mode);
    Q_INVOKABLE QVideoSink* videoSink() const { return m_sink; }
    bool hasFrame() const;
    QSize frameSize() const;
    QRectF contentRect() const;

    static void computeRects(const QSizeF& itemSize, const QSize& imageSize, int fillMode,
                             QRectF* targetRect, QRectF* sourceRect);

signals:
    void fillModeChanged();
    void hasFrameChanged();
    void frameSizeChanged();
    void contentRectChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;

private slots:
    void onVideoFrameChanged(const QVideoFrame& frame);

private:
    void convertPendingFrame();
    void updateContentRect();

    QVideoSink* m_sink{nullptr};
    mutable QMutex m_mutex;
    QImage m_image;
    QVideoFrame m_pendingFrame;
    bool m_hasPendingFrame{false};
    int m_fillMode{Qt::KeepAspectRatio};
    bool m_dirty{false};
    bool m_hasFrame{false};
    QSize m_frameSize;
    QRectF m_contentRect;
};

class VideoOutputMetrics : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(ZVideoMetrics)
    Q_PROPERTY(QObject* target READ target WRITE setTarget NOTIFY targetChanged FINAL)
    Q_PROPERTY(qreal contentX READ contentX NOTIFY changed FINAL)
    Q_PROPERTY(qreal contentY READ contentY NOTIFY changed FINAL)
    Q_PROPERTY(qreal contentWidth READ contentWidth NOTIFY changed FINAL)
    Q_PROPERTY(qreal contentHeight READ contentHeight NOTIFY changed FINAL)
    Q_PROPERTY(qreal videoWidth READ videoWidth NOTIFY changed FINAL)
    Q_PROPERTY(qreal videoHeight READ videoHeight NOTIFY changed FINAL)
    Q_PROPERTY(bool hasVideoRect READ hasVideoRect NOTIFY changed FINAL)

public:
    explicit VideoOutputMetrics(QObject* parent = nullptr);

    QObject* target() const { return m_target.data(); }
    void setTarget(QObject* target);

    qreal contentX() const { return m_contentRect.x(); }
    qreal contentY() const { return m_contentRect.y(); }
    qreal contentWidth() const { return m_contentRect.width(); }
    qreal contentHeight() const { return m_contentRect.height(); }
    qreal videoWidth() const { return m_sourceSize.width(); }
    qreal videoHeight() const { return m_sourceSize.height(); }
    bool hasVideoRect() const { return m_contentRect.width() > 0.0 && m_contentRect.height() > 0.0; }

signals:
    void targetChanged();
    void changed();

private slots:
    void refresh();

private:
    QPointer<QObject> m_target;
    QRectF m_contentRect;
    QSizeF m_sourceSize;
};

}
