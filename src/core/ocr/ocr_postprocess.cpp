#include "ocr_postprocess.h"

#include <QPoint>
#include <QtMath>

#include <algorithm>
#include <climits>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

namespace Zalos::Core::Ocr {

namespace {

constexpr float kBinaryThreshold = 0.3f;
constexpr double kBoxThreshold = 0.6;
constexpr double kUnclipRatio = 1.5;
constexpr double kMinSide = 3.0;
constexpr qsizetype kMaxBoxes = 1000;
constexpr double kParagraphGap = 0.65;

qint64 turn(const QPoint& o, const QPoint& a, const QPoint& b) {
    return qint64(a.x() - o.x()) * (b.y() - o.y()) - qint64(a.y() - o.y()) * (b.x() - o.x());
}

std::vector<QPoint> convexHull(std::vector<QPoint>& points) {
    std::sort(points.begin(), points.end(), [](const QPoint& a, const QPoint& b) {
        return a.x() != b.x() ? a.x() < b.x() : a.y() < b.y();
    });
    points.erase(std::unique(points.begin(), points.end()), points.end());
    if (points.size() < 3) return points;
    std::vector<QPoint> hull;
    const auto extend = [&hull](const QPoint& point, size_t floor) {
        while (hull.size() > floor && turn(hull[hull.size() - 2], hull.back(), point) <= 0) hull.pop_back();
        hull.push_back(point);
    };
    for (const QPoint& point : points) extend(point, 1);
    const size_t lower = hull.size();
    for (auto it = points.rbegin() + 1; it != points.rend(); ++it) extend(*it, lower);
    hull.pop_back();
    return hull;
}

Box smallestRect(const std::vector<QPoint>& hull) {
    Box best;
    double bestArea = std::numeric_limits<double>::max();
    for (size_t i = 0; i < hull.size(); ++i) {
        const QPoint edge = hull[(i + 1) % hull.size()] - hull[i];
        const double length = std::hypot(edge.x(), edge.y());
        if (length == 0) continue;
        const double c = edge.x() / length;
        const double s = edge.y() / length;
        double minU = std::numeric_limits<double>::max();
        double minV = minU;
        double maxU = std::numeric_limits<double>::lowest();
        double maxV = maxU;
        for (const QPoint& point : hull) {
            const double u = point.x() * c + point.y() * s;
            const double v = point.y() * c - point.x() * s;
            minU = std::min(minU, u);
            maxU = std::max(maxU, u);
            minV = std::min(minV, v);
            maxV = std::max(maxV, v);
        }
        const double area = (maxU - minU) * (maxV - minV);
        if (area >= bestArea) continue;
        bestArea = area;
        const double u = (minU + maxU) / 2;
        const double v = (minV + maxV) / 2;
        best = {u * c - v * s, u * s + v * c, maxU - minU, maxV - minV, qRadiansToDegrees(std::atan2(s, c))};
    }
    while (best.angle > 45) {
        best.angle -= 90;
        std::swap(best.width, best.height);
    }
    while (best.angle <= -45) {
        best.angle += 90;
        std::swap(best.width, best.height);
    }
    return best;
}

double meanScore(const float* scores, int width, int height, int stride, const Box& box) {
    const double radians = qDegreesToRadians(box.angle);
    const double c = std::cos(radians);
    const double s = std::sin(radians);
    const double halfWidth = box.width / 2 + 0.5;
    const double halfHeight = box.height / 2 + 0.5;
    const double reachX = std::abs(c) * halfWidth + std::abs(s) * halfHeight;
    const double reachY = std::abs(s) * halfWidth + std::abs(c) * halfHeight;
    const int left = std::max(0, int(std::floor(box.cx - reachX)));
    const int right = std::min(width - 1, int(std::ceil(box.cx + reachX)));
    const int top = std::max(0, int(std::floor(box.cy - reachY)));
    const int bottom = std::min(height - 1, int(std::ceil(box.cy + reachY)));
    double sum = 0;
    qsizetype count = 0;
    for (int y = top; y <= bottom; ++y) {
        const double dy = y - box.cy;
        for (int x = left; x <= right; ++x) {
            const double dx = x - box.cx;
            if (std::abs(dx * c + dy * s) > halfWidth || std::abs(dy * c - dx * s) > halfHeight) continue;
            sum += scores[qsizetype(y) * stride + x];
            ++count;
        }
    }
    return count ? sum / double(count) : 0;
}

}

QList<Box> boxesFromScores(const float* scores, int width, int height, int stride, double scale) {
    QList<Box> boxes;
    std::vector<uchar> seen(size_t(width) * height, 0);
    std::vector<QPoint> pending;
    std::vector<std::pair<int, int>> rows;
    std::vector<QPoint> edges;
    const auto visit = [&](int x, int y) {
        uchar& mark = seen[size_t(y) * width + x];
        if (mark || scores[qsizetype(y) * stride + x] <= kBinaryThreshold) return;
        mark = 1;
        pending.emplace_back(x, y);
    };
    for (int top = 0; top < height && boxes.size() < kMaxBoxes; ++top) {
        for (int start = 0; start < width && boxes.size() < kMaxBoxes; ++start) {
            visit(start, top);
            if (pending.empty()) continue;
            rows.clear();
            while (!pending.empty()) {
                const QPoint point = pending.back();
                pending.pop_back();
                const size_t row = size_t(point.y() - top);
                if (row >= rows.size()) rows.resize(row + 1, {INT_MAX, INT_MIN});
                rows[row] = {std::min(rows[row].first, point.x()), std::max(rows[row].second, point.x())};
                for (int y = std::max(0, point.y() - 1); y <= std::min(height - 1, point.y() + 1); ++y) {
                    for (int x = std::max(0, point.x() - 1); x <= std::min(width - 1, point.x() + 1); ++x) visit(x, y);
                }
            }
            edges.clear();
            for (size_t row = 0; row < rows.size(); ++row) {
                edges.emplace_back(rows[row].first, top + int(row));
                edges.emplace_back(rows[row].second, top + int(row));
            }
            const Box tight = smallestRect(convexHull(edges));
            if (std::min(tight.width, tight.height) < kMinSide) continue;
            if (meanScore(scores, width, height, stride, tight) < kBoxThreshold) continue;
            const double grow = tight.width * tight.height * kUnclipRatio / (tight.width + tight.height);
            const Box box{tight.cx / scale, tight.cy / scale, (tight.width + grow) / scale,
                          (tight.height + grow) / scale, tight.angle};
            if (std::min(tight.width, tight.height) + grow < kMinSide + 2) continue;
            boxes.append(box);
        }
    }
    return boxes;
}

QList<Glyph> decodeCtc(const float* probabilities, int steps, int classes, const QStringList& charset,
                       double stepWidth) {
    QList<Glyph> glyphs;
    int previous = 0;
    for (int step = 0; step < steps; ++step) {
        const float* row = probabilities + qsizetype(step) * classes;
        const float* best = std::max_element(row, row + classes);
        const int index = int(best - row);
        if (index != 0 && index != previous) glyphs.append({charset[index], *best, (step + 0.5) * stepWidth});
        previous = index;
    }
    return glyphs;
}

QList<Word> splitWords(const QList<Glyph>& glyphs, const Box& box) {
    const auto isSpace = [](const Glyph& glyph) { return glyph.text == QLatin1String(" "); };
    std::vector<double> steps;
    std::vector<std::pair<qsizetype, qsizetype>> spans;
    for (qsizetype i = 0; i < glyphs.size(); ++i) {
        if (isSpace(glyphs[i])) continue;
        if (i == 0 || isSpace(glyphs[i - 1])) {
            spans.emplace_back(i, i);
            continue;
        }
        spans.back().second = i;
        steps.push_back(glyphs[i].x - glyphs[i - 1].x);
    }
    double pitch = box.height * 0.5;
    if (!steps.empty()) {
        std::nth_element(steps.begin(), steps.begin() + steps.size() / 2, steps.end());
        pitch = steps[steps.size() / 2];
    }

    QList<Word> words;
    for (size_t k = 0; k < spans.size(); ++k) {
        const auto [first, last] = spans[k];
        const double floor = k > 0 ? (glyphs[spans[k - 1].second].x + glyphs[first].x) / 2 : 0.0;
        const double ceiling = k + 1 < spans.size() ? (glyphs[last].x + glyphs[spans[k + 1].first].x) / 2 : box.width;
        const double left = std::max(glyphs[first].x - 0.6 * pitch, floor);
        const double right = std::max(std::min(glyphs[last].x + 0.6 * pitch, ceiling), left + 1);
        const QPointF centre = box.fromLocal({(left + right - box.width) / 2, 0});
        Word word{{}, {centre.x(), centre.y(), right - left, box.height, box.angle}, 1.0};
        for (qsizetype i = first; i <= last; ++i) {
            word.text += glyphs[i].text;
            word.score = std::min(word.score, glyphs[i].probability);
        }
        words.append(word);
    }
    return words;
}

double dominantAngle(const QList<Box>& boxes) {
    std::vector<std::pair<double, double>> angles;
    double total = 0;
    for (const Box& box : boxes) {
        if (box.width < 2 * box.height) continue;
        angles.emplace_back(box.angle, box.width);
        total += box.width;
    }
    std::sort(angles.begin(), angles.end());
    double passed = 0;
    for (const auto& [angle, width] : angles) {
        passed += width;
        if (passed >= total / 2) return angle;
    }
    return 0;
}

QList<Line> arrangeLines(const QList<Line>& pieces, double angle) {
    const Box frame{0, 0, 0, 0, angle};
    struct Item {
        QPointF flat;
        const Line* piece;
    };
    std::vector<Item> items;
    items.reserve(pieces.size());
    for (const Line& piece : pieces) items.push_back({frame.toLocal({piece.box.cx, piece.box.cy}), &piece});
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.flat.y() < b.flat.y(); });

    std::vector<std::vector<Item>> rows;
    double middle = 0;
    for (const Item& item : items) {
        if (!rows.empty()) {
            const double height = std::min(item.piece->box.height, rows.back().front().piece->box.height);
            if (std::abs(item.flat.y() - middle) < 0.5 * height) {
                rows.back().push_back(item);
                middle += (item.flat.y() - middle) / double(rows.back().size());
                continue;
            }
        }
        rows.push_back({item});
        middle = item.flat.y();
    }

    QList<Line> lines;
    double previousBottom = 0;
    double previousHeight = 0;
    for (std::vector<Item>& row : rows) {
        std::sort(row.begin(), row.end(), [](const Item& a, const Item& b) { return a.flat.x() < b.flat.x(); });
        Line line;
        double left = std::numeric_limits<double>::max();
        double top = left;
        double height = left;
        double right = std::numeric_limits<double>::lowest();
        double bottom = right;
        for (const Item& item : row) {
            const Box& box = item.piece->box;
            line.words += item.piece->words;
            left = std::min(left, item.flat.x() - box.width / 2);
            right = std::max(right, item.flat.x() + box.width / 2);
            top = std::min(top, item.flat.y() - box.height / 2);
            bottom = std::max(bottom, item.flat.y() + box.height / 2);
            height = std::min(height, box.height);
        }
        const QPointF centre = frame.fromLocal({(left + right) / 2, (top + bottom) / 2});
        line.box = {centre.x(), centre.y(), right - left, bottom - top, angle};
        line.paragraph = !lines.isEmpty() && top - previousBottom > kParagraphGap * std::min(height, previousHeight);
        previousBottom = bottom;
        previousHeight = height;
        lines.append(line);
    }
    return lines;
}

}
