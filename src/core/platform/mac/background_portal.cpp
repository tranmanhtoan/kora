#include "background_portal.h"
#include "app_identity.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTextStream>

namespace Zalos::Core::Platform {

namespace {

QString launchAgentPath() {
    const QString home = QDir::homePath();
    return home + QStringLiteral("/Library/LaunchAgents/") + QStringLiteral(ZALOS_APP_ID) + QStringLiteral(".plist");
}

QString resolveLaunchExecutable() {
    const QString exe = QCoreApplication::applicationFilePath();
    // If running inside a .app bundle, launch the binary inside Contents/MacOS/
    return QFileInfo(exe).canonicalFilePath().isEmpty() ? exe : QFileInfo(exe).canonicalFilePath();
}

} // namespace

BackgroundPortal::BackgroundPortal(QObject* parent) : QObject(parent) {}

bool BackgroundPortal::inFlatpak() { return false; }

void BackgroundPortal::requestAutostart(bool enable, const QString&) {
    const QString plistPath = launchAgentPath();
    if (!enable) {
        if (QFile::exists(plistPath) && !QFile::remove(plistPath)) {
            emit finished(false, false);
            return;
        }
        emit finished(true, false);
        return;
    }

    const QString dirPath = QFileInfo(plistPath).absolutePath();
    if (!QDir().mkpath(dirPath)) {
        emit finished(false, false);
        return;
    }

    QFile file(plistPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        emit finished(false, false);
        return;
    }

    const QString exe = resolveLaunchExecutable().toHtmlEscaped();
    const QString label = QStringLiteral(ZALOS_APP_ID);

    QTextStream out(&file);
    out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        << "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
        << "<plist version=\"1.0\">\n"
        << "<dict>\n"
        << "  <key>Label</key>\n"
        << "  <string>" << label << "</string>\n"
        << "  <key>ProgramArguments</key>\n"
        << "  <array>\n"
        << "    <string>" << exe << "</string>\n"
        << "  </array>\n"
        << "  <key>RunAtLoad</key>\n"
        << "  <true/>\n"
        << "  <key>ProcessType</key>\n"
        << "  <string>Interactive</string>\n"
        << "</dict>\n"
        << "</plist>\n";
    file.close();
    emit finished(true, true);
}

void BackgroundPortal::onResponse(uint, const QVariantMap&) {}

} // namespace Zalos::Core::Platform
