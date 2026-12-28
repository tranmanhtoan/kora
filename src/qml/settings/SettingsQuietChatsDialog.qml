pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Zalos

ZDialog {
    id: root
    objectName: "quietChatsDialog"
    parent: T.Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(Theme.dp(420), T.Overlay.overlay ? T.Overlay.overlay.width - Theme.dp(32) : Theme.dp(420))
    title: I18n.t("Luôn báo trong giờ yên lặng", "Always notify during quiet hours")
    contentSpacing: Theme.dp(10)

    readonly property LabelCandidateModel candidateModel: LabelCandidateModel {}

    function start(): void {
        root.candidateModel.setRows(ZaloClient.labelMemberCandidates());
        picker.clearSearch();
        picker.replaceSelection(NotificationRules.passChats);
        root.open();
    }

    ZMultiPickList {
        id: picker
        Layout.fillWidth: true
        searchObjectName: "quietChatsSearch"
        searchShowIcon: false
        searchPlaceholder: I18n.t("Tìm hội thoại", "Search chats")
        showCountLabel: true
        countText: I18n.t("Đã chọn %1 hội thoại", "%1 chats selected").arg(picker.selectedCount)
        listObjectName: "quietChatsList"
        listPreferredHeight: Theme.dp(340)
        model: root.candidateModel.filtered
        emptyWidth: picker.listView.width - Theme.dp(24)
        emptyIconName: "search"
        emptyTitle: I18n.t("Không tìm thấy hội thoại", "No matching chats")
        showFooter: true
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

        Item { Layout.fillWidth: true }

        ZButton {
            variant: "secondary"
            text: I18n.t("Hủy", "Cancel")
            onClicked: root.close()
        }

        ZButton {
            objectName: "quietChatsSave"
            variant: "primary"
            text: I18n.t("Lưu", "Save")
            onClicked: {
                NotificationRules.passChats = picker.selectedIds();
                root.close();
            }
        }
    }
}
