import QtQuick
import Muxxx 1.0 as Muxxx

Category {
    label: "Mixer & Effects"

    Muxxx.SettingParameter {
        label: "A green square"

        Rectangle {
            color: 'green'
            height: 20
            width: 20
        }
    }
}
