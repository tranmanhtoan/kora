#pragma once

#include "ocr_page.h"

#include <QList>
#include <QObject>
#include <QSizeF>
#include <QStringList>

namespace Zalos::Core::Ocr {

struct PictureBox {
    Q_GADGET
    Q_PROPERTY(qreal x MEMBER x CONSTANT)
    Q_PROPERTY(qreal y MEMBER y CONSTANT)
    Q_PROPERTY(qreal width MEMBER width CONSTANT)
    Q_PROPERTY(qreal height MEMBER height CONSTANT)
    Q_PROPERTY(qreal angle MEMBER angle CONSTANT)

public:
    qreal x{0.0};
    qreal y{0.0};
    qreal width{0.0};
    qreal height{0.0};
    qreal angle{0.0};
    friend bool operator==(const PictureBox&, const PictureBox&) = default;
};

struct PictureCell {
    Q_GADGET
    Q_PROPERTY(QString text MEMBER text CONSTANT)
    Q_PROPERTY(qreal left MEMBER left CONSTANT)
    Q_PROPERTY(qreal top MEMBER top CONSTANT)
    Q_PROPERTY(qreal width MEMBER width CONSTANT)
    Q_PROPERTY(qreal height MEMBER height CONSTANT)
    Q_PROPERTY(int align MEMBER align CONSTANT)
    Q_PROPERTY(bool low MEMBER low CONSTANT)

public:
    QString text;
    qreal left{0.0};
    qreal top{0.0};
    qreal width{0.0};
    qreal height{0.0};
    int align{0};
    bool low{false};
    friend bool operator==(const PictureCell&, const PictureCell&) = default;
};

struct PictureTable {
    Q_GADGET
    Q_PROPERTY(QList<Zalos::Core::Ocr::PictureCell> cells MEMBER cells CONSTANT)
    Q_PROPERTY(qreal width MEMBER width CONSTANT)
    Q_PROPERTY(qreal height MEMBER height CONSTANT)

public:
    QList<PictureCell> cells;
    qreal width{0.0};
    qreal height{0.0};
    friend bool operator==(const PictureTable&, const PictureTable&) = default;
};

class PictureText : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool supported READ supported CONSTANT FINAL)
    Q_PROPERTY(bool busy READ busy NOTIFY changed FINAL)
    Q_PROPERTY(bool done READ done NOTIFY changed FINAL)
    Q_PROPERTY(QString error READ error NOTIFY changed FINAL)
    Q_PROPERTY(QString source READ source NOTIFY changed FINAL)
    Q_PROPERTY(QSizeF pictureSize READ pictureSize NOTIFY changed FINAL)
    Q_PROPERTY(QStringList lines READ lines NOTIFY changed FINAL)
    Q_PROPERTY(int wordCount READ wordCount NOTIFY changed FINAL)
    Q_PROPERTY(int tableCount READ tableCount NOTIFY changed FINAL)
    Q_PROPERTY(Zalos::Core::Ocr::PictureTable shownTable READ shownTable NOTIFY shownTableChanged FINAL)
    Q_PROPERTY(QList<Zalos::Core::Ocr::PictureBox> selection READ selection NOTIFY selectionChanged FINAL)
    Q_PROPERTY(QString selectedText READ selectedText NOTIFY selectionChanged FINAL)

public:
    explicit PictureText(QObject* parent = nullptr);
    ~PictureText() override;

    bool supported() const;
    bool busy() const { return m_job != 0; }
    bool done() const { return m_done; }
    QString error() const { return m_error; }
    QString source() const { return m_url; }
    QSizeF pictureSize() const { return m_page.size; }
    QStringList lines() const;
    int wordCount() const { return int(m_words.size()); }
    int tableCount() const { return int(m_page.tables.size()); }
    PictureTable shownTable() const { return m_shownTable; }
    QList<PictureBox> selection() const { return m_selection; }
    QString selectedText() const { return textFor(m_from, m_to); }

    Q_INVOKABLE void read(const QString& url);
    Q_INVOKABLE void clear();
    Q_INVOKABLE int wordAt(qreal x, qreal y) const;
    Q_INVOKABLE int nearestWord(qreal x, qreal y) const;
    Q_INVOKABLE QList<Zalos::Core::Ocr::PictureBox> rectsFor(int from, int to) const;
    Q_INVOKABLE QString textFor(int from, int to) const;
    Q_INVOKABLE void select(int from, int to);
    PictureTable table(int index) const;
    Q_INVOKABLE void showTable(int index);
    Q_INVOKABLE void setCellText(int table, int cell, const QString& text);
    Q_INVOKABLE void copyTable(int table) const;

    void setPage(const Page& page);

signals:
    void changed();
    void selectionChanged();
    void shownTableChanged();

private:
    struct Placed {
        Word word;
        qsizetype line;
    };

    void reset();

    Page m_page;
    PictureTable m_shownTable;
    QList<Placed> m_words;
    QList<PictureBox> m_selection;
    QString m_url;
    QString m_error;
    int m_job{0};
    int m_from{-1};
    int m_to{-1};
    bool m_done{false};
};

}

Q_DECLARE_METATYPE(Zalos::Core::Ocr::PictureBox)
Q_DECLARE_METATYPE(Zalos::Core::Ocr::PictureCell)
