pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import QtQuick.Layouts
import Zalos

ColumnLayout {
    id: appearanceTab
    property bool compact: false
    spacing: 14

    readonly property list<string> accentPresets: ["orange", "blue", "teal", "emerald", "violet", "rose"]
    property bool customAccentError: false

    function accentSwatch(preset: string): color {
        switch (preset) {
        case "orange": return "#F45C25";
        case "blue": return "#2563EB";
        case "teal": return "#0D9488";
        case "emerald": return "#16A34A";
        case "violet": return "#7C3AED";
        case "rose": return "#E11D48";
        default: return ThemeManager.customAccentHex;
        }
    }

    function applyCustomInput(): void {
        const ok = ThemeManager.setCustomAccent(hexField.text);
        appearanceTab.customAccentError = !ok;
        if (ok) customAccentPopup.close();
    }

    component PillSegment: Rectangle {
        id: seg
        property var items: []
        property int activeIndex: 0
        signal picked(int index)

        implicitHeight: Theme.dp(32)
        implicitWidth: segRow.implicitWidth + Theme.dp(6)
        radius: height / 2
        color: ThemeManager.inputFillColor
        border.width: 1
        border.color: ThemeManager.borderColor

        Row {
            id: segRow
            anchors.centerIn: parent
            spacing: Theme.dp(2)

            Repeater {
                model: seg.items
                delegate: Rectangle {
                    id: optRect
                    required property int index
                    required property string modelData
                    readonly property bool isSelected: optRect.index === seg.activeIndex

                    height: seg.implicitHeight - Theme.dp(6)
                    width: optLabel.implicitWidth + Theme.dp(16)
                    radius: height / 2
                    color: isSelected
                           ? ThemeManager.textColor
                           : (optMouse.containsMouse ? ThemeManager.hoverColor : "transparent")
                    Behavior on color { ColorAnimation { duration: Theme.animFast } }

                    ZText {
                        id: optLabel
                        anchors.centerIn: parent
                        text: optRect.modelData
                        font.pixelSize: Theme.fontSmall
                        font.weight: optRect.isSelected ? Font.DemiBold : Font.Medium
                        color: optRect.isSelected ? ThemeManager.cardBackgroundColor : ThemeManager.secondaryTextColor
                    }

                    MouseArea {
                        id: optMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: seg.picked(optRect.index)
                    }
                }
            }
        }
    }

    Rectangle {
        id: displayCard
        Layout.fillWidth: true
        implicitHeight: cardCol.implicitHeight + Theme.dp(36)
        radius: Theme.radiusLarge
        color: ThemeManager.cardBackgroundColor
        border.width: 1
        border.color: ThemeManager.borderColor
        clip: true

        ColumnLayout {
            id: cardCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Theme.dp(18)
            spacing: Theme.dp(18)

            // Header row
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.dp(12)

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.dp(3)

                    ZText {
                        text: I18n.t("Giao diện hiển thị", "Display & Appearance")
                        font.pixelSize: Theme.fontTitle
                        font.weight: Font.DemiBold
                    }

                    ZText {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: I18n.t("Đổi màu, chữ, bo góc và mật độ; áp dụng ngay trên thiết bị này",
                                     "Customize theme, font, roundness, and density; applies immediately on this device")
                        font.pixelSize: Theme.fontSmall
                        color: ThemeManager.secondaryTextColor
                    }
                }

                Rectangle {
                    id: resetPill
                    Layout.alignment: Qt.AlignTop
                    implicitHeight: Theme.dp(30)
                    implicitWidth: resetLabel.implicitWidth + Theme.dp(20)
                    radius: implicitHeight / 2
                    color: resetMouse.containsMouse ? ThemeManager.hoverColor : "transparent"
                    border.width: 1
                    border.color: ThemeManager.borderColor
                    Behavior on color { ColorAnimation { duration: Theme.animFast } }

                    ZText {
                        id: resetLabel
                        anchors.centerIn: parent
                        text: I18n.t("Đặt lại", "Reset")
                        font.pixelSize: Theme.fontSmall
                        font.weight: Font.Medium
                        color: ThemeManager.textColor
                    }

                    MouseArea {
                        id: resetMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: ThemeManager.resetAppearance()
                    }
                }
            }

            // Bảng màu (Full-width row)
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.dp(8)

                ZText {
                    text: I18n.t("Bảng màu", "Accent color")
                    font.pixelSize: Theme.fontSmall
                    font.weight: Font.Medium
                    color: ThemeManager.secondaryTextColor
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: Theme.dp(8)

                    Repeater {
                        model: appearanceTab.accentPresets
                        delegate: Item {
                            id: swItem
                            required property string modelData
                            readonly property bool selected: ThemeManager.accentPreset === swItem.modelData
                            width: Theme.dp(30)
                            height: Theme.dp(30)

                            Rectangle {
                                anchors.fill: parent
                                radius: width / 2
                                color: "transparent"
                                border.width: swItem.selected ? 2 : 0
                                border.color: ThemeManager.textColor
                            }

                            Rectangle {
                                anchors.centerIn: parent
                                width: swItem.selected ? Theme.dp(22) : Theme.dp(26)
                                height: width
                                radius: width / 2
                                color: appearanceTab.accentSwatch(swItem.modelData)
                                Behavior on width { NumberAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: ThemeManager.accentPreset = swItem.modelData
                            }
                        }
                    }

                    Row {
                        height: Theme.dp(30)
                        spacing: Theme.dp(8)

                        ZText {
                            anchors.verticalCenter: parent.verticalCenter
                            text: I18n.t("Màu tự chọn", "Custom")
                            font.pixelSize: Theme.fontSmall
                            color: ThemeManager.secondaryTextColor
                        }

                        Rectangle {
                            id: customColorBtn
                            anchors.verticalCenter: parent.verticalCenter
                            width: Theme.dp(24)
                            height: Theme.dp(24)
                            radius: Theme.corner(6)
                            color: ThemeManager.customAccentHex
                            border.width: ThemeManager.accentPreset === "custom" ? 2 : 1
                            border.color: ThemeManager.accentPreset === "custom" ? ThemeManager.textColor : ThemeManager.borderColor

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    hexField.text = ThemeManager.customAccentHex;
                                    appearanceTab.customAccentError = false;
                                    customAccentPopup.open();
                                }
                            }
                        }
                    }
                }
            }

            // Responsive Clean Control Grid (2 cols on medium, 3 cols on wide)
            GridLayout {
                Layout.fillWidth: true
                columns: appearanceTab.compact ? 1 : (appearanceTab.width < Theme.dp(620) ? 2 : 3)
                columnSpacing: Theme.dp(16)
                rowSpacing: Theme.dp(16)

                // 1. Chế độ sáng/tối
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.dp(6)
                    ZText {
                        text: I18n.t("Chế độ", "Theme")
                        font.pixelSize: Theme.fontSmall
                        font.weight: Font.Medium
                        color: ThemeManager.secondaryTextColor
                    }
                    PillSegment {
                        items: [I18n.t("Tự động", "Auto"), I18n.t("Sáng", "Light"), I18n.t("Tối", "Dark")]
                        activeIndex: ThemeManager.themeMode === 0 ? 1 : (ThemeManager.themeMode === 1 ? 2 : 0)
                        onPicked: function(idx: int): void {
                            if (idx === 0) {
                                ThemeManager.daybreakTone = 0;
                                ThemeManager.themeMode = 3;
                            } else if (idx === 1) {
                                ThemeManager.themeMode = 0;
                            } else {
                                ThemeManager.themeMode = 1;
                            }
                        }
                    }
                }

                // 2. Font chữ (3 lựa chọn)
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.dp(6)
                    ZText {
                        text: I18n.t("Font chữ", "Font")
                        font.pixelSize: Theme.fontSmall
                        font.weight: Font.Medium
                        color: ThemeManager.secondaryTextColor
                    }
                    PillSegment {
                        items: [I18n.t("Mặc định", "Default"), "Inter", I18n.t("Hệ thống", "System")]
                        activeIndex: ThemeManager.fontChoice === "Inter" ? 1 : (ThemeManager.fontChoice === ":desktop" ? 2 : 0)
                        onPicked: function(idx: int): void {
                            if (idx === 0) ThemeManager.fontChoice = "";
                            else if (idx === 1) ThemeManager.fontChoice = "Inter";
                            else ThemeManager.fontChoice = ":desktop";
                        }
                    }
                }

                // 3. Cỡ chữ
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.dp(6)
                    ZText {
                        text: I18n.t("Cỡ chữ", "Text size")
                        font.pixelSize: Theme.fontSmall
                        font.weight: Font.Medium
                        color: ThemeManager.secondaryTextColor
                    }
                    PillSegment {
                        items: [I18n.t("Nhỏ", "Small"), I18n.t("Vừa", "Medium"), I18n.t("Lớn", "Large")]
                        activeIndex: ThemeManager.messageTextSize <= 13 ? 0 : (ThemeManager.messageTextSize >= 16 ? 2 : 1)
                        onPicked: function(idx: int): void {
                            ThemeManager.messageTextSize = idx === 0 ? 13 : (idx === 2 ? 16 : 14);
                        }
                    }
                }

                // 4. Độ bo góc
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.dp(6)
                    ZText {
                        text: I18n.t("Độ bo góc", "Roundness")
                        font.pixelSize: Theme.fontSmall
                        font.weight: Font.Medium
                        color: ThemeManager.secondaryTextColor
                    }
                    PillSegment {
                        items: [I18n.t("Vuông", "Sharp"), I18n.t("Vừa", "Medium"), I18n.t("Tròn", "Round")]
                        activeIndex: ThemeManager.cornerStyle
                        onPicked: function(idx: int): void { ThemeManager.cornerStyle = idx; }
                    }
                }

                // 5. Mật độ
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.dp(6)
                    ZText {
                        text: I18n.t("Mật độ", "Density")
                        font.pixelSize: Theme.fontSmall
                        font.weight: Font.Medium
                        color: ThemeManager.secondaryTextColor
                    }
                    PillSegment {
                        items: [I18n.t("Thoải mái", "Roomy"), I18n.t("Vừa", "Normal"), I18n.t("Gọn", "Compact")]
                        activeIndex: ThemeManager.listDensity === 2 ? 0 : (ThemeManager.listDensity === 0 ? 2 : 1)
                        onPicked: function(idx: int): void {
                            ThemeManager.listDensity = idx === 0 ? 2 : (idx === 2 ? 0 : 1);
                        }
                    }
                }

                // 6. Ảnh đại diện & Giảm chuyển động
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.dp(16)

                    ColumnLayout {
                        spacing: Theme.dp(6)
                        ZText {
                            text: I18n.t("Ảnh đại diện", "Avatar")
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.Medium
                            color: ThemeManager.secondaryTextColor
                        }
                        PillSegment {
                            items: [I18n.t("Tròn", "Circle"), I18n.t("Bo góc", "Rounded")]
                            activeIndex: ThemeManager.avatarShape === 1 ? 1 : 0
                            onPicked: function(idx: int): void { ThemeManager.avatarShape = idx; }
                        }
                    }

                    ColumnLayout {
                        spacing: Theme.dp(6)
                        ZText {
                            text: I18n.t("Giảm chuyển động", "Reduce motion")
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.Medium
                            color: ThemeManager.secondaryTextColor
                        }
                        ZSwitch {
                            checked: ThemeManager.reducedMotion
                            onToggled: function(value: bool): void { ThemeManager.reducedMotion = value; }
                        }
                    }

                    ColumnLayout {
                        spacing: Theme.dp(6)
                        ZText {
                            text: I18n.t("Hiệu ứng kính mờ", "Glass effects")
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.Medium
                            color: ThemeManager.secondaryTextColor
                        }
                        ZSwitch {
                            checked: ThemeManager.glassEffects
                            enabled: !ThemeManager.reducedMotion
                            onToggled: function(value: bool): void { ThemeManager.glassEffects = value; }
                        }
                    }
                }
            }
        }
    }

    ZPopup {
        id: customAccentPopup
        parent: customColorBtn
        y: customColorBtn.height + Theme.dp(8)
        x: Math.min(0, appearanceTab.width - width)
        width: Theme.dp(240)
        padding: Theme.dp(12)

        ColumnLayout {
            width: parent.width
            spacing: Theme.dp(8)

            ZText {
                text: I18n.t("Nhập mã màu (HEX)", "Enter HEX color")
                font.pixelSize: Theme.fontSmall
                font.weight: Font.DemiBold
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.dp(6)

                ZTextField {
                    id: hexField
                    Layout.fillWidth: true
                    placeholderText: "#F45C25"
                    onAccepted: appearanceTab.applyCustomInput()
                }

                ZButton {
                    variant: "primary"
                    text: I18n.t("Áp dụng", "Apply")
                    onClicked: appearanceTab.applyCustomInput()
                }
            }

            ZText {
                visible: appearanceTab.customAccentError
                text: I18n.t("Mã màu không hợp lệ (ví dụ #F45C25)", "Invalid color code (e.g. #F45C25)")
                font.pixelSize: Theme.fontTiny
                color: ThemeManager.dangerHoverColor
            }
        }
    }
}
