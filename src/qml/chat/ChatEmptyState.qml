pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

Item {
    id: emptyState
    required property real nameMaxWidth
    readonly property list<var> emptyItems: []
    signal helloRequested()
    height: emptyCol.implicitHeight

    ColumnLayout {
        id: emptyCol
        anchors.centerIn: emptyState
        spacing: 12

        ZAvatar {
            Layout.alignment: Qt.AlignHCenter
            size: 72
            avatarUrl: ZaloClient.currentConversationAvatar
            name: ZaloClient.currentConversationName
            isOnline: ZaloClient.currentConversationIsOnline
            isGroup: ZaloClient.currentConversationIsGroup
            memberCount: ZaloClient.currentConversationMemberCount
            memberAvatars: ZaloClient.currentConversationIsGroup ? ZaloClient.groupComposite(ZaloClient.currentConversationId, ZaloClient.currentConversationMemberCount) : emptyState.emptyItems
            showStatusDot: false
        }

        ZText {
            Layout.alignment: Qt.AlignHCenter
            Layout.maximumWidth: emptyState.nameMaxWidth
            elide: Text.ElideRight
            text: ZaloClient.currentConversationName
            font.weight: Font.DemiBold
            font.pixelSize: Theme.fontTitle
        }

        ZText {
            Layout.alignment: Qt.AlignHCenter
            text: I18n.t("Chưa có tin nhắn nào trong cuộc trò chuyện này.", "No messages in this conversation yet.")
            font.pixelSize: Theme.fontSmall
            color: ThemeManager.secondaryTextColor
        }

        Rectangle {
            id: helloButton
            Layout.alignment: Qt.AlignHCenter
            width: Math.max(Theme.dp(140), helloBtnRow.implicitWidth + Theme.dp(28))
            height: Theme.dp(36)
            radius: Theme.radiusSmall
            color: helloBtnMouse.containsMouse ? Theme.zaloBlueHover : Theme.zaloBlue
            Behavior on color { ColorAnimation { duration: Theme.animFast } }
            scale: helloBtnMouse.pressed ? 0.98 : 1.0
            Behavior on scale { NumberAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }

            RowLayout {
                id: helloBtnRow
                anchors.centerIn: helloButton
                spacing: Theme.dp(8)
                ZIcon { name: "chat"; size: 15; color: "#FFFFFF" }
                ZText {
                    text: I18n.t("Gửi lời chào", "Say hello")
                    font.pixelSize: Theme.fontSmall
                    font.weight: Font.Medium
                    color: "#FFFFFF"
                }
            }

            MouseArea {
                id: helloBtnMouse
                anchors.fill: helloButton
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: emptyState.helloRequested()
            }
        }
    }
}
