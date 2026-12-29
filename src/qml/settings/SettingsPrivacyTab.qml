pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Effects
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
            subtitle: I18n.t("Làm mờ thông tin nhạy cảm, tự hiện khi rê chuột · bật/tắt nhanh bằng %1",
                             "Blurs sensitive content, reveals on hover · toggle with %1").arg(privacyTab.hideShortcut)
            checked: ZaloClient.antiPeeking
            onToggled: function(value: bool): void { ZaloClient.setAntiPeeking(value); }
        }
        SettingsToggleRow {
            grouped: true
            visible: ZaloClient.antiPeeking
            title: I18n.t("Làm mờ tin nhắn mới nhất ở danh sách", "Blur latest message previews")
            subtitle: I18n.t("Làm mờ dòng xem trước tin nhắn ở cột hội thoại cho đến khi rê chuột",
                             "Blurs message previews in the conversation list until hovered")
            checked: ZaloClient.antiPeekHideLatestMessage
            onToggled: function(value: bool): void { ZaloClient.setAntiPeekHideLatestMessage(value); }
        }
        SettingsToggleRow {
            grouped: true
            visible: ZaloClient.antiPeeking
            title: I18n.t("Làm mờ tên & ảnh đại diện hội thoại", "Blur conversation names & avatars")
            subtitle: I18n.t("Làm mờ tên và ảnh đại diện ở danh sách, thanh tiêu đề và khung chat",
                             "Blurs names and avatars in the sidebar, header, and chat thread")
            checked: ZaloClient.antiPeekHideConvIdentity
            onToggled: function(value: bool): void { ZaloClient.setAntiPeekHideConvIdentity(value); }
        }
        SettingsToggleRow {
            grouped: true
            visible: ZaloClient.antiPeeking
            title: I18n.t("Làm mờ nội dung tin nhắn trong khung chat", "Blur messages in chat thread")
            subtitle: I18n.t("Làm mờ toàn bộ khung chat, rê chuột vào khung chat để xem rõ",
                             "Blurs the entire chat thread; hover over the chat area to reveal all messages")
            checked: ZaloClient.antiPeekHideThreadMessages
            onToggled: function(value: bool): void { ZaloClient.setAntiPeekHideThreadMessages(value); }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.dp(16)
            Layout.rightMargin: Theme.dp(16)
            Layout.topMargin: Theme.dp(8)
            Layout.bottomMargin: Theme.dp(12)
            spacing: Theme.dp(10)
            visible: ZaloClient.antiPeeking

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                RowLayout {
                    Layout.fillWidth: true
                    ZText {
                        text: I18n.t("Độ mờ (kiểu ZaDark)", "Blur intensity (ZaDark style)")
                        font.pixelSize: Theme.fontBody
                    }
                    Item { Layout.fillWidth: true }
                    ZText {
                        text: ZaloClient.antiPeekBlurRadius + " px"
                        font.pixelSize: Theme.fontSmall
                        color: ThemeManager.secondaryTextColor
                    }
                }

                ZSlider {
                    id: blurRadiusSlider
                    Layout.fillWidth: true
                    from: 0
                    to: 24
                    stepSize: 1
                    value: ZaloClient.antiPeekBlurRadius
                    onMoved: ZaloClient.setAntiPeekBlurRadius(Math.round(value))
                    background: Rectangle {
                        id: blurTrack
                        x: blurRadiusSlider.leftPadding
                        y: blurRadiusSlider.topPadding + blurRadiusSlider.availableHeight / 2 - height / 2
                        implicitWidth: 200
                        implicitHeight: 4
                        width: blurRadiusSlider.availableWidth
                        height: implicitHeight
                        radius: height / 2
                        color: ThemeManager.borderColor
                        Rectangle {
                            width: blurRadiusSlider.visualPosition * blurTrack.width
                            height: blurTrack.height
                            color: Theme.zaloBlue
                            radius: height / 2
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                RowLayout {
                    Layout.fillWidth: true
                    ZText {
                        text: I18n.t("Độ che phủ dịu mắt", "Soft cover veil")
                        font.pixelSize: Theme.fontBody
                    }
                    Item { Layout.fillWidth: true }
                    ZText {
                        text: Math.round(ZaloClient.antiPeekOverlayOpacity * 100) + "%"
                        font.pixelSize: Theme.fontSmall
                        color: ThemeManager.secondaryTextColor
                    }
                }

                ZSlider {
                    id: veilOpacitySlider
                    Layout.fillWidth: true
                    from: 0.0
                    to: 0.85
                    stepSize: 0.05
                    value: ZaloClient.antiPeekOverlayOpacity
                    onMoved: ZaloClient.setAntiPeekOverlayOpacity(value)
                    background: Rectangle {
                        id: veilTrack
                        x: veilOpacitySlider.leftPadding
                        y: veilOpacitySlider.topPadding + veilOpacitySlider.availableHeight / 2 - height / 2
                        implicitWidth: 200
                        implicitHeight: 4
                        width: veilOpacitySlider.availableWidth
                        height: implicitHeight
                        radius: height / 2
                        color: ThemeManager.borderColor
                        Rectangle {
                            width: veilOpacitySlider.visualPosition * veilTrack.width
                            height: veilTrack.height
                            color: Theme.zaloBlue
                            radius: height / 2
                        }
                    }
                }
            }

            Rectangle {
                id: previewBox
                Layout.fillWidth: true
                Layout.preferredHeight: Theme.dp(76)
                radius: Theme.corner(10)
                color: ThemeManager.chatBackgroundColor
                border.width: 1
                border.color: ThemeManager.borderColor
                clip: true

                HoverHandler { id: previewHover }

                property real previewBlur: previewHover.hovered ? 0.0 : (ZaloClient.antiPeekBlurRadius / 24.0)
                property real previewVeil: previewHover.hovered ? 0.0 : ZaloClient.antiPeekOverlayOpacity
                Behavior on previewBlur {
                    enabled: !Theme.reducedMotion
                    NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
                }
                Behavior on previewVeil {
                    enabled: !Theme.reducedMotion
                    NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.dp(10)
                    spacing: Theme.dp(6)
                    layer.enabled: previewBox.previewBlur > 0.005
                    layer.smooth: true
                    layer.effect: MultiEffect {
                        blurEnabled: true
                        blurMax: 24
                        blur: previewBox.previewBlur
                        autoPaddingEnabled: false
                    }

                    Rectangle {
                        radius: Theme.corner(10)
                        color: ThemeManager.chatBubbleTheir
                        implicitWidth: sampleInText.implicitWidth + Theme.dp(18)
                        implicitHeight: Theme.dp(24)
                        ZText {
                            id: sampleInText
                            anchors.centerIn: parent
                            text: I18n.t("Hợp đồng mới gửi qua email rồi nhé", "Just sent the contract over email")
                            font.pixelSize: Theme.fontSmall
                        }
                    }

                    Rectangle {
                        Layout.alignment: Qt.AlignRight
                        radius: Theme.corner(10)
                        color: ThemeManager.chatBubbleMine
                        implicitWidth: sampleOutText.implicitWidth + Theme.dp(18)
                        implicitHeight: Theme.dp(24)
                        ZText {
                            id: sampleOutText
                            anchors.centerIn: parent
                            text: I18n.t("Ok mình xem ngay đây 👍", "Got it, checking right now 👍")
                            font.pixelSize: Theme.fontSmall
                        }
                    }
                }

                Rectangle {
                    anchors.fill: parent
                    color: ThemeManager.chatBackgroundColor
                    opacity: previewBox.previewVeil
                    visible: opacity > 0.005
                    enabled: false
                }

                ZText {
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.dp(6)
                    text: previewHover.hovered
                          ? I18n.t("Đang hiện rõ", "Revealed")
                          : I18n.t("Rê chuột để xem thử", "Hover to preview")
                    font.pixelSize: Theme.fontTiny
                    color: ThemeManager.secondaryTextColor
                }
            }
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
