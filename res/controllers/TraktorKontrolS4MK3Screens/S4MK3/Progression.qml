/*
This module is used to draw an overlay on the waveform overview in order to highlight better the playback progression.
As the native Muxxx QML component involves, this component might become redundant and should be replaces with native modules.
*/
import QtQuick 2.15
import QtQuick.Window 2.15

import Muxxx 1.0 as Muxxx
import Muxxx.Controls 1.0 as MuxxxControls

Item {
    id: root

    required property string group

    property real windowWidth: Window.width

    Muxxx.ControlProxy {
        id: trackLoaded
        group: root.group
        key: "track_loaded"
    }

    Muxxx.ControlProxy {
        id: playposition
        group: root.group
        key: "playposition"
    }

    width: Math.round(playposition.value * (320 - 12))
    visible: trackLoaded.value
    clip: true

    Rectangle {
        anchors.fill: parent
        anchors.leftMargin: -border.width
        anchors.topMargin: -border.width
        anchors.bottomMargin: -border.width
        border.width: 2
        border.color:"black"
        color: Qt.rgba(0.39, 0.80, 0.96, 0.3)
    }
}
