pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

Flow {
    id: chips
    required property SelectionSet selection
    required property LabelCandidateModel candidates
    property string removingList: ""
    visible: ZaloClient.labelRows.count > 0 || ZaloClient.broadcast.listNames.length > 0
    spacing: Theme.dp(6)

    function toggle(ids: list<string>, chosen: bool): void {
        if (chosen) chips.selection.removeAll(ids);
        else if (!chips.selection.addAll(ids))
            ZaloClient.showNotice(I18n.t("Mỗi lần chỉ gửi được cho tối đa %1 hội thoại.", "You can send to at most %1 chats at a time.")
                                  .arg(ZaloClient.broadcast.maxRecipients));
    }

    component Chip: Rectangle {
        id: chip
        property string label: ""
        property color dotColor: "transparent"
        property bool isList: false
        property list<string> ids: []
        readonly property bool chosen: chips.selection.count > 0 && chips.selection.containsAll(chip.ids)
        signal removeRequested()

        width: Math.min(chipRow.implicitWidth + Theme.dp(20), chips.width)
        height: Theme.dp(30)
        radius: height / 2
        opacity: chip.ids.length > 0 ? 1.0 : 0.5
        color: chip.chosen ? ThemeManager.selectedColor : (chipMouse.containsMouse ? ThemeManager.hoverColor : ThemeManager.inputFillColor)
        border.width: 1
        border.color: chip.chosen ? Theme.zaloBlue : ThemeManager.borderColor
        Accessible.role: Accessible.CheckBox
        Accessible.name: chip.label
        Accessible.checkable: true
        Accessible.checked: chip.chosen
        Accessible.onPressAction: chips.toggle(chip.ids, chip.chosen)

        MouseArea {
            id: chipMouse
            anchors.fill: parent
            hoverEnabled: true
            enabled: chip.ids.length > 0
            cursorShape: Qt.PointingHandCursor
            onClicked: chips.toggle(chip.ids, chip.chosen)
        }

        RowLayout {
            id: chipRow
            anchors.fill: parent
            anchors.leftMargin: Theme.dp(10)
            anchors.rightMargin: Theme.dp(10)
            spacing: Theme.dp(6)

            Rectangle {
                visible: !chip.isList
                Layout.preferredWidth: Theme.dp(10)
                Layout.preferredHeight: Theme.dp(10)
                radius: width / 2
                color: chip.dotColor
            }
            ZIcon {
                visible: chip.isList
                name: "folder"
                size: 14
                color: ThemeManager.secondaryTextColor
            }
            ZText {
                Layout.fillWidth: true
                text: chip.label
                elide: Text.ElideRight
                color: chip.chosen ? Theme.zaloBlueTonalText : ThemeManager.textColor
            }
            ZText {
                text: "" + chip.ids.length
                font.pixelSize: Theme.fontSmall
                color: ThemeManager.secondaryTextColor
            }
            ZIconButton {
                visible: chip.isList
                Layout.preferredWidth: Theme.dp(18)
                Layout.preferredHeight: Theme.dp(18)
                width: Theme.dp(18)
                height: Theme.dp(18)
                iconName: "close"
                iconSize: 12
                iconColor: ThemeManager.secondaryTextColor
                tooltip: I18n.t("Xóa danh sách này", "Delete this list")
                onClicked: chip.removeRequested()
            }
        }
    }

    Repeater {
        model: ZaloClient.labelRows.rows
        Chip {
            id: labelChip
            required property LabelView modelData
            objectName: "recipientLabel" + labelChip.modelData.id
            label: labelChip.modelData.text
            dotColor: labelChip.modelData.dotColor
            ids: chips.candidates.count > 0 ? chips.candidates.idsForLabel(labelChip.modelData.id) : []
        }
    }

    Repeater {
        model: ZaloClient.broadcast.listNames
        Chip {
            id: listChip
            required property string modelData
            isList: true
            label: listChip.modelData
            ids: {
                ZaloClient.broadcast.listNames;
                return ZaloClient.broadcast.listIds(listChip.modelData);
            }
            onRemoveRequested: {
                chips.removingList = listChip.modelData;
                removeDialog.open();
            }
        }
    }

    ZConfirmDialog {
        id: removeDialog
        danger: true
        maxWidth: 340
        title: I18n.t("Xóa danh sách “%1”?", "Delete the list “%1”?").arg(chips.removingList)
        okText: I18n.t("Xóa", "Delete")
        ZText {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: I18n.t("Các hội thoại trong danh sách vẫn còn nguyên.", "The chats in the list are not affected.")
        }
        onAccepted: ZaloClient.broadcast.removeList(chips.removingList)
    }
}
