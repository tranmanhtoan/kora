#include "background_portal.h"
#include "app_identity.h"

#include <windows.h>

namespace Zalos::Core::Platform {

namespace {

constexpr wchar_t kValue[] = L"" ZALOS_APP_ASCII_NAME;

const wchar_t* wide(const QString& text) { return reinterpret_cast<const wchar_t*>(text.utf16()); }

QString runKey(const QString& root) { return root + QStringLiteral("\\Run"); }

QString approvedKey(const QString& root) { return root + QStringLiteral("\\Explorer\\StartupApproved\\Run"); }

bool removeValue(const QString& key) {
    const LSTATUS status = RegDeleteKeyValueW(HKEY_CURRENT_USER, wide(key), kValue);
    return status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND;
}

}

BackgroundPortal::BackgroundPortal(QObject* parent) : QObject(parent) {}

bool BackgroundPortal::inFlatpak() { return false; }
void BackgroundPortal::requestAutostart(bool, const QString&) { emit finished(false, false); }
void BackgroundPortal::onResponse(uint, const QVariantMap&) {}

bool BackgroundPortal::autostartEnabled(const QString& root) {
    if (RegGetValueW(HKEY_CURRENT_USER, wide(runKey(root)), kValue, RRF_RT_REG_SZ, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
        return false;
    BYTE state[64]{};
    DWORD size = sizeof(state);
    const LSTATUS status = RegGetValueW(HKEY_CURRENT_USER, wide(approvedKey(root)), kValue, RRF_RT_REG_BINARY, nullptr,
                                        state, &size);
    return status != ERROR_SUCCESS || size == 0 || (state[0] & 1) == 0;
}

bool BackgroundPortal::setAutostart(bool enable, const QString& command, const QString& root) {
    const bool approvalCleared = removeValue(approvedKey(root));
    if (!enable) return removeValue(runKey(root)) && approvalCleared;
    const DWORD size = DWORD((command.size() + 1) * sizeof(wchar_t));
    return approvalCleared
           && RegSetKeyValueW(HKEY_CURRENT_USER, wide(runKey(root)), kValue, REG_SZ, command.utf16(), size) == ERROR_SUCCESS;
}

}
