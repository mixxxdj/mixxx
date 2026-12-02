import "." as Skin
import Muxxx 1.0 as Muxxx
import Muxxx.Controls 1.0 as MuxxxControls
import QtQuick 2.12
import "Theme"

Item {
    id: root

    enum MouseStatus {
        Normal,
        Bending,
        Scratching
    }

    required property string group
    property bool splitStemTracks: false
    readonly property int activeWaveformType: Muxxx.Config.waveformType === Muxxx.WaveformDisplay.Type.Simple || Muxxx.Config.waveformType === Muxxx.WaveformDisplay.Type.Filtered || Muxxx.Config.waveformType === Muxxx.WaveformDisplay.Type.HSV || Muxxx.Config.waveformType === Muxxx.WaveformDisplay.Type.RGB || Muxxx.Config.waveformType === Muxxx.WaveformDisplay.Type.Stacked ? Muxxx.Config.waveformType : Muxxx.WaveformDisplay.Type.RGB
    // Renderer factories are created once by QmlWaveformDisplay. Keep track
    // of the type that was used for the scene-graph stack so a change from
    // the legacy preferences dialog can recreate that stack explicitly.
    property int renderedWaveformType: -1
    readonly property string zoomGroup: Muxxx.Config.waveformZoomSynchronization ? "[Channel1]" : group

    Connections {
        target: Muxxx.Config

        function onWaveformTypeChanged() {
            // Defer until activeWaveformType has been reevaluated, then
            // rebuild the renderer list on the scene-graph thread.
            Qt.callLater(function() {
                if (root.activeWaveformType === root.renderedWaveformType) {
                    return;
                }
                root.renderedWaveformType = root.activeWaveformType;
                waveformDisplay.refreshRenderers();
            });
        }

        function onWaveformDefaultZoomChanged() {
            if (zoomControl.group === root.group) {
                zoomControl.value = Muxxx.Config.waveformDefaultZoom;
            }
        }
    }

    MuxxxControls.WaveformDisplay {
        id: waveformDisplay

        anchors.fill: parent
        backgroundColor: "transparent"
        frameRate: Muxxx.Config.waveformFrameRate
        group: root.group
        options: Muxxx.Config.waveformOptions
        visible: Muxxx.Config.waveformEnabled
        zoom: zoomControl.value

        Behavior on zoom {
            SmoothedAnimation {
                duration: 500
                velocity: -1
            }
        }

        Muxxx.WaveformRendererEndOfTrack {
            color: '#ff8872'
            endOfTrackWarningTime: Muxxx.Config.waveformEndOfTrackWarningTime
        }
        Muxxx.WaveformRendererPreroll {
            color: '#ff8872'
        }
        Muxxx.WaveformRendererMarkRange {
            // Loop
            Muxxx.WaveformMarkRange {
                color: '#00b400'
                disabledColor: '#FFFFFF'
                disabledOpacity: 0.6
                enabledControl: "loop_enabled"
                endControl: "loop_end_position"
                opacity: 0.7
                startControl: "loop_start_position"
            }
            // Intro
            Muxxx.WaveformMarkRange {
                color: '#2c5c9a'
                durationTextColor: '#ffffff'
                durationTextLocation: 'after'
                endControl: "intro_end_position"
                opacity: 0.6
                startControl: "intro_start_position"
            }
            // Outro
            Muxxx.WaveformMarkRange {
                color: '#2c5c9a'
                durationTextColor: '#ffffff'
                durationTextLocation: 'before'
                endControl: "outro_end_position"
                opacity: 0.6
                startControl: "outro_start_position"
            }
        }
        Muxxx.WaveformRendererFiltered {
            axesColor: '#a1a1a1a1'
            enabled: root.activeWaveformType === Muxxx.WaveformDisplay.Type.Filtered
            gainAll: Muxxx.Config.waveformVisualGainAll
            gainHigh: Muxxx.Config.waveformVisualGainHigh
            gainLow: Muxxx.Config.waveformVisualGainLow
            gainMid: Muxxx.Config.waveformVisualGainMedium
            highColor: '#D5C2A2'
            lowColor: '#2154D7'
            midColor: '#97632D'
        }
        Muxxx.WaveformRendererFiltered {
            axesColor: '#a1a1a1a1'
            enabled: root.activeWaveformType === Muxxx.WaveformDisplay.Type.Stacked
            gainAll: Muxxx.Config.waveformVisualGainAll
            gainHigh: Muxxx.Config.waveformVisualGainHigh
            gainLow: Muxxx.Config.waveformVisualGainLow
            gainMid: Muxxx.Config.waveformVisualGainMedium
            highColor: '#D5C2A2'
            lowColor: '#2154D7'
            midColor: '#97632D'
            stacked: true
        }
        Muxxx.WaveformRendererSimple {
            axesColor: '#a1a1a1a1'
            color: '#D5C2A2'
            enabled: root.activeWaveformType === Muxxx.WaveformDisplay.Type.Simple
            gain: Muxxx.Config.waveformVisualGainAll
        }
        Muxxx.WaveformRendererHSV {
            axesColor: '#a1a1a1a1'
            color: '#D5C2A2'
            enabled: root.activeWaveformType === Muxxx.WaveformDisplay.Type.HSV
            gainAll: Muxxx.Config.waveformVisualGainAll
            gainHigh: Muxxx.Config.waveformVisualGainHigh
            gainLow: Muxxx.Config.waveformVisualGainLow
            gainMid: Muxxx.Config.waveformVisualGainMedium
        }
        Muxxx.WaveformRendererRGB {
            axesColor: '#a1a1a1a1'
            enabled: root.activeWaveformType === Muxxx.WaveformDisplay.Type.RGB
            gainAll: Muxxx.Config.waveformVisualGainAll
            gainHigh: Muxxx.Config.waveformVisualGainHigh
            gainLow: Muxxx.Config.waveformVisualGainLow
            gainMid: Muxxx.Config.waveformVisualGainMedium
            highColor: '#D5C2A2'
            lowColor: '#2154D7'
            midColor: '#97632D'
        }
        Muxxx.WaveformRendererStem {
            gainAll: root.splitStemTracks ? 2.0 : 1.0
            opacity: Muxxx.Config.waveformStemOpacity
            outlineOpacity: Muxxx.Config.waveformStemOutlineOpacity
            reorderOnChange: Muxxx.Config.waveformStemReorderOnChange
            splitStemTracks: root.splitStemTracks || Muxxx.Config.waveformStemSplitTracks
        }
        Muxxx.WaveformRendererBeat {
            color: Qt.rgba(161 / 255, 161 / 255, 161 / 255, Muxxx.Config.waveformBeatGridAlpha / 100)
        }
        Muxxx.WaveformRendererMark {
            playMarkerBackground: '#D9D9D9'
            playMarkerColor: '#D9D9D9'
            playMarkerPosition: Muxxx.Config.waveformPlayMarkerPosition
            untilMark.align: Muxxx.Config.waveformUntilMarkAlign === 0 ? Qt.AlignTop : Muxxx.Config.waveformUntilMarkAlign === 2 ? Qt.AlignBottom : Qt.AlignVCenter
            untilMark.showBeats: Muxxx.Config.waveformUntilMarkShowBeats
            untilMark.showTime: Muxxx.Config.waveformUntilMarkShowTime
            untilMark.textHeightLimit: Muxxx.Config.waveformUntilMarkTextHeightLimit
            untilMark.textSize: Muxxx.Config.waveformUntilMarkTextPointSize

            defaultMark: Muxxx.WaveformMark {
                align: "bottom|right"
                color: "#00d9ff"
                endIcon: Qt.resolvedUrl("images/jump_%1.svg")
                text: " %1 "
                textColor: "#1a1a1a"
            }

            Muxxx.WaveformMark {
                align: 'top|right'
                color: 'red'
                control: "cue_point"
                text: 'CUE'
                textColor: '#1a1a1a'
            }
            Muxxx.WaveformMark {
                align: 'top|left'
                color: 'green'
                control: "loop_start_position"
                text: '↻'
                textColor: '#FFFFFF'
            }
            Muxxx.WaveformMark {
                align: 'bottom|right'
                color: 'green'
                control: "loop_end_position"
                textColor: '#FFFFFF'
            }
            Muxxx.WaveformMark {
                align: 'top|right'
                color: 'blue'
                control: "intro_start_position"
                text: '◢'
                textColor: '#FFFFFF'
            }
            Muxxx.WaveformMark {
                align: 'top|left'
                color: 'blue'
                control: "intro_end_position"
                text: '◢'
                textColor: '#FFFFFF'
            }
            Muxxx.WaveformMark {
                align: 'top|right'
                color: 'blue'
                control: "outro_start_position"
                text: '◣'
                textColor: '#FFFFFF'
            }
            Muxxx.WaveformMark {
                align: 'top|left'
                color: 'blue'
                control: "outro_end_position"
                text: '◣'
                textColor: '#FFFFFF'
            }
        }
    }
    Muxxx.ControlProxy {
        id: scratchPositionEnableControl

        group: root.group
        key: "scratch_position_enable"
    }
    Muxxx.ControlProxy {
        id: scratchPositionControl

        group: root.group
        key: "scratch_position"
    }
    Muxxx.ControlProxy {
        id: wheelControl

        group: root.group
        key: "wheel"
    }
    Muxxx.ControlProxy {
        id: rateRatioControl

        group: root.group
        key: "rate_ratio"
    }
    Muxxx.ControlProxy {
        id: zoomControl

        group: root.zoomGroup
        key: "waveform_zoom"

        Component.onCompleted: {
            if (group == root.group) {
                value = Muxxx.Config.waveformDefaultZoom
            }
        }
    }
    MouseArea {
        property point mouseAnchor: Qt.point(0, 0)
        property int mouseStatus: WaveformDisplay.MouseStatus.Normal

        acceptedButtons: Qt.LeftButton | Qt.RightButton
        anchors.fill: parent

        onDoubleClicked: {
            if (mouse.button == Qt.RightButton) {
                root.splitStemTracks = !root.splitStemTracks;
            }
        }
        onPositionChanged: {
            const diff = mouse.x - mouseAnchor.x;
            switch (mouseStatus) {
            case WaveformDisplay.MouseStatus.Bending:
                {
                    // Start at the middle of [0.0, 1.0], and emit values based on how far
                    // the mouse has traveled horizontally. Note, for legacy (MIDI) reasons,
                    // this is tuned to 127.
                    const v = 0.5 + (diff / root.width);
                    // clamp to [0.0, 1.0]
                    wheelControl.parameter = Math.max(Math.min(v, 1), 0);
                    break;
                }
                ;
            case WaveformDisplay.MouseStatus.Scratching:
                scratchPositionControl.value = -mouse.x * waveformDisplay.audioSamplePerPixel * 2;
                break;
            }
        }
        onPressed: {
            mouseAnchor = Qt.point(mouse.x, mouse.y);
            if (mouse.button == Qt.LeftButton) {
                if (mouseStatus == WaveformDisplay.MouseStatus.Bending)
                    wheelControl.parameter = 0.5;

                mouseStatus = WaveformDisplay.MouseStatus.Scratching;
                scratchPositionControl.value = -mouse.x * waveformDisplay.audioSamplePerPixel * 2;
                scratchPositionEnableControl.value = 1;
            } else {
                if (mouseStatus == WaveformDisplay.MouseStatus.Scratching)
                    scratchPositionEnableControl.value = 0;

                wheelControl.parameter = 0.5;
                mouseStatus = WaveformDisplay.MouseStatus.Bending;
            }
        }
        onReleased: {
            switch (mouseStatus) {
            case WaveformDisplay.MouseStatus.Bending:
                wheelControl.parameter = 0.5;
                break;
            case WaveformDisplay.MouseStatus.Scratching:
                scratchPositionEnableControl.value = 0;
                scratchPositionControl.value = 0;
                break;
            }
            mouseStatus = WaveformDisplay.MouseStatus.Normal;
        }
        onWheel: mouse => {
            if (mouse.angleDelta.y < 0 && zoomControl.value > 1) {
                zoomControl.value -= 1;
            } else if (mouse.angleDelta.y > 0 && zoomControl.value < 10.0) {
                zoomControl.value += 1;
            }
        }
    }
}
