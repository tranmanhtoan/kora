#pragma once

#include <QByteArray>
#include <QString>

#include <atomic>
#include <memory>
#include <optional>

namespace Zalos::Core::Offline::Slim {

enum State { Untouched = 0, Checked = 1, Reencoded = 2, Kept = 3 };

struct Job {
    QString urlHash;
    QString kind;
    QString accountDir;
    QString path;
    QString tempPath;
    QString encoder;
    bool nvenc{false};
};

struct Result {
    QString contentHash;
    qint64 originalSize{0};
    qint64 slimSize{0};
};

struct VideoTools {
    QString encoder;
    bool nvenc{false};
    bool plays{false};
};

using Cancelled = std::shared_ptr<std::atomic_bool>;

std::optional<QByteArray> optimizedJpeg(const QByteArray& jpeg);
VideoTools findVideoTools();
Result shrink(const Job& job, const Cancelled& cancelled);
bool linkFile(const QString& source, const QString& target);
bool moveOver(const QString& source, const QString& target);
bool runningOnBattery();

}
