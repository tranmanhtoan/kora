#include "file_picker.h"

#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QThread>
#include <QWindow>

#include <memory>
#include <vector>

#include <windows.h>
#include <shobjidl.h>

namespace Zalos::Core::Platform {

namespace {

const wchar_t* wide(const QString& text) { return reinterpret_cast<const wchar_t*>(text.utf16()); }

void setFolder(IFileDialog* dialog, const QString& folder) {
    IShellItem* item = nullptr;
    const QString native = QDir::toNativeSeparators(folder);
    if (FAILED(SHCreateItemFromParsingName(wide(native), nullptr, IID_PPV_ARGS(&item)))) return;
    dialog->SetFolder(item);
    item->Release();
}

QUrl urlOf(IShellItem* item) {
    wchar_t* path = nullptr;
    QUrl url;
    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        url = QUrl::fromLocalFile(QDir::fromNativeSeparators(QString::fromWCharArray(path)));
        CoTaskMemFree(path);
    }
    item->Release();
    return url;
}

QList<QUrl> selectionOf(IFileDialog* dialog, FilePicker::FileMode mode) {
    QList<QUrl> urls;
    IShellItem* item = nullptr;
    if (mode != FilePicker::OpenFiles) {
        if (SUCCEEDED(dialog->GetResult(&item))) urls << urlOf(item);
        return urls;
    }
    IShellItemArray* items = nullptr;
    if (FAILED(static_cast<IFileOpenDialog*>(dialog)->GetResults(&items))) return urls;
    DWORD count = 0;
    items->GetCount(&count);
    for (DWORD i = 0; i < count; ++i) {
        if (SUCCEEDED(items->GetItemAt(i, &item))) urls << urlOf(item);
    }
    items->Release();
    return urls;
}

}

void FilePicker::configureDialog(IFileDialog* dialog, FileMode mode, const QString& title, const QList<Filter>& filters,
                                 const QString& currentPath) {
    FILEOPENDIALOGOPTIONS options = 0;
    dialog->GetOptions(&options);
    options |= FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR;
    if (mode == OpenFiles) options |= FOS_ALLOWMULTISELECT;
    if (mode == SelectFolder) options |= FOS_PICKFOLDERS;
    dialog->SetOptions(options);
    if (!title.isEmpty()) dialog->SetTitle(wide(title));

    if (mode != SelectFolder && !filters.isEmpty()) {
        QStringList patterns;
        for (const Filter& f : filters) patterns << f.patterns.join(QLatin1Char(';'));
        std::vector<COMDLG_FILTERSPEC> specs;
        for (qsizetype i = 0; i < filters.size(); ++i) specs.push_back({wide(filters.at(i).name), wide(patterns.at(i))});
        dialog->SetFileTypes(UINT(specs.size()), specs.data());
    }

    if (currentPath.isEmpty()) return;
    const QFileInfo info(currentPath);
    if (mode == SelectFolder && info.isDir()) {
        setFolder(dialog, info.absoluteFilePath());
        return;
    }
    if (info.isAbsolute() && QFileInfo(info.absolutePath()).isDir()) setFolder(dialog, info.absolutePath());
    if (mode != SaveFile) return;
    dialog->SetFileName(wide(info.fileName()));
    if (!info.suffix().isEmpty()) dialog->SetDefaultExtension(wide(info.suffix()));
}

void FilePicker::openNativeDialog() {
    if (QGuiApplication::platformName() != QLatin1String("windows")) {
        setBusy(false);
        if (const auto& handler = unavailableHandler()) handler();
        emit rejected();
        return;
    }
    QWindow* window = QGuiApplication::focusWindow();
    const HWND owner = window ? reinterpret_cast<HWND>(window->winId()) : nullptr;
    const QString path = m_currentFile.isLocalFile() ? m_currentFile.toLocalFile() : m_currentFile.toString();
    const auto urls = std::make_shared<QList<QUrl>>();
    QThread* thread = QThread::create(
        [urls, owner, path, mode = m_fileMode, title = m_title, filters = parseNameFilters(m_nameFilters)]() {
            if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE))) return;
            IFileDialog* dialog = nullptr;
            const CLSID type = mode == SaveFile ? CLSID_FileSaveDialog : CLSID_FileOpenDialog;
            if (SUCCEEDED(CoCreateInstance(type, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
                configureDialog(dialog, mode, title, filters, path);
                if (SUCCEEDED(dialog->Show(owner))) *urls = selectionOf(dialog, mode);
                dialog->Release();
            }
            CoUninitialize();
        });
    connect(thread, &QThread::finished, this, [this, urls]() { finish(*urls); });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

}
