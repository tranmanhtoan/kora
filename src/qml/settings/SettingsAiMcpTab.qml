pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ColumnLayout {
    id: aiMcpTab
    spacing: 16

    SettingsSectionTitle { text: I18n.t("Local MCP Server (AI Agent)", "Local MCP Server (AI Agent)") }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: mcpCol.implicitHeight + 28
        radius: Theme.radiusMedium
        color: ThemeManager.cardBackgroundColor

        ColumnLayout {
            id: mcpCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: 14
            spacing: 12

            SettingsToggleRow {
                title: I18n.t("Bật Local MCP Server (127.0.0.1)", "Enable Local MCP Server (127.0.0.1)")
                subtitle: McpServer.running
                          ? I18n.t("Đang lắng nghe trên http://127.0.0.1:", "Listening on http://127.0.0.1:") + McpServer.port + "/mcp"
                          : (McpServer.lastError !== "" ? McpServer.lastError
                             : I18n.t("Cho phép Claude Desktop, Cursor, Antigravity đọc/tìm/soạn nháp. Gửi tin luôn hỏi duyệt.",
                                      "Connect Claude Desktop, Cursor, Antigravity for read/search/draft. Sending always asks approval."))
                checked: McpServer.enabled
                onToggled: (val) => McpServer.setEnabled(val)
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                ZText {
                    text: I18n.t("Cổng (Port):", "Port:")
                    color: ThemeManager.secondaryTextColor
                }

                Rectangle {
                    Layout.preferredWidth: 100
                    Layout.preferredHeight: 32
                    radius: Theme.radiusSmall
                    color: ThemeManager.hoverColor
                    border.width: 1
                    border.color: ThemeManager.borderColor

                    TextInput {
                        id: portField
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: TextInput.AlignVCenter
                        text: String(McpServer.port)
                        color: ThemeManager.textColor
                        clip: true
                        onEditingFinished: {
                            const p = parseInt(text);
                            if (!isNaN(p) && p >= 1024 && p <= 65535) McpServer.setPort(p);
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                ZButton {
                    text: I18n.t("Đổi Token", "Rotate Token")
                    variant: "secondary"
                    onClicked: McpServer.regenerateToken()
                }

                ZButton {
                    text: I18n.t("Chép cấu hình MCP JSON", "Copy MCP Config JSON")
                    variant: "primary"
                    onClicked: {
                        ZaloClient.copyTextToClipboard(McpServer.clientConfigJson());
                        copyConfirm.visible = true;
                        copyTimer.restart();
                    }
                }
            }

            ZText {
                id: copyConfirm
                visible: false
                text: I18n.t("Đã chép cấu hình MCP (kora --mcp) vào bộ nhớ tạm!", "Copied MCP config (kora --mcp) to clipboard!")
                font.pixelSize: Theme.fontSmall
                color: ThemeManager.accentColor
            }

            Timer {
                id: copyTimer
                interval: 2500
                onTriggered: copyConfirm.visible = false
            }
        }
    }

    SettingsSectionTitle { text: I18n.t("Tìm kiếm lai ngữ nghĩa cục bộ (FTS5 + Vector)", "Local Hybrid Semantic Search (FTS5 + Vector)") }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: searchCol.implicitHeight + 28
        radius: Theme.radiusMedium
        color: ThemeManager.cardBackgroundColor

        ColumnLayout {
            id: searchCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: 14
            spacing: 12

            ZText {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: I18n.t("FTS5 luôn hoạt động 100% offline. Bật Ollama hoặc OpenAI-compatible Embeddings để tìm tin nhắn theo ngữ nghĩa (RRF Hybrid).",
                             "FTS5 works 100% offline out-of-the-box. Enable Ollama or OpenAI-compatible Embeddings for semantic vector search (RRF Hybrid).")
                font.pixelSize: Theme.fontSmall
                color: ThemeManager.secondaryTextColor
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                ZButton {
                    text: "FTS5 Only"
                    variant: SemanticSearch.providerMode === "fts_only" ? "primary" : "secondary"
                    onClicked: SemanticSearch.setProviderMode("fts_only")
                }

                ZButton {
                    text: "Ollama (Local)"
                    variant: SemanticSearch.providerMode === "ollama" ? "primary" : "secondary"
                    onClicked: {
                        SemanticSearch.setProviderMode("ollama");
                        if (SemanticSearch.endpointUrl === "")
                            SemanticSearch.setEndpointUrl("http://127.0.0.1:11434/api/embeddings");
                    }
                }

                ZButton {
                    text: "OpenAI-Compatible"
                    variant: SemanticSearch.providerMode === "openai_compat" ? "primary" : "secondary"
                    onClicked: SemanticSearch.setProviderMode("openai_compat")
                }
            }

            RowLayout {
                Layout.fillWidth: true
                visible: SemanticSearch.providerMode !== "fts_only"
                spacing: 8

                ZText {
                    text: "Endpoint:"
                    color: ThemeManager.secondaryTextColor
                }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 32
                    radius: Theme.radiusSmall
                    color: ThemeManager.hoverColor
                    border.width: 1
                    border.color: ThemeManager.borderColor

                    TextInput {
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: TextInput.AlignVCenter
                        text: SemanticSearch.endpointUrl
                        color: ThemeManager.textColor
                        clip: true
                        onEditingFinished: SemanticSearch.setEndpointUrl(text)
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                visible: SemanticSearch.providerMode !== "fts_only"
                spacing: 8

                ZText {
                    text: "Model:"
                    color: ThemeManager.secondaryTextColor
                }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 32
                    radius: Theme.radiusSmall
                    color: ThemeManager.hoverColor
                    border.width: 1
                    border.color: ThemeManager.borderColor

                    TextInput {
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: TextInput.AlignVCenter
                        text: SemanticSearch.modelName
                        color: ThemeManager.textColor
                        clip: true
                        onEditingFinished: SemanticSearch.setModelName(text)
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                ZText {
                    Layout.fillWidth: true
                    text: I18n.t("Đã lập chỉ mục vector: ", "Vector indexed: ")
                          + SemanticSearch.indexedCount + " / " + SemanticSearch.totalCount
                          + (SemanticSearch.lastStatus !== "" ? (" · " + SemanticSearch.lastStatus) : "")
                    font.pixelSize: Theme.fontSmall
                    color: ThemeManager.secondaryTextColor
                    wrapMode: Text.WordWrap
                }

                ZButton {
                    text: SemanticSearch.indexing ? I18n.t("Dừng", "Stop") : I18n.t("Lập chỉ mục ngay", "Index Now")
                    variant: SemanticSearch.indexing ? "secondary" : "primary"
                    onClicked: {
                        if (SemanticSearch.indexing) SemanticSearch.stopIndexing();
                        else SemanticSearch.reindexNow();
                    }
                }
            }
        }
    }
}
