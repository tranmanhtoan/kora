#pragma once

#include "pdf/pdf_document.h"

#include <QHash>
#include <QImage>
#include <QList>
#include <QPointF>
#include <QPointer>
#include <QQuickItem>
#include <QRect>
#include <QRectF>
#include <QSize>

#include <optional>

namespace Zalos::Core::Pdf {

class PdfView : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(Zalos::Core::Pdf::PdfDocument* document READ document WRITE setDocument NOTIFY documentChanged FINAL)
    Q_PROPERTY(qreal zoom READ zoom NOTIFY layoutChanged FINAL)
    Q_PROPERTY(qreal scrollX READ scrollX WRITE setScrollX NOTIFY scrolled FINAL)
    Q_PROPERTY(qreal scrollY READ scrollY WRITE setScrollY NOTIFY scrolled FINAL)
    Q_PROPERTY(qreal contentWidth READ contentWidth NOTIFY layoutChanged FINAL)
    Q_PROPERTY(qreal contentHeight READ contentHeight NOTIFY layoutChanged FINAL)
    Q_PROPERTY(int currentPage READ currentPage NOTIFY currentPageChanged FINAL)
    Q_PROPERTY(bool pageReadable READ pageReadable NOTIFY pageReadableChanged FINAL)

public:
    explicit PdfView(QQuickItem* parent = nullptr);

    PdfDocument* document() const { return m_document.data(); }
    void setDocument(PdfDocument* document);
    qreal zoom() const { return m_zoom; }
    qreal scrollX() const { return m_scrollX; }
    void setScrollX(qreal x);
    qreal scrollY() const { return m_scrollY; }
    void setScrollY(qreal y);
    qreal contentWidth() const { return m_contentWidth; }
    qreal contentHeight() const { return m_contentHeight; }
    int currentPage() const { return m_currentPage; }
    bool pageReadable() const { return m_pageReadable; }

    Q_INVOKABLE void zoomBy(qreal factor, qreal x, qreal y);
    Q_INVOKABLE void fitWidth();
    Q_INVOKABLE void press(qreal x, qreal y, bool extend);
    Q_INVOKABLE void drag(qreal x, qreal y);
    Q_INVOKABLE void release() { m_selecting = false; }

signals:
    void documentChanged();
    void layoutChanged();
    void scrolled();
    void currentPageChanged();
    void pageReadableChanged();
    void scrollRequested(qreal x, qreal y);

protected:
    QSGNode* updatePaintNode(QSGNode* node, UpdatePaintNodeData* data) override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData& value) override;

private:
    enum class Mode { Auto, Width, Custom };

    struct Picture {
        QImage image;
        QSize full;
        QRect clip;
    };

    struct Spot {
        int page{-1};
        QPointF point;
    };

    void reload();
    void relayout(const QPointF& anchor);
    void requestScroll(qreal x, qreal y);
    void moved();
    void schedule();
    bool renderBase(int page);
    bool renderDetail(int page);
    void takePicture(int page, const QImage& image, const QSize& full, const QRect& clip);
    void reveal(int page, const QRectF& rect);
    void applySelection();
    void updateCurrentPage();
    void updatePageReadable();
    int pageAt(qreal y) const;
    QSize fullSize(int page) const;
    QSize baseSize(int page) const;
    Spot spotAt(qreal x, qreal y) const;

    QPointer<PdfDocument> m_document;
    QList<QRectF> m_pages;
    QHash<int, Picture> m_base;
    QHash<int, Picture> m_detail;
    Mode m_mode{Mode::Auto};
    qreal m_zoom{1.0};
    qreal m_scrollX{0};
    qreal m_scrollY{0};
    qreal m_contentWidth{0};
    qreal m_contentHeight{0};
    int m_currentPage{0};
    bool m_pageReadable{false};
    bool m_selecting{false};
    bool m_selectionPending{false};
    Spot m_anchor;
    Spot m_head;
    std::optional<Caret> m_anchorCaret;
    std::optional<Caret> m_headCaret;
};

}
