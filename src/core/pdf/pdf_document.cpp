#include "pdf_document.h"

#include "pdf/pdf_text.h"
#include "platform/helper_process.h"

#include <QCborArray>
#include <QClipboard>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QPointer>

#include <algorithm>
#include <climits>
#include <cstring>
#include <utility>

namespace Zalos::Core::Pdf {

namespace {

constexpr qreal kReadScale = 200.0 / 72.0;
constexpr qreal kMaxReadSide = 3000.0;

int number(const QCborMap& message, const char* key) {
    return int(message.value(QLatin1String(key)).toInteger());
}

QList<QRectF> toRects(const QByteArray& bytes) {
    float edges[4];
    QList<QRectF> rects;
    rects.reserve(bytes.size() / qsizetype(sizeof(edges)));
    for (qsizetype at = 0; at + qsizetype(sizeof(edges)) <= bytes.size(); at += sizeof(edges)) {
        std::memcpy(edges, bytes.constData() + at, sizeof(edges));
        rects.append(QRectF(QPointF(edges[0], edges[1]), QPointF(edges[2], edges[3])));
    }
    return rects;
}

void appendBox(QList<QRectF>& lines, const QRectF& box) {
    if (box.isEmpty()) return;
    if (!lines.isEmpty()) {
        QRectF& last = lines.last();
        const qreal overlap = qMin(last.bottom(), box.bottom()) - qMax(last.top(), box.top());
        if (overlap > box.height() / 2 && box.left() >= last.left() && box.left() - last.right() < box.height() * 2) {
            last = last.united(box);
            return;
        }
    }
    lines.append(box);
}

}

PdfDocument::PdfDocument(QObject* parent) : QObject(parent) {}

PdfDocument::~PdfDocument() {
    if (!m_helper) return;
    m_helper->disconnect(this);
    m_helper->kill();
}

void PdfDocument::setSource(const QString& path) {
    if (path == m_source) return;
    reset();
    m_source = path;
    if (!path.isEmpty()) {
        m_status = Loading;
        m_helper = new Platform::HelperProcess(QStringLiteral("pdf"), this);
        connect(m_helper, &Platform::HelperProcess::received, this, &PdfDocument::handle);
        connect(m_helper, &Platform::HelperProcess::finished, this, [this] {
            if (m_status != Failed) fail(Crashed);
        });
    }
    emit sourceChanged();
    emit statusChanged();
    emit selectionChanged();
    emit searchChanged();
    emit readingChanged();
    if (m_helper) sendOpen(QString());
}

void PdfDocument::reset() {
    ++m_generation;
    if (m_helper) {
        m_helper->disconnect(this);
        m_helper->kill();
        m_helper->deleteLater();
        m_helper = nullptr;
    }
    m_status = Empty;
    m_failure = NoFailure;
    m_busy = false;
    m_passwordTried = false;
    m_passwordRejected = false;
    m_pageSizes.clear();
    m_title.clear();
    m_text.clear();
    m_anchor = {};
    m_head = {};
    m_copyPending = false;
    m_readingPage = -1;
    m_query.clear();
    m_hits.clear();
    m_hit = {};
    m_searched = 0;
}

void PdfDocument::fail(Failure failure) {
    m_status = Failed;
    m_failure = failure;
    m_busy = false;
    m_copyPending = false;
    m_readingPage = -1;
    if (m_helper) m_helper->kill();
    emit statusChanged();
    emit readingChanged();
}

void PdfDocument::send(const QCborMap& message) {
    m_busy = true;
    m_helper->send(message);
}

void PdfDocument::sendOpen(const QString& password) {
    send({{QLatin1String("type"), QLatin1String("open")},
          {QLatin1String("path"), m_source},
          {QLatin1String("password"), password}});
}

void PdfDocument::unlock(const QString& password) {
    if (m_status != NeedsPassword || password.isEmpty()) return;
    m_passwordTried = true;
    m_passwordRejected = false;
    m_status = Loading;
    emit statusChanged();
    sendOpen(password);
}

void PdfDocument::sendRender(int page, const QSize& full, const QRect& clip, bool read) {
    send({{QLatin1String("type"), QLatin1String("render")},
          {QLatin1String("page"), page},
          {QLatin1String("width"), full.width()},
          {QLatin1String("height"), full.height()},
          {QLatin1String("x"), clip.x()},
          {QLatin1String("y"), clip.y()},
          {QLatin1String("w"), clip.width()},
          {QLatin1String("h"), clip.height()},
          {QLatin1String("read"), read}});
}

void PdfDocument::render(int page, const QSize& full, const QRect& clip) {
    if (!m_busy && m_status == Ready) sendRender(page, full, clip, false);
}

void PdfDocument::requestText(int page) {
    if (m_busy || m_status != Ready || m_text.contains(page)) return;
    send({{QLatin1String("type"), QLatin1String("text")}, {QLatin1String("page"), page}});
}

void PdfDocument::handle(const QCborMap& reply) {
    m_busy = false;
    const QString type = reply.value(QLatin1String("type")).toString();
    if (type == QLatin1String("failed")) {
        const QString error = reply.value(QLatin1String("error")).toString();
        if (error != QLatin1String("password")) {
            fail(error == QLatin1String("unavailable") ? NoEngine : Broken);
            return;
        }
        m_status = NeedsPassword;
        m_passwordRejected = m_passwordTried;
        emit statusChanged();
        return;
    }
    if (type == QLatin1String("opened")) {
        const QByteArray bytes = reply.value(QLatin1String("sizes")).toByteArray();
        float size[2];
        for (qsizetype at = 0; at + qsizetype(sizeof(size)) <= bytes.size(); at += sizeof(size)) {
            std::memcpy(size, bytes.constData() + at, sizeof(size));
            m_pageSizes.append(QSizeF(size[0], size[1]));
        }
        m_title = reply.value(QLatin1String("title")).toString();
        m_status = Ready;
        emit statusChanged();
    } else if (type == QLatin1String("rendered")) {
        takePicture(reply);
    } else if (type == QLatin1String("text")) {
        const QByteArray bytes = reply.value(QLatin1String("codes")).toByteArray();
        PageText text;
        text.codes.resize(bytes.size() / qsizetype(sizeof(char32_t)));
        std::memcpy(text.codes.data(), bytes.constData(), size_t(text.codes.size()) * sizeof(char32_t));
        text.boxes = toRects(reply.value(QLatin1String("boxes")).toByteArray());
        const int page = number(reply, "page");
        m_text.insert(page, text);
        emit textReady(page);
    } else if (type == QLatin1String("found")) {
        takeHits(reply);
    } else if (type == QLatin1String("copied")) {
        const QString text = reply.value(QLatin1String("text")).toString();
        if (!text.isEmpty()) {
            QGuiApplication::clipboard()->setText(text);
            emit copied();
        }
    }
    pump();
}

void PdfDocument::takePicture(const QCborMap& reply) {
    const int page = number(reply, "page");
    const QSize full(number(reply, "width"), number(reply, "height"));
    const QRect clip(number(reply, "x"), number(reply, "y"), number(reply, "w"), number(reply, "h"));
    const QByteArray pixels = reply.value(QLatin1String("pixels")).toByteArray();
    QImage image;
    if (!pixels.isEmpty() && pixels.size() == qsizetype(clip.width()) * clip.height() * 4) {
        image = QImage(reinterpret_cast<const uchar*>(pixels.constData()), clip.width(), clip.height(), clip.width() * 4,
                       QImage::Format_RGB32)
                    .copy();
    }
    if (reply.value(QLatin1String("read")).toBool()) recognize(page, image);
    else emit rendered(page, image, full, clip);
}

void PdfDocument::pump() {
    if (m_busy || m_status != Ready) return;
    if (m_copyPending) {
        sendCopy();
        return;
    }
    if (m_readingPage >= 0 && !m_readSent) {
        sendRead();
        return;
    }
    emit idle();
    if (!m_busy) continueSearch();
}

bool PdfDocument::search(const QString& query, int fromPage) {
    const QString wanted = query.simplified();
    if (m_status != Ready || wanted == m_query) return false;
    m_query = wanted;
    m_hits.clear();
    m_hit = {};
    m_searched = 0;
    m_searchStart = qBound(0, fromPage, pageCount() - 1);
    emit searchChanged();
    pump();
    return true;
}

void PdfDocument::continueSearch() {
    while (!m_busy && searching()) {
        const int page = nextSearchPage();
        const PageText* text = pageText(page);
        if (!text || !text->recognized) {
            send({{QLatin1String("type"), QLatin1String("search")},
                  {QLatin1String("page"), page},
                  {QLatin1String("query"), m_query}});
            return;
        }
        QList<QList<QRectF>> hits;
        for (const Match& match : findMatches(text->codes, m_query)) {
            QList<QRectF> rects;
            for (int i = match.first; i <= match.last; ++i) appendBox(rects, text->boxes.value(i));
            if (!rects.isEmpty()) hits.append(rects);
        }
        addHits(page, hits);
    }
}

void PdfDocument::takeHits(const QCborMap& reply) {
    const int page = number(reply, "page");
    if (!searching() || page != nextSearchPage() || reply.value(QLatin1String("query")).toString() != m_query) return;
    QList<QList<QRectF>> hits;
    const QCborArray found = reply.value(QLatin1String("hits")).toArray();
    for (const auto& hit : found) hits.append(toRects(hit.toByteArray()));
    addHits(page, hits);
}

void PdfDocument::addHits(int page, const QList<QList<QRectF>>& hits) {
    ++m_searched;
    if (!hits.isEmpty()) m_hits.insert(page, hits);
    const bool first = m_hit.page < 0 && !hits.isEmpty();
    if (first) m_hit = {page, 0};
    emit searchChanged();
    if (first) emit hitFocused(page, hits.first().first());
}

int PdfDocument::hitCount() const {
    int count = 0;
    for (const auto& hits : m_hits) count += int(hits.size());
    return count;
}

int PdfDocument::currentHit() const {
    if (m_hit.page < 0) return 0;
    int before = 0;
    for (auto it = m_hits.cbegin(); it != m_hits.cend() && it.key() < m_hit.page; ++it) before += int(it->size());
    return before + m_hit.index + 1;
}

void PdfDocument::step(int direction) {
    auto it = m_hits.constFind(m_hit.page);
    if (it == m_hits.cend()) return;
    int index = m_hit.index + direction;
    if (index >= it->size()) {
        if (++it == m_hits.cend()) it = m_hits.cbegin();
        index = 0;
    } else if (index < 0) {
        if (it == m_hits.cbegin()) it = m_hits.cend();
        --it;
        index = int(it->size()) - 1;
    }
    m_hit = {it.key(), index};
    emit searchChanged();
    emit hitFocused(it.key(), it->at(index).first());
}

const PageText* PdfDocument::pageText(int page) const {
    const auto it = m_text.constFind(page);
    return it == m_text.cend() ? nullptr : &it.value();
}

void PdfDocument::keepText(int first, int last) {
    m_text.removeIf([first, last](const QHash<int, PageText>::iterator& it) {
        return !it->recognized && (it.key() < first || it.key() > last);
    });
}

void PdfDocument::setSelection(const Caret& anchor, const Caret& head) {
    if (anchor == m_anchor && head == m_head) return;
    m_anchor = anchor;
    m_head = head;
    emit selectionChanged();
}

void PdfDocument::selectAll() {
    if (m_status == Ready) setSelection({0, 0}, {pageCount() - 1, INT_MAX});
}

QList<QRectF> PdfDocument::selectionRects(int page) const {
    QList<QRectF> rects;
    const auto [from, to] = std::minmax(m_anchor, m_head);
    const PageText* text = pageText(page);
    if (!hasSelection() || !text || page < from.page || page > to.page) return rects;
    const int size = int(text->boxes.size());
    const int last = page == to.page ? qMin(to.index, size) : size;
    for (int i = page == from.page ? from.index : 0; i < last; ++i) appendBox(rects, text->boxes.at(i));
    return rects;
}

void PdfDocument::copySelection() {
    if (!hasSelection()) return;
    m_copyPending = true;
    pump();
}

void PdfDocument::sendCopy() {
    m_copyPending = false;
    const auto [from, to] = std::minmax(m_anchor, m_head);
    QCborMap own;
    for (auto it = m_text.cbegin(); it != m_text.cend(); ++it) {
        if (!it->recognized || it.key() < from.page || it.key() > to.page) continue;
        const qsizetype size = it->codes.size();
        const qsizetype first = it.key() == from.page ? qMin<qsizetype>(from.index, size) : 0;
        const qsizetype last = it.key() == to.page ? qMin<qsizetype>(to.index, size) : size;
        own.insert(qint64(it.key()), QString::fromUcs4(it->codes.constData() + first, qMax<qsizetype>(0, last - first)));
    }
    send({{QLatin1String("type"), QLatin1String("copy")},
          {QLatin1String("fromPage"), from.page},
          {QLatin1String("fromChar"), from.index},
          {QLatin1String("toPage"), to.page},
          {QLatin1String("toChar"), to.index},
          {QLatin1String("own"), own}});
}

void PdfDocument::readPage(int page) {
    if (!s_reader || m_status != Ready || reading() || page < 0 || page >= pageCount()) return;
    m_readingPage = page;
    m_readSent = false;
    emit readingChanged();
    pump();
}

void PdfDocument::sendRead() {
    const QSizeF size = pageSize(m_readingPage);
    const QSize full = (size * qMin(kReadScale, kMaxReadSide / qMax(size.width(), size.height()))).toSize();
    m_readSent = true;
    sendRender(m_readingPage, full, QRect(QPoint(), full), true);
}

void PdfDocument::recognize(int page, const QImage& image) {
    if (image.isNull() || !s_reader) {
        m_readingPage = -1;
        emit readingChanged();
        return;
    }
    const qreal scale = image.width() / pageSize(page).width();
    const QPointer<PdfDocument> self(this);
    s_reader(image, [self, generation = m_generation, page, scale](const RecognizedLines& lines) {
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [self, generation, page, scale, lines] {
                if (self && self->m_generation == generation) self->setRecognized(page, lines, scale);
            },
            Qt::QueuedConnection);
    });
}

void PdfDocument::setRecognized(int page, const RecognizedLines& lines, qreal scale) {
    PageText text;
    text.recognized = true;
    const auto add = [&text](char32_t code, const QRectF& box) {
        text.codes.append(code);
        text.boxes.append(box);
    };
    for (const QList<RecognizedWord>& line : lines) {
        if (!text.codes.isEmpty()) add(U'\n', QRectF());
        QRectF previous;
        for (const RecognizedWord& word : line) {
            const QRectF rect(word.rect.topLeft() / scale, word.rect.size() / scale);
            if (!previous.isNull())
                add(U' ', QRectF(previous.right(), previous.top(), qMax(0.0, rect.left() - previous.right()), previous.height()));
            const auto codes = word.text.toUcs4();
            const qreal width = rect.width() / qMax<qsizetype>(1, codes.size());
            for (qsizetype i = 0; i < codes.size(); ++i)
                add(char32_t(codes.at(i)), QRectF(rect.x() + i * width, rect.y(), width, rect.height()));
            previous = rect;
        }
    }
    m_text.insert(page, text);
    m_readingPage = -1;
    if (!m_query.isEmpty()) {
        const QString query = std::exchange(m_query, {});
        search(query, page);
    }
    emit textReady(page);
    emit readingChanged();
}

}
