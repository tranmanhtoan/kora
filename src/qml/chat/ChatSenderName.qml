pragma ComponentBehavior: Bound
import QtQuick
import Zalos

ZText {
    id: root
    required property string senderId
    required property string senderName

    text: root.senderName !== "" ? root.senderName : I18n.t("Người dùng Zalo", "Zalo user")
    elide: Text.ElideRight
    font.pixelSize: Theme.fontSmall
    font.weight: Font.DemiBold
    font.underline: nameMouse.containsMouse
    color: ThemeManager.coloredNames ? Theme.nameColor(root.senderName) : ThemeManager.secondaryTextColor

    MouseArea {
        id: nameMouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: { if (root.senderId !== "") ZaloClient.viewProfile(root.senderId); }
    }
}
