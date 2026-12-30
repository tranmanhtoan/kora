pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Zalos

Item {
    id: approvalRoot
    anchors.fill: parent
    z: 1100
    visible: McpServer.hasPendingApproval

    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(0, 0, 0, 0.52)
        MouseArea {
            anchors.fill: parent
            // Block clicks behind modal
        }
    }

    Rectangle {
        id: approvalCard
        width: Math.min(parent.width - Theme.dp(32), Theme.dp(460))
        implicitHeight: col.implicitHeight + Theme.dp(36)
        height: Math.min(implicitHeight, approvalRoot.height - Theme.dp(24))
        anchors.centerIn: parent
        radius: Theme.radiusLarge
        color: Theme.glassSurface
        border.width: 1
        border.color: Theme.glassBorder
        scale: McpServer.hasPendingApproval ? 1.0 : 0.95
        Behavior on scale {
            enabled: !Theme.reducedMotion
            SpringAnimation { spring: 4.8; damping: 0.38; epsilon: 0.002 }
        }

        Rectangle {
            visible: Theme.glassEnabled
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: Theme.dp(18)
            anchors.rightMargin: Theme.dp(18)
            height: 1
            color: Theme.glassTopHighlight
        }

        Flickable {
            id: approvalViewport
            anchors.fill: parent
            anchors.margins: Theme.dp(18)
            contentWidth: width
            contentHeight: col.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            T.ScrollBar.vertical: ZScrollBar {}
            onVisibleChanged: if (visible) contentY = 0

            ColumnLayout {
                id: col
                width: approvalViewport.width
                spacing: Theme.dp(12)

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.dp(8)

                    Rectangle {
                        width: Theme.dp(10)
                        height: Theme.dp(10)
                        radius: width / 2
                        color: ThemeManager.accentColor
                    }

                    ZText {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        text: I18n.t("Xác nhận gửi tin nhắn từ AI (MCP)", "Approve AI Message Send (MCP)")
                        font.pixelSize: Theme.fontTitle
                        font.weight: Font.Bold
                        color: ThemeManager.textColor
                    }
                }

                ZText {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: I18n.t("Một AI Agent bên ngoài vừa yêu cầu gửi tin nhắn qua Noza. Kiểm tra nội dung trước khi cho phép:",
                                 "An external AI agent requested to send a message via Noza. Review before approving:")
                    font.pixelSize: Theme.fontSmall
                    color: ThemeManager.secondaryTextColor
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: infoCol.implicitHeight + Theme.dp(20)
                    radius: Theme.radiusMedium
                    color: ThemeManager.hoverColor

                    ColumnLayout {
                        id: infoCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.margins: Theme.dp(10)
                        spacing: Theme.dp(6)

                        ZText {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: I18n.t("Người nhận: ", "Recipient: ") + McpServer.pendingRecipientName
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.DemiBold
                            color: ThemeManager.textColor
                        }

                        ZText {
                            Layout.fillWidth: true
                            visible: McpServer.pendingReason !== ""
                            wrapMode: Text.Wrap
                            text: I18n.t("Lý do: ", "Reason: ") + McpServer.pendingReason
                            font.pixelSize: Theme.fontSmall
                            color: ThemeManager.secondaryTextColor
                        }

                        ZText {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: McpServer.pendingMessageText
                            font.pixelSize: Theme.fontBody
                            color: ThemeManager.textColor
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.dp(10)

                    Item { Layout.fillWidth: true }

                    ZButton {
                        text: I18n.t("Từ chối", "Reject")
                        variant: "secondary"
                        onClicked: McpServer.rejectPending(McpServer.pendingRequestId)
                    }

                    ZButton {
                        text: I18n.t("Duyệt & Gửi ngay", "Approve & Send")
                        variant: "primary"
                        onClicked: McpServer.approvePending(McpServer.pendingRequestId)
                    }
                }
            }
        }
    }
}
