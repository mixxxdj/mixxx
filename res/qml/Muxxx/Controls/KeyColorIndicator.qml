import QtQuick
import Muxxx 1.0 as Muxxx

Item {
    id: root

    required property string group
    required property color fallbackColor

    implicitWidth: 4
    implicitHeight: 20

    Muxxx.ControlProxy {
        id: keyProxy

        group: root.group
        key: "key"
    }

    Muxxx.ControlProxy {
        id: visualKeyDistanceProxy

        group: root.group
        key: "visual_key_distance"
    }

    function colorForKey(key) {
        const openKeyNumber = Muxxx.KeyUtils.keyToOpenKeyNumber(key);
        const palette = Muxxx.Config.keyColorPalette;
        if (openKeyNumber <= 0 || !palette || palette.length < openKeyNumber) {
            return root.fallbackColor;
        }
        return palette[openKeyNumber - 1];
    }

    readonly property real keyDistance: visualKeyDistanceProxy.value
    readonly property real splitPoint: Math.max(0, Math.min(1, keyDistance < 0 ? keyDistance + 1 : keyDistance))
    readonly property color stripTopColor: keyDistance < 0 ? colorForKey(keyProxy.value) : colorForKey(Muxxx.KeyUtils.scaleKeySteps(keyProxy.value, 1))
    readonly property color stripBottomColor: keyDistance < 0 ? colorForKey(Muxxx.KeyUtils.scaleKeySteps(keyProxy.value, -1)) : colorForKey(keyProxy.value)

    Rectangle {
        anchors.fill: parent

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: parent.height * root.splitPoint
            color: root.stripTopColor
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: parent.height - parent.height * root.splitPoint
            color: root.stripBottomColor
        }
    }
}
