#pragma once

#include <QCborMap>
#include <QHash>
#include <QImage>
#include <QMap>
#include <QObject>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <QSizeF>
#include <QString>

#include <compare>
#include <functional>
#include <utility>

namespace Zalos::Core::Platform {
class HelperProcess;
}

namespace Zalos::Core::Pdf {

struct RecognizedWord {
    QString text;
    QRectF rect;
};

using RecognizedLines = QList<QList<RecognizedWord>>;
using PageReader = std::function<void(const QImage& page, std::function<void(const RecognizedLines&)> done)>;

struct PageText {
    QList<char32_t> codes;
    QList<QRectF> boxes;
    bool recognized{false};
};

struct Caret {
    int page{-1};
    int index{0};

    auto operator<=>(const Caret&) const = default;
};

class PdfDocument : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged FINAL)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged FINAL)
    Q_PROPERTY(Failure failure READ failure NOTIFY statusChanged FINAL)
    Q_PROPERTY(bool passwordRejected READ passwordRejected NOTIFY statusChanged FINAL)
    Q_PROPERTY(int pageCount READ pageCount NOTIFY statusChanged FINAL)
    Q_PROPERTY(QString title READ title NOTIFY statusChanged FINAL)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged FINAL)
    Q_PROPERTY(QString searchText READ searchText NOTIFY searchChanged FINAL)
    Q_PROPERTY(bool searching READ searching NOTIFY searchChanged FINAL)
    Q_PROPERTY(int hitCount READ hitCount NOTIFY searchChanged FINAL)
    Q_PROPERTY(int currentHit READ currentHit NOTIFY searchChanged FINAL)
    Q_PROPERTY(bool reading READ reading NOTIFY readingChanged FINAL)

public:
    enum Status { Empty, Loading, Ready, NeedsPassword, Failed };
    Q_ENUM(Status)
    enum Failure { NoFailure, Broken, NoEngine, Crashed };
    Q_ENUM(Failure)

    explicit PdfDocument(QObject* parent = nullptr);
    ~PdfDocument() override;

    static void setPageReader(PageReader reader) { s_reader = std::move(reader); }
    static bool canReadPages() { return bool(s_reader); }

    QString source() const { return m_source; }
    void setSource(const QString& path);
    Status status() const { return m_status; }
    Failure failure() const { return m_failure; }
    bool passwordRejected() const { return m_passwordRejected; }
    int pageCount() const { return int(m_pageSizes.size()); }
    QString title() const { return m_title; }
    bool hasSelection() const { return m_anchor.page >= 0 && m_anchor != m_head; }
    QString searchText() const { return m_query; }
    bool searching() const { return !m_query.isEmpty() && m_searched < pageCount(); }
    int hitCount() const;
    int currentHit() const;
    bool reading() const { return m_readingPage >= 0; }

    Q_INVOKABLE void unlock(const QString& password);
    Q_INVOKABLE bool search(const QString& query, int fromPage);
    Q_INVOKABLE void nextHit() { step(1); }
    Q_INVOKABLE void previousHit() { step(-1); }
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void clearSelection() { setSelection({}, {}); }
    Q_INVOKABLE void copySelection();
    Q_INVOKABLE void readPage(int page);

    QSizeF pageSize(int page) const { return m_pageSizes.value(page); }
    const PageText* pageText(int page) const;
    void keepText(int first, int last);
    void render(int page, const QSize& full, const QRect& clip);
    void requestText(int page);
    void setSelection(const Caret& anchor, const Caret& head);
    QList<QRectF> selectionRects(int page) const;
    QList<QList<QRectF>> hitsOn(int page) const { return m_hits.value(page); }
    int currentHitOn(int page) const { return m_hit.page == page ? m_hit.index : -1; }

signals:
    void sourceChanged();
    void statusChanged();
    void selectionChanged();
    void searchChanged();
    void readingChanged();
    void copied();
    void idle();
    void rendered(int page, const QImage& image, const QSize& full, const QRect& clip);
    void textReady(int page);
    void hitFocused(int page, const QRectF& rect);

private:
    void reset();
    void fail(Failure failure);
    void send(const QCborMap& message);
    void sendOpen(const QString& password);
    void sendRender(int page, const QSize& full, const QRect& clip, bool read);
    void sendRead();
    void sendCopy();
    void handle(const QCborMap& reply);
    void takePicture(const QCborMap& reply);
    void takeHits(const QCborMap& reply);
    void addHits(int page, const QList<QList<QRectF>>& hits);
    void recognize(int page, const QImage& image);
    void setRecognized(int page, const RecognizedLines& lines, qreal scale);
    void pump();
    void continueSearch();
    void step(int direction);
    int nextSearchPage() const { return (m_searchStart + m_searched) % pageCount(); }

    static inline PageReader s_reader;

    Platform::HelperProcess* m_helper{nullptr};
    QString m_source;
    Status m_status{Empty};
    Failure m_failure{NoFailure};
    bool m_busy{false};
    bool m_passwordTried{false};
    bool m_passwordRejected{false};
    quint64 m_generation{0};
    QList<QSizeF> m_pageSizes;
    QString m_title;
    QHash<int, PageText> m_text;
    Caret m_anchor;
    Caret m_head;
    bool m_copyPending{false};
    int m_readingPage{-1};
    bool m_readSent{false};
    QString m_query;
    QMap<int, QList<QList<QRectF>>> m_hits;
    Caret m_hit;
    int m_searchStart{0};
    int m_searched{0};
};

}
