// Tegel van een app, zender of dienst in de thema's: een rond pictogram met de naam eronder (Google TV) of een
// brede afgeronde tegel met alleen het logo, waarvan de naam pas verschijnt als je erop staat (Apple TV).
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Effects

Item {
    id: tile

    required property int index
    required property string name
    required property string iconSource
    required property color accent
    property bool round: false
    property bool selected: false
    property real unit: 10
    property bool badge: false             // rood bolletje: er wordt opgenomen of er staat iets gepland
    property bool dragging: false
    readonly property bool isGlyph: iconSource.startsWith("glyph:")
    // Heeft het logo een eigen effen vlak, dan krijgt de tegel die kleur
    readonly property string plate: isGlyph || iconSource === "" ? "" : artColor.plateOf(iconSource)
    readonly property real nameHeight: unit * 4.4
    signal activated()
    signal menuRequested()
    signal hovered()
    signal dragMoved(real x, real y)

    z: dragging ? 3 : selected ? 2 : 0

    // Schaduw onder de gekozen tegel
    SoftShadow {
        anchors.fill: card
        visible: tile.selected
        scale: card.scale
        radius: card.radius
        blur: tile.unit * 3.2
        offsetY: tile.unit * 1.2
    }
    // Google TV: lichte ring met een randje lucht
    Rectangle {
        visible: tile.round && tile.selected
        anchors.fill: card
        anchors.margins: -tile.unit * 0.7
        radius: width / 2
        scale: card.scale
        color: "transparent"
        border.width: tile.unit * 0.35
        border.color: "#e8eaed"
    }
    Rectangle {
        id: card
        readonly property real room: tile.height - tile.nameHeight
        height: tile.round ? Math.min(room, tile.width) - tile.unit * 2.4 : width * 0.58
        width: tile.round ? height : Math.min(tile.width - tile.unit * 3.4, room / 0.58)
        anchors.horizontalCenter: parent.horizontalCenter
        y: (room - height) / 2
        radius: tile.round ? height / 2 : height * 0.17
        color: tile.plate !== "" ? tile.plate : tile.accent
        scale: tile.dragging ? 1.2 : tile.selected ? (tile.round ? 1.1 : 1.13) : 1
        opacity: tile.dragging ? 0.85 : 1
        Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

        // Licht van boven
        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            visible: tile.plate === ""
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#26ffffff" }
                GradientStop { position: 0.7; color: "#00ffffff" }
            }
        }
        Text {
            textFormat: Text.PlainText
            anchors.centerIn: parent
            visible: tile.isGlyph || tile.iconSource === "" || icon.status === Image.Error
            color: "white"
            font.family: tile.isGlyph ? "Segoe MDL2 Assets" : Qt.application.font.family
            font.pixelSize: card.height * (tile.isGlyph ? 0.44 : 0.5)
            font.weight: tile.isGlyph ? Font.Normal : Font.Bold
            text: tile.isGlyph ? tile.iconSource.substring(6) : tile.name.charAt(0).toUpperCase()
        }
        Image {
            id: icon
            anchors.centerIn: parent
            height: card.height * (tile.round ? (tile.plate !== "" ? 0.7 : 0.58) : (tile.plate !== "" ? 0.84 : 0.62))
            width: tile.round ? height : card.width * 0.78
            source: tile.isGlyph ? "" : tile.iconSource
            sourceSize: Qt.size(256, 256)
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            smooth: true
            mipmap: true
        }
        Rectangle {
            visible: tile.badge
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: card.height * 0.08
            width: card.height * 0.16
            height: width
            radius: width / 2
            color: "#e53935"
            border.color: "white"
            border.width: Math.max(1, width * 0.12)
        }
    }

    Text {
        textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: tile.unit * (tile.round ? 1 : 0.2)
        width: parent.width - tile.unit * 0.6
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
        opacity: tile.round || tile.selected ? 1 : 0
        color: tile.selected ? "white" : "#c4c7cc"
        font.pixelSize: tile.unit * (tile.round ? 1.9 : 2.2) * appModel.fontScale
        font.weight: tile.selected ? Font.DemiBold : Font.Normal
        text: tile.name
        Behavior on opacity { NumberAnimation { duration: 120 } }
    }

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        preventStealing: tile.dragging
        onEntered: tile.hovered()
        onClicked: (mouse) => {
            if (mouse.wasHeld) return
            if (mouse.button === Qt.RightButton) tile.menuRequested()
            else tile.activated()
        }
        onPressAndHold: (mouse) => { if (mouse.button === Qt.LeftButton) tile.dragging = true }
        onPositionChanged: (mouse) => { if (tile.dragging) tile.dragMoved(mouse.x, mouse.y) }
        onReleased: tile.dragging = false
        onCanceled: tile.dragging = false
    }
}
