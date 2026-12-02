pragma Singleton
import QtQuick
import Muxxx 1.0 as Muxxx
import "ColorSchemes"

QtObject {
    readonly property string configScheme: Muxxx.Config.configScheme
    readonly property QtObject activeScheme: String(configScheme).toLowerCase() === "classic"
            ? classicScheme
            : paleMoonScheme

    readonly property color accentColor: activeScheme.accentColor
    readonly property string displayName: activeScheme.displayName
    readonly property string name: activeScheme.name

    readonly property QtObject paleMoonScheme: PaleMoon {}
    readonly property QtObject classicScheme: Classic {}
}
