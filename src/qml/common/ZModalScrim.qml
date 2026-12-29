pragma ComponentBehavior: Bound
import QtQuick
import Zalos

Rectangle {
    id: root

    property real shade: ThemeManager.isDarkMode ? 0.56 : 0.36
    signal dismissed()

    anchors.fill: parent
    color: "#000000"
    opacity: Theme.reducedMotion ? root.shade : 0.0
    Component.onCompleted: opacity = root.shade
    Behavior on opacity { NumberAnimation { duration: Theme.animNormal; easing.type: Easing.OutCubic } }

    MouseArea {
        anchors.fill: root
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        onWheel: function(wheel: WheelEvent): void { wheel.accepted = true; }
        onClicked: function(mouse: MouseEvent): void {
            if (mouse.button === Qt.LeftButton) root.dismissed();
        }
    }
}
