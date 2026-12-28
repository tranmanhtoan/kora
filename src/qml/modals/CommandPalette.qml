pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

Item {
    id: paletteRoot
    objectName: "commandPalette"
    anchors.fill: parent
    z: 1050
    visible: open

    property bool open: false
    property string query: ""
    property int selectedIndex: 0
    property var items: []

    function show(): void {
        query = "";
        selectedIndex = 0;
        open = true;
        rebuildItems();
        searchInput.forceActiveFocus();
        searchInput.selectAll();
    }

    function dismiss(): void {
        open = false;
        query = "";
    }

    function rebuildItems(): void {
        const q = query.trim();
        const qLower = q.toLowerCase();
        const isActionOnly = q.startsWith(">");
        const isMsgSearch = q.startsWith("?");
        const filterText = (isActionOnly || isMsgSearch) ? q.slice(1).trim().toLowerCase() : qLower;
        const out = [];

        const actions = [
            {
                kind: "action",
                actionId: "toggle_theme",
                title: I18n.t("Chuyển giao diện Sáng / Tối", "Toggle Light / Dark Theme"),
                subtitle: ThemeManager.darkMode ? I18n.t("Hiện tại: Tối", "Currently: Dark")
                                                : I18n.t("Hiện tại: Sáng", "Currently: Light"),
                badge: "UI"
            },
            {
                kind: "action",
                actionId: "toggle_popups",
                title: I18n.t("Bật / Tắt Pop-up nổi Kora", "Toggle Kora Floating Pop-ups"),
                subtitle: PopupNotifications.enabled ? I18n.t("Đang bật", "Enabled")
                                                     : I18n.t("Đang tắt", "Disabled"),
                badge: "POPUP"
            },
            {
                kind: "action",
                actionId: "test_popup",
                title: I18n.t("Thử Pop-up nổi ngay", "Send Test Floating Pop-up"),
                subtitle: I18n.t("Kiểm tra vị trí, gom tin và trả lời nhanh", "Preview corner placement & quick reply"),
                badge: "TEST"
            },
            {
                kind: "action",
                actionId: "toggle_antipeek",
                title: I18n.t("Bật / Tắt chế độ chống nhìn trộm", "Toggle Anti-Peeking Privacy Mode"),
                subtitle: ZaloClient.antiPeeking ? I18n.t("Đang bật", "Enabled")
                                                 : I18n.t("Đang tắt", "Disabled"),
                badge: "PRIVACY"
            },
            {
                kind: "action",
                actionId: "open_ai_mcp",
                title: I18n.t("Cài đặt AI Search & Local MCP Server", "Open AI Search & Local MCP Settings"),
                subtitle: McpServer.running
                          ? I18n.t("MCP đang chạy trên 127.0.0.1:", "MCP running on 127.0.0.1:") + McpServer.port
                          : I18n.t("MCP đang tắt", "MCP stopped"),
                badge: "MCP"
            },
            {
                kind: "action",
                actionId: "open_notifications",
                title: I18n.t("Cài đặt Thông báo & Pop-up nổi", "Open Notifications & Pop-up Settings"),
                subtitle: I18n.t("Góc hiển thị, thời gian ẩn, giờ yên tĩnh", "Placement, timeout, quiet hours"),
                badge: "SETTINGS"
            },
            {
                kind: "action",
                actionId: "open_settings",
                title: I18n.t("Mở Cài đặt Kora", "Open Kora Settings"),
                subtitle: I18n.t("Phím tắt Cmd/Ctrl+,", "Shortcut Cmd/Ctrl+,"),
                badge: "SETTINGS"
            }
        ];

        // 1. Message Hybrid Search when query starts with "?" or has >= 2 chars
        if (isMsgSearch && filterText.length >= 1) {
            const hits = SemanticSearch.search(filterText, "hybrid", 10);
            for (let i = 0; i < hits.length; ++i) {
                const h = hits[i];
                out.push({
                    kind: "message",
                    convId: h.convId,
                    convName: h.convName || h.convId,
                    title: (h.convName || h.convId) + (h.senderName ? " · " + h.senderName : ""),
                    subtitle: h.text || "",
                    badge: h.matchType === "hybrid" ? "AI+FTS" : (h.matchType === "semantic" ? "AI" : "FTS")
                });
            }
        }

        // 2. Conversations from local store (fast, decoupled)
        if (!isActionOnly && !isMsgSearch) {
            const convs = SemanticSearch.listConversations(40, false);
            for (let i = 0; i < convs.length; ++i) {
                const c = convs[i];
                const name = c.name || c.id || "";
                if (filterText.length === 0 || name.toLowerCase().indexOf(filterText) >= 0) {
                    out.push({
                        kind: "conversation",
                        convId: c.id,
                        convName: name,
                        avatar: c.avatar || "",
                        title: name,
                        subtitle: c.lastMessage || "",
                        badge: c.unreadCount > 0 ? ("+" + c.unreadCount) : ""
                    });
                }
                if (out.length >= 8 && filterText.length === 0) break;
            }
        }

        // 3. Matching quick actions
        if (!isMsgSearch) {
            for (let i = 0; i < actions.length; ++i) {
                const a = actions[i];
                if (filterText.length === 0
                    || a.title.toLowerCase().indexOf(filterText) >= 0
                    || a.subtitle.toLowerCase().indexOf(filterText) >= 0
                    || a.badge.toLowerCase().indexOf(filterText) >= 0) {
                    out.push(a);
                }
            }
        }

        // 4. Inline Hybrid Search fallback when typing a query
        if (!isActionOnly && !isMsgSearch && filterText.length >= 2) {
            const hits = SemanticSearch.search(filterText, "hybrid", 5);
            for (let i = 0; i < hits.length; ++i) {
                const h = hits[i];
                out.push({
                    kind: "message",
                    convId: h.convId,
                    convName: h.convName || h.convId,
                    title: (h.convName || h.convId) + (h.senderName ? " · " + h.senderName : ""),
                    subtitle: h.text || "",
                    badge: h.matchType === "hybrid" ? "AI+FTS" : (h.matchType === "semantic" ? "AI" : "FTS")
                });
            }
        }

        items = out;
        if (selectedIndex >= out.length) selectedIndex = Math.max(0, out.length - 1);
    }

    function executeItem(item): void {
        if (!item) return;
        dismiss();
        if (item.kind === "conversation" || item.kind === "message") {
            ZaloClient.selectConversation(item.convId, item.convName || "", item.avatar || "");
            return;
        }
        if (item.kind === "action") {
            switch (item.actionId) {
            case "toggle_theme":
                ThemeManager.setThemeMode(ThemeManager.darkMode ? 0 : 1);
                break;
            case "toggle_popups":
                PopupNotifications.setEnabled(!PopupNotifications.enabled);
                break;
            case "test_popup":
                PopupNotifications.sendTestPopup();
                break;
            case "toggle_antipeek":
                ZaloClient.setAntiPeeking(!ZaloClient.antiPeeking);
                break;
            case "open_ai_mcp":
                ZaloClient.openSettings("ai_mcp");
                break;
            case "open_notifications":
                ZaloClient.openSettings("notifications");
                break;
            case "open_settings":
                ZaloClient.openSettings("general");
                break;
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(0, 0, 0, 0.45)
        MouseArea {
            anchors.fill: parent
            onClicked: paletteRoot.dismiss()
        }
    }

    Rectangle {
        id: card
        width: Math.min(parent.width - Theme.dp(32), Theme.dp(580))
        height: Math.min(parent.height - Theme.dp(96), Theme.dp(460))
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: Math.min(Theme.dp(88), parent.height * 0.12)
        radius: Theme.radiusLarge
        color: ThemeManager.cardBackgroundColor
        border.width: 1
        border.color: ThemeManager.borderColor

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Input bar
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: Theme.dp(14)
                spacing: Theme.dp(10)

                Rectangle {
                    radius: Theme.dp(6)
                    color: ThemeManager.hoverColor
                    border.width: 1
                    border.color: ThemeManager.borderColor
                    implicitWidth: keycapTxt.implicitWidth + Theme.dp(12)
                    implicitHeight: Theme.dp(24)

                    ZText {
                        id: keycapTxt
                        anchors.centerIn: parent
                        text: "⌘K"
                        font.pixelSize: Theme.dp(11)
                        font.weight: Font.DemiBold
                        color: ThemeManager.secondaryTextColor
                    }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Theme.dp(28)

                    ZText {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.right: parent.right
                        visible: searchInput.text.length === 0
                        text: I18n.t("Chuyển hội thoại, gõ '>' cho lệnh nhanh, '?' tìm tin nhắn...",
                                     "Jump to chat, '>' for commands, '?' for hybrid message search...")
                        color: ThemeManager.secondaryTextColor
                        font.pixelSize: Theme.fontBody
                        elide: Text.ElideRight
                    }

                    TextInput {
                        id: searchInput
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.right: parent.right
                        text: paletteRoot.query
                        color: ThemeManager.textColor
                        selectionColor: ThemeManager.accentColor
                        selectedTextColor: "#FFFFFF"
                        font.pixelSize: Theme.fontBody
                        clip: true
                        onTextChanged: {
                            paletteRoot.query = text;
                            paletteRoot.selectedIndex = 0;
                            paletteRoot.rebuildItems();
                        }
                        Keys.onEscapePressed: paletteRoot.dismiss()
                        Keys.onUpPressed: {
                            if (paletteRoot.items.length > 0)
                                paletteRoot.selectedIndex = (paletteRoot.selectedIndex - 1 + paletteRoot.items.length) % paletteRoot.items.length;
                        }
                        Keys.onDownPressed: {
                            if (paletteRoot.items.length > 0)
                                paletteRoot.selectedIndex = (paletteRoot.selectedIndex + 1) % paletteRoot.items.length;
                        }
                        Keys.onReturnPressed: paletteRoot.executeItem(paletteRoot.items[paletteRoot.selectedIndex])
                        Keys.onEnterPressed: paletteRoot.executeItem(paletteRoot.items[paletteRoot.selectedIndex])
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: ThemeManager.borderColor
            }

            ListView {
                id: resultsList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: paletteRoot.items
                currentIndex: paletteRoot.selectedIndex
                boundsBehavior: Flickable.StopAtBounds

                delegate: Rectangle {
                    id: rowRect
                    required property var modelData
                    required property int index
                    width: resultsList.width
                    height: Theme.dp(52)
                    color: index === paletteRoot.selectedIndex
                           ? Qt.rgba(ThemeManager.accentColor.r, ThemeManager.accentColor.g, ThemeManager.accentColor.b, 0.14)
                           : (rowMouse.containsMouse ? ThemeManager.hoverColor : "transparent")

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.dp(14)
                        anchors.rightMargin: Theme.dp(14)
                        spacing: Theme.dp(10)

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            ZText {
                                Layout.fillWidth: true
                                text: rowRect.modelData.title || ""
                                font.pixelSize: Theme.fontBody
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                                color: ThemeManager.textColor
                            }

                            ZText {
                                Layout.fillWidth: true
                                visible: (rowRect.modelData.subtitle || "") !== ""
                                text: rowRect.modelData.subtitle || ""
                                font.pixelSize: Theme.fontSmall
                                elide: Text.ElideRight
                                color: ThemeManager.secondaryTextColor
                            }
                        }

                        Rectangle {
                            visible: (rowRect.modelData.badge || "") !== ""
                            radius: Theme.dp(6)
                            color: ThemeManager.hoverColor
                            border.width: 1
                            border.color: ThemeManager.borderColor
                            implicitWidth: badgeTxt.implicitWidth + Theme.dp(12)
                            implicitHeight: Theme.dp(22)

                            ZText {
                                id: badgeTxt
                                anchors.centerIn: parent
                                text: rowRect.modelData.badge || ""
                                font.pixelSize: Theme.dp(11)
                                font.weight: Font.Medium
                                color: ThemeManager.secondaryTextColor
                            }
                        }
                    }

                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onEntered: paletteRoot.selectedIndex = rowRect.index
                        onClicked: paletteRoot.executeItem(rowRect.modelData)
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: ThemeManager.borderColor
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.dp(14)
                Layout.rightMargin: Theme.dp(14)
                Layout.topMargin: Theme.dp(8)
                Layout.bottomMargin: Theme.dp(8)

                ZText {
                    text: I18n.t("↑↓ chọn · Enter mở · '>' lệnh nhanh · '?' tìm tin nhắn · Esc đóng",
                                 "↑↓ navigate · Enter run · '>' commands · '?' message search · Esc close")
                    font.pixelSize: Theme.dp(11)
                    color: ThemeManager.secondaryTextColor
                }
            }
        }
    }
}
