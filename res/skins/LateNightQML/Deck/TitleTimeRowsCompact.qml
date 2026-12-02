pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Muxxx 1.0 as Muxxx
import "../LateNightTheme"

Item {
    id: root

    readonly property Muxxx.Track currentTrack: deckPlayer?.currentTrack
    readonly property Muxxx.Player deckPlayer: Muxxx.PlayerManager.getPlayer(root.group)
    readonly property color deckTextColor: secondaryDeck ? LateNightTheme.secondaryDeckTextColor : LateNightTheme.primaryDeckTextColor
    required property string group
    readonly property bool isLoaded: deckPlayer?.isLoaded ?? false
    readonly property bool secondaryDeck: root.group === "[Channel3]" || root.group === "[Channel4]"
    readonly property var trackColor: currentTrack?.color

    implicitHeight: 46

    Muxxx.ControlProxy {
        id: durationProxy

        group: root.group
        key: "duration"
    }
    Muxxx.ControlProxy {
        id: playpositionProxy

        group: root.group
        key: "playposition"
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 22
            spacing: 6

            Text {
                Layout.fillWidth: true
                color: root.deckTextColor
                elide: Text.ElideRight
                font.family: "Open Sans"
                font.pixelSize: 16
                text: root.isLoaded ? (root.currentTrack?.title || qsTr("Unknown Title")) : ""
                verticalAlignment: Text.AlignVCenter
            }
            Text {
                Layout.preferredWidth: 62
                color: LateNightTheme.deckTimeTextColor
                font.family: "Open Sans"
                font.pixelSize: 13
                horizontalAlignment: Text.AlignRight
                text: root.isLoaded
                        ? Muxxx.DurationFormatter.format(
                                  durationProxy.value * playpositionProxy.value,
                                  Muxxx.DurationFormatter.Mode.TraditionalCoarse)
                        : ""
                verticalAlignment: Text.AlignVCenter
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 2
            color: root.isLoaded && root.trackColor?.valid ? root.trackColor : LateNightTheme.deckPanelColor
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 22
            spacing: 6

            Text {
                Layout.fillWidth: true
                color: root.deckTextColor
                elide: Text.ElideRight
                font.family: "Open Sans"
                font.pixelSize: 15
                text: root.isLoaded ? (root.currentTrack?.artist || qsTr("Unknown Artist")) : ""
                verticalAlignment: Text.AlignVCenter
            }
            Text {
                Layout.preferredWidth: 62
                color: LateNightTheme.deckTimeTextColor
                font.family: "Open Sans"
                font.pixelSize: 12
                horizontalAlignment: Text.AlignRight
                text: root.isLoaded
                        ? Muxxx.DurationFormatter.format(
                                  durationProxy.value,
                                  Muxxx.DurationFormatter.Mode.TraditionalCoarse)
                        : ""
                verticalAlignment: Text.AlignVCenter
            }
        }
    }
}
