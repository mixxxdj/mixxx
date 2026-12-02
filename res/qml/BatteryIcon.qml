import Muxxx 1.0 as Muxxx
import QtQuick

Image {
    id: root

    property url chargedSource
    property var chargingSources: []
    property var dischargingSources: []

    function batterySource() {
        if (!Muxxx.Battery.isBatteryAvailable) {
            return "";
        }

        const percentage = Math.max(0, Math.min(100, Muxxx.Battery.percentage));
        if (Muxxx.Battery.isCharging && percentage >= 99) {
            return chargedSource;
        }

        const sources = Muxxx.Battery.isCharging ? chargingSources : dischargingSources;
        if (sources.length === 0) {
            return "";
        }

        const level = Math.max(0, Math.min(sources.length - 1, Math.floor(percentage / (100 / sources.length))));
        return sources[level];
    }

    source: batterySource()
}
