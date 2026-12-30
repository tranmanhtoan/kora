pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ColumnLayout {
    id: navTab
    property bool compact: false
    spacing: 18

    component PreviewLabelDot: Item {
        id: pItem
        property string styleMode: "classic"
        property color dotColor: "#E5484D"
        property color darkDotColor: "#FF6F74"
        property string initials: "CV"
        property int badgeCount: 0
        property bool active: false
        readonly property color outlineColor: ThemeManager.railIsLight ? pItem.dotColor : pItem.darkDotColor

        width: Theme.dp(24)
        height: Theme.dp(24)

        Rectangle {
            visible: pItem.styleMode === "squircle" && pItem.active
            anchors.left: pItem.left
            anchors.leftMargin: -Theme.dp(5)
            anchors.verticalCenter: pItem.verticalCenter
            width: Theme.dp(3)
            height: Theme.dp(12)
            radius: width / 2
            color: ThemeManager.railForegroundColor
        }

        Rectangle {
            id: pDisc
            anchors.centerIn: parent
            width: Theme.dp(22)
            height: Theme.dp(22)
            radius: pItem.styleMode === "squircle" ? Theme.dp(6) : width / 2
            color: {
                if (pItem.styleMode === "outline")
                    return pItem.active ? ThemeManager.railSurfaceActiveTint : ThemeManager.railHoverClearColor;
                if (pItem.styleMode === "glass")
                    return pItem.active ? ThemeManager.railSurfaceActiveTint : ThemeManager.railSurfaceTint;
                if (pItem.styleMode === "squircle")
                    return pItem.active ? pItem.dotColor : ThemeManager.railSurfaceTint;
                return pItem.dotColor;
            }
            border.width: pItem.styleMode === "outline" ? Theme.dp(2) : (pItem.active ? 1.5 : 1)
            border.color: {
                if (pItem.styleMode === "outline")
                    return pItem.outlineColor;
                if (pItem.styleMode === "glass")
                    return pItem.active ? ThemeManager.railForegroundColor : ThemeManager.railSurfaceActiveTint;
                return pItem.active ? ThemeManager.railForegroundColor : "#40FFFFFF";
            }

            ZText {
                visible: ZaloClient.labelFolderBadge === "initials"
                anchors.centerIn: parent
                text: pItem.initials
                font.pixelSize: Theme.fontMicro
                font.weight: Font.DemiBold
                color: (pItem.styleMode === "classic" || (pItem.styleMode === "squircle" && pItem.active))
                       ? "#FFFFFF" : ThemeManager.railForegroundColor
            }

            ZIcon {
                visible: ZaloClient.labelFolderBadge !== "initials"
                anchors.centerIn: parent
                name: ZaloClient.labelFolderBadge === "folder" ? "folder" : "label"
                size: 11
                color: (pItem.styleMode === "classic" || (pItem.styleMode === "squircle" && pItem.active))
                       ? "#FFFFFF"
                       : (pItem.styleMode === "outline"
                          ? pItem.outlineColor
                          : ThemeManager.railForegroundColor)
            }
        }

        Rectangle {
            visible: pItem.styleMode === "glass"
            anchors.right: pDisc.right
            anchors.bottom: pDisc.bottom
            anchors.rightMargin: -1
            anchors.bottomMargin: -1
            width: Theme.dp(7)
            height: Theme.dp(7)
            radius: width / 2
            color: pItem.dotColor
            border.width: 1
            border.color: ThemeManager.railBackgroundColor
        }

        Rectangle {
            visible: ZaloClient.labelFolderShowCount && pItem.badgeCount > 0
            anchors.top: pDisc.top
            anchors.right: pDisc.right
            anchors.topMargin: -Theme.dp(2)
            anchors.rightMargin: -Theme.dp(3)
            width: Theme.dp(10)
            height: Theme.dp(10)
            radius: width / 2
            color: ThemeManager.surfaceColor
            border.width: 1
            border.color: ThemeManager.railBackgroundColor

            ZText {
                anchors.centerIn: parent
                text: "" + pItem.badgeCount
                font.pixelSize: Theme.dp(7)
                font.weight: Font.Bold
            }
        }
    }

    component LabelStyleTile: ColumnLayout {
        id: tile
        property string styleMode: "classic"
        property string label: ""
        readonly property bool selected: ZaloClient.labelFolderStyle === tile.styleMode

        Layout.fillWidth: true
        spacing: Theme.dp(6)

        Rectangle {
            id: tileBox
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.dp(50)
            radius: Theme.radiusMedium
            color: ThemeManager.railBackgroundColor
            clip: true

            Row {
                anchors.centerIn: parent
                spacing: Theme.dp(10)

                PreviewLabelDot { styleMode: tile.styleMode; dotColor: "#E5484D"; darkDotColor: "#FF6F74"; initials: "CV"; badgeCount: 3; active: true }
                PreviewLabelDot { styleMode: tile.styleMode; dotColor: "#2B974F"; darkDotColor: "#36BC63"; initials: "KH"; badgeCount: 2; active: false }
            }

            Rectangle {
                anchors.fill: parent
                radius: tileBox.radius
                color: "transparent"
                border.color: tile.selected ? Theme.zaloBlue : ThemeManager.borderColor
                border.width: tile.selected ? 2 : 1
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: ZaloClient.labelFolderStyle = tile.styleMode
            }
        }

        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            Layout.maximumWidth: tile.width
            spacing: Theme.dp(4)

            ZRadio {
                checked: tile.selected
                onClicked: ZaloClient.labelFolderStyle = tile.styleMode
            }

            ZText {
                Layout.fillWidth: true
                text: tile.label
                font.pixelSize: Theme.fontSmall
                font.weight: tile.selected ? Font.DemiBold : Font.Normal
                wrapMode: Text.WordWrap
            }
        }
    }

    SettingsSectionTitle { text: I18n.t("Biểu tượng nền tảng trên thanh điều hướng", "Platform icons on navigation bar") }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: Theme.dp(8)

        SettingsToggleRow {
            objectName: "showPlatformIconsRow"
            Layout.fillWidth: true
            title: I18n.t("Hiển thị biểu tượng chuyển nền tảng", "Show platform switcher icons")
            subtitle: I18n.t("Ẩn hoặc hiện các biểu tượng Zalo, Telegram, WhatsApp, LINE mà không ngắt kết nối nền tảng (vẫn chuyển nhanh qua Cmd/Ctrl+K)",
                             "Show or hide Zalo, Telegram, WhatsApp, and LINE icons without disconnecting them (still accessible via Cmd/Ctrl+K)")
            checked: PlatformManager.showPlatformIcons
            onToggled: function(value: bool): void { PlatformManager.showPlatformIcons = value; }
        }

        SettingsToggleRow {
            objectName: "showZaloIconRow"
            visible: PlatformManager.showPlatformIcons
            Layout.fillWidth: true
            title: "Zalo"
            subtitle: I18n.t("Hiển thị biểu tượng Zalo khi có nền tảng khác đang hiện",
                             "Show Zalo icon when other platforms are visible")
            checked: PlatformManager.showZaloIcon
            onToggled: function(value: bool): void { PlatformManager.showZaloIcon = value; }
        }

        SettingsToggleRow {
            objectName: "showTelegramIconRow"
            visible: PlatformManager.showPlatformIcons
            Layout.fillWidth: true
            title: "Telegram"
            subtitle: PlatformManager.telegram.enabled
                      ? I18n.t("Hiển thị biểu tượng Telegram trên thanh điều hướng", "Show Telegram icon on the navigation bar")
                      : I18n.t("Chưa bật Telegram trong Cài đặt → Kết nối", "Telegram is not enabled in Settings → Connections")
            checked: PlatformManager.showTelegramIcon
            onToggled: function(value: bool): void { PlatformManager.showTelegramIcon = value; }
        }

        SettingsToggleRow {
            objectName: "showWhatsAppIconRow"
            visible: PlatformManager.showPlatformIcons
            Layout.fillWidth: true
            title: "WhatsApp"
            subtitle: PlatformManager.whatsapp.enabled
                      ? I18n.t("Hiển thị biểu tượng WhatsApp trên thanh điều hướng", "Show WhatsApp icon on the navigation bar")
                      : I18n.t("Chưa bật WhatsApp trong Cài đặt → Kết nối", "WhatsApp is not enabled in Settings → Connections")
            checked: PlatformManager.showWhatsAppIcon
            onToggled: function(value: bool): void { PlatformManager.showWhatsAppIcon = value; }
        }

        SettingsToggleRow {
            objectName: "showLineIconRow"
            visible: PlatformManager.showPlatformIcons
            Layout.fillWidth: true
            title: "LINE"
            subtitle: PlatformManager.line.enabled
                      ? I18n.t("Hiển thị biểu tượng LINE trên thanh điều hướng", "Show LINE icon on the navigation bar")
                      : I18n.t("Chưa bật LINE trong Cài đặt → Kết nối", "LINE is not enabled in Settings → Connections")
            checked: PlatformManager.showLineIcon
            onToggled: function(value: bool): void { PlatformManager.showLineIcon = value; }
        }

        SettingsToggleRow {
            objectName: "showTeamsIconRow"
            visible: PlatformManager.showPlatformIcons
            Layout.fillWidth: true
            title: "MS Teams"
            subtitle: PlatformManager.teams.enabled
                      ? I18n.t("Hiển thị biểu tượng MS Teams trên thanh điều hướng", "Show MS Teams icon on the navigation bar")
                      : I18n.t("Chưa bật MS Teams trong Cài đặt → Kết nối", "MS Teams is not enabled in Settings → Connections")
            checked: PlatformManager.showTeamsIcon
            onToggled: function(value: bool): void { PlatformManager.showTeamsIcon = value; }
        }

        SettingsToggleRow {
            objectName: "showConnectionsButtonRow"
            Layout.fillWidth: true
            title: I18n.t("Nút lối tắt Kết nối", "Connections shortcut button")
            subtitle: I18n.t("Hiển thị biểu tượng phích cắm mở nhanh Cài đặt → Kết nối",
                             "Show the plug icon to open Settings → Connections")
            checked: PlatformManager.showConnectionsButton
            onToggled: function(value: bool): void { PlatformManager.showConnectionsButton = value; }
        }
    }

    SettingsSectionTitle { text: I18n.t("Tiện ích trên thanh điều hướng", "Navigation shortcuts") }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: Theme.dp(8)

        SettingsToggleRow {
            objectName: "showBusinessButtonRow"
            Layout.fillWidth: true
            title: I18n.t("Công cụ zBusiness", "zBusiness tools")
            subtitle: I18n.t("Lối tắt danh mục sản phẩm và trả lời tự động",
                             "Shortcut to product catalog and auto-reply")
            checked: ZaloClient.showBusinessButton
            onToggled: function(value: bool): void { ZaloClient.showBusinessButton = value; }
        }

        SettingsToggleRow {
            objectName: "showKikiButtonRow"
            Layout.fillWidth: true
            title: I18n.t("Noza AI", "Noza AI")
            subtitle: I18n.t("Nút mở trung tâm Noza AI (Tìm kiếm ngữ nghĩa & MCP) trên thanh điều hướng",
                             "Button to open the Noza AI hub (Semantic Search & MCP) on the navigation bar")
            checked: ZaloClient.showKikiButton
            onToggled: function(value: bool): void { ZaloClient.showKikiButton = value; }
        }

        SettingsToggleRow {
            objectName: "showLabelFoldersRow"
            Layout.fillWidth: true
            title: I18n.t("Thẻ phân loại", "Labels")
            subtitle: I18n.t("Ghim thẻ phân loại lên thanh điều hướng để lọc nhanh hội thoại",
                             "Pin labels to the navigation bar to filter chats quickly")
            checked: ZaloClient.showLabelFolders
            onToggled: function(value: bool): void { ZaloClient.showLabelFolders = value; }
        }
    }

    SettingsSectionTitle {
        visible: ZaloClient.showLabelFolders
        text: I18n.t("Giao diện thẻ phân loại", "Label style")
    }

    GridLayout {
        visible: ZaloClient.showLabelFolders
        Layout.fillWidth: true
        columns: navTab.compact ? 2 : 4
        columnSpacing: Theme.dp(8)
        rowSpacing: Theme.dp(8)

        LabelStyleTile {
            objectName: "folderStyleClassicOption"
            styleMode: "classic"
            label: I18n.t("Cổ điển", "Classic")
        }

        LabelStyleTile {
            objectName: "folderStyleSquircleOption"
            styleMode: "squircle"
            label: I18n.t("Bo góc", "Squircle")
        }

        LabelStyleTile {
            objectName: "folderStyleOutlineOption"
            styleMode: "outline"
            label: I18n.t("Viền màu", "Ring")
        }

        LabelStyleTile {
            objectName: "folderStyleGlassOption"
            styleMode: "glass"
            label: I18n.t("Kính mờ", "Frosted")
        }
    }

    SettingsToggleRow {
        objectName: "labelFolderCountRow"
        visible: ZaloClient.showLabelFolders
        Layout.fillWidth: true
        title: I18n.t("Hiện số hội thoại trên mỗi thẻ", "Show chat count on each label")
        checked: ZaloClient.labelFolderShowCount
        onToggled: function(value: bool): void { ZaloClient.labelFolderShowCount = value; }
    }

    SettingsRow {
        id: insideRow
        objectName: "labelFolderBadgeRow"
        visible: ZaloClient.showLabelFolders
        title: I18n.t("Hiển thị bên trong thẻ", "Inside each label")
        readonly property real optionWidth: Math.min(Theme.dp(112), (insideRow.width - Theme.dp(28) - 16) / 3)

        SettingsSegmentedOption {
            objectName: "folderBadgeInitialsOption"
            Layout.preferredWidth: insideRow.optionWidth
            label: I18n.t("Chữ viết tắt", "Initials")
            selected: ZaloClient.labelFolderBadge === "initials"
            onChosen: ZaloClient.labelFolderBadge = "initials"
        }

        SettingsSegmentedOption {
            objectName: "folderBadgeTagOption"
            Layout.preferredWidth: insideRow.optionWidth
            label: I18n.t("Biểu tượng thẻ", "Tag icon")
            selected: ZaloClient.labelFolderBadge === "tag"
            onChosen: ZaloClient.labelFolderBadge = "tag"
        }

        SettingsSegmentedOption {
            objectName: "folderBadgeFolderOption"
            Layout.preferredWidth: insideRow.optionWidth
            label: I18n.t("Biểu tượng ngăn", "Category icon")
            selected: ZaloClient.labelFolderBadge === "folder"
            onChosen: ZaloClient.labelFolderBadge = "folder"
        }
    }
}
