pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Zalos

Item {
    id: root
    objectName: "broadcastModal"
    anchors.fill: parent
    z: 220

    readonly property bool composing: ZaloClient.broadcast.total === 0
    readonly property LabelCandidateModel candidateModel: LabelCandidateModel {}
    property string error: ""

    function send(): void {
        root.error = ZaloClient.broadcast.send(picker.selectedIds(), messageInput.text);
    }

    Component.onCompleted: {
        root.candidateModel.setRows(ZaloClient.broadcast.candidates());
        picker.replaceSelection(ZaloClient.broadcast.presetIds);
        if (ZaloClient.broadcast.presetIds.length > picker.selectedCount)
            root.error = I18n.t("Mới chọn %1 trong %2 hội thoại. Hãy gửi phần còn lại ở đợt sau.", "Picked %1 of %2 chats. Send to the rest in another round.")
                         .arg(picker.selectedCount).arg(ZaloClient.broadcast.presetIds.length);
        if (root.composing && picker.selectedCount > 0) messageInput.forceActiveFocus();
        else if (root.composing) picker.focusSearch();
    }

    ZModalScrim {
        onDismissed: ZaloClient.broadcast.close()
    }

    ZModalCard {
        id: card
        width: Math.min(root.width - Theme.dp(32), Theme.dp(520))
        height: Math.min(root.height - Theme.dp(40), root.composing ? Theme.dp(680) : card.contentImplicitHeight + card.contentMargins * 2)
        title: I18n.t("Gửi cho nhiều người", "Send to many")
        onCloseRequested: ZaloClient.broadcast.close()

        RecipientChips {
            visible: root.composing && (ZaloClient.labelRows.count > 0 || ZaloClient.broadcast.listNames.length > 0)
            Layout.fillWidth: true
            selection: picker.selection
            candidates: root.candidateModel
        }

        ZMultiPickList {
            id: picker
            visible: root.composing
            Layout.fillWidth: true
            Layout.fillHeight: true
            maxCount: ZaloClient.broadcast.maxRecipients
            searchObjectName: "broadcastSearch"
            searchPlaceholder: I18n.t("Tìm nhóm hoặc bạn bè", "Search groups or friends")
            searchClearable: true
            showCountLabel: true
            countObjectName: "broadcastCount"
            countText: I18n.t("Đã chọn %1/%2", "Selected %1/%2").arg(picker.selectedCount).arg(ZaloClient.broadcast.maxRecipients)
            model: root.candidateModel.filtered
            emptyIconName: "search"
            emptyTitle: I18n.t("Không tìm thấy hội thoại", "No matching chats")
            onSearchRequested: function(query: string): void { root.candidateModel.filtered.query = query; }

            delegate: ZPickRow {
                id: chatRow
                required property string convId
                required property string convName
                required property string convAvatar
                required property bool convIsGroup
                width: picker.listView.width
                checked: picker.isSelected(chatRow.convId)
                avatarUrl: chatRow.convAvatar
                name: chatRow.convName
                title: chatRow.convName !== "" ? chatRow.convName
                       : (chatRow.convIsGroup ? I18n.t("Nhóm chưa đặt tên", "Unnamed group") : I18n.t("Người dùng Zalo", "Zalo user"))
                isGroup: chatRow.convIsGroup
                onToggled: picker.toggleId(chatRow.convId)
            }
        }

        Rectangle {
            visible: root.composing
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.dp(104)
            radius: Theme.corner(10)
            color: ThemeManager.inputFillColor
            border.width: 1
            border.color: messageInput.activeFocus ? Theme.zaloBlue : ThemeManager.borderColor

            Flickable {
                id: messageFlick
                anchors.fill: parent
                anchors.margins: Theme.dp(10)
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                T.ScrollBar.vertical: ZScrollBar { policy: T.ScrollBar.AsNeeded }

                T.TextArea.flickable: ZTextArea {
                    id: messageInput
                    objectName: "broadcastText"
                    font.pixelSize: Theme.fontComposer
                    placeholderText: I18n.t("Nhập nội dung tin nhắn", "Write your message")
                    onTextChanged: root.error = ""
                }
            }
        }

        ZText {
            visible: root.composing && root.error !== ""
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: root.error
            font.pixelSize: Theme.fontSmall
            color: Theme.badgeRed
        }

        RowLayout {
            visible: root.composing
            Layout.fillWidth: true
            spacing: Theme.dp(8)

            ZButton {
                objectName: "broadcastSaveList"
                variant: "secondary"
                enabled: picker.selectedCount > 0
                text: I18n.t("Lưu danh sách", "Save list")
                onClicked: {
                    listName.text = "";
                    saveListDialog.open();
                    listName.forceActiveFocus();
                }
            }
            Item { Layout.fillWidth: true }
            ZButton {
                objectName: "broadcastSend"
                enabled: picker.selectedCount > 0 && !TextUtils.isBlank(messageInput.text)
                text: I18n.t("Gửi cho %1 hội thoại", "Send to %1 chats").arg(picker.selectedCount)
                onClicked: confirmDialog.open()
            }
        }

        ColumnLayout {
            visible: !root.composing
            Layout.fillWidth: true
            spacing: Theme.dp(12)

            ZText {
                objectName: "broadcastProgressText"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSubtitle
                font.weight: Font.DemiBold
                text: ZaloClient.broadcast.running
                      ? I18n.t("Đã gửi %1/%2", "Sent %1/%2").arg(ZaloClient.broadcast.sent).arg(ZaloClient.broadcast.total)
                      : I18n.t("Xong: đã gửi %1/%2", "Done: sent %1/%2").arg(ZaloClient.broadcast.sent).arg(ZaloClient.broadcast.total)
            }
            ZProgressBar {
                Layout.fillWidth: true
                value: (ZaloClient.broadcast.sent + ZaloClient.broadcast.failed) / Math.max(1, ZaloClient.broadcast.total)
            }
            ZText {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: ThemeManager.secondaryTextColor
                text: ZaloClient.broadcast.stopping
                      ? I18n.t("Đang dừng…", "Stopping…")
                      : (ZaloClient.broadcast.running
                         ? I18n.t("Đang gửi tới %1. Đóng cửa sổ này thì vẫn gửi tiếp.", "Sending to %1. It keeps going if you close this window.")
                               .arg(ZaloClient.broadcast.currentName)
                         : (ZaloClient.broadcast.unsent > 0
                            ? I18n.t("Còn %1 hội thoại chưa nhận được tin.", "%1 chats did not get the message.").arg(ZaloClient.broadcast.unsent)
                            : (ZaloClient.broadcast.failed > 0
                               ? I18n.t("Có %1 hội thoại chưa rõ đã nhận hay chưa. Hãy mở để kiểm tra.", "%1 chats may not have received it. Open them to check.")
                                     .arg(ZaloClient.broadcast.failed)
                               : "")))
                visible: text !== ""
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.dp(8)
                Item { Layout.fillWidth: true }
                ZButton {
                    objectName: "broadcastStop"
                    visible: ZaloClient.broadcast.running
                    enabled: !ZaloClient.broadcast.stopping
                    variant: "secondary"
                    text: I18n.t("Dừng gửi", "Stop sending")
                    onClicked: ZaloClient.broadcast.stop()
                }
                ZButton {
                    objectName: "broadcastResume"
                    visible: !ZaloClient.broadcast.running && ZaloClient.broadcast.unsent > 0
                    variant: "secondary"
                    text: I18n.t("Gửi tiếp", "Send the rest")
                    onClicked: ZaloClient.broadcast.resume()
                }
                ZButton {
                    visible: !ZaloClient.broadcast.running
                    text: I18n.t("Đóng", "Close")
                    onClicked: ZaloClient.broadcast.close()
                }
            }
        }
    }

    ZConfirmDialog {
        id: confirmDialog
        objectName: "broadcastConfirm"
        title: I18n.t("Gửi tin này cho %1 hội thoại?", "Send this message to %1 chats?").arg(picker.selectedCount)
        okText: I18n.t("Gửi", "Send")
        ZText {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: I18n.t("Kora gửi lần lượt từng hội thoại. Zalo có thể khóa tài khoản gửi nhiều tin giống nhau, nên chỉ gửi cho người đang chờ tin của bạn.",
                         "Kora sends to one chat at a time. Zalo may lock accounts that send many identical messages, so only send to people who expect it.")
        }
        onAccepted: root.send()
    }

    ZConfirmDialog {
        id: saveListDialog
        title: I18n.t("Lưu %1 hội thoại thành danh sách", "Save %1 chats as a list").arg(picker.selectedCount)
        okText: I18n.t("Lưu", "Save")
        okEnabled: !TextUtils.isBlank(listName.text)
        ZTextField {
            id: listName
            Layout.fillWidth: true
            placeholderText: I18n.t("Tên danh sách", "List name")
            maximumLength: ZaloClient.broadcast.maxListNameLength
            onAccepted: if (saveListDialog.okEnabled) saveListDialog.accept()
        }
        onAccepted: ZaloClient.broadcast.saveList(listName.text, picker.selectedIds())
    }
}
