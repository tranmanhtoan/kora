#include "table_export.h"

#include "table_detect.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

#include <algorithm>

namespace Zalos::Core::Ocr {

namespace {

QString attribute(const char* name, const QJsonObject& value) {
    const QString json = QString::fromUtf8(QJsonDocument(value).toJson(QJsonDocument::Compact));
    return QStringLiteral(" %1=\"%2\"").arg(QLatin1String(name), json.toHtmlEscaped());
}

QString excelFormat(const QString& format) {
    QString escaped;
    for (const QChar c : format) {
        if (c == u'"') {
            escaped += QLatin1String("\\0022");
            continue;
        }
        if (QStringView(u"#,.@% /").contains(c)) escaped += u'\\';
        escaped += c;
    }
    return QStringLiteral(" style='mso-number-format:\"%1\"'").arg(escaped);
}

QString numberFormat(const Value& value) {
    const QString decimals = value.decimals > 0 ? u'.' + QString(value.decimals, u'0') : QString();
    switch (value.type) {
    case CellType::Percent:
        return u'0' + decimals + u'%';
    case CellType::Money:
        if (value.currency == QLatin1String("$")) return QStringLiteral("\"$\"#,##0") + decimals;
        return QStringLiteral("#,##0") + decimals + QStringLiteral(" \"%1\"").arg(value.currency);
    case CellType::Date:
        return QStringLiteral("dd/mm/yyyy");
    default:
        if (value.grouped) return QStringLiteral("#,##0") + decimals;
        return decimals.isEmpty() ? QString() : u'0' + decimals;
    }
}

QString typing(const Cell& cell, const Value& value) {
    if (value.type == CellType::Text) {
        if (cell.text.isEmpty()) return {};
        return QStringLiteral(" x:str sdnum=\"1033;0;@\"")
               + attribute("data-sheets-value", {{QStringLiteral("1"), 2}, {QStringLiteral("2"), cell.text}})
               + excelFormat(QStringLiteral("@"));
    }
    const QString number = QString::number(value.number, 'g', 15);
    QString out = QStringLiteral(" x:num=\"%1\" sdval=\"%1\"").arg(number)
                  + attribute("data-sheets-value", {{QStringLiteral("1"), 3}, {QStringLiteral("3"), value.number}});
    const QString format = numberFormat(value);
    if (format.isEmpty()) return out;
    out += QStringLiteral(" sdnum=\"1033;0;%1\"").arg(format.toHtmlEscaped()) + excelFormat(format);
    const int kind = value.type == CellType::Percent ? 3
                     : value.type == CellType::Money ? 4
                     : value.type == CellType::Date  ? 5
                                                     : 0;
    if (kind) {
        out += attribute("data-sheets-numberformat",
                         {{QStringLiteral("1"), kind}, {QStringLiteral("2"), format}, {QStringLiteral("3"), 1}});
    }
    return out;
}

QList<Cell> inReadingOrder(const Table& table) {
    QList<Cell> cells = table.cells;
    std::sort(cells.begin(), cells.end(), [](const Cell& a, const Cell& b) {
        return a.row != b.row ? a.row < b.row : a.column < b.column;
    });
    return cells;
}

}

QString toTsv(const Table& table) {
    QList<QStringList> rows(table.rows, QStringList(table.columns));
    for (const Cell& cell : table.cells) {
        QString text = cell.text;
        if (text.contains(u'\n') || text.contains(u'\t') || text.contains(u'"')) {
            text = u'"' + text.replace(u'"', QLatin1String("\"\"")) + u'"';
        }
        rows[cell.row][cell.column] = text;
    }
    QStringList lines;
    for (const QStringList& row : std::as_const(rows)) lines << row.join(u'\t');
    return lines.join(u'\n');
}

QString toHtml(const Table& table) {
    QString html = QStringLiteral(
        "<html xmlns:o=\"urn:schemas-microsoft-com:office:office\" xmlns:x=\"urn:schemas-microsoft-com:office:excel\">"
        "<head><meta charset=\"utf-8\"><style>table{border-collapse:collapse}td{border:1px solid #bfbfbf;"
        "padding:2px 6px}br{mso-data-placement:same-cell}</style></head><body><google-sheets-html-origin><table>");
    const QList<Cell> cells = inReadingOrder(table);
    auto next = cells.cbegin();
    for (int row = 0; row < table.rows; ++row) {
        html += QLatin1String("<tr>");
        for (; next != cells.cend() && next->row == row; ++next) {
            const Value value = classify(next->text, table.commaDecimal);
            html += QLatin1String("<td");
            if (next->columnSpan > 1) html += QStringLiteral(" colspan=\"%1\"").arg(next->columnSpan);
            if (next->rowSpan > 1) html += QStringLiteral(" rowspan=\"%1\"").arg(next->rowSpan);
            const bool right = value.type != CellType::Text || next->align == CellAlign::Right;
            if (right) html += QLatin1String(" align=\"right\"");
            else if (next->align == CellAlign::Center) html += QLatin1String(" align=\"center\"");
            html += typing(*next, value) + u'>';
            html += next->text.toHtmlEscaped().replace(u'\n', QLatin1String("<br>"));
            html += QLatin1String("</td>");
        }
        html += QLatin1String("</tr>");
    }
    html += QLatin1String("</table></google-sheets-html-origin></body></html>");
    return html;
}

}
