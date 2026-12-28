pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

RowLayout {
    id: strip
    objectName: "filterStrip"
    readonly property list<int> labels: ZaloClient.conversationModel.labelFilters
    readonly property string typeFilter: ZaloClient.conversationModel.typeFilter
    readonly property bool active: strip.labels.length > 0 || strip.typeFilter !== "all"
    spacing: Theme.dp(4)

    function clear(): void {
        ZaloClient.conversationModel.setLabelFilter(0);
        ZaloClient.conversationModel.setTypeFilter("all");
    }

    component Pill: Rectangle {
        id: pill
        property string label: ""
        property color dotColor: "transparent"
        property bool showDot: false
        signal removed()
        width: pillRow.implicitWidth + Theme.dp(18)
        height: Theme.dp(26)
        radius: height / 2
        color: pillMouse.containsMouse ? ThemeManager.hoverColor : ThemeManager.selectedColor
        Accessible.role: Accessible.Button
        Accessible.name: I18n.t("Bỏ lọc %1", "Remove filter %1").arg(pill.label)
        Accessible.onPressAction: pill.removed()

        Row {
            id: pillRow
            anchors.centerIn: parent
            spacing: Theme.dp(6)
            Rectangle {
                visible: pill.showDot
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.dp(8)
                height: Theme.dp(8)
                radius: width / 2
                color: pill.dotColor
            }
            ZText {
                anchors.verticalCenter: parent.verticalCenter
                text: pill.label
                font.pixelSize: Theme.fontSmall
                color: Theme.zaloBlueTonalText
            }
            ZIcon {
                anchors.verticalCenter: parent.verticalCenter
                name: "close"
                size: 11
                color: ThemeManager.secondaryTextColor
            }
        }

        MouseArea {
            id: pillMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: pill.removed()
        }
    }

    Flickable {
        Layout.fillWidth: true
        Layout.preferredHeight: Theme.dp(26)
        contentWidth: pills.implicitWidth
        contentHeight: height
        clip: true
        flickableDirection: Flickable.HorizontalFlick
        boundsBehavior: Flickable.StopAtBounds

        Row {
            id: pills
            spacing: Theme.dp(6)

            Pill {
                visible: strip.typeFilter !== "all"
                label: strip.typeFilter === "group" ? I18n.t("Nhóm", "Groups")
                       : strip.typeFilter === "direct" ? I18n.t("Cá nhân", "Direct chats")
                       : strip.typeFilter === "friend" ? I18n.t("Bạn bè", "Friends")
                       : I18n.t("Người lạ", "Strangers")
                onRemoved: ZaloClient.conversationModel.setTypeFilter("all")
            }

            Repeater {
                model: strip.labels
                Pill {
                    id: labelPill
                    required property int modelData
                    readonly property LabelView row: {
                        ZaloClient.labelRows.revision;
                        return ZaloClient.labelRows.labelById(labelPill.modelData);
                    }
                    showDot: labelPill.row !== null
                    dotColor: labelPill.row !== null ? labelPill.row.dotColor : "transparent"
                    label: labelPill.modelData === ZaloClient.conversationModel.unlabelled ? I18n.t("Chưa gắn thẻ", "No label")
                           : (labelPill.row !== null ? labelPill.row.text : I18n.t("Thẻ đã xóa", "Deleted label"))
                    onRemoved: ZaloClient.conversationModel.toggleLabelFilter(labelPill.modelData)
                }
            }
        }
    }

    ZIconButton {
        objectName: "filterStripSend"
        visible: Policy.allows("MassSendAllowed")
        iconName: "send"
        iconSize: 15
        iconColor: Theme.zaloBlue
        tooltip: I18n.t("Gửi tin cho các hội thoại đang lọc", "Send a message to the filtered chats")
        onClicked: ZaloClient.broadcast.openFor(ZaloClient.conversationModel.idsInRowRange(0, ZaloClient.conversationModel.rowCount() - 1))
    }

    ZIconButton {
        objectName: "filterStripClear"
        iconName: "close"
        iconSize: 14
        tooltip: I18n.t("Bỏ lọc", "Clear filters")
        onClicked: strip.clear()
    }
}
