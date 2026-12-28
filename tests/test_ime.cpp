#include "ime_replay.h"
#include "test_system_chat_support.h"
#include "core/platform/input_method_control.h"

#ifdef Q_OS_WIN
#include <private/qinputmethod_p.h>
#include <qpa/qplatforminputcontext.h>
#endif

#include <cstring>

using namespace ImeReplay;

namespace {

constexpr int kEightPerSecond = 125;
constexpr int kPacedWords = 5;

const QString kGroup = QStringLiteral("g-ime");
const QString kPeer = QStringLiteral("u-ime-peer");

QString textOf(QQuickItem* field) {
    return field->property("text").toString();
}

#ifdef Q_OS_WIN
class WindowsInputContextDouble : public QPlatformInputContext {
public:
    explicit WindowsInputContextDouble() { QInputMethodPrivate::get(QGuiApplication::inputMethod())->testContext = this; }
    ~WindowsInputContextDouble() override { QInputMethodPrivate::get(QGuiApplication::inputMethod())->testContext = nullptr; }

    void compose(QQuickItem* item, const QString& text) {
        m_target = item;
        m_composition = text;
        QInputMethodEvent preedit(text, {});
        QCoreApplication::sendEvent(item, &preedit);
    }

    bool isValid() const override { return true; }
    void reset() override {
        if (m_composition.isEmpty() || !m_target) return;
        QInputMethodEvent commit;
        commit.setCommitString(std::exchange(m_composition, QString()));
        QCoreApplication::sendEvent(m_target, &commit);
    }

private:
    QPointer<QQuickItem> m_target;
    QString m_composition;
};
#endif

}

class TestIme : public QObject {
    Q_OBJECT

    std::unique_ptr<ZaloClient> m_client;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QQuickWindow* m_window{nullptr};

    QQuickItem* named(const QString& name) {
        QQuickItem* item = nullptr;
        if (!QTest::qWaitFor([&]() { return (item = m_window->findChild<QQuickItem*>(name)) != nullptr
                                             || (item = findVisible(m_window->contentItem(), name)) != nullptr; }, 5000))
            qWarning("no item %s", qPrintable(name));
        return item;
    }

    QQuickItem* field(const QString& which) {
        if (which == QLatin1String("composer")) return named(QStringLiteral("msgInput"));
        if (which == QLatin1String("sidebarSearch")) {
            QQuickItem* box = named(QStringLiteral("sidebarSearchInput"));
            return box ? box->property("input").value<QQuickItem*>() : nullptr;
        }
        if (which == QLatin1String("inChatSearch")) {
            QQuickItem* area = named(QStringLiteral("msgInput"));
            while (area && area->metaObject()->indexOfMethod("openSearch()") < 0) area = area->parentItem();
            if (!area || !QMetaObject::invokeMethod(area, "openSearch")) return nullptr;
            return named(QStringLiteral("inChatSearchInput"));
        }
        if (which == QLatin1String("pollQuestion") || which == QLatin1String("pollOption")) {
            m_client->ui()->setShowCreatePollModal(true);
            return named(which == QLatin1String("pollQuestion") ? QStringLiteral("pollQuestionInput")
                                                                 : QStringLiteral("pollOptionInput0"));
        }
        m_client->ui()->openBankAccounts(QStringLiteral("-"));
        return named(QStringLiteral("bankHolderInput"));
    }

    void focus(QQuickItem* item) {
        QVERIFY(item != nullptr);
        QTRY_VERIFY(item->isVisible());
        item->forceActiveFocus();
        QTest::qWait(30);
    }

    void type(const Typing& typing, int msPerKey = 0) {
        QVERIFY(replay(m_window, typing, msPerKey));
    }

    void shortcut(int key, const QString& text, Qt::KeyboardModifiers modifiers) {
        sendQtKey(m_window, key, text, modifiers);
    }

    void compose(QQuickItem* item, const Word& word) {
        const QStringList screens = QString::fromUtf16(word.telexScreen).split(QLatin1Char(' '));
        for (const QString& screen : screens) {
            QInputMethodEvent preedit(screen, {});
            QCoreApplication::sendEvent(item, &preedit);
        }
        QInputMethodEvent commit;
        commit.setCommitString(screens.last());
        QCoreApplication::sendEvent(item, &commit);
    }

private slots:
    void initTestCase() { systemTestSetup(); }
    void cleanupTestCase() { systemTestTeardown(); }

    void init() {
        systemTestPerTest();
        m_client = std::make_unique<ZaloClient>();
        m_client->setLoggedInForTesting(true);
        m_client->setMyUidForTesting(QStringLiteral("u-me"));
        ConversationItem group;
        group.id = kGroup;
        group.name = QStringLiteral("Fixture IME Group");
        group.isGroup = true;
        ConversationItem peer;
        peer.id = kPeer;
        peer.name = QStringLiteral("Fixture IME Peer");
        m_client->conversationModel()->setConversations({group, peer});
        m_client->setGroupForTesting(kGroup, group.name, QString());
        m_client->selectConversation(kGroup, group.name, QString());
        m_client->setDraft(kGroup, QString());
        m_client->setDraft(kPeer, QString());

        m_engine = std::make_unique<QQmlApplicationEngine>();
        m_engine->addImageProvider("avatar", new AvatarImageProvider);
        m_engine->addImageProvider("media", new AvatarImageProvider(false));
        m_engine->addImageProvider("icon", new Zalos::Core::Platform::IconImageProvider);
        m_engine->addImportPath("qrc:/");
        m_engine->addImportPath("qrc:/qt/qml");
        m_engine->rootContext()->setContextProperty(QStringLiteral("ZaloClient"), m_client.get());
        loadMainWindow(*m_engine);
        m_window = qobject_cast<QQuickWindow*>(m_engine->rootObjects().value(0));
        QVERIFY(m_window != nullptr);
        m_window->resize(1280, 800);
        if (delivery == Delivery::WindowMessages) m_window->setFlag(Qt::WindowDoesNotAcceptFocus);
        m_window->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_window));
        if (delivery != Delivery::WindowMessages) m_window->requestActivate();
        TestSupport::waitForUiSettled(m_window, 200);
    }

    void cleanup() {
        m_engine.reset();
        m_client.reset();
        m_window = nullptr;
    }

    void testWordTableScreensEndAtWord() {
        for (const Word& word : kWords) {
            QCOMPARE(QString::fromUtf16(word.telexScreen).split(QLatin1Char(' ')).last(), QString::fromUtf16(word.text));
            QCOMPARE(QString::fromUtf16(word.vniScreen).split(QLatin1Char(' ')).last(), QString::fromUtf16(word.text));
            QCOMPARE(QString::fromUtf16(word.telexScreen).split(QLatin1Char(' ')).size(), qsizetype(strlen(word.telex)));
            QCOMPARE(QString::fromUtf16(word.vniScreen).split(QLatin1Char(' ')).size(), qsizetype(strlen(word.vni)));
        }
    }

    void testKeySequences_data() {
        QTest::addColumn<QString>("target");
        QTest::addColumn<int>("method");
        QTest::addColumn<int>("words");
        QTest::addColumn<int>("msPerKey");
        QTest::addColumn<bool>("suggestionFix");
        for (const char* target : {"composer", "sidebarSearch", "inChatSearch", "pollQuestion", "pollOption", "bankHolder"}) {
            for (const Method method : {Method::Telex, Method::Vni}) {
                const QByteArray row = QByteArray(target) + (method == Method::Telex ? " telex" : " vni");
                const int words = qstrcmp(target, "pollOption") == 0 ? 20 : kWordCount;
                QTest::addRow("%s burst", row.constData()) << QString::fromLatin1(target) << int(method) << words << 0 << false;
                QTest::addRow("%s burst suggestion-fix", row.constData())
                    << QString::fromLatin1(target) << int(method) << words << 0 << true;
                QTest::addRow("%s 8cps", row.constData())
                    << QString::fromLatin1(target) << int(method) << kPacedWords << kEightPerSecond << false;
            }
        }
    }

    void testKeySequences() {
        QFETCH(QString, target);
        QFETCH(int, method);
        QFETCH(int, words);
        QFETCH(int, msPerKey);
        QFETCH(bool, suggestionFix);
        QQuickItem* input = field(target);
        focus(input);
        type(typeSentence(Method(method), words, suggestionFix), msPerKey);
        QTRY_COMPARE(textOf(input), sentence(words));
        QTest::qWait(500);
        QCOMPARE(textOf(input), sentence(words));
    }

    void testMentionPopupOpenWhileTyping_data() { methods(); }
    void testMentionPopupOpenWhileTyping() {
        QFETCH(int, method);
        QQuickItem* input = field(QStringLiteral("composer"));
        focus(input);
        const Word tat{u"Tất", "Taats", u"T Ta Tâ Tât Tất", "Ta6t1", u"T Ta Tâ Tât Tất"};
        type(typePlain(QStringLiteral("@")));
        type(typeWord(tat, Method(method)), kEightPerSecond);
        QCOMPARE(textOf(input), QStringLiteral("@Tất"));
        QQuickItem* area = input;
        while (area && area->metaObject()->indexOfMethod("acceptSuggestion(int)") < 0) area = area->parentItem();
        QVERIFY(area != nullptr);
        shortcut(Qt::Key_Tab, QStringLiteral("\t"), Qt::NoModifier);
        QTRY_VERIFY(textOf(input).startsWith(QLatin1Char('@')) && textOf(input).endsWith(QLatin1Char(' ')));
        const QString mention = textOf(input);
        QTRY_COMPARE(input->property("cursorPosition").toInt(), int(mention.size()));
        type(typeSentence(Method(method), 4));
        QCOMPARE(textOf(input), mention + sentence(4));
    }

    void testEmoticonsStayLiteral() {
        QQuickItem* input = field(QStringLiteral("composer"));
        focus(input);
        const QString emoticons = QStringLiteral(" :) :)) :-( <3 /-strong :D ");
        type(typeSentence(Method::Telex, 2));
        type(typePlain(emoticons));
        type(typeSentence(Method::Telex, 2));
        QCOMPARE(textOf(input), sentence(2) + emoticons + sentence(2));
    }

    void testFormattingActive_data() { methods(); }
    void testFormattingActive() {
        QFETCH(int, method);
        QQuickItem* input = field(QStringLiteral("composer"));
        focus(input);
        type(typeSentence(Method(method), 2));
        shortcut(Qt::Key_A, QString(), Qt::ControlModifier);
        shortcut(Qt::Key_B, QString(), Qt::ControlModifier);
        shortcut(Qt::Key_End, QString(), Qt::NoModifier);
        type(typePlain(QStringLiteral(" ")));
        type(typeSentence(Method(method), kWordCount));
        const QString expected = sentence(2) + QLatin1Char(' ') + sentence(kWordCount);
        QCOMPARE(textOf(input), expected);
        const QVariantList styles = m_client->composer()->styles();
        QCOMPARE(styles.size(), 1);
        QCOMPARE(styles.at(0).toMap().value(QStringLiteral("len")).toInt(), int(expected.size()));
    }

    void testUndoRedoThenKeepTyping_data() { methods(); }
    void testUndoRedoThenKeepTyping() {
        QFETCH(int, method);
        QQuickItem* input = field(QStringLiteral("composer"));
        focus(input);
        type(typeSentence(Method(method), 4));
        for (int i = 0; i < 200 && !textOf(input).isEmpty(); ++i) shortcut(Qt::Key_Z, QString(), Qt::ControlModifier);
        QCOMPARE(textOf(input), QString());
        for (int i = 0; i < 200 && textOf(input) != sentence(4); ++i) shortcut(Qt::Key_Y, QString(), Qt::ControlModifier);
        QCOMPARE(textOf(input), sentence(4));
        shortcut(Qt::Key_End, QString(), Qt::NoModifier);
        type(typePlain(QStringLiteral(" ")));
        type(typeSentence(Method(method), 3));
        QCOMPARE(textOf(input), sentence(4) + QLatin1Char(' ') + sentence(3));
    }

    void testSelectionReplacedWhileTyping_data() { methods(); }
    void testSelectionReplacedWhileTyping() {
        QFETCH(int, method);
        for (const char* target : {"composer", "sidebarSearch", "inChatSearch"}) {
            QQuickItem* input = field(QString::fromLatin1(target));
            focus(input);
            type(typePlain(QStringLiteral("aaa bbb ccc")));
            QVERIFY(QMetaObject::invokeMethod(input, "select", Q_ARG(int, 4), Q_ARG(int, 7)));
            type(typeWord(kWords[2], Method(method)));
            QCOMPARE(textOf(input), QStringLiteral("aaa đường ccc"));
        }
    }

    void testFocusChangeInTheMiddleOfAWord_data() { methods(); }
    void testFocusChangeInTheMiddleOfAWord() {
        QFETCH(int, method);
        QQuickItem* composer = field(QStringLiteral("composer"));
        QQuickItem* search = field(QStringLiteral("sidebarSearch"));
        const Typing word = typeWord(kWords[2], Method(method));
        focus(composer);
        type(word.mid(0, 4));
        const QString half = textOf(composer);
        focus(search);
        type(typeWord(kWords[0], Method(method)));
        focus(composer);
        type(typePlain(QStringLiteral(" ")));
        type(typeWord(kWords[1], Method(method)));
        QCOMPARE(textOf(search), QString::fromUtf16(kWords[0].text));
        QCOMPARE(textOf(composer), half + QLatin1Char(' ') + QString::fromUtf16(kWords[1].text));
    }

    void testTypingWhileMessageListHasFocus_data() { methods(); }
    void testTypingWhileMessageListHasFocus() {
        QFETCH(int, method);
        MessageItem message;
        message.id = QStringLiteral("m-ime");
        message.text = QStringLiteral("synthetic");
        m_client->messageModel()->mergeMessages(kGroup, {message});
        QQuickItem* input = field(QStringLiteral("composer"));
        QQuickItem* list = named(QStringLiteral("messageList"));
        focus(list);
        type(typeSentence(Method(method), 6));
        QCOMPARE(textOf(input), sentence(6));
    }

    void testSwitchingConversationKeepsTheLastCharacters_data() { methods(); }
    void testSwitchingConversationKeepsTheLastCharacters() {
        QFETCH(int, method);
        QQuickItem* input = field(QStringLiteral("composer"));
        focus(input);
        type(typeSentence(Method(method), 3));
        m_client->selectConversation(kPeer, QStringLiteral("Fixture IME Peer"), QString());
        QTRY_COMPARE(textOf(input), QString());
        m_client->selectConversation(kGroup, QStringLiteral("Fixture IME Group"), QString());
        QTRY_COMPARE(textOf(input), sentence(3));
    }

    void testSendKeepsEveryCharacter_data() { methods(); }
    void testSendKeepsEveryCharacter() {
        QFETCH(int, method);
        QQuickItem* input = field(QStringLiteral("composer"));
        focus(input);
        QSignalSpy sent(m_client.get(), &ZaloClient::messageSent);
        type(typeSentence(Method(method), kWordCount));
        shortcut(Qt::Key_Return, QStringLiteral("\r"), Qt::NoModifier);
        QTRY_COMPARE(sent.count(), 1);
        QCOMPARE(sent.at(0).at(0).toString(), sentence(kWordCount));
        QCOMPARE(textOf(input), QString());
    }

    void testComposedWords_data() {
        QTest::addColumn<QString>("target");
        for (const char* target : {"composer", "sidebarSearch", "inChatSearch", "pollQuestion", "pollOption", "bankHolder"})
            QTest::addRow("%s", target) << QString::fromLatin1(target);
    }

    void testComposedWords() {
        QFETCH(QString, target);
        QQuickItem* input = field(target);
        focus(input);
        const int words = target == QLatin1String("pollOption") ? 20 : kWordCount;
        for (int i = 0; i < words; ++i) {
            if (i > 0) type(typePlain(QStringLiteral(" ")));
            compose(input, kWords[i]);
        }
        QTest::qWait(500);
        QCOMPARE(textOf(input), sentence(words));
    }

#ifdef Q_OS_WIN
    void testSendButtonWhileComposing() {
        QQuickItem* input = field(QStringLiteral("composer"));
        focus(input);
        WindowsInputContextDouble ime;
        QSignalSpy sent(m_client.get(), &ZaloClient::messageSent);
        type(typeSentence(Method::Telex, 2));
        type(typePlain(QStringLiteral(" ")));
        ime.compose(input, QStringLiteral("đường"));
        QQuickItem* area = input;
        while (area && area->metaObject()->indexOfMethod("sendComposer()") < 0) area = area->parentItem();
        QVERIFY(area && QMetaObject::invokeMethod(area, "sendComposer"));
        QTRY_COMPARE(sent.count(), 1);
        QCOMPARE(sent.at(0).at(0).toString(), sentence(3));
        QCOMPARE(textOf(input), QString());
    }

    void testShiftEnterWhileComposing() {
        QQuickItem* input = field(QStringLiteral("composer"));
        focus(input);
        WindowsInputContextDouble ime;
        ime.compose(input, QStringLiteral("đường"));
        shortcut(Qt::Key_Return, QStringLiteral("\r"), Qt::ShiftModifier);
        QTest::qWait(50);
        QCOMPARE(textOf(input), QStringLiteral("đường\n"));
    }

    void testCommitKeepsTheComposingWord() {
        QQuickItem* input = field(QStringLiteral("pollQuestion"));
        focus(input);
        WindowsInputContextDouble ime;
        ime.compose(input, QStringLiteral("đường"));
        static InputMethodControl control;
        control.commit();
        QCOMPARE(textOf(input), QStringLiteral("đường"));
    }
#endif

private:
    void methods() {
        QTest::addColumn<int>("method");
        QTest::newRow("telex") << int(Method::Telex);
        QTest::newRow("vni") << int(Method::Vni);
    }
};

int main(int argc, char** argv) {
    QList<char*> args;
    for (int i = 0; i < argc; ++i) {
        if (std::strcmp(argv[i], "--native") == 0) delivery = Delivery::WindowMessages;
        else if (std::strcmp(argv[i], "--sendinput") == 0) delivery = Delivery::SendInput;
        else args.append(argv[i]);
    }
    if (delivery != Delivery::QtEvents) qputenv("QT_QPA_PLATFORM", "windows");
    int count = int(args.size());
    QGuiApplication app(count, args.data());
    TestIme test;
    return QTest::qExec(&test, count, args.data());
}

#include "test_ime.moc"
