// Knop "Intro overslaan" (4.25), rechtsonder boven MPC-HC zolang de intro speelt.
// Bedienen: A op de controller, OK of Enter, of klikken (zie MpcPlayer::handleButton en HomeBridge::keyEvent).
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window

Window {
    id: introWindow

    readonly property real unit: Screen.height / 100
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus
    color: "transparent"
    x: Screen.virtualX + Screen.width - width - unit * 6
    y: Screen.virtualY + Screen.height - height - unit * 14
    width: pill.width
    height: pill.height
    visible: introSkip.showButton

    Rectangle {
        id: pill
        width: row.width + introWindow.unit * 5
        height: introWindow.unit * 7
        radius: introWindow.unit
        color: mouse.containsMouse ? "#ffffffff" : "#eee8eaed"

        Row {
            id: row
            anchors.centerIn: parent
            spacing: introWindow.unit * 1.5
            Text {
                textFormat: Text.PlainText
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Intro overslaan")
                font.pixelSize: introWindow.unit * 2.8
                font.weight: Font.DemiBold
                color: "#111318"
            }
            Text {
                textFormat: Text.PlainText
                anchors.verticalCenter: parent.verticalCenter
                text: gamepad.connectedCount > 0 ? "Ⓐ" : "OK"
                font.pixelSize: introWindow.unit * 2.4
                color: "#5a5f68"
            }
        }

        MouseArea {
            id: mouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: introSkip.skip()
        }
    }
}
