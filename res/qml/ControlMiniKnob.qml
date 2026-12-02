import "." as Skin
import Muxxx 1.0 as Muxxx
import QtQuick 2.12

Skin.MiniKnob {
    id: root

    property alias group: control.group
    property alias key: control.key

    value: control.parameter
    onTurned: control.parameter = value

    Muxxx.ControlProxy {
        id: control
    }

    TapHandler {
        onDoubleTapped: control.reset()
    }
}
