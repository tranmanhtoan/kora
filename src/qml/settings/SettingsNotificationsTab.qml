pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ColumnLayout {
    id: notificationsTab
    property var systemSounds
    spacing: 12

    OptionListModel { id: messageSoundOptions }
    OptionListModel { id: ringtoneOptions }
    OptionListModel { id: ringbackOptions }

    function appendCustomSound(list: OptionListModel, key: string): void {
        if (key.length === 0 || list.indexOfValue(key) >= 0) return;
        const name = ZaloClient.customSoundLabel(key);
        if (name !== "") list.append(key, I18n.t("Tệp tùy chỉnh: %1", "Custom: %1").arg(name));
    }

    function refreshSoundOptions(): void {
        messageSoundOptions.clear();
        messageSoundOptions.append("pop", I18n.t("Bong bóng pop", "Pop"));
        messageSoundOptions.append("bubble", I18n.t("Bọt nước", "Bubble"));
        messageSoundOptions.append("chime", I18n.t("Chuông thanh", "Chime"));
        messageSoundOptions.append("bell", I18n.t("Chuông ngân", "Bell"));
        messageSoundOptions.append("digital", I18n.t("Kỹ thuật số", "Digital"));
        messageSoundOptions.append("positive", I18n.t("Tích cực", "Positive"));
        messageSoundOptions.append("confirm", I18n.t("Xác nhận", "Confirm"));
        messageSoundOptions.append("magic", I18n.t("Phép thuật", "Magic"));
        messageSoundOptions.appendKeyLabelRows(notificationsTab.systemSounds);
        notificationsTab.appendCustomSound(messageSoundOptions, ZaloClient.selectedNotiSound);

        ringtoneOptions.clear();
        ringtoneOptions.append("classic", I18n.t("Điện thoại văn phòng (mặc định)", "Classic (default)"));
        ringtoneOptions.append("marimba", I18n.t("Marimba du dương", "Marimba"));
        ringtoneOptions.append("digital_ring", I18n.t("Chuông kỹ thuật số", "Digital Ring"));
        ringtoneOptions.append("soft", I18n.t("Giai điệu nhẹ nhàng", "Soft"));
        ringtoneOptions.appendKeyLabelRows(notificationsTab.systemSounds);
        notificationsTab.appendCustomSound(ringtoneOptions, ZaloClient.selectedRingtone);

        ringbackOptions.clear();
        ringbackOptions.append("classic", I18n.t("Điện thoại văn phòng (mặc định)", "Classic (default)"));
        ringbackOptions.append("marimba", I18n.t("Marimba du dương", "Marimba"));
        ringbackOptions.append("digital_ring", I18n.t("Chuông kỹ thuật số", "Digital Ring"));
        ringbackOptions.append("soft", I18n.t("Giai điệu nhẹ nhàng", "Soft"));
        ringbackOptions.append("none", I18n.t("Tắt âm chờ", "Off (silent)"));
        ringbackOptions.appendKeyLabelRows(notificationsTab.systemSounds);
        notificationsTab.appendCustomSound(ringbackOptions, ZaloClient.selectedRingback);
    }

    Component.onCompleted: notificationsTab.refreshSoundOptions()
    onSystemSoundsChanged: notificationsTab.refreshSoundOptions()

    Connections {
        target: I18n
        function onLanguageChanged(): void { notificationsTab.refreshSoundOptions() }
    }
    Connections {
        target: ZaloClient
        function onSoundSettingsChanged(): void { notificationsTab.refreshSoundOptions() }
    }

    SettingsSectionTitle { text: I18n.t("Thông báo", "Notifications") }

    SettingsGroupCard {
        objectName: "notificationSwitches"

        SettingsToggleRow {
            objectName: "notifyNewMessageToggle"
            grouped: true
            title: I18n.t("Tin nhắn mới", "New messages")
            checked: ZaloClient.notifyNewMessage
            onToggled: function(value: bool): void { ZaloClient.notifyNewMessage = value; }
        }
        SettingsToggleRow {
            objectName: "notifyReactionsToggle"
            grouped: true
            title: I18n.t("Cảm xúc với tin nhắn của bạn", "Reactions to your messages")
            checked: ZaloClient.notifyReactions
            onToggled: function(value: bool): void { ZaloClient.setNotifyReactions(value); }
        }
        SettingsToggleRow {
            objectName: "notifyFriendRequestsToggle"
            grouped: true
            title: I18n.t("Lời mời kết bạn", "Friend requests")
            checked: ZaloClient.notifyFriendRequests
            onToggled: function(value: bool): void { ZaloClient.notifyFriendRequests = value; }
        }
        SettingsToggleRow {
            objectName: "notifyWhileOpenToggle"
            grouped: true
            title: I18n.t("Báo tin nhắn cả khi đang mở Kora", "Notify about messages while Kora is open")
            checked: ZaloClient.notifyWhileOpen
            onToggled: function(value: bool): void { ZaloClient.notifyWhileOpen = value; }
        }
        SettingsToggleRow {
            objectName: "notifyPreviewToggle"
            grouped: true
            title: I18n.t("Hiện tên và nội dung trong thông báo", "Show names and text in notifications")
            locked: Policy.isLocked("NotificationPreview")
            checked: NotificationRules.preview
            onToggled: function(value: bool): void { NotificationRules.preview = value; }
        }
    }

    SettingsQuietSection {
        Layout.fillWidth: true
    }

    SettingsSectionTitle {
        Layout.topMargin: Theme.dp(8)
        text: I18n.t("Pop-up nổi (Kora)", "Floating Pop-ups (Kora)")
    }

    SettingsGroupCard {
        objectName: "popupControlsCard"

        SettingsToggleRow {
            grouped: true
            title: I18n.t("Dùng pop-up nổi kiểm soát được", "Use controllable floating pop-ups")
            checked: PopupNotifications.enabled
            onToggled: function(value: bool): void { PopupNotifications.enabled = value; }
        }

        ColumnLayout {
            visible: PopupNotifications.enabled
            Layout.fillWidth: true
            Layout.margins: Theme.dp(12)
            spacing: Theme.dp(10)

            ZText {
                text: I18n.t("Vị trí góc màn hình", "Screen corner")
                font.pixelSize: Theme.fontSmall
                color: ThemeManager.secondaryTextColor
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.dp(6)
                SettingsSegmentedOption {
                    label: I18n.t("Trên phải", "Top right")
                    selected: PopupNotifications.position === "top-right"
                    onChosen: PopupNotifications.position = "top-right"
                }
                SettingsSegmentedOption {
                    label: I18n.t("Dưới phải", "Bottom right")
                    selected: PopupNotifications.position === "bottom-right"
                    onChosen: PopupNotifications.position = "bottom-right"
                }
                SettingsSegmentedOption {
                    label: I18n.t("Trên trái", "Top left")
                    selected: PopupNotifications.position === "top-left"
                    onChosen: PopupNotifications.position = "top-left"
                }
                SettingsSegmentedOption {
                    label: I18n.t("Dưới trái", "Bottom left")
                    selected: PopupNotifications.position === "bottom-left"
                    onChosen: PopupNotifications.position = "bottom-left"
                }
            }

            ZText {
                text: I18n.t("Thời gian tự ẩn", "Auto-dismiss duration")
                font.pixelSize: Theme.fontSmall
                color: ThemeManager.secondaryTextColor
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.dp(6)
                SettingsSegmentedOption {
                    label: "3s"
                    selected: PopupNotifications.durationSeconds === 3
                    onChosen: PopupNotifications.durationSeconds = 3
                }
                SettingsSegmentedOption {
                    label: "6s"
                    selected: PopupNotifications.durationSeconds === 6
                    onChosen: PopupNotifications.durationSeconds = 6
                }
                SettingsSegmentedOption {
                    label: "10s"
                    selected: PopupNotifications.durationSeconds === 10
                    onChosen: PopupNotifications.durationSeconds = 10
                }
                SettingsSegmentedOption {
                    label: I18n.t("Giữ mãi", "Sticky")
                    selected: PopupNotifications.durationSeconds === 0
                    onChosen: PopupNotifications.durationSeconds = 0
                }
            }

            ZText {
                text: I18n.t("Số pop-up tối đa cùng lúc", "Maximum visible pop-ups")
                font.pixelSize: Theme.fontSmall
                color: ThemeManager.secondaryTextColor
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.dp(6)
                SettingsSegmentedOption {
                    label: "1"
                    selected: PopupNotifications.maxVisible === 1
                    onChosen: PopupNotifications.maxVisible = 1
                }
                SettingsSegmentedOption {
                    label: "2"
                    selected: PopupNotifications.maxVisible === 2
                    onChosen: PopupNotifications.maxVisible = 2
                }
                SettingsSegmentedOption {
                    label: "3"
                    selected: PopupNotifications.maxVisible === 3
                    onChosen: PopupNotifications.maxVisible = 3
                }
                SettingsSegmentedOption {
                    label: "5"
                    selected: PopupNotifications.maxVisible === 5
                    onChosen: PopupNotifications.maxVisible = 5
                }
            }
        }

        SettingsToggleRow {
            visible: PopupNotifications.enabled
            grouped: true
            title: I18n.t("Gom tin nhắn dồn cùng hội thoại", "Coalesce rapid messages from same chat")
            checked: PopupNotifications.coalesceBursts
            onToggled: function(value: bool): void { PopupNotifications.coalesceBursts = value; }
        }

        SettingsToggleRow {
            visible: PopupNotifications.enabled
            grouped: true
            title: I18n.t("Trả lời nhanh ngay trên pop-up", "Quick reply directly inside pop-up")
            checked: PopupNotifications.inlineReplyEnabled
            onToggled: function(value: bool): void { PopupNotifications.inlineReplyEnabled = value; }
        }

        RowLayout {
            visible: PopupNotifications.enabled
            Layout.fillWidth: true
            Layout.margins: Theme.dp(12)
            spacing: Theme.dp(8)

            ZButton {
                variant: "tonal"
                text: I18n.t("Thử Pop-up ngay", "Test Pop-up now")
                onClicked: PopupNotifications.sendTestPopup()
            }
            ZButton {
                variant: "secondary"
                visible: PopupNotifications.count > 0
                text: I18n.t("Đóng tất cả", "Dismiss all")
                onClicked: PopupNotifications.dismissAll()
            }
            Item { Layout.fillWidth: true }
        }
    }

    SettingsSectionTitle {
        Layout.topMargin: Theme.dp(8)
        text: I18n.t("Âm thanh", "Sounds")
    }

    SettingsGroupCard {
        SettingsToggleRow {
            objectName: "notifySoundToggle"
            grouped: true
            title: I18n.t("Phát âm thanh khi có thông báo", "Play a sound for notifications")
            checked: ZaloClient.notifySound
            onToggled: function(value: bool): void { ZaloClient.notifySound = value; }
        }
        SettingsSoundPicker {
            objectName: "messageSoundPicker"
            visible: ZaloClient.notifySound
            title: I18n.t("Âm báo tin nhắn", "Message sound")
            soundType: "noti"
            selectedKey: ZaloClient.selectedNotiSound
            onPicked: function(key: string): void { ZaloClient.selectedNotiSound = key; }
            options: messageSoundOptions
        }
        SettingsSoundPicker {
            title: I18n.t("Chuông cuộc gọi đến", "Incoming call ringtone")
            soundType: "ringtone"
            selectedKey: ZaloClient.selectedRingtone
            onPicked: function(key: string): void { ZaloClient.selectedRingtone = key; }
            options: ringtoneOptions
        }
        SettingsSoundPicker {
            objectName: "outgoingRingbackPicker"
            title: I18n.t("Nhạc chờ cuộc gọi đi", "Outgoing call ringback")
            soundType: "ringback"
            selectedKey: ZaloClient.selectedRingback
            onPicked: function(key: string): void { ZaloClient.selectedRingback = key; }
            options: ringbackOptions
        }
    }
}
