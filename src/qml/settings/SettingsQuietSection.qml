pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ColumnLayout {
    id: quietSection
    objectName: "quietSection"
    spacing: 12

    readonly property bool inUse: NotificationRules.enabled || NotificationRules.quiet
    readonly property list<string> dayLabels: [
        I18n.t("T2", "Mon"), I18n.t("T3", "Tue"), I18n.t("T4", "Wed"), I18n.t("T5", "Thu"),
        I18n.t("T6", "Fri"), I18n.t("T7", "Sat"), I18n.t("CN", "Sun")
    ]

    SettingsSectionTitle {
        Layout.topMargin: Theme.dp(8)
        text: I18n.t("Giờ yên lặng", "Quiet hours")
    }

    SettingsGroupCard {
        SettingsToggleRow {
            objectName: "quietEnabledToggle"
            grouped: true
            title: I18n.t("Bật giờ yên lặng", "Turn on quiet hours")
            subtitle: I18n.t("Trong khung giờ này Noza không hiện thông báo và không kêu, tin chưa đọc vẫn được đếm",
                             "No notifications or sounds in these hours; unread counts keep working")
            checked: NotificationRules.enabled
            onToggled: function(value: bool): void { NotificationRules.enabled = value; }
        }

        RowLayout {
            objectName: "quietTimeRow"
            visible: NotificationRules.enabled
            Layout.fillWidth: true
            Layout.leftMargin: Theme.dp(16)
            Layout.rightMargin: Theme.dp(12)
            Layout.topMargin: Theme.dp(6)
            Layout.bottomMargin: Theme.dp(6)
            spacing: Theme.dp(8)

            ZText { text: I18n.t("Từ", "From") }

            ZComboBox {
                id: fromBox
                objectName: "quietFromBox"
                chromeMinimumWidth: Theme.dp(100)
                model: NotificationRules.timeChoices
                currentIndex: Math.floor(NotificationRules.from / 30)
                onActivated: function(index: int): void { NotificationRules.from = index * 30; }
            }

            ZText { text: I18n.t("đến", "to") }

            ZComboBox {
                id: toBox
                objectName: "quietToBox"
                chromeMinimumWidth: Theme.dp(100)
                model: NotificationRules.timeChoices
                currentIndex: Math.floor(NotificationRules.to / 30)
                onActivated: function(index: int): void { NotificationRules.to = index * 30; }
            }

            Item { Layout.fillWidth: true }
        }

        RowLayout {
            objectName: "quietDays"
            visible: NotificationRules.enabled
            Layout.fillWidth: true
            Layout.leftMargin: Theme.dp(16)
            Layout.rightMargin: Theme.dp(12)
            Layout.bottomMargin: Theme.dp(8)
            spacing: Theme.dp(4)

            Repeater {
                model: quietSection.dayLabels
                delegate: SettingsSegmentedOption {
                    id: dayOption
                    required property int index
                    required property string modelData
                    objectName: "quietDay" + dayOption.index
                    plain: true
                    label: dayOption.modelData
                    selected: (NotificationRules.days & (1 << dayOption.index)) !== 0
                    onChosen: NotificationRules.days = NotificationRules.days ^ (1 << dayOption.index)
                }
            }
        }

        SettingsToggleRow {
            objectName: "quietMentionsToggle"
            visible: quietSection.inUse
            grouped: true
            title: I18n.t("Vẫn báo khi được nhắc tên", "Still notify when you are mentioned")
            subtitle: I18n.t("Gồm cả tin trả lời tin nhắn của bạn", "Also replies to your messages")
            checked: NotificationRules.mentionsPass
            onToggled: function(value: bool): void { NotificationRules.mentionsPass = value; }
        }

        SettingsToggleRow {
            objectName: "quietCallsToggle"
            visible: quietSection.inUse
            grouped: true
            title: I18n.t("Cuộc gọi vẫn đổ chuông", "Calls still ring")
            checked: NotificationRules.callsRing
            onToggled: function(value: bool): void { NotificationRules.callsRing = value; }
        }

        RowLayout {
            visible: quietSection.inUse
            Layout.fillWidth: true
            Layout.leftMargin: Theme.dp(16)
            Layout.rightMargin: Theme.dp(12)
            Layout.topMargin: Theme.dp(6)
            Layout.bottomMargin: Theme.dp(6)
            spacing: Theme.dp(12)

            ZText {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: I18n.t("Hội thoại luôn được báo: %1", "Chats that always notify: %1")
                      .arg(NotificationRules.passChats.length)
            }

            ZButton {
                objectName: "quietChatsButton"
                variant: "secondary"
                text: I18n.t("Chọn…", "Choose…")
                onClicked: chatsDialog.start()
            }
        }
    }

    SettingsQuietChatsDialog {
        id: chatsDialog
    }
}
