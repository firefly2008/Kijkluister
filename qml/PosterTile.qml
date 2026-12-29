// Poster van een film of serie: afgeronde hoeken, titel eronder, balkje als je er al in kijkt.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

Item {
    id: tile

    required property var modelData
    required property int index
    property bool selected: false
    property real unit: 10
    property color ground: "#14161c"
    property real progress: -1             // 0..1, -1 = geen balkje
    property string badge: ""              // "✓" of "2 nieuw", rechtsboven
    property string note: ""               // regel onder de titel, bijvoorbeeld de streamingdiensten
    property bool wide: false              // liggend vlak, voor titels zonder poster
    readonly property real ratio: wide ? 0.56 : 1.5
    readonly property bool more: modelData.more === true     // laatste tegel van een rij: alles bekijken
    signal activated()
    signal hovered()
    signal menuRequested()                 // rechtermuisknop of lang indrukken

    implicitWidth: unit * (wide ? 28 : 16)
    implicitHeight: frame.y + frame.height + unit + titleMetrics.height * 2
    z: selected ? 2 : 0
    Accessible.role: Accessible.Button
    Accessible.name: modelData.title || ""

    FontMetrics { id: titleMetrics; font: label.font }

    Item {
        id: frame
        x: tile.unit
        y: tile.unit
        width: tile.width - tile.unit * 2
        height: width * tile.ratio
        scale: tile.selected ? 1 + Math.min(0.07, 1.6 * tile.unit / height) : 1   // grote vlakken niet over hun rand
        Behavior on scale { NumberAnimation { duration: 130; easing.type: Easing.OutCubic } }

        RoundedImage {
            id: poster
            anchors.fill: parent
            radius: tile.unit * 1.2
            ground: tile.ground
            source: tile.modelData.poster || ""
            empty: tile.more ? "#24ffffff" : Qt.hsla(((tile.modelData.title || "?").length * 41 % 360) / 360, 0.3, 0.24, 1)
        }
        // Nog geen poster: titel in het vlak
        Text {
            textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
            anchors.centerIn: parent
            width: parent.width * 0.85
            visible: !poster.ready
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: tile.wide ? 3 : 6
            elide: Text.ElideRight
            color: "white"
            font.pixelSize: (tile.unit * 2.1) * appModel.fontScale
            font.weight: Font.DemiBold
            text: tile.modelData.title || ""
        }
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: tile.unit
            visible: tile.progress >= 0
            height: tile.unit * 0.6
            radius: height / 2
            color: "#99000000"
            Rectangle {
                width: parent.width * Math.max(0.04, Math.min(1, tile.progress))
                height: parent.height
                radius: height / 2
                color: "white"
            }
        }
        Rectangle {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: tile.unit * 0.8
            visible: tile.badge !== ""
            height: badgeText.height + tile.unit * 0.8
            width: Math.max(height, badgeText.width + tile.unit * 1.6)
            radius: height / 2
            color: tile.badge === "✓" ? "#d01d6f42" : "#e6c8391f"
            Text {
                id: badgeText
                textFormat: Text.PlainText
                anchors.centerIn: parent
                color: "white"
                font.pixelSize: (tile.unit * 1.6) * appModel.fontScale
                font.weight: Font.Bold
                text: tile.badge
            }
        }
        Rectangle {
            anchors.fill: parent
            anchors.margins: -border.width
            visible: tile.selected
            radius: tile.unit * 1.2 + border.width
            color: "transparent"
            border.width: Math.max(2, tile.unit * 0.4)
            border.color: "white"
        }
    }
    Text {
        id: label
        textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
        x: frame.x
        y: frame.y + frame.height + tile.unit * 1.2
        width: frame.width
        visible: !tile.more
        wrapMode: Text.Wrap
        maximumLineCount: tile.note !== "" ? 1 : 2
        elide: Text.ElideRight
        color: tile.selected ? "white" : "#c8ccd3"
        font.pixelSize: (tile.unit * 1.8) * appModel.fontScale
        font.weight: Font.DemiBold
        // caption: de titel staat al in het vlak (kanaal zonder poster)
        text: tile.modelData.caption !== undefined ? tile.modelData.caption : (tile.modelData.title || "") + (tile.modelData.year ? " (" + tile.modelData.year + ")" : "")
    }

    Text {
        textFormat: Text.PlainText
        anchors.top: label.bottom
        x: frame.x
        width: frame.width
        visible: tile.note !== ""
        elide: Text.ElideRight
        color: tile.selected ? "#e8eaed" : "#9aa0a8"
        font.pixelSize: (tile.unit * 1.6) * appModel.fontScale
        text: tile.note
    }

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onEntered: tile.hovered()
        onClicked: (mouse) => { if (mouse.button === Qt.RightButton) tile.menuRequested(); else tile.activated() }
        onPressAndHold: tile.menuRequested()
    }
}
