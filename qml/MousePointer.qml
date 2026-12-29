// Grote aanwijzer voor de muisstand (4.30): een ring om de gewone muispijl, zodat je hem vanaf de bank terugvindt.
// Vensters van Kijkluister zelf boven de website; klikken gaan er dwars doorheen.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window

Item {
    id: pointer
    readonly property real unit: Screen.height / 100

    Window {
        flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus | Qt.WindowTransparentForInput
        color: "transparent"
        width: Math.round(pointer.unit * 5)
        height: width
        x: homeBridge.pointer.x - Math.round(width / 2)
        y: homeBridge.pointer.y - Math.round(height / 2)
        visible: homeBridge.pointerShown
        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            radius: width / 2
            color: "#403d6fb4"
            border.color: "white"
            border.width: Math.max(2, pointer.unit * 0.3)
        }
        Rectangle {
            anchors.centerIn: parent
            width: Math.max(4, Math.round(pointer.unit * 0.6))
            height: width
            radius: width / 2
            color: "white"
            border.color: "#3d6fb4"
            border.width: 1
        }
    }

    // Uitleg bij aan- en uitzetten
    Window {
        id: help
        flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus | Qt.WindowTransparentForInput
        color: "transparent"
        width: Math.min(Screen.width, Math.ceil(helpText.implicitWidth + pointer.unit * 6))
        height: Math.ceil(pointer.unit * 7)
        x: Screen.virtualX + Math.round((Screen.width - width) / 2)
        y: Screen.virtualY + Math.round(Screen.height - height - pointer.unit * 6)
        visible: helpTimer.running && homeBridge.external
        Rectangle {
            anchors.fill: parent
            radius: height / 2
            color: "#e616181d"
            border.color: "#66ffffff"
            border.width: 1
            Text {
                id: helpText
                anchors.centerIn: parent
                textFormat: Text.PlainText
                color: "white"
                font.pixelSize: pointer.unit * 2.4
            }
        }
    }
    Timer { id: helpTimer; interval: 5000 }
    Connections {
        target: homeBridge
        function onMouseToggled(on) {
            helpText.text = on ? qsTr("Muis aan: pijltjes bewegen, OK klikt. OK vasthouden zet hem uit.")
                               : qsTr("Muis uit: de pijltjes bedienen de website weer")
            helpTimer.restart()
        }
    }
}
