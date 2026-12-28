#pragma once

#include "ocr_page.h"

#include <QImage>
#include <QRectF>

namespace Zalos::Core::Ocr {

struct Straight {
    Box frame;

    QPointF flat(const QPointF& point) const { return frame.toLocal(point) + QPointF(frame.cx, frame.cy); }
    QPointF picture(const QPointF& point) const { return frame.fromLocal(point - QPointF(frame.cx, frame.cy)); }
};

struct GridCell {
    int row{};
    int column{};
    int rowSpan{1};
    int columnSpan{1};
    QRectF area;
};

struct Grid {
    int rows{};
    int columns{};
    QRectF area;
    QList<GridCell> cells;
};

struct Value {
    CellType type{CellType::Text};
    double number{};
    int decimals{};
    bool grouped{};
    QString currency;
};

QImage straighten(const QImage& grey, const Straight& straight);
QList<Grid> findGrids(const QImage& flat, double lineHeight);
QList<Box> splitAtRules(const QList<Box>& boxes, const QList<Grid>& grids, const Straight& straight);
QRectF inkArea(const QImage& flat, const QRectF& cell, double lineHeight);
QList<Table> buildTables(const QList<Grid>& grids, const QList<Line>& lines, const Straight& straight,
                         const QList<QPointF>& unread);
Value classify(const QString& text, bool commaDecimal);

}
