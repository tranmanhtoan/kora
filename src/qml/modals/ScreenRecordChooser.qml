pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

Item {
    id: root
    objectName: "screenRecordChooser"

    ZModalScrim {
        onDismissed: ScreenRecorder.cancel()
    }

    ZModalCard {
        id: card
        width: Math.min(root.width - Theme.dp(32), Theme.dp(440))
        height: Math.min(root.height - Theme.dp(32), card.contentImplicitHeight + card.contentMargins * 2)
        title: I18n.t("Quay màn hình", "Record the screen")
        headerIcon: "record"
        contentSpacing: Theme.dp(4)
        onCloseRequested: ScreenRecorder.cancel()

        Repeater {
            model: VariantRowModel { rows: ScreenRecorder.monitors }
            ZMenuRow {
                required property string title
                required property string detail
                required property real handle
                objectName: "screenRecordMonitorRow"
                icon: "laptop"
                label: title + " · " + detail
                onTriggered: ScreenRecorder.recordMonitor(handle)
            }
        }

        ZMenuRow {
            objectName: "screenRecordRegionRow"
            icon: "crop"
            label: I18n.t("Chọn một vùng", "Pick an area")
            onTriggered: ScreenRecorder.recordRegion()
        }

        ZText {
            Layout.topMargin: Theme.dp(8)
            text: I18n.t("Một cửa sổ", "A window")
            font.pixelSize: Theme.fontCaption
            color: ThemeManager.secondaryTextColor
        }

        ListView {
            id: windowList
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: Math.min(windowList.contentHeight, Theme.dp(204))
            Layout.minimumHeight: Theme.dp(34)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: VariantRowModel { rows: ScreenRecorder.windows }
            delegate: ZMenuRow {
                required property string title
                required property real handle
                objectName: "screenRecordWindowRow"
                width: windowList.width
                icon: "window_maximize"
                label: title
                onTriggered: ScreenRecorder.recordWindow(handle)
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: Theme.dp(8)
            spacing: Theme.dp(10)

            ZIcon {
                name: ScreenRecorder.systemSound ? "volume" : "volume_off"
                size: 18
                color: ThemeManager.secondaryTextColor
            }
            ZText {
                Layout.fillWidth: true
                text: I18n.t("Tiếng máy tính", "Computer sound")
            }
            ZSwitch {
                objectName: "screenRecordSystemSwitch"
                checked: ScreenRecorder.systemSound
                onToggled: function(on: bool): void { ScreenRecorder.systemSound = on; }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.dp(10)

            ZIcon {
                name: ScreenRecorder.microphone ? "mic" : "mic_off"
                size: 18
                color: ThemeManager.secondaryTextColor
            }
            ZText {
                Layout.fillWidth: true
                text: I18n.t("Micro", "Microphone")
            }
            ZSwitch {
                objectName: "screenRecordMicSwitch"
                checked: ScreenRecorder.microphone
                onToggled: function(on: bool): void { ScreenRecorder.microphone = on; }
            }
        }

        ZText {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: I18n.t("Quay tối đa 5 phút. Xong rồi bạn xem lại, cắt bớt rồi mới gửi.",
                         "Up to 5 minutes. When done you watch it, trim it, then send it.")
            font.pixelSize: Theme.fontCaption
            color: ThemeManager.secondaryTextColor
        }
    }
}
