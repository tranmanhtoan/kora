pragma ComponentBehavior: Bound
import QtQuick
import Zalos

Item {
    id: layerTab

    required property string title
    property bool selected: false
    property int badgeCount: 0
    property int fontPx: Theme.fontBody

    signal clicked()

    height: Theme.dp(36)
    width: layerRow.implicitWidth

    Row {
        id: layerRow
        anchors.centerIn: parent
        spacing: Theme.dp(4)

        ZText {
            anchors.verticalCenter: layerRow.verticalCenter
            text: layerTab.title
            font.weight: layerTab.selected ? Font.DemiBold : Font.Medium
            font.pixelSize: layerTab.fontPx
            color: layerTab.selected ? Theme.activeness : (layerMouse.containsMouse ? ThemeManager.textColor : ThemeManager.secondaryTextColor)
        }

        Rectangle {
            visible: layerTab.badgeCount > 0
            anchors.verticalCenter: layerRow.verticalCenter
            width: Math.max(Theme.dp(16), layerBadgeText.implicitWidth + Theme.dp(8))
            height: Theme.dp(15)
            radius: height / 2
            color: Theme.badgeRed

            ZText {
                id: layerBadgeText
                anchors.centerIn: parent
                text: TextUtils.numberText(layerTab.badgeCount)
                font.weight: Font.DemiBold
                font.pixelSize: Theme.fontMicro
                color: Theme.textOnColor
            }
        }
    }

    Rectangle {
        visible: layerTab.selected
        anchors.bottom: layerTab.bottom
        width: layerTab.width
        height: Theme.dp(2)
        radius: height / 2
        color: Theme.activeness
    }

    MouseArea {
        id: layerMouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: layerTab.clicked()
    }
}
