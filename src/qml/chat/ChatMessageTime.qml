pragma ComponentBehavior: Bound
import QtQuick
import Zalos

ZText {
    id: root
    required property string time
    required property real ts

    mono: true
    text: root.time
    font.pixelSize: Theme.fontTiny
    color: ThemeManager.secondaryTextColor

    HoverHandler { id: timeHover }

    ZLazyTip {
        host: root
        shown: timeHover.hovered && root.time !== ""
        openDelay: 300
        text: timeHover.hovered ? TextUtils.fullTimestamp(root.ts, root.time) : ""
    }
}
