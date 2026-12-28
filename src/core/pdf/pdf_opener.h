#pragma once

#include <QObject>
#include <QString>
#include <QUrl>

namespace Zalos::Core::Pdf {

class PdfOpener : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool open READ isOpen NOTIFY changed FINAL)
    Q_PROPERTY(QString path READ path NOTIFY changed FINAL)
    Q_PROPERTY(QString name READ name NOTIFY changed FINAL)

public:
    explicit PdfOpener(QObject* parent = nullptr);
    ~PdfOpener() override;

    static bool offer(const QString& path, const QString& title);

    bool isOpen() const { return !m_path.isEmpty(); }
    QString path() const { return m_path; }
    QString name() const { return m_name; }

    Q_INVOKABLE void close();
    Q_INVOKABLE void useOtherApp(const QString& pathOrName) { m_otherApp = pathOrName; }
    Q_INVOKABLE void saveCopy(const QUrl& destination);

signals:
    void changed();
    void saved(const QString& path, bool ok);

private:
    static inline PdfOpener* s_instance = nullptr;

    QString m_path;
    QString m_name;
    QString m_otherApp;
};

}
