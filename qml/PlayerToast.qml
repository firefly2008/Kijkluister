// Korte melding rechtsboven boven MPC-HC (4.26): de snelheid van een opname, bijvoorbeeld "1,25×".
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window

Window {
    id: toastWindow

    readonly property real unit: Screen.height / 100
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus | Qt.WindowTransparentForInput
    color: "transparent"
    x: Screen.virtualX + Screen.width - width - unit * 6
    y: Screen.virtualY + unit * 6
    width: label.implicitWidth + unit * 6
    height: unit * 7
    visible: hideTimer.running

    Connections {
        target: mpc
        function onSpeedChanged(text) { label.text = qsTr("Snelheid %1").arg(text); hideTimer.restart() }
    }
    Timer { id: hideTimer; interval: 2500 }

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: "#d9111318"
        Text {
            id: label
            anchors.centerIn: parent
            textFormat: Text.PlainText
            color: "white"
            font.pixelSize: toastWindow.unit * 2.8
            font.weight: Font.DemiBold
        }
    }
}
