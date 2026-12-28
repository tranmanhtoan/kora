#include "file_picker.h"

#include <QDir>
#include <QFileInfo>
#include <QPointer>

#import <AppKit/AppKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

namespace Zalos::Core::Platform {

namespace {

NSString* toNSString(const QString& s) {
    return [NSString stringWithUTF8String:s.toUtf8().constData()];
}

NSArray<UTType*>* contentTypesFor(const QList<FilePicker::Filter>& filters) {
    NSMutableArray<UTType*>* types = [NSMutableArray array];
    for (const auto& f : filters) {
        for (const QString& pat : f.patterns) {
            if (pat == QLatin1String("*") || pat == QLatin1String("*.*")) return nil;
            if (pat.startsWith(QLatin1String("*."))) {
                const QString ext = pat.mid(2);
                if (!ext.isEmpty() && !ext.contains(QLatin1Char('*'))) {
                    UTType* t = [UTType typeWithFilenameExtension:toNSString(ext)];
                    if (t) [types addObject:t];
                }
            }
        }
    }
    return types.count > 0 ? types : nil;
}

}

void FilePicker::openNativeDialog() {
    const QString path = m_currentFile.isLocalFile() ? m_currentFile.toLocalFile() : m_currentFile.toString();
    const QList<Filter> filters = parseNameFilters(m_nameFilters);
    const FileMode mode = m_fileMode;
    const QString title = m_title;
    QPointer<FilePicker> guard(this);

    dispatch_async(dispatch_get_main_queue(), ^{
        @autoreleasepool {
            QList<QUrl> urls;
            if (mode == SaveFile) {
                NSSavePanel* panel = [NSSavePanel savePanel];
                if (!title.isEmpty()) panel.title = toNSString(title);
                if (!path.isEmpty()) {
                    const QFileInfo info(path);
                    if (info.isAbsolute() && QFileInfo(info.absolutePath()).isDir()) {
                        panel.directoryURL = [NSURL fileURLWithPath:toNSString(info.absolutePath())];
                    }
                    if (!info.fileName().isEmpty()) {
                        panel.nameFieldStringValue = toNSString(info.fileName());
                    }
                }
                NSArray<UTType*>* types = contentTypesFor(filters);
                if (types) panel.allowedContentTypes = types;
                if ([panel runModal] == NSModalResponseOK && panel.URL) {
                    urls << QUrl::fromLocalFile(QString::fromUtf8(panel.URL.path.UTF8String));
                }
            } else {
                NSOpenPanel* panel = [NSOpenPanel openPanel];
                if (!title.isEmpty()) panel.title = toNSString(title);
                panel.canChooseFiles = (mode != SelectFolder);
                panel.canChooseDirectories = (mode == SelectFolder);
                panel.allowsMultipleSelection = (mode == OpenFiles);
                if (!path.isEmpty()) {
                    const QFileInfo info(path);
                    const QString dir = info.isDir() ? info.absoluteFilePath() : info.absolutePath();
                    if (!dir.isEmpty() && QFileInfo(dir).isDir()) {
                        panel.directoryURL = [NSURL fileURLWithPath:toNSString(dir)];
                    }
                }
                if (mode != SelectFolder) {
                    NSArray<UTType*>* types = contentTypesFor(filters);
                    if (types) panel.allowedContentTypes = types;
                }
                if ([panel runModal] == NSModalResponseOK) {
                    for (NSURL* u in panel.URLs) {
                        if (u.path) urls << QUrl::fromLocalFile(QString::fromUtf8(u.path.UTF8String));
                    }
                }
            }
            if (guard) guard->finish(urls);
        }
    });
}

}
