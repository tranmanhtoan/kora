#include <QClipboard>
#include <QCryptographicHash>
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QImage>
#include <QLibrary>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

#include "core/helper_main.h"
#include "core/pdf/pdf_document.h"
#include "core/pdf/pdf_opener.h"
#include "core/platform/helper_process.h"

#include <cstdlib>
#include <numeric>
#include <utility>

using Zalos::Core::Pdf::PageText;
using Zalos::Core::Pdf::PdfDocument;
using Zalos::Core::Pdf::PdfOpener;

namespace {

constexpr int kWaitMs = 20000;

bool writeFile(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

QByteArray readFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QByteArray rc4(const QByteArray& key, QByteArray data) {
    int state[256];
    std::iota(state, state + 256, 0);
    for (int i = 0, j = 0; i < 256; ++i) {
        j = (j + state[i] + uchar(key.at(i % key.size()))) % 256;
        std::swap(state[i], state[j]);
    }
    int i = 0;
    int j = 0;
    for (char& byte : data) {
        i = (i + 1) % 256;
        j = (j + state[i]) % 256;
        std::swap(state[i], state[j]);
        byte = char(uchar(byte) ^ state[(state[i] + state[j]) % 256]);
    }
    return data;
}

QByteArray md5Key(const QByteArray& data) {
    return QCryptographicHash::hash(data, QCryptographicHash::Md5).left(5);
}

QByteArray lockedPdf(const QByteArray& password) {
    const QByteArray padding = QByteArray::fromHex("28BF4E5E4E758A4164004E56FFFA01082E2E00B6D0683E802F0CA9FE6453697A");
    const QByteArray padded = (password + padding).left(32);
    const QByteArray id = QByteArray::fromHex("00112233445566778899AABBCCDDEEFF");
    const QByteArray owner = rc4(md5Key(padded), padded);
    const QByteArray user = rc4(md5Key(padded + owner + QByteArray::fromHex("FCFFFFFF") + id), padding);
    const QList<QByteArray> objects{
        "<< /Type /Catalog /Pages 2 0 R >>",
        "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] >>",
        "<< /Filter /Standard /V 1 /R 2 /P -4 /O <" + owner.toHex() + "> /U <" + user.toHex() + "> >>",
    };
    QByteArray pdf = "%PDF-1.4\n";
    QByteArray offsets = "0000000000 65535 f \n";
    for (int i = 0; i < objects.size(); ++i) {
        offsets += QByteArray::number(pdf.size()).rightJustified(10, '0') + " 00000 n \n";
        pdf += QByteArray::number(i + 1) + " 0 obj\n" + objects.at(i) + "\nendobj\n";
    }
    const QByteArray start = QByteArray::number(pdf.size());
    pdf += "xref\n0 5\n" + offsets + "trailer\n<< /Size 5 /Root 1 0 R /Encrypt 4 0 R /ID [<" + id.toHex() + "> <" + id.toHex()
        + ">] >>\nstartxref\n" + start + "\n%%EOF\n";
    return pdf;
}

bool hasInk(const QImage& image) {
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qGray(image.pixel(x, y)) < 128) return true;
        }
    }
    return false;
}

QString textOf(const PageText& page) {
    return QString::fromUcs4(page.codes.constData(), page.codes.size()).normalized(QString::NormalizationForm_C);
}

}

class TestPdf : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        m_engine = QLibrary(QStringLiteral("pdfium")).load();
        const int font = QFontDatabase::addApplicationFont(QStringLiteral(ZALOS_SOURCE_DIR "/assets/fonts/BeVietnamPro-Regular.ttf"));
        QVERIFY(font >= 0);
        m_family = QFontDatabase::applicationFontFamilies(font).value(0);
        m_path = m_dir.filePath(QStringLiteral("hop-dong.pdf"));
        QPdfWriter writer(m_path);
        writer.setPageSize(QPageSize(QPageSize::A4));
        writer.setResolution(72);
        writer.setTitle(QStringLiteral("Hợp đồng số 12"));
        QPainter painter(&writer);
        painter.setFont(QFont(m_family, 18));
        painter.drawText(40, 60, QStringLiteral("Trang một: Hợp đồng mua bán"));
        QVERIFY(writer.newPage());
        painter.drawText(40, 60, QStringLiteral("Trang hai: Điều khoản thanh toán"));
        QVERIFY(writer.newPage());
        painter.drawText(40, 60, QStringLiteral("Trang ba: Chữ ký hai bên"));
    }

    void opensAndRenders() {
        if (!m_engine) QSKIP("PDFium is not installed");
        PdfDocument document;
        document.setSource(m_path);
        QTRY_COMPARE_WITH_TIMEOUT(document.status(), PdfDocument::Ready, kWaitMs);
        QCOMPARE(document.pageCount(), 3);
        QCOMPARE(document.title(), QStringLiteral("Hợp đồng số 12"));
        QVERIFY(qAbs(document.pageSize(2).width() - 595) < 2);
        QVERIFY(qAbs(document.pageSize(2).height() - 842) < 2);

        QSignalSpy rendered(&document, &PdfDocument::rendered);
        const QSize full(595, 842);
        document.render(0, full, QRect(QPoint(), full));
        QTRY_COMPARE_WITH_TIMEOUT(rendered.size(), 1, kWaitMs);
        const QImage page = rendered.at(0).at(1).value<QImage>();
        QCOMPARE(page.size(), full);
        QVERIFY(hasInk(page));

        document.render(0, full * 3, QRect(0, 0, 600, 300));
        QTRY_COMPARE_WITH_TIMEOUT(rendered.size(), 2, kWaitMs);
        const QImage tile = rendered.at(1).at(1).value<QImage>();
        QCOMPARE(tile.size(), QSize(600, 300));
        QVERIFY(hasInk(tile));
    }

    void findsAndCopiesText() {
        if (!m_engine) QSKIP("PDFium is not installed");
        PdfDocument document;
        document.setSource(m_path);
        QTRY_COMPARE_WITH_TIMEOUT(document.status(), PdfDocument::Ready, kWaitMs);

        QVERIFY(document.search(QStringLiteral("hop dong"), 0));
        QTRY_VERIFY_WITH_TIMEOUT(!document.searching(), kWaitMs);
        QCOMPARE(document.hitCount(), 1);
        QCOMPARE(document.currentHit(), 1);
        QCOMPARE(document.hitsOn(0).size(), 1);
        QVERIFY(!document.search(QStringLiteral("hop dong"), 0));

        QVERIFY(document.search(QStringLiteral("TRANG"), 1));
        QTRY_VERIFY_WITH_TIMEOUT(!document.searching(), kWaitMs);
        QCOMPARE(document.hitCount(), 3);
        QCOMPARE(document.currentHit(), 2);
        document.nextHit();
        document.nextHit();
        QCOMPARE(document.currentHit(), 1);
        document.previousHit();
        QCOMPARE(document.currentHit(), 3);

        QVERIFY(document.search(QStringLiteral("Điều khoản"), 0));
        QTRY_VERIFY_WITH_TIMEOUT(!document.searching(), kWaitMs);
        QCOMPARE(document.hitsOn(1).size(), 1);

        document.requestText(2);
        QTRY_VERIFY_WITH_TIMEOUT(document.pageText(2), kWaitMs);
        QVERIFY(textOf(*document.pageText(2)).contains(QStringLiteral("Chữ ký")));
        QCOMPARE(document.pageText(2)->boxes.size(), document.pageText(2)->codes.size());

        QSignalSpy copied(&document, &PdfDocument::copied);
        document.selectAll();
        QVERIFY(!document.selectionRects(2).isEmpty());
        document.copySelection();
        QTRY_COMPARE_WITH_TIMEOUT(copied.size(), 1, kWaitMs);
        const QString text = QGuiApplication::clipboard()->text();
        QVERIFY2(text.contains(QStringLiteral("Hợp đồng mua bán")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("Chữ ký")), qPrintable(text));
    }

    void asksForThePassword() {
        if (!m_engine) QSKIP("PDFium is not installed");
        const QString path = m_dir.filePath(QStringLiteral("khoa.pdf"));
        QVERIFY(writeFile(path, lockedPdf("matkhau")));
        PdfDocument document;
        document.setSource(path);
        QTRY_COMPARE_WITH_TIMEOUT(document.status(), PdfDocument::NeedsPassword, kWaitMs);
        QVERIFY(!document.passwordRejected());
        document.unlock(QStringLiteral("sai"));
        QTRY_COMPARE_WITH_TIMEOUT(document.status(), PdfDocument::NeedsPassword, kWaitMs);
        QVERIFY(document.passwordRejected());
        document.unlock(QStringLiteral("matkhau"));
        QTRY_COMPARE_WITH_TIMEOUT(document.status(), PdfDocument::Ready, kWaitMs);
        QCOMPARE(document.pageCount(), 1);
    }

    void reportsABrokenFile() {
        if (!m_engine) QSKIP("PDFium is not installed");
        const QString path = m_dir.filePath(QStringLiteral("hong.pdf"));
        QVERIFY(writeFile(path, "this is not a PDF"));
        PdfDocument document;
        document.setSource(path);
        QTRY_COMPARE_WITH_TIMEOUT(document.status(), PdfDocument::Failed, kWaitMs);
        QCOMPARE(document.failure(), PdfDocument::Broken);
    }

    void reportsACrashedHelper() {
        qputenv("NOLA_TEST_PDF_CRASH", "1");
        const auto restore = qScopeGuard([] { qunsetenv("NOLA_TEST_PDF_CRASH"); });
        PdfDocument document;
        document.setSource(m_path);
        QTRY_COMPARE_WITH_TIMEOUT(document.status(), PdfDocument::Failed, kWaitMs);
        QCOMPARE(document.failure(), PdfDocument::Crashed);
    }

    void takesOnlyPdfFiles() {
        const QString pdf = m_dir.filePath(QStringLiteral("bao-gia.PDF"));
        const QString text = m_dir.filePath(QStringLiteral("ghi-chu.txt"));
        QVERIFY(writeFile(pdf, "%PDF-1.4"));
        QVERIFY(writeFile(text, "ghi chú"));
        const QString name = QStringLiteral("Báo giá.pdf");
        QVERIFY(!PdfOpener::offer(pdf, name));

        PdfOpener opener;
        QVERIFY(!PdfOpener::offer(text, QStringLiteral("ghi-chu.txt")));
        QVERIFY(PdfOpener::offer(pdf, name));
        QVERIFY(opener.isOpen());
        QCOMPARE(opener.name(), name);
        QCOMPARE(opener.path(), pdf);

        QSignalSpy saved(&opener, &PdfOpener::saved);
        const QString copy = m_dir.filePath(QStringLiteral("ban-sao.pdf"));
        opener.saveCopy(QUrl::fromLocalFile(copy));
        QTRY_COMPARE_WITH_TIMEOUT(saved.size(), 1, kWaitMs);
        QVERIFY(saved.at(0).at(1).toBool());
        QCOMPARE(readFile(copy), readFile(pdf));

        opener.close();
        QVERIFY(!opener.isOpen());
        opener.useOtherApp(name);
        QVERIFY(!PdfOpener::offer(pdf, name));
        QVERIFY(PdfOpener::offer(pdf, name));
    }

private:
    QTemporaryDir m_dir;
    QString m_family;
    QString m_path;
    bool m_engine{false};
};

int main(int argc, char* argv[]) {
    if (Zalos::Core::isHelperRun(argc, argv)) {
        if (qEnvironmentVariableIsSet("NOLA_TEST_PDF_CRASH")) {
            Zalos::Core::Platform::HelperChannel channel;
            channel.read();
            std::_Exit(3);
        }
        return Zalos::Core::helperMain(argc, argv);
    }
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    TestPdf test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_pdf.moc"
