pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import QtQuick.Layouts
import Zalos

Rectangle {
    id: root

    signal shortcutsRequested()
    signal logoutRequested()
    signal accountsRequested()
    color: ThemeManager.railBackgroundColor

    readonly property string currentTab: ZaloClient.currentNavigationTab
    readonly property bool compact: width < Theme.railWidth
    property bool portraitWindow: false
    readonly property bool clickOnlyMenus: root.compact || root.portraitWindow
    readonly property int buttonSize: compact ? Theme.dp(40) : Theme.dp(48)
    readonly property int iconSize: compact ? 22 : 24
    readonly property bool foldersShown: ZaloClient.showLabelFolders && ZaloClient.labelRows.count > 0
    readonly property string folderStyle: ZaloClient.labelFolderStyle
    readonly property string folderBadge: ZaloClient.labelFolderBadge
    readonly property bool folderShowCount: ZaloClient.labelFolderShowCount

    component RailButton: Rectangle {
        id: btn
        property string icon: ""
        property string activeIcon: btn.icon
        property bool outline: false
        property string tip: ""
        property bool active: false
        property int badge: 0
        readonly property bool hovered: btnMouse.containsMouse
        signal clicked()

        Layout.alignment: Qt.AlignHCenter
        Layout.preferredWidth: root.compact ? Theme.dp(38) : Theme.dp(42)
        Layout.preferredHeight: root.compact ? Theme.dp(38) : Theme.dp(42)
        radius: Theme.radiusMedium
        color: "transparent"
        Accessible.role: Accessible.PageTab
        Accessible.name: btn.tip
        Accessible.checkable: true
        Accessible.checked: btn.active
        Accessible.focusable: true
        Accessible.onPressAction: btn.clicked()
        scale: btnMouse.pressed ? 0.94 : 1.0
        Behavior on scale { NumberAnimation { duration: Theme.animInstant; easing.type: Easing.OutCubic } }

        Rectangle {
            anchors.left: parent.left
            anchors.leftMargin: -Theme.dp(6)
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.dp(3)
            height: btn.active ? Theme.dp(18) : 0
            radius: width / 2
            color: Theme.zaloBlue
            opacity: btn.active ? 1.0 : 0.0
            Behavior on height { NumberAnimation { duration: Theme.animNormal; easing.type: Easing.OutCubic } }
            Behavior on opacity { NumberAnimation { duration: Theme.animFast } }
        }

        Rectangle {
            anchors.fill: parent
            radius: btn.radius
            color: btnMouse.pressed ? ThemeManager.railButtonPressedColor : ThemeManager.railButtonHoverColor
            opacity: btnMouse.containsMouse && !btn.active ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Theme.animFast } }
        }
        Rectangle {
            anchors.fill: parent
            radius: btn.radius
            color: btnMouse.containsMouse ? ThemeManager.railActiveHoverColor : ThemeManager.railActiveButtonColor
            opacity: btn.active ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Theme.animFast } }
        }

        ZIcon {
            anchors.centerIn: parent
            name: btn.active ? btn.activeIcon : btn.icon
            filled: btn.active && !btn.outline
            size: root.iconSize
            color: btn.active
                   ? (ThemeManager.railIsLight ? ThemeManager.accentColor : ThemeManager.accentTonalTextColor)
                   : ThemeManager.railForegroundColor
            opacity: !btn.active && !btnMouse.containsMouse ? 0.68 : 1.0
        }

        Rectangle {
            visible: btn.badge > 0
            scale: btn.badge > 0 ? 1.0 : 0.0
            Behavior on scale { NumberAnimation { duration: Theme.animSpring; easing.type: Easing.OutBack } }
            anchors.top: btn.top
            anchors.right: btn.right
            anchors.topMargin: -Theme.dp(3)
            anchors.rightMargin: -Theme.dp(4)
            height: Theme.dp(19)
            width: Math.max(Theme.dp(19), badgeText.implicitWidth + Theme.dp(10))
            radius: height / 2
            color: Theme.badgeRed
            border.color: root.color
            border.width: 2

            ZText {
                id: badgeText
                anchors.centerIn: parent
                mono: true
                text: btn.badge > 99 ? "99+" : btn.badge
                color: "#FFFFFF"
                font.pixelSize: Theme.fontTiny
                font.weight: Font.DemiBold
            }
        }

        MouseArea {
            id: btnMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: btn.clicked()
        }

        ZTip {
            shown: btnMouse.containsMouse && btn.tip !== ""
            openDelay: 400
            text: btn.tip
        }
    }

    component PlatformButton: Rectangle {
        id: pbtn
        property string platformId: ""
        property string icon: ""
        property color brandColor: Theme.zaloBlue
        property string tip: ""
        property bool active: false
        property bool connected: false
        property int badge: 0
        signal clicked()

        Layout.alignment: Qt.AlignHCenter
        Layout.preferredWidth: root.compact ? Theme.dp(36) : Theme.dp(40)
        Layout.preferredHeight: root.compact ? Theme.dp(36) : Theme.dp(40)
        radius: Theme.radiusMedium
        color: pbtn.active ? pbtn.brandColor
               : (pbtnMouse.containsMouse ? ThemeManager.railButtonHoverColor : ThemeManager.railSurfaceTint)
        Behavior on color { ColorAnimation { duration: Theme.animFast } }

        Rectangle {
            anchors.left: parent.left
            anchors.leftMargin: -Theme.dp(7)
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.dp(3)
            height: pbtn.active ? Theme.dp(18) : 0
            radius: width / 2
            color: pbtn.brandColor
            opacity: pbtn.active ? 1.0 : 0.0
            Behavior on height { NumberAnimation { duration: Theme.animNormal; easing.type: Easing.OutCubic } }
            Behavior on opacity { NumberAnimation { duration: Theme.animFast } }
        }

        ZIcon {
            anchors.centerIn: parent
            name: pbtn.icon
            size: root.compact ? 18 : 20
            color: pbtn.active ? "#FFFFFF" : ThemeManager.railForegroundColor
            opacity: pbtn.active || pbtnMouse.containsMouse ? 1.0 : 0.78
        }

        Rectangle {
            visible: pbtn.connected && !pbtn.active
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: Theme.dp(2)
            width: Theme.dp(8)
            height: Theme.dp(8)
            radius: width / 2
            color: "#22C55E"
            border.color: root.color
            border.width: 1.5
        }

        Rectangle {
            visible: pbtn.badge > 0
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.topMargin: -Theme.dp(3)
            anchors.rightMargin: -Theme.dp(4)
            height: Theme.dp(17)
            width: Math.max(Theme.dp(17), pBadgeText.implicitWidth + Theme.dp(8))
            radius: height / 2
            color: Theme.badgeRed
            border.color: root.color
            border.width: 1.5

            ZText {
                id: pBadgeText
                anchors.centerIn: parent
                mono: true
                text: pbtn.badge > 99 ? "99+" : "" + pbtn.badge
                color: "#FFFFFF"
                font.pixelSize: Theme.fontMicro
                font.weight: Font.DemiBold
            }
        }

        MouseArea {
            id: pbtnMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: pbtn.clicked()
        }

        ZTip {
            shown: pbtnMouse.containsMouse && pbtn.tip !== ""
            openDelay: 350
            text: pbtn.tip
        }
    }

    component LabelFolder: Item {
        id: folder
        objectName: "labelFolderItem"
        required property LabelView row
        property bool active: false
        signal clicked()
        signal addRequested()
        signal contextRequested(Item source)

        Layout.alignment: Qt.AlignHCenter
        Layout.preferredWidth: root.compact ? Theme.dp(40) : Theme.dp(44)
        Layout.preferredHeight: root.compact ? Theme.dp(40) : Theme.dp(44)

        Rectangle {
            visible: root.folderStyle === "squircle" && (folder.active || folderMouse.containsMouse)
            anchors.left: folder.left
            anchors.leftMargin: root.compact ? -Theme.dp(4) : -Theme.dp(8)
            anchors.verticalCenter: folder.verticalCenter
            width: Theme.dp(3)
            height: folder.active ? Theme.dp(20) : Theme.dp(10)
            radius: width / 2
            color: ThemeManager.railForegroundColor
            Behavior on height { NumberAnimation { duration: 120; easing.type: Easing.OutQuad } }
        }

        Rectangle {
            id: folderDisc
            anchors.centerIn: parent
            width: root.compact ? Theme.dp(40) : Theme.dp(44)
            height: width
            radius: root.folderStyle === "squircle" ? Theme.corner(12) : width / 2
            color: {
                if (root.folderStyle === "outline")
                    return folder.active ? ThemeManager.railSurfaceActiveTint : (folderMouse.containsMouse ? ThemeManager.railSurfaceTint : ThemeManager.railHoverClearColor);
                if (root.folderStyle === "glass")
                    return folder.active ? ThemeManager.railSurfaceActiveTint : (folderMouse.containsMouse ? ThemeManager.railSurfaceTint : ThemeManager.railHoverClearColor);
                if (root.folderStyle === "squircle") {
                    if (folder.active) return ThemeManager.isDarkMode ? folder.row.dotOnDark : folder.row.dotColor;
                    return folderMouse.containsMouse ? ThemeManager.railSurfaceActiveTint : ThemeManager.railSurfaceTint;
                }
                return ThemeManager.isDarkMode
                       ? (folder.active ? folder.row.dotFillStrong
                          : (folderMouse.containsMouse ? folder.row.dotFillSoft : folder.row.dotFillClear))
                       : (folderMouse.containsMouse ? folder.row.dotLighter : folder.row.dotColor);
            }
            border.color: {
                if (root.folderStyle === "outline")
                    return ThemeManager.railIsLight ? folder.row.dotColor : (ThemeManager.isDarkMode ? folder.row.dotOnDark : folder.row.dotOnRail);
                if (root.folderStyle === "glass")
                    return folder.active ? ThemeManager.railForegroundColor : ThemeManager.railSurfaceTint;
                return folder.active ? ThemeManager.railForegroundColor : (!ThemeManager.railIsLight ? "#59FFFFFF" : "#33000000");
            }
            border.width: {
                if (root.folderStyle === "outline") return folder.active ? Theme.dp(3) : Theme.dp(2);
                if (root.folderStyle === "glass") return folder.active ? 2 : 1;
                return folder.active ? 2 : (root.folderStyle === "classic" && !ThemeManager.isDarkMode ? 1 : 0);
            }
            Behavior on color { ColorAnimation { duration: 140 } }

            readonly property color fgColor: {
                if (root.folderStyle === "classic")
                    return ThemeManager.isDarkMode ? folder.row.dotOnDark : (folder.row.lightDot ? "#1F2937" : "#FFFFFF");
                if (root.folderStyle === "squircle")
                    return folder.active ? (folder.row.lightDot ? "#1F2937" : "#FFFFFF") : ThemeManager.railForegroundColor;
                if (root.folderStyle === "outline")
                    return ThemeManager.railIsLight ? folder.row.dotColor : (ThemeManager.isDarkMode ? folder.row.dotOnDark : ThemeManager.railForegroundColor);
                return ThemeManager.railForegroundColor;
            }

            ZText {
                visible: root.folderBadge === "initials"
                anchors.centerIn: parent
                width: folderDisc.width - 6
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: folder.row.initials
                color: folderDisc.fgColor
                font.pixelSize: Math.max(11, Math.floor(folderDisc.width * 0.34))
                font.weight: Font.Medium
            }

            ZIcon {
                visible: root.folderBadge !== "initials"
                anchors.centerIn: parent
                name: root.folderBadge === "folder" ? "folder" : "label"
                size: root.compact ? 18 : 20
                color: folderDisc.fgColor
            }
        }

        Rectangle {
            visible: root.folderStyle === "glass"
            anchors.right: folderDisc.right
            anchors.bottom: folderDisc.bottom
            width: Theme.dp(11)
            height: Theme.dp(11)
            radius: width / 2
            color: ThemeManager.isDarkMode ? folder.row.dotOnDark : folder.row.dotColor
            border.width: 1.5
            border.color: ThemeManager.railBackgroundColor
        }

        Rectangle {
            visible: root.folderShowCount && folder.row.count > 0
            anchors.top: folderDisc.top
            anchors.right: folderDisc.right
            anchors.topMargin: -Theme.dp(2)
            anchors.rightMargin: -Theme.dp(2)
            height: Theme.dp(16)
            width: Math.max(Theme.dp(16), folderCountText.implicitWidth + Theme.dp(8))
            radius: Theme.dp(8)
            color: ThemeManager.surfaceColor
            border.color: ThemeManager.railBackgroundColor
            border.width: 1

            ZText {
                id: folderCountText
                anchors.centerIn: parent
                text: folder.row.count > 99 ? "99+" : "" + folder.row.count
                font.pixelSize: Theme.fontMicro
                font.weight: Font.DemiBold
            }
        }

        MouseArea {
            id: folderMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onClicked: function(mouse: MouseEvent) {
                if (mouse.button === Qt.RightButton) folder.contextRequested(folder);
                else if (mouse.modifiers & Qt.ControlModifier) folder.addRequested();
                else folder.clicked();
            }
        }
    }

    Flickable {
        id: railViewport
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: railColumn.height + Theme.dp(32)
        interactive: contentHeight > height
        boundsBehavior: Flickable.StopAtBounds
        T.ScrollBar.vertical: ZScrollBar {}

        ColumnLayout {
            id: railColumn
            y: Theme.dp(20)
            width: railViewport.width
            height: Math.max(implicitHeight, railViewport.height - Theme.dp(32))
            spacing: Theme.dp(4)

            Item {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: root.buttonSize
                Layout.preferredHeight: root.buttonSize
                Layout.bottomMargin: Theme.dp(16)

                Rectangle {
                    objectName: "accountRing"
                    visible: Accounts.several
                    anchors.fill: parent
                    anchors.margins: -Theme.dp(1)
                    radius: Theme.avatarCorner(width)
                    color: Accounts.color
                    border.color: Theme.textOnColor
                    border.width: 1
                }

                ZAvatar {
                    anchors.centerIn: parent
                    size: root.compact ? 36 : 44
                    avatarUrl: ZaloClient.currentUserAvatar
                    name: ZaloClient.currentUserName
                    isOnline: ZaloClient.isConnected && ZaloClient.showOnlineStatus
                    showStatusDot: true
                }

                Rectangle {
                    objectName: "otherAccountsUnread"
                    visible: Accounts.unreadElsewhere > 0
                    anchors.top: parent.top
                    anchors.right: parent.right
                    anchors.margins: -Theme.dp(2)
                    width: Theme.dp(12)
                    height: Theme.dp(12)
                    radius: width / 2
                    color: Theme.badgeRed
                    border.color: root.color
                    border.width: 2
                }

                MouseArea {
                    id: avatarMouse
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    hoverEnabled: true
                    onClicked: {
                        if (root.clickOnlyMenus) accountMenu.toggle();
                        else if (!accountMenu.opened) accountMenu.open();
                    }
                    onContainsMouseChanged: {
                        if (root.clickOnlyMenus) return;
                        if (containsMouse) {
                            if (!accountMenu.opened) accountMenu.open();
                        } else {
                            accountMenu.scheduleClose();
                        }
                    }
                }
                ZTip {
                    shown: avatarMouse.containsMouse && !accountMenu.opened && ZaloClient.currentUserName !== ""
                    openDelay: 400
                    text: ZaloClient.currentUserName
                }
            }

            // Platform Switcher (Zalo / Telegram / WhatsApp / LINE)
            PlatformButton {
                visible: PlatformManager.showPlatformIcons && PlatformManager.showZaloIcon && PlatformManager.hasAnyExternalIconVisible
                platformId: "zalo"
                icon: "zalo_platform"
                brandColor: "#0068FF"
                tip: "Zalo"
                active: PlatformManager.isZaloActive
                connected: ZaloClient.isConnected
                badge: PlatformManager.isZaloActive ? 0 : ZaloClient.conversationModel.totalUnreadCount
                onClicked: PlatformManager.setActivePlatform("zalo")
            }

            PlatformButton {
                visible: PlatformManager.showPlatformIcons && PlatformManager.showTelegramIcon && PlatformManager.telegram.enabled
                platformId: "telegram"
                icon: "telegram"
                brandColor: PlatformManager.telegram.accentColor
                tip: "Telegram"
                active: PlatformManager.activePlatform === "telegram"
                connected: PlatformManager.telegram.connected
                badge: PlatformManager.telegram.unreadCount
                onClicked: PlatformManager.setActivePlatform("telegram")
            }

            PlatformButton {
                visible: PlatformManager.showPlatformIcons && PlatformManager.showWhatsAppIcon && PlatformManager.whatsapp.enabled
                platformId: "whatsapp"
                icon: "whatsapp"
                brandColor: PlatformManager.whatsapp.accentColor
                tip: "WhatsApp"
                active: PlatformManager.activePlatform === "whatsapp"
                connected: PlatformManager.whatsapp.connected
                badge: PlatformManager.whatsapp.unreadCount
                onClicked: PlatformManager.setActivePlatform("whatsapp")
            }

            PlatformButton {
                visible: PlatformManager.showPlatformIcons && PlatformManager.showLineIcon && PlatformManager.line.enabled
                platformId: "line"
                icon: "line"
                brandColor: PlatformManager.line.accentColor
                tip: "LINE"
                active: PlatformManager.activePlatform === "line"
                connected: PlatformManager.line.connected
                badge: PlatformManager.line.unreadCount
                onClicked: PlatformManager.setActivePlatform("line")
            }

            PlatformButton {
                visible: PlatformManager.showPlatformIcons && PlatformManager.showTeamsIcon && PlatformManager.teams.enabled
                platformId: "teams"
                icon: "teams"
                brandColor: PlatformManager.teams.accentColor
                tip: "MS Teams"
                active: PlatformManager.activePlatform === "teams"
                connected: PlatformManager.teams.connected
                badge: PlatformManager.teams.unreadCount
                onClicked: PlatformManager.setActivePlatform("teams")
            }

            RailButton {
                visible: PlatformManager.showConnectionsButton
                icon: "plug"
                outline: true
                tip: I18n.t("Kết nối Telegram · WhatsApp · LINE · MS Teams", "Connect Telegram · WhatsApp · LINE · MS Teams")
                active: false
                onClicked: ZaloClient.openSettings("connections")
            }

            ZMenuDivider {
                visible: PlatformManager.hasAnyExternalIconVisible || PlatformManager.showConnectionsButton
                color: ThemeManager.railDividerColor
                Layout.leftMargin: Theme.dp(10)
                Layout.rightMargin: Theme.dp(10)
                Layout.topMargin: Theme.dp(2)
                Layout.bottomMargin: Theme.dp(2)
            }

            RailButton {
                icon: "rail_chat"
                activeIcon: "rail_chat_on"
                tip: I18n.t("Tin nhắn", "Messages")
                active: PlatformManager.isZaloActive && root.currentTab === "messages" && (!root.foldersShown || ZaloClient.conversationModel.labelFilters.length === 0)
                        && !(ZaloClient.currentConversationId !== "" && ZaloClient.currentConversationId === ZaloClient.myCloudId)
                badge: PlatformManager.isZaloActive ? ZaloClient.conversationModel.totalUnreadCount : 0
                onClicked: {
                    PlatformManager.setActivePlatform("zalo");
                    ZaloClient.openMessagesTab();
                    if (root.foldersShown) ZaloClient.conversationModel.setLabelFilter(0);
                }
            }

            RailButton {
                objectName: "contactsRailButton"
                icon: "rail_contacts"
                tip: I18n.t("Danh bạ", "Contacts")
                active: PlatformManager.isZaloActive && root.currentTab === "contacts"
                badge: ZaloClient.unreadFriendRequestCount
                onClicked: {
                    PlatformManager.setActivePlatform("zalo");
                    ZaloClient.setCurrentNavigationTab("contacts");
                    if (ZaloClient.contactModel.activeCategory === "") {
                        ZaloClient.contactModel.setCategoryFilter("friends");
                    }
                }
            }

            ZMenuDivider { color: ThemeManager.railDividerColor; visible: root.foldersShown; Layout.leftMargin: Theme.dp(10); Layout.rightMargin: Theme.dp(10); Layout.topMargin: Theme.dp(4); Layout.bottomMargin: Theme.dp(4) }

            Flickable {
                id: folderFlick
                Layout.preferredHeight: root.buttonSize
                visible: root.foldersShown
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: width
                contentHeight: folderColumn.implicitHeight + 8
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                flickDeceleration: 6000
                maximumFlickVelocity: 2500
                T.ScrollBar.vertical: ZScrollBar {
                    id: folderScroll
                    policy: T.ScrollBar.AsNeeded
                }

                ColumnLayout {
                    id: folderColumn
                    y: 4
                    width: folderFlick.contentWidth
                    spacing: 4
                    Repeater {
                        model: ZaloClient.labelRows.rows
                        LabelFolder {
                            id: labelFolderItem
                            required property LabelView modelData
                            row: modelData
                            active: PlatformManager.isZaloActive && ZaloClient.currentNavigationTab === "messages" && ZaloClient.conversationModel.labelFilters.includes(modelData.id)
                            onContextRequested: function(source: Item) { root.openLabelMenu(source, labelFolderItem.row); }
                            onClicked: {
                                const alone = PlatformManager.isZaloActive && labelFolderItem.active
                                              && ZaloClient.conversationModel.labelFilters.length === 1;
                                PlatformManager.setActivePlatform("zalo");
                                ZaloClient.setCurrentNavigationTab("messages");
                                ZaloClient.conversationModel.setLabelFilter(alone ? 0 : modelData.id);
                            }
                            onAddRequested: {
                                PlatformManager.setActivePlatform("zalo");
                                ZaloClient.setCurrentNavigationTab("messages");
                                ZaloClient.conversationModel.toggleLabelFilter(modelData.id);
                            }
                        }
                    }
                }
            }

            Item { visible: !root.foldersShown; Layout.fillHeight: true }

            RailButton {
                visible: ZaloClient.showKikiButton
                icon: "rail_kiki"
                tip: I18n.t("Noza AI", "Noza AI")
                active: PlatformManager.isZaloActive && root.currentTab === "kiki"
                badge: McpServer.hasPendingApproval ? 1 : 0
                onClicked: {
                    PlatformManager.setActivePlatform("zalo");
                    ZaloClient.setCurrentNavigationTab("kiki");
                }
            }

            RailButton {
                icon: "rail_docs"
                tip: I18n.t("Tài liệu của tôi", "My Documents")
                active: PlatformManager.isZaloActive && (root.currentTab === "cloud" || (root.currentTab === "messages" && ZaloClient.currentConversationId !== "" && ZaloClient.currentConversationId === ZaloClient.myCloudId))
                onClicked: {
                    PlatformManager.setActivePlatform("zalo");
                    ZaloClient.openMyCloud();
                }
            }

            RailButton {
                id: snipButton
                icon: "rail_snip"
                outline: true
                tip: I18n.t("Chụp màn hình", "Capture screenshot") + (ZaloClient.screenshotShortcut.count > 0 ? " (" + ZaloClient.screenshotShortcut.primary + ")" : "")
                active: snipMenu.opened
                onHoveredChanged: {
                    if (root.clickOnlyMenus) return;
                    if (hovered) {
                        if (!snipMenu.opened) snipMenu.open();
                    } else {
                        snipMenu.scheduleClose();
                    }
                }
                onClicked: {
                    if (root.clickOnlyMenus) snipMenu.toggle();
                    else if (!snipMenu.opened) snipMenu.open();
                }
            }

            RailButton {
                id: bizButton
                visible: ZaloClient.showBusinessButton
                icon: "rail_biz"
                outline: true
                tip: I18n.t("Công cụ zBusiness", "zBusiness Tools")
                active: bizMenu.opened
                onHoveredChanged: {
                    if (root.clickOnlyMenus) return;
                    if (hovered) {
                        if (!bizMenu.opened) bizMenu.open();
                    } else {
                        bizMenu.scheduleClose();
                    }
                }
                onClicked: {
                    if (root.clickOnlyMenus) bizMenu.toggle();
                    else if (!bizMenu.opened) bizMenu.open();
                }
            }

            RailButton {
                id: quietButton
                objectName: "quietRailButton"
                visible: NotificationRules.quiet || NotificationRules.enabled
                icon: "moon"
                outline: true
                tip: NotificationRules.quiet ? I18n.t("Đang yên lặng", "Quiet now") : I18n.t("Giờ yên lặng", "Quiet hours")
                active: NotificationRules.quiet || quietMenu.opened
                onClicked: quietMenu.toggle()
            }

            RailButton {
                objectName: "settingsRailButton"
                icon: "settings"
                tip: I18n.t("Cài đặt", "Settings")
                active: ZaloClient.ui.showSettingsModal
                onClicked: ZaloClient.openSettings("general")
            }
        }
    }

    property int labelMenuLabelId: 0
    property string labelMenuLabelName: ""
    property color labelMenuDotColor: "transparent"

    function openLabelMenu(source: Item, row: LabelView): void {
        root.labelMenuLabelId = row.id;
        root.labelMenuLabelName = row.text;
        root.labelMenuDotColor = row.dotColor;
        const top = PopupPlacement.mapY(source, root, 0, 0);
        labelMenu.y = Math.max(Theme.dp(12), Math.min(root.height - labelMenu.height - Theme.dp(12), top - Theme.dp(6)));
        if (!labelMenu.opened) labelMenu.open();
    }

    ZPopupMenu {
        id: labelMenu
        objectName: "labelFolderMenu"
        x: root.width + Theme.dp(6)
        sideOffset: root.width + Theme.dp(6)
        y: Theme.dp(12)

        contentItem: ColumnLayout {
            spacing: Theme.dp(2)
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.dp(10)
                Layout.rightMargin: Theme.dp(10)
                Layout.topMargin: Theme.dp(4)
                Layout.bottomMargin: Theme.dp(4)
                spacing: Theme.dp(8)

                Rectangle {
                    Layout.preferredWidth: Theme.dp(12)
                    Layout.preferredHeight: Theme.dp(12)
                    radius: width / 2
                    color: root.labelMenuDotColor
                }

                ZText {
                    Layout.fillWidth: true
                    text: root.labelMenuLabelName
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
            }

            ZMenuDivider {}

            ZMenuRow {
                objectName: "labelMenuSend"
                visible: Policy.allows("MassSendAllowed")
                icon: "send"
                label: I18n.t("Gửi tin cho cả thẻ", "Message everyone here")
                onTriggered: {
                    labelMenu.close();
                    ZaloClient.broadcast.openForLabel(root.labelMenuLabelId);
                }
            }

            ZMenuRow {
                objectName: "labelMenuEdit"
                icon: "edit"
                label: I18n.t("Sửa", "Edit")
                onTriggered: {
                    labelMenu.close();
                    ZaloClient.ui.setLabelMembers(root.labelMenuLabelId);
                }
            }

            ZMenuRow {
                objectName: "labelMenuMarkRead"
                icon: "check"
                label: I18n.t("Đánh dấu đã đọc", "Mark as read")
                onTriggered: {
                    labelMenu.close();
                    ZaloClient.markLabelConversationsRead(root.labelMenuLabelId);
                }
            }

            ZMenuRow {
                objectName: "labelMenuRemove"
                icon: "trash"
                danger: true
                label: I18n.t("Xóa thẻ", "Remove label")
                onTriggered: {
                    labelMenu.close();
                    labelRemoveConfirm.open();
                }
            }
        }
    }

    ZConfirmDialog {
        id: labelRemoveConfirm
        objectName: "labelRemoveConfirm"
        maxWidth: 340
        danger: true
        title: I18n.t("Xóa thẻ phân loại?", "Remove label?")
        okText: I18n.t("Xóa", "Remove")
        ZText {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: I18n.t("Thẻ “%1” sẽ bị gỡ khỏi mọi hội thoại trên tất cả thiết bị.",
                         "“%1” is removed from every conversation on all devices.").arg(root.labelMenuLabelName)
        }
        onAccepted: ZaloClient.labels.remove(root.labelMenuLabelId)
    }

    ZPopupMenu {
        id: accountMenu
        objectName: "accountMenu"
        x: root.width + Theme.dp(6)
        sideOffset: root.width + Theme.dp(6)
        y: Theme.dp(12)

        ZHoverCloseTimer {
            id: accountLeaveTimer
            triggerHovered: avatarMouse.containsMouse
            menuHovered: accountMenuHover.hovered
            onCloseRequested: accountMenu.close()
        }
        function scheduleClose(): void {
            accountLeaveTimer.restart();
        }

        contentItem: ColumnLayout {
            spacing: Theme.dp(2)
            HoverHandler {
                id: accountMenuHover
                onHoveredChanged: if (!hovered && !root.clickOnlyMenus) accountLeaveTimer.restart()
            }

                Rectangle {
                    id: accountHeader
                    objectName: "accountMenuHeader"
                    Layout.fillWidth: true
                    Layout.preferredHeight: Theme.dp(60)
                    implicitWidth: Math.ceil(accountHeaderRow.implicitWidth) + Theme.dp(20)
                    radius: Theme.radiusSmall
                    color: accountHeaderMouse.containsMouse ? ThemeManager.hoverColor : ThemeManager.hoverClearColor
                    Accessible.role: Accessible.Button
                    Accessible.name: I18n.t("Hồ sơ của bạn", "Profile")
                    Accessible.onPressAction: { accountMenu.close(); ZaloClient.openUserProfile(); }

                    RowLayout {
                        id: accountHeaderRow
                        anchors.fill: parent
                        anchors.leftMargin: Theme.dp(10)
                        anchors.rightMargin: Theme.dp(10)
                        spacing: Theme.dp(10)

                        ZAvatar {
                            size: 40
                            avatarUrl: ZaloClient.currentUserAvatar
                            name: ZaloClient.currentUserName
                            isOnline: ZaloClient.isConnected
                            showStatusDot: true
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            ZText {
                                Layout.fillWidth: true
                                text: ZaloClient.currentUserName !== "" ? ZaloClient.currentUserName
                                                                            : I18n.t("Tài khoản Zalo", "Zalo account")
                                elide: Text.ElideRight
                                font.pixelSize: Theme.fontSubtitle
                                font.weight: Font.DemiBold
                            }
                            ZText {
                                Layout.fillWidth: true
                                text: ZaloClient.currentUserPhone !== "" ? ZaloClient.currentUserPhone
                                                                             : I18n.t("Xem hồ sơ", "View profile")
                                elide: Text.ElideRight
                                font.pixelSize: Theme.fontSmall
                                color: ThemeManager.secondaryTextColor
                            }
                        }
                    }

                    MouseArea {
                        id: accountHeaderMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: { accountMenu.close(); ZaloClient.openUserProfile(); }
                    }
                }

                AccountSwitcher {
                    Layout.fillWidth: true
                    onPicked: accountMenu.close()
                    onManageRequested: root.accountsRequested()
                }

                ZMenuDivider {}

                ZMenuRow {
                    icon: "user"
                    label: I18n.t("Hồ sơ của bạn", "Profile")
                    onTriggered: { accountMenu.close(); ZaloClient.openUserProfile(); }
                }
                ZMenuRow {
                    icon: "settings"
                    label: I18n.t("Cài đặt", "Settings")
                    onTriggered: { accountMenu.close(); ZaloClient.openSettings("general"); }
                }
                ZMenuRow {
                    icon: "help"
                    label: I18n.t("Hỗ trợ", "Help")
                    onTriggered: { accountMenu.close(); ZaloClient.openExternalUrl("https://help.zalo.me/"); }
                }
                ZMenuRow {
                    objectName: "accountMenuShortcuts"
                    icon: "keyboard"
                    label: I18n.t("Phím tắt", "Keyboard shortcuts")
                    onTriggered: { accountMenu.close(); root.shortcutsRequested(); }
                }


                ZMenuRow {
                    objectName: "accountMenuLogout"
                    icon: "logout"
                    label: I18n.t("Đăng xuất", "Log out")
                    danger: true
                    onTriggered: { accountMenu.close(); root.logoutRequested(); }
                }
        }
    }

    ZPopupMenu {
        id: snipMenu
        objectName: "snipMenu"
        x: root.width + Theme.dp(6)
        sideOffset: root.width + Theme.dp(6)
        y: Math.min(root.height - height - Theme.dp(12), Math.max(Theme.dp(12), snipButton.y - height / 2))

        ZHoverCloseTimer {
            id: snipLeaveTimer
            triggerHovered: snipButton.hovered
            menuHovered: snipMenuHover.hovered
            onCloseRequested: snipMenu.close()
        }
        function scheduleClose(): void {
            snipLeaveTimer.restart();
        }

        contentItem: ColumnLayout {
            spacing: Theme.dp(2)
            HoverHandler {
                id: snipMenuHover
                onHoveredChanged: if (!hovered && !root.clickOnlyMenus) snipLeaveTimer.restart()
            }

                ZMenuRow {
                    icon: "screenshot"
                    label: I18n.t("Chụp cửa sổ Noza", "Capture Noza window")
                    shortcut: ZaloClient.shortcuts.primaryText("app.screenshotWindow")
                    onTriggered: {
                        snipMenu.close();
                        ZaloClient.screenshot.captureZalosWindow();
                    }
                }

                ZMenuRow {
                    icon: "chat"
                    enabled: ZaloClient.currentNavigationTab === "messages" && ZaloClient.currentConversationId !== ""
                    label: I18n.t("Chụp khung trò chuyện", "Capture chat area")
                    onTriggered: {
                        snipMenu.close();
                        ZaloClient.screenshot.captureChatArea();
                    }
                }

                ZMenuRow {
                    icon: "crop"
                    label: I18n.t("Chụp màn hình kèm Noza", "Capture screen with Noza")
                    onTriggered: {
                        snipMenu.close();
                        ZaloClient.screenshot.captureRegion(false);
                    }
                }

                ZMenuRow {
                    icon: "crop"
                    label: I18n.t("Chụp màn hình ẩn Noza", "Capture screen hiding Noza")
                    onTriggered: {
                        snipMenu.close();
                        ZaloClient.screenshot.captureRegion(true);
                    }
                }

                ZMenuRow {
                    objectName: "snipRecordRow"
                    visible: ScreenRecorder.supported
                    icon: "record"
                    label: I18n.t("Quay màn hình", "Record the screen")
                    onTriggered: {
                        snipMenu.close();
                        ScreenRecorder.open();
                    }
                }

                ZMenuDivider {}

                ZMenuRow {
                    objectName: "snipDelayRow"
                    icon: "timer"
                    label: ZaloClient.screenshot.captureDelaySeconds === 3
                           ? I18n.t("Độ trễ: 3 giây", "Delay: 3 seconds")
                           : (ZaloClient.screenshot.captureDelaySeconds === 5
                              ? I18n.t("Độ trễ: 5 giây", "Delay: 5 seconds")
                              : I18n.t("Độ trễ: chụp ngay", "Delay: immediately"))
                    onTriggered: ZaloClient.screenshot.captureDelaySeconds = ZaloClient.screenshot.captureDelaySeconds === 0
                                 ? 3
                                 : (ZaloClient.screenshot.captureDelaySeconds === 3 ? 5 : 0)
                }
        }
    }

    ZPopupMenu {
        id: quietMenu
        objectName: "quietMenu"
        x: root.width + Theme.dp(6)
        sideOffset: root.width + Theme.dp(6)
        y: Math.min(root.height - height - Theme.dp(12), Math.max(Theme.dp(12), quietButton.y - height / 2))

        contentItem: ColumnLayout {
            spacing: Theme.dp(2)

            ZMenuRow {
                objectName: "quietForHourRow"
                visible: !NotificationRules.quiet
                icon: "moon"
                label: I18n.t("Bật yên lặng 1 giờ", "Quiet for 1 hour")
                onTriggered: {
                    quietMenu.close();
                    NotificationRules.quietForAnHour();
                }
            }

            ZMenuRow {
                objectName: "quietResumeRow"
                visible: NotificationRules.quiet
                icon: "bell"
                label: NotificationRules.scheduledNow
                       ? I18n.t("Tắt yên lặng đến sáng mai", "Quiet off until tomorrow")
                       : I18n.t("Tắt yên lặng", "Turn quiet off")
                onTriggered: {
                    quietMenu.close();
                    NotificationRules.resume();
                }
            }

            ZMenuRow {
                icon: "settings"
                label: I18n.t("Cài đặt giờ yên lặng", "Quiet hours settings")
                onTriggered: {
                    quietMenu.close();
                    ZaloClient.openSettings("notifications");
                }
            }
        }
    }

    ZPopupMenu {
        id: bizMenu
        objectName: "bizMenu"
        x: root.width + Theme.dp(6)
        sideOffset: root.width + Theme.dp(6)
        y: Math.min(root.height - height - Theme.dp(12), Math.max(Theme.dp(12), bizButton.y - height / 2))

        ZHoverCloseTimer {
            id: bizLeaveTimer
            triggerHovered: bizButton.hovered
            menuHovered: bizMenuHover.hovered
            onCloseRequested: bizMenu.close()
        }
        function scheduleClose(): void {
            bizLeaveTimer.restart();
        }

        contentItem: ColumnLayout {
            spacing: Theme.dp(2)
            HoverHandler {
                id: bizMenuHover
                onHoveredChanged: if (!hovered && !root.clickOnlyMenus) bizLeaveTimer.restart()
            }

                ZMenuHeader {
                    text: I18n.t("Công cụ zBusiness", "zBusiness Tools")
                }

                ZMenuDivider {}

                ZMenuRow {
                    icon: "biz_tools"
                    label: I18n.t("Hồ sơ & Công cụ kinh doanh", "Business Profile & Tools")
                    onTriggered: {
                        bizMenu.close();
                        ZaloClient.business.open();
                    }
                }

                ZMenuRow {
                    icon: "catalog"
                    label: I18n.t("Danh mục sản phẩm", "Product Catalog")
                    onTriggered: {
                        bizMenu.close();
                        ZaloClient.business.openCatalog();
                    }
                }

                ZMenuRow {
                    icon: "autoreply"
                    label: I18n.t("Trả lời tự động", "Auto reply")
                    onTriggered: {
                        bizMenu.close();
                        ZaloClient.business.openAutoReply();
                    }
                }

                ZMenuRow {
                    icon: "briefcase"
                    label: I18n.t("Quản lý gói zBusiness", "Manage zBusiness Package")
                    onTriggered: {
                        bizMenu.close();
                        ZaloClient.business.openPackage();
                    }
                }
        }
    }
}
