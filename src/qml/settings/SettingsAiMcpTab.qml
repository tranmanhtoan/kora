pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ColumnLayout {
    id: aiMcpTab
    spacing: 16

    SettingsSectionTitle { text: I18n.t("Trợ lý AI (BYOK · Local · OpenCode)", "AI Assistant (BYOK · Local · OpenCode)") }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: aiCol.implicitHeight + 28
        Layout.preferredHeight: implicitHeight
        radius: Theme.radiusMedium
        color: ThemeManager.cardBackgroundColor
        border.width: 1
        border.color: ThemeManager.borderColor

        ColumnLayout {
            id: aiCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: 14
            spacing: 12

            ZText {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: I18n.t("Gợi ý câu trả lời, viết lại nháp và tóm tắt hội thoại bằng API Key của bạn (ChatGPT, Claude, Gemini), model local (Ollama, LM Studio) hoặc OpenCode miễn phí. Khóa API được mã hóa trong SecretStore cục bộ.",
                             "Smart replies, draft rewriting, and conversation summaries using your own API key (ChatGPT, Claude, Gemini), local models (Ollama, LM Studio), or OpenCode free models. API keys are encrypted locally.")
                font.pixelSize: Theme.fontSmall
                color: ThemeManager.secondaryTextColor
            }

            Flow {
                Layout.fillWidth: true
                Layout.preferredHeight: implicitHeight
                spacing: 8

                Repeater {
                    model: [
                        { id: "openai", label: "ChatGPT (OpenAI)" },
                        { id: "anthropic", label: "Claude" },
                        { id: "gemini", label: "Gemini" },
                        { id: "ollama", label: "Ollama (Local)" },
                        { id: "opencode", label: "OpenCode" },
                        { id: "custom", label: "Custom / LM Studio" }
                    ]
                    delegate: ZButton {
                        required property var modelData
                        text: modelData.label
                        variant: AiAssistant.provider === modelData.id ? "primary" : "secondary"
                        onClicked: AiAssistant.setProvider(modelData.id)
                    }
                }
            }

            // Auto-detect local & free models bar
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                ZButton {
                    text: AiAssistant.scanning
                          ? I18n.t("Đang quét...", "Scanning...")
                          : I18n.t("Quét model có sẵn", "Scan Available Models")
                    variant: "secondary"
                    enabled: !AiAssistant.scanning
                    onClicked: AiAssistant.scanAvailableModels()
                }

                ZText {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    visible: AiAssistant.scanSummary !== ""
                    text: AiAssistant.scanSummary
                    font.pixelSize: Theme.fontSmall
                    color: ThemeManager.secondaryTextColor
                    elide: Text.ElideRight
                }
            }

            // Discovered models clickable chips
            Flow {
                Layout.fillWidth: true
                Layout.preferredHeight: visible ? implicitHeight : 0
                visible: AiAssistant.discoveredModels.length > 0
                spacing: 6

                Repeater {
                    model: AiAssistant.discoveredModels
                    delegate: ZButton {
                        required property var modelData
                        text: modelData.model + " · " + modelData.source + " [" + modelData.badge + "]"
                        variant: (AiAssistant.provider === modelData.provider && AiAssistant.model === modelData.model)
                                 ? "primary" : "secondary"
                        onClicked: AiAssistant.applyDiscoveredModel(modelData.provider, modelData.model, modelData.endpoint)
                    }
                }
            }

            // Model field
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                ZText {
                    Layout.preferredWidth: Theme.dp(88)
                    wrapMode: Text.Wrap
                    text: "Model:"
                    color: ThemeManager.secondaryTextColor
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Theme.dp(34)
                    radius: Theme.radiusSmall
                    color: ThemeManager.hoverColor
                    border.width: 1
                    border.color: ThemeManager.borderColor

                    TextInput {
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: TextInput.AlignVCenter
                        text: AiAssistant.model
                        color: ThemeManager.textColor
                        clip: true
                        onEditingFinished: AiAssistant.setModel(text)
                    }
                }
            }

            // Quick presets for selected provider
            Flow {
                Layout.fillWidth: true
                Layout.preferredHeight: implicitHeight
                spacing: 6

                Repeater {
                    model: AiAssistant.presetModelsForProvider(AiAssistant.provider)
                    delegate: ZButton {
                        required property string modelData
                        text: modelData
                        variant: AiAssistant.model === modelData ? "primary" : "secondary"
                        onClicked: AiAssistant.setModel(modelData)
                    }
                }
            }

            // Endpoint URL (for Ollama, OpenCode, Custom)
            RowLayout {
                Layout.fillWidth: true
                visible: AiAssistant.provider === "ollama" || AiAssistant.provider === "opencode" || AiAssistant.provider === "custom"
                spacing: 8

                ZText {
                    Layout.preferredWidth: Theme.dp(88)
                    wrapMode: Text.Wrap
                    text: "Endpoint:"
                    color: ThemeManager.secondaryTextColor
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Theme.dp(34)
                    radius: Theme.radiusSmall
                    color: ThemeManager.hoverColor
                    border.width: 1
                    border.color: ThemeManager.borderColor

                    TextInput {
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: TextInput.AlignVCenter
                        text: AiAssistant.endpointUrl
                        color: ThemeManager.textColor
                        clip: true
                        onEditingFinished: AiAssistant.setEndpointUrl(text)
                    }
                }
            }

            // API Key row (encrypted via SecretStore)
            GridLayout {
                columns: aiCol.width < Theme.dp(400) ? 2 : 4
                Layout.fillWidth: true
                visible: AiAssistant.provider !== "ollama"
                columnSpacing: Theme.dp(8)
                rowSpacing: Theme.dp(8)

                ZText {
                    Layout.preferredWidth: Theme.dp(88)
                    wrapMode: Text.Wrap
                    text: "API Key:"
                    color: ThemeManager.secondaryTextColor
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 80
                    Layout.preferredHeight: Theme.dp(34)
                    radius: Theme.radiusSmall
                    color: ThemeManager.hoverColor
                    border.width: 1
                    border.color: ThemeManager.borderColor

                    TextInput {
                        id: aiApiKeyInput
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: TextInput.AlignVCenter
                        echoMode: TextInput.Password
                        color: ThemeManager.textColor
                        clip: true
                        onAccepted: {
                            if (text.trim() !== "") {
                                AiAssistant.setApiKey(text);
                                text = "";
                            }
                        }
                    }

                    ZText {
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: Text.AlignVCenter
                        visible: aiApiKeyInput.text === ""
                        text: AiAssistant.hasApiKey
                              ? (I18n.t("Đã lưu: ", "Saved: ") + AiAssistant.maskedApiKey)
                              : (AiAssistant.requiresApiKey
                                 ? I18n.t("Dán API key rồi nhấn Lưu...", "Paste API key and click Save...")
                                 : I18n.t("Tùy chọn (model free/local không bắt buộc)", "Optional (not required for free/local models)"))
                        font.pixelSize: Theme.fontSmall
                        color: ThemeManager.secondaryTextColor
                        elide: Text.ElideRight
                    }
                }

                ZButton {
                    text: I18n.t("Lưu Key", "Save Key")
                    variant: "primary"
                    enabled: aiApiKeyInput.text.trim() !== ""
                    onClicked: {
                        AiAssistant.setApiKey(aiApiKeyInput.text);
                        aiApiKeyInput.text = "";
                    }
                }

                ZButton {
                    visible: AiAssistant.hasApiKey
                    text: I18n.t("Xóa", "Clear")
                    variant: "secondary"
                    onClicked: AiAssistant.clearApiKey()
                }
            }

            // Optional custom reply style / brand voice
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                ZText {
                    Layout.preferredWidth: Theme.dp(88)
                    wrapMode: Text.Wrap
                    text: I18n.t("Giọng điệu:", "Style:")
                    color: ThemeManager.secondaryTextColor
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Theme.dp(34)
                    radius: Theme.radiusSmall
                    color: ThemeManager.hoverColor
                    border.width: 1
                    border.color: ThemeManager.borderColor

                    TextInput {
                        id: aiStyleInput
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: TextInput.AlignVCenter
                        text: AiAssistant.systemPrompt
                        color: ThemeManager.textColor
                        clip: true
                        onEditingFinished: AiAssistant.setSystemPrompt(text)
                    }

                    ZText {
                        anchors.fill: parent
                        anchors.margins: 6
                        verticalAlignment: Text.AlignVCenter
                        visible: aiStyleInput.text === ""
                        text: I18n.t("VD: Xưng 'em', gọi khách 'anh/chị', ngắn gọn lịch sự...", "e.g. Concise, polite customer support tone...")
                        font.pixelSize: Theme.fontSmall
                        color: ThemeManager.secondaryTextColor
                        elide: Text.ElideRight
                    }
                }
            }

            // Test connection bar
            GridLayout {
                columns: aiMcpTab.width < Theme.dp(430) ? 1 : 2
                Layout.fillWidth: true
                columnSpacing: Theme.dp(8)
                rowSpacing: Theme.dp(8)

                ZText {
                    Layout.fillWidth: true
                    text: AiAssistant.testStatus !== ""
                          ? AiAssistant.testStatus
                          : I18n.t("AI chỉ điền gợi ý vào ô soạn thảo, không bao giờ tự gửi tin nhắn.",
                                   "AI only fills draft suggestions into the composer and never auto-sends.")
                    font.pixelSize: Theme.fontSmall
                    color: AiAssistant.testStatus.startsWith("Lỗi") ? Theme.badgeRed : ThemeManager.secondaryTextColor
                    wrapMode: Text.Wrap
                }

                ZButton {
                    text: AiAssistant.busy && AiAssistant.activeTask === "test"
                          ? I18n.t("Đang thử...", "Testing...")
                          : I18n.t("Kiểm tra kết nối", "Test Connection")
                    variant: "primary"
                    enabled: !AiAssistant.busy
                    onClicked: AiAssistant.testConnection()
                }
            }
        }
    }

    SettingsSectionTitle { text: I18n.t("Local MCP Server (AI Agent)", "Local MCP Server (AI Agent)") }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: mcpCol.implicitHeight + 28
        Layout.preferredHeight: implicitHeight
        radius: Theme.radiusMedium
        color: ThemeManager.cardBackgroundColor
        border.width: 1
        border.color: ThemeManager.borderColor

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

            GridLayout {
                columns: mcpCol.width < Theme.dp(550) ? 2 : 5
                Layout.fillWidth: true
                columnSpacing: Theme.dp(8)
                rowSpacing: Theme.dp(8)

                ZText {
                    text: I18n.t("Cổng (Port):", "Port:")
                    color: ThemeManager.secondaryTextColor
                }

                Rectangle {
                    Layout.preferredWidth: 100
                    Layout.preferredHeight: Theme.dp(34)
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

                Item { visible: mcpCol.width >= Theme.dp(550); Layout.fillWidth: true }

                ZButton {
                    Layout.columnSpan: mcpCol.width < Theme.dp(550) ? 2 : 1
                    text: I18n.t("Đổi Token", "Rotate Token")
                    variant: "secondary"
                    onClicked: McpServer.regenerateToken()
                }

                ZButton {
                    Layout.columnSpan: mcpCol.width < Theme.dp(550) ? 2 : 1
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
                text: I18n.t("Đã chép cấu hình MCP (noza --mcp) vào bộ nhớ tạm!", "Copied MCP config (noza --mcp) to clipboard!")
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
        Layout.preferredHeight: implicitHeight
        radius: Theme.radiusMedium
        color: ThemeManager.cardBackgroundColor
        border.width: 1
        border.color: ThemeManager.borderColor

        ColumnLayout {
            id: searchCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: 14
            spacing: 12

            ZText {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: I18n.t("FTS5 luôn hoạt động 100% offline. Bật Ollama hoặc OpenAI-compatible Embeddings để tìm tin nhắn theo ngữ nghĩa (RRF Hybrid).",
                             "FTS5 works 100% offline out-of-the-box. Enable Ollama or OpenAI-compatible Embeddings for semantic vector search (RRF Hybrid).")
                font.pixelSize: Theme.fontSmall
                color: ThemeManager.secondaryTextColor
            }

            GridLayout {
                columns: searchCol.width < Theme.dp(440) ? 1 : 3
                Layout.fillWidth: true
                columnSpacing: Theme.dp(8)
                rowSpacing: Theme.dp(8)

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
                    Layout.preferredHeight: Theme.dp(34)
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
                    Layout.preferredHeight: Theme.dp(34)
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

            GridLayout {
                columns: aiMcpTab.width < Theme.dp(430) ? 1 : 2
                Layout.fillWidth: true
                columnSpacing: Theme.dp(8)
                rowSpacing: Theme.dp(8)

                ZText {
                    Layout.fillWidth: true
                    text: I18n.t("Đã lập chỉ mục vector: ", "Vector indexed: ")
                          + SemanticSearch.indexedCount + " / " + SemanticSearch.totalCount
                          + (SemanticSearch.lastStatus !== "" ? (" · " + SemanticSearch.lastStatus) : "")
                    font.pixelSize: Theme.fontSmall
                    color: ThemeManager.secondaryTextColor
                    wrapMode: Text.Wrap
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
