#include "table_detect.h"

#include <QDate>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numeric>
#include <optional>
#include <vector>

namespace Zalos::Core::Ocr {

namespace {

constexpr double kMinDeskew = 0.2;
constexpr int kRuleContrast = 18;
constexpr double kRuleDensity = 0.85;
constexpr double kRuleCoverage = 0.6;
constexpr int kInkContrast = 60;
constexpr qsizetype kMaxGridCells = 2000;

struct Rule {
    double position;
    int start;
    int end;
};

template <typename Sample>
std::vector<Rule> findRules(int length, int breadth, int offset, int maxGap, int minLength, Sample sample) {
    std::vector<Rule> rules;
    std::vector<int> last;
    std::vector<double> weight;
    for (int across = offset; across < breadth - offset; ++across) {
        int start = -1;
        int end = -1;
        int hits = 0;
        const auto finish = [&] {
            const int span = end - start + 1;
            if (start < 0 || span < minLength || hits < kRuleDensity * span) return;
            for (size_t i = rules.size(); i-- > 0;) {
                Rule& rule = rules[i];
                if (across - last[i] > 2 || start > rule.end + maxGap || end < rule.start - maxGap) continue;
                rule.position = (rule.position * weight[i] + double(across) * span) / (weight[i] + span);
                rule.start = std::min(rule.start, start);
                rule.end = std::max(rule.end, end);
                weight[i] += span;
                last[i] = across;
                return;
            }
            rules.push_back({double(across), start, end});
            last.push_back(across);
            weight.push_back(span);
        };
        for (int along = 0; along < length; ++along) {
            const int value = sample(along, across);
            const int before = value - sample(along, across - offset);
            const int after = value - sample(along, across + offset);
            const bool ridge = (before > kRuleContrast && after > kRuleContrast)
                               || (before < -kRuleContrast && after < -kRuleContrast);
            if (!ridge) continue;
            if (start < 0 || along - end > maxGap) {
                finish();
                start = along;
                hits = 0;
            }
            end = along;
            ++hits;
        }
        finish();
    }
    return rules;
}

std::vector<double> boundaries(std::vector<double> positions, double low, double high, double lineHeight) {
    std::sort(positions.begin(), positions.end());
    std::vector<double> merged;
    int members = 0;
    for (const double position : positions) {
        if (!merged.empty() && position - merged.back() < 0.5 * lineHeight) {
            merged.back() += (position - merged.back()) / ++members;
            continue;
        }
        merged.push_back(position);
        members = 1;
    }
    if (merged.empty()) return merged;
    if (low < merged.front() - lineHeight) merged.insert(merged.begin(), low);
    if (high > merged.back() + lineHeight) merged.push_back(high);
    return merged;
}

bool covered(const std::vector<Rule>& rules, double position, double from, double to, double tolerance) {
    const double first = from + tolerance;
    const double last = to - tolerance;
    if (last <= first) return true;
    std::vector<std::pair<double, double>> parts;
    for (const Rule& rule : rules) {
        if (std::abs(rule.position - position) > tolerance) continue;
        const double a = std::max<double>(rule.start, first);
        const double b = std::min<double>(rule.end, last);
        if (b > a) parts.emplace_back(a, b);
    }
    std::sort(parts.begin(), parts.end());
    double total = 0;
    double reached = first;
    for (const auto& [a, b] : parts) {
        total += std::max(0.0, b - std::max(a, reached));
        reached = std::max(reached, b);
    }
    return total >= kRuleCoverage * (last - first);
}

std::optional<Grid> gridFrom(const std::vector<Rule>& across, const std::vector<Rule>& down, double lineHeight,
                             double tolerance) {
    std::vector<double> ys;
    std::vector<double> xs;
    double left = std::numeric_limits<double>::max();
    double top = left;
    double right = std::numeric_limits<double>::lowest();
    double bottom = right;
    for (const Rule& rule : across) {
        ys.push_back(rule.position);
        left = std::min<double>(left, rule.start);
        right = std::max<double>(right, rule.end);
    }
    for (const Rule& rule : down) {
        xs.push_back(rule.position);
        top = std::min<double>(top, rule.start);
        bottom = std::max<double>(bottom, rule.end);
    }
    xs = boundaries(std::move(xs), left, right, lineHeight);
    ys = boundaries(std::move(ys), top, bottom, lineHeight);
    const int columns = int(xs.size()) - 1;
    const int rows = int(ys.size()) - 1;
    if (columns < 2 || rows < 2 || qsizetype(columns) * rows > kMaxGridCells) return std::nullopt;

    Grid grid{rows, columns, QRectF(QPointF(xs.front(), ys.front()), QPointF(xs.back(), ys.back())), {}};
    std::vector<bool> taken(size_t(rows) * columns, false);
    const auto isTaken = [&](int row, int column) -> bool { return taken[size_t(row) * columns + column]; };
    const auto openRight = [&](int row, int column) {
        return !covered(down, xs[column + 1], ys[row], ys[row + 1], tolerance);
    };
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            if (isTaken(row, column)) continue;
            int wide = 1;
            while (column + wide < columns && !isTaken(row, column + wide) && openRight(row, column + wide - 1)) ++wide;
            int tall = 1;
            const auto extends = [&](int next) {
                for (int c = column; c < column + wide; ++c) {
                    if (isTaken(next, c) || covered(across, ys[next], xs[c], xs[c + 1], tolerance)) return false;
                    if (c + 1 < column + wide && !openRight(next, c)) return false;
                }
                return true;
            };
            while (row + tall < rows && extends(row + tall)) ++tall;
            for (int r = row; r < row + tall; ++r) {
                for (int c = column; c < column + wide; ++c) taken[size_t(r) * columns + c] = true;
            }
            grid.cells.append({row, column, tall, wide,
                               QRectF(QPointF(xs[column], ys[row]), QPointF(xs[column + wide], ys[row + tall]))});
        }
    }
    return grid;
}

struct Amount {
    QString digits;
    QString currency;
    bool percent{};
    bool negative{};
};

Amount splitAmount(QString text) {
    Amount amount;
    const auto takeSign = [&] {
        if (!text.startsWith(u'-') && !text.startsWith(u'−')) return;
        amount.negative = true;
        text = text.mid(1).trimmed();
    };
    takeSign();
    if (text.endsWith(u'%')) {
        amount.percent = true;
        text.chop(1);
    }
    static const std::array<std::pair<QString, QString>, 8> suffixes{{
        {QStringLiteral("vnđ"), QStringLiteral("₫")},
        {QStringLiteral("vnd"), QStringLiteral("₫")},
        {QStringLiteral("đồng"), QStringLiteral("₫")},
        {QStringLiteral("đ"), QStringLiteral("₫")},
        {QStringLiteral("₫"), QStringLiteral("₫")},
        {QStringLiteral("usd"), QStringLiteral("$")},
        {QStringLiteral("$"), QStringLiteral("$")},
        {QStringLiteral("€"), QStringLiteral("€")},
    }};
    text = text.trimmed();
    for (const auto& [written, symbol] : suffixes) {
        if (!text.endsWith(written, Qt::CaseInsensitive)) continue;
        amount.currency = symbol;
        text.chop(written.size());
        break;
    }
    if (amount.currency.isEmpty() && (text.startsWith(u'$') || text.startsWith(u'€'))) {
        amount.currency = text.left(1);
        text = text.mid(1);
    }
    text = text.trimmed();
    takeSign();
    amount.digits = text;
    return amount;
}

std::optional<double> dateSerial(const QString& text) {
    static const QRegularExpression dayFirst(QStringLiteral(R"(^(\d{1,2})([/-])(\d{1,2})\2(\d{4}|\d{2})$)"));
    static const QRegularExpression dotted(QStringLiteral(R"(^(\d{1,2})\.(\d{1,2})\.(\d{4})$)"));
    static const QRegularExpression yearFirst(QStringLiteral(R"(^(\d{4})-(\d{1,2})-(\d{1,2})$)"));
    int day = 0;
    int month = 0;
    int year = 0;
    if (const auto match = dayFirst.match(text); match.hasMatch()) {
        day = match.captured(1).toInt();
        month = match.captured(3).toInt();
        year = match.captured(4).toInt();
        if (match.captured(4).size() == 2) year += 2000;
    } else if (const auto other = dotted.match(text); other.hasMatch()) {
        day = other.captured(1).toInt();
        month = other.captured(2).toInt();
        year = other.captured(3).toInt();
    } else if (const auto iso = yearFirst.match(text); iso.hasMatch()) {
        year = iso.captured(1).toInt();
        month = iso.captured(2).toInt();
        day = iso.captured(3).toInt();
    }
    const QDate date(year, month, day);
    if (!date.isValid() || year < 1900 || year > 2200) return std::nullopt;
    return double(QDate(1899, 12, 30).daysTo(date));
}

bool commaDecimalStyle(const QList<Cell>& cells) {
    static const QRegularExpression comma(
        QStringLiteral(R"(^\d{1,3}(\.\d{3}){2,}(,\d+)?$|^\d{1,3}(\.\d{3})+,\d+$|^\d+,\d{1,2}$)"));
    static const QRegularExpression dot(
        QStringLiteral(R"(^\d{1,3}(,\d{3}){2,}(\.\d+)?$|^\d{1,3}(,\d{3})+\.\d+$|^\d+\.\d{1,2}$)"));
    int balance = 0;
    for (const Cell& cell : cells) {
        const QString digits = splitAmount(cell.text.trimmed()).digits;
        if (comma.match(digits).hasMatch()) ++balance;
        if (dot.match(digits).hasMatch()) --balance;
    }
    return balance >= 0;
}

struct Placed {
    const Word* word;
    QPointF centre;
    int line;

    double left() const { return centre.x() - word->box.width / 2; }
    double right() const { return centre.x() + word->box.width / 2; }
};

Cell makeCell(int row, int column, const std::vector<Placed>& words, double left, double right) {
    Cell cell{row, column};
    if (words.empty()) return cell;
    QStringList lines;
    int line = -1;
    double start = std::numeric_limits<double>::max();
    double end = std::numeric_limits<double>::lowest();
    double height = 0;
    for (const Placed& placed : words) {
        if (placed.line != line) {
            lines << placed.word->text;
        } else {
            lines.last() += u' ';
            lines.last() += placed.word->text;
        }
        line = placed.line;
        cell.score = std::min(cell.score, placed.word->score);
        start = std::min(start, placed.left());
        end = std::max(end, placed.right());
        height = std::max(height, placed.word->box.height);
    }
    cell.text = lines.join(u'\n');
    const double before = start - left;
    const double after = right - end;
    if (before > 2 * after + 0.5 * height) cell.align = CellAlign::Right;
    else if (std::abs(before - after) <= 0.6 * height && before > height) cell.align = CellAlign::Center;
    return cell;
}

void finishTable(Table& table) {
    table.commaDecimal = commaDecimalStyle(table.cells);
    for (Cell& cell : table.cells) cell.type = classify(cell.text, table.commaDecimal).type;
}

bool plausible(const Table& table) {
    std::vector<bool> rows(table.rows, false);
    std::vector<bool> columns(table.columns, false);
    qsizetype filled = 0;
    for (const Cell& cell : table.cells) {
        if (cell.text.isEmpty()) continue;
        ++filled;
        rows[cell.row] = true;
        columns[cell.column] = true;
    }
    return std::count(rows.begin(), rows.end(), true) >= 2 && std::count(columns.begin(), columns.end(), true) >= 2
           && filled * 5 >= table.cells.size() * 2;
}

struct Chunk {
    double left;
    double right;
    std::vector<Placed> words;
};

struct Row {
    double top;
    double bottom;
    std::vector<Chunk> chunks;
};

using Spans = std::vector<std::pair<double, double>>;

Spans unite(Spans spans, const std::vector<Chunk>& chunks) {
    for (const Chunk& chunk : chunks) spans.emplace_back(chunk.left, chunk.right);
    std::sort(spans.begin(), spans.end());
    Spans merged;
    for (const auto& span : spans) {
        if (!merged.empty() && span.first <= merged.back().second) {
            merged.back().second = std::max(merged.back().second, span.second);
        } else {
            merged.push_back(span);
        }
    }
    return merged;
}

QList<Table> alignedTables(const std::vector<Row>& rows) {
    QList<Table> tables;
    for (size_t start = 0; start < rows.size(); ++start) {
        if (rows[start].chunks.size() < 2) continue;
        Spans columns = unite({}, rows[start].chunks);
        std::vector<Spans> history{columns};
        size_t end = start;
        while (end + 1 < rows.size()) {
            const Row& next = rows[end + 1];
            if (next.top - rows[end].bottom > 2.5 * (next.bottom - next.top)) break;
            const Spans merged = unite(columns, next.chunks);
            if (next.chunks.size() == 1) {
                const auto& only = next.chunks.front();
                const auto touched = std::count_if(columns.begin(), columns.end(), [&](const auto& column) {
                    return only.left <= column.second && only.right >= column.first;
                });
                if (touched != 1) break;
            } else if (merged.size() < std::max<size_t>(2, columns.size() - 1)) {
                break;
            }
            columns = merged;
            history.push_back(columns);
            ++end;
        }
        while (end > start && rows[end].chunks.size() < 2) --end;
        columns = history[end - start];
        const auto paired = std::count_if(rows.begin() + start, rows.begin() + end + 1,
                                          [](const Row& row) { return row.chunks.size() >= 2; });
        if (paired < 3) continue;

        Table table{int(end - start + 1), int(columns.size())};
        qsizetype filled = 0;
        for (size_t r = start; r <= end; ++r) {
            for (size_t c = 0; c < columns.size(); ++c) {
                std::vector<Placed> words;
                for (const Chunk& chunk : rows[r].chunks) {
                    const double middle = (chunk.left + chunk.right) / 2;
                    if (middle < columns[c].first || middle > columns[c].second) continue;
                    words.insert(words.end(), chunk.words.begin(), chunk.words.end());
                }
                if (!words.empty()) ++filled;
                table.cells.append(makeCell(int(r - start), int(c), words, columns[c].first, columns[c].second));
            }
        }
        if (filled * 2 < table.cells.size()) continue;
        finishTable(table);
        tables.append(table);
        start = end;
    }
    return tables;
}

}

QImage straighten(const QImage& grey, const Straight& straight) {
    if (std::abs(straight.frame.angle) < kMinDeskew) return grey;
    QImage flat(grey.size(), QImage::Format_Grayscale8);
    const int width = grey.width();
    const int height = grey.height();
    const QPointF origin = straight.picture({0, 0});
    const QPointF stepX = straight.picture({1, 0}) - origin;
    const QPointF stepY = straight.picture({0, 1}) - origin;
    for (int y = 0; y < height; ++y) {
        uchar* out = flat.scanLine(y);
        for (int x = 0; x < width; ++x) {
            const QPointF source = origin + stepX * x + stepY * y;
            const double sx = std::clamp(source.x(), 0.0, double(width - 1));
            const double sy = std::clamp(source.y(), 0.0, double(height - 1));
            const int left = int(sx);
            const int top = int(sy);
            const double fx = sx - left;
            const double fy = sy - top;
            const uchar* upper = grey.constScanLine(top);
            const uchar* lower = grey.constScanLine(std::min(top + 1, height - 1));
            const int right = std::min(left + 1, width - 1);
            const double a = upper[left] + (upper[right] - upper[left]) * fx;
            const double b = lower[left] + (lower[right] - lower[left]) * fx;
            out[x] = uchar(a + (b - a) * fy + 0.5);
        }
    }
    return flat;
}

QList<Grid> findGrids(const QImage& flat, double lineHeight) {
    const int width = flat.width();
    const int height = flat.height();
    const int offset = std::max(3, int(lineHeight / 8));
    const int gap = std::max(4, 2 * offset);
    const double tolerance = std::max(6, 2 * offset);
    const uchar* bits = flat.constBits();
    const qsizetype stride = flat.bytesPerLine();
    const std::vector<Rule> across = findRules(width, height, offset, gap, std::max(40, int(3 * lineHeight)),
                                               [=](int x, int y) { return int(bits[y * stride + x]); });
    const std::vector<Rule> down = findRules(height, width, offset, gap, std::max(24, int(1.6 * lineHeight)),
                                             [=](int y, int x) { return int(bits[y * stride + x]); });

    std::vector<size_t> parent(across.size() + down.size());
    std::iota(parent.begin(), parent.end(), size_t(0));
    const auto root = [&](size_t i) {
        while (parent[i] != i) i = parent[i] = parent[parent[i]];
        return i;
    };
    for (size_t i = 0; i < across.size(); ++i) {
        for (size_t j = 0; j < down.size(); ++j) {
            const Rule& h = across[i];
            const Rule& v = down[j];
            if (v.position < h.start - tolerance || v.position > h.end + tolerance) continue;
            if (h.position < v.start - tolerance || h.position > v.end + tolerance) continue;
            parent[root(i)] = root(across.size() + j);
        }
    }

    QList<Grid> grids;
    for (size_t j = 0; j < down.size(); ++j) {
        const size_t group = across.size() + j;
        if (root(group) != group) continue;
        std::vector<Rule> groupAcross;
        std::vector<Rule> groupDown;
        for (size_t i = 0; i < across.size(); ++i) {
            if (root(i) == group) groupAcross.push_back(across[i]);
        }
        for (size_t i = 0; i < down.size(); ++i) {
            if (root(across.size() + i) == group) groupDown.push_back(down[i]);
        }
        if (groupAcross.empty()) continue;
        if (const auto grid = gridFrom(groupAcross, groupDown, lineHeight, tolerance)) grids.append(*grid);
    }
    std::sort(grids.begin(), grids.end(), [](const Grid& a, const Grid& b) { return a.area.top() < b.area.top(); });
    return grids;
}

QList<Box> splitAtRules(const QList<Box>& boxes, const QList<Grid>& grids, const Straight& straight) {
    QList<Box> out;
    for (const Box& box : boxes) {
        const QPointF centre = straight.flat({box.cx, box.cy});
        const double left = centre.x() - box.width / 2;
        const double right = centre.x() + box.width / 2;
        const double margin = 0.4 * box.height;
        std::vector<double> edges{left, right};
        for (const Grid& grid : grids) {
            for (const GridCell& cell : grid.cells) {
                if (centre.y() < cell.area.top() || centre.y() > cell.area.bottom()) continue;
                for (const double edge : {cell.area.left(), cell.area.right()}) {
                    if (edge > left + margin && edge < right - margin) edges.push_back(edge);
                }
            }
        }
        if (edges.size() == 2) {
            out.append(box);
            continue;
        }
        std::sort(edges.begin(), edges.end());
        for (size_t i = 0; i + 1 < edges.size(); ++i) {
            const double from = i > 0 ? edges[i] + 2 : edges[i];
            const double to = i + 2 < edges.size() ? edges[i + 1] - 2 : edges[i + 1];
            if (to - from < 0.3 * box.height) continue;
            const QPointF middle = box.fromLocal({(from + to) / 2 - centre.x(), 0});
            out.append({middle.x(), middle.y(), to - from, box.height, box.angle});
        }
    }
    return out;
}

QRectF inkArea(const QImage& flat, const QRectF& cell, double lineHeight) {
    const double margin = std::max(3.0, lineHeight / 6);
    const QRect inner = cell.adjusted(margin, margin, -margin, -margin).toAlignedRect().intersected(flat.rect());
    if (inner.width() < 3 || inner.height() < 3) return {};
    std::array<int, 256> histogram{};
    for (int y = inner.top(); y <= inner.bottom(); ++y) {
        const uchar* line = flat.constScanLine(y);
        for (int x = inner.left(); x <= inner.right(); ++x) ++histogram[line[x]];
    }
    int background = 0;
    for (int seen = histogram[0]; seen * 2 < inner.width() * inner.height(); seen += histogram[++background]) {}

    QRect ink;
    int count = 0;
    for (int y = inner.top(); y <= inner.bottom(); ++y) {
        const uchar* line = flat.constScanLine(y);
        for (int x = inner.left(); x <= inner.right(); ++x) {
            if (std::abs(line[x] - background) <= kInkContrast) continue;
            ink |= QRect(x, y, 1, 1);
            ++count;
        }
    }
    if (count < 6 || ink.height() < 0.3 * lineHeight) return {};
    return ink;
}

QList<Table> buildTables(const QList<Grid>& grids, const QList<Line>& lines, const Straight& straight,
                         const QList<QPointF>& unread) {
    std::vector<std::vector<std::vector<Placed>>> content;
    for (const Grid& grid : grids) content.emplace_back(grid.cells.size());
    std::vector<Row> rows;
    for (int l = 0; l < lines.size(); ++l) {
        Row row{std::numeric_limits<double>::max(), std::numeric_limits<double>::lowest(), {}};
        for (const Word& word : lines[l].words) {
            const Placed placed{&word, straight.flat({word.box.cx, word.box.cy}), l};
            bool inGrid = false;
            for (qsizetype g = 0; g < grids.size() && !inGrid; ++g) {
                if (!grids[g].area.contains(placed.centre)) continue;
                for (qsizetype c = 0; c < grids[g].cells.size(); ++c) {
                    if (!grids[g].cells[c].area.contains(placed.centre)) continue;
                    content[g][c].push_back(placed);
                    inGrid = true;
                    break;
                }
            }
            if (inGrid) continue;
            row.top = std::min(row.top, placed.centre.y() - word.box.height / 2);
            row.bottom = std::max(row.bottom, placed.centre.y() + word.box.height / 2);
            if (row.chunks.empty() || placed.left() - row.chunks.back().right > 0.5 * word.box.height) {
                row.chunks.push_back({placed.left(), placed.right(), {placed}});
                continue;
            }
            Chunk& chunk = row.chunks.back();
            chunk.right = std::max(chunk.right, placed.right());
            chunk.words.push_back(placed);
        }
        if (!row.chunks.empty()) rows.push_back(std::move(row));
    }

    QList<Table> tables;
    for (qsizetype g = 0; g < grids.size(); ++g) {
        Table table{grids[g].rows, grids[g].columns};
        for (qsizetype c = 0; c < grids[g].cells.size(); ++c) {
            const GridCell& slot = grids[g].cells[c];
            Cell cell = makeCell(slot.row, slot.column, content[g][c], slot.area.left(), slot.area.right());
            cell.rowSpan = slot.rowSpan;
            cell.columnSpan = slot.columnSpan;
            const bool missed = cell.text.isEmpty() && std::any_of(unread.begin(), unread.end(), [&](const QPointF& p) {
                return slot.area.contains(p);
            });
            if (missed) cell.score = 0;
            table.cells.append(cell);
        }
        if (!plausible(table)) continue;
        finishTable(table);
        tables.append(table);
    }
    tables += alignedTables(rows);
    return tables;
}

Value classify(const QString& text, bool commaDecimal) {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) return {};
    if (const auto serial = dateSerial(trimmed)) return {CellType::Date, *serial};
    static const QRegularExpression comma(QStringLiteral(R"(^(\d{1,3}(?:\.\d{3})+|\d+)(?:,(\d+))?$)"));
    static const QRegularExpression dot(QStringLiteral(R"(^(\d{1,3}(?:,\d{3})+|\d+)(?:\.(\d+))?$)"));
    const Amount amount = splitAmount(trimmed);
    const auto match = (commaDecimal ? comma : dot).match(amount.digits);
    if (!match.hasMatch()) return {};
    const QChar separator = commaDecimal ? u'.' : u',';
    QString whole = match.captured(1);
    const QString fraction = match.captured(2);
    const bool grouped = whole.contains(separator);
    whole.remove(separator);
    if (whole.size() > 1 && whole.startsWith(u'0')) return {};
    const bool bare = !grouped && fraction.isEmpty() && !amount.percent && amount.currency.isEmpty();
    if (whole.size() > 15 || (bare && whole.size() >= 9)) return {};
    double number = QStringLiteral("%1.%2").arg(whole, fraction).toDouble();
    if (amount.negative) number = -number;
    const CellType type = amount.percent ? CellType::Percent
                          : amount.currency.isEmpty() ? CellType::Number
                                                      : CellType::Money;
    if (amount.percent) number /= 100;
    return {type, number, int(fraction.size()), grouped, amount.currency};
}

}
