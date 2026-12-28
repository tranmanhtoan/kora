pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ZSurface {
    border.width: 0
    id: scheduledStrip
    signal listRequested()
    implicitHeight: schedCol.implicitHeight + 12
    ColumnLayout {
        id: schedCol
        anchors.fill: scheduledStrip
        anchors.margins: 6
        anchors.leftMargin: 14
        spacing: 2
        Repeater {
            model: ZaloClient.scheduledMessages
            RowLayout {
                id: scheduledRow
                ScheduledMessageView {
                    id: schedView
                    source: scheduledRow.modelData
                }
                required property var modelData
                Layout.fillWidth: true
                spacing: 8
                ZIcon { name: "reminder"; size: 14; color: schedView.sendState === "failed" || schedView.sendState === "missed" ? Theme.badgeRed : Theme.zaloBlue }
                ZText {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    font.pixelSize: Theme.fontSmall
                    font.weight: Font.Normal
                    text: (schedView.sendState === "failed" ? I18n.t("Gửi lỗi · ", "Failed · ")
                           : schedView.sendState === "missed" ? I18n.t("Lỡ giờ · ", "Missed · ")
                           : schedView.sendState === "sending" ? I18n.t("Đang gửi · ", "Sending · ") : "")
                          + TextUtils.formatLocalTime(schedView.sendAt, "HH:mm dd/MM") + " — " + schedView.text
                }
                ZText {
                    id: cancelScheduled
                    visible: schedView.sendState !== "sending"
                    text: I18n.t("Hủy", "Cancel")
                    font.pixelSize: Theme.fontSmall
                    color: Theme.zaloBlue
                    MouseArea {
                        anchors.fill: cancelScheduled
                        cursorShape: Qt.PointingHandCursor
                        onClicked: ZaloClient.cancelScheduledMessage(schedView.messageId)
                    }
                }
            }
        }
        ZText {
            id: allScheduled
            objectName: "scheduledStripList"
            text: I18n.t("Xem tất cả tin đã hẹn", "See all scheduled messages")
            font.pixelSize: Theme.fontSmall
            color: Theme.zaloBlue
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: scheduledStrip.listRequested()
            }
        }
    }
}
