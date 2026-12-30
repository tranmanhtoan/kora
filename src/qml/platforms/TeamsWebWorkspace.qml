pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ColumnLayout {
    id: root
    property bool occluded: false
    readonly property bool awake: PlatformManager.teams.webActive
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
                Layout.fillWidth: true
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
                visible: webView.supported && root.awake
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
                visible: webView.supported && root.awake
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
                visible: webView.supported && root.awake
                width: Theme.dp(28)
                height: Theme.dp(28)
                iconName: "moon"
                iconSize: 15
                iconColor: ThemeManager.secondaryTextColor
                tooltip: I18n.t("Ngủ đông tab Teams (giải phóng RAM)", "Hibernate Teams tab (free RAM)")
                onClicked: PlatformManager.teams.setWebActive(false)
            }

            ZIconButton {
                visible: webView.supported && root.awake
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
            visible: webView.supported && root.awake && webView.loading
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            height: 2
            width: Math.max(Theme.dp(24), parent.width * webView.loadProgress)
            color: root.teams.accentColor
            Behavior on width { NumberAnimation { duration: 140 } }
        }
    }

    // ─── WebView Content Host ─────────────────────────────────────────────────
    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        color: ThemeManager.backgroundColor

        // Placeholder shown behind native view during loading or when a modal occludes WebView
        ColumnLayout {
            anchors.centerIn: parent
            width: Math.min(parent.width - Theme.dp(48), Theme.dp(420))
            spacing: Theme.dp(12)
            visible: !webView.supported || !root.awake || root.occluded || (webView.loading && webView.currentUrl === "")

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
                text: !webView.supported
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
                text: !webView.supported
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
                visible: webView.supported && root.awake && !root.occluded && webView.loading
                running: visible
            }

            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: Theme.dp(10)
                visible: !webView.supported || !root.awake

                ZButton {
                    visible: webView.supported && !root.awake
                    text: I18n.t("Mở lại MS Teams", "Wake MS Teams")
                    variant: "primary"
                    onClicked: PlatformManager.teams.setWebActive(true)
                }

                ZButton {
                    visible: !webView.supported
                    text: I18n.t("Mở trên trình duyệt", "Open in browser")
                    variant: "primary"
                    onClicked: ZaloClient.openExternalUrl(PlatformManager.teams.webUrl)
                }

                ZButton {
                    visible: !webView.supported
                    text: I18n.t("Chuyển Graph API", "Switch to Graph API")
                    variant: "secondary"
                    onClicked: {
                        PlatformManager.teams.setMode("graph");
                        ZaloClient.openSettings("connections");
                    }
                }
            }
        }

        // Native OS WebView (WKWebView on macOS)
        ZNativeWebView {
            id: webView
            anchors.fill: parent
            active: webView.supported && root.awake
            occluded: root.occluded
            profileId: "teams"
            url: PlatformManager.teams.webUrl

            onTitleChanged: PlatformManager.teams.reportWebState(webView.loading, webView.title, webView.currentUrl)
            onCurrentUrlChanged: PlatformManager.teams.reportWebState(webView.loading, webView.title, webView.currentUrl)
            onLoadingChanged: PlatformManager.teams.reportWebState(webView.loading, webView.title, webView.currentUrl)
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
