#pragma once

#include "ocr_page.h"

#include <QImage>
#include <QObject>
#include <QTimer>

#include <functional>

namespace Zalos::Core::Platform {
class HelperProcess;
}

namespace Zalos::Core::Ocr {

class Reader : public QObject {
    Q_OBJECT
public:
    using Done = std::function<void(const Page& page, const QString& error)>;

    explicit Reader(QObject* parent = nullptr);

    static Reader* shared();
    static bool isSupported();

    int read(const QImage& picture, Done done);
    int readFile(const QString& path, Done done);
    void cancel(int id);

private:
    struct Job {
        int id;
        QCborMap request;
        Done done;
    };

    int enqueue(QCborMap request, Done done);
    void start();
    void receive(const QCborMap& message);
    void finish(const Page& page, const QString& error);
    void dropHelper(bool kill);

    QList<Job> m_jobs;
    Platform::HelperProcess* m_helper{};
    QTimer m_idle;
    int m_lastId{};
    bool m_running{};
};

}
