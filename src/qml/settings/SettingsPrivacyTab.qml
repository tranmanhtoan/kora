pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ColumnLayout {
    id: privacyTab
    spacing: 12
    readonly property string hideShortcut: ZaloClient.shortcuts.primaryText("privacy.antiPeeking") || "Ctrl+Shift+H"

    SettingsSectionTitle { text: I18n.t("Trên máy này", "On this computer") }

    SettingsGroupCard {
        objectName: "privacyLocalSwitches"

        SettingsToggleRow {
            grouped: true
            title: I18n.t("Ẩn trạng thái đang soạn tin", "Hide typing status")
            checked: ZaloClient.blockTyping
            onToggled: function(value: bool): void { ZaloClient.blockTyping = value; }
        }
        SettingsToggleRow {
            grouped: true
            title: I18n.t("Ẩn trạng thái đã nhận", "Hide delivered status")
            checked: ZaloClient.blockDelivered
            onToggled: function(value: bool): void { ZaloClient.blockDelivered = value; }
        }
        SettingsToggleRow {
            grouped: true
            title: I18n.t("Ẩn trạng thái đã xem", "Hide seen status")
            checked: ZaloClient.blockSeen
            onToggled: function(value: bool): void { ZaloClient.blockSeen = value; }
        }
        SettingsToggleRow {
            grouped: true
            title: I18n.t("Chống nhìn trộm (ZaDark mode)", "Anti-peeking (ZaDark mode)")
            subtitle: I18n.t("Ẩn thông tin nhạy cảm, tự hiện khi rê chuột · bật/tắt nhanh bằng %1",
                             "Masks sensitive content, reveals on hover · toggle with %1").arg(privacyTab.hideShortcut)
            checked: ZaloClient.antiPeeking
            onToggled: function(value: bool): void { ZaloClient.setAntiPeeking(value); }
        }
        SettingsToggleRow {
            grouped: true
            visible: ZaloClient.antiPeeking
            title: I18n.t("Ẩn tin nhắn mới nhất ở danh sách", "Hide latest message previews")
            subtitle: I18n.t("Che dòng xem trước tin nhắn ở cột hội thoại cho đến khi rê chuột",
                             "Masks message previews in the conversation list until hovered")
            checked: ZaloClient.antiPeekHideLatestMessage
            onToggled: function(value: bool): void { ZaloClient.setAntiPeekHideLatestMessage(value); }
        }
        SettingsToggleRow {
            grouped: true
            visible: ZaloClient.antiPeeking
            title: I18n.t("Ẩn tên & ảnh đại diện hội thoại", "Hide conversation names & avatars")
            subtitle: I18n.t("Che tên và làm mờ ảnh đại diện ở danh sách, thanh tiêu đề và khung chat",
                             "Masks names and dims avatars in the sidebar, header, and chat thread")
            checked: ZaloClient.antiPeekHideConvIdentity
            onToggled: function(value: bool): void { ZaloClient.setAntiPeekHideConvIdentity(value); }
        }
        SettingsToggleRow {
            grouped: true
            visible: ZaloClient.antiPeeking
            title: I18n.t("Ẩn nội dung tin nhắn trong khung chat", "Hide messages in chat thread")
            subtitle: I18n.t("Che kín nội dung tin nhắn trong khung chat, rê chuột vào từng tin để đọc",
                             "Hides chat message contents until you hover over individual messages")
            checked: ZaloClient.antiPeekHideThreadMessages
            onToggled: function(value: bool): void { ZaloClient.setAntiPeekHideThreadMessages(value); }
        }
    }

    SettingsSectionTitle {
        Layout.topMargin: Theme.dp(8)
        text: I18n.t("Trên mọi thiết bị", "On all devices")
    }

    SettingsGroupCard {
        objectName: "privacyAccountSwitches"

        SettingsToggleRow {
            grouped: true
            title: I18n.t("Hiện trạng thái hoạt động", "Show active status")
            checked: ZaloClient.showOnlineStatus
            onToggled: function(value: bool): void { ZaloClient.setServerSetting("show_online_status", value ? 1 : 0); }
        }
        SettingsToggleRow {
            grouped: true
            title: I18n.t("Hiện trạng thái đã xem", "Show seen status")
            checked: ZaloClient.displaySeenStatus
            onToggled: function(value: bool): void { ZaloClient.setServerSetting("display_seen_status", value ? 1 : 0); }
        }
        SettingsToggleRow {
            grouped: true
            title: I18n.t("Nhận tin nhắn từ người lạ", "Receive messages from strangers")
            checked: ZaloClient.receiveStrangerMessage
            onToggled: function(value: bool): void { ZaloClient.setServerSetting("receive_message", value ? 1 : 2); }
        }
        SettingsToggleRow {
            grouped: true
            title: I18n.t("Nhận cuộc gọi từ người lạ", "Accept calls from strangers")
            checked: ZaloClient.acceptStrangerCall
            onToggled: function(value: bool): void { ZaloClient.setServerSetting("accept_stranger_call", value ? 3 : 2); }
        }
        SettingsToggleRow {
            grouped: true
            title: I18n.t("Hiện tôi trong gợi ý kết bạn", "Show me in friend suggestions")
            checked: ZaloClient.displayOnRecommendFriend
            onToggled: function(value: bool): void { ZaloClient.setServerSetting("display_on_recommend_friend", value ? 1 : 0); }
        }
        SettingsToggleRow {
            grouped: true
            title: I18n.t("Kết bạn qua số điện thoại", "Friend requests by phone number")
            checked: ZaloClient.addFriendViaPhone
            onToggled: function(value: bool): void { ZaloClient.setServerSetting("add_friend_via_phone", value ? 1 : 0); }
        }
        SettingsToggleRow {
            grouped: true
            title: I18n.t("Kết bạn qua mã QR", "Friend requests by QR code")
            checked: ZaloClient.addFriendViaQr
            onToggled: function(value: bool): void { ZaloClient.setServerSetting("add_friend_via_qr", value ? 1 : 0); }
        }
        SettingsToggleRow {
            grouped: true
            title: I18n.t("Kết bạn qua nhóm chung", "Friend requests by common groups")
            checked: ZaloClient.addFriendViaGroup
            onToggled: function(value: bool): void { ZaloClient.setServerSetting("add_friend_via_group", value ? 1 : 0); }
        }
    }
}
