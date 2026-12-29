pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

Rectangle {
    id: antiPeekingBar
    visible: ZaloClient.antiPeeking
    Layout.fillWidth: true
    implicitHeight: Theme.dp(34)
    color: Theme.zaloBlueLight

    component PrivacyChip: Rectangle {
        id: chip
        property string label: ""
        property bool active: false
        signal toggled()
        height: Theme.dp(22)
        width: chipText.implicitWidth + Theme.dp(14)
        radius: height / 2
        color: chip.active ? ThemeManager.accentColor : ThemeManager.surfaceColor
        border.width: chip.active ? 0 : 1
        border.color: ThemeManager.borderColor
        Behavior on color { ColorAnimation { duration: Theme.animFast } }

        ZText {
            id: chipText
            anchors.centerIn: parent
            text: chip.label
            font.pixelSize: Theme.fontTiny
            font.weight: Font.Medium
            color: chip.active ? "#FFFFFF" : ThemeManager.secondaryTextColor
        }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: chip.toggled()
        }
    }

    RowLayout {
        anchors.fill: antiPeekingBar
        anchors.leftMargin: Theme.dp(14)
        anchors.rightMargin: Theme.dp(12)
        spacing: Theme.dp(6)

        ZIcon { name: "eye_off"; size: 15; color: Theme.zaloBlueTonalText }

        ZText {
            Layout.fillWidth: true
            readonly property string shortcutKey: ZaloClient.primaryShortcutKey("privacy.antiPeeking") || "Ctrl+Shift+H"
            text: I18n.t("Chống nhìn trộm · rê chuột để xem (%1)",
                         "Anti-peeking · hover to reveal (%1)").arg(shortcutKey)
            elide: Text.ElideRight
            font.pixelSize: Theme.fontSmall
            color: Theme.zaloBlueTonalText
        }

        PrivacyChip {
            label: I18n.t("Tin cuối", "Preview")
            active: ZaloClient.antiPeekHideLatestMessage
            onToggled: ZaloClient.setAntiPeekHideLatestMessage(!ZaloClient.antiPeekHideLatestMessage)
        }
        PrivacyChip {
            label: I18n.t("Tên & Ảnh", "Names")
            active: ZaloClient.antiPeekHideConvIdentity
            onToggled: ZaloClient.setAntiPeekHideConvIdentity(!ZaloClient.antiPeekHideConvIdentity)
        }
        PrivacyChip {
            label: I18n.t("Khung chat", "Messages")
            active: ZaloClient.antiPeekHideThreadMessages
            onToggled: ZaloClient.setAntiPeekHideThreadMessages(!ZaloClient.antiPeekHideThreadMessages)
        }

        ZText {
            Layout.leftMargin: Theme.dp(4)
            text: I18n.t("Tắt", "Off")
            font.pixelSize: Theme.fontSmall
            font.weight: Font.DemiBold
            font.underline: offMouse.containsMouse
            color: Theme.zaloBlueTonalText
            MouseArea {
                id: offMouse
                anchors.fill: parent
                anchors.margins: -6
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: ZaloClient.setAntiPeeking(false)
            }
        }
    }
}
