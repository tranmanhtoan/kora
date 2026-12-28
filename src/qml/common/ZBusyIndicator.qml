pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import Zalos

T.BusyIndicator {
    id: control
    implicitWidth: Theme.dp(24)
    implicitHeight: Theme.dp(24)

    contentItem: BusyArcItem {
        id: arc
        color: ThemeManager.accentColor
        strokeWidth: Math.max(Theme.dp(2), Math.round(Math.min(control.width, control.height) * 0.1))
        NumberAnimation on phase {
            from: 0.0
            to: 4.0
            duration: 5200
            loops: Animation.Infinite
            running: control.running && control.visible && UiWindow.showing
        }
    }
}
