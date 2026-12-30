pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ColumnLayout {
    id: aboutTab
    spacing: 16

    SettingsSectionTitle { text: I18n.t("Về ứng dụng", "About Noza") }

    Rectangle {
        id: aboutHeaderCard
        Layout.fillWidth: true
        Layout.preferredHeight: aboutHeaderRow.implicitHeight + 28
        radius: Theme.radiusMedium
        color: ThemeManager.cardBackgroundColor

        RowLayout {
            id: aboutHeaderRow
            anchors.left: aboutHeaderCard.left
            anchors.right: aboutHeaderCard.right
            anchors.verticalCenter: aboutHeaderCard.verticalCenter
            anchors.margins: 14
            spacing: 14

            Image {
                Layout.preferredWidth: 48
                Layout.preferredHeight: 48
                source: "qrc:/Zalos/assets/icons/noza.svg"
                sourceSize.width: Math.ceil(48 * Screen.devicePixelRatio)
                sourceSize.height: Math.ceil(48 * Screen.devicePixelRatio)
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3

                ZText {
                    text: "Noza v" + ZaloClient.appVersion
                    font.pixelSize: Theme.fontTitle
                    font.weight: Font.DemiBold
                }

                ZText {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: I18n.t("Ứng dụng nhắn tin bản địa siêu nhẹ, sẵn sàng cho AI (Local Search & MCP) cho macOS và Windows — mã nguồn mở MIT, kế thừa từ Nola & Zalos.",
                                 "Lightweight native AI-ready desktop messenger (Local Hybrid Search & MCP) for macOS and Windows — MIT open source, built on Nola & Zalos.")
                    font.pixelSize: Theme.fontSmall
                    color: ThemeManager.secondaryTextColor
                }
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 10

        Flow {
            Layout.fillWidth: true
            spacing: 10

            ZButton {
                objectName: "checkUpdatesNowButton"
                visible: ZaloClient.updates.updatesEnabled && !ZaloClient.updates.updateManagedByStore
                         && !ZaloClient.updates.updateInstalledRestartRequired && !ZaloClient.updates.updateReadyToInstall
                enabled: !Policy.demands("UpdatesDisabled") && !ZaloClient.updates.checkingForUpdates
                         && !ZaloClient.updates.updatingApp
                variant: "tonal"
                iconName: "refresh"
                text: ZaloClient.updates.checkingForUpdates
                      ? I18n.t("Đang kiểm tra…", "Checking…")
                      : I18n.t("Kiểm tra cập nhật ngay", "Check for updates now")
                onClicked: ZaloClient.updates.checkForUpdatesNow()
            }

            ZButton {
                visible: !ZaloClient.updates.updatesEnabled && !ZaloClient.updates.updateManagedByStore
                         && !Policy.demands("UpdatesDisabled")
                variant: "secondary"
                iconName: "open_external"
                text: I18n.t("Xem bản phát hành mới nhất", "View latest release")
                onClicked: ZaloClient.openExternalUrl("https://github.com/tranmanhtoan/noza/releases/latest")
            }

            ZButton {
                visible: ZaloClient.updates.canInAppUpdate && !ZaloClient.updates.updateInstalledRestartRequired
                         && !ZaloClient.updates.updateReadyToInstall
                enabled: !ZaloClient.updates.updatingApp && !ZaloClient.updates.checkingForUpdates
                variant: "tonal"
                iconName: "download"
                text: ZaloClient.updates.packageKind === "deb"
                      ? I18n.t("Tải & cài đặt (.deb)", "Download & install (.deb)")
                      : (ZaloClient.updates.packageKind === "rpm"
                         ? I18n.t("Tải & cài đặt (.rpm)", "Download & install (.rpm)")
                         : I18n.t("Tải & cập nhật", "Download & update"))
                onClicked: ZaloClient.updates.installAvailableUpdate()
            }

            ZButton {
                objectName: "updateInstallButton"
                visible: ZaloClient.updates.updateReadyToInstall
                variant: "primary"
                iconName: "refresh"
                text: I18n.t("Cài đặt và mở lại", "Install and reopen")
                onClicked: ZaloClient.updates.installAndRestart()
            }

            ZButton {
                visible: ZaloClient.updates.updateInstalledRestartRequired
                variant: "primary"
                iconName: "refresh"
                text: I18n.t("Khởi động lại ngay", "Restart now")
                onClicked: ZaloClient.restartApp()
            }

            ZButton {
                visible: ZaloClient.updates.updateAvailable && ZaloClient.updates.updateUrl !== "" && !ZaloClient.updates.updateInstalledRestartRequired
                variant: ZaloClient.updates.canInAppUpdate ? "secondary" : "tonal"
                iconName: ZaloClient.updates.canInAppUpdate ? "open_external" : "download"
                text: ZaloClient.updates.canInAppUpdate
                      ? I18n.t("Trang phát hành", "Release page")
                      : I18n.t("Tải bản mới", "Download update")
                onClicked: ZaloClient.openExternalUrl(ZaloClient.updates.updateUrl)
            }
        }

        Rectangle {
            id: updateProgressTrack
            visible: ZaloClient.updates.updatingApp
            Layout.fillWidth: true
            Layout.preferredHeight: 6
            radius: height / 2
            color: ThemeManager.hoverColor

            Rectangle {
                anchors.left: updateProgressTrack.left
                anchors.top: updateProgressTrack.top
                anchors.bottom: updateProgressTrack.bottom
                width: updateProgressTrack.width * Math.max(0.0, Math.min(1.0, ZaloClient.updates.updateProgress))
                radius: height / 2
                color: Theme.zaloBlue
            }
        }

        ZText {
            visible: ZaloClient.updates.updateStatus !== ""
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: ZaloClient.updates.updateStatus
            font.pixelSize: Theme.fontSmall
            font.weight: ZaloClient.updates.updateAvailable ? Font.DemiBold : Font.Normal
            color: ZaloClient.updates.updateAvailable ? Theme.linkColor : ThemeManager.secondaryTextColor
        }

        ZText {
            objectName: "updateStoreNote"
            visible: ZaloClient.updates.updateManagedByStore
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: I18n.t("Bản cài từ Snap Store hoặc Flathub sẽ tự cập nhật qua cửa hàng",
                         "Snap Store and Flathub builds update via the store")
            font.pixelSize: Theme.fontSmall
            color: ThemeManager.secondaryTextColor
        }

        ZText {
            visible: ZaloClient.updates.updateAvailable && ZaloClient.updates.packageKind === "nix"
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: I18n.t("Cập nhật bản Nix bằng nix flake update",
                         "Update Nix builds with nix flake update")
            font.pixelSize: Theme.fontCaption
            color: ThemeManager.secondaryTextColor
        }
    }

    SettingsRow {
        objectName: "updateCheckRow"
        visible: ZaloClient.updates.updatesEnabled
        title: I18n.t("Tự động kiểm tra cập nhật", "Check for updates automatically")
        subtitle: ZaloClient.updates.lastUpdateCheckText
        locked: Policy.isLocked("UpdatesDisabled")
        ZComboBox {
            id: updateFreqBox
            enabled: !Policy.isLocked("UpdatesDisabled")
            readonly property list<int> hours: [0, 1, 24, 168]
            readonly property list<var> labels: [I18n.t("Tắt", "Off"), I18n.t("Mỗi lần mở Noza", "Every launch"),
                    I18n.t("Hằng ngày", "Daily"), I18n.t("Hằng tuần", "Weekly")]
            model: labels
            currentIndex: Math.max(0, hours.indexOf(ZaloClient.updates.updateCheckHours))
            onActivated: function(index: int): void { ZaloClient.updates.setUpdateCheckHours(updateFreqBox.hours[index]); }
        }
    }

    SettingsToggleRow {
        objectName: "autoInstallRow"
        visible: ZaloClient.updates.inAppUpdateSupported
        title: I18n.t("Tự động tải và cài bản mới", "Download and install updates automatically")
        subtitle: I18n.t("Tự tải, kiểm tra và cài đặt khi có bản mới",
                         "Automatically download, verify, and install new releases")
        locked: Policy.isLocked("UpdatesDisabled")
        checked: ZaloClient.updates.autoInstallUpdates
        onToggled: function(value: bool): void { ZaloClient.updates.setAutoInstallUpdates(value); }
    }

    Rectangle {
        id: aboutMetaCard
        Layout.fillWidth: true
        Layout.preferredHeight: aboutMetaCol.implicitHeight + 24
        radius: Theme.radiusMedium
        color: ThemeManager.cardBackgroundColor

        ColumnLayout {
            id: aboutMetaCol
            anchors.left: aboutMetaCard.left
            anchors.right: aboutMetaCard.right
            anchors.verticalCenter: aboutMetaCard.verticalCenter
            anchors.margins: 14
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                ZText {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    wrapMode: Text.WordWrap
                    text: I18n.t("Tăng tốc phần cứng (GPU)", "Hardware acceleration (GPU)")
                    color: ThemeManager.secondaryTextColor
                }
                ZText {
                    text: ZaloClient.hardwareAcceleration
                          ? I18n.t("Đang bật", "Enabled")
                          : I18n.t("Đang tắt", "Disabled")
                    font.weight: Font.DemiBold
                    color: ZaloClient.hardwareAcceleration ? Theme.linkColor : ThemeManager.textColor
                }
            }

            RowLayout {
                Layout.fillWidth: true
                ZText {
                    Layout.fillWidth: true
                    text: I18n.t("Bộ kết xuất đồ họa", "Graphics renderer")
                    color: ThemeManager.secondaryTextColor
                }
                ZText {
                    text: ZaloClient.rendererBackend
                    font.weight: Font.DemiBold
                }
            }

            RowLayout {
                Layout.fillWidth: true
                ZText {
                    Layout.fillWidth: true
                    text: I18n.t("Phiên bản Qt & nền tảng", "Qt version & platform")
                    wrapMode: Text.WordWrap
                    color: ThemeManager.secondaryTextColor
                }
                ZText {
                    text: "Qt " + ZaloClient.qtRuntimeVersion + " (" + ZaloClient.platformName + ")"
                    font.weight: Font.DemiBold
                }
            }

            RowLayout {
                Layout.fillWidth: true
                ZText {
                    Layout.fillWidth: true
                    text: I18n.t("Chủ đề giao diện", "Theme mode")
                    color: ThemeManager.secondaryTextColor
                }
                ZText {
                    text: ThemeManager.themeMode === 1
                          ? I18n.t("Tối", "Dark")
                          : (ThemeManager.themeMode === 2
                             ? I18n.t("Theo hệ thống", "System")
                             : (ThemeManager.themeMode === 3
                                ? I18n.t("Ban mai", "Daybreak")
                                : I18n.t("Sáng", "Light")))
                    font.weight: Font.DemiBold
                }
            }
        }
    }

    Rectangle {
        antialiasing: true
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        color: ThemeManager.borderColor
    }

    ZText {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: I18n.t("Noza được phát triển dựa trên Nola và Zalos — các dự án mã nguồn mở theo giấy phép MIT.",
                     "Noza is built on Nola and Zalos, open-source projects under the MIT license.")
        font.pixelSize: Theme.fontSmall
        color: ThemeManager.secondaryTextColor
    }

    Flow {
        Layout.fillWidth: true
        spacing: 10

        ZButton {
            objectName: "aboutRiskNoticeButton"
            variant: "secondary"
            text: I18n.t("Cảnh báo về tài khoản", "Account warning")
            onClicked: riskText.visible = !riskText.visible
        }

        ZButton {
            objectName: "exportDiagnosticsButton"
            variant: "secondary"
            iconName: "download"
            text: I18n.t("Xuất gói chẩn đoán", "Export diagnostics")
            onClicked: diagnosticsDialog.start()
        }
    }

    RiskNoticeText {
        id: riskText
        objectName: "aboutRiskNoticeText"
        visible: false
        Layout.fillWidth: true
    }

    SettingsDiagnosticsDialog {
        id: diagnosticsDialog
    }
}
