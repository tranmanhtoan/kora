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
                 QStringLiteral("Mình sẽ kiểm tra Noza trên cả hai màn hình."), QStringLiteral("14:20"), 0, true, true, 2),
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
        {false, "Minh Nguyễn", "Chiều nay mình xem lại giao diện Noza nhé?", 42},
        {true, "Tôi", "Được nhé. Mình sẽ chuẩn bị cả giao diện sáng và tối.", 39},
        {false, "Linh Trần", "Nhớ thử với tin nhắn tiếng Việt có nhiều dấu nhé.", 34},
        {false, "Minh Nguyễn", "Trên Windows mình cần thử những gì?", 22},
        {true, "Tôi", "Mở Cài đặt rồi chuyển cửa sổ giữa hai màn hình có mức thu phóng khác nhau nhé.", 18},
        {false, "Linh Trần", "Khi dùng trợ lý AI, mình có thể xem lại tin nhắn trước khi gửi không?", 9},
        {true, "Tôi", "Có, Noza sẽ hiện người nhận và nội dung để bạn duyệt trước khi gửi.", 4},
        {false, "Minh Nguyễn", "Mình sẽ kiểm tra Noza trên cả hai màn hình.", 2},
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
    QCoreApplication::setOrganizationName(QStringLiteral("NozaShots"));
    QCoreApplication::setApplicationName(QStringLiteral("NozaShots"));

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

        // 1. Dark screenshot
        QTimer::singleShot(900, window, [&]() {
            window->grabWindow().save(QDir(outDirPath).filePath(QStringLiteral("noza-dark.png")));

            // 2. Command Palette open on Dark
            if (auto* palette = window->findChild<QQuickItem*>(QStringLiteral("commandPalette"))) {
                QMetaObject::invokeMethod(palette, "show");
            }
            QTimer::singleShot(500, window, [&]() {
                window->grabWindow().save(QDir(outDirPath).filePath(QStringLiteral("noza-palette.png")));

                if (auto* palette = window->findChild<QQuickItem*>(QStringLiteral("commandPalette"))) {
                    QMetaObject::invokeMethod(palette, "dismiss");
                }

                // 3. Light screenshot
                if (tm) tm->setDaybreakTone(ThemeManager::DaybreakLight);
                QTimer::singleShot(700, window, [&]() {
                    window->grabWindow().save(QDir(outDirPath).filePath(QStringLiteral("noza-light.png")));
                    app.quit();
                });
            });
        });
    });

    return app.exec();
}
