pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

Rectangle {
    id: header
    required property string title
    required property int count
    property bool showAdd: false
    property string addTip: ""
    signal activated()
    signal addRequested()

    Layout.fillWidth: true
    implicitHeight: Theme.dp(36)
    radius: Theme.radiusSmall
    color: headerMouse.containsMouse ? ThemeManager.hoverColor : ThemeManager.hoverClearColor

    MouseArea {
        id: headerMouse
        anchors.fill: header
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: header.activated()
    }
    RowLayout {
        anchors.fill: header
        anchors.leftMargin: Theme.dp(4)
        anchors.rightMargin: Theme.dp(4)
        spacing: Theme.dp(8)
        ZText {
            Layout.fillWidth: true
            text: header.title + " (" + header.count + ")"
            font.pixelSize: Theme.fontBodyLarge
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }
        Rectangle {
            id: addButton
            visible: header.showAdd
            Layout.preferredWidth: Theme.dp(28)
            Layout.preferredHeight: Theme.dp(28)
            radius: width / 2
            color: addMouse.containsMouse ? ThemeManager.selectedColor : ThemeManager.hoverClearColor
            ZIcon { anchors.centerIn: addButton; name: "plus"; size: 18; color: Theme.activeness }
            MouseArea {
                id: addMouse
                anchors.fill: addButton
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: header.addRequested()
                ZTip {
                    shown: addMouse.containsMouse && header.addTip !== ""
                    text: header.addTip
                }
            }
        }
        ZIcon { name: "chevron_right"; size: 16; color: ThemeManager.secondaryTextColor }
    }
}
