pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ColumnLayout {
    id: connectionsTab
    spacing: 16

    function statusLabel(state: string, engineReady: bool): string {
        if (state === "connected") return I18n.t("Đã kết nối", "Connected");
        if (state === "connecting") return I18n.t("Đang kết nối...", "Connecting...");
        if (state === "waiting_auth") return I18n.t("Chờ đăng nhập", "Waiting for sign-in");
        if (state === "error") return I18n.t("Cần cấu hình", "Action required");
        return engineReady ? I18n.t("Sẵn sàng kết nối", "Ready to connect")
                           : I18n.t("Chưa cài engine", "Engine missing");
    }

    function statusColor(state: string, engineReady: bool): color {
        if (state === "connected") return "#22C55E";
        if (state === "connecting" || state === "waiting_auth") return "#F59E0B";
        if (state === "error") return Theme.badgeRed;
        return engineReady ? ThemeManager.secondaryTextColor : "#F59E0B";
    }

    GridLayout {
        columns: connectionsTab.width < Theme.dp(390) ? 1 : 2
        Layout.fillWidth: true
        columnSpacing: Theme.dp(8)
        rowSpacing: Theme.dp(8)

        SettingsSectionTitle {
            Layout.fillWidth: true
            text: I18n.t("Kết nối đa nền tảng", "Multi-Platform Connections")
        }

        ZButton {
            text: I18n.t("Quét lại engine", "Rescan Engines")
            variant: "secondary"
            onClicked: PlatformManager.probeAllEngines()
        }
    }

    ZText {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontSmall
        color: ThemeManager.secondaryTextColor
        text: I18n.t("Bật từng nền tảng để hiển thị không gian chat độc lập trên thanh điều hướng bên trái. Mọi phiên đăng nhập và khóa bảo mật được lưu cục bộ trên máy bạn.",
                     "Enable platforms to display independent chat workspaces on the left navigation rail. All sessions and credentials are stored locally on your device.")
    }

    // ─── Zalo (Built-in Native Core) ───────────────────────────────────────────
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: zaloCardCol.implicitHeight + 28
        Layout.preferredHeight: implicitHeight
        radius: Theme.radiusMedium
        color: ThemeManager.cardBackgroundColor
        border.width: 1
        border.color: ThemeManager.borderColor

        ColumnLayout {
            id: zaloCardCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: 14
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Rectangle {
                    Layout.preferredWidth: Theme.dp(34)
                    Layout.preferredHeight: Theme.dp(34)
                    radius: Theme.radiusSmall
                    color: "#0068FF"

                    ZIcon {
                        anchors.centerIn: parent
                        name: "zalo_platform"
                        size: 20
                        color: "#FFFFFF"
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    ZText {
                        text: "Zalo"
                        font.weight: Font.DemiBold
                        font.pixelSize: Theme.fontSubtitle
                    }

                    ZText {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        text: ZaloClient.isLoggedIn
                              ? (ZaloClient.currentUserName + " · " + I18n.t("Native C++ Core", "Native C++ Core"))
                              : I18n.t("Chưa đăng nhập Zalo", "Not signed in to Zalo")
                        font.pixelSize: Theme.fontSmall
                        color: ThemeManager.secondaryTextColor
                    }
                }

                Rectangle {
                    visible: connectionsTab.width >= Theme.dp(390)
                    implicitWidth: zaloBadgeText.implicitWidth + 16
                    implicitHeight: 24
                    radius: 12
                    color: ZaloClient.isConnected ? "#1A22C55E" : ThemeManager.hoverColor

                    ZText {
                        id: zaloBadgeText
                        anchors.centerIn: parent
                        font.pixelSize: Theme.fontTiny
                        font.weight: Font.DemiBold
                        color: ZaloClient.isConnected ? "#22C55E" : ThemeManager.secondaryTextColor
                        text: ZaloClient.isConnected ? I18n.t("Mặc định · Đã kết nối", "Default · Connected")
                                                     : I18n.t("Mặc định", "Default")
                    }
                }
            }
        }
    }

    // ─── Telegram (TDLib C++ Native) ───────────────────────────────────────────
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: tgCol.implicitHeight + 28
        Layout.preferredHeight: implicitHeight
        radius: Theme.radiusMedium
        color: ThemeManager.cardBackgroundColor
        border.width: 1
        border.color: ThemeManager.borderColor

        ColumnLayout {
            id: tgCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: 14
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Rectangle {
                    Layout.preferredWidth: Theme.dp(34)
                    Layout.preferredHeight: Theme.dp(34)
                    radius: Theme.radiusSmall
                    color: PlatformManager.telegram.accentColor

                    ZIcon {
                        anchors.centerIn: parent
                        name: "telegram"
                        size: 19
                        color: "#FFFFFF"
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    GridLayout {
                        Layout.fillWidth: true
                        columns: connectionsTab.width < Theme.dp(460) ? 1 : 2
                        rowSpacing: Theme.dp(2)
                        columnSpacing: Theme.dp(8)

                        ZText {
                            text: "Telegram"
                            font.weight: Font.DemiBold
                            font.pixelSize: Theme.fontSubtitle
                        }
                        ZText {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: "• " + connectionsTab.statusLabel(PlatformManager.telegram.connectionState,
                                                                    PlatformManager.telegram.engineAvailable)
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.Medium
                            color: connectionsTab.statusColor(PlatformManager.telegram.connectionState,
                                                              PlatformManager.telegram.engineAvailable)
                        }
                    }

                    ZText {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        font.pixelSize: Theme.fontSmall
                        color: ThemeManager.secondaryTextColor
                        text: PlatformManager.telegram.accountName !== ""
                              ? (PlatformManager.telegram.accountName
                                 + (PlatformManager.telegram.accountHandle !== "" ? " (" + PlatformManager.telegram.accountHandle + ")" : "")
                                 + " · " + PlatformManager.telegram.engineSummary)
                              : PlatformManager.telegram.engineSummary
                    }
                }

                ZSwitch {
                    checked: PlatformManager.telegram.enabled
                    onToggled: function(on: bool): void { PlatformManager.telegram.setEnabled(on); }
                }
            }

            // Step-by-step Telegram API setup guide (collapsible, open by default when not configured)
            Rectangle {
                id: tgGuideBox
                property bool expanded: !PlatformManager.telegram.credentialsConfigured
                Layout.fillWidth: true
                implicitHeight: tgGuideCol.implicitHeight + 20
                radius: Theme.radiusSmall
                color: ThemeManager.inputFillColor
                border.width: 1
                border.color: ThemeManager.borderColor

                ColumnLayout {
                    id: tgGuideCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: 10
                    spacing: 8

                    GridLayout {
                        columns: connectionsTab.width < Theme.dp(440) ? 1 : 2
                        Layout.fillWidth: true
                        columnSpacing: Theme.dp(8)
                        rowSpacing: Theme.dp(8)

                        ZText {
                            Layout.columnSpan: connectionsTab.width < Theme.dp(440) ? 1 : 2
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.DemiBold
                            text: I18n.t("Hướng dẫn lấy Telegram API ID & Hash miễn phí (5 bước)",
                                         "How to get free Telegram API ID & Hash (5 steps)")
                        }

                        ZButton {
                            text: I18n.t("Mở my.telegram.org", "Open my.telegram.org")
                            variant: "tonal"
                            implicitHeight: Theme.dp(26)
                            onClicked: ZaloClient.openExternalUrl("https://my.telegram.org/apps")
                        }

                        ZButton {
                            text: tgGuideBox.expanded ? I18n.t("Thu gọn", "Hide") : I18n.t("Xem hướng dẫn", "Show guide")
                            variant: "secondary"
                            implicitHeight: Theme.dp(26)
                            onClicked: tgGuideBox.expanded = !tgGuideBox.expanded
                        }
                    }

                    ColumnLayout {
                        visible: tgGuideBox.expanded
                        Layout.fillWidth: true
                        spacing: 5

                        ZText {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            font.pixelSize: Theme.fontTiny
                            color: ThemeManager.secondaryTextColor
                            text: I18n.t("1. Bấm \"Mở my.telegram.org\" ở trên → nhập số điện thoại Telegram (kèm mã vùng, vd: +84901234567) → nhập mã xác nhận gửi về ứng dụng Telegram của bạn.",
                                         "1. Click \"Open my.telegram.org\" above → enter your Telegram phone number (with country code, e.g. +84...) → enter the confirmation code sent to your Telegram app.")
                        }
                        ZText {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            font.pixelSize: Theme.fontTiny
                            color: ThemeManager.secondaryTextColor
                            text: I18n.t("2. Chọn mục API development tools. Nếu là lần đầu, điền App title & Short name bất kỳ (vd: Noza), chọn nền tảng Desktop → bấm Create application.",
                                         "2. Open API development tools. If this is your first time, enter any App title & Short name (e.g. Noza), select Desktop → click Create application.")
                        }
                        ZText {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            font.pixelSize: Theme.fontTiny
                            color: ThemeManager.secondaryTextColor
                            text: I18n.t("3. Sao chép App api_id (dãy số) dán vào ô API ID bên dưới.",
                                         "3. Copy App api_id (digits) and paste it into the API ID field below.")
                        }
                        ZText {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            font.pixelSize: Theme.fontTiny
                            color: ThemeManager.secondaryTextColor
                            text: I18n.t("4. Sao chép App api_hash (chuỗi 32 ký tự) dán vào ô API Hash rồi bấm Lưu (được mã hóa trong Keychain).",
                                         "4. Copy App api_hash (32-character string), paste it into API Hash, and click Save (stored securely in Keychain).")
                        }
                        ZText {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            font.pixelSize: Theme.fontTiny
                            color: ThemeManager.secondaryTextColor
                            text: I18n.t("5. Bấm \"Kết nối Telegram\" → đăng nhập bằng Quét QR hoặc Số điện thoại + OTP. (Ô TDLib path để trống, Noza tự dùng thư viện tích hợp sẵn.)",
                                         "5. Click \"Connect Telegram\" → sign in via QR code or Phone + OTP. (Leave TDLib path empty to use the bundled library automatically.)")
                        }
                    }
                }
            }

            // API ID + API Hash
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                ZText {
                    Layout.preferredWidth: Theme.dp(84)
                    wrapMode: Text.Wrap
                    text: "API ID:"
                    font.pixelSize: Theme.fontSmall
                    color: ThemeManager.secondaryTextColor
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Theme.dp(34)
                    radius: Theme.radiusSmall
                    color: ThemeManager.inputFillColor
                    border.width: 1
                    border.color: tgApiIdInput.activeFocus ? ThemeManager.focusRingColor : ThemeManager.borderColor

                    TextInput {
                        id: tgApiIdInput
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: TextInput.AlignVCenter
                        text: PlatformManager.telegram.apiId
                        color: ThemeManager.textColor
                        selectionColor: ThemeManager.accentColor
                        selectedTextColor: "#FFFFFF"
                        clip: true
                        onEditingFinished: PlatformManager.telegram.setApiId(text)
                    }

                    ZText {
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: Text.AlignVCenter
                        visible: tgApiIdInput.text === "" && !tgApiIdInput.activeFocus
                        elide: Text.ElideRight
                        font.pixelSize: Theme.fontSmall
                        color: ThemeManager.secondaryTextColor
                        text: I18n.t("Dãy số App api_id (vd: 12345678)", "Numeric App api_id (e.g. 12345678)")
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                ZText {
                    Layout.preferredWidth: Theme.dp(84)
                    wrapMode: Text.Wrap
                    text: "API Hash:"
                    font.pixelSize: Theme.fontSmall
                    color: ThemeManager.secondaryTextColor
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Theme.dp(34)
                    radius: Theme.radiusSmall
                    color: ThemeManager.inputFillColor
                    border.width: 1
                    border.color: tgApiHashInput.activeFocus ? ThemeManager.focusRingColor : ThemeManager.borderColor

                    TextInput {
                        id: tgApiHashInput
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: TextInput.AlignVCenter
                        echoMode: TextInput.Password
                        color: ThemeManager.textColor
                        selectionColor: ThemeManager.accentColor
                        selectedTextColor: "#FFFFFF"
                        clip: true
                        onAccepted: {
                            if (text.trim() !== "") {
                                PlatformManager.telegram.setApiHash(text);
                                text = "";
                            }
                        }
                    }

                    ZText {
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: Text.AlignVCenter
                        visible: tgApiHashInput.text === "" && !tgApiHashInput.activeFocus
                        elide: Text.ElideRight
                        font.pixelSize: Theme.fontSmall
                        color: ThemeManager.secondaryTextColor
                        text: PlatformManager.telegram.hasApiHash
                              ? PlatformManager.telegram.maskedApiHash + " (" + I18n.t("đã lưu Keychain", "saved in Keychain") + ")"
                              : I18n.t("Dán chuỗi App api_hash 32 ký tự từ my.telegram.org", "Paste 32-char App api_hash from my.telegram.org")
                    }
                }

                ZButton {
                    text: I18n.t("Lưu", "Save")
                    variant: "secondary"
                    enabled: tgApiHashInput.text.trim() !== ""
                    onClicked: {
                        PlatformManager.telegram.setApiHash(tgApiHashInput.text);
                        tgApiHashInput.text = "";
                    }
                }
            }

            // Optional custom libtdjson path
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                ZText {
                    Layout.preferredWidth: Theme.dp(84)
                    wrapMode: Text.Wrap
                    text: "TDLib path:"
                    font.pixelSize: Theme.fontSmall
                    color: ThemeManager.secondaryTextColor
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Theme.dp(34)
                    radius: Theme.radiusSmall
                    color: ThemeManager.inputFillColor
                    border.width: 1
                    border.color: tgPathInput.activeFocus ? ThemeManager.focusRingColor : ThemeManager.borderColor

                    TextInput {
                        id: tgPathInput
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: TextInput.AlignVCenter
                        text: PlatformManager.telegram.enginePath
                        color: ThemeManager.textColor
                        selectionColor: ThemeManager.accentColor
                        selectedTextColor: "#FFFFFF"
                        clip: true
                        onEditingFinished: PlatformManager.telegram.setEnginePath(text)
                    }

                    ZText {
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: Text.AlignVCenter
                        visible: tgPathInput.text === "" && !tgPathInput.activeFocus
                        elide: Text.ElideMiddle
                        font.pixelSize: Theme.fontSmall
                        color: ThemeManager.secondaryTextColor
                        text: PlatformManager.telegram.resolvedLibraryPath !== ""
                              ? PlatformManager.telegram.resolvedLibraryPath
                              : I18n.t("Tự động tìm libtdjson.dylib / tdjson.dll...", "Auto-detect libtdjson.dylib / tdjson.dll...")
                    }
                }
            }

            ZText {
                Layout.fillWidth: true
                visible: PlatformManager.telegram.lastError !== ""
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSmall
                color: Theme.badgeRed
                text: PlatformManager.telegram.lastError
            }

            GridLayout {
                columns: connectionsTab.width < Theme.dp(450) ? 1 : 3
                Layout.fillWidth: true
                columnSpacing: Theme.dp(8)
                rowSpacing: Theme.dp(8)

                ZButton {
                    text: PlatformManager.telegram.connected
                          ? I18n.t("Mở Telegram", "Open Telegram")
                          : I18n.t("Kết nối Telegram", "Connect Telegram")
                    variant: "primary"
                    onClicked: {
                        PlatformManager.telegram.setApiId(tgApiIdInput.text);
                        if (tgApiHashInput.text.trim() !== "") {
                            PlatformManager.telegram.setApiHash(tgApiHashInput.text);
                            tgApiHashInput.text = "";
                        }
                        PlatformManager.telegram.setEnginePath(tgPathInput.text);
                        PlatformManager.telegram.setEnabled(true);
                        if (!PlatformManager.telegram.connected) PlatformManager.telegram.connectAdapter();
                        PlatformManager.setActivePlatform("telegram");
                        ZaloClient.ui.closeSettings();
                    }
                }

                ZButton {
                    visible: PlatformManager.telegram.connected || PlatformManager.telegram.connecting
                             || PlatformManager.telegram.connectionState === "waiting_auth"
                    text: I18n.t("Ngắt kết nối", "Disconnect")
                    variant: "secondary"
                    onClicked: PlatformManager.telegram.disconnectAdapter()
                }

                ZButton {
                    visible: PlatformManager.telegram.connected
                    text: I18n.t("Đăng xuất", "Log out")
                    variant: "danger"
                    onClicked: PlatformManager.telegram.logoutAdapter()
                }
            }
        }
    }

    // ─── WhatsApp (Go whatsmeow Sidecar) ───────────────────────────────────────
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: waCol.implicitHeight + 28
        Layout.preferredHeight: implicitHeight
        radius: Theme.radiusMedium
        color: ThemeManager.cardBackgroundColor
        border.width: 1
        border.color: ThemeManager.borderColor

        ColumnLayout {
            id: waCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: 14
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Rectangle {
                    Layout.preferredWidth: Theme.dp(34)
                    Layout.preferredHeight: Theme.dp(34)
                    radius: Theme.radiusSmall
                    color: PlatformManager.whatsapp.accentColor

                    ZIcon {
                        anchors.centerIn: parent
                        name: "whatsapp"
                        size: 19
                        color: "#FFFFFF"
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    GridLayout {
                        Layout.fillWidth: true
                        columns: connectionsTab.width < Theme.dp(460) ? 1 : 2
                        rowSpacing: Theme.dp(2)
                        columnSpacing: Theme.dp(8)

                        ZText {
                            text: "WhatsApp"
                            font.weight: Font.DemiBold
                            font.pixelSize: Theme.fontSubtitle
                        }
                        ZText {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: "• " + connectionsTab.statusLabel(PlatformManager.whatsapp.connectionState,
                                                                    PlatformManager.whatsapp.engineAvailable)
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.Medium
                            color: connectionsTab.statusColor(PlatformManager.whatsapp.connectionState,
                                                              PlatformManager.whatsapp.engineAvailable)
                        }
                    }

                    ZText {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        font.pixelSize: Theme.fontSmall
                        color: ThemeManager.secondaryTextColor
                        text: PlatformManager.whatsapp.accountName !== ""
                              ? (PlatformManager.whatsapp.accountName + " · " + PlatformManager.whatsapp.engineSummary)
                              : PlatformManager.whatsapp.engineSummary
                    }
                }

                ZSwitch {
                    checked: PlatformManager.whatsapp.enabled
                    onToggled: function(on: bool): void { PlatformManager.whatsapp.setEnabled(on); }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                ZText {
                    Layout.preferredWidth: Theme.dp(84)
                    wrapMode: Text.Wrap
                    text: I18n.t("Đường dẫn:", "Bridge path:")
                    font.pixelSize: Theme.fontSmall
                    color: ThemeManager.secondaryTextColor
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Theme.dp(34)
                    radius: Theme.radiusSmall
                    color: ThemeManager.hoverColor
                    border.width: 1
                    border.color: ThemeManager.borderColor

                    TextInput {
                        id: waPathInput
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: TextInput.AlignVCenter
                        text: PlatformManager.whatsapp.enginePath
                        color: ThemeManager.textColor
                        clip: true
                        onEditingFinished: PlatformManager.whatsapp.setEnginePath(text)
                    }

                    ZText {
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: Text.AlignVCenter
                        visible: waPathInput.text === "" && !waPathInput.activeFocus
                        elide: Text.ElideMiddle
                        font.pixelSize: Theme.fontSmall
                        color: ThemeManager.secondaryTextColor
                        text: PlatformManager.whatsapp.resolvedBinaryPath !== ""
                              ? PlatformManager.whatsapp.resolvedBinaryPath
                              : I18n.t("Tự động tìm noza-whatsapp-bridge...", "Auto-detect noza-whatsapp-bridge...")
                    }
                }
            }

            ZText {
                Layout.fillWidth: true
                visible: PlatformManager.whatsapp.lastError !== ""
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSmall
                color: Theme.badgeRed
                text: PlatformManager.whatsapp.lastError
            }

            GridLayout {
                columns: connectionsTab.width < Theme.dp(450) ? 1 : 3
                Layout.fillWidth: true
                columnSpacing: Theme.dp(8)
                rowSpacing: Theme.dp(8)

                ZButton {
                    text: PlatformManager.whatsapp.connected
                          ? I18n.t("Mở WhatsApp", "Open WhatsApp")
                          : I18n.t("Kết nối (Quét QR)", "Connect (QR)")
                    variant: "primary"
                    onClicked: {
                        PlatformManager.whatsapp.setEnginePath(waPathInput.text);
                        PlatformManager.whatsapp.setEnabled(true);
                        if (!PlatformManager.whatsapp.connected) PlatformManager.whatsapp.connectAdapter();
                        PlatformManager.setActivePlatform("whatsapp");
                        ZaloClient.ui.closeSettings();
                    }
                }

                ZButton {
                    visible: PlatformManager.whatsapp.connected || PlatformManager.whatsapp.connecting
                             || PlatformManager.whatsapp.connectionState === "waiting_auth"
                    text: I18n.t("Ngắt kết nối", "Disconnect")
                    variant: "secondary"
                    onClicked: PlatformManager.whatsapp.disconnectAdapter()
                }

                ZButton {
                    visible: PlatformManager.whatsapp.connected
                    text: I18n.t("Đăng xuất", "Log out")
                    variant: "danger"
                    onClicked: PlatformManager.whatsapp.logoutAdapter()
                }
            }
        }
    }

    // ─── LINE (Sidecar Bridge) ─────────────────────────────────────────────────
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: lineCol.implicitHeight + 28
        Layout.preferredHeight: implicitHeight
        radius: Theme.radiusMedium
        color: ThemeManager.cardBackgroundColor
        border.width: 1
        border.color: ThemeManager.borderColor

        ColumnLayout {
            id: lineCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: 14
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Rectangle {
                    Layout.preferredWidth: Theme.dp(34)
                    Layout.preferredHeight: Theme.dp(34)
                    radius: Theme.radiusSmall
                    color: PlatformManager.line.accentColor

                    ZIcon {
                        anchors.centerIn: parent
                        name: "line"
                        size: 19
                        color: "#FFFFFF"
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    GridLayout {
                        Layout.fillWidth: true
                        columns: connectionsTab.width < Theme.dp(460) ? 1 : 2
                        rowSpacing: Theme.dp(2)
                        columnSpacing: Theme.dp(8)

                        ZText {
                            text: "LINE"
                            font.weight: Font.DemiBold
                            font.pixelSize: Theme.fontSubtitle
                        }
                        ZText {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: "• " + connectionsTab.statusLabel(PlatformManager.line.connectionState,
                                                                    PlatformManager.line.engineAvailable)
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.Medium
                            color: connectionsTab.statusColor(PlatformManager.line.connectionState,
                                                              PlatformManager.line.engineAvailable)
                        }
                    }

                    ZText {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        font.pixelSize: Theme.fontSmall
                        color: ThemeManager.secondaryTextColor
                        text: PlatformManager.line.accountName !== ""
                              ? (PlatformManager.line.accountName + " · " + PlatformManager.line.engineSummary)
                              : PlatformManager.line.engineSummary
                    }
                }

                ZSwitch {
                    checked: PlatformManager.line.enabled
                    onToggled: function(on: bool): void { PlatformManager.line.setEnabled(on); }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                ZText {
                    Layout.preferredWidth: Theme.dp(84)
                    wrapMode: Text.Wrap
                    text: I18n.t("Đường dẫn:", "Bridge path:")
                    font.pixelSize: Theme.fontSmall
                    color: ThemeManager.secondaryTextColor
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Theme.dp(34)
                    radius: Theme.radiusSmall
                    color: ThemeManager.hoverColor
                    border.width: 1
                    border.color: ThemeManager.borderColor

                    TextInput {
                        id: linePathInput
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: TextInput.AlignVCenter
                        text: PlatformManager.line.enginePath
                        color: ThemeManager.textColor
                        clip: true
                        onEditingFinished: PlatformManager.line.setEnginePath(text)
                    }

                    ZText {
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: Text.AlignVCenter
                        visible: linePathInput.text === "" && !linePathInput.activeFocus
                        elide: Text.ElideMiddle
                        font.pixelSize: Theme.fontSmall
                        color: ThemeManager.secondaryTextColor
                        text: PlatformManager.line.resolvedBinaryPath !== ""
                              ? PlatformManager.line.resolvedBinaryPath
                              : I18n.t("Tự động tìm noza-line-bridge...", "Auto-detect noza-line-bridge...")
                    }
                }
            }

            ZText {
                Layout.fillWidth: true
                visible: PlatformManager.line.lastError !== ""
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSmall
                color: Theme.badgeRed
                text: PlatformManager.line.lastError
            }

            GridLayout {
                columns: connectionsTab.width < Theme.dp(450) ? 1 : 3
                Layout.fillWidth: true
                columnSpacing: Theme.dp(8)
                rowSpacing: Theme.dp(8)

                ZButton {
                    text: PlatformManager.line.connected
                          ? I18n.t("Mở LINE", "Open LINE")
                          : I18n.t("Kết nối LINE", "Connect LINE")
                    variant: "primary"
                    onClicked: {
                        PlatformManager.line.setEnginePath(linePathInput.text);
                        PlatformManager.line.setEnabled(true);
                        if (!PlatformManager.line.connected) PlatformManager.line.connectAdapter();
                        PlatformManager.setActivePlatform("line");
                        ZaloClient.ui.closeSettings();
                    }
                }

                ZButton {
                    visible: PlatformManager.line.connected || PlatformManager.line.connecting
                             || PlatformManager.line.connectionState === "waiting_auth"
                    text: I18n.t("Ngắt kết nối", "Disconnect")
                    variant: "secondary"
                    onClicked: PlatformManager.line.disconnectAdapter()
                }

                ZButton {
                    visible: PlatformManager.line.connected
                    text: I18n.t("Đăng xuất", "Log out")
                    variant: "danger"
                    onClicked: PlatformManager.line.logoutAdapter()
                }
            }
        }
    }

    // ─── Microsoft Teams (Native Graph API + OAuth Device Code) ────────────────
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: teamsCol.implicitHeight + 28
        Layout.preferredHeight: implicitHeight
        radius: Theme.radiusMedium
        color: ThemeManager.cardBackgroundColor
        border.width: 1
        border.color: ThemeManager.borderColor

        ColumnLayout {
            id: teamsCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: 14
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Rectangle {
                    Layout.preferredWidth: Theme.dp(34)
                    Layout.preferredHeight: Theme.dp(34)
                    radius: Theme.radiusSmall
                    color: PlatformManager.teams.accentColor

                    ZIcon {
                        anchors.centerIn: parent
                        name: "teams"
                        size: 19
                        color: "#FFFFFF"
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    GridLayout {
                        Layout.fillWidth: true
                        columns: connectionsTab.width < Theme.dp(460) ? 1 : 2
                        rowSpacing: Theme.dp(2)
                        columnSpacing: Theme.dp(8)

                        ZText {
                            text: "MS Teams"
                            font.weight: Font.DemiBold
                            font.pixelSize: Theme.fontSubtitle
                        }
                        ZText {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: "• " + connectionsTab.statusLabel(PlatformManager.teams.connectionState,
                                                                    PlatformManager.teams.configured)
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.Medium
                            color: connectionsTab.statusColor(PlatformManager.teams.connectionState,
                                                              PlatformManager.teams.configured)
                        }
                    }

                    ZText {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        font.pixelSize: Theme.fontSmall
                        color: ThemeManager.secondaryTextColor
                        text: PlatformManager.teams.accountName !== ""
                              ? (PlatformManager.teams.accountName
                                 + (PlatformManager.teams.accountHandle !== "" ? " (" + PlatformManager.teams.accountHandle + ")" : "")
                                 + " · " + PlatformManager.teams.engineSummary)
                              : PlatformManager.teams.engineSummary
                    }
                }

                ZSwitch {
                    checked: PlatformManager.teams.enabled
                    onToggled: function(on: bool): void { PlatformManager.teams.setEnabled(on); }
                }
            }

            // Mode selector: Teams Web (recommended, zero Azure setup) vs Microsoft Graph API
            GridLayout {
                columns: connectionsTab.width < Theme.dp(390) ? 1 : 2
                Layout.fillWidth: true
                columnSpacing: Theme.dp(8)
                rowSpacing: Theme.dp(8)

                SettingsSegmentedOption {
                    label: I18n.t("Teams Web (Không cần Azure)", "Teams Web (No Azure needed)")
                    selected: PlatformManager.teams.webMode
                    plain: true
                    tip: I18n.t("Đăng nhập trực tiếp vào Teams bằng WebView2 trên Windows hoặc WKWebView trên macOS.",
                                "Sign in to Teams directly using WebView2 on Windows or WKWebView on macOS.")
                    onChosen: PlatformManager.teams.setMode("web")
                }

                SettingsSegmentedOption {
                    label: I18n.t("Graph API (Cần Client ID)", "Graph API (Requires Client ID)")
                    selected: !PlatformManager.teams.webMode
                    plain: true
                    tip: I18n.t("Giao diện native 100% qua Microsoft Graph API v1.0. Yêu cầu quyền tạo Azure App Registration.",
                                "100% native UI via Microsoft Graph API v1.0. Requires Azure App Registration permission.")
                    onChosen: PlatformManager.teams.setMode("graph")
                }
            }

            // Web Mode info banner
            Rectangle {
                visible: PlatformManager.teams.webMode
                Layout.fillWidth: true
                implicitHeight: teamsWebHint.implicitHeight + 18
                radius: Theme.radiusSmall
                color: ThemeManager.inputFillColor
                border.width: 1
                border.color: ThemeManager.borderColor

                ZText {
                    id: teamsWebHint
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: 10
                    wrapMode: Text.Wrap
                    font.pixelSize: Theme.fontTiny
                    color: ThemeManager.secondaryTextColor
                    text: I18n.t("Chế độ Teams Web mở trực tiếp teams.microsoft.com/v2 bằng WebView gốc của máy (không cài thêm Chromium). Chỉ tải khi bạn mở tab Teams và có nút Ngủ đông để giải phóng RAM bất cứ lúc nào.",
                                 "Teams Web mode loads teams.microsoft.com/v2 via the OS native WebView (zero Chromium bloat). Lazy-loaded on first open with a one-click Hibernate button to free RAM anytime.")
                }
            }

            // Step-by-step Azure setup guide (Graph API mode only)
            Rectangle {
                id: teamsGuideBox
                visible: !PlatformManager.teams.webMode
                property bool expanded: !PlatformManager.teams.configured
                Layout.fillWidth: true
                implicitHeight: guideCol.implicitHeight + 20
                radius: Theme.radiusSmall
                color: ThemeManager.inputFillColor
                border.width: 1
                border.color: ThemeManager.borderColor

                ColumnLayout {
                    id: guideCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: 10
                    spacing: 8

                    GridLayout {
                        columns: connectionsTab.width < Theme.dp(440) ? 1 : 2
                        Layout.fillWidth: true
                        columnSpacing: Theme.dp(8)
                        rowSpacing: Theme.dp(8)

                        ZText {
                            Layout.columnSpan: connectionsTab.width < Theme.dp(440) ? 1 : 2
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.DemiBold
                            text: I18n.t("Hướng dẫn tạo Azure Client ID miễn phí (6 bước)",
                                         "How to get a free Azure Client ID (6 steps)")
                        }

                        ZButton {
                            text: I18n.t("Mở Azure Portal", "Open Azure Portal")
                            variant: "tonal"
                            implicitHeight: Theme.dp(26)
                            onClicked: ZaloClient.openExternalUrl("https://portal.azure.com/#view/Microsoft_AAD_RegisteredApps/ApplicationsListBlade")
                        }

                        ZButton {
                            text: teamsGuideBox.expanded ? I18n.t("Thu gọn", "Hide") : I18n.t("Xem hướng dẫn", "Show guide")
                            variant: "secondary"
                            implicitHeight: Theme.dp(26)
                            onClicked: teamsGuideBox.expanded = !teamsGuideBox.expanded
                        }
                    }

                    ColumnLayout {
                        visible: teamsGuideBox.expanded
                        Layout.fillWidth: true
                        spacing: 5

                        ZText {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            font.pixelSize: Theme.fontTiny
                            color: ThemeManager.secondaryTextColor
                            text: I18n.t("1. Bấm \"Mở Azure Portal\" ở trên → đăng nhập tài khoản Microsoft → bấm + New registration.",
                                         "1. Click \"Open Azure Portal\" above → sign in with Microsoft → click + New registration.")
                        }
                        ZText {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            font.pixelSize: Theme.fontTiny
                            color: ThemeManager.secondaryTextColor
                            text: I18n.t("2. Đặt tên bất kỳ (vd: Noza). Mục Supported account types chọn \"Accounts in any organizational directory and personal Microsoft accounts\" → bấm Register.",
                                         "2. Enter any name (e.g. Noza). Under Supported account types choose \"Accounts in any organizational directory and personal Microsoft accounts\" → click Register.")
                        }
                        ZText {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            font.pixelSize: Theme.fontTiny
                            color: ThemeManager.secondaryTextColor
                            text: I18n.t("3. Ở trang Overview, sao chép Application (client) ID rồi dán vào ô Client ID bên dưới.",
                                         "3. On the Overview page, copy Application (client) ID and paste it into the Client ID field below.")
                        }
                        ZText {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            font.pixelSize: Theme.fontTiny
                            color: ThemeManager.secondaryTextColor
                            text: I18n.t("4. Vào menu bên trái: Authentication → kéo xuống Allow public client flows → chọn Yes → bấm Save.",
                                         "4. In the left menu: Authentication → scroll to Allow public client flows → toggle Yes → click Save.")
                        }
                        ZText {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            font.pixelSize: Theme.fontTiny
                            color: ThemeManager.secondaryTextColor
                            text: I18n.t("5. Vào API permissions → Add a permission → Microsoft Graph → Delegated permissions → tích chọn User.Read, Chat.ReadWrite, offline_access → bấm Add permissions.",
                                         "5. Go to API permissions → Add a permission → Microsoft Graph → Delegated permissions → select User.Read, Chat.ReadWrite, offline_access → click Add permissions.")
                        }
                        ZText {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            font.pixelSize: Theme.fontTiny
                            color: ThemeManager.secondaryTextColor
                            text: I18n.t("6. Quay lại Noza bấm \"Kết nối MS Teams\" → sao chép mã xác thực và đăng nhập trên trình duyệt. (Tenant ID để mặc định common; chỉ đổi sang Directory ID nếu công ty yêu cầu riêng.)",
                                         "6. Return to Noza and click \"Connect MS Teams\" → copy the device code and sign in via browser. (Keep Tenant ID as common unless your organization requires a specific Directory ID.)")
                        }
                    }
                }
            }

            // Azure Application (Client) ID (Graph API mode only)
            RowLayout {
                visible: !PlatformManager.teams.webMode
                Layout.fillWidth: true
                spacing: 8

                ZText {
                    Layout.preferredWidth: Theme.dp(84)
                    wrapMode: Text.Wrap
                    text: "Client ID:"
                    font.pixelSize: Theme.fontSmall
                    color: ThemeManager.secondaryTextColor
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Theme.dp(34)
                    radius: Theme.radiusSmall
                    color: ThemeManager.inputFillColor
                    border.width: 1
                    border.color: teamsClientIdInput.activeFocus ? ThemeManager.focusRingColor : ThemeManager.borderColor

                    TextInput {
                        id: teamsClientIdInput
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: TextInput.AlignVCenter
                        text: PlatformManager.teams.clientId
                        color: ThemeManager.textColor
                        selectionColor: ThemeManager.accentColor
                        selectedTextColor: "#FFFFFF"
                        clip: true
                        onEditingFinished: PlatformManager.teams.setClientId(text)
                    }

                    ZText {
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: Text.AlignVCenter
                        visible: teamsClientIdInput.text === "" && !teamsClientIdInput.activeFocus
                        elide: Text.ElideRight
                        font.pixelSize: Theme.fontSmall
                        color: ThemeManager.secondaryTextColor
                        text: I18n.t("Dán Application (client) ID từ Azure Portal (vd: xxxxxxxx-xxxx-...)",
                                     "Paste Application (client) ID from Azure Portal (e.g. xxxxxxxx-xxxx-...)")
                    }
                }
            }

            // Tenant ID (optional, defaults to common; Graph API mode only)
            RowLayout {
                visible: !PlatformManager.teams.webMode
                Layout.fillWidth: true
                spacing: 8

                ZText {
                    Layout.preferredWidth: Theme.dp(84)
                    wrapMode: Text.Wrap
                    text: "Tenant ID:"
                    font.pixelSize: Theme.fontSmall
                    color: ThemeManager.secondaryTextColor
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Theme.dp(34)
                    radius: Theme.radiusSmall
                    color: ThemeManager.inputFillColor
                    border.width: 1
                    border.color: teamsTenantInput.activeFocus ? ThemeManager.focusRingColor : ThemeManager.borderColor

                    TextInput {
                        id: teamsTenantInput
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: TextInput.AlignVCenter
                        text: PlatformManager.teams.tenantId
                        color: ThemeManager.textColor
                        selectionColor: ThemeManager.accentColor
                        selectedTextColor: "#FFFFFF"
                        clip: true
                        onEditingFinished: PlatformManager.teams.setTenantId(text)
                    }
                }
            }

            ZText {
                Layout.fillWidth: true
                visible: PlatformManager.teams.lastError !== ""
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSmall
                color: Theme.badgeRed
                text: PlatformManager.teams.lastError
            }

            GridLayout {
                columns: connectionsTab.width < Theme.dp(450) ? 1 : 3
                Layout.fillWidth: true
                columnSpacing: Theme.dp(8)
                rowSpacing: Theme.dp(8)

                ZButton {
                    text: (PlatformManager.teams.webMode || PlatformManager.teams.connected)
                          ? I18n.t("Mở MS Teams", "Open MS Teams")
                          : I18n.t("Kết nối MS Teams", "Connect MS Teams")
                    variant: "primary"
                    onClicked: {
                        if (!PlatformManager.teams.webMode) {
                            PlatformManager.teams.setClientId(teamsClientIdInput.text);
                            PlatformManager.teams.setTenantId(teamsTenantInput.text);
                        }
                        PlatformManager.teams.setEnabled(true);
                        if (PlatformManager.teams.webMode) {
                            PlatformManager.teams.setWebActive(true);
                        } else if (!PlatformManager.teams.connected) {
                            PlatformManager.teams.connectAdapter();
                        }
                        PlatformManager.setActivePlatform("teams");
                        ZaloClient.ui.closeSettings();
                    }
                }

                ZButton {
                    visible: PlatformManager.teams.webMode
                             ? PlatformManager.teams.webActive
                             : (PlatformManager.teams.connected || PlatformManager.teams.connecting
                                || PlatformManager.teams.connectionState === "waiting_auth")
                    text: PlatformManager.teams.webMode
                          ? I18n.t("Ngủ đông", "Hibernate")
                          : I18n.t("Ngắt kết nối", "Disconnect")
                    variant: "secondary"
                    onClicked: PlatformManager.teams.disconnectAdapter()
                }

                ZButton {
                    visible: PlatformManager.teams.webMode ? PlatformManager.teams.webActive : PlatformManager.teams.connected
                    text: I18n.t("Đăng xuất", "Log out")
                    variant: "danger"
                    onClicked: PlatformManager.teams.logoutAdapter()
                }
            }
        }
    }
}
