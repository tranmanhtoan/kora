#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QGuiApplication>
#include <QImage>
#include <QMetaObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QTimer>

#include "core/models/conversation_model.h"
#include "core/models/message_model.h"
#include "core/network/zalo_client.h"
#include "core/platform/avatar_image_provider.h"
#include "core/platform/icon_image_provider.h"
#include "core/platform/risk_notice.h"
#include "core/platform/theme_manager.h"

using namespace Zalos::Core::Models;
using namespace Zalos::Core::Network;
using namespace Zalos::Core::Platform;

namespace {

QList<ConversationItem> sampleConversations(qint64 now) {
    auto makeConv = [&](const QString& id, const QString& name, const QString& lastMsg,
                        const QString& timeStr, int unread, bool isGroup, bool pinned, qint64 offsetMin) {
        ConversationItem c;
        c.id = id;
        c.name = name;
        c.lastMessage = lastMsg;
        c.timestampStr = timeStr;
        c.unreadCount = unread;
        c.isGroup = isGroup;
        c.isPinned = pinned;
        c.lastTs = now - offsetMin * 60000LL;
        return c;
    };

    return {
        makeConv(QStringLiteral("c-design"), QStringLiteral("Design & Release"),
                 QStringLiteral("Bản Windows setup + macOS DMG đã xong rồi nhé"), QStringLiteral("14:20"), 0, true, true, 2),
        makeConv(QStringLiteral("c-minh"), QStringLiteral("Minh Nguyễn"),
                 QStringLiteral("Mình vừa gửi invoice_q4.pdf, mở xem trực tiếp luôn nhé"), QStringLiteral("13:55"), 2, false, false, 27),
        makeConv(QStringLiteral("c-ai"), QStringLiteral("AI & MCP Lab"),
                 QStringLiteral("Claude Desktop đã tìm ra lịch họp qua FTS5 + Vector"), QStringLiteral("12:40"), 0, true, false, 102),
        makeConv(QStringLiteral("c-linh"), QStringLiteral("Linh Trần"),
                 QStringLiteral("Chiều nay 15:00 sync nhẹ 15 phút nha"), QStringLiteral("11:18"), 1, false, false, 184),
        makeConv(QStringLiteral("c-ops"), QStringLiteral("Infra & Backup"),
                 QStringLiteral("Sao lưu E2E XChaCha20 hoàn tất · 48 MB"), QStringLiteral("09:05"), 0, true, false, 315),
        makeConv(QStringLiteral("c-huy"), QStringLiteral("Huy Phạm"),
                 QStringLiteral("OK cảm ơn bạn nhiều!"), QStringLiteral("Hôm qua"), 0, false, false, 1440),
    };
}

QList<MessageItem> sampleMessages(qint64 now) {
    struct Spec {
        bool mine;
        const char* sender;
        const char* text;
        int minutesAgo;
    };
    const Spec specs[] = {
        {false, "Minh Nguyễn", "Chiều nay chốt giao diện Coastal Warm cho bản v1.0 luôn không?", 42},
        {true, "Tôi", "Chốt luôn. Nền xanh than trầm #0f2128 với chữ kem ấm #f7eee7 nhìn dịu mắt hơn hẳn nền tím cũ.", 39},
        {false, "Linh Trần", "Công nhận, nhìn giống ứng dụng desktop native thật sự chứ không bị cảm giác 'AI mockup'.", 34},
        {false, "Minh Nguyễn", "Còn phần Windows thì sao? CI trên GitHub Actions đã đóng gói xong chưa?", 22},
        {true, "Tôi", "Xong rồi — ra đủ cả file cài NSIS (*-setup.exe) lẫn bản portable (.zip), build sạch từ MSYS2 UCRT64.", 18},
        {false, "Linh Trần", "Command Palette (⌘K) với Local MCP Server (127.0.0.1) trên macOS chạy ổn định rồi đúng không?", 9},
        {true, "Tôi", "Ổn định. Mặc định chỉ đọc/tìm/soạn nháp; còn send_message luôn bật hộp thoại hỏi duyệt trong app.", 4},
        {false, "Minh Nguyễn", "Bản Windows setup + macOS DMG đã xong rồi nhé", 2},
    };

    QList<MessageItem> out;
    int idx = 1;
    for (const auto& s : specs) {
        MessageItem m;
        m.id = QStringLiteral("shot-msg-%1").arg(idx++);
        m.isMine = s.mine;
        m.senderId = s.mine ? QStringLiteral("u-me") : QStringLiteral("u-peer");
        m.senderName = QString::fromUtf8(s.sender);
        m.text = QString::fromUtf8(s.text);
        m.ts = now - qint64(s.minutesAgo) * 60000LL;
        m.timeStr = QDateTime::fromMSecsSinceEpoch(m.ts).toString(QStringLiteral("HH:mm"));
        out.append(m);
    }
    return out;
}

} // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("KoraShots"));
    QCoreApplication::setApplicationName(QStringLiteral("KoraShots"));

    const QString outDirPath = (argc > 1) ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("docs/media");
    QDir().mkpath(outDirPath);

    ZaloClient::disableVulkanProbeForTesting();
    RiskNotice::instance()->accept();
    ThemeManager::registerEmojiFallbackFont();
    QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering);

    QSettings settings;
    settings.setValue("settings/language", QStringLiteral("vi"));
    settings.setValue("appearance/themeMode", ThemeManager::DaybreakTheme);
    settings.setValue("appearance/daybreakTone", ThemeManager::DaybreakDark);
    settings.setValue("appearance/accentPreset", QStringLiteral("blue"));
    settings.setValue("settings/infoPanelDocked", false);

    ZaloClient client;
    client.setLoggedInForTesting(true);
    client.setMyUidForTesting(QStringLiteral("u-me"));

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const auto convs = sampleConversations(now);
    client.conversationModel()->setConversations(convs);
    client.selectConversation(convs.first().id, convs.first().name, QString());

    QQmlApplicationEngine engine;
    engine.addImageProvider("avatar", new AvatarImageProvider);
    engine.addImageProvider("media", new AvatarImageProvider(false));
    engine.addImageProvider("icon", new IconImageProvider);
    engine.addImportPath("qrc:/");
    engine.addImportPath("qrc:/qt/qml");
    engine.rootContext()->setContextProperty(QStringLiteral("ZaloClient"), &client);
    engine.loadFromModule("Zalos", "Main");

    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
    if (!window) return 1;
    window->resize(1280, 800);
    window->show();

    auto* tm = ThemeManager::s_instance;
    if (tm) {
        tm->setAccentPreset(QStringLiteral("blue"));
        tm->setThemeMode(ThemeManager::DaybreakTheme);
        tm->setDaybreakTone(ThemeManager::DaybreakDark);
    }

    QTimer::singleShot(1200, window, [&]() {
        client.messageModel()->mergeMessages(convs.first().id, sampleMessages(now));

        // 1. Coastal Warm Dark screenshot
        QTimer::singleShot(900, window, [&]() {
            window->grabWindow().save(QDir(outDirPath).filePath(QStringLiteral("kora-dark.png")));

            // 2. Command Palette open on Dark
            if (auto* palette = window->findChild<QQuickItem*>(QStringLiteral("commandPalette"))) {
                QMetaObject::invokeMethod(palette, "show");
            }
            QTimer::singleShot(500, window, [&]() {
                window->grabWindow().save(QDir(outDirPath).filePath(QStringLiteral("kora-palette.png")));

                if (auto* palette = window->findChild<QQuickItem*>(QStringLiteral("commandPalette"))) {
                    QMetaObject::invokeMethod(palette, "dismiss");
                }

                // 3. Coastal Warm Light screenshot
                if (tm) tm->setDaybreakTone(ThemeManager::DaybreakLight);
                QTimer::singleShot(700, window, [&]() {
                    window->grabWindow().save(QDir(outDirPath).filePath(QStringLiteral("kora-light.png")));
                    app.quit();
                });
            });
        });
    });

    return app.exec();
}
