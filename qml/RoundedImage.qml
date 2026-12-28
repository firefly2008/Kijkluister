// Plaatje met ronde hoeken. De hoeken worden afgedekt met de kleur van de ondergrond: dat kost niets,
// terwijl een masker per poster een oude pc bij grote lijsten laat haperen.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

Item {
    id: rounded

    property alias source: picture.source
    property alias picture: picture
    property real radius: width * 0.08
    property color ground: "#14161c"       // moet een dekkende kleur zijn, gelijk aan wat eronder ligt
    property color empty: "#22252b"        // vlak zolang er geen plaatje is
    readonly property bool ready: picture.status === Image.Ready

    Rectangle { anchors.fill: parent; radius: rounded.radius; color: rounded.empty }
    Image {
        id: picture
        anchors.fill: parent
        sourceSize.width: 400
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
    }
    Rectangle {
        readonly property real edge: Math.ceil(rounded.radius * 0.5)
        anchors.fill: parent
        anchors.margins: -edge
        visible: rounded.ready
        radius: rounded.radius + edge
        color: "transparent"
        border.width: edge
        border.color: rounded.ground
    }
}
