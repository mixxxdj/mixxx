import Muxxx 1.0 as Muxxx
import QtQuick

Item {
    id: root

    function focusSearch() {
        legacyLibrary.focusSearch();
    }

    Muxxx.LegacyLibraryItem {
        id: legacyLibrary

        anchors.fill: parent
    }
}
