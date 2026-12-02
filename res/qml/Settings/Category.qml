import QtQuick
import Muxxx 1.0 as Muxxx

Muxxx.SettingGroup {
    id: root

    property int selectedIndex: 0
    property list<string> tabs: []

    signal deactivated
}
