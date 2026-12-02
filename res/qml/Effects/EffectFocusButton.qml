import ".." as Skin
import Muxxx 1.0 as Muxxx
import QtQuick
import "../Theme"

Skin.Button {
    id: root

    required property int effectNumber
    required property string effectUnitGroup
    readonly property bool focused: Math.round(focusedEffectControl.value) === effectNumber

    activeColor: Theme.effectColor
    highlight: focused
    text: "F"
    visible: showFocusControl.value > 0

    TapHandler {
        acceptedButtons: Qt.LeftButton

        onTapped: focusedEffectControl.value = root.focused ? 0 : root.effectNumber
    }
    TapHandler {
        acceptedButtons: Qt.RightButton

        onTapped: focusedEffectControl.value = 0
    }
    Muxxx.ControlProxy {
        id: focusedEffectControl

        group: root.effectUnitGroup
        key: "focused_effect"
    }
    Muxxx.ControlProxy {
        id: showFocusControl

        group: root.effectUnitGroup
        key: "show_focus"
    }
}
