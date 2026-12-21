// Volumebalk (4.23): verschijnt bij volume hoger/lager/dempen, op de startpagina, in elk onderdeel
// van Kijkluister en ook boven apps en websites (eigen zwevend venster, altijd bovenop, neemt geen focus).
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window

Window {
    id: osd

    readonly property real unit: Screen.height / 100
    property int level: 0
    property bool muted: false

    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus | Qt.WindowTransparentForInput
    color: "transparent"
    width: pill.width
    height: pill.height
    x: Screen.virtualX + (Screen.width - width) / 2
    y: Screen.virtualY + unit * 6
    visible: false

    function showLevel(newLevel, isMuted) {
        level = Math.max(0, Math.min(100, newLevel))
        muted = isMuted
        visible = true
        raise()
        hideTimer.restart()
        console.info("Volume OSD shown", level, muted)
    }

    Connections {
        target: homeBridge
        function onVolumeChanged(newLevel, isMuted) { osd.showLevel(newLevel, isMuted) }
    }

    Timer { id: hideTimer; interval: 2200; onTriggered: osd.visible = false }

    Rectangle {
        id: pill
        width: osd.unit * 46
        height: osd.unit * 7.2
        radius: height / 2
        color: "#e616181d"
        border.color: "#55ffffff"
        border.width: 1

        Text {
            id: icon
            textFormat: Text.PlainText
            anchors.left: parent.left
            anchors.leftMargin: osd.unit * 2.6
            anchors.verticalCenter: parent.verticalCenter
            font.family: "Segoe MDL2 Assets"
            font.pixelSize: osd.unit * 3.2
            color: "white"
            // Luidspreker: gedempt, zacht, middel, hard
            text: osd.muted || osd.level === 0 ? "\uE74F" : osd.level < 34 ? "\uE993" : osd.level < 67 ? "\uE994" : "\uE995"
        }

        Rectangle {
            id: track
            anchors.left: icon.right
            anchors.leftMargin: osd.unit * 2
            anchors.right: value.left
            anchors.rightMargin: osd.unit * 2
            anchors.verticalCenter: parent.verticalCenter
            height: osd.unit * 1.1
            radius: height / 2
            color: "#40ffffff"
            Rectangle {
                width: parent.width * osd.level / 100
                height: parent.height
                radius: parent.radius
                color: osd.muted ? "#80ffffff" : "#4f9dff"
                Behavior on width { NumberAnimation { duration: 120 } }
            }
        }

        Text {
            id: value
            textFormat: Text.PlainText
            anchors.right: parent.right
            anchors.rightMargin: osd.unit * 2.6
            anchors.verticalCenter: parent.verticalCenter
            width: osd.unit * 6
            horizontalAlignment: Text.AlignRight
            font.pixelSize: osd.unit * 2.8
            font.weight: Font.DemiBold
            color: "white"
            text: osd.muted ? qsTr("Uit") : osd.level
        }
    }
}
