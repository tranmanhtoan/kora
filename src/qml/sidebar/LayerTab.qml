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

    height: Theme.dp(28)
    width: layerRow.implicitWidth + Theme.dp(18)

    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusSmall
        color: layerTab.selected
               ? ThemeManager.accentTonalColor
               : (layerMouse.containsMouse ? ThemeManager.hoverColor : "transparent")
        border.width: layerTab.selected ? 1 : 0
        border.color: ThemeManager.borderColor
        Behavior on color { ColorAnimation { duration: Theme.animFast } }
    }

    Row {
        id: layerRow
        anchors.centerIn: parent
        spacing: Theme.dp(5)

        ZText {
            anchors.verticalCenter: layerRow.verticalCenter
            text: layerTab.title
            font.weight: layerTab.selected ? Font.DemiBold : Font.Medium
            font.pixelSize: Theme.fontSmall
            color: layerTab.selected
                   ? ThemeManager.accentTonalTextColor
                   : (layerMouse.containsMouse ? ThemeManager.textColor : ThemeManager.secondaryTextColor)
            Behavior on color { ColorAnimation { duration: Theme.animFast } }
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
                mono: true
                text: TextUtils.numberText(layerTab.badgeCount)
                font.weight: Font.DemiBold
                font.pixelSize: Theme.fontMicro
                color: Theme.textOnColor
            }
        }
    }

    MouseArea {
        id: layerMouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: layerTab.clicked()
    }
}
