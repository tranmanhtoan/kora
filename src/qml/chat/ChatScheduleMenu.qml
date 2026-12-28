pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ZPopupMenu {
    id: scheduleMenu
    objectName: "scheduleMenu"
    property real anchorX: 0
    property real anchorY: 0
    property bool hasText: false
    property real tonightMs: 0
    property real tomorrowMs: 0
    property real mondayMs: 0

    signal timeChosen(real atMs)
    signal customRequested()
    signal listRequested()

    x: anchorX - width
    y: anchorY - height - Theme.dp(4)

    onAboutToShow: {
        scheduleMenu.tonightMs = ZaloClient.chatController.scheduler.presetMs("tonight");
        scheduleMenu.tomorrowMs = ZaloClient.chatController.scheduler.presetMs("tomorrow");
        scheduleMenu.mondayMs = ZaloClient.chatController.scheduler.presetMs("monday");
    }

    function choose(atMs: real): void {
        scheduleMenu.close();
        scheduleMenu.timeChosen(atMs);
    }

    contentItem: ColumnLayout {
        spacing: 0

        ZMenuHeader { text: I18n.t("Gửi sau…", "Send later…") }

        ZMenuRow {
            objectName: "scheduleTonight"
            visible: scheduleMenu.tonightMs > 0
            enabled: scheduleMenu.hasText
            label: I18n.t("Tối nay", "Tonight")
            shortcut: TextUtils.formatLocalTime(scheduleMenu.tonightMs, "HH:mm")
            onTriggered: scheduleMenu.choose(scheduleMenu.tonightMs)
        }

        ZMenuRow {
            objectName: "scheduleTomorrow"
            enabled: scheduleMenu.hasText
            label: I18n.t("Sáng mai", "Tomorrow morning")
            shortcut: TextUtils.formatLocalTime(scheduleMenu.tomorrowMs, "HH:mm dd/MM")
            onTriggered: scheduleMenu.choose(scheduleMenu.tomorrowMs)
        }

        ZMenuRow {
            objectName: "scheduleMonday"
            enabled: scheduleMenu.hasText
            label: I18n.t("Sáng thứ Hai", "Monday morning")
            shortcut: TextUtils.formatLocalTime(scheduleMenu.mondayMs, "HH:mm dd/MM")
            onTriggered: scheduleMenu.choose(scheduleMenu.mondayMs)
        }

        ZMenuRow {
            objectName: "scheduleCustom"
            icon: "clock"
            label: I18n.t("Chọn ngày giờ…", "Pick date and time…")
            onTriggered: {
                scheduleMenu.close();
                scheduleMenu.customRequested();
            }
        }

        ZMenuDivider {}

        ZMenuRow {
            objectName: "scheduleList"
            icon: "reminder"
            label: I18n.t("Tin đã hẹn", "Scheduled messages")
            onTriggered: {
                scheduleMenu.close();
                scheduleMenu.listRequested();
            }
        }
    }
}
