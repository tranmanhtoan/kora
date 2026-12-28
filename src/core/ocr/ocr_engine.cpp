#include "ocr_engine.h"

#include "media/media_utils.h"
#include "ocr_postprocess.h"
#include "table_detect.h"

#include <QFile>
#include <QImageReader>
#include <QPainter>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>

namespace Zalos::Core::Ocr {

namespace {

constexpr std::array<float, 3> kMean{0.485f, 0.456f, 0.406f};
constexpr std::array<float, 3> kDeviation{0.229f, 0.224f, 0.225f};
constexpr int kLineHeight = 48;
constexpr int kMinLineWidth = 320;
constexpr int kMaxLineWidth = 3200;
constexpr size_t kBatch = 6;
constexpr double kBatchSpread = 1.25;
constexpr double kDropScore = 0.5;
constexpr double kTallPicture = 2.5;
constexpr double kDefaultLineHeight = 24;

double medianLineHeight(const QList<Box>& boxes) {
    std::vector<double> heights;
    for (const Box& box : boxes) {
        if (box.width >= box.height) heights.push_back(box.height);
    }
    if (heights.empty()) return kDefaultLineHeight;
    std::nth_element(heights.begin(), heights.begin() + heights.size() / 2, heights.end());
    return heights[heights.size() / 2];
}

QImage cropLine(const QImage& picture, const Box& box) {
    const int width = std::max(1, int(box.width));
    const int height = std::max(1, int(box.height));
    QImage crop(width, height, QImage::Format_BGR888);
    const double radians = qDegreesToRadians(box.angle);
    const double c = std::cos(radians);
    const double s = std::sin(radians);
    const int lastX = picture.width() - 1;
    const int lastY = picture.height() - 1;
    for (int y = 0; y < height; ++y) {
        uchar* out = crop.scanLine(y);
        const double dy = y + 0.5 - height / 2.0;
        for (int x = 0; x < width; ++x) {
            const double dx = x + 0.5 - width / 2.0;
            const double sx = std::clamp(box.cx + c * dx - s * dy - 0.5, 0.0, double(lastX));
            const double sy = std::clamp(box.cy + s * dx + c * dy - 0.5, 0.0, double(lastY));
            const int left = int(sx);
            const int top = int(sy);
            const double fx = sx - left;
            const double fy = sy - top;
            const uchar* upper = picture.constScanLine(top);
            const uchar* lower = picture.constScanLine(std::min(top + 1, lastY));
            const int right = std::min(left + 1, lastX);
            for (int channel = 0; channel < 3; ++channel) {
                const double a = upper[left * 3 + channel] + (upper[right * 3 + channel] - upper[left * 3 + channel]) * fx;
                const double b = lower[left * 3 + channel] + (lower[right * 3 + channel] - lower[left * 3 + channel]) * fx;
                *out++ = uchar(a + (b - a) * fy + 0.5);
            }
        }
    }
    const int scaled = std::clamp(int(std::ceil(double(kLineHeight) * width / height)), 1, kMaxLineWidth);
    return crop.scaled(scaled, kLineHeight, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
        .convertToFormat(QImage::Format_BGR888);
}

QList<QPointF> readEmptyCells(const QList<Grid>& grids, const QImage& flat, const Straight& straight,
                              double lineHeight, const QList<Line>& pieces, QList<Box>& boxes) {
    QList<QPointF> centres;
    for (const Line& piece : pieces) {
        for (const Word& word : piece.words) centres << straight.flat({word.box.cx, word.box.cy});
    }
    QList<QPointF> cells;
    for (const Grid& grid : grids) {
        for (const GridCell& cell : grid.cells) {
            if (std::any_of(centres.cbegin(), centres.cend(), [&](const QPointF& p) { return cell.area.contains(p); })) {
                continue;
            }
            const QRectF ink = inkArea(flat, cell.area, lineHeight);
            if (ink.isEmpty()) continue;
            const double pad = 0.35 * ink.height();
            const QRectF padded = ink.adjusted(-pad, -pad, pad, pad).intersected(cell.area);
            const QPointF centre = straight.picture(padded.center());
            boxes.append({centre.x(), centre.y(), padded.width(), padded.height(), straight.frame.angle});
            cells << cell.area.center();
        }
    }
    return cells;
}

}

QImage loadPicture(const QString& path) {
    QImageReader reader(path);
    reader.setDecideFormatFromContent(true);
    reader.setAutoTransform(true);
    if (!Media::MediaUtils::isAllowedImageFormat(reader.format())) return {};
    return reader.read();
}

std::unique_ptr<Engine> Engine::load(const QString& directory) {
    QFile dictionary(directory + u'/' + QLatin1String(kDictionaryFile));
    if (!dictionary.open(QIODevice::ReadOnly)) return nullptr;
    auto engine = std::make_unique<Engine>();
    engine->m_charset << QString();
    QList<QByteArray> lines = dictionary.readAll().split('\n');
    if (!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
    for (QByteArray& line : lines) {
        if (line.endsWith('\r')) line.chop(1);
        engine->m_charset << QString::fromUtf8(line);
    }
    engine->m_charset << QStringLiteral(" ");
    engine->m_detector = Network::load(directory + u'/' + QLatin1String(kDetectorFile));
    engine->m_recognizer = Network::load(directory + u'/' + QLatin1String(kRecognizerFile));
    if (!engine->m_detector || !engine->m_recognizer) return nullptr;
    return engine;
}

std::optional<Page> Engine::read(const QImage& picture) const {
    QImage opaque = picture;
    if (picture.hasAlphaChannel()) {
        opaque = QImage(picture.size(), QImage::Format_RGB32);
        opaque.fill(Qt::white);
        QPainter(&opaque).drawImage(0, 0, picture);
    }
    const QImage bgr = opaque.convertToFormat(QImage::Format_BGR888);
    const auto boxes = detect(bgr);
    if (!boxes) return std::nullopt;

    const double angle = dominantAngle(*boxes);
    const double lineHeight = medianLineHeight(*boxes);
    const Straight straight{{bgr.width() / 2.0, bgr.height() / 2.0, 0, 0, angle}};
    const QImage flat = straighten(bgr.convertToFormat(QImage::Format_Grayscale8), straight);
    const QList<Grid> grids = findGrids(flat, lineHeight);
    const auto first = recognise(bgr, splitAtRules(*boxes, grids, straight));
    if (!first) return std::nullopt;
    QList<Line> pieces;
    for (const Line& line : *first) {
        if (!line.words.isEmpty()) pieces.append(line);
    }

    QList<Box> missed;
    const QList<QPointF> cells = readEmptyCells(grids, flat, straight, lineHeight, pieces, missed);
    const auto retried = recognise(bgr, missed);
    if (!retried) return std::nullopt;
    QList<QPointF> unread;
    for (qsizetype i = 0; i < retried->size(); ++i) {
        if (retried->at(i).words.isEmpty()) unread << cells[i];
        else pieces.append(retried->at(i));
    }

    Page page{QSizeF(bgr.size()), angle, arrangeLines(pieces, angle), {}};
    page.tables = buildTables(grids, page.lines, straight, unread);
    return page;
}

std::optional<QList<Box>> Engine::detect(const QImage& picture) const {
    const int width = picture.width();
    const int height = picture.height();
    const bool tall = height > kTallPicture * width;
    const int tileHeight = tall ? std::min(height, std::max(64, 2 * width)) : height;
    const int step = tileHeight - std::min(std::max(64, width / 6), tileHeight / 4);
    QList<Box> boxes;
    double from = 0;
    for (int top = 0;; top += step) {
        const int start = std::max(0, std::min(top, height - tileHeight));
        const bool last = start + tileHeight >= height;
        const int following = std::max(0, std::min(top + step, height - tileHeight));
        const double to = last ? height : (following + start + tileHeight) / 2.0;
        const auto found = detectTile(tall ? picture.copy(0, start, width, tileHeight) : picture);
        if (!found) return std::nullopt;
        for (Box box : *found) {
            box.cy += start;
            if (box.cy >= from && box.cy < to) boxes.append(box);
        }
        if (last) return boxes;
        from = to;
    }
}

std::optional<QList<Box>> Engine::detectTile(const QImage& tile) const {
    const int longSide = std::max(tile.width(), tile.height());
    const bool strip = tile.width() > kTallPicture * tile.height();
    const double target = strip ? std::clamp(longSide, 960, 2560) : longSide > 1920 ? 1280 : 960;
    const double scale = std::min(4.0, target / longSide);
    const int width = std::max(1, int(std::lround(tile.width() * scale)));
    const int height = std::max(1, int(std::lround(tile.height() * scale)));
    const QImage shrunk = tile.scaled(width, height, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                              .convertToFormat(QImage::Format_BGR888);
    const int paddedWidth = (width + 31) / 32 * 32;
    const int paddedHeight = (height + 31) / 32 * 32;
    const size_t plane = size_t(paddedWidth) * paddedHeight;
    Tensor input{{1, 3, paddedHeight, paddedWidth}, std::vector<float>(3 * plane, 0.0f)};
    for (int y = 0; y < height; ++y) {
        const uchar* line = shrunk.constScanLine(y);
        for (int channel = 0; channel < 3; ++channel) {
            float* out = input.values.data() + channel * plane + size_t(y) * paddedWidth;
            for (int x = 0; x < width; ++x) {
                out[x] = (line[x * 3 + channel] / 255.0f - kMean[channel]) / kDeviation[channel];
            }
        }
    }
    const auto output = m_detector->run(input);
    if (!output || output->values.size() < plane) return std::nullopt;
    return boxesFromScores(output->values.data(), width, height, paddedWidth, scale);
}

std::optional<QList<Line>> Engine::recognise(const QImage& picture, const QList<Box>& boxes) const {
    const double lineHeight = medianLineHeight(boxes);
    struct Strip {
        qsizetype index;
        QImage image;
    };
    QList<Line> lines;
    std::vector<Strip> strips;
    for (Box box : boxes) {
        if (box.height >= 1.5 * box.width && box.height >= 2 * lineHeight) {
            box.angle += 90;
            std::swap(box.width, box.height);
        }
        strips.push_back({lines.size(), cropLine(picture, box)});
        lines.append({box, {}, false});
    }
    std::sort(strips.begin(), strips.end(),
              [](const Strip& a, const Strip& b) { return a.image.width() < b.image.width(); });

    const auto widthOf = [&](size_t i) { return std::max(kMinLineWidth, strips[i].image.width()); };
    for (size_t start = 0; start < strips.size();) {
        int batchWidth = widthOf(start);
        size_t end = start + 1;
        while (end < strips.size() && end - start < kBatch && widthOf(end) <= batchWidth * kBatchSpread) {
            batchWidth = widthOf(end++);
        }
        const size_t count = end - start;
        const size_t plane = size_t(kLineHeight) * batchWidth;
        Tensor input{{int64_t(count), 3, kLineHeight, batchWidth}, std::vector<float>(count * 3 * plane, 0.0f)};
        for (size_t n = 0; n < count; ++n) {
            const QImage& image = strips[start + n].image;
            for (int y = 0; y < kLineHeight; ++y) {
                const uchar* line = image.constScanLine(y);
                for (int channel = 0; channel < 3; ++channel) {
                    float* out = input.values.data() + (n * 3 + channel) * plane + size_t(y) * batchWidth;
                    for (int x = 0; x < image.width(); ++x) out[x] = line[x * 3 + channel] / 127.5f - 1.0f;
                }
            }
        }
        const auto output = m_recognizer->run(input);
        if (!output || output->shape.size() != 3 || output->shape[2] != m_charset.size()) return std::nullopt;
        const int steps = int(output->shape[1]);
        const int classes = int(output->shape[2]);
        for (size_t n = 0; n < count; ++n) {
            const Strip& strip = strips[start + n];
            Line& line = lines[strip.index];
            const double stepWidth = double(batchWidth) / steps * line.box.width / strip.image.width();
            const QList<Glyph> glyphs = decodeCtc(output->values.data() + n * steps * classes, steps, classes,
                                                  m_charset, stepWidth);
            double total = 0;
            for (const Glyph& glyph : glyphs) total += glyph.probability;
            if (!glyphs.isEmpty() && total >= kDropScore * glyphs.size()) line.words = splitWords(glyphs, line.box);
        }
        start = end;
    }
    return lines;
}

}
