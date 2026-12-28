#pragma once

#include <QtQml/qqmlregistration.h>

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QStringList>
#include <QUrl>

namespace Zalos::Core::Platform {

class Diagnostics : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

public:
    struct Entry {
        QString name;
        QByteArray data;
    };

    static constexpr int kPreviewLines = 200;

    static inline Diagnostics* s_instance = nullptr;

    explicit Diagnostics(QObject* parent = nullptr);
    ~Diagnostics() override;

    static QString filtered(const QString& log, const QString& home);
    static QString policyReport();
    static QByteArray zip(const QList<Entry>& entries);
    static QString logDirectory();

    Q_INVOKABLE QStringList prepare();
    Q_INVOKABLE QString preview(int index) const;
    Q_INVOKABLE QUrl suggestedFile() const;
    Q_INVOKABLE bool save(const QUrl& target) const;

private:
    QList<Entry> m_entries;
};

}
