import QtQuick
import Zalos

Item {
    id: root
    property bool checked: false
    signal toggled(bool checked)

    implicitWidth: Theme.dp(38)
    implicitHeight: Theme.dp(24)
    opacity: enabled ? 1.0 : 0.9
    activeFocusOnTab: enabled
    Keys.onSpacePressed: function(event: KeyEvent) {
        if (!root.enabled) return;
        root.toggled(!root.checked);
        event.accepted = true;
    }
    Keys.onReturnPressed: function(event: KeyEvent) {
        if (!root.enabled) return;
        root.toggled(!root.checked);
        event.accepted = true;
    }

    Rectangle {
        id: track
        anchors.verticalCenter: root.verticalCenter
        width: Theme.dp(38)
        height: Theme.dp(20)
        radius: height / 2
        border.width: root.activeFocus ? 2 : 0
        border.color: ThemeManager.focusRingColor
        color: root.enabled ? (root.checked ? Theme.accent : Theme.inactiveSubtle)
                            : (root.checked ? Theme.activeDisabled : Theme.inactiveDisabled)
        Behavior on color { ColorAnimation { duration: Theme.animFast } }

        Rectangle {
            width: Theme.dp(16)
            height: Theme.dp(16)
            radius: height / 2
            y: Math.round((track.height - height) / 2)
            x: root.checked ? track.width - width - Theme.dp(2) : Theme.dp(2)
            color: "#FFFFFF"
            border.width: 1
            border.color: "#18000000"
            Behavior on x { NumberAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
        }
    }

    MouseArea {
        anchors.fill: parent
        enabled: root.enabled
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ForbiddenCursor
        onClicked: root.toggled(!root.checked)
    }
    Accessible.role: Accessible.CheckBox
    Accessible.checked: checked
}
