#include "core/network/zalo_client.h"
#include "core/network/zalo_api_client.h"
#include "core/network/zalo_session.h"
#include "core/platform/background_portal.h"
#include "core/platform/desktop_notifications.h"
#include "core/platform/file_picker.h"
#include "core/platform/print_portal.h"
#include "core/platform/system_tray.h"
#include "core/platform/theme_manager_p.h"
#include "core/platform/window_frame.h"
#include "core/platform/window_geometry_manager.h"
#include "core/platform/win/region_selector.h"
#include "core/platform/win/shell_icon.h"
#include "test_support_loopback.h"

#include <QColor>
#include <QDesktopServices>
#include <QDir>
#include <QJsonArray>
#include <QJsonObject>
#include <QMouseEvent>
#include <QPainter>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRandomGenerator>
#include <QRasterWindow>
#include <QScreen>
#include <QSignalSpy>
#include <QTest>

#include <windows.h>
#include <windowsx.h>
#include <shobjidl.h>

using namespace Zalos::Core::Platform;
using Zalos::Core::Network::ZaloClient;

namespace {

struct MenuEntry {
    QString label;
    bool separator;
    bool checked;
    bool grayed;
};

QList<MenuEntry> read(HMENU menu) {
    QList<MenuEntry> out;
    for (int i = 0; i < GetMenuItemCount(menu); ++i) {
        wchar_t text[256]{};
        MENUITEMINFOW info{};
        info.cbSize = sizeof(info);
        info.fMask = MIIM_STRING | MIIM_STATE | MIIM_FTYPE;
        info.dwTypeData = text;
        info.cch = 255;
        GetMenuItemInfoW(menu, UINT(i), TRUE, &info);
        out << MenuEntry{QString::fromWCharArray(text), (info.fType & MFT_SEPARATOR) != 0, (info.fState & MFS_CHECKED) != 0,
                         (info.fState & MFS_GRAYED) != 0};
    }
    DestroyMenu(menu);
    return out;
}

QStringList labels(const QList<MenuEntry>& entries) {
    QStringList out;
    for (const MenuEntry& entry : entries) out << (entry.separator ? QStringLiteral("-") : entry.label);
    return out;
}

void send(const SystemTrayController& tray, UINT event) {
    SendMessageW(tray.shell()->window(), Detail::ShellIcon::kCallbackMessage, 0, MAKELPARAM(event, 1));
}

void save(const QImage& image, const QString& name) {
    const QString dir = qEnvironmentVariable("NOLA_SHOTS");
    if (dir.isEmpty()) return;
    QDir().mkpath(dir);
    QVERIFY(image.save(dir + QLatin1Char('/') + name));
}

void drag(QWindow* window, const QPointF& from, const QPointF& to) {
    const auto post = [window](QEvent::Type type, const QPointF& at, Qt::MouseButton button, Qt::MouseButtons held) {
        QMouseEvent event(type, at, window->mapToGlobal(at), button, held, Qt::NoModifier);
        QCoreApplication::sendEvent(window, &event);
    };
    post(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
    post(QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton);
    post(QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
}

}

class OpenedUrls : public QObject {
    Q_OBJECT

public:
    QList<QUrl> urls;

public slots:
    void open(const QUrl& url) { urls << url; }
};

class TestWindowsDesktop : public QObject {
    Q_OBJECT

private slots:
    void trayMenuFollowsState() {
        SystemTrayController tray;
        tray.setLanguage(QStringLiteral("vi"));
        QCOMPARE(labels(read(tray.shell()->buildMenu())),
                 (QStringList{"Ẩn Nola", "Cài đặt", "Thông báo", "Bật yên lặng 1 giờ", "Chống nhìn lén", "Ẩn người lạ", "-",
                              "Thoát hoàn toàn"}));

        tray.setUnreadCount(3);
        tray.setAntiPeeking(true);
        tray.setWindowVisible(false);
        QList<MenuEntry> menu = read(tray.shell()->buildMenu());
        QCOMPARE(menu.at(0).label, QStringLiteral("Mở Nola"));
        QCOMPARE(menu.at(1).label, QStringLiteral("Đánh dấu đã đọc"));
        QVERIFY(menu.at(5).checked);
        QVERIFY(!menu.at(6).checked);

        tray.setLocked(true);
        QVERIFY(!labels(read(tray.shell()->buildMenu())).contains(QStringLiteral("Đánh dấu đã đọc")));

        tray.setCallState(QStringLiteral("incoming"), QStringLiteral("A & B"), false, false, false, false, false);
        menu = read(tray.shell()->buildMenu());
        QCOMPARE(menu.at(0).label, QStringLiteral("Cuộc gọi đến: A && B (Mở cửa sổ)"));
        QVERIFY(labels(menu).indexOf(QStringLiteral("-")) > 0);
    }

    void trayClicksReachTheController() {
        SystemTrayController tray;
        QVERIFY(!tray.cachedAvailable());
        QSignalSpy toggled(&tray, &SystemTrayController::toggleWindowRequested);
        QSignalSpy clicked(&tray, &SystemTrayController::messageClicked);
        send(tray, NIN_SELECT);
        send(tray, NIN_SELECT);
        QCOMPARE(toggled.count(), 1);
        send(tray, NIN_BALLOONUSERCLICK);
        QCOMPARE(clicked.count(), 1);
        SendMessageW(tray.shell()->window(), RegisterWindowMessageW(L"TaskbarCreated"), 0, 0);
        QVERIFY(!tray.cachedAvailable());
    }

    void trayIconShowsUnreadAndState() {
        SystemTrayController tray;
        tray.setLanguage(QStringLiteral("en"));
        const QImage idle = tray.badgeImage();
        save(idle, QStringLiteral("tray-idle.png"));
        tray.setUnreadCount(7);
        QVERIFY(tray.badgeImage() != idle);
        QVERIFY(tray.toolTip().contains(QStringLiteral("7 unread")));
        save(tray.badgeImage(), QStringLiteral("tray-unread.png"));
        tray.setUnreadCount(120, true);
        save(tray.badgeImage(), QStringLiteral("tray-unread-many.png"));
        tray.setUnreadCount(0);
        QVERIFY(tray.toolTip().contains(QStringLiteral("Windows")));
        tray.setIconAppearance(true, true);
        save(tray.badgeImage(), QStringLiteral("tray-monochrome-dark-taskbar.png"));

        wchar_t shortText[4];
        Detail::ShellIcon::copyText(shortText, QStringLiteral("ab😀"));
        QCOMPARE(QString::fromWCharArray(shortText), QStringLiteral("ab"));
    }

    void notificationClickOpensTheConversation() {
        SystemTrayController tray;
        DesktopNotifications notifications;
        QSignalSpy actions(&notifications, &DesktopNotifications::actionInvoked);
        DesktopNotifications::Request request;
        request.title = QStringLiteral("Fixture A");
        request.body = QStringLiteral("xin chào");
        notifications.show(QStringLiteral("thread:u-a"), request);
        request.title = QStringLiteral("Fixture B");
        notifications.show(QStringLiteral("thread:u-b"), request);
        QCOMPARE(tray.shell()->balloonTitle(), QStringLiteral("Fixture B"));

        send(tray, NIN_BALLOONUSERCLICK);
        QCOMPARE(actions.count(), 1);
        QCOMPARE(actions.first().at(0).toString(), QStringLiteral("thread:u-b"));
        QCOMPARE(actions.first().at(1).toString(), QStringLiteral("default"));
        QVERIFY(tray.shell()->balloonTitle().isEmpty());
        send(tray, NIN_BALLOONUSERCLICK);
        QCOMPARE(actions.count(), 1);

        notifications.show(QStringLiteral("thread:u-b"), request);
        notifications.close(QStringLiteral("thread:u-a"));
        QCOMPARE(tray.shell()->balloonTitle(), QStringLiteral("Fixture B"));
        notifications.close(QStringLiteral("thread:u-b"));
        QVERIFY(tray.shell()->balloonTitle().isEmpty());
    }

    void busyConversationDoesNotKeepNotifying() {
        SystemTrayController tray;
        DesktopNotifications notifications;
        notifications.setRepeatGapForTesting(std::chrono::milliseconds(300));
        DesktopNotifications::Request request;
        request.mergeRepeats = true;
        const auto message = [&](const QString& key, const QString& body) {
            request.title = key;
            request.body = body;
            notifications.show(key, request);
        };
        message(QStringLiteral("thread:g-busy"), QStringLiteral("1"));
        message(QStringLiteral("thread:g-busy"), QStringLiteral("2"));
        message(QStringLiteral("thread:g-busy"), QStringLiteral("3"));
        QCOMPARE(tray.shell()->balloonBody(), QStringLiteral("1"));
        message(QStringLiteral("thread:u-other"), QStringLiteral("other"));
        QCOMPARE(tray.shell()->balloonBody(), QStringLiteral("other"));
        QTRY_COMPARE_WITH_TIMEOUT(tray.shell()->balloonBody(), QStringLiteral("3"), 2000);

        message(QStringLiteral("thread:g-busy"), QStringLiteral("4"));
        send(tray, NIN_BALLOONUSERCLICK);
        QVERIFY(tray.shell()->balloonBody().isEmpty());
        QTest::qWait(900);
        QVERIFY(tray.shell()->balloonBody().isEmpty());
        message(QStringLiteral("thread:g-busy"), QStringLiteral("5"));
        QCOMPARE(tray.shell()->balloonBody(), QStringLiteral("5"));
    }

    void ringingCallStaysOverMessages() {
        SystemTrayController tray;
        DesktopNotifications notifications;
        DesktopNotifications::Request call;
        call.title = QStringLiteral("Fixture call");
        call.urgency = 2;
        notifications.show(QStringLiteral("call"), call);
        DesktopNotifications::Request message;
        message.title = QStringLiteral("Fixture A");
        notifications.show(QStringLiteral("thread:u-a"), message);
        QCOMPARE(tray.shell()->balloonTitle(), QStringLiteral("Fixture call"));
        notifications.close(QStringLiteral("call"));
        notifications.show(QStringLiteral("thread:u-a"), message);
        QCOMPARE(tray.shell()->balloonTitle(), QStringLiteral("Fixture A"));
    }

    void hiddenContentStaysOutOfTheNotification_data() {
        QTest::addColumn<bool>("hidden");
        QTest::newRow("shown") << false;
        QTest::newRow("anti-peeking") << true;
    }

    void hiddenContentStaysOutOfTheNotification() {
        QFETCH(bool, hidden);
        SystemTrayController tray;
        ZaloClient client;
        client.setNotifySound(false);
        client.setAntiPeeking(hidden);
        const QString ts = QString::number(QDateTime::currentMSecsSinceEpoch());
        emit client.apiClient()->session()->messagesReceived(
            QJsonArray{QJsonObject{{"msgId", "9201"}, {"uidFrom", "u-secret"}, {"idTo", "0"}, {"dName", "Fixture Sender"},
                                   {"msgType", "webchat"}, {"content", "nội dung riêng"}, {"ts", ts}}},
            false, false);
        QTRY_VERIFY(!tray.shell()->balloonTitle().isEmpty());
        const QString shown = tray.shell()->balloonTitle() + QLatin1Char('\n') + tray.shell()->balloonBody();
        QCOMPARE(shown.contains(QStringLiteral("nội dung riêng")), !hidden);
        QCOMPARE(shown.contains(QStringLiteral("Fixture Sender")), !hidden);
        QVERIFY(tray.shell()->balloonPicture().isNull());
    }

    void fileDialogIsConfiguredFromTheRequest() {
        QVERIFY(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
        const auto filters = FilePicker::parseNameFilters({QStringLiteral("Hình ảnh (*.jpg *.png)"), QStringLiteral("Tất cả (*)")});
        const auto options = [&filters](const CLSID& type, FilePicker::FileMode mode, const QString& path, QString* name) {
            IFileDialog* dialog = nullptr;
            FILEOPENDIALOGOPTIONS out = 0;
            if (FAILED(CoCreateInstance(type, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return out;
            FilePicker::configureDialog(dialog, mode, QStringLiteral("Fixture"), filters, path);
            dialog->GetOptions(&out);
            wchar_t* file = nullptr;
            if (name && SUCCEEDED(dialog->GetFileName(&file))) {
                *name = QString::fromWCharArray(file);
                CoTaskMemFree(file);
            }
            dialog->Release();
            return out;
        };
        const auto many = options(CLSID_FileOpenDialog, FilePicker::OpenFiles, QString(), nullptr);
        QVERIFY(many & FOS_ALLOWMULTISELECT);
        QVERIFY(!(many & FOS_PICKFOLDERS));
        const auto folder = options(CLSID_FileOpenDialog, FilePicker::SelectFolder, QDir::tempPath(), nullptr);
        QVERIFY(folder & FOS_PICKFOLDERS);
        QString name;
        const auto saving = options(CLSID_FileSaveDialog, FilePicker::SaveFile, QDir::temp().filePath("anh.jpg"), &name);
        QVERIFY(saving & FOS_OVERWRITEPROMPT);
        QCOMPARE(name, QStringLiteral("anh.jpg"));
        CoUninitialize();

        FilePicker picker;
        QSignalSpy rejected(&picker, &FilePicker::rejected);
        picker.open();
        QCOMPARE(rejected.count(), 1);
        QVERIFY(!picker.busy());
    }

    void regionMapsToImagePixels_data() {
        QTest::addColumn<qreal>("scale");
        for (const qreal scale : {1.0, 1.25, 1.5, 1.75, 2.0}) QTest::addRow("%.2f", scale) << scale;
    }

    void regionMapsToImagePixels() {
        QFETCH(qreal, scale);
        const QSizeF window(1280, 720);
        const QSize image = (window * scale).toSize();
        QCOMPARE(RegionSelector::pixelRect(QRectF(QPointF(0, 0), window), window, image), QRect(QPoint(0, 0), image));
        QCOMPARE(RegionSelector::pixelRect(QRectF(100, 40, 200, 80), window, image),
                 QRect(qRound(100 * scale), qRound(40 * scale), qRound(200 * scale), qRound(80 * scale)));
        QCOMPARE(RegionSelector::pixelRect(QRectF(1200, 700, 500, 500), window, image).bottomRight(),
                 QPoint(image.width() - 1, image.height() - 1));
    }

    void regionSelectionCutsTheChosenScreen() {
        QImage left(600, 400, QImage::Format_RGB32);
        left.fill(Qt::darkBlue);
        QImage right(450, 300, QImage::Format_RGB32);
        right.fill(Qt::darkGreen);
        right.setDevicePixelRatio(1.5);
        QPainter(&right).fillRect(QRect(20, 20, 60, 40), Qt::red);

        RegionSelector selector({{nullptr, QRect(0, 0, 400, 400), left}, {nullptr, QRect(400, 0, 300, 200), right}});
        QCOMPARE(selector.windows().size(), 2);
        QSignalSpy selected(&selector, &RegionSelector::selected);
        QSignalSpy cancelled(&selector, &RegionSelector::cancelled);
        QWindow* second = selector.windows().at(1);
        drag(second, QPointF(20, 20), QPointF(22, 22));
        QCOMPARE(selected.count(), 0);

        QVERIFY(QTest::qWaitForWindowExposed(second));
        drag(second, QPointF(20, 20), QPointF(80, 60));
        QCOMPARE(selected.count(), 1);
        const QImage picked = selected.first().first().value<QImage>();
        QCOMPARE(picked.size(), QSize(90, 60));
        QCOMPARE(picked.devicePixelRatio(), 1.0);
        QVERIFY(!second->isVisible());
        save(picked, QStringLiteral("region-picked.png"));
        QCOMPARE(cancelled.count(), 0);
    }

    void regionSelectionCanBeCancelled() {
        QImage screen(200, 100, QImage::Format_RGB32);
        screen.fill(Qt::gray);
        RegionSelector selector({{nullptr, QRect(0, 0, 200, 100), screen}});
        QSignalSpy cancelled(&selector, &RegionSelector::cancelled);
        QTest::keyClick(selector.windows().first(), Qt::Key_Escape);
        QCOMPARE(cancelled.count(), 1);

        RegionSelector closed({{nullptr, QRect(0, 0, 200, 100), screen}});
        QSignalSpy closedSpy(&closed, &RegionSelector::cancelled);
        closed.windows().first()->close();
        QCOMPARE(closedSpy.count(), 1);
    }

    void autostartFollowsRunAndStartupApproved() {
        const QString root = QStringLiteral("Software\\NolaTest-%1").arg(QRandomGenerator::global()->generate());
        const auto wide = [](const QString& text) { return reinterpret_cast<const wchar_t*>(text.utf16()); };
        const auto cleanup = qScopeGuard([&] { RegDeleteTreeW(HKEY_CURRENT_USER, wide(root)); });
        const QString approved = root + QStringLiteral("\\Explorer\\StartupApproved\\Run");
        const auto approve = [&](BYTE first) {
            const BYTE state[12]{first};
            return RegSetKeyValueW(HKEY_CURRENT_USER, wide(approved), L"Nola", REG_BINARY, state, sizeof(state));
        };
        const QString command = QStringLiteral("\"C:\\Chỗ cài\\nola.exe\" --autostart");

        QVERIFY(!BackgroundPortal::autostartEnabled(root));
        QVERIFY(BackgroundPortal::setAutostart(true, command, root));
        QVERIFY(BackgroundPortal::autostartEnabled(root));
        wchar_t stored[512]{};
        DWORD size = sizeof(stored);
        QCOMPARE(RegGetValueW(HKEY_CURRENT_USER, wide(root + QStringLiteral("\\Run")), L"Nola", RRF_RT_REG_SZ, nullptr,
                              stored, &size),
                 LSTATUS(ERROR_SUCCESS));
        QCOMPARE(QString::fromWCharArray(stored), command);

        QCOMPARE(approve(3), LSTATUS(ERROR_SUCCESS));
        QVERIFY(!BackgroundPortal::autostartEnabled(root));
        QCOMPARE(approve(2), LSTATUS(ERROR_SUCCESS));
        QVERIFY(BackgroundPortal::autostartEnabled(root));
        QCOMPARE(approve(3), LSTATUS(ERROR_SUCCESS));
        QVERIFY(BackgroundPortal::setAutostart(true, command, root));
        QVERIFY(BackgroundPortal::autostartEnabled(root));
        QVERIFY(BackgroundPortal::setAutostart(false, command, root));
        QVERIFY(!BackgroundPortal::autostartEnabled(root));
        QVERIFY(BackgroundPortal::setAutostart(false, command, root));
    }

    void accentColourIsReadFromTheRegistry() {
        const QString root = QStringLiteral("Software\\NolaTest-%1").arg(QRandomGenerator::global()->generate());
        const auto wide = [](const QString& text) { return reinterpret_cast<const wchar_t*>(text.utf16()); };
        const auto cleanup = qScopeGuard([&] { RegDeleteTreeW(HKEY_CURRENT_USER, wide(root)); });
        QVERIFY(!ThemeDetail::accentFromRegistry(root).isValid());
        const DWORD abgr = 0xff332211;
        QCOMPARE(RegSetKeyValueW(HKEY_CURRENT_USER, wide(root), L"AccentColor", REG_DWORD, &abgr, sizeof(abgr)),
                 LSTATUS(ERROR_SUCCESS));
        QCOMPARE(ThemeDetail::accentFromRegistry(root), QColor(0x11, 0x22, 0x33));
    }

    void pictureIsFittedAndTurnedOnThePage() {
        QCOMPARE(PrintPortal::fitOnPage(QSize(100, 200), QSize(400, 400)), QRect(100, 0, 200, 400));

        const QSize page(200, 300);
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), page.width(), -page.height(), 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        void* bits = nullptr;
        const HDC dc = CreateCompatibleDC(nullptr);
        const HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        const HGDIOBJ previous = SelectObject(dc, bitmap);
        PatBlt(dc, 0, 0, page.width(), page.height(), WHITENESS);

        QImage wide(120, 40, QImage::Format_ARGB32);
        wide.fill(Qt::transparent);
        QPainter(&wide).fillRect(QRect(0, 0, 60, 40), Qt::red);
        QVERIFY(PrintPortal::drawOnPage(dc, wide, page, QSize(96, 96)));
        GdiFlush();
        const QImage drawn(static_cast<const uchar*>(bits), page.width(), page.height(), QImage::Format_RGB32);
        QCOMPARE(drawn.pixelColor(100, 75), QColor(Qt::red));
        QCOMPARE(drawn.pixelColor(100, 225), QColor(Qt::white));
        QCOMPARE(drawn.pixelColor(20, 150), QColor(Qt::white));
        save(drawn.copy(), QStringLiteral("print-page.png"));
        SelectObject(dc, previous);
        DeleteObject(bitmap);
        DeleteDC(dc);

        PrintPortal portal;
        QSignalSpy finished(&portal, &PrintPortal::finished);
        portal.print(wide, QStringLiteral("Fixture"));
        QCOMPARE(finished.count(), 1);
        QVERIFY(!portal.busy());
    }

    void filesThatCanRunOpenTheirFolder_data() {
        QTest::addColumn<QString>("name");
        QTest::addColumn<bool>("risky");
        for (const char* name : {"a.exe", "a.PS1", "a.lnk", "a.hta", "a.js", "a.reg", "a.search-ms", "a.msix", "a.exe.",
                                 "a.exe . ."})
            QTest::newRow(name) << QString::fromLatin1(name) << true;
        for (const char* name : {"a.pdf", "a.jpg", "a.docx"}) QTest::newRow(name) << QString::fromLatin1(name) << false;
    }

    void filesThatCanRunOpenTheirFolder() {
        QFETCH(QString, name);
        QFETCH(bool, risky);
        OpenedUrls opened;
        QDesktopServices::setUrlHandler(QStringLiteral("file"), &opened, "open");
        const auto restore = qScopeGuard([] { QDesktopServices::unsetUrlHandler(QStringLiteral("file")); });
        ZaloClient client;
        const QString folder = QDir::tempPath();
        const QString path = folder + QLatin1Char('/') + name;
        QVERIFY(client.openExternalUrl(QUrl::fromLocalFile(path).toString()));
        QCOMPARE(opened.urls.size(), 1);
        QCOMPARE(opened.urls.first().toLocalFile(), risky ? folder : path);
    }

    void frameHitTest() {
        const QSize size(800, 600);
        const QRect maximize(740, 6, 24, 24);
        using WindowFrame::hitTest;
        QCOMPARE(hitTest({0, 0}, size, 6, maximize, false), HTTOPLEFT);
        QCOMPARE(hitTest({400, 2}, size, 6, maximize, false), HTTOP);
        QCOMPARE(hitTest({799, 599}, size, 6, maximize, false), HTBOTTOMRIGHT);
        QCOMPARE(hitTest({3, 300}, size, 6, maximize, false), HTLEFT);
        QCOMPARE(hitTest({400, 300}, size, 6, maximize, false), HTCLIENT);
        QCOMPARE(hitTest({750, 16}, size, 6, maximize, false), HTMAXBUTTON);
        QCOMPARE(hitTest({750, 16}, size, 6, maximize, true), HTMAXBUTTON);
        QCOMPARE(hitTest({0, 0}, size, 6, maximize, true), HTCLIENT);
        QCOMPARE(hitTest({750, 16}, size, 6, QRect(), false), HTCLIENT);
    }

    void nativeFrame() {
        if (QGuiApplication::platformName() != QLatin1String("windows")) QSKIP("needs a native window handle");
        QQuickWindow window;
        window.setFlags(Qt::Window | Qt::FramelessWindowHint);
        window.setGeometry(100, 100, 800, 600);
        QQuickItem maximize(window.contentItem());
        maximize.setObjectName(QStringLiteral("titleBarMaximize"));
        maximize.setPosition(QPointF(700, 6));
        maximize.setSize(QSizeF(24, 24));
        WindowFrame::attachNativeFrame(&window);
        const HWND hwnd = reinterpret_cast<HWND>(window.winId());
        QVERIFY(!IsWindowVisible(hwnd));

        const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
        QVERIFY(style & WS_THICKFRAME);
        QVERIFY(style & WS_MAXIMIZEBOX);
        RECT outer{};
        RECT client{};
        GetWindowRect(hwnd, &outer);
        GetClientRect(hwnd, &client);
        QCOMPARE(client.right, outer.right - outer.left);
        QCOMPARE(client.bottom, outer.bottom - outer.top);

        const qreal scale = window.devicePixelRatio();
        const auto hit = [&](qreal x, qreal y) {
            POINT point{qRound(x * scale), qRound(y * scale)};
            ClientToScreen(hwnd, &point);
            return SendMessageW(hwnd, WM_NCHITTEST, 0, MAKELPARAM(point.x, point.y));
        };
        QCOMPARE(hit(1, 1), LRESULT(HTTOPLEFT));
        QCOMPARE(hit(400, 300), LRESULT(HTCLIENT));
        QCOMPARE(hit(712, 18), LRESULT(HTMAXBUTTON));

        SetWindowLongPtrW(hwnd, GWL_STYLE, style | WS_MAXIMIZE);
        QVERIFY(IsZoomed(hwnd));
        SetWindowPos(hwnd, nullptr, 0, 0, 900, 700, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        GetWindowRect(hwnd, &outer);
        GetClientRect(hwnd, &client);
        QVERIFY(client.right < outer.right - outer.left);
        QVERIFY(client.bottom < outer.bottom - outer.top);
        QCOMPARE(hit(1, 1), LRESULT(HTCLIENT));

        // Exercise both an already aligned frame and a frame covering a top taskbar,
        // independently of the runner's actual taskbar position.
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        QVERIFY(GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &info));
        for (const int topOverlap : {0, 60}) {
            NCCALCSIZE_PARAMS params{};
            params.rgrc[0] = info.rcWork;
            params.rgrc[0].top -= topOverlap;
            WINDOWPOS pos{};
            pos.hwnd = hwnd;
            params.lppos = &pos;
            SendMessageW(hwnd, WM_NCCALCSIZE, TRUE, reinterpret_cast<LPARAM>(&params));
            QVERIFY(EqualRect(&params.rgrc[0], &info.rcWork));
        }
        QVERIFY(!IsWindowVisible(hwnd));
    }

    void visibleWindowGeometry_data() {
        QTest::addColumn<bool>("customFrame");
        QTest::newRow("system") << false;
        QTest::newRow("custom") << true;
    }

    void visibleWindowGeometry() {
        if (QGuiApplication::platformName() != QLatin1String("windows")) QSKIP("needs a native window handle");
        QFETCH(bool, customFrame);
        QQuickWindow window;
        if (customFrame) window.setFlags(Qt::Window | Qt::FramelessWindowHint);
        const QRect available = window.screen()->availableGeometry();
        QRect initial(QPoint(), QSize(640, 480).boundedTo(available.size() * 0.75));
        initial.moveCenter(available.center());
        window.setGeometry(initial);
        if (customFrame) WindowFrame::attachNativeFrame(&window);
        WindowGeometryManager::attach(&window);
        window.showNormal();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        const HWND hwnd = reinterpret_cast<HWND>(window.winId());

        // Compare native pixels on the same monitor, excluding invisible resize borders.
        const auto clientOnScreen = [hwnd]() -> QRect {
            RECT client{};
            POINT origin{};
            if (!GetClientRect(hwnd, &client) || !ClientToScreen(hwnd, &origin)) return {};
            return QRect(origin.x, origin.y, client.right, client.bottom);
        };
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        QVERIFY(GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &info));
        const RECT& work = info.rcWork;
        const QRect bounds(work.left, work.top, work.right - work.left, work.bottom - work.top);
        const QRect normal = clientOnScreen();
        QVERIFY(normal.isValid());
        QVERIFY(bounds.contains(normal));

        // Main.qml remembers Maximized before hiding to the tray and calls showMaximized on return.
        for (int pass = 0; pass < 2; ++pass) {
            if (pass) {
                window.hide();
                QTRY_VERIFY(!IsWindowVisible(hwnd));
            }
            window.showMaximized();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            QTRY_VERIFY(IsZoomed(hwnd));
            QTRY_VERIFY(bounds.contains(clientOnScreen()));
            if (customFrame) QTRY_COMPARE(clientOnScreen(), bounds);
            QVERIFY(clientOnScreen().width() > normal.width());
            QVERIFY(clientOnScreen().height() > normal.height());
        }
        window.showNormal();
        QTRY_VERIFY(!IsZoomed(hwnd));
        QTRY_COMPARE(clientOnScreen(), normal);

        // A saved position can become invalid while the window is in the tray.
        // Simulate it without changing the user's taskbar or display settings.
        window.hide();
        QTRY_VERIFY(!IsWindowVisible(hwnd));
        RECT frame{};
        QVERIFY(GetWindowRect(hwnd, &frame));
        const int overlap = normal.height() / 4;
        QVERIFY(SetWindowPos(hwnd, nullptr, frame.left, bounds.top() - overlap, 0, 0,
                             SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOSIZE));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTRY_VERIFY(bounds.contains(clientOnScreen()));
        QCOMPARE(clientOnScreen().size(), normal.size());
        QCOMPARE(clientOnScreen().left(), normal.left());
    }
};

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    TestSupport::keepRequestsLocal();
    TestWindowsDesktop test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_windows_desktop.moc"
