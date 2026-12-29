pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

Item {
    id: paletteRoot
    objectName: "commandPalette"
    anchors.fill: parent
    z: 1050
    visible: open || card.opacity > 0.01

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
                subtitle: ThemeManager.isDarkMode ? I18n.t("Hiện tại: Tối", "Currently: Dark")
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
                title: I18n.t("Cài đặt Trợ lý AI, Semantic Search & MCP", "Open AI Assistant, Search & MCP Settings"),
                subtitle: AiAssistant.model !== ""
                          ? (AiAssistant.provider + " · " + AiAssistant.model)
                          : I18n.t("Cấu hình ChatGPT, Claude, Gemini, Ollama, OpenCode", "Configure ChatGPT, Claude, Gemini, Ollama, OpenCode"),
                badge: "AI"
            },
            {
                kind: "action",
                actionId: "scan_ai_models",
                title: I18n.t("Quét model AI cục bộ & miễn phí (Ollama / OpenCode)", "Scan Local & Free AI Models (Ollama / OpenCode)"),
                subtitle: AiAssistant.scanSummary !== ""
                          ? AiAssistant.scanSummary
                          : I18n.t("Tự phát hiện Ollama, LM Studio, OpenCode CLI & Zen", "Auto-detect Ollama, LM Studio, OpenCode CLI & Zen"),
                badge: "AI"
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
                ThemeManager.toggleTheme();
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
            case "scan_ai_models":
                AiAssistant.scanAvailableModels();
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
        color: "#000000"
        opacity: paletteRoot.open ? (ThemeManager.isDarkMode ? 0.56 : 0.36) : 0.0
        Behavior on opacity { NumberAnimation { duration: Theme.animNormal; easing.type: Easing.OutCubic } }
        MouseArea {
            anchors.fill: parent
            enabled: paletteRoot.open
            onClicked: paletteRoot.dismiss()
        }
    }

    Rectangle {
        id: card
        width: Math.min(parent.width - Theme.dp(32), Theme.dp(600))
        height: Math.min(parent.height - Theme.dp(96), Theme.dp(468))
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: Math.min(Theme.dp(84), parent.height * 0.12)
        radius: Theme.radiusLarge
        color: ThemeManager.elevatedSurfaceColor
        border.width: 1
        border.color: ThemeManager.popupBorderColor
        clip: true
        opacity: paletteRoot.open ? 1.0 : 0.0
        scale: paletteRoot.open ? 1.0 : 0.96
        property real shiftY: paletteRoot.open ? 0 : -Theme.dp(10)
        transform: Translate { y: card.shiftY }
        Behavior on opacity { NumberAnimation { duration: Theme.animNormal; easing.type: Easing.OutCubic } }
        Behavior on scale { NumberAnimation { duration: Theme.animNormal; easing.type: Easing.OutCubic } }
        Behavior on shiftY { NumberAnimation { duration: Theme.animNormal; easing.type: Easing.OutCubic } }

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Input bar
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.dp(16)
                Layout.rightMargin: Theme.dp(16)
                Layout.topMargin: Theme.dp(14)
                Layout.bottomMargin: Theme.dp(14)
                spacing: Theme.dp(10)

                Rectangle {
                    radius: Theme.corner(6)
                    color: ThemeManager.accentTonalColor
                    implicitWidth: keycapTxt.implicitWidth + Theme.dp(12)
                    implicitHeight: Theme.dp(24)

                    ZText {
                        id: keycapTxt
                        anchors.centerIn: parent
                        mono: true
                        text: "⌘K"
                        font.pixelSize: Theme.fontTiny
                        font.weight: Font.DemiBold
                        color: ThemeManager.accentTonalTextColor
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
                        font.family: Theme.fontFamily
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
                color: ThemeManager.dividerColor
            }

            ListView {
                id: resultsList
                Layout.fillWidth: true
                Layout.fillHeight: true
                topMargin: Theme.dp(6)
                bottomMargin: Theme.dp(6)
                spacing: Theme.dp(2)
                clip: true
                model: paletteRoot.items
                currentIndex: paletteRoot.selectedIndex
                boundsBehavior: Flickable.StopAtBounds

                delegate: Item {
                    id: rowWrap
                    required property var modelData
                    required property int index
                    readonly property bool isCurrent: index === paletteRoot.selectedIndex
                    readonly property bool isHighlightBadge: (modelData.badge || "") === "AI+FTS"
                                                             || (modelData.badge || "") === "AI"
                                                             || (modelData.badge || "") === "MCP"
                    width: resultsList.width
                    height: Theme.dp(50)

                    Rectangle {
                        id: rowRect
                        anchors.fill: parent
                        anchors.leftMargin: Theme.dp(8)
                        anchors.rightMargin: Theme.dp(8)
                        radius: Theme.radiusSmall
                        color: rowWrap.isCurrent
                               ? ThemeManager.selectedColor
                               : (rowMouse.containsMouse ? ThemeManager.hoverColor : "transparent")
                        Behavior on color { ColorAnimation { duration: Theme.animFast } }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.dp(10)
                            anchors.rightMargin: Theme.dp(10)
                            spacing: Theme.dp(10)

                            Rectangle {
                                Layout.preferredWidth: Theme.dp(28)
                                Layout.preferredHeight: Theme.dp(28)
                                radius: Theme.radiusSmall
                                color: rowWrap.isCurrent ? ThemeManager.accentTonalColor : ThemeManager.controlFillColor

                                ZIcon {
                                    anchors.centerIn: parent
                                    name: rowWrap.modelData.kind === "conversation" ? "chat"
                                          : (rowWrap.modelData.kind === "message" ? "search" : "sparkles")
                                    size: 14
                                    color: rowWrap.isCurrent ? ThemeManager.accentTonalTextColor : ThemeManager.iconColor
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                ZText {
                                    Layout.fillWidth: true
                                    text: rowWrap.modelData.title || ""
                                    font.pixelSize: Theme.fontBody
                                    font.weight: rowWrap.isCurrent ? Font.DemiBold : Font.Medium
                                    elide: Text.ElideRight
                                    color: ThemeManager.textColor
                                }

                                ZText {
                                    Layout.fillWidth: true
                                    visible: (rowWrap.modelData.subtitle || "") !== ""
                                    text: rowWrap.modelData.subtitle || ""
                                    font.pixelSize: Theme.fontCaption
                                    elide: Text.ElideRight
                                    color: ThemeManager.secondaryTextColor
                                }
                            }

                            Rectangle {
                                visible: (rowWrap.modelData.badge || "") !== ""
                                radius: Theme.corner(6)
                                color: rowWrap.isHighlightBadge ? ThemeManager.accentTonalColor : ThemeManager.controlFillColor
                                border.width: rowWrap.isHighlightBadge ? 0 : 1
                                border.color: ThemeManager.borderColor
                                implicitWidth: badgeTxt.implicitWidth + Theme.dp(12)
                                implicitHeight: Theme.dp(20)

                                ZText {
                                    id: badgeTxt
                                    anchors.centerIn: parent
                                    mono: true
                                    text: rowWrap.modelData.badge || ""
                                    font.pixelSize: Theme.fontMicro
                                    font.weight: Font.DemiBold
                                    font.letterSpacing: Theme.trackingMicro
                                    color: rowWrap.isHighlightBadge ? ThemeManager.accentTonalTextColor : ThemeManager.secondaryTextColor
                                }
                            }
                        }

                        MouseArea {
                            id: rowMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onEntered: paletteRoot.selectedIndex = rowWrap.index
                            onClicked: paletteRoot.executeItem(rowWrap.modelData)
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: ThemeManager.dividerColor
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: Theme.dp(34)
                color: ThemeManager.surfaceColor

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.dp(16)
                    anchors.rightMargin: Theme.dp(16)

                    ZText {
                        mono: true
                        text: I18n.t("↑↓ chọn · Enter mở · '>' lệnh nhanh · '?' tìm tin nhắn · Esc đóng",
                                     "↑↓ navigate · Enter run · '>' commands · '?' message search · Esc close")
                        font.pixelSize: Theme.fontTiny
                        color: ThemeManager.secondaryTextColor
                    }
                }
            }
        }
    }
}
