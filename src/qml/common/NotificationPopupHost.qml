pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import Zalos

Window {
    id: popupHost

    readonly property bool hasItems: PopupNotifications.count > 0
    readonly property string corner: PopupNotifications.position
    readonly property bool isRight: corner === "top-right" || corner === "bottom-right"
    readonly property bool isBottom: corner === "bottom-right" || corner === "bottom-left"
    readonly property int margin: Theme.dp(16)
    readonly property int cardWidth: Theme.dp(344)
    property string activeReplyKey: ""

    visible: hasItems
    color: "transparent"
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
           | (activeReplyKey === "" ? Qt.WindowDoesNotAcceptFocus : 0)

    width: cardWidth + Theme.dp(16)
    height: Math.max(Theme.dp(60), stackColumn.implicitHeight + Theme.dp(16))

    x: {
        const availX = Screen.virtualX;
        const availW = Screen.desktopAvailableWidth > 0 ? Screen.desktopAvailableWidth : Screen.width;
        return isRight ? (availX + availW - width - margin) : (availX + margin);
    }
    y: {
        const availY = Screen.virtualY;
        const availH = Screen.desktopAvailableHeight > 0 ? Screen.desktopAvailableHeight : Screen.height;
        return isBottom ? (availY + availH - height - margin) : (availY + margin);
    }

    onHasItemsChanged: {
        if (!hasItems) {
            activeReplyKey = "";
            PopupNotifications.paused = false;
        }
    }

    Column {
        id: stackColumn
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.dp(8)
        anchors.top: popupHost.isBottom ? undefined : parent.top
        anchors.bottom: popupHost.isBottom ? parent.bottom : undefined
        spacing: Theme.dp(10)

        Repeater {
            model: PopupNotifications.items

            delegate: Rectangle {
                id: card
                required property var modelData
                readonly property string itemKey: modelData.key ?? ""
                readonly property bool replying: popupHost.activeReplyKey === itemKey
                readonly property string platformTag: {
                    if (itemKey.startsWith("platform:telegram:")) return "Telegram";
                    if (itemKey.startsWith("platform:whatsapp:")) return "WhatsApp";
                    if (itemKey.startsWith("platform:line:")) return "LINE";
                    if (itemKey.startsWith("platform:teams:")) return "MS Teams";
                    return "";
                }
                readonly property color platformAccent: {
                    if (itemKey.startsWith("platform:telegram:")) return "#2AABEE";
                    if (itemKey.startsWith("platform:whatsapp:")) return "#25D366";
                    if (itemKey.startsWith("platform:line:")) return "#06C755";
                    if (itemKey.startsWith("platform:teams:")) return "#6264A7";
                    return ThemeManager.primaryColor;
                }

                width: stackColumn.width
                height: cardLayout.implicitHeight + Theme.dp(20)
                radius: Theme.glassEnabled ? Theme.radiusLarge : Theme.radiusMedium
                clip: true
                color: Theme.glassSurface
                border.width: 1
                border.color: cardHover.containsMouse
                              ? Qt.rgba(card.platformAccent.r, card.platformAccent.g, card.platformAccent.b,
                                        ThemeManager.isDarkMode ? 0.55 : 0.45)
                              : Theme.glassBorder
                Behavior on border.color { ColorAnimation { duration: Theme.animFast } }
                Behavior on height {
                    enabled: !Theme.reducedMotion
                    SpringAnimation { spring: 5.2; damping: 0.42; epsilon: 0.5 }
                }

                property real enterOffset: Theme.reducedMotion ? 0 : (popupHost.isRight ? Theme.dp(28) : -Theme.dp(28))
                property real enterScale: Theme.reducedMotion ? 1.0 : 0.94
                opacity: Theme.reducedMotion ? 1.0 : 0.0
                scale: enterScale
                transform: Translate { x: card.enterOffset }
                Behavior on enterOffset {
                    enabled: !Theme.reducedMotion
                    SpringAnimation { spring: 4.6; damping: 0.36; epsilon: 0.25 }
                }
                Behavior on enterScale {
                    enabled: !Theme.reducedMotion
                    SpringAnimation { spring: 4.8; damping: 0.38; epsilon: 0.002 }
                }
                Behavior on opacity { NumberAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic } }
                Component.onCompleted: {
                    card.enterOffset = 0;
                    card.enterScale = 1.0;
                    card.opacity = 1.0;
                }

                // Subtle top specular highlight for glass pill depth
                Rectangle {
                    visible: Theme.glassEnabled
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.leftMargin: Theme.dp(14)
                    anchors.rightMargin: Theme.dp(14)
                    height: 1
                    color: Theme.glassTopHighlight
                }

                // Subtle ambient platform tint along top edge
                Rectangle {
                    visible: Theme.glassEnabled
                    anchors.fill: parent
                    radius: parent.radius
                    gradient: Gradient {
                        GradientStop {
                            position: 0.0
                            color: Qt.rgba(card.platformAccent.r, card.platformAccent.g, card.platformAccent.b,
                                           ThemeManager.isDarkMode ? 0.12 : 0.07)
                        }
                        GradientStop { position: 0.35; color: "transparent" }
                    }
                }

                MouseArea {
                    id: cardHover
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onEntered: PopupNotifications.paused = true
                    onExited: if (popupHost.activeReplyKey === "") PopupNotifications.paused = false
                    onClicked: PopupNotifications.openItem(card.itemKey)
                }

                ColumnLayout {
                    id: cardLayout
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.dp(12)
                    spacing: Theme.dp(8)

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.dp(10)

                        Rectangle {
                            Layout.preferredWidth: Theme.dp(36)
                            Layout.preferredHeight: Theme.dp(36)
                            radius: Theme.dp(18)
                            color: card.platformAccent
                            clip: true

                            Image {
                                anchors.fill: parent
                                source: card.modelData.imageUrl ?? ""
                                fillMode: Image.PreserveAspectCrop
                                visible: status === Image.Ready
                            }
                            ZText {
                                anchors.centerIn: parent
                                visible: (card.modelData.imageUrl ?? "") === ""
                                text: ((card.modelData.title ?? "K").charAt(0)).toUpperCase()
                                color: "#ffffff"
                                font.bold: true
                                font.pixelSize: Theme.dp(14)
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Theme.dp(2)

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.dp(6)

                                Rectangle {
                                    visible: card.platformTag !== ""
                                    radius: Theme.dp(6)
                                    color: Qt.rgba(card.platformAccent.r, card.platformAccent.g, card.platformAccent.b,
                                                   ThemeManager.isDarkMode ? 0.22 : 0.14)
                                    implicitWidth: platTagTxt.implicitWidth + Theme.dp(10)
                                    implicitHeight: Theme.dp(17)

                                    ZText {
                                        id: platTagTxt
                                        anchors.centerIn: parent
                                        mono: true
                                        text: card.platformTag
                                        color: card.platformAccent
                                        font.pixelSize: Theme.fontMicro
                                        font.weight: Font.DemiBold
                                    }
                                }

                                ZText {
                                    Layout.fillWidth: true
                                    text: card.modelData.title ?? ""
                                    font.bold: true
                                    font.pixelSize: Theme.dp(13)
                                    elide: Text.ElideRight
                                    color: ThemeManager.textColor
                                }

                                Rectangle {
                                    visible: (card.modelData.repeatCount ?? 1) > 1
                                    color: card.platformAccent
                                    radius: Theme.dp(9)
                                    implicitWidth: badgeText.implicitWidth + Theme.dp(10)
                                    implicitHeight: Theme.dp(18)

                                    ZText {
                                        id: badgeText
                                        anchors.centerIn: parent
                                        mono: true
                                        text: "+" + ((card.modelData.repeatCount ?? 1) - 1)
                                        color: "#ffffff"
                                        font.pixelSize: Theme.fontTiny
                                        font.weight: Font.DemiBold
                                    }
                                }

                                ZIconButton {
                                    width: Theme.dp(24)
                                    height: Theme.dp(24)
                                    iconName: "close"
                                    iconSize: 12
                                    iconColor: ThemeManager.secondaryTextColor
                                    tooltip: I18n.t("Đóng", "Dismiss")
                                    onClicked: {
                                        if (popupHost.activeReplyKey === card.itemKey) popupHost.activeReplyKey = "";
                                        PopupNotifications.dismiss(card.itemKey);
                                    }
                                }
                            }

                            ZText {
                                Layout.fillWidth: true
                                text: card.modelData.body ?? ""
                                font.pixelSize: Theme.dp(12)
                                color: ThemeManager.secondaryTextColor
                                wrapMode: Text.Wrap
                                maximumLineCount: 3
                                elide: Text.ElideRight
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.dp(6)
                        visible: !card.replying && ((card.modelData.canReply ?? false) || (card.modelData.hasMarkRead ?? false))

                        ZButton {
                            variant: "tonal"
                            implicitHeight: Theme.dp(28)
                            visible: card.modelData.canReply ?? false
                            text: I18n.t("Trả lời nhanh", "Quick reply")
                            onClicked: {
                                popupHost.activeReplyKey = card.itemKey;
                                PopupNotifications.paused = true;
                                popupHost.requestActivate();
                                replyField.forceActiveFocus();
                            }
                        }

                        ZButton {
                            variant: "secondary"
                            implicitHeight: Theme.dp(28)
                            visible: card.modelData.hasMarkRead ?? false
                            text: I18n.t("Đã đọc", "Mark read")
                            onClicked: PopupNotifications.markReadItem(card.itemKey)
                        }

                        Item { Layout.fillWidth: true }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.dp(6)
                        visible: card.replying

                        ZTextField {
                            id: replyField
                            Layout.fillWidth: true
                            placeholderText: card.modelData.replyPlaceholder ?? I18n.t("Nhập trả lời nhanh…", "Type a quick reply…")
                            Keys.onEscapePressed: {
                                popupHost.activeReplyKey = "";
                                PopupNotifications.paused = false;
                            }
                            onAccepted: {
                                if (text.trim().length > 0) {
                                    const msg = text;
                                    text = "";
                                    popupHost.activeReplyKey = "";
                                    PopupNotifications.paused = false;
                                    PopupNotifications.replyItem(card.itemKey, msg);
                                }
                            }
                        }

                        ZButton {
                            variant: "primary"
                            implicitHeight: Theme.dp(30)
                            text: I18n.t("Gửi", "Send")
                            onClicked: {
                                if (replyField.text.trim().length > 0) {
                                    const msg = replyField.text;
                                    replyField.text = "";
                                    popupHost.activeReplyKey = "";
                                    PopupNotifications.paused = false;
                                    PopupNotifications.replyItem(card.itemKey, msg);
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    visible: PopupNotifications.durationSeconds > 0 && !(card.modelData.urgent ?? false)
                    anchors.left: parent.left
                    anchors.bottom: parent.bottom
                    height: Theme.dp(2)
                    width: parent.width * (card.modelData.progress ?? 1.0)
                    color: card.platformAccent
                    Behavior on width {
                        enabled: !Theme.reducedMotion
                        NumberAnimation { duration: 120; easing.type: Easing.Linear }
                    }
                }
            }
        }
    }
}
