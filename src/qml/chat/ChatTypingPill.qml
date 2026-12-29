pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ZSurface {
    id: typingIndicatorPill
    objectName: "typingPill"
    readonly property bool isPartnerTyping: ZaloClient.currentConversationIsTyping
    implicitWidth: typingRow.implicitWidth + 20
    width: implicitWidth
    height: Theme.dp(22)
    radius: Theme.dp(11)
    visible: opacity > 0
    opacity: typingIndicatorPill.isPartnerTyping ? 1.0 : 0.0
    property real shiftY: typingIndicatorPill.isPartnerTyping ? 0 : Theme.dp(6)
    transform: Translate { y: typingIndicatorPill.shiftY }
    Behavior on opacity { NumberAnimation { duration: Theme.animNormal; easing.type: Easing.OutCubic } }
    Behavior on shiftY { NumberAnimation { duration: Theme.animNormal; easing.type: Easing.OutCubic } }

    RowLayout {
        id: typingRow
        anchors.fill: typingIndicatorPill
        anchors.leftMargin: 9
        anchors.rightMargin: 10
        spacing: 5

        Row {
            spacing: 3
            Layout.alignment: Qt.AlignVCenter

            Repeater {
                model: 3
                Rectangle {
                    id: dot
                    required property int index
                    readonly property int dotIndex: dot.index
                    width: 4
                    height: 4
                    radius: 2
                    color: Theme.zaloBlue

                    SequentialAnimation on y {
                        running: typingIndicatorPill.isPartnerTyping && typingIndicatorPill.visible && UiWindow.showing
                        loops: Animation.Infinite
                        PauseAnimation { duration: dot.dotIndex * 140 }
                        NumberAnimation { from: 0; to: -3; duration: 240; easing.type: Easing.OutQuad }
                        NumberAnimation { from: -3; to: 0; duration: 240; easing.type: Easing.InQuad }
                        PauseAnimation { duration: (2 - dot.dotIndex) * 140 }
                    }
                }
            }
        }

        ZText {
            text: ZaloClient.currentConversationStatus !== "" ? ZaloClient.currentConversationStatus : I18n.t("Đang soạn tin...", "Typing...")
            font.pixelSize: Theme.fontCaption
            font.italic: true
            color: Theme.zaloBlue
        }
    }
}
