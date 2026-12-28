#include "test_system_support.h"

#include <cstdio>

namespace {

constexpr int kMessages = 3000;
constexpr int kSettleMs = 4000;
constexpr int kIdleMs = 10000;
constexpr int kScrollMs = 15000;
constexpr int kFrameMs = 16;

void phase(const char* name) {
    std::printf("PHASE %s\n", name);
    std::fflush(stdout);
}

QList<MessageItem> syntheticChat() {
    const QStringList lines{
        QStringLiteral("Chiều nay họp lúc ba giờ nhé"),
        QStringLiteral("Được, mình gửi tài liệu trước"),
        QStringLiteral("Đây là một tin nhắn dài hơn để bong bóng chat phải xuống dòng nhiều lần: "
                       "người đi đường dài không ngại mưa nắng, chỉ ngại thiếu bạn đồng hành."),
        QStringLiteral("👍"),
    };
    QList<MessageItem> messages;
    const qint64 start = QDateTime::currentMSecsSinceEpoch() - kMessages * 60000LL;
    for (int i = 0; i < kMessages; ++i) {
        MessageItem message;
        message.id = QStringLiteral("m-%1").arg(i);
        message.text = QStringLiteral("%1. %2").arg(i + 1).arg(lines.at(i % lines.size()));
        message.isMine = i % 3 == 0;
        message.senderId = message.isMine ? QStringLiteral("u-me") : QStringLiteral("u-peer");
        message.senderName = message.isMine ? QStringLiteral("Tôi") : QStringLiteral("Bạn Thử");
        message.ts = start + i * 60000LL;
        message.timeStr = QDateTime::fromMSecsSinceEpoch(message.ts).toString(QStringLiteral("HH:mm"));
        messages.append(message);
    }
    return messages;
}

}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    systemTestSetup();
    ThemeManager::registerEmojiFallbackFont();
    QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering);

    ZaloClient client;
    client.setLoggedInForTesting(true);
    client.setMyUidForTesting(QStringLiteral("u-me"));
    ConversationItem peer;
    peer.id = QStringLiteral("u-peer");
    peer.name = QStringLiteral("Bạn Thử");
    client.conversationModel()->setConversations({peer});
    client.selectConversation(peer.id, peer.name, QString());

    QQmlApplicationEngine engine;
    engine.addImageProvider("avatar", new AvatarImageProvider);
    engine.addImageProvider("media", new AvatarImageProvider(false));
    engine.addImageProvider("icon", new Zalos::Core::Platform::IconImageProvider);
    engine.addImportPath("qrc:/");
    engine.addImportPath("qrc:/qt/qml");
    engine.rootContext()->setContextProperty(QStringLiteral("ZaloClient"), &client);
    loadMainWindow(engine);
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
    if (!window) return 1;
    window->setFlag(Qt::WindowDoesNotAcceptFocus);
    window->resize(1280, 800);
    window->show();
    if (!QTest::qWaitForWindowExposed(window)) return 1;
    client.messageModel()->mergeMessages(peer.id, syntheticChat());
    QTest::qWait(kSettleMs);

    auto* list = window->findChild<QQuickItem*>(QStringLiteral("messageList"));
    if (!list) return 1;
    std::printf("messages %d window %dx%d dpr %.2f renderer %d\n", list->property("count").toInt(), window->width(),
                window->height(), window->devicePixelRatio(), int(window->rendererInterface()->graphicsApi()));

    const QString shots = qEnvironmentVariable("NOLA_SHOTS");
    if (!shots.isEmpty()) {
        window->grabWindow().save(shots + QStringLiteral("/chat.png"));
        client.openSettings(QStringLiteral("data"));
        QTest::qWait(kSettleMs / 2);
        window->grabWindow().save(shots + QStringLiteral("/settings.png"));
        return 0;
    }

    phase("idle");
    QTest::qWait(kIdleMs);

    phase("scroll");
    double step = -40;
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < kScrollMs) {
        const double before = list->property("contentY").toDouble();
        QMetaObject::invokeMethod(list, "scrollMessagesBy", Q_ARG(double, step));
        QTest::qWait(kFrameMs);
        if (qAbs(list->property("contentY").toDouble() - before) < 1) step = -step;
    }
    std::printf("contentY %.0f originY %.0f contentHeight %.0f\n", list->property("contentY").toDouble(),
                list->property("originY").toDouble(), list->property("contentHeight").toDouble());
    phase("done");
    return 0;
}
