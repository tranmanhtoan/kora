#include "system_tray.h"
#include "shell_icon.h"
#include "app_identity.h"

#include <QGuiApplication>
#include <QPainter>

#include <windowsx.h>

namespace Zalos::Core::Platform {

namespace Detail {

namespace {

constexpr wchar_t kWindowClass[] = L"" ZALOS_APP_ASCII_NAME "Tray";

UINT taskbarCreatedMessage() {
    static const UINT message = RegisterWindowMessageW(L"TaskbarCreated");
    return message;
}

void replaceIcon(HICON& icon, const QImage& image) {
    if (icon) DestroyIcon(icon);
    icon = image.isNull() ? nullptr : image.toHICON();
}

}

ShellIcon::ShellIcon(SystemTrayController* owner) : m_owner(owner) {
    static const ATOM registered = [] {
        WNDCLASSEXW type{};
        type.cbSize = sizeof(type);
        type.lpfnWndProc = &ShellIcon::windowProc;
        type.hInstance = GetModuleHandleW(nullptr);
        type.lpszClassName = kWindowClass;
        return RegisterClassExW(&type);
    }();
    Q_UNUSED(registered);
    m_window = CreateWindowExW(0, kWindowClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    SetWindowLongPtrW(m_window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
}

ShellIcon::~ShellIcon() {
    close();
    if (m_window) DestroyWindow(m_window);
    replaceIcon(m_icon, {});
    replaceIcon(m_balloonIcon, {});
}

NOTIFYICONDATAW ShellIcon::data(UINT flags) const {
    NOTIFYICONDATAW out{};
    out.cbSize = sizeof(out);
    out.hWnd = m_window;
    out.uID = 1;
    out.uFlags = flags;
    out.uCallbackMessage = kCallbackMessage;
    out.hIcon = m_icon;
    copyText(out.szTip, m_toolTip);
    return out;
}

bool ShellIcon::add() {
    if (m_closed || QGuiApplication::platformName() != QLatin1String("windows")) return false;
    if (m_added) return true;
    NOTIFYICONDATAW icon = data(NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP);
    m_added = Shell_NotifyIconW(NIM_ADD, &icon);
    if (!m_added) return false;
    icon.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &icon);
    return true;
}

void ShellIcon::close() {
    m_closed = true;
    if (!m_added) return;
    NOTIFYICONDATAW icon = data(0);
    Shell_NotifyIconW(NIM_DELETE, &icon);
    m_added = false;
}

void ShellIcon::update(const QImage& image, const QString& toolTip) {
    const bool newImage = image.cacheKey() != m_image.cacheKey();
    if (!newImage && toolTip == m_toolTip) return;
    m_toolTip = toolTip;
    if (newImage) {
        m_image = image;
        replaceIcon(m_icon, image);
    }
    if (!m_added) return;
    NOTIFYICONDATAW icon = data(NIF_ICON | NIF_TIP | NIF_SHOWTIP);
    Shell_NotifyIconW(NIM_MODIFY, &icon);
}

void ShellIcon::showBalloon(const QString& title, const QString& body, const QImage& picture) {
    if (!m_balloonTitle.isEmpty()) hideBalloon();
    m_balloonTitle = title;
    m_balloonBody = body;
    m_balloonPicture = picture;
    const int side = GetSystemMetrics(SM_CXICON);
    replaceIcon(m_balloonIcon,
                picture.isNull() ? picture : picture.scaled(side, side, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    if (!m_added) return;
    NOTIFYICONDATAW icon = data(NIF_INFO | NIF_SHOWTIP);
    copyText(icon.szInfoTitle, title);
    copyText(icon.szInfo, body.isEmpty() ? QStringLiteral(" ") : body);
    icon.dwInfoFlags = NIIF_USER | NIIF_NOSOUND | NIIF_RESPECT_QUIET_TIME;
    if (m_balloonIcon) icon.dwInfoFlags |= NIIF_LARGE_ICON;
    icon.hBalloonIcon = m_balloonIcon;
    Shell_NotifyIconW(NIM_MODIFY, &icon);
}

void ShellIcon::hideBalloon() {
    m_balloonTitle.clear();
    m_balloonBody.clear();
    m_balloonPicture = {};
    if (!m_added) return;
    NOTIFYICONDATAW icon = data(NIF_INFO | NIF_SHOWTIP);
    Shell_NotifyIconW(NIM_MODIFY, &icon);
}

HMENU ShellIcon::buildMenu() const {
    HMENU menu = CreatePopupMenu();
    bool separatorPending = false;
    const QVariantList items = m_owner->menuSnapshot();
    for (const QVariant& value : items) {
        const QVariantMap item = value.toMap();
        if (!item.value(QStringLiteral("visible"), true).toBool()) continue;
        if (item.value(QStringLiteral("type")).toString() == QLatin1String("separator")) {
            separatorPending = GetMenuItemCount(menu) > 0;
            continue;
        }
        if (separatorPending) AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        separatorPending = false;
        UINT flags = MF_STRING;
        if (!item.value(QStringLiteral("enabled"), true).toBool()) flags |= MF_GRAYED;
        if (item.value(QStringLiteral("toggle-state")).toInt() == 1) flags |= MF_CHECKED;
        QString label = item.value(QStringLiteral("label")).toString();
        label.replace(QLatin1Char('&'), QLatin1String("&&"));
        AppendMenuW(menu, flags, UINT_PTR(item.value(QStringLiteral("id")).toInt()),
                    reinterpret_cast<const wchar_t*>(label.utf16()));
    }
    return menu;
}

void ShellIcon::showMenu(POINT at) {
    HMENU menu = buildMenu();
    SetForegroundWindow(m_window);
    const int id = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, at.x, at.y, m_window, nullptr);
    PostMessageW(m_window, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (id > 0) m_owner->triggerMenuItem(id);
}

void ShellIcon::handleEvent(UINT event, POINT at) {
    switch (event) {
    case NIN_SELECT:
    case NIN_KEYSELECT: {
        const ULONGLONG now = GetTickCount64();
        const bool repeated = m_lastSelect != 0 && now - m_lastSelect < GetDoubleClickTime();
        m_lastSelect = now;
        if (!repeated) m_owner->activateFromHost();
        break;
    }
    case WM_CONTEXTMENU:
        showMenu(at);
        break;
    case NIN_BALLOONUSERCLICK:
        emit m_owner->messageClicked();
        break;
    default:
        break;
    }
}

LRESULT CALLBACK ShellIcon::windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* self = reinterpret_cast<ShellIcon*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (self && message == kCallbackMessage) {
        self->handleEvent(LOWORD(lParam), POINT{GET_X_LPARAM(wParam), GET_Y_LPARAM(wParam)});
        return 0;
    }
    if (self && message == taskbarCreatedMessage()) {
        self->m_added = false;
        self->m_owner->seedAvailabilitySync();
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

}

bool SystemTrayController::isSystemTrayAvailable() {
    return QGuiApplication::platformName() == QLatin1String("windows") && FindWindowW(L"Shell_TrayWnd", nullptr);
}

void SystemTrayController::setupShell() {
    m_shell = std::make_unique<Detail::ShellIcon>(this);
    syncShellIcon();
    seedAvailabilitySync();
}

void SystemTrayController::seedAvailabilitySync() {
    setAvailable(m_shell->add());
}

void SystemTrayController::registerWithWatcher() {}

void SystemTrayController::syncShellIcon() {
    if (!m_shell) return;
    if (m_overlayImage.isNull()) {
        m_shell->update(m_badgeImage, m_toolTip);
        return;
    }
    QImage composed = m_badgeImage.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&composed);
    painter.drawImage(0, 0, m_overlayImage);
    painter.end();
    m_shell->update(composed, m_toolTip);
}

void SystemTrayController::showMessage(const QString& title, const QString& message) {
    if (m_shell) m_shell->showBalloon(title, message, {});
}

void SystemTrayController::shutdown() {
    if (m_shell) m_shell->close();
    setAvailable(false);
}

}
