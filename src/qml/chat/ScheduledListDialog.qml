pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Zalos

ZDialog {
    id: root
    objectName: "scheduledListDialog"
    parent: T.Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(Theme.dp(440), T.Overlay.overlay ? T.Overlay.overlay.width - Theme.dp(32) : Theme.dp(440))
    title: I18n.t("Tin đã hẹn", "Scheduled messages")
    contentSpacing: Theme.dp(10)

    signal editRequested(string entryId, string body, real sendAt)

    component Link: ZText {
        id: link
        signal triggered()
        font.pixelSize: Theme.fontSmall
        color: Theme.zaloBlue
        Accessible.role: Accessible.Button
        Accessible.name: link.text
        Accessible.onPressAction: link.triggered()

        MouseArea {
            anchors.fill: parent
            anchors.margins: -Theme.dp(4)
            cursorShape: Qt.PointingHandCursor
            onClicked: link.triggered()
        }
    }

    ZText {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: I18n.t("Tin hẹn giờ được gửi từ máy này, nên Kora cần đang mở và đăng nhập vào lúc đó.",
                     "Scheduled messages are sent from this computer, so Kora must be running and signed in at that time.")
        font.pixelSize: Theme.fontSmall
        color: ThemeManager.secondaryTextColor
    }

    ZText {
        objectName: "scheduledEmpty"
        Layout.fillWidth: true
        visible: ZaloClient.chatController.scheduler.entries.length === 0
        horizontalAlignment: Text.AlignHCenter
        text: I18n.t("Chưa có tin nào được hẹn", "Nothing is scheduled")
        color: ThemeManager.secondaryTextColor
    }

    Flickable {
        id: entryFlick
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(entryColumn.implicitHeight, Theme.dp(360))
        contentWidth: width
        contentHeight: entryColumn.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: entryColumn
            width: entryFlick.width
            spacing: Theme.dp(14)

            Repeater {
                model: ZaloClient.chatController.scheduler.entries
                delegate: ColumnLayout {
                    id: entryRow
                    objectName: "scheduledEntry"
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: Theme.dp(3)

                    ScheduledMessageView {
                        id: entry
                        source: entryRow.modelData
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.dp(8)

                        ZText {
                            Layout.fillWidth: true
                            text: entry.name !== "" ? entry.name : I18n.t("Hội thoại", "Chat")
                            elide: Text.ElideRight
                            font.weight: Font.DemiBold
                        }

                        ZText {
                            text: TextUtils.formatLocalTime(entry.sendAt, "HH:mm dd/MM/yyyy")
                            font.pixelSize: Theme.fontSmall
                            color: ThemeManager.secondaryTextColor
                        }
                    }

                    ZText {
                        Layout.fillWidth: true
                        text: entry.text
                        wrapMode: Text.Wrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.dp(14)

                        ZText {
                            Layout.fillWidth: true
                            text: entry.sendState === "missed" ? I18n.t("Lỡ giờ, chưa gửi", "Missed, not sent")
                                  : entry.sendState === "failed" ? I18n.t("Gửi lỗi", "Failed")
                                  : entry.sendState === "sending" ? I18n.t("Đang gửi", "Sending") : ""
                            font.pixelSize: Theme.fontSmall
                            color: entry.sendState === "sending" ? ThemeManager.secondaryTextColor : Theme.badgeRed
                        }

                        Link {
                            objectName: "scheduledSendNow"
                            visible: entry.sendState !== "sending"
                            text: I18n.t("Gửi ngay", "Send now")
                            onTriggered: {
                                if (!ZaloClient.chatController.scheduler.sendNow(entry.messageId))
                                    ZaloClient.showNotice(I18n.t("Đang ngoại tuyến nên chưa gửi được.", "You're offline, so it can't be sent yet."));
                            }
                        }

                        Link {
                            objectName: "scheduledEdit"
                            visible: entry.sendState !== "sending"
                            text: I18n.t("Sửa", "Edit")
                            onTriggered: root.editRequested(entry.messageId, entry.text, entry.sendAt)
                        }

                        Link {
                            objectName: "scheduledDelete"
                            visible: entry.sendState !== "sending"
                            text: I18n.t("Xóa", "Delete")
                            onTriggered: ZaloClient.chatController.scheduler.cancel(entry.messageId)
                        }
                    }
                }
            }
        }
    }
}
