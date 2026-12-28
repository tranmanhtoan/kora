#include "pdf_view.h"

#include <QQuickWindow>
#include <QSGImageNode>
#include <QSGRectangleNode>
#include <QSGTexture>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <memory>

namespace Zalos::Core::Pdf {

namespace {

constexpr qreal kGap = 12.0;
constexpr qreal kPointScale = 96.0 / 72.0;
constexpr qreal kMinZoom = 0.25;
constexpr qreal kMinFitZoom = 0.1;
constexpr qreal kAutoMaxZoom = 1.5;
constexpr qreal kMaxZoom = 6.0;
constexpr qreal kMaxBasePixels = 4'500'000.0;
constexpr qreal kMaxBaseSide = 8192.0;
constexpr qreal kDetailMargin = 0.15;

struct PdfRootNode : QSGNode {
    std::map<qint64, std::unique_ptr<QSGTexture>> textures;
};

int caretAt(const PageText& text, const QPointF& at) {
    int best = 0;
    qreal bestScore = std::numeric_limits<qreal>::max();
    for (int i = 0; i < text.boxes.size(); ++i) {
        const QRectF& box = text.boxes.at(i);
        if (box.isEmpty()) continue;
        const qreal dx = std::max({box.left() - at.x(), at.x() - box.right(), 0.0});
        const qreal dy = std::max({box.top() - at.y(), at.y() - box.bottom(), 0.0});
        const qreal score = dy * 1000 + dx;
        if (score >= bestScore) continue;
        bestScore = score;
        best = at.x() > box.center().x() ? i + 1 : i;
    }
    return best;
}

}

PdfView::PdfView(QQuickItem* parent) : QQuickItem(parent) {
    setFlag(ItemHasContents);
    setClip(true);
}

void PdfView::setDocument(PdfDocument* document) {
    if (document == m_document) return;
    if (m_document) m_document->disconnect(this);
    m_document = document;
    if (document) {
        connect(document, &PdfDocument::statusChanged, this, &PdfView::reload);
        connect(document, &PdfDocument::idle, this, &PdfView::schedule);
        connect(document, &PdfDocument::rendered, this, &PdfView::takePicture);
        connect(document, &PdfDocument::textReady, this, [this] {
            if (m_selectionPending) applySelection();
            updatePageReadable();
            update();
        });
        connect(document, &PdfDocument::readingChanged, this, &PdfView::updatePageReadable);
        connect(document, &PdfDocument::hitFocused, this, &PdfView::reveal);
        connect(document, &PdfDocument::selectionChanged, this, &QQuickItem::update);
        connect(document, &PdfDocument::searchChanged, this, &QQuickItem::update);
    }
    emit documentChanged();
    reload();
}

void PdfView::reload() {
    m_base.clear();
    m_detail.clear();
    m_pages.clear();
    m_anchor = {};
    m_selecting = false;
    m_selectionPending = false;
    m_scrollX = 0;
    m_scrollY = 0;
    emit scrolled();
    relayout(QPointF(width() / 2, 0));
    updatePageReadable();
}

void PdfView::relayout(const QPointF& anchor) {
    int anchorPage = -1;
    QPointF relative;
    if (!m_pages.isEmpty()) {
        anchorPage = pageAt(m_scrollY + anchor.y());
        const QRectF& page = m_pages.at(anchorPage);
        relative = QPointF((m_scrollX + anchor.x() - page.x()) / page.width(), (m_scrollY + anchor.y() - page.y()) / page.height());
    }
    const int count = m_document ? m_document->pageCount() : 0;
    qreal widest = 0;
    for (int i = 0; i < count; ++i) widest = qMax(widest, m_document->pageSize(i).width());
    if (m_mode != Mode::Custom && widest > 0 && width() > 2 * kGap) {
        const qreal fit = (width() - 2 * kGap) / (widest * kPointScale);
        m_zoom = qBound(kMinFitZoom, m_mode == Mode::Auto ? qMin(fit, kAutoMaxZoom) : fit, kMaxZoom);
    }
    const qreal scale = m_zoom * kPointScale;
    m_contentWidth = qMax(width(), widest * scale + 2 * kGap);
    m_pages.resize(count);
    qreal y = kGap;
    for (int i = 0; i < count; ++i) {
        const QSizeF size = m_document->pageSize(i) * scale;
        m_pages[i] = QRectF(QPointF((m_contentWidth - size.width()) / 2, y), size);
        y += size.height() + kGap;
    }
    m_contentHeight = count > 0 ? y : 0;
    emit layoutChanged();
    if (anchorPage >= 0 && anchorPage < count) {
        const QRectF& page = m_pages.at(anchorPage);
        const qreal top = m_scrollY > 0 ? page.y() + relative.y() * page.height() - anchor.y() : 0;
        requestScroll(page.x() + relative.x() * page.width() - anchor.x(), top);
    } else {
        requestScroll(m_scrollX, m_scrollY);
    }
    moved();
}

void PdfView::requestScroll(qreal x, qreal y) {
    emit scrollRequested(qBound(0.0, x, qMax(0.0, m_contentWidth - width())),
                         qBound(0.0, y, qMax(0.0, m_contentHeight - height())));
}

void PdfView::setScrollX(qreal x) {
    if (x == m_scrollX) return;
    m_scrollX = x;
    emit scrolled();
    moved();
}

void PdfView::setScrollY(qreal y) {
    if (y == m_scrollY) return;
    m_scrollY = y;
    emit scrolled();
    moved();
}

void PdfView::moved() {
    updateCurrentPage();
    schedule();
    update();
}

void PdfView::zoomBy(qreal factor, qreal x, qreal y) {
    m_mode = Mode::Custom;
    m_zoom = qBound(qMin(kMinZoom, m_zoom), m_zoom * factor, kMaxZoom);
    relayout(QPointF(x, y));
}

void PdfView::fitWidth() {
    m_mode = Mode::Width;
    relayout(QPointF(width() / 2, 0));
}

int PdfView::pageAt(qreal y) const {
    const auto it = std::partition_point(m_pages.cbegin(), m_pages.cend(), [y](const QRectF& page) { return page.bottom() < y; });
    return qMin(int(it - m_pages.cbegin()), int(m_pages.size()) - 1);
}

QSize PdfView::fullSize(int page) const {
    return (m_pages.at(page).size() * (window() ? window()->effectiveDevicePixelRatio() : 1.0)).toSize();
}

QSize PdfView::baseSize(int page) const {
    const QSize full = fullSize(page);
    const qreal factor = std::min({std::sqrt(kMaxBasePixels / (qreal(full.width()) * full.height())),
                                   kMaxBaseSide / full.width(), kMaxBaseSide / full.height()});
    if (factor >= 1.0) return full;
    return QSize(int(full.width() * factor), int(full.height() * factor));
}

void PdfView::schedule() {
    if (!m_document || m_document->status() != PdfDocument::Ready || !window() || m_pages.isEmpty() || height() <= 0) return;
    const int first = pageAt(m_scrollY);
    const int last = pageAt(m_scrollY + height());
    m_base.removeIf([first, last](const QHash<int, Picture>::iterator& it) { return it.key() < first - 1 || it.key() > last + 1; });
    m_detail.removeIf([first, last](const QHash<int, Picture>::iterator& it) { return it.key() < first || it.key() > last; });
    m_document->keepText(first - 1, last + 1);
    for (int page = first; page <= last; ++page) {
        if (renderBase(page)) return;
    }
    for (int page = first; page <= last; ++page) {
        if (renderDetail(page)) return;
    }
    for (int page = first; page <= last; ++page) {
        if (m_document->pageText(page)) continue;
        m_document->requestText(page);
        return;
    }
    for (const int page : {last + 1, first - 1}) {
        if (page >= 0 && page < m_pages.size() && renderBase(page)) return;
    }
}

bool PdfView::renderBase(int page) {
    const QSize full = baseSize(page);
    const auto it = m_base.constFind(page);
    if (it != m_base.cend() && it->full == full) return false;
    m_document->render(page, full, QRect(QPoint(), full));
    return true;
}

bool PdfView::renderDetail(int page) {
    const QSize full = fullSize(page);
    if (full == baseSize(page)) return false;
    const QRectF& rect = m_pages.at(page);
    const qreal ratio = full.width() / rect.width();
    const QRectF view((m_scrollX - rect.x()) * ratio, (m_scrollY - rect.y()) * ratio, width() * ratio, height() * ratio);
    const QRect visible = view.toAlignedRect() & QRect(QPoint(), full);
    if (visible.isEmpty()) return false;
    const auto it = m_detail.constFind(page);
    if (it != m_detail.cend() && it->full == full && it->clip.contains(visible)) return false;
    const int dx = int(visible.width() * kDetailMargin);
    const int dy = int(visible.height() * kDetailMargin);
    m_document->render(page, full, visible.adjusted(-dx, -dy, dx, dy) & QRect(QPoint(), full));
    return true;
}

void PdfView::takePicture(int page, const QImage& image, const QSize& full, const QRect& clip) {
    const bool whole = clip == QRect(QPoint(), full) && qreal(full.width()) * full.height() <= kMaxBasePixels
        && qMax(full.width(), full.height()) <= kMaxBaseSide;
    (whole ? m_base : m_detail).insert(page, Picture{image, full, clip});
    update();
}

void PdfView::reveal(int page, const QRectF& rect) {
    if (page >= m_pages.size()) return;
    const qreal scale = m_zoom * kPointScale;
    const QRectF target(m_pages.at(page).topLeft() + rect.topLeft() * scale, rect.size() * scale);
    if (QRectF(m_scrollX, m_scrollY, width(), height()).contains(target)) return;
    const bool across = target.left() >= m_scrollX && target.right() <= m_scrollX + width();
    requestScroll(across ? m_scrollX : target.center().x() - width() / 2, target.top() - height() / 3);
}

PdfView::Spot PdfView::spotAt(qreal x, qreal y) const {
    const QPointF at(x + m_scrollX, y + m_scrollY);
    const int page = pageAt(at.y());
    return {page, (at - m_pages.at(page).topLeft()) / (m_zoom * kPointScale)};
}

void PdfView::press(qreal x, qreal y, bool extend) {
    if (m_pages.isEmpty()) return;
    if (!extend || m_anchor.page < 0) {
        m_anchor = spotAt(x, y);
        m_anchorCaret.reset();
        m_document->clearSelection();
    }
    m_selecting = true;
    drag(x, y);
}

void PdfView::drag(qreal x, qreal y) {
    if (!m_selecting || m_pages.isEmpty()) return;
    m_head = spotAt(x, y);
    m_headCaret.reset();
    m_selectionPending = true;
    applySelection();
}

void PdfView::applySelection() {
    const auto resolve = [this](const Spot& spot, std::optional<Caret>& caret) {
        if (caret) return true;
        if (const PageText* text = m_document->pageText(spot.page)) caret = Caret{spot.page, caretAt(*text, spot.point)};
        else m_document->requestText(spot.page);
        return caret.has_value();
    };
    const bool anchored = resolve(m_anchor, m_anchorCaret);
    if (!resolve(m_head, m_headCaret) || !anchored) return;
    m_selectionPending = false;
    m_document->setSelection(*m_anchorCaret, *m_headCaret);
}

void PdfView::updateCurrentPage() {
    const int page = m_pages.isEmpty() ? 0 : pageAt(m_scrollY + height() / 2);
    if (page == m_currentPage) return;
    m_currentPage = page;
    emit currentPageChanged();
    updatePageReadable();
}

void PdfView::updatePageReadable() {
    bool readable = false;
    if (m_document && PdfDocument::canReadPages() && m_document->status() == PdfDocument::Ready && !m_document->reading()) {
        const PageText* text = m_document->pageText(m_currentPage);
        readable = text && !text->recognized
            && std::all_of(text->codes.cbegin(), text->codes.cend(), [](char32_t code) { return QChar::isSpace(code); });
    }
    if (readable == m_pageReadable) return;
    m_pageReadable = readable;
    emit pageReadableChanged();
}

QSGNode* PdfView::updatePaintNode(QSGNode* node, UpdatePaintNodeData*) {
    auto* root = node ? static_cast<PdfRootNode*>(node) : new PdfRootNode;
    while (QSGNode* child = root->firstChild()) {
        root->removeChildNode(child);
        delete child;
    }
    QSet<qint64> used;
    const qreal dpr = window()->effectiveDevicePixelRatio();

    const auto fill = [this, root](const QRectF& rect, const QColor& color) {
        QSGRectangleNode* quad = window()->createRectangleNode();
        quad->setRect(rect);
        quad->setColor(color);
        root->appendChildNode(quad);
    };
    const auto draw = [this, root, &used](const Picture& picture, const QRectF& page) {
        if (picture.image.isNull()) return;
        const qint64 key = picture.image.cacheKey();
        std::unique_ptr<QSGTexture>& texture = root->textures[key];
        if (!texture) texture.reset(window()->createTextureFromImage(picture.image, QQuickWindow::TextureIsOpaque));
        if (!texture) return;
        const qreal scale = page.width() / picture.full.width();
        QSGImageNode* image = window()->createImageNode();
        image->setTexture(texture.get());
        image->setFiltering(QSGTexture::Linear);
        image->setSourceRect(QRectF(QPointF(), QSizeF(picture.image.size())));
        image->setRect(QRectF(page.topLeft() + QPointF(picture.clip.topLeft()) * scale, QSizeF(picture.clip.size()) * scale));
        root->appendChildNode(image);
        used.insert(key);
    };

    if (m_document && !m_pages.isEmpty()) {
        const int last = pageAt(m_scrollY + height());
        for (int i = pageAt(m_scrollY); i <= last; ++i) {
            const QSize full = fullSize(i);
            const QPointF corner = (m_pages.at(i).topLeft() - QPointF(m_scrollX, m_scrollY)) * dpr;
            const QRectF page(QPointF(std::round(corner.x()), std::round(corner.y())) / dpr, QSizeF(full) / dpr);
            fill(page, Qt::white);
            if (const auto base = m_base.constFind(i); base != m_base.cend()) draw(*base, page);
            if (const auto detail = m_detail.constFind(i); detail != m_detail.cend() && detail->full == full) draw(*detail, page);

            const qreal scale = page.width() / m_document->pageSize(i).width();
            const auto mark = [&fill, &page, scale](const QRectF& box, const QColor& color) {
                fill(QRectF(page.topLeft() + box.topLeft() * scale, box.size() * scale), color);
            };
            for (const QRectF& box : m_document->selectionRects(i)) mark(box, QColor(0, 104, 255, 72));
            const QList<QList<QRectF>> hits = m_document->hitsOn(i);
            const int current = m_document->currentHitOn(i);
            for (int hit = 0; hit < hits.size(); ++hit) {
                const QColor color = hit == current ? QColor(255, 128, 0, 130) : QColor(255, 204, 0, 90);
                for (const QRectF& box : hits.at(hit)) mark(box, color);
            }
        }
    }

    std::erase_if(root->textures, [&used](const auto& entry) { return !used.contains(entry.first); });
    return root;
}

void PdfView::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) relayout(QPointF(width() / 2, 0));
}

void PdfView::itemChange(ItemChange change, const ItemChangeData& value) {
    QQuickItem::itemChange(change, value);
    if ((change == ItemSceneChange && value.window) || change == ItemDevicePixelRatioHasChanged) moved();
}

}
