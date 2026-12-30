pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import QtQuick.Layouts
import Zalos

RowLayout {
    id: root
    property IMessengerAdapter adapter: PlatformManager.currentAdapter
    readonly property bool compactMode: width < Theme.dp(680)
    property string replyTargetId: ""
    property string replyTargetSender: ""
    property string replyTargetText: ""
    spacing: 0

    function clearReply(): void {
        root.replyTargetId = "";
        root.replyTargetSender = "";
        root.replyTargetText = "";
    }

    onAdapterChanged: root.clearReply()

    Shortcut {
        sequence: "Esc"
        enabled: root.visible && !UiWindow.anyModalOpen && !ImageViewerState.open && !PdfOpener.open
                 && !ZaloClient.appLock.locked && root.replyTargetId !== ""
        onActivated: root.clearReply()
    }

    ZFilePicker {
        id: attachmentPicker
        title: I18n.t("Chọn tệp hoặc hình ảnh để gửi", "Select image or file to send")
        fileMode: ZFilePicker.OpenFile
        onAccepted: {
            if (!root.adapter || root.adapter.selectedConversationId === "") return;
            const path = attachmentPicker.selectedFile.toString();
            if (path !== "") {
                if (root.adapter.sendAttachment(root.adapter.selectedConversationId, path, composerInput.text)) {
                    composerInput.text = "";
                    root.clearReply();
                }
            }
        }
    }

    // ─── Left Conversation Pane ────────────────────────────────────────────────
    Rectangle {
        id: sidebarPane
        visible: !root.compactMode || (root.adapter && root.adapter.connected && root.adapter.selectedConversationId === "")
        Layout.preferredWidth: root.compactMode ? -1 : Theme.sidebarWidth
        Layout.fillWidth: root.compactMode
        Layout.minimumWidth: Theme.dp(240)
        Layout.maximumWidth: root.compactMode ? -1 : Theme.sidebarMaxWidth
        Layout.fillHeight: true
        color: ThemeManager.surfaceColor

        Rectangle {
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.right: parent.right
            width: 1
            color: ThemeManager.borderColor
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.rightMargin: 1
            spacing: 0

            // Header
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: Theme.dp(58)

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.dp(14)
                    anchors.rightMargin: Theme.dp(10)
                    spacing: Theme.dp(10)

                    Rectangle {
                        Layout.preferredWidth: Theme.dp(30)
                        Layout.preferredHeight: Theme.dp(30)
                        radius: Theme.radiusSmall
                        color: root.adapter ? root.adapter.accentColor : Theme.zaloBlue

                        ZIcon {
                            anchors.centerIn: parent
                            name: root.adapter ? root.adapter.iconName : "chat"
                            size: 17
                            color: "#FFFFFF"
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1

                        ZText {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            font.pixelSize: Theme.fontSubtitle
                            font.weight: Font.DemiBold
                            text: root.adapter ? root.adapter.displayName : ""
                        }

                        RowLayout {
                            spacing: 5
                            Rectangle {
                                Layout.preferredWidth: 7
                                Layout.preferredHeight: 7
                                radius: 4
                                color: root.adapter && root.adapter.connected ? "#22C55E"
                                       : (root.adapter && (root.adapter.connecting || root.adapter.connectionState === "waiting_auth")
                                          ? "#F59E0B" : ThemeManager.secondaryTextColor)
                            }
                            ZText {
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                font.pixelSize: Theme.fontTiny
                                color: ThemeManager.secondaryTextColor
                                text: root.adapter
                                      ? (root.adapter.connected && root.adapter.accountName !== ""
                                         ? root.adapter.accountName
                                         : (root.adapter.statusMessage !== "" ? root.adapter.statusMessage
                                            : I18n.t("Chưa kết nối", "Disconnected")))
                                      : ""
                            }
                        }
                    }

                    ZIconButton {
                        visible: root.adapter && root.adapter.connected
                        width: Theme.dp(30)
                        height: Theme.dp(30)
                        iconName: "refresh"
                        iconSize: 16
                        iconColor: ThemeManager.secondaryTextColor
                        tooltip: I18n.t("Làm mới danh sách chat", "Refresh chats")
                        onClicked: if (root.adapter) root.adapter.refreshConversations()
                    }

                    ZIconButton {
                        width: Theme.dp(30)
                        height: Theme.dp(30)
                        iconName: "settings"
                        iconSize: 16
                        iconColor: ThemeManager.secondaryTextColor
                        tooltip: I18n.t("Cài đặt kết nối", "Connection settings")
                        onClicked: ZaloClient.openSettings("connections")
                    }
                }

                Rectangle {
                    anchors.bottom: parent.bottom
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: 1
                    color: ThemeManager.dividerColor
                }
            }

            // Search bar
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: Theme.dp(46)

                Rectangle {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.dp(12)
                    anchors.rightMargin: Theme.dp(12)
                    anchors.topMargin: Theme.dp(8)
                    anchors.bottomMargin: Theme.dp(6)
                    radius: Theme.radiusSmall
                    color: ThemeManager.inputFillColor
                    border.width: 1
                    border.color: searchInput.activeFocus ? ThemeManager.focusRingColor : ThemeManager.borderColor

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.dp(8)
                        anchors.rightMargin: Theme.dp(8)
                        spacing: Theme.dp(6)

                        ZIcon {
                            name: "search"
                            size: 15
                            color: ThemeManager.secondaryTextColor
                        }

                        TextInput {
                            id: searchInput
                            Layout.fillWidth: true
                            verticalAlignment: TextInput.AlignVCenter
                            color: ThemeManager.textColor
                            selectionColor: ThemeManager.accentColor
                            selectedTextColor: "#FFFFFF"
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                            clip: true
                            onTextChanged: if (root.adapter) root.adapter.conversations.setSearchQuery(text)

                            ZText {
                                anchors.fill: parent
                                verticalAlignment: Text.AlignVCenter
                                visible: searchInput.text === ""
                                text: I18n.t("Tìm hội thoại...", "Search conversations...")
                                font.pixelSize: Theme.fontSmall
                                color: ThemeManager.secondaryTextColor
                            }
                        }
                    }
                }
            }

            // Conversations list
            ListView {
                id: convList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: root.adapter ? root.adapter.conversations : null
                spacing: Theme.dp(2)
                topMargin: Theme.dp(4)
                bottomMargin: Theme.dp(8)
                T.ScrollBar.vertical: ZScrollBar { policy: T.ScrollBar.AsNeeded }

                delegate: Rectangle {
                    id: convRow
                    required property string convId
                    required property string title
                    required property string lastMessage
                    required property string timestampStr
                    required property string avatarUrl
                    required property int unreadCount
                    readonly property bool selected: root.adapter && root.adapter.selectedConversationId === convRow.convId

                    width: convList.width - Theme.dp(12)
                    x: Theme.dp(6)
                    height: Theme.dp(62)
                    radius: Theme.radiusMedium
                    clip: true
                    color: convRow.selected ? ThemeManager.selectedColor
                           : (rowMouse.containsMouse ? ThemeManager.hoverColor : "transparent")
                    Behavior on color { ColorAnimation { duration: Theme.animFast } }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.dp(10)
                        anchors.rightMargin: Theme.dp(10)
                        spacing: Theme.dp(10)

                        ZAvatar {
                            size: 40
                            avatarUrl: convRow.avatarUrl
                            name: convRow.title
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Theme.dp(3)

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.dp(6)

                                ZText {
                                    Layout.fillWidth: true
                                    maximumLineCount: 1
                                    wrapMode: Text.NoWrap
                                    elide: Text.ElideRight
                                    font.weight: convRow.unreadCount > 0 ? Font.DemiBold : Font.Medium
                                    text: convRow.title
                                }

                                ZText {
                                    maximumLineCount: 1
                                    font.pixelSize: Theme.fontTiny
                                    color: ThemeManager.secondaryTextColor
                                    text: convRow.timestampStr
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.dp(6)

                                ZText {
                                    Layout.fillWidth: true
                                    maximumLineCount: 1
                                    wrapMode: Text.NoWrap
                                    elide: Text.ElideRight
                                    font.pixelSize: Theme.fontSmall
                                    color: convRow.unreadCount > 0 ? ThemeManager.textColor : ThemeManager.secondaryTextColor
                                    text: convRow.lastMessage
                                }

                                Rectangle {
                                    visible: convRow.unreadCount > 0
                                    Layout.preferredHeight: Theme.dp(18)
                                    Layout.preferredWidth: Math.max(Theme.dp(18), unreadLabel.implicitWidth + Theme.dp(10))
                                    radius: height / 2
                                    color: root.adapter ? root.adapter.accentColor : Theme.zaloBlue

                                    ZText {
                                        id: unreadLabel
                                        anchors.centerIn: parent
                                        font.pixelSize: Theme.fontMicro
                                        font.weight: Font.DemiBold
                                        color: "#FFFFFF"
                                        text: convRow.unreadCount > 99 ? "99+" : "" + convRow.unreadCount
                                    }
                                }
                            }
                        }
                    }

                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            root.clearReply();
                            if (root.adapter) root.adapter.selectConversation(convRow.convId);
                        }
                    }
                }

                ZText {
                    anchors.centerIn: parent
                    width: parent.width - Theme.dp(32)
                    visible: convList.count === 0
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    font.pixelSize: Theme.fontSmall
                    color: ThemeManager.secondaryTextColor
                    text: root.adapter && root.adapter.connected
                          ? I18n.t("Chưa có hội thoại nào được đồng bộ.", "No conversations synced yet.")
                          : I18n.t("Kết nối tài khoản ở khung bên phải để bắt đầu trò chuyện.", "Connect your account on the right to start chatting.")
                }
            }
        }
    }

    // ─── Right Chat / Onboarding Pane ──────────────────────────────────────────
    Rectangle {
        id: detailPane
        visible: !root.compactMode || !root.adapter || !root.adapter.connected || root.adapter.selectedConversationId !== ""
        Layout.fillWidth: true
        Layout.fillHeight: true
        color: ThemeManager.chatBackgroundColor
        gradient: Gradient {
            GradientStop { position: 0; color: ThemeManager.chatBackdropTopColor }
            GradientStop { position: 0.45; color: ThemeManager.chatBackgroundColor }
            GradientStop { position: 1; color: ThemeManager.chatBackdropBottomColor }
        }

        // 1) Auth / Connect Onboarding Card (when not connected)
        Flickable {
            id: authViewport
            anchors.fill: parent
            visible: !root.adapter || !root.adapter.connected
            clip: true
            contentWidth: width
            contentHeight: Math.max(height, authCard.height + Theme.dp(24))
            boundsBehavior: Flickable.StopAtBounds
            T.ScrollBar.vertical: ZScrollBar {}

            Rectangle {
                id: authCard
                anchors.centerIn: parent
                width: Math.max(0, Math.min(authViewport.width - Theme.dp(24), Theme.dp(440)))
                implicitHeight: authCol.implicitHeight + Theme.dp(44)
                height: implicitHeight
                radius: Theme.radiusLarge
                color: Theme.glassSurface
                border.width: 1
                border.color: Theme.glassBorder
                clip: true

                Rectangle {
                    visible: Theme.glassEnabled
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.leftMargin: Theme.dp(18)
                    anchors.rightMargin: Theme.dp(18)
                    height: 1
                    color: Theme.glassTopHighlight
                }

                ColumnLayout {
                    id: authCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: Theme.dp(22)
                    spacing: Theme.dp(14)

                    Rectangle {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: Theme.dp(54)
                        Layout.preferredHeight: Theme.dp(54)
                        radius: Theme.dp(14)
                        color: root.adapter ? root.adapter.accentColor : Theme.zaloBlue

                        ZIcon {
                            anchors.centerIn: parent
                            name: root.adapter ? root.adapter.iconName : "chat"
                            size: 28
                            color: "#FFFFFF"
                        }
                    }

                    ZText {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        font.pixelSize: Theme.fontTitle
                        font.weight: Font.DemiBold
                        text: root.adapter ? root.adapter.displayName : ""
                    }

                    ZText {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        font.pixelSize: Theme.fontSmall
                        color: ThemeManager.secondaryTextColor
                        text: root.adapter && root.adapter.authPrompt !== ""
                              ? root.adapter.authPrompt
                              : (root.adapter ? root.adapter.engineSummary : "")
                    }

                    // QR Code image (for Telegram QR, WhatsApp QR, LINE QR, MS Teams verification link)
                    Rectangle {
                        Layout.alignment: Qt.AlignHCenter
                        visible: root.adapter && (root.adapter.authStage === "qr" || root.adapter.authStage === "device_code")
                                 && root.adapter.qrImageUrl !== ""
                        Layout.preferredWidth: Theme.dp(200)
                        Layout.preferredHeight: Theme.dp(200)
                        radius: Theme.radiusMedium
                        color: "#FFFFFF"
                        border.width: 1
                        border.color: ThemeManager.borderColor

                        Image {
                            anchors.fill: parent
                            anchors.margins: Theme.dp(10)
                            source: root.adapter ? root.adapter.qrImageUrl : ""
                            smooth: false
                            fillMode: Image.PreserveAspectFit
                        }
                    }

                    ZText {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignHCenter
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        visible: root.adapter && root.adapter.authStage === "qr"
                                 && root.adapter.platformId === "telegram"
                                 && PlatformManager.telegram.qrSecondsRemaining > 0
                        font.pixelSize: Theme.fontTiny
                        color: ThemeManager.secondaryTextColor
                        text: I18n.t("Mã QR tự làm mới sau ", "QR refreshes in ")
                              + PlatformManager.telegram.qrSecondsRemaining
                              + I18n.t(" giây. Nếu điện thoại báo hết hạn, bấm Làm mới mã.",
                                       " s. If your phone says expired, tap Refresh QR.")
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignHCenter
                        visible: root.adapter && root.adapter.authStage === "qr"
                                 && root.adapter.platformId === "telegram"
                        spacing: Theme.dp(8)

                        ZButton {
                            text: I18n.t("Làm mới mã QR", "Refresh QR")
                            variant: "tonal"
                            implicitHeight: Theme.dp(30)
                            onClicked: PlatformManager.telegram.refreshQrAuth()
                        }

                        ZButton {
                            text: I18n.t("Dùng số điện thoại", "Use phone")
                            variant: "secondary"
                            implicitHeight: Theme.dp(30)
                            onClicked: PlatformManager.telegram.usePhoneAuth()
                        }
                    }

                    // Telegram quick setup checklist (when API ID / Hash is not configured yet)
                    Rectangle {
                        Layout.fillWidth: true
                        visible: root.adapter && root.adapter.platformId === "telegram"
                                 && !PlatformManager.telegram.credentialsConfigured
                        implicitHeight: tgQuickGuideCol.implicitHeight + Theme.dp(20)
                        radius: Theme.radiusMedium
                        color: ThemeManager.inputFillColor
                        border.width: 1
                        border.color: ThemeManager.borderColor

                        ColumnLayout {
                            id: tgQuickGuideCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: Theme.dp(12)
                            spacing: Theme.dp(6)

                            ZText {
                                Layout.fillWidth: true
                                font.pixelSize: Theme.fontSmall
                                font.weight: Font.DemiBold
                                text: I18n.t("Hướng dẫn nhanh để kết nối Telegram:", "Quick setup to connect Telegram:")
                            }
                            ZText {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                font.pixelSize: Theme.fontTiny
                                color: ThemeManager.secondaryTextColor
                                text: I18n.t("1. Mở my.telegram.org → đăng nhập bằng số điện thoại Telegram + mã gửi về app.",
                                             "1. Open my.telegram.org → sign in with your Telegram phone number + confirmation code.")
                            }
                            ZText {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                font.pixelSize: Theme.fontTiny
                                color: ThemeManager.secondaryTextColor
                                text: I18n.t("2. Vào API development tools → tạo ứng dụng (chọn Desktop) nếu chưa có.",
                                             "2. Open API development tools → create an app (select Desktop) if you don't have one.")
                            }
                            ZText {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                font.pixelSize: Theme.fontTiny
                                color: ThemeManager.secondaryTextColor
                                text: I18n.t("3. Sao chép App api_id & App api_hash dán vào Cài đặt → Kết nối → Telegram.",
                                             "3. Copy App api_id & App api_hash into Settings → Connections → Telegram.")
                            }
                            ZText {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                font.pixelSize: Theme.fontTiny
                                color: ThemeManager.secondaryTextColor
                                text: I18n.t("4. Bấm Kết nối ngay rồi đăng nhập bằng Quét QR hoặc Số điện thoại + OTP.",
                                             "4. Click Connect Now and sign in via QR code or Phone + OTP.")
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.topMargin: Theme.dp(4)
                                spacing: Theme.dp(8)

                                ZButton {
                                    text: I18n.t("Mở my.telegram.org", "Open my.telegram.org")
                                    variant: "tonal"
                                    implicitHeight: Theme.dp(28)
                                    onClicked: Qt.openUrlExternally("https://my.telegram.org/apps")
                                }
                                Item { Layout.fillWidth: true }
                            }
                        }
                    }

                    // Microsoft Teams quick setup checklist (when Client ID is not configured yet)
                    Rectangle {
                        Layout.fillWidth: true
                        visible: root.adapter && root.adapter.platformId === "teams"
                                 && !PlatformManager.teams.configured
                        implicitHeight: teamsQuickGuideCol.implicitHeight + Theme.dp(20)
                        radius: Theme.radiusMedium
                        color: ThemeManager.inputFillColor
                        border.width: 1
                        border.color: ThemeManager.borderColor

                        ColumnLayout {
                            id: teamsQuickGuideCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: Theme.dp(12)
                            spacing: Theme.dp(6)

                            ZText {
                                Layout.fillWidth: true
                                font.pixelSize: Theme.fontSmall
                                font.weight: Font.DemiBold
                                text: I18n.t("Hướng dẫn nhanh để kết nối MS Teams:", "Quick setup to connect MS Teams:")
                            }
                            ZText {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                font.pixelSize: Theme.fontTiny
                                color: ThemeManager.secondaryTextColor
                                text: I18n.t("1. Tạo App miễn phí tại Azure Portal → App registrations → New registration.",
                                             "1. Create a free app in Azure Portal → App registrations → New registration.")
                            }
                            ZText {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                font.pixelSize: Theme.fontTiny
                                color: ThemeManager.secondaryTextColor
                                text: I18n.t("2. Vào Authentication → bật Allow public client flows = Yes → Save.",
                                             "2. Open Authentication → enable Allow public client flows = Yes → Save.")
                            }
                            ZText {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                font.pixelSize: Theme.fontTiny
                                color: ThemeManager.secondaryTextColor
                                text: I18n.t("3. Vào API permissions → Microsoft Graph (Delegated) → thêm User.Read, Chat.ReadWrite, offline_access.",
                                             "3. Open API permissions → Microsoft Graph (Delegated) → add User.Read, Chat.ReadWrite, offline_access.")
                            }
                            ZText {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                font.pixelSize: Theme.fontTiny
                                color: ThemeManager.secondaryTextColor
                                text: I18n.t("4. Sao chép Application (client) ID dán vào Cài đặt → Kết nối → MS Teams rồi bấm Kết nối ngay.",
                                             "4. Copy Application (client) ID into Settings → Connections → MS Teams, then click Connect Now.")
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.topMargin: Theme.dp(4)
                                spacing: Theme.dp(8)

                                ZButton {
                                    text: I18n.t("Mở Azure Portal", "Open Azure Portal")
                                    variant: "tonal"
                                    implicitHeight: Theme.dp(28)
                                    onClicked: Qt.openUrlExternally("https://portal.azure.com/#view/Microsoft_AAD_RegisteredApps/ApplicationsListBlade")
                                }
                                Item { Layout.fillWidth: true }
                            }
                        }
                    }

                    // Microsoft Teams OAuth Device Code panel
                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: root.adapter && root.adapter.platformId === "teams"
                                 && root.adapter.authStage === "device_code"
                                 && PlatformManager.teams.userCode !== ""
                        spacing: Theme.dp(10)

                        Rectangle {
                            Layout.alignment: Qt.AlignHCenter
                            implicitWidth: deviceCodeText.implicitWidth + Theme.dp(32)
                            implicitHeight: Theme.dp(44)
                            radius: Theme.radiusMedium
                            color: ThemeManager.hoverColor
                            border.width: 1
                            border.color: PlatformManager.teams.accentColor

                            ZText {
                                id: deviceCodeText
                                anchors.centerIn: parent
                                mono: true
                                font.pixelSize: Theme.dp(20)
                                font.weight: Font.Bold
                                font.letterSpacing: 3
                                text: PlatformManager.teams.userCode
                            }
                        }

                        RowLayout {
                            Layout.alignment: Qt.AlignHCenter
                            spacing: Theme.dp(8)

                            ZButton {
                                text: I18n.t("Sao chép mã & Mở trình duyệt", "Copy Code & Open Browser")
                                variant: "primary"
                                onClicked: {
                                    PlatformManager.teams.copyUserCode();
                                    PlatformManager.teams.openVerificationPage();
                                }
                            }

                            ZButton {
                                text: I18n.t("Sao chép mã", "Copy Code")
                                variant: "secondary"
                                onClicked: PlatformManager.teams.copyUserCode()
                            }
                        }
                    }

                    // Auth input (Phone / OTP / 2FA Password)
                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: root.adapter && (root.adapter.authStage === "phone"
                                                  || root.adapter.authStage === "code"
                                                  || root.adapter.authStage === "password")
                        spacing: Theme.dp(8)

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: Theme.dp(36)
                            radius: Theme.radiusSmall
                            color: ThemeManager.inputFillColor
                            border.width: 1
                            border.color: authInput.activeFocus ? ThemeManager.focusRingColor : ThemeManager.borderColor

                            TextInput {
                                id: authInput
                                anchors.fill: parent
                                anchors.margins: Theme.dp(8)
                                verticalAlignment: TextInput.AlignVCenter
                                color: ThemeManager.textColor
                                selectionColor: ThemeManager.accentColor
                                selectedTextColor: "#FFFFFF"
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontBody
                                echoMode: root.adapter && root.adapter.authStage === "password"
                                          ? TextInput.Password : TextInput.Normal
                                clip: true
                                onAccepted: {
                                    if (root.adapter && text.trim() !== "") {
                                        root.adapter.submitAuthInput(text);
                                        text = "";
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.dp(8)

                            ZButton {
                                Layout.fillWidth: true
                                text: I18n.t("Tiếp tục", "Continue")
                                variant: "primary"
                                enabled: authInput.text.trim() !== ""
                                onClicked: {
                                    if (root.adapter) {
                                        root.adapter.submitAuthInput(authInput.text);
                                        authInput.text = "";
                                    }
                                }
                            }

                            ZButton {
                                visible: root.adapter && root.adapter.platformId === "telegram"
                                         && root.adapter.authStage === "phone"
                                text: I18n.t("Quét QR", "Use QR")
                                variant: "secondary"
                                onClicked: if (root.adapter) root.adapter.requestQrAuth()
                            }
                        }
                    }

                    ZText {
                        Layout.fillWidth: true
                        visible: root.adapter && root.adapter.lastError !== ""
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        font.pixelSize: Theme.fontSmall
                        color: Theme.badgeRed
                        text: root.adapter ? root.adapter.lastError : ""
                    }

                    GridLayout {
                        Layout.alignment: Qt.AlignHCenter
                        columns: authCol.width < Theme.dp(330) ? 1 : 2
                        columnSpacing: Theme.dp(8)
                        rowSpacing: Theme.dp(8)

                        ZButton {
                            visible: root.adapter && root.adapter.connectionState !== "waiting_auth"
                            text: root.adapter && root.adapter.connecting
                                  ? I18n.t("Đang kết nối...", "Connecting...")
                                  : I18n.t("Kết nối ngay", "Connect Now")
                            variant: "primary"
                            enabled: root.adapter && !root.adapter.connecting
                            onClicked: if (root.adapter) root.adapter.connectAdapter()
                        }

                        ZButton {
                            text: I18n.t("Cài đặt Kết nối", "Connection Settings")
                            variant: "secondary"
                            onClicked: ZaloClient.openSettings("connections")
                        }
                    }
                }
            }
        }

        // 2) Connected: Empty selection state
        Item {
            anchors.fill: parent
            visible: root.adapter && root.adapter.connected && root.adapter.selectedConversationId === ""

            ColumnLayout {
                anchors.centerIn: parent
                spacing: Theme.dp(10)

                ZIcon {
                    Layout.alignment: Qt.AlignHCenter
                    name: root.adapter ? root.adapter.iconName : "chat"
                    size: 42
                    color: root.adapter ? root.adapter.accentColor : ThemeManager.secondaryTextColor
                }

                ZText {
                    Layout.alignment: Qt.AlignHCenter
                    font.pixelSize: Theme.fontTitle
                    font.weight: Font.DemiBold
                    text: root.adapter ? root.adapter.displayName : ""
                }

                ZText {
                    Layout.alignment: Qt.AlignHCenter
                    font.pixelSize: Theme.fontSmall
                    color: ThemeManager.secondaryTextColor
                    text: I18n.t("Chọn một cuộc trò chuyện ở bên trái để đọc và gửi tin nhắn.",
                                 "Select a conversation on the left to read and send messages.")
                }
            }
        }

        // 3) Connected: Active Conversation View
        ColumnLayout {
            anchors.fill: parent
            visible: root.adapter && root.adapter.connected && root.adapter.selectedConversationId !== ""
            spacing: 0

            // Chat header
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: Theme.dp(58)
                color: ThemeManager.chatChromeColor

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.dp(16)
                    anchors.rightMargin: Theme.dp(16)
                    spacing: Theme.dp(10)

                    ZIconButton {
                        visible: root.compactMode
                        width: Theme.dp(32)
                        height: Theme.dp(32)
                        iconName: "arrow_left"
                        iconSize: 18
                        iconColor: ThemeManager.textColor
                        onClicked: if (root.adapter) root.adapter.selectConversation("")
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1

                        ZText {
                            Layout.fillWidth: true
                            maximumLineCount: 1
                            wrapMode: Text.NoWrap
                            elide: Text.ElideRight
                            font.pixelSize: Theme.fontSubtitle
                            font.weight: Font.DemiBold
                            text: root.adapter ? root.adapter.selectedConversationTitle : ""
                        }

                        ZText {
                            Layout.fillWidth: true
                            maximumLineCount: 1
                            wrapMode: Text.NoWrap
                            elide: Text.ElideRight
                            font.pixelSize: Theme.fontTiny
                            color: root.adapter && root.adapter.typingText !== ""
                                   ? (root.adapter ? root.adapter.accentColor : Theme.zaloBlue)
                                   : ThemeManager.secondaryTextColor
                            text: root.adapter
                                  ? (root.adapter.typingText !== "" ? root.adapter.typingText : root.adapter.selectedConversationSubtitle)
                                  : ""
                        }
                    }

                    ZButton {
                        visible: msgList.count > 0
                        text: root.adapter && root.adapter.loadingHistory
                              ? I18n.t("Đang tải...", "Loading...")
                              : I18n.t("Tin cũ hơn", "Older")
                        variant: "secondary"
                        enabled: root.adapter && !root.adapter.loadingHistory
                        onClicked: if (root.adapter) root.adapter.loadOlderMessages()
                    }
                }

                Rectangle {
                    anchors.bottom: parent.bottom
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: 1
                    color: ThemeManager.dividerColor
                }
            }

            // Messages list
            ListView {
                id: msgList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: root.adapter ? root.adapter.messages : null
                spacing: Theme.dp(8)
                topMargin: Theme.dp(14)
                bottomMargin: Theme.dp(14)
                T.ScrollBar.vertical: ZScrollBar { policy: T.ScrollBar.AsNeeded }
                onCountChanged: {
                    if (atYEnd || count <= 60) {
                        Qt.callLater(function() { msgList.positionViewAtEnd(); });
                    }
                }

                delegate: Item {
                    id: msgRow
                    required property string msgId
                    required property string senderName
                    required property string text
                    required property string timeStr
                    required property string mediaUrl
                    required property string fileName
                    required property string replyToSender
                    required property string replyToText
                    required property string messageType
                    required property string status
                    required property bool isMine

                    width: msgList.width
                    height: bubble.height

                    HoverHandler { id: rowHover }

                    Rectangle {
                        id: bubble
                        anchors.right: msgRow.isMine ? parent.right : undefined
                        anchors.left: msgRow.isMine ? undefined : parent.left
                        anchors.rightMargin: Theme.dp(18)
                        anchors.leftMargin: Theme.dp(18)
                        width: Math.min(msgList.width * 0.72, Math.max(Theme.dp(110), bubbleCol.implicitWidth + Theme.dp(24)))
                        height: bubbleCol.implicitHeight + Theme.dp(16)
                        radius: Theme.bubbleRadius
                        color: msgRow.isMine
                               ? (root.adapter ? root.adapter.accentColor : Theme.zaloBlue)
                               : ThemeManager.chatBubbleTheir
                        border.width: msgRow.isMine ? 0 : 1
                        border.color: ThemeManager.borderColor

                        ColumnLayout {
                            id: bubbleCol
                            anchors.fill: parent
                            anchors.margins: Theme.dp(8)
                            anchors.leftMargin: Theme.dp(12)
                            anchors.rightMargin: Theme.dp(12)
                            spacing: Theme.dp(4)

                            ZText {
                                visible: !msgRow.isMine && msgRow.senderName !== ""
                                font.pixelSize: Theme.fontTiny
                                font.weight: Font.DemiBold
                                color: root.adapter ? root.adapter.accentColor : Theme.zaloBlue
                                text: msgRow.senderName
                            }

                            // Quoted reply preview
                            Rectangle {
                                visible: msgRow.replyToText !== ""
                                Layout.fillWidth: true
                                implicitHeight: replyQuoteCol.implicitHeight + Theme.dp(8)
                                radius: Theme.radiusSmall
                                color: msgRow.isMine ? "#26FFFFFF" : ThemeManager.hoverColor

                                ColumnLayout {
                                    id: replyQuoteCol
                                    anchors.fill: parent
                                    anchors.margins: Theme.dp(6)
                                    spacing: 1

                                    ZText {
                                        visible: msgRow.replyToSender !== ""
                                        font.pixelSize: Theme.fontMicro
                                        font.weight: Font.DemiBold
                                        color: msgRow.isMine ? "#FFFFFF" : (root.adapter ? root.adapter.accentColor : Theme.zaloBlue)
                                        text: msgRow.replyToSender
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    ZText {
                                        font.pixelSize: Theme.fontTiny
                                        color: msgRow.isMine ? "#DDFFFFFF" : ThemeManager.secondaryTextColor
                                        text: msgRow.replyToText
                                        elide: Text.ElideRight
                                        maximumLineCount: 2
                                        wrapMode: Text.Wrap
                                        Layout.fillWidth: true
                                    }
                                }
                            }

                            // Inline image/video thumbnail
                            Image {
                                visible: (msgRow.messageType === "image" || msgRow.messageType === "video")
                                         && msgRow.mediaUrl !== ""
                                Layout.maximumWidth: Theme.dp(260)
                                Layout.maximumHeight: Theme.dp(240)
                                Layout.preferredWidth: Math.min(Theme.dp(260), Math.max(Theme.dp(140), sourceSize.width))
                                Layout.preferredHeight: Math.min(Theme.dp(220), Math.max(Theme.dp(100), sourceSize.height))
                                source: msgRow.mediaUrl
                                fillMode: Image.PreserveAspectFit
                                asynchronous: true

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: if (root.adapter) root.adapter.openLocalMedia(msgRow.mediaUrl)
                                }
                            }

                            // File attachment pill
                            Rectangle {
                                visible: msgRow.messageType === "file" && msgRow.fileName !== ""
                                Layout.fillWidth: true
                                implicitHeight: Theme.dp(34)
                                radius: Theme.radiusSmall
                                color: msgRow.isMine ? "#24FFFFFF" : ThemeManager.hoverColor

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: Theme.dp(8)
                                    anchors.rightMargin: Theme.dp(8)
                                    spacing: Theme.dp(6)

                                    ZIcon {
                                        name: "clip"
                                        size: 14
                                        color: msgRow.isMine ? "#FFFFFF" : ThemeManager.textColor
                                    }
                                    ZText {
                                        Layout.fillWidth: true
                                        elide: Text.ElideMiddle
                                        font.pixelSize: Theme.fontSmall
                                        color: msgRow.isMine ? "#FFFFFF" : ThemeManager.textColor
                                        text: msgRow.fileName
                                    }
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    enabled: msgRow.mediaUrl !== ""
                                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                    onClicked: if (root.adapter) root.adapter.openLocalMedia(msgRow.mediaUrl)
                                }
                            }

                            ZText {
                                visible: msgRow.text !== ""
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                color: msgRow.isMine ? "#FFFFFF" : ThemeManager.textColor
                                text: msgRow.text
                            }

                            RowLayout {
                                Layout.alignment: Qt.AlignRight
                                spacing: Theme.dp(5)

                                ZText {
                                    visible: msgRow.isMine && (msgRow.status === "sending" || msgRow.status === "failed")
                                    font.pixelSize: Theme.fontMicro
                                    color: msgRow.status === "failed" ? "#FCA5A5" : "#CCFFFFFF"
                                    text: msgRow.status === "failed"
                                          ? I18n.t("Lỗi gửi", "Failed")
                                          : I18n.t("Đang gửi...", "Sending...")
                                }

                                ZText {
                                    font.pixelSize: Theme.fontMicro
                                    color: msgRow.isMine ? "#CCFFFFFF" : ThemeManager.secondaryTextColor
                                    text: msgRow.timeStr
                                }
                            }
                        }
                    }

                    // Hover quick-reply action
                    ZIconButton {
                        visible: rowHover.hovered && msgRow.msgId !== ""
                        anchors.verticalCenter: bubble.verticalCenter
                        anchors.right: msgRow.isMine ? bubble.left : undefined
                        anchors.left: msgRow.isMine ? undefined : bubble.right
                        anchors.margins: Theme.dp(6)
                        width: Theme.dp(26)
                        height: Theme.dp(26)
                        iconName: "format_quote"
                        iconSize: 14
                        iconColor: ThemeManager.secondaryTextColor
                        tooltip: I18n.t("Trả lời tin nhắn này", "Reply to this message")
                        onClicked: {
                            root.replyTargetId = msgRow.msgId;
                            root.replyTargetSender = msgRow.senderName;
                            root.replyTargetText = msgRow.text;
                            composerInput.forceActiveFocus();
                        }
                    }
                }
            }

            // Reply preview bar
            Rectangle {
                visible: root.replyTargetId !== ""
                Layout.fillWidth: true
                Layout.preferredHeight: Theme.dp(42)
                color: ThemeManager.chatChromeColor

                Rectangle {
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: 1
                    color: ThemeManager.dividerColor
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.dp(14)
                    anchors.rightMargin: Theme.dp(10)
                    spacing: Theme.dp(8)

                    Rectangle {
                        Layout.preferredWidth: 3
                        Layout.preferredHeight: Theme.dp(24)
                        radius: 2
                        color: root.adapter ? root.adapter.accentColor : Theme.zaloBlue
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0

                        ZText {
                            font.pixelSize: Theme.fontTiny
                            font.weight: Font.DemiBold
                            color: root.adapter ? root.adapter.accentColor : Theme.zaloBlue
                            text: I18n.t("Đang trả lời ", "Replying to ") + root.replyTargetSender
                            maximumLineCount: 1
                            wrapMode: Text.NoWrap
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        ZText {
                            font.pixelSize: Theme.fontTiny
                            color: ThemeManager.secondaryTextColor
                            text: root.replyTargetText.replace(/[\r\n]+/g, " ")
                            maximumLineCount: 1
                            wrapMode: Text.NoWrap
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }

                    ZIconButton {
                        width: Theme.dp(26)
                        height: Theme.dp(26)
                        iconName: "close"
                        iconSize: 13
                        iconColor: ThemeManager.secondaryTextColor
                        onClicked: root.clearReply()
                    }
                }
            }

            // Composer bar
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: Theme.dp(58)
                color: ThemeManager.chatChromeColor

                Rectangle {
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: 1
                    color: ThemeManager.dividerColor
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.dp(12)
                    anchors.rightMargin: Theme.dp(14)
                    spacing: Theme.dp(8)

                    ZIconButton {
                        width: Theme.dp(34)
                        height: Theme.dp(34)
                        iconName: "clip"
                        iconSize: 18
                        iconColor: ThemeManager.secondaryTextColor
                        tooltip: I18n.t("Gửi ảnh hoặc tệp", "Send image or file")
                        onClicked: attachmentPicker.open()
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Theme.dp(38)
                        radius: Theme.radiusSmall
                        color: ThemeManager.inputFillColor
                        border.width: 1
                        border.color: composerInput.activeFocus ? ThemeManager.focusRingColor : ThemeManager.borderColor

                        TextInput {
                            id: composerInput
                            anchors.fill: parent
                            anchors.leftMargin: Theme.dp(10)
                            anchors.rightMargin: Theme.dp(10)
                            verticalAlignment: TextInput.AlignVCenter
                            color: ThemeManager.textColor
                            selectionColor: ThemeManager.accentColor
                            selectedTextColor: "#FFFFFF"
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                            clip: true
                            onAccepted: {
                                if (root.adapter && text.trim() !== "") {
                                    if (root.adapter.sendMessage(root.adapter.selectedConversationId, text, root.replyTargetId)) {
                                        text = "";
                                        root.clearReply();
                                    }
                                }
                            }

                            ZText {
                                anchors.fill: parent
                                verticalAlignment: Text.AlignVCenter
                                visible: composerInput.text === ""
                                font.pixelSize: Theme.fontSmall
                                color: ThemeManager.secondaryTextColor
                                text: root.adapter
                                      ? I18n.t("Nhập tin nhắn %1...", "Message on %1...").arg(root.adapter.displayName)
                                      : ""
                            }
                        }
                    }

                    ZButton {
                        text: I18n.t("Gửi", "Send")
                        variant: "primary"
                        enabled: composerInput.text.trim() !== ""
                        onClicked: {
                            if (root.adapter && root.adapter.sendMessage(root.adapter.selectedConversationId, composerInput.text, root.replyTargetId)) {
                                composerInput.text = "";
                                root.clearReply();
                            }
                        }
                    }
                }
            }
        }
    }
}
