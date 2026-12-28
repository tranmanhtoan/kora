#include "diagnostics.h"

#include "app_identity.h"
#include "policy.h"
#include "network/log_redaction.h"

#include <QDataStream>
#include <QDate>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QLocale>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScreen>
#include <QStandardPaths>
#include <QSysInfo>

#include <zlib.h>

namespace Zalos::Core::Platform {

namespace {

constexpr qint64 kLogLimit = 4 * 1024 * 1024;

QString filteredLine(QString line, const QString& home) {
    const qsizetype open = line.indexOf(QLatin1Char('{'));
    const qsizetype close = line.lastIndexOf(QLatin1Char('}'));
    if (open >= 0 && close > open) {
        const QByteArray json = line.mid(open, close - open + 1).toUtf8();
        if (QJsonDocument::fromJson(json).isObject())
            line.replace(open, close - open + 1, Network::jsonShapeForLog(json));
    }
    if (!home.isEmpty()) {
        line.replace(home, QStringLiteral("<home>"), Qt::CaseInsensitive);
        line.replace(QDir::toNativeSeparators(home), QStringLiteral("<home>"), Qt::CaseInsensitive);
    }
    static const QRegularExpression address(
        QStringLiteral(R"(\b(https?|wss?)://(?:[^/\s@"']*@)?([^/\s:?#"']+)[^\s"']*)"));
    static const QRegularExpression path(
        QStringLiteral(R"(\b[A-Za-z]:[\\/][^\s"']*|(?<![\w:/])/(?:home|Users|tmp|var|run)/[^\s"']*)"));
    static const QRegularExpression quoted(QStringLiteral(R"("(?:[^"\\]|\\.)*")"));
    static const QRegularExpression foreign(QStringLiteral(R"([^\s]*[^\x00-\x7F][^\s]*(?:\s+[^\s]*[^\x00-\x7F][^\s]*)*)"));
    static const QRegularExpression email(QStringLiteral(R"([^\s<>]+@[^\s<>]+\.[^\s<>]+)"));
    static const QRegularExpression internet(QStringLiteral(R"(\b\d{1,3}(?:\.\d{1,3}){3}\b)"));
    static const QRegularExpression number(QStringLiteral(R"(\d+(?:\.\d+)?e\+\d+|\d{5,})"));
    static const QRegularExpression token(QStringLiteral(R"([A-Za-z0-9+=_-]{32,})"));
    line.replace(quoted, QStringLiteral("\"<text>\""));
    line.replace(address, QStringLiteral("\\1://\\2/..."));
    line.replace(path, QStringLiteral("<path>"));
    line.replace(email, QStringLiteral("<email>"));
    line.replace(foreign, QStringLiteral("<text>"));
    line.replace(internet, QStringLiteral("<ip>"));
    line.replace(number, QStringLiteral("<number>"));
    line.replace(token, QStringLiteral("<token>"));
    return line;
}

QString readTail(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    if (file.size() > kLogLimit) file.seek(file.size() - kLogLimit);
    return QString::fromUtf8(file.readAll());
}

QString systemReport() {
    QStringList lines{
        QStringLiteral("Kora: ") + QStringLiteral(ZALOS_APP_VERSION),
        QStringLiteral("Qt: ") + QString::fromLatin1(qVersion()),
        QStringLiteral("System: ") + QSysInfo::prettyProductName(),
        QStringLiteral("Kernel: ") + QSysInfo::kernelType() + QLatin1Char(' ') + QSysInfo::kernelVersion(),
        QStringLiteral("CPU: ") + QSysInfo::currentCpuArchitecture(),
        QStringLiteral("Locale: ") + QLocale::system().name(),
        QStringLiteral("Graphics API: %1").arg(int(QQuickWindow::graphicsApi())),
        QStringLiteral("Quick backend: ") + QQuickWindow::sceneGraphBackend(),
        QStringLiteral("Platform: ") + QGuiApplication::platformName(),
    };
    for (const QScreen* screen : QGuiApplication::screens()) {
        lines << QStringLiteral("Screen: %1x%2 @%3")
                     .arg(screen->size().width())
                     .arg(screen->size().height())
                     .arg(screen->devicePixelRatio());
    }
    return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

}

Diagnostics::Diagnostics(QObject* parent) : QObject(parent) {
    s_instance = this;
}

Diagnostics::~Diagnostics() {
    if (s_instance == this) s_instance = nullptr;
}

QString Diagnostics::filtered(const QString& log, const QString& home) {
    QStringList lines = log.split(QLatin1Char('\n'));
    for (QString& line : lines) line = filteredLine(line, home);
    return lines.join(QLatin1Char('\n'));
}

QString Diagnostics::policyReport() {
    QString report = QStringLiteral("Managed: ") + (Policy::managed() ? QStringLiteral("yes\n") : QStringLiteral("no\n"));
    const QStringList hidden{PolicyKey::kDownloadFolder, PolicyKey::kProxy, PolicyKey::kBackupS3Endpoint,
                             PolicyKey::kBackupS3Region, PolicyKey::kBackupS3Bucket, PolicyKey::kBackupS3Prefix};
    for (const QString& key : Policy::keys()) {
        if (!Policy::locked(key)) continue;
        report += key + QStringLiteral(": ")
                  + (hidden.contains(key) ? QStringLiteral("set") : Policy::value(key).toString()) + QLatin1Char('\n');
    }
    return report;
}

QByteArray Diagnostics::zip(const QList<Entry>& entries) {
    QByteArray out;
    QByteArray directory;
    QDataStream local(&out, QIODevice::WriteOnly);
    QDataStream central(&directory, QIODevice::WriteOnly);
    local.setByteOrder(QDataStream::LittleEndian);
    central.setByteOrder(QDataStream::LittleEndian);
    const QDateTime now = QDateTime::currentDateTime();
    const auto date = static_cast<quint16>(((now.date().year() - 1980) << 9) | (now.date().month() << 5)
                                           | now.date().day());
    const auto time = static_cast<quint16>((now.time().hour() << 11) | (now.time().minute() << 5)
                                           | (now.time().second() / 2));
    constexpr quint16 kVersion = 20;
    constexpr quint16 kUtf8Names = 0x0800;
    constexpr quint16 kStored = 0;
    for (const Entry& entry : entries) {
        const QByteArray name = entry.name.toUtf8();
        const auto size = static_cast<quint32>(entry.data.size());
        const auto crc = static_cast<quint32>(
            crc32(0, reinterpret_cast<const Bytef*>(entry.data.constData()), static_cast<uInt>(entry.data.size())));
        const auto offset = static_cast<quint32>(local.device()->pos());
        local << quint32(0x04034b50) << kVersion << kUtf8Names << kStored << time << date << crc << size << size
              << static_cast<quint16>(name.size()) << quint16(0);
        local.writeRawData(name.constData(), static_cast<int>(name.size()));
        local.writeRawData(entry.data.constData(), static_cast<int>(entry.data.size()));
        central << quint32(0x02014b50) << kVersion << kVersion << kUtf8Names << kStored << time << date << crc << size
                << size << static_cast<quint16>(name.size()) << quint16(0) << quint16(0) << quint16(0) << quint16(0)
                << quint32(0) << offset;
        central.writeRawData(name.constData(), static_cast<int>(name.size()));
    }
    const auto start = static_cast<quint32>(local.device()->pos());
    local.writeRawData(directory.constData(), static_cast<int>(directory.size()));
    const auto count = static_cast<quint16>(entries.size());
    local << quint32(0x06054b50) << quint16(0) << quint16(0) << count << count
          << static_cast<quint32>(directory.size()) << start << quint16(0);
    return out;
}

QString Diagnostics::logDirectory() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("logs"));
}

QStringList Diagnostics::prepare() {
    m_entries = {{QStringLiteral("info.txt"), systemReport().toUtf8()},
                 {QStringLiteral("policy.txt"), policyReport().toUtf8()}};
    const QString home = QDir::homePath();
    const QDir logs(logDirectory());
    const std::pair<const char*, const char*> files[] = {{ZALOS_APP_SLUG ".log", "log.txt"},
                                                         {ZALOS_APP_SLUG ".log.1", "log-old.txt"}};
    for (const auto& [source, name] : files) {
        const QString text = readTail(logs.filePath(QLatin1String(source)));
        if (!text.isEmpty()) m_entries.append({QLatin1String(name), filtered(text, home).toUtf8()});
    }
    QStringList names;
    for (const Entry& entry : std::as_const(m_entries)) names << entry.name;
    return names;
}

QString Diagnostics::preview(int index) const {
    if (index < 0 || index >= m_entries.size()) return {};
    const QStringList lines = QString::fromUtf8(m_entries.at(index).data).split(QLatin1Char('\n'));
    return lines.mid(qMax<qsizetype>(0, lines.size() - kPreviewLines)).join(QLatin1Char('\n'));
}

QUrl Diagnostics::suggestedFile() const {
    const QDir downloads(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    return QUrl::fromLocalFile(downloads.filePath(
        QStringLiteral("nola-diagnostics-%1.zip").arg(QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd")))));
}

bool Diagnostics::save(const QUrl& target) const {
    QSaveFile file(target.toLocalFile());
    if (m_entries.isEmpty() || !file.open(QIODevice::WriteOnly)) return false;
    const QByteArray data = zip(m_entries);
    return file.write(data) == data.size() && file.commit();
}

}
