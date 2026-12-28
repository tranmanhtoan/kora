pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Zalos

ZScrollView {
    id: scroll
    objectName: "riskNoticeView"
    contentWidth: availableWidth
    T.ScrollBar.horizontal.policy: T.ScrollBar.AlwaysOff

    Item {
        id: page
        width: scroll.availableWidth
        implicitHeight: Math.max(scroll.height, column.implicitHeight + 48)

        ColumnLayout {
            id: column
            width: Math.max(0, Math.min(page.width - 32, 420))
            x: Math.floor((page.width - width) / 2)
            y: Math.max(24, Math.floor((page.height - implicitHeight) / 2))
            spacing: 20

            ZText {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: "Trước khi đăng nhập · Before you sign in"
                font.pixelSize: Theme.fontTitle
                font.weight: Font.DemiBold
            }

            RiskNoticeText {
                Layout.fillWidth: true
            }

            ZButton {
                objectName: "riskNoticeAccept"
                Layout.alignment: Qt.AlignRight
                text: "Tôi đã hiểu · I understand"
                onClicked: RiskNotice.accept()
            }
        }
    }
}
