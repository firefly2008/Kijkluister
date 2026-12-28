// Ronde knop van melkglas met een pictogram (Films en Series); zonder tekst een cirkel.
// Zelfde bediening als FocusButton: Enter of A = klikken.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

Rectangle {
    id: button

    property string text
    property string icon                   // teken uit Segoe MDL2 Assets
    property real unit: 10
    property bool checked: false           // gekozen optie in een rij keuzeknoppen
    property bool primary: false           // de belangrijkste knop: gevuld met de accentkleur
    property color accent: "#aab4ff"
    readonly property bool filled: activeFocus || primary || checked
    readonly property color ink: filled ? "#111318" : "white"
    signal clicked()

    activeFocusOnTab: true
    height: unit * 6
    width: text === "" ? height : content.implicitWidth + unit * 5
    radius: height / 2
    color: activeFocus ? "white" : primary || checked ? accent : mouse.containsMouse ? "#40ffffff" : "#24ffffff"
    border.width: filled ? 0 : 1
    border.color: "#30ffffff"
    scale: activeFocus ? 1.05 : 1
    opacity: enabled ? 1 : 0.5
    Behavior on scale { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
    Accessible.role: Accessible.Button
    Accessible.name: text

    Row {
        id: content
        anchors.centerIn: parent
        spacing: button.unit * 1.2
        Text {
            textFormat: Text.PlainText
            anchors.verticalCenter: parent.verticalCenter
            visible: button.icon !== ""
            color: button.ink
            font.family: "Segoe MDL2 Assets"
            font.pixelSize: button.unit * 2.3
            text: button.icon
        }
        Text {
            textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
            anchors.verticalCenter: parent.verticalCenter
            visible: button.text !== ""
            color: button.ink
            font.pixelSize: (button.unit * 2.3) * appModel.fontScale
            font.weight: Font.DemiBold
            text: button.text
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        onClicked: {
            button.forceActiveFocus()
            button.clicked()
        }
    }

    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()
    Keys.onSpacePressed: clicked()
}
