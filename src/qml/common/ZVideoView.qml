pragma ComponentBehavior: Bound
import QtQuick
import QtMultimedia
import Zalos

Item {
    id: root
    property int fillMode: VideoOutput.PreserveAspectFit
    readonly property bool useSoftware: ZaloClient.softwareRenderer || GraphicsInfo.api === GraphicsInfo.Software
    readonly property QtObject output: viewLoader.item
    readonly property VideoOutput hardwareOutput: viewLoader.item as VideoOutput
    readonly property ZSoftwareVideoItem softwareOutput: viewLoader.item as ZSoftwareVideoItem
    readonly property QtObject videoSink: root.hardwareOutput ? root.hardwareOutput.videoSink : root.softwareOutput ? root.softwareOutput.videoSink : null
    readonly property real contentX: metrics.contentX
    readonly property real contentY: metrics.contentY
    readonly property real contentWidth: metrics.contentWidth
    readonly property real contentHeight: metrics.contentHeight
    readonly property real videoWidth: metrics.videoWidth
    readonly property real videoHeight: metrics.videoHeight
    readonly property bool hasVideoRect: metrics.hasVideoRect

    ZVideoMetrics {
        id: metrics
        target: viewLoader.item
    }

    Loader {
        id: viewLoader
        anchors.fill: parent
        sourceComponent: root.useSoftware ? softwareComp : hardwareComp
    }

    Component {
        id: hardwareComp
        VideoOutput {
            fillMode: root.fillMode
        }
    }

    Component {
        id: softwareComp
        ZSoftwareVideoItem {
            fillMode: root.fillMode
        }
    }
}
