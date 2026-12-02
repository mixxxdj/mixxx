import QtQuick
import Muxxx 1.0 as Muxxx

Category {
    label: "Analyzer"

    Muxxx.SettingParameter {
        label: "A grey square"

        Rectangle {
            color: 'grey'
            height: 20
            width: 20
        }
    }
}
