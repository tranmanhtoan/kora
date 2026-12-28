pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ColumnLayout {
    id: notice
    spacing: 12

    component Paragraph: ZText {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
    }

    Paragraph {
        text: "Kora là ứng dụng không chính thức, không do Zalo phát hành hay hỗ trợ.\n\n"
              + "Zalo có thể khóa tài khoản dùng ứng dụng như thế này.\n\n"
              + "Dùng tài khoản phụ sẽ an toàn hơn tài khoản chính."
    }

    Rectangle {
        antialiasing: true
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        color: ThemeManager.borderColor
    }

    Paragraph {
        text: "Kora is an unofficial app. Zalo does not publish or support it.\n\n"
              + "Zalo can lock accounts that use apps like this one.\n\n"
              + "A secondary account is safer than your main one."
        color: ThemeManager.secondaryTextColor
    }
}
