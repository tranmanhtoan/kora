#pragma once

#include <QImage>
#include <QString>

#include <windows.h>
#include <shellapi.h>

namespace Zalos::Core::Platform {

class SystemTrayController;

namespace Detail {

class ShellIcon {
public:
    static constexpr UINT kCallbackMessage = WM_APP + 1;

    explicit ShellIcon(SystemTrayController* owner);
    ~ShellIcon();
    ShellIcon(const ShellIcon&) = delete;
    ShellIcon& operator=(const ShellIcon&) = delete;

    bool add();
    void close();
    void update(const QImage& image, const QString& toolTip);
    void showBalloon(const QString& title, const QString& body, const QImage& picture);
    void hideBalloon();
    HMENU buildMenu() const;

    HWND window() const { return m_window; }
    QString balloonTitle() const { return m_balloonTitle; }
    QString balloonBody() const { return m_balloonBody; }
    QImage balloonPicture() const { return m_balloonPicture; }

    template <size_t N>
    static void copyText(wchar_t (&target)[N], const QString& text) {
        qsizetype length = qMin(text.size(), qsizetype(N - 1));
        if (length < text.size() && length > 0 && text.at(length - 1).isHighSurrogate()) --length;
        text.left(length).toWCharArray(target);
        target[length] = L'\0';
    }

private:
    static LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    void handleEvent(UINT event, POINT at);
    void showMenu(POINT at);
    NOTIFYICONDATAW data(UINT flags) const;

    SystemTrayController* m_owner;
    HWND m_window{nullptr};
    HICON m_icon{nullptr};
    HICON m_balloonIcon{nullptr};
    QImage m_image;
    QImage m_balloonPicture;
    QString m_toolTip;
    QString m_balloonTitle;
    QString m_balloonBody;
    ULONGLONG m_lastSelect{0};
    bool m_added{false};
    bool m_closed{false};
};

}

}
