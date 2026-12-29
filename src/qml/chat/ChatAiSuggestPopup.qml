pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ZPopup {
    id: popup
    property string conversationId: ""
    property string currentDraft: ""
    property string activeTab: "suggest" // suggest | rewrite | summary
    property string selectedTone: "natural"
    property string selectedRewriteMode: "polish"

    signal applyDraftText(string text)
    signal openAiSettingsRequested()

    width: Theme.dp(460)
    height: Math.min(parent ? parent.height - Theme.dp(120) : Theme.dp(460), Math.max(Theme.dp(320), contentCol.implicitHeight + Theme.dp(28)))
    x: parent ? Math.max(Theme.dp(12), Math.min(Theme.dp(24), parent.width - width - Theme.dp(12))) : 0
    y: parent ? Math.max(Theme.dp(16), parent.height - height - Theme.dp(116)) : 0
    padding: Theme.dp(14)

    function openForTab(tab: string, convId: string, draft: string): void {
        popup.activeTab = tab;
        popup.conversationId = convId;
        popup.currentDraft = draft;
        popup.open();
        popup.runActiveTab();
    }

    function runActiveTab(): void {
        if (popup.activeTab === "suggest") {
            AiAssistant.suggestReplies(popup.conversationId, popup.selectedTone, popup.currentDraft);
        } else if (popup.activeTab === "rewrite") {
            if (popup.currentDraft.trim() !== "") {
                AiAssistant.rewriteDraft(popup.currentDraft, popup.selectedRewriteMode);
            } else {
                AiAssistant.clearResults();
            }
        } else if (popup.activeTab === "summary") {
            AiAssistant.summarizeConversation(popup.conversationId, 35);
        }
    }

    onClosed: AiAssistant.cancel()

    ColumnLayout {
        id: contentCol
        width: parent.width
        spacing: Theme.dp(10)

        // Header
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.dp(8)

            ZText {
                text: I18n.t("Trợ lý AI", "AI Assistant")
                font.pixelSize: Theme.fontNormal
                font.weight: Font.DemiBold
                color: ThemeManager.textColor
            }

            Rectangle {
                radius: Theme.corner(6)
                color: ThemeManager.accentTonalColor
                implicitWidth: modelLabel.implicitWidth + Theme.dp(12)
                implicitHeight: Theme.dp(20)

                ZText {
                    id: modelLabel
                    anchors.centerIn: parent
                    text: AiAssistant.model !== "" ? AiAssistant.model : AiAssistant.provider
                    font.pixelSize: Theme.fontTiny
                    font.weight: Font.Medium
                    color: ThemeManager.accentTonalTextColor
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }
            }

            Item { Layout.fillWidth: true }

            ZButton {
                text: I18n.t("Cài đặt", "Settings")
                variant: "secondary"
                onClicked: {
                    popup.close();
                    popup.openAiSettingsRequested();
                }
            }
        }

        // Mode tabs
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.dp(6)

            ZButton {
                text: I18n.t("Gợi ý trả lời", "Smart Reply")
                variant: popup.activeTab === "suggest" ? "primary" : "secondary"
                onClicked: {
                    popup.activeTab = "suggest";
                    popup.runActiveTab();
                }
            }

            ZButton {
                text: I18n.t("Viết lại nháp", "Rewrite")
                variant: popup.activeTab === "rewrite" ? "primary" : "secondary"
                onClicked: {
                    popup.activeTab = "rewrite";
                    popup.runActiveTab();
                }
            }

            ZButton {
                text: I18n.t("Tóm tắt", "Summarize")
                variant: popup.activeTab === "summary" ? "primary" : "secondary"
                onClicked: {
                    popup.activeTab = "summary";
                    popup.runActiveTab();
                }
            }
        }

        // Tone chips (for suggest)
        Flow {
            Layout.fillWidth: true
            visible: popup.activeTab === "suggest"
            spacing: Theme.dp(6)

            Repeater {
                model: [
                    { id: "natural", label: I18n.t("Tự nhiên", "Natural") },
                    { id: "professional", label: I18n.t("Chuyên nghiệp", "Professional") },
                    { id: "concise", label: I18n.t("Ngắn gọn", "Concise") },
                    { id: "sales", label: I18n.t("Bán hàng / CSKH", "Sales / CS") }
                ]
                delegate: ZButton {
                    required property var modelData
                    text: modelData.label
                    variant: popup.selectedTone === modelData.id ? "primary" : "secondary"
                    onClicked: {
                        popup.selectedTone = modelData.id;
                        popup.runActiveTab();
                    }
                }
            }
        }

        // Rewrite mode chips
        Flow {
            Layout.fillWidth: true
            visible: popup.activeTab === "rewrite"
            spacing: Theme.dp(6)

            Repeater {
                model: [
                    { id: "polish", label: I18n.t("Mượt hơn", "Polish") },
                    { id: "professional", label: I18n.t("Lịch sự", "Formal") },
                    { id: "shorter", label: I18n.t("Rút gọn", "Shorter") },
                    { id: "translate_en", label: I18n.t("Dịch Anh", "To English") },
                    { id: "translate_vi", label: I18n.t("Dịch Việt", "To Vietnamese") }
                ]
                delegate: ZButton {
                    required property var modelData
                    text: modelData.label
                    variant: popup.selectedRewriteMode === modelData.id ? "primary" : "secondary"
                    onClicked: {
                        popup.selectedRewriteMode = modelData.id;
                        popup.runActiveTab();
                    }
                }
            }
        }

        // Loading indicator
        RowLayout {
            Layout.fillWidth: true
            visible: AiAssistant.busy
            spacing: Theme.dp(8)

            ZText {
                Layout.fillWidth: true
                text: I18n.t("Đang suy nghĩ...", "Thinking...")
                font.pixelSize: Theme.fontSmall
                color: ThemeManager.secondaryTextColor
            }

            ZButton {
                text: I18n.t("Hủy", "Cancel")
                variant: "secondary"
                onClicked: AiAssistant.cancel()
            }
        }

        // Error state
        Rectangle {
            Layout.fillWidth: true
            visible: !AiAssistant.busy && AiAssistant.lastError !== ""
            implicitHeight: errCol.implicitHeight + Theme.dp(16)
            radius: Theme.radiusSmall
            color: ThemeManager.hoverColor
            border.width: 1
            border.color: Theme.badgeRed

            ColumnLayout {
                id: errCol
                anchors.fill: parent
                anchors.margins: Theme.dp(8)
                spacing: Theme.dp(6)

                ZText {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: AiAssistant.lastError
                    font.pixelSize: Theme.fontSmall
                    color: ThemeManager.textColor
                }

                RowLayout {
                    ZButton {
                        text: I18n.t("Mở Cài đặt AI", "Open AI Settings")
                        variant: "primary"
                        onClicked: {
                            popup.close();
                            popup.openAiSettingsRequested();
                        }
                    }
                    ZButton {
                        text: I18n.t("Thử lại", "Retry")
                        variant: "secondary"
                        onClicked: popup.runActiveTab()
                    }
                }
            }
        }

        // Suggestions list (Smart Reply)
        ColumnLayout {
            Layout.fillWidth: true
            visible: !AiAssistant.busy && popup.activeTab === "suggest" && AiAssistant.suggestions.length > 0
            spacing: Theme.dp(6)

            Repeater {
                model: AiAssistant.suggestions
                delegate: Rectangle {
                    id: suggestionCard
                    required property string modelData
                    Layout.fillWidth: true
                    implicitHeight: sugText.implicitHeight + Theme.dp(16)
                    radius: Theme.radiusSmall
                    color: sugHover.containsMouse ? ThemeManager.hoverColor : ThemeManager.cardBackgroundColor
                    border.width: 1
                    border.color: sugHover.containsMouse ? ThemeManager.accentColor : ThemeManager.borderColor

                    ZText {
                        id: sugText
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.margins: Theme.dp(8)
                        text: suggestionCard.modelData
                        wrapMode: Text.WordWrap
                        font.pixelSize: Theme.fontSmall
                        color: ThemeManager.textColor
                    }

                    MouseArea {
                        id: sugHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            popup.applyDraftText(suggestionCard.modelData);
                            popup.close();
                        }
                    }
                }
            }

            ZText {
                Layout.fillWidth: true
                text: I18n.t("Bấm vào một gợi ý để chèn vào ô soạn thảo (không tự gửi).",
                             "Click any suggestion to insert into composer (never auto-sends).")
                font.pixelSize: Theme.fontTiny
                color: ThemeManager.secondaryTextColor
            }
        }

        // Empty draft hint for rewrite
        ZText {
            Layout.fillWidth: true
            visible: !AiAssistant.busy && popup.activeTab === "rewrite" && popup.currentDraft.trim() === "" && AiAssistant.lastError === ""
            wrapMode: Text.WordWrap
            text: I18n.t("Nhập một đoạn nháp trong ô chat trước, sau đó chọn kiểu viết lại hoặc dịch.",
                         "Type a draft in the chat box first, then choose a rewrite or translate mode.")
            font.pixelSize: Theme.fontSmall
            color: ThemeManager.secondaryTextColor
        }

        // Single text result (Rewrite / Summarize)
        Rectangle {
            Layout.fillWidth: true
            visible: !AiAssistant.busy && (popup.activeTab === "rewrite" || popup.activeTab === "summary") && AiAssistant.lastResult !== ""
            implicitHeight: Math.min(Theme.dp(220), resultText.implicitHeight + Theme.dp(20))
            radius: Theme.radiusSmall
            color: ThemeManager.cardBackgroundColor
            border.width: 1
            border.color: ThemeManager.borderColor

            Flickable {
                anchors.fill: parent
                anchors.margins: Theme.dp(10)
                contentWidth: width
                contentHeight: resultText.implicitHeight
                clip: true

                ZText {
                    id: resultText
                    width: parent.width
                    text: AiAssistant.lastResult
                    wrapMode: Text.WordWrap
                    font.pixelSize: Theme.fontSmall
                    color: ThemeManager.textColor
                }
            }
        }

        // Action row for single result
        RowLayout {
            Layout.fillWidth: true
            visible: !AiAssistant.busy && (popup.activeTab === "rewrite" || popup.activeTab === "summary") && AiAssistant.lastResult !== ""
            spacing: Theme.dp(8)

            ZButton {
                visible: popup.activeTab === "rewrite"
                text: I18n.t("Thay vào ô chat", "Replace Draft")
                variant: "primary"
                onClicked: {
                    popup.applyDraftText(AiAssistant.lastResult);
                    popup.close();
                }
            }

            ZButton {
                text: I18n.t("Chép kết quả", "Copy")
                variant: popup.activeTab === "summary" ? "primary" : "secondary"
                onClicked: {
                    ZaloClient.copyTextToClipboard(AiAssistant.lastResult);
                    ZaloClient.showNotice(I18n.t("Đã chép kết quả AI.", "Copied AI result."));
                }
            }

            Item { Layout.fillWidth: true }

            ZButton {
                text: I18n.t("Tạo lại", "Regenerate")
                variant: "secondary"
                onClicked: popup.runActiveTab()
            }
        }
    }
}
