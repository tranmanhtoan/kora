pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

Window {
    id: bar
    objectName: "screenRecordBar"
    width: Theme.dp(340)
    height: Theme.dp(52)
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus
    transientParent: null
    title: I18n.t("Quay màn hình", "Screen recording")
    color: ThemeManager.cardBackgroundColor
    onClosing: ScreenRecorder.stop()

    readonly property bool counting: !ScreenRecorder.recording && !ScreenRecorder.finishing

    function formatTime(total: int): string {
        const minutes = Math.floor(total / 60);
        const seconds = total % 60;
        return (minutes < 10 ? "0" : "") + minutes + ":" + (seconds < 10 ? "0" : "") + seconds;
    }

    function place(): void {
        bar.x = body.Screen.virtualX + Math.round((body.Screen.width - bar.width) / 2);
        bar.y = body.Screen.virtualY + body.Screen.height - bar.height - Theme.dp(72);
    }

    Component.onCompleted: {
        bar.place();
        bar.visible = true;
        ScreenRecorder.attachBar(bar);
    }

    Rectangle {
        id: body
        anchors.fill: parent
        color: ThemeManager.cardBackgroundColor
        border.width: 1
        border.color: ThemeManager.borderColor

        MouseArea {
            anchors.fill: parent
            onPressed: bar.startSystemMove()
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.dp(14)
            anchors.rightMargin: Theme.dp(10)
            spacing: Theme.dp(8)

            Rectangle {
                visible: !bar.counting
                Layout.preferredWidth: Theme.dp(10)
                Layout.preferredHeight: Theme.dp(10)
                radius: width / 2
                color: ScreenRecorder.paused ? ThemeManager.secondaryTextColor : Theme.badgeRed
            }

            ZText {
                objectName: "screenRecordBarText"
                Layout.fillWidth: true
                text: ScreenRecorder.finishing ? I18n.t("Đang lưu video…", "Saving the video…")
                      : bar.counting ? I18n.t("Bắt đầu sau ", "Starting in ") + ScreenRecorder.countdown
                      : bar.formatTime(ScreenRecorder.seconds)
                font.pixelSize: Theme.fontSubtitle
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }

            ZButton {
                objectName: "screenRecordPauseButton"
                visible: ScreenRecorder.recording
                variant: "secondary"
                text: ScreenRecorder.paused ? I18n.t("Tiếp tục", "Resume") : I18n.t("Tạm dừng", "Pause")
                onClicked: {
                    if (ScreenRecorder.paused) ScreenRecorder.resume();
                    else ScreenRecorder.pause();
                }
            }

            ZButton {
                objectName: "screenRecordStopButton"
                visible: ScreenRecorder.recording
                variant: "danger"
                iconName: "stop"
                text: I18n.t("Dừng", "Stop")
                onClicked: ScreenRecorder.stop()
            }

            ZButton {
                objectName: "screenRecordCancelButton"
                visible: !ScreenRecorder.finishing
                variant: "secondary"
                text: I18n.t("Hủy", "Cancel")
                onClicked: ScreenRecorder.cancel()
            }
        }
    }
}
