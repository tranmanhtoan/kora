pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Zalos

ColumnLayout {
    id: root
    property bool occluded: false
    readonly property bool awake: PlatformManager.teams.webActive
    property string startupError: ""
    readonly property bool available: webView.supported && startupError === ""
    readonly property bool windows: Qt.platform.os === "windows"
    readonly property bool narrow: width < Theme.dp(430)
    spacing: 0

    // ─── Slim Native Toolbar ──────────────────────────────────────────────────
    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: Theme.dp(44)
        color: ThemeManager.surfaceColor

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.dp(14)
            anchors.rightMargin: Theme.dp(10)
            spacing: Theme.dp(8)

            Rectangle {
                Layout.preferredWidth: Theme.dp(26)
                Layout.preferredHeight: Theme.dp(26)
                radius: Theme.radiusSmall
                color: PlatformManager.teams.accentColor

                ZIcon {
                    anchors.centerIn: parent
                    name: "teams"
                    size: 15
                    color: "#FFFFFF"
                }
            }

            ColumnLayout {
                visible: !root.narrow || !root.available || !root.awake
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 0

                RowLayout {
                    spacing: Theme.dp(6)

                    ZText {
                        text: "MS Teams"
                        font.pixelSize: Theme.fontBody
                        font.weight: Font.DemiBold
                    }

                    Rectangle {
                        Layout.preferredWidth: 7
                        Layout.preferredHeight: 7
                        radius: 4
                        color: PlatformManager.teams.connected ? "#22C55E"
                               : (PlatformManager.teams.connecting || PlatformManager.teams.connectionState === "waiting_auth"
                                  ? "#F59E0B" : ThemeManager.secondaryTextColor)
                    }

                    ZText {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        font.pixelSize: Theme.fontTiny
                        color: ThemeManager.secondaryTextColor
                        text: PlatformManager.teams.statusMessage !== ""
                              ? PlatformManager.teams.statusMessage
                              : I18n.t("Teams Web v2 · Không cần Azure Portal", "Teams Web v2 · No Azure Portal needed")
                    }
                }
            }

            ZIconButton {
                visible: root.available && root.awake
                enabled: webView.canGoBack
                width: Theme.dp(28)
                height: Theme.dp(28)
                iconName: "arrow_left"
                iconSize: 15
                iconColor: ThemeManager.secondaryTextColor
                tooltip: I18n.t("Quay lại", "Back")
                onClicked: webView.goBack()
            }

            ZIconButton {
                visible: root.available && root.awake
                width: Theme.dp(28)
                height: Theme.dp(28)
                iconName: "refresh"
                iconSize: 15
                iconColor: ThemeManager.secondaryTextColor
                tooltip: I18n.t("Tải lại MS Teams", "Reload MS Teams")
                onClicked: webView.reload()
            }

            ZIconButton {
                width: Theme.dp(28)
                height: Theme.dp(28)
                iconName: "open_external"
                iconSize: 15
                iconColor: ThemeManager.secondaryTextColor
                tooltip: I18n.t("Mở trên trình duyệt ngoài", "Open in external browser")
                onClicked: ZaloClient.openExternalUrl(webView.currentUrl !== "" ? webView.currentUrl : PlatformManager.teams.webUrl)
            }

            ZIconButton {
                visible: root.available && root.awake
                width: Theme.dp(28)
                height: Theme.dp(28)
                iconName: "moon"
                iconSize: 15
                iconColor: ThemeManager.secondaryTextColor
                tooltip: I18n.t("Ngủ đông tab Teams (giải phóng RAM)", "Hibernate Teams tab (free RAM)")
                onClicked: PlatformManager.teams.setWebActive(false)
            }

            ZIconButton {
                visible: root.available && root.awake
                width: Theme.dp(28)
                height: Theme.dp(28)
                iconName: "logout"
                iconSize: 15
                iconColor: ThemeManager.secondaryTextColor
                tooltip: I18n.t("Xóa phiên đăng nhập MS Teams Web", "Sign out / Clear Teams Web session")
                onClicked: PlatformManager.teams.logoutAdapter()
            }

            ZIconButton {
                width: Theme.dp(28)
                height: Theme.dp(28)
                iconName: "settings"
                iconSize: 15
                iconColor: ThemeManager.secondaryTextColor
                tooltip: I18n.t("Cài đặt MS Teams", "MS Teams Settings")
                onClicked: ZaloClient.openSettings("connections")
            }
        }

        // Thin loading progress bar along toolbar bottom border
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: ThemeManager.dividerColor
        }
        Rectangle {
            visible: root.available && root.awake && webView.loading
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            height: 2
            width: Math.max(Theme.dp(24), parent.width * webView.loadProgress)
            color: PlatformManager.teams.accentColor
            Behavior on width { NumberAnimation { duration: 140 } }
        }
    }

    // ─── WebView Content Host ─────────────────────────────────────────────────
    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        color: ThemeManager.backgroundColor

        // Placeholder shown behind native view during loading or when a modal occludes WebView
        Flickable {
            id: placeholder
            anchors.fill: parent
            clip: true
            visible: !root.available || !root.awake || root.occluded || (webView.loading && webView.currentUrl === "")
            contentWidth: width
            contentHeight: Math.max(height, options.implicitHeight + Theme.dp(24))
            boundsBehavior: Flickable.StopAtBounds
            T.ScrollBar.vertical: ZScrollBar {}

            ColumnLayout {
                id: options
                anchors.centerIn: parent
                width: Math.max(0, Math.min(placeholder.width - Theme.dp(24), Theme.dp(420)))
                spacing: Theme.dp(12)

                Rectangle {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: Theme.dp(56)
                    Layout.preferredHeight: Theme.dp(56)
                    radius: Theme.radiusLarge
                    color: PlatformManager.teams.accentColor

                    ZIcon {
                        anchors.centerIn: parent
                        name: "teams"
                        size: 28
                        color: "#FFFFFF"
                    }
                }

                ZText {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    font.pixelSize: Theme.fontSubtitle
                    font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap
                    text: root.startupError !== ""
                          ? I18n.t("Không thể mở Teams Web", "Could not start Teams Web") + " · " + root.startupError
                          : root.windows && !webView.supported
                          ? I18n.t("Không tìm thấy Microsoft Edge WebView2", "Microsoft Edge WebView2 not found")
                          : !root.available
                          ? I18n.t("MS Teams WebView chưa khả dụng trên hệ điều hành này", "Embedded Teams WebView is not available on this OS")
                          : (!root.awake
                             ? I18n.t("MS Teams đang ngủ đông", "MS Teams is hibernated")
                             : (root.occluded
                                ? I18n.t("MS Teams Web đang chạy nền", "MS Teams Web is running in background")
                                : I18n.t("Đang tải Microsoft Teams Web v2...", "Loading Microsoft Teams Web v2...")))
                }

                ZText {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    font.pixelSize: Theme.fontSmall
                    color: ThemeManager.secondaryTextColor
                    text: root.windows && !webView.supported
                          ? I18n.t("Cài Microsoft Edge WebView2 Runtime rồi khởi động lại Noza. Nếu đã cài, hãy kiểm tra lại bộ cài Noza.",
                                   "Install Microsoft Edge WebView2 Runtime and restart Noza. If already installed, check your Noza installation.")
                          : !root.available
                          ? I18n.t("Bạn có thể mở Teams trên trình duyệt hoặc chuyển sang chế độ Microsoft Graph API trong Cài đặt → Kết nối.",
                                   "You can open Teams in your browser or switch to Microsoft Graph API mode in Settings → Connections.")
                          : (!root.awake
                             ? I18n.t("WebView đã được giải phóng để tiết kiệm tối đa RAM. Bấm bên dưới để mở lại ngay phiên chat của bạn.",
                                      "The WebView has been unloaded to free RAM. Click below to wake your Teams session.")
                             : (root.occluded
                                ? I18n.t("Tạm ẩn khung web khi hộp thoại đang mở. Tin nhắn mới và badge vẫn tiếp tục đồng bộ.",
                                         "Web frame paused visually while a dialog is open. Notifications and unread badges remain active.")
                                : I18n.t("Đăng nhập trực tiếp tài khoản Microsoft của bạn (không cần quyền Azure Portal).",
                                         "Sign in directly with your Microsoft account (no Azure Portal access required).")))
                }

                ZBusyIndicator {
                    Layout.alignment: Qt.AlignHCenter
                    visible: root.available && root.awake && !root.occluded && webView.loading
                    running: visible
                }

                ZButton {
                    Layout.alignment: Qt.AlignHCenter
                    visible: root.windows && !webView.supported
                    text: I18n.t("Tải WebView2 từ Microsoft", "Get WebView2 from Microsoft")
                    onClicked: ZaloClient.openExternalUrl("https://developer.microsoft.com/microsoft-edge/webview2/")
                }

                ZButton {
                    Layout.alignment: Qt.AlignHCenter
                    visible: root.startupError !== ""
                    text: I18n.t("Thử lại", "Retry")
                    onClicked: root.startupError = ""
                }

                GridLayout {
                    Layout.alignment: Qt.AlignHCenter
                    columns: options.width < Theme.dp(370) ? 1 : 2
                    rowSpacing: Theme.dp(10)
                    columnSpacing: Theme.dp(10)
                    visible: !root.available || !root.awake

                    ZButton {
                        visible: root.available && !root.awake
                        text: I18n.t("Mở lại MS Teams", "Wake MS Teams")
                        variant: "primary"
                        onClicked: PlatformManager.teams.setWebActive(true)
                    }

                    ZButton {
                        visible: !root.available
                        text: I18n.t("Mở trên trình duyệt", "Open in browser")
                        variant: "primary"
                        onClicked: ZaloClient.openExternalUrl(PlatformManager.teams.webUrl)
                    }

                    ZButton {
                        visible: !root.available
                        text: I18n.t("Chuyển Graph API", "Switch to Graph API")
                        variant: "secondary"
                        onClicked: {
                            PlatformManager.teams.setMode("graph");
                            ZaloClient.openSettings("connections");
                        }
                    }
                }
            }
        }

        // Native OS WebView (WKWebView on macOS, WebView2 on Windows)
        ZNativeWebView {
            id: webView
            anchors.fill: parent
            active: root.available && root.awake
            occluded: root.occluded
            profileId: "teams"
            url: PlatformManager.teams.webUrl

            onTitleChanged: PlatformManager.teams.reportWebState(webView.loading, webView.title, webView.currentUrl)
            onCurrentUrlChanged: PlatformManager.teams.reportWebState(webView.loading, webView.title, webView.currentUrl)
            onLoadingChanged: PlatformManager.teams.reportWebState(webView.loading, webView.title, webView.currentUrl)
            onInitializationFailed: function(errorMessage: string): void {
                root.startupError = errorMessage;
                PlatformManager.teams.reportWebLoadFailed(errorMessage);
            }
            onLoadFailed: function(errorMessage: string): void {
                PlatformManager.teams.reportWebLoadFailed(errorMessage);
            }
            onWebNotificationReceived: function(title: string, body: string): void {
                PlatformManager.teams.reportWebNotification(title, body);
            }
        }

        Connections {
            target: PlatformManager.teams
            function onWebSessionClearRequested(): void {
                webView.clearSessionData();
            }
        }
    }
}
