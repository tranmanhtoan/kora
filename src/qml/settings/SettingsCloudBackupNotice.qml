pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

RowLayout {
    id: notice
    property string text: ""
    property string iconName: "info"
    property color tone: Theme.warningColor

    Layout.fillWidth: true
    spacing: Theme.dp(10)

    ZIcon {
        Layout.alignment: Qt.AlignTop
        name: notice.iconName
        size: 18
        color: notice.tone
    }
    ZText {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontSmall
        textFormat: Text.PlainText
        text: notice.text
    }
}
