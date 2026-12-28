pragma ComponentBehavior: Bound
import QtQuick
import Zalos

Item {
    id: buttons

    property bool hasDraft: false
    signal sendRequested()
    signal scheduleRequested(Item anchor)

    implicitWidth: buttons.hasDraft ? Theme.dp(44) : Theme.dp(30)
    implicitHeight: Theme.dp(30)

    Rectangle {
        id: likeButton
        width: Theme.dp(30)
        height: Theme.dp(30)
        visible: !buttons.hasDraft
        radius: Theme.dp(15)
        color: "transparent"
        scale: likeMouse.pressed ? 0.88 : (likeMouse.containsMouse ? 1.1 : 1.0)
        Behavior on scale { NumberAnimation { duration: 120; easing.type: Easing.OutBack } }

        Text {
            textFormat: Text.PlainText
            anchors.centerIn: parent
            text: ZaloClient.defaultReactionEmoji
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontEmojiPicker
            renderType: Text.NativeRendering
        }

        MouseArea {
            id: likeMouse
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onClicked: function(mouse: MouseEvent): void {
                if (mouse.button === Qt.RightButton) buttons.scheduleRequested(buttons);
                else ZaloClient.sendMessage(ZaloClient.defaultReactionEmoji);
            }
            ZTip {
                shown: likeMouse.containsMouse
                openDelay: 350
                text: I18n.t("Gửi nhanh", "Quick send") + " " + ZaloClient.defaultReactionEmoji
            }
        }
    }

    Rectangle {
        id: sendButton
        width: Theme.dp(30)
        height: Theme.dp(30)
        visible: buttons.hasDraft
        radius: Theme.dp(15)
        color: "transparent"
        scale: sendMouse.pressed ? 0.88 : (sendMouse.containsMouse ? 1.1 : 1.0)
        Behavior on scale { NumberAnimation { duration: 120; easing.type: Easing.OutBack } }

        ZIcon {
            anchors.centerIn: parent
            name: "send"
            size: 22
            color: sendMouse.pressed ? Theme.zaloBlueHover : Theme.zaloBlue
        }

        MouseArea {
            id: sendMouse
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onClicked: function(mouse: MouseEvent): void {
                if (mouse.button === Qt.RightButton) buttons.scheduleRequested(buttons);
                else buttons.sendRequested();
            }
            ZTip {
                shown: sendMouse.containsMouse
                openDelay: 350
                text: I18n.t("Gửi tin nhắn", "Send message") + "\n" + ZaloClient.composerSendHint
            }
        }
    }

    Rectangle {
        id: laterButton
        objectName: "sendLaterButton"
        visible: buttons.hasDraft
        anchors.right: parent.right
        width: Theme.dp(14)
        height: Theme.dp(30)
        radius: Theme.radiusSmall
        color: laterMouse.containsMouse ? ThemeManager.hoverColor : ThemeManager.hoverClearColor
        Accessible.role: Accessible.Button
        Accessible.name: I18n.t("Gửi sau…", "Send later…")
        Accessible.onPressAction: buttons.scheduleRequested(buttons)

        ZIcon {
            anchors.centerIn: parent
            name: "chevron_down"
            size: 12
            color: ThemeManager.secondaryTextColor
        }

        MouseArea {
            id: laterMouse
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            hoverEnabled: true
            onClicked: buttons.scheduleRequested(buttons)
            ZTip {
                shown: laterMouse.containsMouse
                openDelay: 350
                text: I18n.t("Gửi sau…", "Send later…")
            }
        }
    }
}
