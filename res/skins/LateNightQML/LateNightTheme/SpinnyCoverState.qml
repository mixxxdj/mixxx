pragma Singleton

import QtQml
import QtQuick
import Muxxx 1.0 as Muxxx

Item {
    visible: false

    readonly property bool showSpinnyOrCover: (showSpinniesProxy.value > 0 || showCoverArtProxy.value > 0)
            && (!showSpinnyOrCoverProxy.initialized || showSpinnyOrCoverProxy.value > 0)
    readonly property bool showSmallSpinnyOrCover: showSpinnyOrCover
            && (!showSmallSpinnyOrCoverProxy.initialized
                    ? selectBigSpinnyProxy.value <= 0
                    : showSmallSpinnyOrCoverProxy.value > 0)
    readonly property bool showBigSpinnyOrCover: showSpinnyOrCover
            && (!showBigSpinnyOrCoverProxy.initialized
                    ? selectBigSpinnyProxy.value > 0
                    : showBigSpinnyOrCoverProxy.value > 0)
    readonly property bool showCover: showSpinnyOrCover && showCoverArtProxy.value > 0
    readonly property bool showSpinny: showSpinnyOrCover && showSpinniesProxy.value > 0

    Muxxx.ControlProxy {
        id: showSpinniesProxy

        group: "[Skin]"
        key: "show_spinnies"
    }
    Muxxx.ControlProxy {
        id: showCoverArtProxy

        group: "[Skin]"
        key: "show_coverart"
    }
    Muxxx.ControlProxy {
        id: selectBigSpinnyProxy

        group: "[Skin]"
        key: "select_big_spinny_or_cover"
    }
    Muxxx.ControlProxy {
        id: showSpinnyOrCoverProxy

        group: "[Skin]"
        key: "show_spinny_or_cover"
    }
    Muxxx.ControlProxy {
        id: showSmallSpinnyOrCoverProxy

        group: "[Skin]"
        key: "show_small_spinny_or_cover"
    }
    Muxxx.ControlProxy {
        id: showBigSpinnyOrCoverProxy

        group: "[Skin]"
        key: "show_big_spinny_or_cover"
    }
}
