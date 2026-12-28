pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

Rectangle {
    id: card
    required property string name
    required property string detail
    required property string picture
    required property string ringColor
    required property int unread
    property string note: ""
    property bool addNew: false
    property bool hasMenu: false
    signal chosen()
    signal menuRequested(Item anchor)

    implicitWidth: Theme.dp(148)
    implicitHeight: Theme.dp(168)
    radius: Theme.radiusMedium
    color: mouse.containsMouse ? ThemeManager.hoverColor : ThemeManager.hoverClearColor
    border.width: card.activeFocus ? 2 : 1
    border.color: card.activeFocus ? Theme.zaloBlue : ThemeManager.borderColor
    activeFocusOnTab: true
    Keys.onReturnPressed: function(event: KeyEvent) {
        card.chosen();
        event.accepted = true;
    }
    Keys.onEnterPressed: function(event: KeyEvent) {
        card.chosen();
        event.accepted = true;
    }
    Keys.onSpacePressed: function(event: KeyEvent) {
        card.chosen();
        event.accepted = true;
    }
    Accessible.role: Accessible.Button
    Accessible.name: card.name
    Accessible.focusable: true
    Accessible.onPressAction: card.chosen()

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: card.chosen()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.dp(10)
        spacing: Theme.dp(2)

        Item {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: Theme.dp(8)
            Layout.bottomMargin: Theme.dp(6)
            Layout.preferredWidth: Theme.dp(72)
            Layout.preferredHeight: Theme.dp(72)

            AccountPicture {
                visible: !card.addNew
                picture: card.picture
                name: card.name
                ringColor: card.ringColor
            }
            Rectangle {
                visible: card.addNew
                anchors.fill: parent
                radius: width / 2
                color: ThemeManager.inputFillColor
                ZIcon {
                    anchors.centerIn: parent
                    name: "user_add"
                    size: 28
                    color: Theme.zaloBlue
                }
            }
            Rectangle {
                visible: card.unread > 0
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: -Theme.dp(4)
                height: Theme.dp(20)
                width: Math.max(Theme.dp(20), unreadText.implicitWidth + Theme.dp(10))
                radius: Theme.dp(10)
                color: Theme.badgeRed
                ZText {
                    id: unreadText
                    anchors.centerIn: parent
                    text: card.unread > 99 ? "99+" : TextUtils.numberText(card.unread)
                    color: Theme.textOnColor
                    font.pixelSize: Theme.fontCaption
                    font.weight: Font.DemiBold
                }
            }
        }
        ZText {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: card.name !== "" ? card.name : I18n.t("Tài khoản Zalo", "Zalo account")
            elide: Text.ElideRight
            font.weight: Font.DemiBold
        }
        ZText {
            Layout.fillWidth: true
            visible: card.detail !== ""
            horizontalAlignment: Text.AlignHCenter
            text: card.detail
            elide: Text.ElideRight
            font.pixelSize: Theme.fontSmall
            color: ThemeManager.secondaryTextColor
        }
        ZText {
            Layout.fillWidth: true
            visible: card.note !== ""
            horizontalAlignment: Text.AlignHCenter
            text: card.note
            elide: Text.ElideRight
            font.pixelSize: Theme.fontCaption
            color: ThemeManager.secondaryTextColor
        }
        Item { Layout.fillHeight: true }
    }

    ZIconButton {
        id: more
        objectName: "accountCardMenu"
        visible: card.hasMenu
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: Theme.dp(4)
        width: Theme.dp(28)
        height: Theme.dp(28)
        iconName: "more_horiz"
        iconColor: ThemeManager.iconColor
        tooltip: I18n.t("Lựa chọn khác", "More options")
        onClicked: card.menuRequested(more)
    }
}
