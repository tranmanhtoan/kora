pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

Flickable {
    id: pendingSends
    objectName: "pendingSends"
    signal undoRequested(int batchId)

    implicitHeight: Math.min(pendingCol.implicitHeight, Theme.dp(220))
    contentWidth: width
    contentHeight: pendingCol.implicitHeight
    clip: true
    interactive: contentHeight > height
    boundsBehavior: Flickable.StopAtBounds

    ColumnLayout {
        id: pendingCol
        width: pendingSends.width
        spacing: Theme.dp(4)

        Repeater {
            model: ZaloClient.chatController.delay
            delegate: ColumnLayout {
                id: pendingRow
                objectName: "pendingSendRow"
                required property int batchId
                required property string convId
                required property string body
                required property string files
                required property string quote
                required property int secondsLeft
                required property bool waiting

                visible: pendingRow.convId === ZaloClient.currentConversationId
                Layout.alignment: Qt.AlignRight
                Layout.rightMargin: Theme.dp(16)
                Layout.topMargin: Theme.dp(4)
                spacing: Theme.dp(2)

                Rectangle {
                    Layout.alignment: Qt.AlignRight
                    implicitWidth: bubbleCol.implicitWidth + Theme.dp(20)
                    implicitHeight: bubbleCol.implicitHeight + Theme.dp(14)
                    radius: Theme.bubbleRadius
                    color: ThemeManager.chatBubbleMine
                    opacity: 0.6

                    ColumnLayout {
                        id: bubbleCol
                        anchors.centerIn: parent
                        spacing: Theme.dp(4)
                        readonly property real textLimit: pendingSends.width * 0.6

                        ZText {
                            Layout.maximumWidth: bubbleCol.textLimit
                            visible: pendingRow.quote !== ""
                            text: pendingRow.quote
                            elide: Text.ElideRight
                            maximumLineCount: 1
                            font.pixelSize: Theme.fontSmall
                            color: ThemeManager.secondaryTextColor
                        }

                        ZText {
                            objectName: "pendingSendBody"
                            Layout.maximumWidth: bubbleCol.textLimit
                            visible: pendingRow.body !== ""
                            text: pendingRow.body
                            wrapMode: Text.Wrap
                            elide: Text.ElideRight
                            maximumLineCount: 4
                        }

                        RowLayout {
                            visible: pendingRow.files !== ""
                            spacing: Theme.dp(6)

                            ZIcon { name: "clip"; size: 14; color: ThemeManager.secondaryTextColor }

                            ZText {
                                Layout.maximumWidth: bubbleCol.textLimit
                                text: pendingRow.files
                                elide: Text.ElideMiddle
                                font.pixelSize: Theme.fontSmall
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.alignment: Qt.AlignRight
                    spacing: Theme.dp(6)

                    ZIcon { name: "clock"; size: 12; color: ThemeManager.secondaryTextColor }

                    ZText {
                        text: (pendingRow.waiting ? I18n.t("Chờ kết nối", "Waiting for the connection")
                                                  : I18n.t("Đang gửi sau %1 giây", "Sending in %1 s").arg(pendingRow.secondsLeft))
                              + " ·"
                        font.pixelSize: Theme.fontSmall
                        color: ThemeManager.secondaryTextColor
                    }

                    ZText {
                        id: undoLink
                        objectName: "pendingSendUndo"
                        text: I18n.t("Hoàn tác", "Undo")
                        font.pixelSize: Theme.fontSmall
                        color: Theme.zaloBlue
                        Accessible.role: Accessible.Button
                        Accessible.name: undoLink.text
                        Accessible.onPressAction: pendingSends.undoRequested(pendingRow.batchId)

                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -Theme.dp(4)
                            cursorShape: Qt.PointingHandCursor
                            onClicked: pendingSends.undoRequested(pendingRow.batchId)
                        }
                    }
                }
            }
        }
    }
}
