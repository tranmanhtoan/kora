pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import QtQuick.Layouts
import Zalos

Rectangle {
    id: root
    objectName: "kikiView"
    color: ThemeManager.chatBackgroundColor

    property string searchMode: "hybrid"
    property var searchResults: []
    property string lastQuery: ""
    property bool copiedConfig: false

    function runSearch(query: string): void {
        const trimmed = query.trim();
        root.lastQuery = trimmed;
        if (trimmed.length === 0) {
            root.searchResults = [];
            return;
        }
        root.searchResults = SemanticSearch.search(trimmed, root.searchMode, 30);
    }

    function openConversation(convId: string, convName: string): void {
        if (convId === "") return;
        ZaloClient.setCurrentNavigationTab("messages");
        ZaloClient.selectConversation(convId, convName, "");
    }

    function formatTime(ts: real): string {
        if (!ts || ts <= 0) return "";
        const d = new Date(ts);
        return Qt.formatDateTime(d, "dd/MM HH:mm");
    }

    Component.onCompleted: {
        SemanticSearch.refreshCounts();
    }

    Timer {
        id: copyNoticeTimer
        interval: 2500
        onTriggered: root.copiedConfig = false
    }

    ColumnLayout {
        anchors.fill: root
        spacing: 0

        // Header
        Rectangle {
            id: header
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.dp(60)
            color: ThemeManager.chatChromeColor

            RowLayout {
                anchors.fill: header
                anchors.leftMargin: Theme.dp(20)
                anchors.rightMargin: Theme.dp(20)
                spacing: Theme.dp(12)

                Rectangle {
                    id: headerBadge
                    Layout.preferredWidth: Theme.dp(36)
                    Layout.preferredHeight: Theme.dp(36)
                    radius: headerBadge.width / 2
                    color: ThemeManager.accentTonalColor

                    ZIcon {
                        anchors.centerIn: headerBadge
                        name: "kiki"
                        size: 20
                        color: ThemeManager.accentTonalTextColor
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    spacing: Theme.dp(2)

                    ZText {
                        Layout.fillWidth: true
                        text: I18n.t("Kora AI", "Kora AI")
                        elide: Text.ElideRight
                        font.pixelSize: Theme.fontSubtitle
                        font.weight: Font.DemiBold
                    }

                    ZText {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        font.pixelSize: Theme.fontCaption
                        color: ThemeManager.secondaryTextColor
                        text: (McpServer.running
                               ? I18n.t("MCP: Đang chạy (:%1)", "MCP: Running (:%1)").arg(McpServer.port)
                               : I18n.t("MCP: Tắt", "MCP: Off"))
                              + " · "
                              + I18n.t("Vector: %1/%2 tin nhắn", "Vector: %1/%2 messages")
                                    .arg(SemanticSearch.indexedCount)
                                    .arg(SemanticSearch.totalCount)
                    }
                }

                ZButton {
                    visible: ZaloClient.kikiAvailable
                    variant: "secondary"
                    iconName: "open_external"
                    text: I18n.t("Kiki (Zalo)", "Kiki (Zalo)")
                    onClicked: ZaloClient.openKiki()
                }

                ZButton {
                    variant: "secondary"
                    iconName: "settings"
                    text: I18n.t("Cài đặt AI & MCP", "AI & MCP Settings")
                    onClicked: ZaloClient.openSettings("ai_mcp")
                }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: ThemeManager.borderColor
            }
        }

        // Scrollable Hub Body
        Flickable {
            id: scroller
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: width
            contentHeight: hubColumn.implicitHeight + Theme.dp(40)
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            T.ScrollBar.vertical: ZScrollBar {}

            ColumnLayout {
                id: hubColumn
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.top
                anchors.topMargin: Theme.dp(20)
                width: Math.min(scroller.width - Theme.dp(40), Theme.dp(820))
                spacing: Theme.dp(16)

                // 1. Pending MCP Human-in-the-Loop Approval Banner
                Rectangle {
                    visible: McpServer.hasPendingApproval
                    Layout.fillWidth: true
                    implicitHeight: approvalCol.implicitHeight + Theme.dp(28)
                    radius: Theme.radiusMedium
                    color: ThemeManager.cardBackgroundColor
                    border.width: 2
                    border.color: ThemeManager.accentColor

                    ColumnLayout {
                        id: approvalCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.margins: Theme.dp(14)
                        spacing: Theme.dp(10)

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.dp(8)

                            ZText {
                                Layout.fillWidth: true
                                text: I18n.t("AI Agent đang chờ duyệt gửi tin nhắn", "AI Agent waiting for send approval")
                                font.pixelSize: Theme.fontBody
                                font.weight: Font.DemiBold
                                color: ThemeManager.accentColor
                            }
                        }

                        ZText {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: Theme.fontSmall
                            color: ThemeManager.secondaryTextColor
                            text: I18n.t("Người nhận: %1", "Recipient: %1")
                                      .arg(McpServer.pendingRecipientName !== "" ? McpServer.pendingRecipientName : McpServer.pendingConversationId)
                                  + (McpServer.pendingReason !== "" ? (" · " + McpServer.pendingReason) : "")
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: pendingMsgText.implicitHeight + Theme.dp(16)
                            radius: Theme.radiusSmall
                            color: ThemeManager.inputFillColor

                            ZText {
                                id: pendingMsgText
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.margins: Theme.dp(8)
                                wrapMode: Text.WordWrap
                                text: McpServer.pendingMessageText
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.dp(8)
                            Item { Layout.fillWidth: true }

                            ZButton {
                                variant: "secondary"
                                text: I18n.t("Từ chối", "Reject")
                                onClicked: McpServer.rejectPending(McpServer.pendingRequestId)
                            }
                            ZButton {
                                variant: "primary"
                                text: I18n.t("Duyệt & Gửi", "Approve & Send")
                                onClicked: McpServer.approvePending(McpServer.pendingRequestId)
                            }
                        }
                    }
                }

                // 2. Local Hybrid Semantic Search Card
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: searchCol.implicitHeight + Theme.dp(32)
                    radius: Theme.radiusMedium
                    color: ThemeManager.cardBackgroundColor
                    border.width: 1
                    border.color: ThemeManager.borderColor

                    ColumnLayout {
                        id: searchCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.margins: Theme.dp(16)
                        spacing: Theme.dp(12)

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.dp(8)

                            ZText {
                                Layout.fillWidth: true
                                text: I18n.t("Tìm kiếm ngữ nghĩa cục bộ (FTS5 + Vector)", "Local Hybrid Semantic Search (FTS5 + Vector)")
                                font.pixelSize: Theme.fontBody
                                font.weight: Font.DemiBold
                            }

                            ZButton {
                                text: SemanticSearch.indexing ? I18n.t("Dừng lập chỉ mục", "Stop Indexing")
                                                              : I18n.t("Lập chỉ mục vector", "Index Vectors")
                                variant: "secondary"
                                onClicked: {
                                    if (SemanticSearch.indexing) SemanticSearch.stopIndexing();
                                    else SemanticSearch.reindexNow();
                                }
                            }
                        }

                        ZSearchField {
                            id: aiSearchField
                            Layout.fillWidth: true
                            Layout.preferredHeight: Theme.dp(40)
                            clearable: true
                            debounceInterval: 200
                            placeholderText: I18n.t("Nhập ý tưởng, nội dung cần tìm trong lịch sử tin nhắn… (hoặc nhấn Cmd/Ctrl+K ở mọi nơi)",
                                                    "Search messages by meaning or keywords… (or press Cmd/Ctrl+K anywhere)")
                            onSearchRequested: function(query: string): void { root.runSearch(query); }
                            onAccepted: root.runSearch(aiSearchField.text)
                            onCleared: root.runSearch("")
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.dp(8)

                            ZButton {
                                text: I18n.t("Lai (AI + FTS5)", "Hybrid (AI + FTS5)")
                                variant: root.searchMode === "hybrid" ? "primary" : "secondary"
                                onClicked: {
                                    root.searchMode = "hybrid";
                                    if (aiSearchField.text.trim().length > 0) root.runSearch(aiSearchField.text);
                                }
                            }
                            ZButton {
                                text: I18n.t("Ngữ nghĩa (Vector)", "Semantic (Vector)")
                                variant: root.searchMode === "semantic" ? "primary" : "secondary"
                                onClicked: {
                                    root.searchMode = "semantic";
                                    if (aiSearchField.text.trim().length > 0) root.runSearch(aiSearchField.text);
                                }
                            }
                            ZButton {
                                text: "FTS5 Offline"
                                variant: root.searchMode === "fts" ? "primary" : "secondary"
                                onClicked: {
                                    root.searchMode = "fts";
                                    if (aiSearchField.text.trim().length > 0) root.runSearch(aiSearchField.text);
                                }
                            }

                            Item { Layout.fillWidth: true }

                            ZText {
                                font.pixelSize: Theme.fontCaption
                                color: ThemeManager.secondaryTextColor
                                text: SemanticSearch.providerMode === "fts_only"
                                      ? I18n.t("Chế độ: FTS5 (chưa bật Embedding)", "Mode: FTS5 (Embeddings off)")
                                      : (SemanticSearch.providerMode + " · " + SemanticSearch.modelName)
                            }
                        }

                        ZText {
                            visible: SemanticSearch.lastStatus !== ""
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: Theme.fontCaption
                            color: ThemeManager.secondaryTextColor
                            text: SemanticSearch.lastStatus
                        }

                        // Search Results List
                        ColumnLayout {
                            visible: root.lastQuery !== ""
                            Layout.fillWidth: true
                            spacing: Theme.dp(6)

                            ZText {
                                Layout.fillWidth: true
                                font.pixelSize: Theme.fontSmall
                                color: ThemeManager.secondaryTextColor
                                text: root.searchResults.length > 0
                                      ? I18n.t("Tìm thấy %1 kết quả — bấm để mở hội thoại", "Found %1 results — click to jump to chat")
                                            .arg(root.searchResults.length)
                                      : I18n.t("Không tìm thấy tin nhắn nào khớp với “%1”.", "No messages matched “%1”.")
                                            .arg(root.lastQuery)
                            }

                            Repeater {
                                model: root.searchResults

                                Rectangle {
                                    id: hitCard
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: hitCol.implicitHeight + Theme.dp(18)
                                    radius: Theme.radiusSmall
                                    color: hitMouse.containsMouse ? ThemeManager.hoverColor : ThemeManager.inputFillColor

                                    ColumnLayout {
                                        id: hitCol
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.margins: Theme.dp(10)
                                        spacing: Theme.dp(4)

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: Theme.dp(8)

                                            ZText {
                                                Layout.fillWidth: true
                                                elide: Text.ElideRight
                                                font.pixelSize: Theme.fontSmall
                                                font.weight: Font.DemiBold
                                                text: (hitCard.modelData.convName || hitCard.modelData.convId || "")
                                                      + (hitCard.modelData.senderName ? (" · " + hitCard.modelData.senderName) : "")
                                            }

                                            Rectangle {
                                                implicitWidth: badgeTxt.implicitWidth + Theme.dp(10)
                                                implicitHeight: Theme.dp(18)
                                                radius: Theme.dp(9)
                                                color: ThemeManager.accentTonalColor

                                                ZText {
                                                    id: badgeTxt
                                                    anchors.centerIn: parent
                                                    font.pixelSize: Theme.fontCaption
                                                    font.weight: Font.DemiBold
                                                    color: ThemeManager.accentTonalTextColor
                                                    text: hitCard.modelData.matchType === "hybrid" ? "AI+FTS"
                                                          : (hitCard.modelData.matchType === "semantic" ? "AI" : "FTS")
                                                }
                                            }

                                            ZText {
                                                font.pixelSize: Theme.fontCaption
                                                color: ThemeManager.secondaryTextColor
                                                text: root.formatTime(hitCard.modelData.ts || 0)
                                            }
                                        }

                                        ZText {
                                            Layout.fillWidth: true
                                            maximumLineCount: 2
                                            wrapMode: Text.WordWrap
                                            elide: Text.ElideRight
                                            font.pixelSize: Theme.fontSmall
                                            color: ThemeManager.textColor
                                            text: hitCard.modelData.text || ""
                                        }
                                    }

                                    MouseArea {
                                        id: hitMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: root.openConversation(hitCard.modelData.convId || "",
                                                                         hitCard.modelData.convName || "")
                                    }
                                }
                            }
                        }
                    }
                }

                // 3. Built-in Local MCP Server Quick Control Card
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: mcpCol.implicitHeight + Theme.dp(32)
                    radius: Theme.radiusMedium
                    color: ThemeManager.cardBackgroundColor
                    border.width: 1
                    border.color: ThemeManager.borderColor

                    ColumnLayout {
                        id: mcpCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.margins: Theme.dp(16)
                        spacing: Theme.dp(12)

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.dp(10)

                            Rectangle {
                                Layout.preferredWidth: Theme.dp(10)
                                Layout.preferredHeight: Theme.dp(10)
                                radius: width / 2
                                color: McpServer.running ? "#22C55E" : ThemeManager.secondaryTextColor
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: Theme.dp(2)

                                ZText {
                                    Layout.fillWidth: true
                                    text: I18n.t("Local MCP Server (Kết nối AI Agent)", "Local MCP Server (Connect AI Agents)")
                                    font.pixelSize: Theme.fontBody
                                    font.weight: Font.DemiBold
                                }

                                ZText {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    font.pixelSize: Theme.fontSmall
                                    color: ThemeManager.secondaryTextColor
                                    text: McpServer.running
                                          ? I18n.t("Đang lắng nghe tại http://127.0.0.1:%1/mcp · Bảo mật bằng Keychain Bearer Token",
                                                   "Listening on http://127.0.0.1:%1/mcp · Secured by Keychain Bearer Token").arg(McpServer.port)
                                          : (McpServer.lastError !== "" ? McpServer.lastError
                                             : I18n.t("Cho phép Claude Desktop, Cursor, Antigravity đọc, tìm kiếm và soạn nháp tin nhắn cục bộ.",
                                                      "Let Claude Desktop, Cursor, or Antigravity read, search, and draft messages locally."))
                                }
                            }

                            ZSwitch {
                                checked: McpServer.enabled
                                onToggled: function(val: bool): void { McpServer.setEnabled(val); }
                            }
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: Theme.dp(8)

                            Repeater {
                                model: [
                                    "list_conversations",
                                    "get_messages",
                                    "search_messages",
                                    "create_draft",
                                    I18n.t("send_message (Hỏi duyệt)", "send_message (Approval required)")
                                ]

                                Rectangle {
                                    id: toolChip
                                    required property string modelData
                                    implicitWidth: chipText.implicitWidth + Theme.dp(16)
                                    implicitHeight: Theme.dp(26)
                                    radius: Theme.dp(13)
                                    color: ThemeManager.inputFillColor
                                    border.width: 1
                                    border.color: ThemeManager.borderColor

                                    ZText {
                                        id: chipText
                                        anchors.centerIn: parent
                                        font.pixelSize: Theme.fontCaption
                                        color: ThemeManager.secondaryTextColor
                                        text: toolChip.modelData
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.dp(8)

                            ZButton {
                                variant: "primary"
                                text: I18n.t("Chép cấu hình MCP JSON", "Copy MCP Config JSON")
                                onClicked: {
                                    ZaloClient.copyTextToClipboard(McpServer.clientConfigJson());
                                    root.copiedConfig = true;
                                    copyNoticeTimer.restart();
                                }
                            }

                            ZButton {
                                variant: "secondary"
                                text: I18n.t("Đổi Token", "Rotate Token")
                                onClicked: McpServer.regenerateToken()
                            }

                            ZButton {
                                variant: "secondary"
                                text: I18n.t("Cấu hình nâng cao", "Advanced Config")
                                onClicked: ZaloClient.openSettings("ai_mcp")
                            }

                            Item { Layout.fillWidth: true }
                        }

                        ZText {
                            visible: root.copiedConfig
                            Layout.fillWidth: true
                            font.pixelSize: Theme.fontSmall
                            color: ThemeManager.accentColor
                            text: I18n.t("Đã chép cấu hình MCP (kora --mcp) vào bộ nhớ tạm!", "Copied MCP config (kora --mcp) to clipboard!")
                        }
                    }
                }
            }
        }
    }
}
