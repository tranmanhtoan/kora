pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Zalos

Item {
    id: root
    objectName: "screenRecordReview"

    readonly property int startMs: Math.round(range.first.value)
    readonly property int endMs: Math.round(range.second.value)
    readonly property bool cutting: root.startMs > 0 || root.endMs < ScreenRecorder.durationMs

    function formatTime(ms: int): string {
        const total = Math.floor(ms / 1000);
        const minutes = Math.floor(total / 60);
        const seconds = total % 60;
        return (minutes < 10 ? "0" : "") + minutes + ":" + (seconds < 10 ? "0" : "") + seconds;
    }

    function resetRange(): void {
        range.to = Math.max(1, ScreenRecorder.durationMs);
        range.setValues(0, range.to);
    }

    Component.onCompleted: root.resetRange()

    Connections {
        target: ScreenRecorder
        function onResultChanged(): void { root.resetRange(); }
    }

    ZModalScrim {}

    ZFilePicker {
        id: savePicker
        title: I18n.t("Lưu video", "Save the video")
        fileMode: ZFilePicker.SaveFile
        nameFilters: [I18n.t("Video MP4 (*.mp4)", "MP4 video (*.mp4)")]
        onAccepted: ScreenRecorder.saveAs(savePicker.selectedFile)
    }

    ZModalCard {
        id: card
        width: Math.min(root.width - Theme.dp(32), Theme.dp(760))
        height: Math.min(root.height - Theme.dp(32), Theme.dp(620))
        title: I18n.t("Video vừa quay", "Your recording")
        headerIcon: "record"
        showClose: false

        ChatInlineVideoPlayer {
            objectName: "screenRecordPlayer"
            Layout.fillWidth: true
            Layout.fillHeight: true
            videoUrl: ScreenRecorder.videoUrl
            expandable: false
        }

        ZText {
            objectName: "screenRecordInfo"
            Layout.fillWidth: true
            text: I18n.t("Dài ", "Length ") + root.formatTime(ScreenRecorder.durationMs) + " · "
                  + TextUtils.fileSize(ScreenRecorder.bytes, I18n.currentLanguage === "en")
                  + (root.cutting ? I18n.t(" · đoạn chọn ", " · selected ") + root.formatTime(root.startMs) + " – "
                                    + root.formatTime(root.endMs) : "")
            font.pixelSize: Theme.fontSmall
            color: ThemeManager.secondaryTextColor
        }

        T.RangeSlider {
            id: range
            objectName: "screenRecordTrimRange"
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.dp(24)
            from: 0
            stepSize: 100
            enabled: !ScreenRecorder.trimming

            background: Rectangle {
                id: groove
                x: range.leftPadding
                y: range.topPadding + range.availableHeight / 2 - height / 2
                width: range.availableWidth
                height: Theme.dp(4)
                radius: height / 2
                color: ThemeManager.controlBorderColor

                Rectangle {
                    x: range.first.visualPosition * groove.width
                    width: (range.second.visualPosition - range.first.visualPosition) * groove.width
                    height: groove.height
                    color: ThemeManager.accentColor
                }
            }

            first.handle: ZSurface {
                x: range.leftPadding + range.first.visualPosition * (range.availableWidth - width)
                y: range.topPadding + range.availableHeight / 2 - height / 2
                implicitWidth: Theme.dp(16)
                implicitHeight: Theme.dp(16)
                radius: width / 2
            }

            second.handle: ZSurface {
                x: range.leftPadding + range.second.visualPosition * (range.availableWidth - width)
                y: range.topPadding + range.availableHeight / 2 - height / 2
                implicitWidth: Theme.dp(16)
                implicitHeight: Theme.dp(16)
                radius: width / 2
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.dp(8)

            ZButton {
                objectName: "screenRecordTrimButton"
                variant: "tonal"
                iconName: "crop"
                text: ScreenRecorder.trimming ? I18n.t("Đang cắt…", "Trimming…") : I18n.t("Cắt", "Trim")
                enabled: !ScreenRecorder.trimming && root.cutting && root.endMs - root.startMs >= 1000
                onClicked: ScreenRecorder.trim(root.startMs, root.endMs)
            }

            ZButton {
                objectName: "screenRecordUndoTrimButton"
                visible: ScreenRecorder.trimmed
                enabled: !ScreenRecorder.trimming
                variant: "secondary"
                text: I18n.t("Bỏ cắt", "Undo trim")
                onClicked: ScreenRecorder.undoTrim()
            }

            Item { Layout.fillWidth: true }

            ZButton {
                objectName: "screenRecordDiscardButton"
                enabled: !ScreenRecorder.trimming
                variant: "secondary"
                text: I18n.t("Bỏ", "Discard")
                onClicked: ScreenRecorder.discard()
            }

            ZButton {
                objectName: "screenRecordSaveButton"
                enabled: !ScreenRecorder.trimming
                variant: "secondary"
                iconName: "download"
                text: I18n.t("Lưu", "Save")
                onClicked: {
                    savePicker.currentFile = ZaloClient.timestampedDownloadFileUrl("nola-screen.mp4");
                    savePicker.open();
                }
            }

            ZButton {
                objectName: "screenRecordSendButton"
                enabled: !ScreenRecorder.trimming && ZaloClient.isLoggedIn && ZaloClient.currentConversationId !== ""
                iconName: "send"
                text: I18n.t("Gửi", "Send")
                onClicked: ZaloClient.sendFile(ScreenRecorder.takeFile())
            }
        }

        ZText {
            visible: ZaloClient.currentConversationId !== ""
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignRight
            elide: Text.ElideRight
            text: I18n.t("Gửi tới ", "Send to ") + ZaloClient.currentConversationName
            font.pixelSize: Theme.fontCaption
            color: ThemeManager.secondaryTextColor
        }
    }
}
