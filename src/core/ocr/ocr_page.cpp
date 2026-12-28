#include "ocr_page.h"

#include <QCborArray>
#include <QStringList>
#include <QtMath>

#include <cmath>

namespace Zalos::Core::Ocr {

namespace {

QCborArray toArray(const Box& box) {
    return {box.cx, box.cy, box.width, box.height, box.angle};
}

Box boxFrom(const QCborValue& value) {
    const QCborArray array = value.toArray();
    return {array[0].toDouble(), array[1].toDouble(), array[2].toDouble(), array[3].toDouble(), array[4].toDouble()};
}

}

QPointF Box::toLocal(const QPointF& point) const {
    const double radians = qDegreesToRadians(angle);
    const double c = std::cos(radians);
    const double s = std::sin(radians);
    const double dx = point.x() - cx;
    const double dy = point.y() - cy;
    return {dx * c + dy * s, dy * c - dx * s};
}

QPointF Box::fromLocal(const QPointF& point) const {
    const double radians = qDegreesToRadians(angle);
    const double c = std::cos(radians);
    const double s = std::sin(radians);
    return {cx + point.x() * c - point.y() * s, cy + point.x() * s + point.y() * c};
}

bool Box::contains(const QPointF& point) const {
    const QPointF local = toLocal(point);
    return std::abs(local.x()) <= width / 2 && std::abs(local.y()) <= height / 2;
}

QRectF Box::bounds() const {
    const double radians = qDegreesToRadians(angle);
    const double c = std::abs(std::cos(radians));
    const double s = std::abs(std::sin(radians));
    const QSizeF size(width * c + height * s, width * s + height * c);
    return {QPointF(cx - size.width() / 2, cy - size.height() / 2), size};
}

QString Line::text() const {
    QStringList parts;
    for (const Word& word : words) parts << word.text;
    return parts.join(u' ');
}

QCborMap toCbor(const Page& page) {
    QCborArray lines;
    for (const Line& line : page.lines) {
        QCborArray words;
        for (const Word& word : line.words) words.append(QCborArray{word.text, toArray(word.box), word.score});
        lines.append(QCborArray{toArray(line.box), line.paragraph, words});
    }
    QCborArray tables;
    for (const Table& table : page.tables) {
        QCborArray cells;
        for (const Cell& cell : table.cells) {
            cells.append(QCborArray{cell.row, cell.column, cell.rowSpan, cell.columnSpan, cell.text, int(cell.align),
                                    cell.score, int(cell.type)});
        }
        tables.append(QCborArray{table.rows, table.columns, table.commaDecimal, cells});
    }
    return {
        {QStringLiteral("width"), page.size.width()},
        {QStringLiteral("height"), page.size.height()},
        {QStringLiteral("angle"), page.angle},
        {QStringLiteral("lines"), lines},
        {QStringLiteral("tables"), tables},
    };
}

Page pageFromCbor(const QCborMap& map) {
    Page page;
    page.size = {map[QStringLiteral("width")].toDouble(), map[QStringLiteral("height")].toDouble()};
    page.angle = map[QStringLiteral("angle")].toDouble();
    for (const QCborValue& value : map[QStringLiteral("lines")].toArray()) {
        const QCborArray entry = value.toArray();
        Line line{boxFrom(entry[0]), {}, entry[1].toBool()};
        for (const QCborValue& item : entry[2].toArray()) {
            const QCborArray word = item.toArray();
            line.words.append({word[0].toString(), boxFrom(word[1]), word[2].toDouble()});
        }
        page.lines.append(line);
    }
    for (const QCborValue& value : map[QStringLiteral("tables")].toArray()) {
        const QCborArray entry = value.toArray();
        Table table{int(entry[0].toInteger()), int(entry[1].toInteger()), entry[2].toBool(), {}};
        for (const QCborValue& item : entry[3].toArray()) {
            const QCborArray cell = item.toArray();
            table.cells.append({int(cell[0].toInteger()), int(cell[1].toInteger()), int(cell[2].toInteger()),
                                int(cell[3].toInteger()), cell[4].toString(), CellAlign(cell[5].toInteger()),
                                cell[6].toDouble(), CellType(cell[7].toInteger())});
        }
        page.tables.append(table);
    }
    return page;
}

}
