#include <QClipboard>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>
#include <QPainter>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>
#include <vector>

#include "core/helper_main.h"
#include "core/ocr/ocr_postprocess.h"
#include "core/ocr/ocr_reader.h"
#include "core/ocr/ocr_runtime.h"
#include "core/ocr/picture_text.h"
#include "core/ocr/table_detect.h"
#include "core/ocr/table_export.h"

using namespace Zalos::Core::Ocr;

namespace {

constexpr int kReadTimeoutMs = 60000;

std::vector<float> probabilities(const std::vector<int>& best, int classes) {
    std::vector<float> values(best.size() * classes, 0.0f);
    for (size_t step = 0; step < best.size(); ++step) values[step * classes + best[step]] = 0.9f;
    return values;
}

Word word(const QString& text, double x, double y, double width, double score = 0.99) {
    return {text, {x, y, width, 20, 0}, score};
}

Line line(const QList<Word>& words) {
    double left = words.first().box.cx - words.first().box.width / 2;
    double right = words.last().box.cx + words.last().box.width / 2;
    return {{(left + right) / 2, words.first().box.cy, right - left, 20, 0}, words, false};
}

QImage gridPicture() {
    QImage picture(400, 200, QImage::Format_Grayscale8);
    picture.fill(Qt::white);
    QPainter painter(&picture);
    painter.setPen(QPen(Qt::black, 2));
    for (const int y : {20, 60, 100, 140}) painter.drawLine(20, y, 380, y);
    for (const int x : {20, 380}) painter.drawLine(x, 20, x, 140);
    painter.drawLine(140, 60, 140, 140);
    painter.drawLine(260, 20, 260, 140);
    return picture;
}

Table sampleTable() {
    Table table{2, 3, true, {}};
    table.cells.append({0, 0, 1, 2, QStringLiteral("Mã số"), CellAlign::Center, 1.0, CellType::Text});
    table.cells.append({0, 2, 1, 1, QStringLiteral("Tiền"), CellAlign::Right, 1.0, CellType::Text});
    table.cells.append({1, 0, 1, 1, QStringLiteral("0355512575"), CellAlign::Left, 1.0, CellType::Text});
    table.cells.append({1, 1, 1, 1, QStringLiteral("12,5%"), CellAlign::Right, 0.6, CellType::Percent});
    table.cells.append({1, 2, 1, 1, QStringLiteral("65.500"), CellAlign::Right, 1.0, CellType::Number});
    return table;
}

QImage documentPicture(const QString& family) {
    QImage picture(1000, 560, QImage::Format_RGB32);
    picture.fill(Qt::white);
    QPainter painter(&picture);
    painter.setPen(Qt::black);
    QFont font(family);
    font.setPixelSize(26);
    painter.setFont(font);
    painter.drawText(40, 60, QStringLiteral("Phiếu giao hàng số 0042"));
    painter.drawText(40, 110, QStringLiteral("Người nhận: Nguyễn Thị Hồng, phường Bến Nghé"));
    const QList<QStringList> rows{
        {QStringLiteral("Tên hàng"), QStringLiteral("Mã số"), QStringLiteral("Thành tiền")},
        {QStringLiteral("Gạo tẻ thơm"), QStringLiteral("0355512575"), QStringLiteral("65.500")},
        {QStringLiteral("Nước mắm cốt"), QStringLiteral("0912000111"), QStringLiteral("128.000")},
    };
    const QList<int> columns{40, 360, 620, 880};
    for (int row = 0; row < rows.size(); ++row) {
        const int top = 220 + row * 60;
        for (int column = 0; column < 3; ++column) {
            const QRect cell(columns[column], top, columns[column + 1] - columns[column], 60);
            painter.setPen(QPen(QColor(0x88, 0x88, 0x88), 2));
            painter.drawRect(cell);
            painter.setPen(Qt::black);
            painter.drawText(cell.adjusted(12, 0, -12, 0),
                             Qt::AlignVCenter | (column == 2 ? Qt::AlignRight : Qt::AlignLeft), rows[row][column]);
        }
    }
    return picture;
}

}

class TestOcr : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        const int id = QFontDatabase::addApplicationFont(
            QStringLiteral(ZALOS_SOURCE_DIR "/assets/fonts/BeVietnamPro-Regular.ttf"));
        QVERIFY(id >= 0);
        m_family = QFontDatabase::applicationFontFamilies(id).value(0);
    }

    void findsTurnedBoxes() {
        constexpr int width = 320;
        constexpr int height = 160;
        const Box wanted{160, 80, 200, 20, 10};
        std::vector<float> scores(width * height, 0.0f);
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                if (wanted.contains(QPointF(x, y))) scores[y * width + x] = 0.95f;
            }
        }
        const QList<Box> boxes = boxesFromScores(scores.data(), width, height, width, 0.5);
        QCOMPARE(boxes.size(), 1);
        const Box& box = boxes.first();
        QVERIFY(std::abs(box.angle - 10) < 1.5);
        QVERIFY(std::abs(box.cx - 320) < 3);
        QVERIFY(std::abs(box.cy - 160) < 3);
        QVERIFY2(box.width > 440 && box.width < 480, qPrintable(QString::number(box.width)));
        QVERIFY2(box.height > 80 && box.height < 112, qPrintable(QString::number(box.height)));
    }

    void decodesAndSplitsWords() {
        const QStringList charset{QString(), QStringLiteral("a"), QStringLiteral("b"), QStringLiteral(" ")};
        const std::vector<float> values = probabilities({1, 1, 0, 1, 2, 3, 3, 2, 0}, int(charset.size()));
        const QList<Glyph> glyphs = decodeCtc(values.data(), 9, int(charset.size()), charset, 10);
        QString text;
        for (const Glyph& glyph : glyphs) text += glyph.text;
        QCOMPARE(text, QStringLiteral("aab b"));
        const QList<Word> words = splitWords(glyphs, {45, 10, 90, 20, 0});
        QCOMPARE(words.size(), 2);
        QCOMPARE(words[0].text, QStringLiteral("aab"));
        QCOMPARE(words[1].text, QStringLiteral("b"));
        QVERIFY(words[0].box.cx + words[0].box.width / 2 <= words[1].box.cx - words[1].box.width / 2 + 0.001);
    }

    void ordersRowsAndParagraphs() {
        const QList<Line> lines = arrangeLines(
            {line({word("ba", 40, 130, 30)}), line({word("hai", 200, 42, 30)}), line({word("một", 40, 40, 30)})}, 0);
        QCOMPARE(lines.size(), 2);
        QCOMPARE(lines[0].text(), QStringLiteral("một hai"));
        QVERIFY(!lines[0].paragraph);
        QCOMPARE(lines[1].text(), QStringLiteral("ba"));
        QVERIFY(lines[1].paragraph);
    }

    void findsRuledTableWithMergedCell() {
        const QList<Grid> grids = findGrids(gridPicture(), 20);
        QCOMPARE(grids.size(), 1);
        QCOMPARE(grids[0].rows, 3);
        QCOMPARE(grids[0].columns, 3);
        QCOMPARE(grids[0].cells.size(), 8);
        QCOMPARE(grids[0].cells.first().columnSpan, 2);
    }

    void buildsAlignedTable() {
        QList<Line> lines;
        for (int row = 0; row < 3; ++row) {
            const double y = 40 + row * 40;
            lines.append(line({word("Gạo", 40, y, 50), word("12", 200, y, 30), word("18.500", 320, y, 60)}));
        }
        const QList<Table> tables = buildTables({}, lines, Straight{}, {});
        QCOMPARE(tables.size(), 1);
        QCOMPARE(tables[0].rows, 3);
        QCOMPARE(tables[0].columns, 3);
        QCOMPARE(toTsv(tables[0]).section('\n', 0, 0), QStringLiteral("Gạo\t12\t18.500"));
    }

    void classifiesValues() {
        QCOMPARE(classify("65.500", true).type, CellType::Number);
        QCOMPARE(classify("65.500", true).number, 65500.0);
        QCOMPARE(classify("1,234.50", false).number, 1234.5);
        QCOMPARE(classify("-7", true).number, -7.0);
        QCOMPARE(classify("12,5%", true).type, CellType::Percent);
        QCOMPARE(classify("12,5%", true).number, 0.125);
        QCOMPARE(classify("1.250.000 đ", true).type, CellType::Money);
        QCOMPARE(classify("$40", true).currency, QStringLiteral("$"));
        QCOMPARE(classify("01/12/2026", true).type, CellType::Date);
        QCOMPARE(classify("01/12/2026", true).number, 46357.0);
        for (const char* text : {"0355512575", "0101243150", "1234567890123", "31/02/2026", "12-2026", "A12", ""}) {
            QCOMPARE(classify(QString::fromUtf8(text), true).type, CellType::Text);
        }
    }

    void writesClipboardFormats() {
        const Table table = sampleTable();
        QCOMPARE(toTsv(table), QStringLiteral("Mã số\t\tTiền\n0355512575\t12,5%\t65.500"));
        const QString html = toHtml(table);
        QVERIFY(html.contains(QStringLiteral("colspan=\"2\"")));
        QVERIFY(html.contains(QStringLiteral("x:num=\"65500\"")));
        QVERIFY(html.contains(QStringLiteral("x:num=\"0.125\"")));
        QVERIFY(html.contains(QStringLiteral("x:str")));
        QVERIFY(html.contains(QStringLiteral("data-sheets-value=\"{&quot;1&quot;:2,&quot;2&quot;:&quot;0355512575&quot;}\"")));
        QVERIFY(html.contains(QStringLiteral("mso-number-format:\"\\@\"")));
        QVERIFY(html.contains(QStringLiteral(">65.500</td>")));
    }

    void selectsAndCopies() {
        Page page{{400, 200}, 0, {line({word("một", 40, 20, 40), word("hai", 100, 20, 40)}), line({word("ba", 40, 90, 30)})},
                  {sampleTable()}};
        page.lines[1].paragraph = true;
        PictureText reader;
        reader.setPage(page);
        QCOMPARE(reader.wordCount(), 3);
        QCOMPARE(reader.lines(), (QStringList{"một hai", "ba"}));
        QCOMPARE(reader.wordAt(100, 20), 1);
        QCOMPARE(reader.wordAt(300, 150), -1);
        QCOMPARE(reader.nearestWord(300, 95), 2);
        QCOMPARE(reader.textFor(2, 0), QStringLiteral("một hai\n\nba"));
        QCOMPARE(reader.rectsFor(0, 2).size(), 2);
        reader.select(0, 1);
        QCOMPARE(reader.selectedText(), QStringLiteral("một hai"));
        QCOMPARE(reader.selection().size(), 1);
        QCOMPARE(reader.selection().first().width, 100.0);

        const PictureTable shown = reader.table(0);
        QCOMPARE(shown.cells.size(), 5);
        QVERIFY(shown.cells[3].low);
        reader.setCellText(0, 3, QStringLiteral("13%"));
        QVERIFY(!reader.table(0).cells[3].low);
        reader.copyTable(0);
        const QMimeData* copied = QGuiApplication::clipboard()->mimeData();
        QVERIFY(copied->hasHtml());
        QVERIFY(copied->text().contains(QStringLiteral("0355512575\t13%")));
    }

    void reportsUnreadablePicture() {
        Reader reader;
        QString error;
        reader.readFile(m_folder.filePath(QStringLiteral("missing.png")),
                        [&](const Page&, const QString& code) { error = code; });
        QTRY_COMPARE_WITH_TIMEOUT(error, QStringLiteral("bad_picture"), kReadTimeoutMs);
    }

    void readsPictureInHelper() {
        if (!runtimeAvailable()) QSKIP("onnxruntime is not installed");
        const QString path = m_folder.filePath(QStringLiteral("phiếu giao hàng.png"));
        QVERIFY(documentPicture(m_family).save(path));

        PictureText reader;
        const QString url = QUrl::fromLocalFile(path).toString();
        reader.read(url);
        QVERIFY(reader.busy());
        QTRY_VERIFY_WITH_TIMEOUT(reader.done(), kReadTimeoutMs);
        QCOMPARE(reader.error(), QString());
        QCOMPARE(reader.source(), url);
        QCOMPARE(reader.pictureSize(), QSizeF(1000, 560));
        const QString text = reader.textFor(0, reader.wordCount() - 1);
        QVERIFY2(text.contains(QStringLiteral("Nguyễn Thị Hồng")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("Phiếu giao hàng số 0042")), qPrintable(text));
        QCOMPARE(reader.tableCount(), 1);
        const QString table = [&] {
            reader.copyTable(0);
            return QGuiApplication::clipboard()->text();
        }();
        QCOMPARE(table.split('\n').size(), 3);
        QCOMPARE(table.section('\n', 1, 1), QStringLiteral("Gạo tẻ thơm\t0355512575\t65.500"));
    }

    void cancellingKeepsOtherReads() {
        if (!runtimeAvailable()) QSKIP("onnxruntime is not installed");
        Reader reader;
        bool cancelled = false;
        Page page;
        QString error = QStringLiteral("pending");
        const QImage picture = documentPicture(m_family);
        const int first = reader.read(picture, [&](const Page&, const QString&) { cancelled = true; });
        reader.read(picture, [&](const Page& read, const QString& code) {
            page = read;
            error = code;
        });
        reader.cancel(first);
        QTRY_COMPARE_WITH_TIMEOUT(error, QString(), kReadTimeoutMs);
        QVERIFY(!cancelled);
        QVERIFY(!page.lines.isEmpty());
    }

private:
    QString m_family;
    QTemporaryDir m_folder;
};

int main(int argc, char* argv[]) {
    if (Zalos::Core::isHelperRun(argc, argv)) return Zalos::Core::helperMain(argc, argv);
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    TestOcr test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_ocr.moc"
