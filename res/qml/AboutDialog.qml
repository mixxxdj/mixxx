import Muxxx 1.0 as Muxxx
import QtQuick.Dialogs

MessageDialog {
    buttons: MessageDialog.Ok
    informativeText: qsTr("%1\n%2").arg(Muxxx.Application.platform).arg("https://mixxx.org")
    text: qsTr("%1 %2").arg(Muxxx.Application.applicationName).arg(Muxxx.Application.version)
    title: qsTr("About %1").arg(Muxxx.Application.applicationName)
}
