#pragma once

#include <QCborMap>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>

namespace Zalos::Core::Ocr {

inline constexpr double kLowScore = 0.8;

struct Box {
    double cx{};
    double cy{};
    double width{};
    double height{};
    double angle{};

    QPointF toLocal(const QPointF& point) const;
    QPointF fromLocal(const QPointF& point) const;
    bool contains(const QPointF& point) const;
    QRectF bounds() const;
};

struct Word {
    QString text;
    Box box;
    double score{};
};

struct Line {
    Box box;
    QList<Word> words;
    bool paragraph{};

    QString text() const;
};

enum class CellType { Text, Number, Percent, Money, Date };
enum class CellAlign { Left, Center, Right };

struct Cell {
    int row{};
    int column{};
    int rowSpan{1};
    int columnSpan{1};
    QString text;
    CellAlign align{CellAlign::Left};
    double score{1.0};
    CellType type{CellType::Text};
};

struct Table {
    int rows{};
    int columns{};
    bool commaDecimal{true};
    QList<Cell> cells;
};

struct Page {
    QSizeF size;
    double angle{};
    QList<Line> lines;
    QList<Table> tables;
};

QCborMap toCbor(const Page& page);
Page pageFromCbor(const QCborMap& map);

}
