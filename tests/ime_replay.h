#pragma once

#include <QCoreApplication>
#include <QKeyEvent>
#include <QList>
#include <QQuickWindow>
#include <QStringList>
#include <QTest>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace ImeReplay {

struct Word {
    const char16_t* text;
    const char* telex;
    const char16_t* telexScreen;
    const char* vni;
    const char16_t* vniScreen;
};

inline constexpr Word kWords[] = {
    {u"tiếng", "tieengs", u"t ti tie tiê tiên tiêng tiếng", "tie6ng1", u"t ti tie tiê tiên tiêng tiếng"},
    {u"Việt", "Vieetj", u"V Vi Vie Viê Viêt Việt", "Vie6t5", u"V Vi Vie Viê Viêt Việt"},
    {u"đường", "dduwowngf", u"d đ đu đư đưo đươ đươn đương đường", "duong972", u"d du duo duon duong đuong đương đường"},
    {u"người", "nguwowif", u"n ng ngu ngư ngưo ngươ ngươi người", "ngu7o7i2", u"n ng ngu ngư ngưo ngươ ngươi người"},
    {u"không", "khoong", u"k kh kho khô khôn không", "kho6ng", u"k kh kho khô khôn không"},
    {u"chào", "chaof", u"c ch cha chao chào", "chao2", u"c ch cha chao chào"},
    {u"bạn", "banj", u"b ba ban bạn", "ban5", u"b ba ban bạn"},
    {u"được", "dduwowcj", u"d đ đu đư đưo đươ đươc được", "d9u7o7c5", u"d đ đu đư đưo đươ đươc được"},
    {u"nhớ", "nhows", u"n nh nho nhơ nhớ", "nho71", u"n nh nho nhơ nhớ"},
    {u"mười", "muwowif", u"m mu mư mưo mươ mươi mười", "mu7o7i2", u"m mu mư mưo mươ mươi mười"},
    {u"quá", "quas", u"q qu qua quá", "qua1", u"q qu qua quá"},
    {u"hỏi", "hoir", u"h ho hoi hỏi", "hoi3", u"h ho hoi hỏi"},
    {u"ngã", "ngax", u"n ng nga ngã", "nga4", u"n ng nga ngã"},
    {u"ăn", "awn", u"a ă ăn", "a8n", u"a ă ăn"},
    {u"Đà", "DDaf", u"D Đ Đa Đà", "D9a2", u"D Đ Đa Đà"},
    {u"nghiêng", "nghieeng", u"n ng ngh nghi nghie nghiê nghiên nghiêng", "nghie6ng",
     u"n ng ngh nghi nghie nghiê nghiên nghiêng"},
    {u"khuỷu", "khuyur", u"k kh khu khuy khuyu khuỷu", "khuyu3", u"k kh khu khuy khuyu khuỷu"},
    {u"giữ", "giuwx", u"g gi giu giư giữ", "giu74", u"g gi giu giư giữ"},
    {u"thuở", "thuowr", u"t th thu thuo thuơ thuở", "thuo73", u"t th thu thuo thuơ thuở"},
    {u"rồi", "rooif", u"r ro rô rôi rồi", "ro6i2", u"r ro rô rôi rồi"},
    {u"lắm", "lawms", u"l la lă lăm lắm", "la8m1", u"l la lă lăm lắm"},
    {u"ấy", "aays", u"a â ây ấy", "a6y1", u"a â ây ấy"},
    {u"hoàn", "hofan", u"h ho hò hòa hoàn", "ho2an", u"h ho hò hòa hoàn"},
    {u"đỡ", "ddowx", u"d đ đo đơ đỡ", "d9o74", u"d đ đo đơ đỡ"},
    {u"VIỆT", "VIEETJ", u"V VI VIE VIÊ VIÊT VIỆT", "VIE6T5", u"V VI VIE VIÊ VIÊT VIỆT"},
};

struct Stroke {
    enum Kind { Pass, Backspace, Unicode } kind;
    QChar ch;
};

using Keystroke = QList<Stroke>;
using Typing = QList<Keystroke>;

enum class Method { Telex, Vni };

inline Keystroke passKey(QChar ch) {
    return {{Stroke::Pass, ch}};
}

inline Typing typeWord(const Word& word, Method method, bool suggestionFix = false) {
    const QString keys = QString::fromLatin1(method == Method::Telex ? word.telex : word.vni);
    const QStringList screens = QString::fromUtf16(method == Method::Telex ? word.telexScreen : word.vniScreen)
                                    .split(QLatin1Char(' '));
    Q_ASSERT(screens.size() == keys.size());
    Typing typing;
    QString shown;
    for (qsizetype i = 0; i < keys.size(); ++i) {
        const QString& next = screens.at(i);
        qsizetype common = 0;
        while (common < shown.size() && common < next.size() && shown.at(common) == next.at(common)) ++common;
        const qsizetype erase = shown.size() - common;
        const QString added = next.mid(common);
        Keystroke key;
        if (erase == 0 && added == keys.mid(i, 1)) {
            key = passKey(keys.at(i));
        } else {
            qsizetype backspaces = erase;
            if (suggestionFix && erase > 0) {
                key.append({Stroke::Unicode, QChar(0x202F)});
                ++backspaces;
            }
            for (qsizetype n = 0; n < backspaces; ++n) key.append({Stroke::Backspace, QChar(u'\b')});
            for (const QChar ch : added) key.append({Stroke::Unicode, ch});
        }
        typing.append(key);
        shown = next;
    }
    return typing;
}

inline Typing typePlain(const QString& text) {
    Typing typing;
    for (const QChar ch : text) typing.append(passKey(ch));
    return typing;
}

inline Typing typeSentence(Method method, int words, bool suggestionFix = false) {
    Typing typing;
    for (int i = 0; i < words; ++i) {
        if (i > 0) typing.append(passKey(u' '));
        typing.append(typeWord(kWords[i], method, suggestionFix));
    }
    return typing;
}

inline QString sentence(int words) {
    QStringList parts;
    for (int i = 0; i < words; ++i) parts.append(QString::fromUtf16(kWords[i].text));
    return parts.join(QLatin1Char(' '));
}

inline constexpr int kWordCount = int(std::size(kWords));

enum class Delivery { QtEvents, WindowMessages, SendInput };

inline Delivery delivery = Delivery::QtEvents;

inline void sendQtKey(QQuickWindow* window, int key, const QString& text, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    QKeyEvent press(QEvent::KeyPress, key, modifiers, text);
    QCoreApplication::sendEvent(window, &press);
    QKeyEvent release(QEvent::KeyRelease, key, modifiers, text);
    QCoreApplication::sendEvent(window, &release);
}

inline void sendQtStroke(QQuickWindow* window, const Stroke& stroke) {
    if (stroke.kind == Stroke::Backspace) {
        sendQtKey(window, Qt::Key_Backspace, QStringLiteral("\b"));
        return;
    }
    uchar low = stroke.ch.cell();
    if (low >= 'a' && low <= 'z') low = uchar(low - 'a' + 'A');
    sendQtKey(window, low, QString(stroke.ch));
}

#ifdef Q_OS_WIN
inline void postStroke(HWND hwnd, const Stroke& stroke) {
    WORD vk = VK_PACKET;
    if (stroke.kind == Stroke::Backspace) vk = VK_BACK;
    else if (stroke.kind == Stroke::Pass) vk = LOBYTE(VkKeyScanW(stroke.ch.unicode()));
    const LPARAM down = 1 | (LPARAM(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC)) << 16);
    PostMessageW(hwnd, WM_CHAR, stroke.ch.unicode(), down);
    SendMessageW(hwnd, WM_KEYDOWN, vk, down);
    SendMessageW(hwnd, WM_KEYUP, vk, down | (LPARAM(3) << 30));
}

inline bool injectStroke(HWND hwnd, const Stroke& stroke) {
    if (GetForegroundWindow() != hwnd) return false;
    INPUT input[2] = {};
    input[0].type = INPUT_KEYBOARD;
    if (stroke.kind == Stroke::Backspace) {
        input[0].ki.wVk = VK_BACK;
    } else {
        input[0].ki.wScan = stroke.ch.unicode();
        input[0].ki.dwFlags = KEYEVENTF_UNICODE;
    }
    input[1] = input[0];
    input[1].ki.dwFlags |= KEYEVENTF_KEYUP;
    return SendInput(2, input, sizeof(INPUT)) == 2;
}
#endif

inline bool replay(QQuickWindow* window, const Typing& typing, int msPerKey) {
    for (const Keystroke& key : typing) {
        for (const Stroke& stroke : key) {
#ifdef Q_OS_WIN
            const HWND hwnd = reinterpret_cast<HWND>(window->winId());
            if (delivery == Delivery::WindowMessages) {
                postStroke(hwnd, stroke);
                continue;
            }
            if (delivery == Delivery::SendInput) {
                if (!injectStroke(hwnd, stroke)) return false;
                continue;
            }
#endif
            sendQtStroke(window, stroke);
        }
        if (msPerKey > 0) QTest::qWait(msPerKey);
    }
    QTest::qWait(delivery == Delivery::QtEvents ? 0 : 100);
    return true;
}

}
