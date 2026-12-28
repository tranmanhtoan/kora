pragma ComponentBehavior: Bound
import QtQuick
import Zalos

Rectangle {
    id: root
    property string picture: ""
    property string name: ""
    property color ringColor: Theme.zaloBlue
    property int size: Theme.dp(72)

    implicitWidth: root.size
    implicitHeight: root.size
    radius: root.size / 2
    color: face.status === Image.Ready ? Theme.clearColor : root.ringColor

    ZText {
        anchors.centerIn: parent
        visible: face.status !== Image.Ready
        text: TextUtils.avatarInitials(root.name)
        color: Theme.textOnColor
        font.pixelSize: root.size > Theme.dp(40) ? Theme.fontHeadline : Theme.fontSmall
        font.weight: Font.DemiBold
    }

    Image {
        id: face
        anchors.fill: parent
        source: root.picture
        sourceSize.width: Math.ceil(root.size * Screen.devicePixelRatio)
        sourceSize.height: Math.ceil(root.size * Screen.devicePixelRatio)
        mipmap: true
    }
}
