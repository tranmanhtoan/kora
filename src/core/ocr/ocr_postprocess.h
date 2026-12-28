#pragma once

#include "ocr_page.h"

#include <QStringList>

namespace Zalos::Core::Ocr {

struct Glyph {
    QString text;
    double probability{};
    double x{};
};

QList<Box> boxesFromScores(const float* scores, int width, int height, int stride, double scale);
QList<Glyph> decodeCtc(const float* probabilities, int steps, int classes, const QStringList& charset,
                       double stepWidth);
QList<Word> splitWords(const QList<Glyph>& glyphs, const Box& box);
double dominantAngle(const QList<Box>& boxes);
QList<Line> arrangeLines(const QList<Line>& pieces, double angle);

}
