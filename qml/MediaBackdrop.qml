// Achtergrond van Films en Series: groot beeld bovenaan dat overloopt in een effen kleur uit dat beeld.
// Onder pictureHeight is alles effen "ambient"; RoundedImage rekent daarop.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

Item {
    id: art

    property string source: ""             // breed beeld
    property string poster: ""             // staat rechts zolang er geen breed beeld is
    property real pictureHeight: height * 0.46
    property real offset: 0                // meeschuiven met de pagina
    property color ambient: "#14161c"
    property color accent: "#aab4ff"
    Behavior on ambient { ColorAnimation { duration: 350 } }
    Behavior on accent { ColorAnimation { duration: 350 } }

    // Bij snel bladeren niet elk plaatje ophalen
    readonly property string wanted: source + "\n" + poster
    onWantedChanged: settle.restart()
    Component.onCompleted: settle.triggered()
    Timer {
        id: settle
        interval: 180
        onTriggered: {
            wide.source = art.source
            tall.source = art.source === "" ? art.poster : ""
            if (wide.source == "" && tall.source == "") art.neutral()
        }
    }
    function neutral() {
        ambient = "#14161c"
        accent = "#aab4ff"
    }
    function pickColor(picture) {
        const from = String(picture.source)
        picture.grabToImage((result) => {
            if (String(picture.source) !== from) return
            const found = artColor.of(result.image)
            if (!found.ambient) return
            art.ambient = found.ambient
            art.accent = found.accent
        }, Qt.size(40, 24))
    }

    Rectangle { anchors.fill: parent; color: art.ambient }
    Item {
        y: art.offset
        width: parent.width
        height: art.pictureHeight
        clip: true
        Item {
            anchors.fill: parent
            opacity: wide.status === Image.Ready ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 300 } }
            Image {
                id: wide
                // Bij 16:9 past niet alles: gezichten staan meestal in het bovenste deel
                width: parent.width
                height: Math.max(parent.height, width * 9 / 16)
                y: -(height - parent.height) * 0.25
                sourceSize.width: 1920
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                onStatusChanged: {
                    if (status === Image.Ready) art.pickColor(wide)
                    else if (status === Image.Error) tall.source = art.poster
                }
            }
        }
        Item {
            anchors.right: parent.right
            width: parent.width * 0.42
            height: parent.height
            opacity: tall.status === Image.Ready ? 0.8 : 0
            Behavior on opacity { NumberAnimation { duration: 300 } }
            Image {
                id: tall
                width: parent.width
                height: width * 1.5
                y: -(height - parent.height) * 0.2
                sourceSize.width: 400
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                onStatusChanged: {
                    if (status === Image.Ready) art.pickColor(tall)
                    else if (status === Image.Error) art.neutral()
                }
            }
            Rectangle {
                width: parent.width * 0.7
                height: parent.height
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: art.ambient }
                    GradientStop { position: 1; color: Qt.alpha(art.ambient, 0) }
                }
            }
        }
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: Qt.alpha(art.ambient, 0.94) }
                GradientStop { position: 0.32; color: Qt.alpha(art.ambient, 0.72) }
                GradientStop { position: 0.7; color: Qt.alpha(art.ambient, 0) }
            }
        }
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.alpha(art.ambient, 0.15) }
                GradientStop { position: 0.45; color: Qt.alpha(art.ambient, 0.2) }
                GradientStop { position: 0.97; color: art.ambient }
            }
        }
    }
}
