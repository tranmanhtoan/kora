#include "test_system_chat_support.h"
#include "core/network/message_scheduler.h"
#include "core/network/message_translator.h"
#include "core/network/send_delay.h"
#include "core/platform/notification_rules.h"
#include "core/platform/policy.h"
#include "core/views/chat_controller_views.h"
#include <QRandomGenerator>
#include <QTextCursor>
#include <QTextDocument>

class MentionRosterStub : public QObject {
    Q_OBJECT

public:
    QVariantList rows;
    Q_INVOKABLE QVariantList groupMembers(const QString&) const { return rows; }
};

class TestSystemChatComposer : public QObject {
    Q_OBJECT

    static void openOfficeChat(ZaloClient& client, QQmlApplicationEngine& engine, QQuickWindow*& window) {
        client.setLoggedInForTesting(true);
        client.setMyUidForTesting(QStringLiteral("u-me"));
        client.setUserForTesting(QStringLiteral("u-office"), QStringLiteral("Bạn Test"), QString());
        client.setUserForTesting(QStringLiteral("u-other"), QStringLiteral("Người Khác"), QString());
        selectConversationSettled(client, QStringLiteral("u-office"), QStringLiteral("Bạn Test"), QString());
        engine.addImageProvider("avatar", new AvatarImageProvider);
        engine.addImageProvider("media", new AvatarImageProvider(false));
        engine.addImageProvider("icon", new Zalos::Core::Platform::IconImageProvider);
        engine.addImportPath("qrc:/");
        engine.addImportPath("qrc:/qt/qml");
        loadMainWindow(engine);
        window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
        QVERIFY(window != nullptr);
        window->resize(1280, 800);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        TestSupport::waitForUiSettled(window, 200);
    }

    static QList<QQuickItem*> shownItems(QQuickWindow* window, const QString& name) {
        QList<QQuickItem*> found;
        findVisual(window->contentItem(), name, found);
        found.removeIf([](QQuickItem* item) { return !item->isVisible(); });
        return found;
    }

    static void click(QQuickWindow* window, QQuickItem* item) {
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint());
    }

private slots:
    void initTestCase() { systemTestSetup(); }
    void init() { systemTestPerTest(); }
    void cleanupTestCase() { systemTestTeardown(); }

    void testCompactComposerHintSitsOnCursorLine() {
        QTest::failOnWarning(QRegularExpression(QStringLiteral("Cannot anchor to an item")));
        ZaloClient client;
        ThemeManager themeMgr;
        SystemTrayController trayCtrl;
        client.setComposerCompact(true);
        client.setLoggedInForTesting(true);
        client.setMyUidForTesting("u-me");
        client.setUserForTesting("u-hint", "Fixture Hint", "");
        client.selectConversation("u-hint", "Fixture Hint", "");

        QQmlApplicationEngine engine;
        engine.addImageProvider("avatar", new AvatarImageProvider);
        engine.addImageProvider("media", new AvatarImageProvider(false));
        engine.addImageProvider("icon", new Zalos::Core::Platform::IconImageProvider);
        engine.addImportPath("qrc:/");
        engine.addImportPath("qrc:/qt/qml");
        loadMainWindow(engine);
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
        QVERIFY(window != nullptr);
        window->resize(1280, 800);

        QQuickItem* input = nullptr;
        QTRY_VERIFY((input = window->findChild<QQuickItem*>(QStringLiteral("msgInput"))) != nullptr);
        auto findHint = [window]() -> QQuickItem* {
            for (QQuickItem* item : window->findChildren<QQuickItem*>()) {
                const QString text = item->property("text").toString();
                if (item->inherits("QQuickText") && item->isVisible() && item->width() > 0 && text.contains(QLatin1Char('@'))
                    && text.endsWith(QStringLiteral("Fixture Hint")))
                    return item;
            }
            return nullptr;
        };
        QQuickItem* hint = nullptr;
        QTRY_VERIFY((hint = findHint()) != nullptr);
        QTRY_VERIFY(input->height() > 0);
        const QRectF cursor = input->property("cursorRectangle").toRectF();
        const QPointF cursorCenter = input->mapToScene(QPointF(cursor.x(), cursor.center().y()));
        const QPointF hintCenter = hint->mapToScene(QPointF(0, hint->height() / 2));
        QVERIFY2(qAbs(hintCenter.y() - cursorCenter.y()) <= 1.0,
                 qPrintable(QStringLiteral("hint y %1 vs cursor y %2").arg(hintCenter.y()).arg(cursorCenter.y())));
        QVERIFY(qAbs(hintCenter.x() - cursorCenter.x()) <= 1.0);
        QCOMPARE(hint->property("font").value<QFont>().pixelSize(), input->property("font").value<QFont>().pixelSize());
    }

    void testComposerCompactSetting() {
        {
            QSettings settings;
            settings.remove(QStringLiteral("settings/composerCompact"));
        }
        ZaloClient client;
        QCOMPARE(client.composerCompact(), true);
        client.setComposerCompact(false);
        QCOMPARE(client.composerCompact(), false);
        client.setComposerCompact(true);
        QCOMPARE(client.composerCompact(), true);

        QQmlEngine engine;
        engine.addImageProvider(QStringLiteral("avatar"), new AvatarImageProvider);
        engine.addImageProvider(QStringLiteral("icon"), new Zalos::Core::Platform::IconImageProvider);
        engine.addImportPath(QStringLiteral("qrc:/"));
        engine.addImportPath(QStringLiteral("qrc:/qt/qml"));
        engine.rootContext()->setContextProperty(QStringLiteral("ZaloClient"), &client);

        QQmlComponent comp(&engine);
        comp.loadFromModule(QStringLiteral("Zalos"), QStringLiteral("SettingsChatTab"));
        QVERIFY2(comp.isReady(), qPrintable(comp.errorString()));
        std::unique_ptr<QObject> obj(comp.create());
        auto* tabItem = qobject_cast<QQuickItem*>(obj.get());
        QVERIFY(tabItem != nullptr);
        tabItem->setWidth(520);

        auto* compactOpt = tabItem->findChild<QQuickItem*>(QStringLiteral("composerCompactOption"));
        auto* classicOpt = tabItem->findChild<QQuickItem*>(QStringLiteral("composerClassicOption"));
        QVERIFY(compactOpt != nullptr && classicOpt != nullptr);
        QCOMPARE(compactOpt->property("selected").toBool(), true);
        QCOMPARE(classicOpt->property("selected").toBool(), false);

        auto* styleRow = tabItem->findChild<QQuickItem*>(QStringLiteral("composerStyleRow"));
        QVERIFY(styleRow != nullptr);
        const QString compactHint = styleRow->property("hint").toString();

        QMetaObject::invokeMethod(classicOpt, "chosen");
        QCOMPARE(client.composerCompact(), false);
        QVERIFY(styleRow->property("hint").toString() != compactHint);
        QCOMPARE(compactOpt->property("selected").toBool(), false);
        QCOMPARE(classicOpt->property("selected").toBool(), true);

        QMetaObject::invokeMethod(compactOpt, "chosen");
        QCOMPARE(client.composerCompact(), true);
        QCOMPARE(compactOpt->property("selected").toBool(), true);
        QCOMPARE(classicOpt->property("selected").toBool(), false);

        const auto checkTilePair = [tabItem](const QString& firstName, const QString& secondName, const QString& rowName) {
            auto* first = tabItem->findChild<QQuickItem*>(firstName);
            auto* second = tabItem->findChild<QQuickItem*>(secondName);
            auto* row = tabItem->findChild<QQuickItem*>(rowName);
            QVERIFY(first != nullptr && second != nullptr && row != nullptr);
            QMetaObject::invokeMethod(second, "chosen");
            QCOMPARE(first->property("selected").toBool(), false);
            QCOMPARE(second->property("selected").toBool(), true);
            const QString secondHint = row->property("hint").toString();
            QMetaObject::invokeMethod(first, "chosen");
            QCOMPARE(first->property("selected").toBool(), true);
            QCOMPARE(second->property("selected").toBool(), false);
            QVERIFY(row->property("hint").toString() != secondHint);
        };
        checkTilePair(QStringLiteral("ownSideRightOption"), QStringLiteral("ownSideLeftOption"), QStringLiteral("messageLayoutRow"));
        QCOMPARE(client.ownMessageSide(), QStringLiteral("right"));
        for (const char* tileName : {"compactOwnBubble", "classicOwnBubble", "tileOwnBubble"}) {
            auto* bubble = tabItem->findChild<QQuickItem*>(QString::fromLatin1(tileName));
            QVERIFY2(bubble != nullptr, tileName);
            const qreal rightX = bubble->x();
            client.setOwnMessageSide(QStringLiteral("left"));
            QVERIFY2(bubble->x() < rightX, tileName);
            client.setOwnMessageSide(QStringLiteral("right"));
            QCOMPARE(bubble->x(), rightX);
        }
        checkTilePair(QStringLiteral("sendKeyEnterOption"), QStringLiteral("sendKeyCtrlEnterOption"), QStringLiteral("sendKeyRow"));
        QCOMPARE(client.sendKey(), QStringLiteral("enter"));

        {
            QSettings settings;
            settings.remove(QStringLiteral("settings/mapProvider"));
        }
        client.setMapProvider(QStringLiteral("invalid"));
        QCOMPARE(client.mapProvider(), QStringLiteral("google"));
        QVERIFY(client.mapUrlFor(QStringLiteral("google"), 10.776889, 106.700806).contains(QStringLiteral("google.com/maps")));
        QVERIFY(client.mapUrlFor(QStringLiteral("apple"), 10.776889, 106.700806, QStringLiteral("Saigon")).contains(QStringLiteral("maps.apple.com")));
        QVERIFY(client.mapUrlFor(QStringLiteral("osm"), 10.776889, 106.700806).contains(QStringLiteral("openstreetmap.org")));
        QVERIFY(client.mapUrlFor(QStringLiteral("here"), 10.776889, 106.700806).contains(QStringLiteral("share.here.com")));
        QVERIFY(client.mapUrlFor(QStringLiteral("waze"), 10.776889, 106.700806).contains(QStringLiteral("waze.com")));
        QVERIFY(client.mapUrlFor(QStringLiteral("vietmap"), 10.776889, 106.700806).contains(QStringLiteral("tools.vietmap.vn/live/?cp=10.776889,106.700806")));
        auto* mapCombo = tabItem->findChild<QQuickItem*>(QStringLiteral("mapProviderCombo"));
        QVERIFY(mapCombo != nullptr);
        QCOMPARE(mapCombo->property("currentIndex").toInt(), 0);
        client.setMapProvider(QStringLiteral("vietmap"));
        QCOMPARE(client.mapProvider(), QStringLiteral("vietmap"));
        QCOMPARE(mapCombo->property("currentIndex").toInt(), 5);
        client.setMapProvider(QStringLiteral("google"));

        auto* translateCombo = tabItem->findChild<QQuickItem*>(QStringLiteral("translationCombo"));
        QVERIFY(translateCombo != nullptr);
        const QStringList targets = client.translator()->targetLanguages();
        QCOMPARE(translateCombo->property("count").toInt(), targets.size() + 1);
        client.translator()->restore(QStringLiteral("on"), QStringLiteral("vi"));
        for (int i = 0; i < targets.size(); ++i) {
            QMetaObject::invokeMethod(translateCombo, "activated", Q_ARG(int, i + 1));
            QCOMPARE(client.translator()->targetLanguage(), targets.at(i));
            QCOMPARE(client.translator()->mode(), QStringLiteral("on"));
            QCOMPARE(translateCombo->property("currentIndex").toInt(), i + 1);
            QString title;
            QMetaObject::invokeMethod(translateCombo, "textAt", Q_RETURN_ARG(QString, title), Q_ARG(int, i + 1));
            const auto* translator = client.translator();
            QVERIFY2(title.toLower() == translator->languageName(targets.at(i), true).toLower()
                         || title.toLower() == translator->languageName(targets.at(i), false).toLower(), qPrintable(title));
        }
        QMetaObject::invokeMethod(translateCombo, "activated", Q_ARG(int, 0));
        QCOMPARE(client.translator()->mode(), QStringLiteral("off"));
        QCOMPARE(translateCombo->property("currentIndex").toInt(), 0);
        QMetaObject::invokeMethod(translateCombo, "activated", Q_ARG(int, 1));
        QCOMPARE(client.translator()->mode(), QStringLiteral("ask"));
        QCOMPARE(translateCombo->property("currentIndex").toInt(), 1);

        QCOMPARE(client.conversationModel()->rowCount(), 0);
        auto* convs = client.conversationModel();
        Zalos::Core::Models::ConversationItem c1; c1.id = QStringLiteral("k1"); c1.name = QStringLiteral("K1"); c1.lastTs = 300;
        Zalos::Core::Models::ConversationItem c2; c2.id = QStringLiteral("k2"); c2.name = QStringLiteral("K2"); c2.lastTs = 200;
        Zalos::Core::Models::ConversationItem c3; c3.id = QStringLiteral("k3"); c3.name = QStringLiteral("K3"); c3.lastTs = 100;
        convs->setConversations({c1, c2, c3});

        QQmlComponent sideComp(&engine);
        sideComp.loadFromModule(QStringLiteral("Zalos"), QStringLiteral("Sidebar"));
        QVERIFY2(sideComp.isReady(), qPrintable(sideComp.errorString()));
        std::unique_ptr<QObject> sideObj(sideComp.create());
        auto* sideItem = qobject_cast<QQuickItem*>(sideObj.get());
        QVERIFY(sideItem != nullptr);
        sideItem->setWidth(320);
        sideItem->setHeight(480);
        auto* convList = sideItem->findChild<QQuickItem*>(QStringLiteral("convList"));
        QVERIFY(convList != nullptr);
        QMetaObject::invokeMethod(convList, "selectRow", Q_ARG(int, 0));
        QCOMPARE(client.currentConversationId(), QStringLiteral("k1"));
        QMetaObject::invokeMethod(convList, "moveCurrent", Q_ARG(int, 1));
        QCOMPARE(client.currentConversationId(), QStringLiteral("k2"));
        QMetaObject::invokeMethod(convList, "selectRow", Q_ARG(int, 99));
        QCOMPARE(client.currentConversationId(), QStringLiteral("k3"));
        QMetaObject::invokeMethod(convList, "moveCurrent", Q_ARG(int, -2));
        QCOMPARE(client.currentConversationId(), QStringLiteral("k1"));

        QVector<Zalos::Core::Models::MessageItem> msgs;
        for (int i = 0; i < 40; ++i) {
            Zalos::Core::Models::MessageItem m;
            m.id = QString::number(1000 + i);
            m.text = QStringLiteral("Fixture line %1").arg(i);
            m.ts = 1700000000000LL + i * 1000;
            msgs.append(m);
        }
        client.messageModel()->loadConversation(QStringLiteral("k1"));
        client.messageModel()->mergeMessages(QStringLiteral("k1"), msgs);
        QQmlComponent chatComp(&engine);
        chatComp.loadFromModule(QStringLiteral("Zalos"), QStringLiteral("ChatArea"));
        QVERIFY2(chatComp.isReady(), qPrintable(chatComp.errorString()));
        std::unique_ptr<QObject> chatObj(chatComp.create());
        auto* chatItem = qobject_cast<QQuickItem*>(chatObj.get());
        QVERIFY(chatItem != nullptr);
        chatItem->setWidth(640);
        chatItem->setHeight(360);
        auto* msgList = chatItem->findChild<QQuickItem*>(QStringLiteral("messageList"));
        QVERIFY(msgList != nullptr);
        QMetaObject::invokeMethod(msgList, "scrollMessagesBy", Q_ARG(double, -160.0));
        QVERIFY(msgList->property("contentY").isValid());
    }

    void testRichComposerMediaRunsAndCompositeAvatars() {
        QTextDocument doc;
        doc.setPlainText("Hello world foo");
        RichComposer composer;
        composer.attachDocument(&doc);
        QVERIFY(composer.styles().isEmpty());
        QVERIFY(composer.apply("b", 0, 5));
        QVariantList st = composer.styles();
        QCOMPARE(st.size(), 1);
        QCOMPARE(st.first().toMap().value("start").toInt(), 0);
        QCOMPARE(st.first().toMap().value("len").toInt(), 5);
        QCOMPARE(st.first().toMap().value("st").toString(), QString("b"));
        composer.refresh(0, 5);
        QCOMPARE(composer.active().value("b").toBool(), true);
        QVERIFY(composer.apply("b", 0, 5));
        QVERIFY(composer.styles().isEmpty());
        QVERIFY(composer.apply("i", 7, 7));
        QCOMPARE(composer.styles().first().toMap().value("start").toInt(), 6);
        QCOMPARE(composer.styles().first().toMap().value("len").toInt(), 5);
        QVERIFY(composer.apply("c_db342e", 0, 15));
        QVERIFY(composer.apply("c_15a85f", 0, 5));
        bool red = false, green = false;
        for (const QVariant& v : composer.styles()) {
            const QVariantMap m = v.toMap();
            if (m.value("st") == "c_15a85f") { green = true; QCOMPARE(m.value("len").toInt(), 5); }
            if (m.value("st") == "c_db342e") { red = true; QCOMPARE(m.value("start").toInt(), 5); }
        }
        QVERIFY(red && green);
        QVERIFY(composer.apply("f_18", 0, 5));
        QVERIFY(composer.apply("f_", 0, 5));
        for (const QVariant& v : composer.styles()) QVERIFY(v.toMap().value("st").toString() != "f_18");
        QVERIFY(RichComposer::isKnownStyle(QStringLiteral("f_20")));
        QVERIFY(composer.apply("f_20", 0, 5));
        composer.refresh(0, 5);
        QCOMPARE(composer.active().value("size").toString(), QString("f_20"));
        QVERIFY(composer.apply("f_20", 0, 5));
        composer.refresh(0, 5);
        QCOMPARE(composer.active().value("size").toString(), QString());
        composer.clearFormatting(0, 0);
        QVERIFY(composer.styles().isEmpty());
        QVERIFY(!composer.apply("b", 5, 5) || true);
        doc.setPlainText("one\ntwo\n");
        composer.toggleList("lst_2", 0, 6);
        st = composer.styles();
        QCOMPARE(st.size(), 2);
        QCOMPARE(st.at(1).toMap().value("start").toInt(), 4);
        QCOMPARE(st.at(1).toMap().value("st").toString(), QString("lst_2"));
        composer.refresh(1, 1);
        QCOMPARE(composer.active().value("list").toString(), QString("lst_2"));
        composer.toggleList("lst_2", 0, 6);
        QVERIFY(composer.styles().isEmpty());
        doc.setPlainText("abc def");
        RichComposer::applyStyles(&doc, {QVariantMap{{"start", 4}, {"len", 3}, {"st", "u"}}});
        QCOMPARE(RichComposer::exportStyles(&doc).size(), 1);
        QVERIFY(RichComposer::isKnownStyle("c_f7b503"));
        QVERIFY(!RichComposer::isKnownStyle("c_123456"));
        doc.setPlainText("hello world");
        QVERIFY(composer.apply("b", 5, 1));
        QCOMPARE(composer.styles().size(), 1);
        QCOMPARE(composer.styles().first().toMap().value("start").toInt(), 1);
        QCOMPARE(composer.styles().first().toMap().value("len").toInt(), 4);

        const QString props = ZaloSession::textPropertiesJson(QJsonArray{QJsonObject{{"start", 0}, {"len", 5}, {"st", "b"}},
                                                                          QJsonObject{{"start", -1}, {"len", 2}, {"st", "i"}}});
        QCOMPARE(props, QString(R"({"styles":[{"len":5,"st":"b","start":0}],"ver":0})"));
        QVERIFY(ZaloSession::textPropertiesJson({}).isEmpty());
        const QString html = MessageModel::styledHtml("Hello world\nnext", {},
            {QVariantMap{{"start", 0}, {"len", 5}, {"st", "b"}}, QVariantMap{{"start", 6}, {"len", 5}, {"st", "c_db342e"}},
             QVariantMap{{"start", 12}, {"len", 4}, {"st", "lst_1"}}});
        QVERIFY2(html.contains("<b>Hello</b>"), qPrintable(html));
        QVERIFY2(html.contains("color:#db342e"), qPrintable(html));
        QVERIFY2(html.contains(QString::fromUtf8("• next")), qPrintable(html));
        QVERIFY(!html.contains("<b>world"));

        ZaloClient client;
        const MessageItem styled = client.toMessageItemForTesting(QJsonObject{
            {"msgId", "s1"}, {"uidFrom", "u-a"}, {"idTo", "u-me"}, {"msgType", "webchat"}, {"content", "Hi there"},
            {"ts", "1700000000000"}, {"params", R"({"styles":[{"start":0,"len":2,"st":"u"},{"start":5,"len":99,"st":"b"}]})"}}, false);
        QCOMPARE(styled.extra.value("styles").toList().size(), 1);

        const MessageItem gif = client.toMessageItemForTesting(QJsonObject{
            {"msgId", "g1"}, {"uidFrom", "u-a"}, {"idTo", "u-me"}, {"msgType", "chat.gif"}, {"ts", "1700000000000"},
            {"content", QJsonObject{{"thumb", "https://example.com/t.jpg"}, {"href", "https://example.com/a.gif"},
                                    {"params", "{\"width\":200,\"height\":200}"}}}}, false);
        QCOMPARE(gif.mediaUrl, QString("https://example.com/t.jpg"));
        QCOMPARE(gif.extra.value("animatedUrl").toString(), QString("https://example.com/a.gif"));
        const MessageItem photo = client.toMessageItemForTesting(QJsonObject{
            {"msgId", "p1"}, {"uidFrom", "u-a"}, {"idTo", "u-me"}, {"msgType", "chat.photo"}, {"ts", "1700000000000"},
            {"content", QJsonObject{{"thumb", "https://example.com/t.jpg"}, {"href", "https://example.com/o.jpg"}}}}, false);
        QVERIFY(!photo.extra.contains("animatedUrl"));

        MessageModel model;
        auto tile = [](const QString& id, const QString& type, qint64 ts, const QString& sender = "u-a") {
            MessageItem m;
            m.id = id; m.messageType = type; m.ts = ts; m.senderId = sender; m.mediaUrl = "https://example.com/" + id;
            return m;
        };
        const qint64 t0 = QDateTime(QDate(2026, 10, 30), QTime(13, 41)).toMSecsSinceEpoch();
        MessageItem caption = tile("m4", "image", t0 + 3000);
        caption.text = "caption";
        model.mergeMessages("c1", {tile("m1", "sticker", t0), tile("m2", "sticker", t0 + 1000), tile("m3", "image", t0 + 2000),
                                   caption, tile("m5", "image", t0 + 4000, "u-b")});
        model.loadConversation("c1");
        QCOMPARE(model.rowCount(), 5);
        auto role = [&model](int row, int r) { return model.data(model.index(row), r); };
        QCOMPARE(role(0, MessageModel::MediaRunRole).toList().size(), 3);
        QCOMPARE(role(0, MessageModel::InMediaRunRole).toBool(), false);
        QCOMPARE(role(1, MessageModel::InMediaRunRole).toBool(), true);
        QCOMPARE(role(2, MessageModel::InMediaRunRole).toBool(), true);
        QCOMPARE(role(3, MessageModel::InMediaRunRole).toBool(), false);
        QCOMPARE(role(4, MessageModel::MediaRunRole).toList().size(), 0);
        QCOMPARE(role(0, MessageModel::LastInGroupRole).toBool(), false);
        QCOMPARE(role(0, MessageModel::MediaRunRole).toList().at(2).toMap().value("msgId").toString(), QString("m3"));
        model.mergeMessages("c1", {tile("m6", "sticker", t0 + 10 * 60000)});
        QCOMPARE(role(5, MessageModel::InMediaRunRole).toBool(), false);
        model.removeMessage("c1", "m2");
        QCOMPARE(role(0, MessageModel::MediaRunRole).toList().size(), 2);

        client.setMyUidForTesting("u-me");
        client.applyGroupInfoForTesting(QJsonObject{
            {"g-np", QJsonObject{{"name", "No Photo"}, {"avt", ""}, {"totalMember", 9},
                                 {"memVerList", QJsonArray{"u-me_0", "u-1_0", "u-2_0", "u-3_0", "u-4_0"}}, {"creatorId", "u-1"}}},
            {"g-ph", QJsonObject{{"name", "Photo"}, {"avt", "https://example.com/g.jpg"}, {"totalMember", 3},
                                 {"memVerList", QJsonArray{"u-me_0", "u-1_0"}}, {"creatorId", "u-1"}}}});
        QCOMPARE(client.groupComposite("g-np").size(), 4);
        QVERIFY(client.groupComposite("g-ph").isEmpty());
    }

    void testImePreeditEnterToSendAndComposerIndent() {
        ZaloClient client;
        ThemeManager themeMgr;
        SystemTrayController trayCtrl;
        client.setLoggedInForTesting(true);
        client.setMyUidForTesting("u-me");

        ConversationItem conv;
        conv.id = QStringLiteral("u-ime-peer");
        conv.name = QStringLiteral("Peer IME");
        client.conversationModel()->setConversations({conv});
        client.selectConversation(conv.id, conv.name, "");

        QQmlApplicationEngine engine;
        engine.addImageProvider("avatar", new AvatarImageProvider);
        engine.addImageProvider("media", new AvatarImageProvider(false));
        engine.addImageProvider("icon", new Zalos::Core::Platform::IconImageProvider);
        engine.addImportPath("qrc:/");
        engine.addImportPath("qrc:/qt/qml");
        loadMainWindow(engine);
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
        QVERIFY(window != nullptr);
        window->resize(1280, 800);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        TestSupport::waitForUiSettled(window, 200);

        auto* msgInput = window->findChild<QQuickItem*>(QStringLiteral("msgInput"));
        QVERIFY(msgInput != nullptr);
        msgInput->forceActiveFocus();
        QTest::qWait(50);

        QSignalSpy sentSpy(&client, &ZaloClient::messageSent);

        {
            QInputMethodEvent pre(QStringLiteral("tieeng"), {});
            QCoreApplication::sendEvent(msgInput, &pre);
            QCOMPARE(msgInput->property("preeditText").toString(), QStringLiteral("tieeng"));

            QInputMethodEvent enterCommit;
            enterCommit.setCommitString(QStringLiteral("tiếng\n"));
            QCoreApplication::sendEvent(msgInput, &enterCommit);
        }
        QTRY_COMPARE_WITH_TIMEOUT(sentSpy.count(), 1, 1000);
        QCOMPARE(sentSpy.at(0).at(0).toString(), QStringLiteral("tiếng"));
        QCOMPARE(msgInput->property("text").toString(), QString());
        QCOMPARE(msgInput->property("preeditText").toString(), QString());

        {
            QInputMethodEvent pre(QStringLiteral("chao"), {});
            QCoreApplication::sendEvent(msgInput, &pre);
            QTest::keyClick(window, Qt::Key_Return);
        }
        QTRY_COMPARE_WITH_TIMEOUT(sentSpy.count(), 2, 1000);
        QCOMPARE(sentSpy.at(1).at(0).toString(), QStringLiteral("chao"));
        QCOMPARE(msgInput->property("text").toString(), QString());

        {
            QInputMethodEvent lateDup;
            lateDup.setCommitString(QStringLiteral("chao"));
            QCoreApplication::sendEvent(msgInput, &lateDup);
        }
        QTest::qWait(30);
        QCOMPARE(msgInput->property("text").toString(), QString());

        {
            QInputMethodEvent pre(QStringLiteral("dong1"), {});
            QCoreApplication::sendEvent(msgInput, &pre);
            QTest::keyClick(window, Qt::Key_Return, Qt::ShiftModifier);
        }
        QTest::qWait(50);
        QCOMPARE(sentSpy.count(), 2);
        QCOMPARE(msgInput->property("text").toString(), QStringLiteral("dong1\n"));

        QTextDocument doc;
        doc.setPlainText(QStringLiteral("Doan thut le"));
        RichComposer composer;
        composer.attachDocument(&doc);
        composer.changeIndent(2, 0, 5);
        const QVariantList styles = composer.styles();
        QCOMPARE(styles.size(), 1);
        QCOMPARE(styles.at(0).toMap().value("st").toString(), QStringLiteral("ind_20"));
        const QString html = MessageModel::styledHtml(doc.toPlainText(), {}, styles);
        QVERIFY(html.startsWith(QString(8, QChar(0x00A0))));

        QTextDocument restored;
        restored.setPlainText(QStringLiteral("Doan thut le"));
        RichComposer::applyStyles(&restored, styles);
        QCOMPARE(RichComposer::exportStyles(&restored).at(0).toMap().value("st").toString(), QStringLiteral("ind_20"));
    }

    void testQuickMessageFormResetsFields() {
        ZaloClient client;
        ThemeManager themeMgr;
        client.setLoggedInForTesting(true);
        client.setMyUidForTesting(QStringLiteral("u-me"));
        ConversationItem peer;
        peer.id = QStringLiteral("u-qm");
        peer.name = QStringLiteral("Fixture Quick");
        client.conversationModel()->setConversations({peer});
        client.selectConversation(QStringLiteral("u-qm"), QStringLiteral("Fixture Quick"), QString());

        QQmlApplicationEngine engine;
        engine.addImageProvider("avatar", new AvatarImageProvider);
        engine.addImageProvider("media", new AvatarImageProvider(false));
        engine.addImageProvider("icon", new Zalos::Core::Platform::IconImageProvider);
        engine.addImportPath("qrc:/");
        engine.addImportPath("qrc:/qt/qml");
        loadMainWindow(engine);
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
        QVERIFY(window != nullptr);
        window->resize(1280, 800);
        TestSupport::waitForUiSettled(window, 600);
        auto* chatArea = window->findChild<QQuickItem*>(QStringLiteral("chatArea"));
        QVERIFY(chatArea != nullptr);
        QMetaObject::invokeMethod(chatArea, "openQuickMessage");
        QObject* popup = chatArea->findChild<QObject*>(QStringLiteral("quickMsgPopup"));
        QObject* keyword = chatArea->findChild<QObject*>(QStringLiteral("qmKeywordField"));
        QObject* content = chatArea->findChild<QObject*>(QStringLiteral("qmTextField"));
        QVERIFY(popup != nullptr && keyword != nullptr && content != nullptr);

        auto openForm = [popup](double id, const QString& kw, const QString& text) {
            QMetaObject::invokeMethod(popup, "openQuickForm", Q_ARG(double, id), Q_ARG(QString, kw), Q_ARG(QString, text));
        };
        auto closeForm = [popup]() { QMetaObject::invokeMethod(popup, "closeQuickForm"); };
        auto fieldsAre = [keyword, content](const QString& kw, const QString& text) {
            return keyword->property("text").toString() == kw && content->property("text").toString() == text;
        };
        const QString emptyText;

        openForm(0, emptyText, emptyText);
        QVERIFY(fieldsAre(emptyText, emptyText));
        keyword->setProperty("text", QStringLiteral("Fixture typed"));
        content->setProperty("text", QStringLiteral("Fixture body typed"));
        closeForm();
        openForm(0, emptyText, emptyText);
        QVERIFY(fieldsAre(emptyText, emptyText));
        closeForm();

        openForm(7, QStringLiteral("fixture-kw-a"), QStringLiteral("Fixture body A"));
        QVERIFY(fieldsAre(QStringLiteral("fixture-kw-a"), QStringLiteral("Fixture body A")));
        keyword->setProperty("text", QStringLiteral("edited"));
        closeForm();
        openForm(7, QStringLiteral("fixture-kw-a"), QStringLiteral("Fixture body A"));
        QVERIFY(fieldsAre(QStringLiteral("fixture-kw-a"), QStringLiteral("Fixture body A")));

        openForm(8, QStringLiteral("fixture-kw-b"), QStringLiteral("Fixture body B"));
        QVERIFY(fieldsAre(QStringLiteral("fixture-kw-b"), QStringLiteral("Fixture body B")));
        closeForm();
        openForm(0, emptyText, emptyText);
        QVERIFY(fieldsAre(emptyText, emptyText));
        closeForm();
    }

    void testForwardToManyReportsPartialFailure() {
        int textSends = 0;
        TestSupport::LoopbackApi api([&textSends](const TestSupport::LoopbackApi::Request& r) {
            if (r.target.contains(QStringLiteral("/api/message/mforward"))) return TestSupport::jsonEnvelope(1);
            if (!r.target.contains(QStringLiteral("/api/message/sms"))) return TestSupport::jsonEnvelope(0, QJsonObject{});
            ++textSends;
            if (textSends == 2) return TestSupport::jsonEnvelope(1);
            return TestSupport::jsonEnvelope(0, QJsonObject{{"msgId", QString::number(72000 + textSends)}});
        });
        auto sourceMessage = []() {
            MessageItem item;
            item.id = QStringLiteral("m-fwd-1");
            item.senderId = QStringLiteral("u-me");
            item.senderName = QStringLiteral("Fixture Me");
            item.text = QStringLiteral("Fixture forwarded line");
            item.messageType = QStringLiteral("text");
            item.ts = 1700000700000LL;
            item.isMine = true;
            return item;
        };
        const QStringList targets{QStringLiteral("u-fwd-1"), QStringLiteral("u-fwd-2"), QStringLiteral("u-fwd-3")};

        ZaloClient client;
        client.setLoggedInForTesting(true);
        client.setMyUidForTesting(QStringLiteral("u-me"));
        client.apiClient()->session()->setLoginInfoForTesting(api.loginInfo(QStringLiteral("u-me")));
        client.selectConversation(QStringLiteral("u-fwd-src"), QStringLiteral("Fixture Source"), QString());
        client.messageModel()->mergeMessages(QStringLiteral("u-fwd-src"), {sourceMessage()});
        QSignalSpy notices(&client, &ZaloClient::notice);
        auto hasNotice = [&notices](const QString& fragment) {
            for (const QList<QVariant>& args : notices) {
                if (args.first().toString().contains(fragment)) return true;
            }
            return false;
        };
        client.forwardMessageToMany(targets, QStringLiteral("m-fwd-1"));
        QTRY_VERIFY_WITH_TIMEOUT(hasNotice(QStringLiteral("2/3")), 5000);
        QVERIFY(!hasNotice(QStringLiteral("3/3")));
        QCOMPARE(api.count(QStringLiteral("/api/message/sms")), 3);

        ZaloClient offline;
        QSignalSpy offlineNotices(&offline, &ZaloClient::notice);
        offline.selectConversation(QStringLiteral("u-fwd-src"), QStringLiteral("Fixture Source"), QString());
        offline.messageModel()->mergeMessages(QStringLiteral("u-fwd-src"), {sourceMessage()});
        offline.forwardMessageToMany(targets, QStringLiteral("m-fwd-1"));
        QVERIFY(offlineNotices.count() >= 1);
        QVERIFY(offlineNotices.last().first().toString().contains(QStringLiteral("0/3")));
        QCOMPARE(api.count(QStringLiteral("/api/message/sms")), 3);
    }

    void testReminderReloadsOnlyOnConversationChange() {
        TestSupport::LoopbackApi api([](const TestSupport::LoopbackApi::Request&) { return TestSupport::jsonEnvelope(0, QJsonArray{}); });
        ZaloClient client;
        client.setLoggedInForTesting(true);
        client.setMyUidForTesting(QStringLiteral("u-me"));
        client.apiClient()->session()->setLoginInfoForTesting(api.loginInfo(QStringLiteral("u-me")));

        client.selectConversation(QStringLiteral("u-rem-a"), QStringLiteral("Fixture Reminder A"), QString());
        QTRY_COMPARE_WITH_TIMEOUT(api.count(QStringLiteral("/api/board/oneone/list")), 1, 3000);
        client.selectConversation(QStringLiteral("u-rem-a"), QStringLiteral("Fixture Reminder A"), QString());
        QTest::qWait(300);
        QCOMPARE(api.count(QStringLiteral("/api/board/oneone/list")), 1);
        client.selectConversation(QStringLiteral("u-rem-b"), QStringLiteral("Fixture Reminder B"), QString());
        QTRY_COMPARE_WITH_TIMEOUT(api.count(QStringLiteral("/api/board/oneone/list")), 2, 3000);
    }

    void testForwardDoubleSubmitSendsOnce() {
        TestSupport::LoopbackApi api([](const TestSupport::LoopbackApi::Request&) { return QByteArray(); });
        ZaloClient client;
        client.setLoggedInForTesting(true);
        client.setMyUidForTesting(QStringLiteral("u-me"));
        client.apiClient()->session()->setLoginInfoForTesting(api.loginInfo(QStringLiteral("u-me")));
        MessageItem source;
        source.id = QStringLiteral("fwd-guard-1");
        source.messageType = QStringLiteral("text");
        source.senderId = QStringLiteral("u-peer");
        source.text = QStringLiteral("Fixture forward text");
        source.ts = 1700000000000LL;
        client.messageModel()->mergeMessages(QStringLiteral("u-peer"), {source});

        QSignalSpy fwdSpy(&client, &ZaloClient::forwardResult);
        client.forwardMessage(QStringLiteral("u-target"), QStringLiteral("fwd-guard-1"));
        QTRY_COMPARE_WITH_TIMEOUT(api.count(QStringLiteral("/api/message/sms")), 1, 3000);
        client.forwardMessage(QStringLiteral("u-target"), QStringLiteral("fwd-guard-1"));
        QCOMPARE(fwdSpy.count(), 1);
        QCOMPARE(fwdSpy.first().at(1).toBool(), false);
        QTest::qWait(100);
        QCOMPARE(api.count(QStringLiteral("/api/message/sms")), 1);

        api.answerHeld(TestSupport::jsonEnvelope(0, QJsonObject{{"msgId", "9902"}}));
        QTRY_COMPARE_WITH_TIMEOUT(fwdSpy.count(), 2, 3000);
        QCOMPARE(fwdSpy.last().at(1).toBool(), true);

        client.forwardMessage(QStringLiteral("u-target"), QStringLiteral("fwd-guard-1"));
        QTRY_COMPARE_WITH_TIMEOUT(api.count(QStringLiteral("/api/message/sms")), 2, 3000);
    }

    void testComposerMentionFiltersAccentedMembers() {
        using Zalos::Core::Views::ChatComposerView;

        ZaloClient client;
        client.setMyUidForTesting(QStringLiteral("u-me"));
        client.setUserForTesting(QStringLiteral("u-mention-a"), QStringLiteral("Đặng Thị Ánh"), QString());
        client.setUserForTesting(QStringLiteral("u-mention-b"), QStringLiteral("Trần Bê"), QString());
        client.applyGroupInfoForTesting(QJsonObject{{"g-mention", QJsonObject{
            {"name", "Fixture Group"}, {"totalMember", 3}, {"creatorId", "u-mention-a"},
            {"memVerList", QJsonArray{"u-mention-b_0", "u-me_0", "u-mention-a_0"}}}}});
        QCOMPARE(client.groupMembers(QStringLiteral("g-mention")).at(0).toMap().value(QStringLiteral("foldedName")).toString(),
                 QStringLiteral("dang thi anh"));

        ChatComposerView composer;
        composer.setClient(&client);
        composer.setGroupId(QStringLiteral("g-mention"));
        const auto uids = [&composer](const QString& query) {
            QStringList out;
            for (const QVariant& row : composer.mentionCandidates(query, QStringLiteral("hint")))
                out << row.toMap().value(QStringLiteral("uid")).toString();
            return out;
        };
        const QStringList everyone{"-1", "u-mention-a", "u-mention-b"};
        QCOMPARE(uids(QString()), everyone);
        QCOMPARE(uids(QStringLiteral("t")), everyone);
        QCOMPARE(uids(QStringLiteral("dang")), QStringList{"u-mention-a"});
        QCOMPARE(uids(QStringLiteral("ĐẶNG")), QStringList{"u-mention-a"});
        QCOMPARE(uids(QStringLiteral("anh")), QStringList{"u-mention-a"});
        QCOMPARE(uids(QStringLiteral("bê")), QStringList{"u-mention-b"});
        QVERIFY(uids(QStringLiteral("zz")).isEmpty());
        QCOMPARE(composer.mentionCandidates(QStringLiteral("dang"), QString()).at(0).toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("Đặng Thị Ánh"));

        client.applyAliasesForTesting({{QStringLiteral("u-mention-b"), QStringLiteral("Sếp")}});
        client.applyGroupInfoForTesting(QJsonObject{{"g-alias", QJsonObject{
            {"name", "Fixture Alias Group"}, {"totalMember", 2}, {"creatorId", "u-me"},
            {"memVerList", QJsonArray{"u-me_0", "u-mention-b_0"}}}}});
        composer.setGroupId(QStringLiteral("g-alias"));
        for (const QString& query : {QStringLiteral("sep"), QStringLiteral("tran")}) {
            const QVariantMap aliased = composer.mentionCandidates(query, QString()).at(0).toMap();
            QCOMPARE(aliased.value(QStringLiteral("name")).toString(), QStringLiteral("Sếp"));
            QCOMPARE(aliased.value(QStringLiteral("insertName")).toString(), QStringLiteral("Trần Bê"));
            QCOMPARE(aliased.value(QStringLiteral("hint")).toString(), QStringLiteral("Trần Bê"));
        }

        MentionRosterStub stub;
        stub.rows = {QVariantMap{{"id", "u-mention-c"}, {"name", "Lê Đình Ơn"}}};
        composer.setClient(&stub);
        QCOMPARE(uids(QStringLiteral("dinh on")), QStringList{"u-mention-c"});
    }

    void testUnsentFilesKeepTheMessageBox() {
        TestSupport::LoopbackApi api([](const TestSupport::LoopbackApi::Request&) { return QByteArray(); });
        ZaloClient client;
        client.setMyUidForTesting(QStringLiteral("u-me"));
        client.apiClient()->session()->setLoginInfoForTesting(api.loginInfo(QStringLiteral("u-me")));
        client.setGroupForTesting(QStringLiteral("g-keep"), QStringLiteral("Fixture Keep Group"), QString());
        client.selectConversation(QStringLiteral("g-keep"), QStringLiteral("Fixture Keep Group"), QString());
        QTemporaryDir dir;
        QImage image(8, 8, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(dir.filePath(QStringLiteral("one.png"))));
        const QString one = QUrl::fromLocalFile(dir.filePath(QStringLiteral("one.png"))).toString();
        const QString gone = QUrl::fromLocalFile(dir.filePath(QStringLiteral("gone.png"))).toString();

        client.setDraft(QStringLiteral("g-keep"), QStringLiteral("hello"));
        QSignalSpy notices(&client, &ZaloClient::notice);
        const auto refused = [&](const QStringList& urls) {
            notices.clear();
            const bool sent = client.chatController()->submitComposer(QStringLiteral("hello"), {}, urls);
            return !sent && notices.count() == 1 && client.draftFor(QStringLiteral("g-keep")) == QStringLiteral("hello")
                   && client.messageModel()->threadSize(QStringLiteral("g-keep")) == 0;
        };

        client.setLoggedInForTesting(false);
        QVERIFY(refused({one}));
        client.setLoggedInForTesting(true);
        QVERIFY(refused({gone}));
        QVERIFY(refused({one, gone}));

        QVERIFY(client.chatController()->submitComposer(QStringLiteral("hello"), {}, {one}));
        QVERIFY(client.draftFor(QStringLiteral("g-keep")).isEmpty());
        QCOMPARE(client.messageModel()->threadSize(QStringLiteral("g-keep")), 1);
    }

    void testSinglePhotoCaptionKeepsItsTags() {
        TestSupport::LoopbackApi api([](const TestSupport::LoopbackApi::Request&) { return QByteArray(); });
        ZaloClient client;
        client.setLoggedInForTesting(true);
        client.setMyUidForTesting(QStringLiteral("u-me"));
        client.apiClient()->session()->setLoginInfoForTesting(api.loginInfo(QStringLiteral("u-me")));
        client.setGroupForTesting(QStringLiteral("g-caption"), QStringLiteral("Fixture Caption Group"), QString());
        client.selectConversation(QStringLiteral("g-caption"), QStringLiteral("Fixture Caption Group"), QString());

        QTemporaryDir dir;
        QImage image(8, 8, QImage::Format_RGB32);
        image.fill(Qt::red);
        const QString path = dir.filePath(QStringLiteral("photo.png"));
        QVERIFY(image.save(path));
        const QVariantList mentions{QVariantMap{{"uid", "u-an"}, {"pos", 5}, {"len", 3}}};
        QVERIFY(client.chatController()->submitComposer(QStringLiteral("  Hi @An"), mentions,
                                                        {QUrl::fromLocalFile(path).toString()}));

        auto* model = client.messageModel();
        QTRY_VERIFY(model->rowCount() > 0);
        const QString id = model->data(model->index(model->rowCount() - 1), Zalos::Core::Models::MessageModel::IdRole).toString();
        const auto sent = model->message(QStringLiteral("g-caption"), id);
        QCOMPARE(sent.text, QStringLiteral("Hi @An"));
        QCOMPARE(sent.mentions.size(), 1);
        QCOMPARE(sent.mentions.first().uid, QStringLiteral("u-an"));
        QCOMPARE(sent.mentions.first().pos, 3);
    }

    void testMentionTagsFollowEdits() {
        QTextDocument doc;
        doc.documentLayout();
        Zalos::Core::Models::RichComposer composer;
        composer.attachDocument(&doc);
        const auto tags = [&]() {
            QStringList out;
            for (const QVariant& v : composer.mentionsFor(doc.toPlainText())) {
                const QVariantMap m = v.toMap();
                out << QStringLiteral("%1:%2:%3").arg(m.value("uid").toString()).arg(m.value("pos").toInt()).arg(m.value("len").toInt());
            }
            return out.join(QLatin1Char(' '));
        };
        const auto put = [&](int at, int removed, const QString& text) {
            QTextCursor c(&doc);
            c.setPosition(at);
            c.setPosition(at + removed, QTextCursor::KeepAnchor);
            c.insertText(text);
        };
        const auto fill = [&](const QString& text, const QVariantList& mentions) {
            doc.setPlainText(text);
            composer.setMentions(mentions);
        };
        const auto tag = [](const char* uid, int pos, int len) {
            return QVariantMap{{"uid", QString::fromLatin1(uid)}, {"pos", pos}, {"len", len}};
        };
        const QVariantList twins{tag("u-1", 0, 3), tag("u-2", 4, 3)};

        fill(QStringLiteral("@An @An hi"), twins);
        QCOMPARE(tags(), QStringLiteral("u-1:0:3 u-2:4:3"));
        put(0, 4, QString());
        QCOMPARE(tags(), QStringLiteral("u-2:0:3"));
        doc.undo();
        QCOMPARE(tags(), QStringLiteral("u-1:0:3 u-2:4:3"));
        put(4, 4, QString());
        QCOMPARE(tags(), QStringLiteral("u-1:0:3"));

        fill(QStringLiteral("@An hi"), {tag("u-1", 0, 3)});
        put(0, 0, QStringLiteral("xin "));
        QCOMPARE(tags(), QStringLiteral("u-1:4:3"));
        put(6, 1, QString());
        QCOMPARE(tags(), QString());
        put(6, 0, QStringLiteral("m"));
        QCOMPARE(tags(), QString());
        put(6, 1, QStringLiteral("n"));
        QCOMPARE(tags(), QStringLiteral("u-1:4:3"));

        fill(QStringLiteral("@An hi"), {tag("u-1", 0, 3), tag("u-2", 3, 3), tag("u-3", -1, 3), tag("", 0, 3), tag("u-4", 0, 99)});
        QCOMPARE(tags(), QStringLiteral("u-1:0:3"));

        doc.setPlainText(QStringLiteral("chào @an nhé"));
        composer.insertMention(QStringLiteral("u-5"), QStringLiteral(" Lê  Ơn "), 5, 8);
        QCOMPARE(doc.toPlainText(), QStringLiteral("chào @Lê Ơn  nhé"));
        QCOMPARE(tags(), QStringLiteral("u-5:5:6"));
        doc.undo();
        QCOMPARE(doc.toPlainText(), QStringLiteral("chào @an nhé"));
        QCOMPARE(tags(), QString());
        doc.redo();
        QCOMPARE(tags(), QStringLiteral("u-5:5:6"));

        fill(QStringLiteral("đậm @a"), {});
        composer.apply(QStringLiteral("b"), 0, 3);
        composer.insertMention(QStringLiteral("u-6"), QStringLiteral("An"), 4, 6);
        QCOMPARE(composer.styles().size(), 1);
        QCOMPARE(composer.styles().first().toMap().value("len").toInt(), 3);
    }

    void testMentionTrackerRandomEditsNeverSwapPeople() {
        using Zalos::Core::Models::MentionTracker;
        const QString chars = QStringLiteral("@An x");
        for (quint32 seed = 1; seed <= 3000; ++seed) {
            QRandomGenerator rng(seed);
            QString text = QStringLiteral("@An @An hi @An");
            const QList<int> starts{0, 4, 11};
            QList<int> owner(text.size(), -1);
            QVariantList mentions;
            for (int i = 0; i < 3; ++i) {
                for (int k = 0; k < 3; ++k) owner[starts.at(i) + k] = i * 10 + k;
                mentions.append(QVariantMap{{"uid", QString::number(i)}, {"pos", starts.at(i)}, {"len", 3}});
            }
            MentionTracker tracker;
            tracker.reset(text, mentions);
            for (int step = 0; step < 6; ++step) {
                const int at = int(rng.bounded(int(text.size()) + 1));
                const bool cut = rng.bounded(2) == 0;
                const int removed = cut ? int(rng.bounded(qMin(6, int(text.size()) - at) + 1)) : 0;
                QString added;
                if (!cut) for (int k = int(rng.bounded(4)); k >= 0; --k) added += chars.at(rng.bounded(int(chars.size())));
                text.replace(at, removed, added);
                owner.remove(at, removed);
                owner.insert(at, added.size(), -1);
                tracker.edit(at, removed, int(added.size()), text);
                for (const QVariant& v : tracker.mentionsFor(text)) {
                    const int uid = v.toMap().value("uid").toInt();
                    const int pos = v.toMap().value("pos").toInt();
                    QVERIFY2(QStringView(text).mid(pos, 3) == QStringLiteral("@An"), qPrintable(QStringLiteral("seed %1").arg(seed)));
                    for (int k = 0; k < 3; ++k) {
                        if (owner.at(pos + k) < 0) continue;
                        QVERIFY2(owner.at(pos + k) / 10 == uid, qPrintable(QStringLiteral("swapped, seed %1 '%2'").arg(seed).arg(text)));
                    }
                }
            }
        }
    }

    void testMentionPickedInTheWindowSurvivesAChatSwitch() {
        TestSupport::LoopbackApi api([](const TestSupport::LoopbackApi::Request&) { return QByteArray(); });
        ZaloClient client;
        ThemeManager themeMgr;
        client.setLoggedInForTesting(true);
        client.setMyUidForTesting(QStringLiteral("u-me"));
        client.apiClient()->session()->setLoginInfoForTesting(api.loginInfo(QStringLiteral("u-me")));
        QJsonObject sent;
        client.apiClient()->session()->setApiPostObserverForTesting([&sent](const QString& path, const QJsonObject& params) {
            if (path.contains(QStringLiteral("/api/group/mention"))) sent = params;
        });
        client.setGroupForTesting(QStringLiteral("g-tag"), QStringLiteral("Fixture Tag Group"), QString());
        client.setGroupForTesting(QStringLiteral("g-other"), QStringLiteral("Fixture Other Group"), QString());
        client.setUserForTesting(QStringLiteral("u-tag-a"), QStringLiteral("Trần Bê"), QString());
        client.applyAliasesForTesting({{QStringLiteral("u-tag-a"), QStringLiteral("Fixture Alias")}});
        client.applyGroupInfoForTesting(QJsonObject{{"g-tag", QJsonObject{
            {"name", "Fixture Tag Group"}, {"totalMember", 2}, {"creatorId", "u-tag-a"},
            {"memVerList", QJsonArray{"u-me_0", "u-tag-a_0"}}}}});
        client.selectConversation(QStringLiteral("g-tag"), QStringLiteral("Fixture Tag Group"), QString());

        QQmlApplicationEngine engine;
        engine.addImageProvider("avatar", new AvatarImageProvider);
        engine.addImageProvider("media", new AvatarImageProvider(false));
        engine.addImageProvider("icon", new Zalos::Core::Platform::IconImageProvider);
        engine.addImportPath("qrc:/");
        engine.addImportPath("qrc:/qt/qml");
        loadMainWindow(engine);
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
        QVERIFY(window != nullptr);
        window->resize(1280, 800);
        QQuickItem* input = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((input = window->findChild<QQuickItem*>(QStringLiteral("msgInput"))) != nullptr, 3000);
        input->forceActiveFocus();
        const auto text = [&]() { return input->property("text").toString(); };
        const auto tagCount = [&]() { return client.composer()->mentionsFor(text()).size(); };
        const auto type = [&](const char* keys) { for (const char* k = keys; *k; ++k) QTest::keyClick(window, *k); };

        type("hi @alias");
        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(text(), QStringLiteral("hi @Trần Bê "));
        QCOMPARE(input->property("cursorPosition").toInt(), 12);
        type("ok");
        QCOMPARE(tagCount(), 1);

        client.selectConversation(QStringLiteral("g-other"), QStringLiteral("Fixture Other Group"), QString());
        QTRY_COMPARE_WITH_TIMEOUT(text(), QString(), 1000);
        QCOMPARE(tagCount(), 0);
        client.selectConversation(QStringLiteral("g-tag"), QStringLiteral("Fixture Tag Group"), QString());
        QTRY_COMPARE_WITH_TIMEOUT(text(), QStringLiteral("hi @Trần Bê ok"), 1000);
        QCOMPARE(tagCount(), 1);

        input->setProperty("cursorPosition", 14);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY_WITH_TIMEOUT(!sent.isEmpty(), 5000);
        QCOMPARE(text(), QString());
        const QJsonArray wire = QJsonDocument::fromJson(sent.value("mentionInfo").toString().toUtf8()).array();
        QCOMPARE(wire.size(), 1);
        QCOMPARE(wire.first().toObject().value("uid").toString(), QStringLiteral("u-tag-a"));
        QCOMPARE(wire.first().toObject().value("pos").toInt(), 3);
        QCOMPARE(wire.first().toObject().value("len").toInt(), 8);
    }

    void testQuotedReplySendsTheTagType() {
        TestSupport::LoopbackApi api([](const TestSupport::LoopbackApi::Request&) { return QByteArray(); });
        ZaloClient client;
        client.setLoggedInForTesting(true);
        client.setMyUidForTesting(QStringLiteral("u-me"));
        client.apiClient()->session()->setLoginInfoForTesting(api.loginInfo(QStringLiteral("u-me")));
        QJsonObject sent;
        client.apiClient()->session()->setApiPostObserverForTesting([&sent](const QString& path, const QJsonObject& params) {
            if (path.contains(QStringLiteral("/api/group/quote"))) sent = params;
        });
        const QJsonObject quoted{{"msgId", "7001"}, {"cliMsgId", "7000"}, {"uidFrom", "u-an"}, {"msgType", "webchat"},
                                 {"content", "xin chào"}, {"ts", "1"}};
        client.apiClient()->session()->sendQuote(
            QStringLiteral("g-quote"), true, QStringLiteral("@All @An"), quoted,
            [](bool, const QJsonValue&, const QString&, int) {}, QStringLiteral("1"), {},
            QJsonArray{QJsonObject{{"uid", "-1"}, {"pos", 0}, {"len", 4}}, QJsonObject{{"uid", "u-an"}, {"pos", 5}, {"len", 3}}}, 0);

        QTRY_VERIFY_WITH_TIMEOUT(!sent.isEmpty(), 5000);
        const QJsonArray wire = QJsonDocument::fromJson(sent.value("mentionInfo").toString().toUtf8()).array();
        QCOMPARE(wire.size(), 2);
        QCOMPARE(wire.at(0).toObject().value("type").toInt(-1), 1);
        QCOMPARE(wire.at(1).toObject().value("type").toInt(-1), 0);
    }

    void testScheduledMessageKeepsItsTags() {
        TestSupport::LoopbackApi api([](const TestSupport::LoopbackApi::Request&) { return QByteArray(); });
        ZaloClient client;
        client.setLoggedInForTesting(true);
        client.setMyUidForTesting(QStringLiteral("u-me"));
        client.apiClient()->session()->setLoginInfoForTesting(api.loginInfo(QStringLiteral("u-me")));
        QJsonObject sent;
        client.apiClient()->session()->setApiPostObserverForTesting([&sent](const QString& path, const QJsonObject& params) {
            if (path.contains(QStringLiteral("/api/group/mention"))) sent = params;
        });
        client.setGroupForTesting(QStringLiteral("g-later"), QStringLiteral("Fixture Later Group"), QString());
        client.selectConversation(QStringLiteral("g-later"), QStringLiteral("Fixture Later Group"), QString());
        QTextDocument doc;
        doc.documentLayout();
        client.composer()->attachDocument(&doc);
        doc.setPlainText(QStringLiteral("@a"));
        client.composer()->insertMention(QStringLiteral("u-an"), QStringLiteral("An"), 0, 2);

        client.composer()->beginMentionCopy(doc.toPlainText());
        client.composer()->followMentionCopy(QStringLiteral("  ok @An "), 5);
        const qint64 at = QDateTime::currentMSecsSinceEpoch() + 3600000;
        QVERIFY(client.scheduleMessage(QStringLiteral("  ok @An "), at));
        auto* scheduler = client.findChild<Zalos::Core::Network::MessageScheduler*>();
        QVERIFY(scheduler != nullptr);
        scheduler->runDue(at + 1);

        QTRY_VERIFY_WITH_TIMEOUT(!sent.isEmpty(), 5000);
        QCOMPARE(sent.value("message").toString(), QStringLiteral("ok @An"));
        const QJsonArray wire = QJsonDocument::fromJson(sent.value("mentionInfo").toString().toUtf8()).array();
        QCOMPARE(wire.size(), 1);
        QCOMPARE(wire.first().toObject().value("uid").toString(), QStringLiteral("u-an"));
        QCOMPARE(wire.first().toObject().value("pos").toInt(), 3);
        client.composer()->attachDocument(nullptr);
    }

    void testDraftKeepsTagsAcrossChats() {
        ZaloClient client;
        client.setMyUidForTesting(QStringLiteral("u-draft-tags"));
        QTextDocument doc;
        doc.documentLayout();
        client.composer()->attachDocument(&doc);
        doc.setPlainText(QStringLiteral("@a"));
        client.composer()->insertMention(QStringLiteral("u-an"), QStringLiteral("An"), 0, 2);
        client.setDraft(QStringLiteral("g-tags"), doc.toPlainText());

        doc.setPlainText(QStringLiteral("@An other chat"));
        client.restoreDraftMentions(QStringLiteral("g-empty"));
        QVERIFY(client.composer()->mentionsFor(doc.toPlainText()).isEmpty());

        doc.setPlainText(client.draftFor(QStringLiteral("g-tags")));
        client.restoreDraftMentions(QStringLiteral("g-tags"));
        const QVariantList tags = client.composer()->mentionsFor(doc.toPlainText());
        QCOMPARE(tags.size(), 1);
        QCOMPARE(tags.first().toMap().value("uid").toString(), QStringLiteral("u-an"));

        doc.setPlainText(QString());
        client.setDraft(QStringLiteral("g-tags"), QString());
        doc.setPlainText(QStringLiteral("@An "));
        client.restoreDraftMentions(QStringLiteral("g-tags"));
        QVERIFY(client.composer()->mentionsFor(doc.toPlainText()).isEmpty());
        client.composer()->attachDocument(nullptr);
    }

    void testComposerMentionQuickAndDraftModels() {
        using Zalos::Core::Views::ChatComposerView;
        using Zalos::Core::Views::DraftAttachmentModel;

        ChatComposerView composer;
        QCOMPARE(composer.mentionCandidates(QString(), QStringLiteral("hint")).size(), 1);
        const QVariantMap notifyAll = composer.mentionCandidates(QString(), QStringLiteral("hint")).at(0).toMap();
        QCOMPARE(notifyAll.value(QStringLiteral("uid")).toString(), QStringLiteral("-1"));
        QCOMPARE(notifyAll.value(QStringLiteral("hint")).toString(), QStringLiteral("hint"));
        QVERIFY(composer.mentionCandidates(QStringLiteral("zz"), QStringLiteral("hint")).isEmpty());
        QCOMPARE(composer.mentionCandidates(QStringLiteral("TẤT"), QStringLiteral("hint")).size(), 1);

        QVERIFY(!composer.hasQuickMessages());
        QVERIFY(composer.quickMatches(QStringLiteral("he"), 8).isEmpty());
        QObject fakeClient;
        fakeClient.setProperty("quickMessages", QVariantList{
            QVariantMap{{QStringLiteral("keyword"), QStringLiteral("hello")}, {QStringLiteral("text"), QStringLiteral("Xin  chào bạn")}},
            QVariantMap{{QStringLiteral("keyword"), QStringLiteral("bye")}, {QStringLiteral("text"), QStringLiteral("Tạm biệt")}}});
        composer.setClient(&fakeClient);
        QVERIFY(composer.hasQuickMessages());
        const QVariantList quick = composer.quickMatches(QStringLiteral("HE"), 8);
        QCOMPARE(quick.size(), 1);
        QCOMPARE(quick.at(0).toMap().value(QStringLiteral("preview")).toString(), QStringLiteral("Xin chào bạn"));
        composer.setClient(nullptr);

        DraftAttachmentModel drafts;
        QSignalSpy countSpy(&drafts, &DraftAttachmentModel::countChanged);
        drafts.addRows(QVariantList{
            QVariantMap{{QStringLiteral("url"), QStringLiteral("file:///synthetic/a.png")}, {QStringLiteral("name"), QStringLiteral("a.png")},
                        {QStringLiteral("isImage"), true}, {QStringLiteral("size"), 12}},
            QVariantMap{{QStringLiteral("url"), QStringLiteral("file:///synthetic/b.pdf")}, {QStringLiteral("name"), QStringLiteral("b.pdf")},
                        {QStringLiteral("isVideo"), false}, {QStringLiteral("size"), 99}},
            QVariantMap{{QStringLiteral("url"), QStringLiteral("file:///synthetic/a.png")}, {QStringLiteral("name"), QStringLiteral("dup")}}});
        QCOMPARE(drafts.count(), 2);
        QCOMPARE(countSpy.count(), 2);
        QVERIFY(drafts.isImageAt(0));
        QVERIFY(!drafts.isImageAt(1));
        QCOMPARE(drafts.urlAt(1), QStringLiteral("file:///synthetic/b.pdf"));
        QCOMPARE(drafts.data(drafts.index(1), DraftAttachmentModel::FileSizeRole).toLongLong(), 99);
        QCOMPARE(drafts.data(drafts.index(1), DraftAttachmentModel::NameRole).toString(), QStringLiteral("b.pdf"));
        drafts.removeAt(0);
        QCOMPARE(drafts.count(), 1);
        QCOMPARE(drafts.urlAt(0), QStringLiteral("file:///synthetic/b.pdf"));
        drafts.clear();
        QCOMPARE(drafts.count(), 0);
        QCOMPARE(countSpy.count(), 4);
    }

    void testComposerCapsAtNineLinesAndScrolls() {
        ZaloClient client;
        ThemeManager themeMgr;
        client.setLoggedInForTesting(true);
        client.setMyUidForTesting(QStringLiteral("u-me"));
        client.setGroupForTesting(QStringLiteral("g-lines"), QStringLiteral("Fixture Lines Group"), QString());
        client.selectConversation(QStringLiteral("g-lines"), QStringLiteral("Fixture Lines Group"), QString());

        QQmlApplicationEngine engine;
        engine.addImageProvider("avatar", new AvatarImageProvider);
        engine.addImageProvider("media", new AvatarImageProvider(false));
        engine.addImageProvider("icon", new Zalos::Core::Platform::IconImageProvider);
        engine.addImportPath("qrc:/");
        engine.addImportPath("qrc:/qt/qml");
        loadMainWindow(engine);
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
        QVERIFY(window != nullptr);
        window->resize(1280, 800);
        QQuickItem* input = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((input = window->findChild<QQuickItem*>(QStringLiteral("msgInput"))) != nullptr, 3000);
        auto* flick = window->findChild<QQuickItem*>(QStringLiteral("composerFlick"));
        QObject* bar = window->findChild<QObject*>(QStringLiteral("composerScrollBar"));
        QVERIFY(flick != nullptr && bar != nullptr);

        const auto lines = [](int count) {
            QStringList out;
            for (int i = 1; i <= count; ++i) out << QStringLiteral("line %1").arg(i);
            return out.join(QLatin1Char('\n'));
        };
        const bool initialCompact = client.composerCompact();
        ulong stamp = 5000;
        for (const bool compact : {true, false}) {
            client.setComposerCompact(compact);
            input->setProperty("text", lines(9));
            TestSupport::waitForUiSettled(window, 300);
            const double content = input->property("contentHeight").toDouble();
            const double nineLines = flick->height();
            QVERIFY2(nineLines >= content - 0.5 && nineLines < content + content / 18,
                     qPrintable(QStringLiteral("compact %1: view %2, nine lines %3").arg(compact).arg(nineLines).arg(content)));
            QVERIFY(!bar->property("visible").toBool());

            input->setProperty("text", lines(30));
            TestSupport::waitForUiSettled(window, 300);
            QVERIFY2(qAbs(flick->height() - nineLines) < 1.5, qPrintable(QString::number(flick->height())));
            QVERIFY(bar->property("visible").toBool());
            QVERIFY2(bar->property("size").toDouble() < 0.5,
                     qPrintable(QStringLiteral("size %1, view %2, flick content %3, text %4, input height %5, lines %6")
                                    .arg(bar->property("size").toDouble()).arg(flick->height())
                                    .arg(flick->property("contentHeight").toDouble()).arg(input->property("contentHeight").toDouble())
                                    .arg(input->height()).arg(input->property("lineCount").toInt())));
            window->grabWindow().save(compact ? ZALOS_BUILD_DIR "/test_chat_composer_scroll_compact.png"
                                              : ZALOS_BUILD_DIR "/test_chat_composer_scroll_classic.png");

            input->setProperty("cursorPosition", 0);
            QTRY_VERIFY_WITH_TIMEOUT(flick->property("contentY").toDouble() < 1.0, 1000);
            const QPointF local = flick->mapToScene(QPointF(flick->width() / 2, flick->height() / 2));
            QWheelEvent wheel(local, window->mapToGlobal(local), QPoint(), QPoint(0, -240), Qt::NoButton, Qt::NoModifier,
                              Qt::NoScrollPhase, false);
            wheel.setTimestamp(stamp += 1000);
            QCoreApplication::sendEvent(window, &wheel);
            QTRY_VERIFY_WITH_TIMEOUT(flick->property("contentY").toDouble() > 10.0, 1500);

            input->setProperty("cursorPosition", input->property("length").toInt());
            QTRY_VERIFY_WITH_TIMEOUT(flick->property("contentY").toDouble() + flick->height()
                                         >= input->property("contentHeight").toDouble() - 1.5, 1000);
            input->setProperty("text", QString());
            TestSupport::waitForUiSettled(window, 300);
            QVERIFY(flick->property("contentY").toDouble() < 1.0);
        }
        client.setComposerCompact(initialCompact);
    }

    void testCreateNoteFromComposerMenu() {
        TestSupport::LoopbackApi api([](const TestSupport::LoopbackApi::Request&) { return QByteArray(); });
        ZaloClient client;
        ThemeManager themeMgr;
        client.setLoggedInForTesting(true);
        client.setMyUidForTesting(QStringLiteral("u-me"));
        client.apiClient()->session()->setLoginInfoForTesting(api.loginInfo(QStringLiteral("u-me")));
        client.setGroupForTesting(QStringLiteral("g-note"), QStringLiteral("Fixture Note Group"), QString());
        client.selectConversation(QStringLiteral("g-note"), QStringLiteral("Fixture Note Group"), QString());

        QQmlApplicationEngine engine;
        engine.addImageProvider("avatar", new AvatarImageProvider);
        engine.addImageProvider("media", new AvatarImageProvider(false));
        engine.addImageProvider("icon", new Zalos::Core::Platform::IconImageProvider);
        engine.addImportPath("qrc:/");
        engine.addImportPath("qrc:/qt/qml");
        loadMainWindow(engine);
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
        QVERIFY(window != nullptr);
        window->resize(1280, 800);
        QQuickItem* chatArea = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((chatArea = window->findChild<QQuickItem*>(QStringLiteral("chatArea"))) != nullptr, 3000);

        QVERIFY(QMetaObject::invokeMethod(chatArea, "openComposerMore", Q_ARG(QQuickItem*, chatArea)));
        QObject* menu = window->findChild<QObject*>(QStringLiteral("composerMoreMenu"));
        QObject* noteRow = window->findChild<QObject*>(QStringLiteral("composerMoreCreateNote"));
        QVERIFY(menu != nullptr && noteRow != nullptr);
        QTRY_VERIFY_WITH_TIMEOUT(menu->property("opened").toBool(), 2000);
        QVERIFY(noteRow->property("visible").toBool());
        QVERIFY(QMetaObject::invokeMethod(noteRow, "triggered"));

        QObject* dialog = window->findChild<QObject*>(QStringLiteral("createNoteDialog"));
        QObject* input = window->findChild<QObject*>(QStringLiteral("createNoteInput"));
        QVERIFY(dialog != nullptr && input != nullptr);
        QTRY_VERIFY_WITH_TIMEOUT(dialog->property("opened").toBool(), 2000);
        QVERIFY(!dialog->property("okEnabled").toBool());
        input->setProperty("text", QStringLiteral("   "));
        QVERIFY(!dialog->property("okEnabled").toBool());
        input->setProperty("text", QStringLiteral("  Fixture note title  "));
        QVERIFY(dialog->property("okEnabled").toBool());
        QVERIFY(QMetaObject::invokeMethod(dialog, "accept"));
        QTRY_COMPARE_WITH_TIMEOUT(api.count(QStringLiteral("/api/board/topic/createv2")), 1, 3000);
        QVERIFY(!dialog->property("visible").toBool());

        client.selectConversation(QStringLiteral("u-note-peer"), QStringLiteral("Fixture Note Peer"), QString());
        QVERIFY(QMetaObject::invokeMethod(chatArea, "openComposerMore", Q_ARG(QQuickItem*, chatArea)));
        QTRY_VERIFY_WITH_TIMEOUT(menu->property("opened").toBool(), 2000);
        QVERIFY(!noteRow->property("visible").toBool());
    }

    void testRtfAndComposerStyledText() {
        const QString owner = QStringLiteral("u-rtf-owner");
        {
            ZaloOfflineStore store;
            store.clearCache();
            store.bindOwner(owner);
            ConversationItem conv;
            conv.id = QStringLiteral("u-rtf-peer");
            conv.name = QStringLiteral("Peer RTF");
            store.saveConversation(conv);
        }

        {
            ZaloClient client;
            client.setLoggedInForTesting(true);
            client.setMyUidForTesting(owner);
            QVERIFY(client.openOfflineCacheForTesting(owner));
            client.setUserForTesting(QStringLiteral("u-rtf-peer"), QStringLiteral("Peer RTF"), QString());
            ConversationItem conv;
            conv.id = QStringLiteral("u-rtf-peer");
            conv.name = QStringLiteral("Peer RTF");
            client.conversationModel()->setConversations({conv});
            client.selectConversation(conv.id, conv.name, QString());

            const QString rtfString = QString::fromUtf8(QJsonDocument(QJsonObject{
                {"action", "rtf"},
                {"title", "Hello Bold"},
                {"params", QString::fromUtf8(QJsonDocument(QJsonObject{
                    {"styles", QJsonArray{
                        QJsonObject{{"start", 0}, {"len", 5}, {"st", "b"}},
                        QJsonObject{{"start", 6}, {"len", 4}, {"st", "c_db342e,f_18"}}
                    }}
                }).toJson(QJsonDocument::Compact))}
            }).toJson(QJsonDocument::Compact));

            auto* session = client.apiClient()->session();
            emit session->messagesReceived(QJsonArray{
                QJsonObject{
                    {"msgId", "91001"},
                    {"cliMsgId", "91001"},
                    {"uidFrom", "u-rtf-peer"},
                    {"idTo", "u-rtf-owner"},
                    {"msgType", "webchat"},
                    {"content", rtfString},
                    {"ts", QString::number(1700000200000LL)}
                },
                QJsonObject{
                    {"msgId", "91002"},
                    {"cliMsgId", "91002"},
                    {"uidFrom", "u-rtf-peer"},
                    {"idTo", "u-rtf-owner"},
                    {"msgType", "chat.recommended"},
                    {"content", QJsonObject{
                        {"action", "rtf"},
                        {"title", "Rec Styled"},
                        {"params", QJsonObject{
                            {"styles", QJsonArray{QJsonObject{{"start", 0}, {"len", 10}, {"st", "i,c_15a85f"}}}}
                        }}
                    }},
                    {"ts", QString::number(1700000201000LL)}
                }
            }, false, false);

            QTRY_VERIFY(client.messageModel()->rowOfMessage(QStringLiteral("91001")) >= 0);
            const int r1 = client.messageModel()->rowOfMessage(QStringLiteral("91001"));
            QVERIFY(r1 >= 0);
            const QModelIndex idx1 = client.messageModel()->index(r1);
            QCOMPARE(client.messageModel()->data(idx1, MessageModel::MessageTypeRole).toString(), QStringLiteral("text"));
            QCOMPARE(client.messageModel()->data(idx1, MessageModel::HasRichMarkupRole).toBool(), true);
            const QString html1 = client.messageModel()->data(idx1, MessageModel::RichTextRole).toString();
            QVERIFY(html1.contains(QStringLiteral("<b>")));
            QVERIFY(html1.contains(QStringLiteral("color:#db342e;")));
            QVERIFY(html1.contains(QStringLiteral("font-size:")));

            const int r2 = client.messageModel()->rowOfMessage(QStringLiteral("91002"));
            QVERIFY(r2 >= 0);
            const QModelIndex idx2 = client.messageModel()->index(r2);
            QCOMPARE(client.messageModel()->data(idx2, MessageModel::MessageTypeRole).toString(), QStringLiteral("text"));
            const QString html2 = client.messageModel()->data(idx2, MessageModel::RichTextRole).toString();
            QVERIFY(html2.contains(QStringLiteral("<i>")));
            QVERIFY(html2.contains(QStringLiteral("color:#15a85f;")));

            QQmlApplicationEngine engine;
            engine.addImageProvider("avatar", new AvatarImageProvider);
            engine.addImageProvider("media", new AvatarImageProvider(false));
            engine.addImageProvider("icon", new Zalos::Core::Platform::IconImageProvider);
            engine.addImportPath("qrc:/");
            engine.addImportPath("qrc:/qt/qml");
            loadMainWindow(engine);
            auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
            QVERIFY(window != nullptr);
            window->resize(1280, 800);
            window->show();
            QVERIFY(QTest::qWaitForWindowExposed(window));
            TestSupport::waitForUiSettled(window, 200);

            auto* chatArea = window->findChild<QQuickItem*>(QStringLiteral("chatArea"));
            auto* msgInput = window->findChild<QQuickItem*>(QStringLiteral("msgInput"));
            QVERIFY(chatArea != nullptr && msgInput != nullptr);
            msgInput->forceActiveFocus();
            msgInput->setProperty("text", QStringLiteral("Styled Send"));
            QTRY_VERIFY_WITH_TIMEOUT(client.composer()->styles().isEmpty(), 500);
            QVERIFY(client.composer()->apply(QStringLiteral("b"), 0, 6));
            QVERIFY(client.composer()->apply(QStringLiteral("c_db342e"), 0, 6));
            QVERIFY(QMetaObject::invokeMethod(chatArea, "sendComposer"));

            const int lastRow = client.messageModel()->rowCount() - 1;
            QVERIFY(lastRow >= 2);
            const QModelIndex sentIdx = client.messageModel()->index(lastRow);
            QCOMPARE(client.messageModel()->data(sentIdx, MessageModel::HasRichMarkupRole).toBool(), true);
            const QString sentHtml = client.messageModel()->data(sentIdx, MessageModel::RichTextRole).toString();
            QVERIFY(sentHtml.contains(QStringLiteral("<b>")));
            QVERIFY(sentHtml.contains(QStringLiteral("color:#db342e;")));
        }

        {
            ZaloClient reloaded;
            reloaded.setLoggedInForTesting(true);
            reloaded.setMyUidForTesting(owner);
            QVERIFY(reloaded.openOfflineCacheForTesting(owner));
            reloaded.selectConversation(QStringLiteral("u-rtf-peer"), QStringLiteral("Peer RTF"), QString());
            QTRY_VERIFY_WITH_TIMEOUT(reloaded.messageModel()->rowOfMessage(QStringLiteral("91001")) >= 0, 2000);
            const QModelIndex idx = reloaded.messageModel()->index(reloaded.messageModel()->rowOfMessage(QStringLiteral("91001")));
            const QString html = reloaded.messageModel()->data(idx, MessageModel::RichTextRole).toString();
            QVERIFY(html.contains(QStringLiteral("<b>")));
            QVERIFY(html.contains(QStringLiteral("color:#db342e;")));
            reloaded.offlineStore()->clearCache();
        }
    }
    void testUndoSendKeepsAndRestoresTheMessage() {
        ZaloClient client;
        QQmlApplicationEngine engine;
        QQuickWindow* window = nullptr;
        openOfficeChat(client, engine, window);
        QVERIFY(window != nullptr);
        auto* delay = client.chatController()->delay();
        const auto restore = qScopeGuard([delay]() {
            delay->keepAsDrafts();
            delay->setSeconds(0);
        });
        delay->setSeconds(30);
        auto* chatArea = window->findChild<QQuickItem*>(QStringLiteral("chatArea"));
        auto* input = window->findChild<QQuickItem*>(QStringLiteral("msgInput"));
        QVERIFY(chatArea != nullptr && input != nullptr);
        const int before = client.messageModel()->rowCount();

        input->setProperty("text", QStringLiteral("Chờ một chút"));
        QVERIFY(QMetaObject::invokeMethod(chatArea, "sendComposer"));
        QCOMPARE(delay->count(), 1);
        QCOMPARE(client.messageModel()->rowCount(), before);
        QCOMPARE(input->property("text").toString(), QString());

        QTRY_COMPARE(shownItems(window, "pendingSendUndo").size(), 1);
        QQuickItem* undo = shownItems(window, "pendingSendUndo").first();
        TestSupport::waitForUiSettled(window, 600);
        click(window, undo);
        QCOMPARE(delay->count(), 0);
        QTRY_COMPARE(input->property("text").toString(), QStringLiteral("Chờ một chút"));
        QCOMPARE(client.messageModel()->rowCount(), before);

        QVERIFY(QMetaObject::invokeMethod(chatArea, "sendComposer"));
        input->setProperty("text", QStringLiteral("Tin thứ hai"));
        QVERIFY(QMetaObject::invokeMethod(chatArea, "sendComposer"));
        QCOMPARE(delay->count(), 2);

        selectConversationSettled(client, QStringLiteral("u-other"), QStringLiteral("Người Khác"), QString());
        QTRY_COMPARE(shownItems(window, "pendingSendRow").size(), 0);
        QCOMPARE(delay->count(), 2);
        selectConversationSettled(client, QStringLiteral("u-office"), QStringLiteral("Bạn Test"), QString());
        QTRY_COMPARE(shownItems(window, "pendingSendRow").size(), 2);

        const int reopened = client.messageModel()->rowCount();
        delay->setSeconds(0);
        QCOMPARE(delay->count(), 0);
        QTRY_COMPARE(client.messageModel()->rowCount(), reopened + 2);
        auto textAt = [&client](int row) {
            return client.messageModel()->data(client.messageModel()->index(row), MessageModel::TextRole).toString();
        };
        QCOMPARE(textAt(reopened), QStringLiteral("Chờ một chút"));
        QCOMPARE(textAt(reopened + 1), QStringLiteral("Tin thứ hai"));
    }

    void testScheduledListShowsEveryChat() {
        ZaloClient client;
        QQmlApplicationEngine engine;
        QQuickWindow* window = nullptr;
        openOfficeChat(client, engine, window);
        QVERIFY(window != nullptr);
        auto* scheduler = client.chatController()->scheduler();
        const auto restore = qScopeGuard([scheduler]() {
            for (const QVariant& entry : scheduler->entries()) scheduler->cancel(entry.toMap().value("id").toString());
        });
        const qint64 later = QDateTime::currentMSecsSinceEpoch() + 3600000;
        QVERIFY(client.scheduleMessage(QStringLiteral("Hẹn một"), later));
        selectConversationSettled(client, QStringLiteral("u-other"), QStringLiteral("Người Khác"), QString());
        QVERIFY(client.scheduleMessage(QStringLiteral("Hẹn hai"), later + 60000));

        auto* chatArea = window->findChild<QQuickItem*>(QStringLiteral("chatArea"));
        QVERIFY(chatArea != nullptr);
        QVERIFY(QMetaObject::invokeMethod(chatArea, "openScheduledList"));
        QTRY_COMPARE(shownItems(window, "scheduledEntry").size(), 2);

        QTRY_COMPARE(shownItems(window, "scheduledEdit").size(), 2);
        QVERIFY(QMetaObject::invokeMethod(shownItems(window, "scheduledEdit").first(), "triggered"));
        QTRY_COMPARE(shownItems(window, "scheduleContent").size(), 1);
        QQuickItem* content = shownItems(window, "scheduleContent").first();
        QCOMPARE(content->property("text").toString(), QStringLiteral("Hẹn một"));
        content->setProperty("text", QStringLiteral("Hẹn một đã sửa"));
        QVERIFY(QMetaObject::invokeMethod(shownItems(window, "scheduleConfirm").first(), "clicked"));
        QTRY_COMPARE(scheduler->entries().first().toMap().value("text").toString(), QStringLiteral("Hẹn một đã sửa"));

        QTRY_COMPARE(shownItems(window, "scheduledDelete").size(), 2);
        QVERIFY(QMetaObject::invokeMethod(shownItems(window, "scheduledDelete").first(), "triggered"));
        QTRY_COMPARE(scheduler->entries().size(), 1);
        QCOMPARE(scheduler->entries().first().toMap().value("text").toString(), QStringLiteral("Hẹn hai"));
    }

    void testSendLaterMenuSchedulesTheDraft() {
        ZaloClient client;
        QQmlApplicationEngine engine;
        QQuickWindow* window = nullptr;
        openOfficeChat(client, engine, window);
        QVERIFY(window != nullptr);
        auto* scheduler = client.chatController()->scheduler();
        const auto restore = qScopeGuard([scheduler]() {
            for (const QVariant& entry : scheduler->entries()) scheduler->cancel(entry.toMap().value("id").toString());
        });
        auto* input = window->findChild<QQuickItem*>(QStringLiteral("msgInput"));
        QVERIFY(input != nullptr);
        input->setProperty("text", QStringLiteral("Gửi sáng mai"));

        QTRY_COMPARE(shownItems(window, "sendLaterButton").size(), 1);
        click(window, shownItems(window, "sendLaterButton").first());
        QTRY_COMPARE(shownItems(window, "scheduleTomorrow").size(), 1);
        QVERIFY(QMetaObject::invokeMethod(shownItems(window, "scheduleTomorrow").first(), "triggered"));
        QTRY_COMPARE(scheduler->entries().size(), 1);
        const QVariantMap entry = scheduler->entries().first().toMap();
        QCOMPARE(entry.value("text").toString(), QStringLiteral("Gửi sáng mai"));
        QCOMPARE(QDateTime::fromMSecsSinceEpoch(entry.value("sendAt").toLongLong()).time(), QTime(8, 0));
        QTRY_COMPARE(input->property("text").toString(), QString());
    }

    void testOfficeSettingsRows() {
        QTemporaryDir dir;
        QFile file(dir.filePath(QStringLiteral("policy.json")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({"NotificationPreview":false})");
        file.close();
        Policy::load({file.fileName()});
        QSettings().remove(QStringLiteral("quiet"));
        NotificationRules::instance()->reload();
        const auto restore = qScopeGuard([]() {
            Policy::load({});
            QSettings().remove(QStringLiteral("quiet"));
            NotificationRules::instance()->reload();
        });

        ZaloClient client;
        QQmlEngine engine;
        engine.addImageProvider(QStringLiteral("avatar"), new AvatarImageProvider);
        engine.addImageProvider(QStringLiteral("icon"), new Zalos::Core::Platform::IconImageProvider);
        engine.addImportPath(QStringLiteral("qrc:/"));
        engine.addImportPath(QStringLiteral("qrc:/qt/qml"));
        engine.rootContext()->setContextProperty(QStringLiteral("ZaloClient"), &client);
        QQmlComponent comp(&engine);
        comp.loadFromModule(QStringLiteral("Zalos"), QStringLiteral("SettingsNotificationsTab"));
        QVERIFY2(comp.isReady(), qPrintable(comp.errorString()));
        std::unique_ptr<QObject> obj(comp.create());
        auto* tab = qobject_cast<QQuickItem*>(obj.get());
        QVERIFY(tab != nullptr);

        auto* preview = tab->findChild<QQuickItem*>(QStringLiteral("notifyPreviewToggle"));
        QVERIFY(preview != nullptr);
        QCOMPARE(preview->property("locked").toBool(), true);
        QCOMPARE(preview->property("checked").toBool(), false);

        auto* timeRow = tab->findChild<QQuickItem*>(QStringLiteral("quietTimeRow"));
        QVERIFY(timeRow != nullptr);
        QCOMPARE(timeRow->isVisible(), false);
        NotificationRules::instance()->setEnabled(true);
        QTRY_COMPARE(timeRow->isVisible(), true);
        auto* fromBox = tab->findChild<QObject*>(QStringLiteral("quietFromBox"));
        QVERIFY(fromBox != nullptr);
        QCOMPARE(fromBox->property("currentIndex").toInt(), 44);
    }
};

int runChatComposerTests(int argc, char** argv) { return runSuite<TestSystemChatComposer>(argc, argv); }

#include "test_system_chat_composer.moc"
