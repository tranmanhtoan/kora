pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Zalos

ColumnLayout {
    id: previews
    required property list<var> sharedMedia
    required property list<var> sharedFiles
    required property list<var> sharedLinks
    readonly property int sharedMediaCount: previews.sharedMedia.length
    readonly property int sharedFilesCount: previews.sharedFiles.length
    readonly property int sharedLinksCount: previews.sharedLinks.length
    signal sectionRequested(string section)
    signal openViewerRequested(string msgId)
    spacing: Theme.dp(8)

    InfoSectionHeader {
        objectName: "infoSectionMedia"
        Layout.leftMargin: Theme.dp(12)
        Layout.rightMargin: Theme.dp(12)
        title: I18n.t("Ảnh/Video", "Photos/Videos")
        count: previews.sharedMediaCount
        onActivated: previews.sectionRequested("media")
    }
    GridLayout {
        visible: previews.sharedMediaCount > 0
        Layout.fillWidth: true
        Layout.leftMargin: Theme.dp(16)
        Layout.rightMargin: Theme.dp(16)
        columns: 4
        columnSpacing: 4
        rowSpacing: 4
        Repeater {
            model: Math.min(8, previews.sharedMediaCount)
            delegate: Item {
                id: mediaCell
                required property int index
                SharedMediaView {
                    id: mediaView
                    source: previews.sharedMedia[mediaCell.index] || ({})
                }
                Layout.fillWidth: true
                Layout.preferredHeight: width
                Rectangle {
                    anchors.fill: parent
                    radius: Theme.corner(4)
                    color: Theme.mediaPlaceholder
                    ZIcon {
                        objectName: "sharedMediaGlyph"
                        anchors.centerIn: parent
                        visible: (mediaThumb.status === Image.Error || mediaView.thumb === "") && !mediaView.isVideo
                        name: "image"
                        size: 20
                        color: ThemeManager.secondaryTextColor
                    }
                }
                Image {
                    id: mediaThumb
                    anchors.fill: parent
                    readonly property string directSource: mediaView.thumb !== "" ? TextUtils.readyImageUrl(MediaSource.toSource(mediaView.thumb), 160, 0) : ""
                    source: mediaThumb.directSource
                    asynchronous: !TextUtils.startsWith(mediaThumb.directSource, "image://ready/")
                    fillMode: Image.PreserveAspectCrop
                    sourceSize.width: 160
                    clip: true
                }
                ZIcon {
                    visible: mediaView.isVideo
                    anchors.centerIn: parent
                    name: "play"
                    size: 20
                    color: "#FFFFFF"
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: previews.openViewerRequested(mediaView.msgId)
                }
            }
        }
    }

    InfoSectionBand { Layout.topMargin: Theme.dp(4) }

    InfoSectionHeader {
        objectName: "infoSectionFiles"
        Layout.leftMargin: Theme.dp(12)
        Layout.rightMargin: Theme.dp(12)
        title: I18n.t("File", "Files")
        count: previews.sharedFilesCount
        onActivated: previews.sectionRequested("files")
    }
    Repeater {
        model: Math.min(3, previews.sharedFilesCount)
        delegate: ZText {
            id: fileLine
            required property int index
            SharedLinkView {
                id: fileView
                source: previews.sharedFiles[fileLine.index] || ({})
            }
            Layout.fillWidth: true
            Layout.leftMargin: Theme.dp(16)
            Layout.rightMargin: Theme.dp(16)
            text: fileView.title
            elide: Text.ElideMiddle
            font.pixelSize: Theme.fontSmall
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: ZaloClient.openFileMessage(fileView.url, fileView.title)
            }
        }
    }

    InfoSectionBand { Layout.topMargin: Theme.dp(4) }

    InfoSectionHeader {
        objectName: "infoSectionLinks"
        Layout.leftMargin: Theme.dp(12)
        Layout.rightMargin: Theme.dp(12)
        title: I18n.t("Link", "Links")
        count: previews.sharedLinksCount
        onActivated: previews.sectionRequested("links")
    }
    Repeater {
        model: Math.min(3, previews.sharedLinksCount)
        delegate: ZText {
            id: linkLine
            required property int index
            SharedLinkView {
                id: linkView
                source: previews.sharedLinks[linkLine.index] || ({})
            }
            Layout.fillWidth: true
            Layout.leftMargin: Theme.dp(16)
            Layout.rightMargin: Theme.dp(16)
            text: linkView.title
            elide: Text.ElideRight
            font.pixelSize: Theme.fontSmall
            color: Theme.linkColor
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: ZaloClient.openLink(linkView.url)
            }
        }
    }
}
