pragma ComponentBehavior: Bound
import QtQuick.Templates as T
import QtQuick
import Zalos

T.Button {
    id: control
    property string variant: "primary"
    property string iconName: ""
    property bool active: false
    readonly property bool filled: control.variant === "primary" || control.variant === "danger" || control.variant === "accent"

    implicitHeight: Math.max(Theme.dp(34), row.implicitHeight + Theme.dp(8))
    implicitWidth: Math.max(Theme.dp(72), label.implicitWidth + (control.iconName !== "" ? buttonIcon.width + row.spacing : 0) + Theme.dp(24))
    hoverEnabled: true
    HoverHandler { cursorShape: control.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor }
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontBody
    font.weight: Font.Medium
    readonly property bool themedDisabled: !control.enabled && ThemeManager.systemButtonStyle && control.variant !== "danger"
    opacity: control.enabled || control.themedDisabled ? 1.0 : 0.5
    scale: control.pressed && control.enabled ? 0.97 : 1.0
    Behavior on scale { NumberAnimation { duration: Theme.animInstant; easing.type: Easing.OutCubic } }

    background: Rectangle {
        radius: Theme.radiusSmall
        color: {
            if (control.themedDisabled) return ThemeManager.disabledButtonFillColor;
            switch (control.variant) {
            case "danger": return control.hovered || control.pressed ? ThemeManager.dangerHoverColor : Theme.badgeRed;
            case "accent": return control.hovered || control.pressed ? ThemeManager.accentHoverColor : ThemeManager.accentColor;
            case "secondary": return control.pressed || control.hovered ? ThemeManager.secondaryButtonHoverColor : ThemeManager.secondaryButtonFillColor;
            case "tonal": return control.hovered || control.pressed ? ThemeManager.tonalButtonHoverColor : ThemeManager.tonalButtonFillColor;
            }
            return control.hovered || control.pressed ? ThemeManager.buttonHoverColor : ThemeManager.buttonFillColor;
        }
        border.color: control.activeFocus
                      ? ThemeManager.focusRingColor
                      : (control.active && control.variant === "tonal"
                         ? Theme.zaloBlue
                         : (control.variant === "secondary" ? ThemeManager.secondaryButtonBorderColor : "transparent"))
        border.width: control.activeFocus ? 2
                    : ((control.active && control.variant === "tonal") || control.variant === "secondary" ? 1 : 0)
        Behavior on color { ColorAnimation { duration: Theme.animFast } }
    }

    contentItem: Item {
        id: contentBox
        implicitWidth: row.implicitWidth
        implicitHeight: row.implicitHeight
        Row {
            id: row
            anchors.centerIn: contentBox
            spacing: Theme.dp(6)
            ZIcon {
                id: buttonIcon
                visible: control.iconName !== "" && contentBox.width >= width + row.spacing + Theme.dp(28)
                anchors.verticalCenter: row.verticalCenter
                name: control.iconName
                size: 16
                color: label.color
            }
            Text {
                textFormat: Text.PlainText
                id: label
                anchors.verticalCenter: row.verticalCenter
                width: Math.min(implicitWidth, Math.max(0, contentBox.width - (buttonIcon.visible ? buttonIcon.width + row.spacing : 0)))
                elide: Text.ElideRight
                text: control.text
                font: control.font
                color: control.themedDisabled ? ThemeManager.disabledButtonTextColor
                     : control.variant === "primary" ? ThemeManager.buttonTextColor
                     : control.filled ? Theme.textOnColor
                     : control.variant === "tonal" ? ThemeManager.tonalButtonTextColor
                     : ThemeManager.secondaryButtonTextColor
            }
        }
    }
}
