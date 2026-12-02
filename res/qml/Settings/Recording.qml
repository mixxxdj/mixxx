import QtQuick
import Muxxx 1.0 as Muxxx

Category {
    label: "Recording"

    Muxxx.SettingParameter {
        label: "A red square"

        Rectangle {
            color: 'red'
            height: 20
            width: 20
        }
    }
}
