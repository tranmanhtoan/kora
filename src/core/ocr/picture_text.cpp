#include "picture_text.h"

#include "ocr_reader.h"
#include "platform/avatar_image_provider.h"
#include "platform/policy.h"
#include "table_detect.h"
#include "table_export.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace Zalos::Core::Ocr {

namespace {

constexpr qsizetype kCachedPictures = 4;
constexpr double kMinColumnChars = 4;
constexpr double kMaxColumnChars = 32;

QList<std::pair<QString, Page>>& cache() {
    static QList<std::pair<QString, Page>> pages;
    return pages;
}

QString localPicture(const QString& source) {
    const QUrl url(source);
    if (url.isLocalFile()) return url.toLocalFile();
    if (!url.scheme().startsWith(QLatin1String("http"), Qt::CaseInsensitive)) return source;
    const QString local = Platform::AvatarImageProvider::resolveLocalMedia(source);
    if (!local.isEmpty()) return local;
    return Platform::AvatarImageProvider::cacheDirectory() + u'/' + Platform::AvatarImageProvider::cacheKey(url);
}

}

PictureText::PictureText(QObject* parent) : QObject(parent) {}

PictureText::~PictureText() {
    if (m_job) Reader::shared()->cancel(m_job);
}

bool PictureText::supported() const {
    return Platform::Policy::allowed(Platform::PolicyKey::kCopyTextAllowed) && Reader::isSupported();
}

void PictureText::read(const QString& url) {
    if (url == m_url && m_error.isEmpty() && (m_job || m_done)) return;
    reset();
    m_url = url;
    for (const auto& [cached, page] : std::as_const(cache())) {
        if (cached != url) continue;
        setPage(page);
        return;
    }
    m_job = Reader::shared()->readFile(localPicture(url), [this](const Page& page, const QString& error) {
        m_job = 0;
        if (!error.isEmpty()) {
            m_error = error;
            m_done = true;
            emit changed();
            return;
        }
        cache().prepend({m_url, page});
        if (cache().size() > kCachedPictures) cache().removeLast();
        setPage(page);
    });
    emit changed();
}

void PictureText::clear() {
    reset();
    emit changed();
}

void PictureText::reset() {
    if (m_job) Reader::shared()->cancel(m_job);
    m_job = 0;
    m_url.clear();
    m_error.clear();
    m_done = false;
    m_page = {};
    m_words.clear();
    select(-1, -1);
}

void PictureText::setPage(const Page& page) {
    m_page = page;
    m_words.clear();
    for (qsizetype line = 0; line < page.lines.size(); ++line) {
        for (const Word& word : page.lines[line].words) m_words.append({word, line});
    }
    m_done = true;
    select(-1, -1);
    emit changed();
}

QStringList PictureText::lines() const {
    QStringList texts;
    for (const Line& line : m_page.lines) texts << line.text();
    return texts;
}

int PictureText::wordAt(qreal x, qreal y) const {
    for (qsizetype i = 0; i < m_words.size(); ++i) {
        if (m_words[i].word.box.contains({x, y})) return int(i);
    }
    return -1;
}

int PictureText::nearestWord(qreal x, qreal y) const {
    int nearest = -1;
    double best = std::numeric_limits<double>::max();
    for (qsizetype i = 0; i < m_words.size(); ++i) {
        const Box& box = m_words[i].word.box;
        const QPointF local = box.toLocal({x, y});
        const double dx = std::max(std::abs(local.x()) - box.width / 2, 0.0);
        const double dy = std::max(std::abs(local.y()) - box.height / 2, 0.0);
        const double distance = dx * dx + 16 * dy * dy;
        if (distance >= best) continue;
        best = distance;
        nearest = int(i);
    }
    return nearest;
}

QList<PictureBox> PictureText::rectsFor(int from, int to) const {
    QList<PictureBox> boxes;
    if (from > to) std::swap(from, to);
    if (from < 0 || to >= m_words.size()) return boxes;
    for (int i = from; i <= to;) {
        const qsizetype line = m_words[i].line;
        const Box& axis = m_page.lines[line].box;
        double left = std::numeric_limits<double>::max();
        double top = left;
        double right = std::numeric_limits<double>::lowest();
        double bottom = right;
        for (; i <= to && m_words[i].line == line; ++i) {
            const Box& box = m_words[i].word.box;
            const QPointF local = axis.toLocal({box.cx, box.cy});
            left = std::min(left, local.x() - box.width / 2);
            right = std::max(right, local.x() + box.width / 2);
            top = std::min(top, local.y() - box.height / 2);
            bottom = std::max(bottom, local.y() + box.height / 2);
        }
        const QPointF centre = axis.fromLocal({(left + right) / 2, (top + bottom) / 2});
        boxes.append({centre.x(), centre.y(), right - left, bottom - top, axis.angle});
    }
    return boxes;
}

QString PictureText::textFor(int from, int to) const {
    if (from > to) std::swap(from, to);
    if (from < 0 || to >= m_words.size()) return {};
    QString text = m_words[from].word.text;
    for (int i = from + 1; i <= to; ++i) {
        const qsizetype line = m_words[i].line;
        if (line == m_words[i - 1].line) text += u' ';
        else text += m_page.lines[line].paragraph ? QStringLiteral("\n\n") : QStringLiteral("\n");
        text += m_words[i].word.text;
    }
    return text;
}

void PictureText::select(int from, int to) {
    m_from = from;
    m_to = to;
    const QList<PictureBox> boxes = rectsFor(from, to);
    if (boxes == m_selection) return;
    m_selection = boxes;
    emit selectionChanged();
}

PictureTable PictureText::table(int index) const {
    PictureTable shown;
    if (index < 0 || index >= m_page.tables.size()) return shown;
    const Table& table = m_page.tables[index];
    std::vector<double> widths(table.columns, kMinColumnChars);
    std::vector<double> heights(table.rows, 1);
    for (const Cell& cell : table.cells) {
        const QStringList lines = cell.text.split(u'\n');
        for (const QString& line : lines) {
            if (cell.columnSpan > 1) break;
            widths[cell.column] = std::max(widths[cell.column], std::min(double(line.size()), kMaxColumnChars));
        }
        if (cell.rowSpan == 1) heights[cell.row] = std::max(heights[cell.row], double(lines.size()));
    }
    std::vector<double> lefts{0};
    for (const double width : widths) lefts.push_back(lefts.back() + width + 2);
    std::vector<double> tops{0};
    for (const double height : heights) tops.push_back(tops.back() + height);
    for (const Cell& cell : table.cells) {
        const int align = cell.type != CellType::Text ? int(CellAlign::Right) : int(cell.align);
        shown.cells.append({cell.text, lefts[cell.column], tops[cell.row],
                            lefts[cell.column + cell.columnSpan] - lefts[cell.column],
                            tops[cell.row + cell.rowSpan] - tops[cell.row], align, cell.score < kLowScore});
    }
    shown.width = lefts.back();
    shown.height = tops.back();
    return shown;
}

void PictureText::showTable(int index) {
    m_shownTable = table(index);
    emit shownTableChanged();
}

void PictureText::setCellText(int table, int cell, const QString& text) {
    if (table < 0 || table >= m_page.tables.size()) return;
    Table& target = m_page.tables[table];
    if (cell < 0 || cell >= target.cells.size()) return;
    target.cells[cell].text = text;
    target.cells[cell].score = 1;
    target.cells[cell].type = classify(text, target.commaDecimal).type;
}

void PictureText::copyTable(int table) const {
    if (table < 0 || table >= m_page.tables.size()) return;
    auto* data = new QMimeData;
    data->setHtml(toHtml(m_page.tables[table]));
    data->setText(toTsv(m_page.tables[table]));
    QGuiApplication::clipboard()->setMimeData(data);
}

}
