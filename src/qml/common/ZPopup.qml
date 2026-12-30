pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import Zalos

T.Popup {
    id: popup
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset, implicitContentHeight + topPadding + bottomPadding)
    padding: Theme.dp(12)
    // Wait for all layout bindings to settle before shifting opposing paddings.
    function snapEdges(): void {
        if (popup.opened) PopupPlacement.snapPopupBackground(popup);
    }
    Connections {
        target: UiWindow
        function onDismissMenusRequested(): void {
            if (!popup.modal && popup.visible) popup.close();
        }
    }
    onOpened: popup.snapEdges()
    onXChanged: if (popup.opened) Qt.callLater(popup.snapEdges)
    onYChanged: if (popup.opened) Qt.callLater(popup.snapEdges)
    onWidthChanged: if (popup.opened) Qt.callLater(popup.snapEdges)
    onHeightChanged: if (popup.opened) Qt.callLater(popup.snapEdges)
    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: Theme.animFast; easing.type: Easing.OutCubic }
            NumberAnimation { property: "scale"; from: 0.96; to: 1.0; duration: Theme.animFast; easing.type: Easing.OutCubic }
        }
    }
    exit: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: Theme.animInstant; easing.type: Easing.OutQuad }
            NumberAnimation { property: "scale"; from: 1.0; to: 0.97; duration: Theme.animInstant; easing.type: Easing.OutQuad }
        }
    }
    background: ZSurface {
        color: ThemeManager.elevatedSurfaceColor
        border.color: ThemeManager.popupBorderColor
        radius: Theme.radiusMedium
    }
}
