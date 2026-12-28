#include "pdf_helper.h"

#include "pdf/pdf_text.h"
#include "platform/helper_process.h"

#include <QCborArray>
#include <QCborMap>
#include <QFile>
#include <QLibrary>
#include <QSize>
#include <QStringList>

#include <fpdf_doc.h>
#include <fpdf_flatten.h>
#include <fpdf_text.h>
#include <fpdfview.h>

#include <array>
#include <climits>
#include <cstdlib>

#define ZALOS_PDFIUM_FUNCTIONS(apply) \
    apply(FPDF_InitLibrary) \
    apply(FPDF_GetLastError) \
    apply(FPDF_LoadCustomDocument) \
    apply(FPDF_CloseDocument) \
    apply(FPDF_GetPageCount) \
    apply(FPDF_GetPageSizeByIndexF) \
    apply(FPDF_GetMetaText) \
    apply(FPDF_LoadPage) \
    apply(FPDF_ClosePage) \
    apply(FPDF_PageToDevice) \
    apply(FPDFPage_Flatten) \
    apply(FPDFBitmap_CreateEx) \
    apply(FPDFBitmap_Destroy) \
    apply(FPDF_RenderPageBitmap) \
    apply(FPDFText_LoadPage) \
    apply(FPDFText_ClosePage) \
    apply(FPDFText_CountChars) \
    apply(FPDFText_GetUnicode) \
    apply(FPDFText_GetLooseCharBox) \
    apply(FPDFText_GetText) \
    apply(FPDFText_CountRects) \
    apply(FPDFText_GetRect)

namespace pdfium {
#define ZALOS_PDFIUM_DECLARE(name) decltype(&::name) name = nullptr;
ZALOS_PDFIUM_FUNCTIONS(ZALOS_PDFIUM_DECLARE)
#undef ZALOS_PDFIUM_DECLARE
}

namespace Zalos::Core::Pdf {

namespace {

constexpr int kTextUnitsPerPoint = 20;
constexpr int kMaxRenderSide = 8192;

bool loadPdfium() {
    static QLibrary library(QStringLiteral("pdfium"));
    bool loaded = library.load();
#define ZALOS_PDFIUM_RESOLVE(name) \
    loaded = loaded && (pdfium::name = reinterpret_cast<decltype(&::name)>(library.resolve(#name)));
    ZALOS_PDFIUM_FUNCTIONS(ZALOS_PDFIUM_RESOLVE)
#undef ZALOS_PDFIUM_RESOLVE
    if (loaded) pdfium::FPDF_InitLibrary();
    return loaded;
}

int readBlock(void* param, unsigned long position, unsigned char* buffer, unsigned long size) {
    auto* file = static_cast<QFile*>(param);
    return file->seek(qint64(position)) && file->read(reinterpret_cast<char*>(buffer), qint64(size)) == qint64(size);
}

int number(const QCborMap& message, const char* key) {
    return int(message.value(QLatin1String(key)).toInteger());
}

class Session {
public:
    ~Session() {
        closePage();
        if (m_document) pdfium::FPDF_CloseDocument(m_document);
    }

    void open(QCborMap& message);
    void render(QCborMap& message);
    void text(QCborMap& message);
    void search(QCborMap& message);
    void copy(QCborMap& message);

private:
    bool loadPage(int index);
    FPDF_TEXTPAGE textPage(int index);
    void closePage();
    void appendRect(QByteArray& out, double left, double top, double right, double bottom) const;
    QList<char32_t> codes(FPDF_TEXTPAGE page) const;

    QFile m_file;
    FPDF_DOCUMENT m_document{nullptr};
    FPDF_PAGE m_page{nullptr};
    FPDF_TEXTPAGE m_text{nullptr};
    int m_index{-1};
    QSize m_units;
};

void Session::open(QCborMap& message) {
    const QByteArray password = message.value(QLatin1String("password")).toString().toUtf8();
    m_file.setFileName(message.value(QLatin1String("path")).toString());
    message = QCborMap{{QLatin1String("type"), QLatin1String("failed")}, {QLatin1String("error"), QLatin1String("broken")}};
    if (!m_file.open(QIODevice::ReadOnly) || m_file.size() > qint64(INT_MAX)) return;
    FPDF_FILEACCESS access{};
    access.m_FileLen = static_cast<unsigned long>(m_file.size());
    access.m_GetBlock = readBlock;
    access.m_Param = &m_file;
    m_document = pdfium::FPDF_LoadCustomDocument(&access, password.isEmpty() ? nullptr : password.constData());
    if (!m_document) {
        if (pdfium::FPDF_GetLastError() == FPDF_ERR_PASSWORD)
            message.insert(QLatin1String("error"), QLatin1String("password"));
        m_file.close();
        return;
    }
    const int count = pdfium::FPDF_GetPageCount(m_document);
    if (count <= 0) return;
    QByteArray sizes;
    sizes.reserve(count * qsizetype(2 * sizeof(float)));
    for (int i = 0; i < count; ++i) {
        FS_SIZEF size{595.0f, 842.0f};
        pdfium::FPDF_GetPageSizeByIndexF(m_document, i, &size);
        sizes.append(reinterpret_cast<const char*>(&size.width), sizeof(float));
        sizes.append(reinterpret_cast<const char*>(&size.height), sizeof(float));
    }
    QString title;
    const unsigned long bytes = pdfium::FPDF_GetMetaText(m_document, "Title", nullptr, 0);
    if (bytes > sizeof(char16_t)) {
        QList<char16_t> buffer(qsizetype(bytes / sizeof(char16_t)));
        pdfium::FPDF_GetMetaText(m_document, "Title", buffer.data(), bytes);
        title = QString::fromUtf16(buffer.constData(), buffer.size() - 1);
    }
    message = QCborMap{{QLatin1String("type"), QLatin1String("opened")},
                       {QLatin1String("sizes"), sizes},
                       {QLatin1String("title"), title}};
}

bool Session::loadPage(int index) {
    if (m_page && index == m_index) return true;
    closePage();
    if (!m_document) return false;
    m_page = pdfium::FPDF_LoadPage(m_document, index);
    if (!m_page) return false;
    if (pdfium::FPDFPage_Flatten(m_page, FLAT_NORMALDISPLAY) == FLATTEN_SUCCESS) {
        pdfium::FPDF_ClosePage(m_page);
        m_page = pdfium::FPDF_LoadPage(m_document, index);
        if (!m_page) return false;
    }
    FS_SIZEF size{};
    pdfium::FPDF_GetPageSizeByIndexF(m_document, index, &size);
    m_units = QSize(qRound(size.width * kTextUnitsPerPoint), qRound(size.height * kTextUnitsPerPoint));
    m_index = index;
    return true;
}

FPDF_TEXTPAGE Session::textPage(int index) {
    if (!loadPage(index)) return nullptr;
    if (!m_text) m_text = pdfium::FPDFText_LoadPage(m_page);
    return m_text;
}

void Session::closePage() {
    if (m_text) pdfium::FPDFText_ClosePage(m_text);
    if (m_page) pdfium::FPDF_ClosePage(m_page);
    m_text = nullptr;
    m_page = nullptr;
    m_index = -1;
}

void Session::appendRect(QByteArray& out, double left, double top, double right, double bottom) const {
    int x0 = 0;
    int y0 = 0;
    int x1 = 0;
    int y1 = 0;
    pdfium::FPDF_PageToDevice(m_page, 0, 0, m_units.width(), m_units.height(), 0, left, top, &x0, &y0);
    pdfium::FPDF_PageToDevice(m_page, 0, 0, m_units.width(), m_units.height(), 0, right, bottom, &x1, &y1);
    const std::array<float, 4> rect{float(qMin(x0, x1)) / kTextUnitsPerPoint, float(qMin(y0, y1)) / kTextUnitsPerPoint,
                                    float(qMax(x0, x1)) / kTextUnitsPerPoint, float(qMax(y0, y1)) / kTextUnitsPerPoint};
    out.append(reinterpret_cast<const char*>(rect.data()), sizeof(rect));
}

QList<char32_t> Session::codes(FPDF_TEXTPAGE page) const {
    const int count = qMax(0, pdfium::FPDFText_CountChars(page));
    QList<char32_t> list(count);
    for (int i = 0; i < count; ++i) list[i] = char32_t(pdfium::FPDFText_GetUnicode(page, i));
    return list;
}

void Session::render(QCborMap& message) {
    const int width = number(message, "width");
    const int height = number(message, "height");
    const int x = number(message, "x");
    const int y = number(message, "y");
    const int w = number(message, "w");
    const int h = number(message, "h");
    QByteArray pixels;
    if (loadPage(number(message, "page")) && w > 0 && h > 0 && w <= kMaxRenderSide && h <= kMaxRenderSide) {
        pixels = QByteArray(qsizetype(w) * h * 4, char(0xff));
        if (FPDF_BITMAP bitmap = pdfium::FPDFBitmap_CreateEx(w, h, FPDFBitmap_BGRA, pixels.data(), w * 4)) {
            pdfium::FPDF_RenderPageBitmap(bitmap, m_page, -x, -y, width, height, 0, FPDF_ANNOT);
            pdfium::FPDFBitmap_Destroy(bitmap);
        }
    }
    message.insert(QLatin1String("type"), QLatin1String("rendered"));
    message.insert(QLatin1String("pixels"), pixels);
}

void Session::text(QCborMap& message) {
    QByteArray codeBytes;
    QByteArray boxes;
    if (const FPDF_TEXTPAGE page = textPage(number(message, "page"))) {
        const QList<char32_t> list = codes(page);
        codeBytes = QByteArray(reinterpret_cast<const char*>(list.constData()), list.size() * qsizetype(sizeof(char32_t)));
        boxes.reserve(list.size() * qsizetype(4 * sizeof(float)));
        for (int i = 0; i < list.size(); ++i) {
            FS_RECTF box{};
            if (pdfium::FPDFText_GetLooseCharBox(page, i, &box)) appendRect(boxes, box.left, box.top, box.right, box.bottom);
            else boxes.append(qsizetype(4 * sizeof(float)), '\0');
        }
    }
    message.insert(QLatin1String("codes"), codeBytes);
    message.insert(QLatin1String("boxes"), boxes);
}

void Session::search(QCborMap& message) {
    QCborArray hits;
    if (const FPDF_TEXTPAGE page = textPage(number(message, "page"))) {
        const QString query = message.value(QLatin1String("query")).toString();
        for (const Match& match : findMatches(codes(page), query)) {
            const int rects = pdfium::FPDFText_CountRects(page, match.first, match.last - match.first + 1);
            QByteArray boxes;
            for (int i = 0; i < rects; ++i) {
                double left = 0;
                double top = 0;
                double right = 0;
                double bottom = 0;
                if (pdfium::FPDFText_GetRect(page, i, &left, &top, &right, &bottom))
                    appendRect(boxes, left, top, right, bottom);
            }
            if (!boxes.isEmpty()) hits.append(boxes);
        }
    }
    message.insert(QLatin1String("type"), QLatin1String("found"));
    message.insert(QLatin1String("hits"), hits);
}

void Session::copy(QCborMap& message) {
    const int fromPage = number(message, "fromPage");
    const int toPage = number(message, "toPage");
    const QCborMap own = message.value(QLatin1String("own")).toMap();
    QStringList pages;
    for (int index = fromPage; index <= toPage; ++index) {
        if (own.contains(index)) {
            pages.append(own.value(index).toString());
            continue;
        }
        const FPDF_TEXTPAGE page = textPage(index);
        if (!page) continue;
        const int count = pdfium::FPDFText_CountChars(page);
        const int first = index == fromPage ? number(message, "fromChar") : 0;
        const int last = index == toPage ? qMin(number(message, "toChar"), count) : count;
        if (last <= first) continue;
        QList<unsigned short> buffer(last - first + 1);
        const int written = pdfium::FPDFText_GetText(page, first, last - first, buffer.data());
        if (written > 1) pages.append(QString::fromUtf16(reinterpret_cast<const char16_t*>(buffer.constData()), written - 1));
    }
    message = QCborMap{{QLatin1String("type"), QLatin1String("copied")},
                       {QLatin1String("text"), pages.join(u'\n').normalized(QString::NormalizationForm_C)}};
}

}

int runHelper(int, char*[], Platform::HelperChannel& channel) {
    const bool ready = loadPdfium();
    Session session;
    while (auto message = channel.read()) {
        const QString type = message->value(QLatin1String("type")).toString();
        if (!ready) {
            *message = QCborMap{{QLatin1String("type"), QLatin1String("failed")},
                                {QLatin1String("error"), QLatin1String("unavailable")}};
        } else if (type == QLatin1String("open")) {
            session.open(*message);
        } else if (type == QLatin1String("render")) {
            session.render(*message);
        } else if (type == QLatin1String("text")) {
            session.text(*message);
        } else if (type == QLatin1String("search")) {
            session.search(*message);
        } else if (type == QLatin1String("copy")) {
            session.copy(*message);
        }
        if (!channel.write(*message)) return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

}
