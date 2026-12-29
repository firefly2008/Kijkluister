// Schermvullend beeld van een film of serie achter de startpagina (Google TV- en Apple TV-thema).
// Een nieuw beeld vloeit over in het vorige zodra het binnen is. calm: vervaagd en donkerder, achter rijen met tegels.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Effects

Item {
    id: art

    property string source: ""
    property string poster: ""             // zonder breed beeld: de poster, vervaagd
    property bool calm: false
    property bool wide: false              // Apple TV: beeld over de volle breedte, tekst links leesbaar houden
    property color ground: "#0b0c0f"
    property bool second: false
    readonly property string wanted: source !== "" ? source : poster
    readonly property bool ready: one.status === Image.Ready || two.status === Image.Ready
    readonly property bool soft: calm || (source === "" && poster !== "")

    Rectangle { anchors.fill: parent; color: art.ground }

    onWantedChanged: settle.restart()
    Component.onCompleted: settle.triggered()
    Timer {
        id: settle
        interval: 120
        onTriggered: {
            const front = art.second ? two : one, back = art.second ? one : two
            if (art.wanted === "" || String(front.source) === art.wanted) return
            back.source = art.wanted
            if (back.status === Image.Ready) art.second = !art.second
        }
    }
    function arrived(picture) {
        // Alleen wisselen als dit nog steeds het gevraagde beeld is
        if (String(picture.source) === wanted && (picture === two) !== second) second = !second
    }

    Item {
        id: pictures
        anchors.fill: parent
        // Vervagen op klein formaat: scheelt de videokaart veel werk
        layer.enabled: art.soft
        layer.smooth: true
        layer.textureSize: Qt.size(480, 270)
        layer.effect: MultiEffect {
            autoPaddingEnabled: false
            blurEnabled: true
            blur: 1
            blurMax: 40
        }
        component Picture: Image {
            anchors.fill: parent
            fillMode: Image.PreserveAspectCrop
            verticalAlignment: Image.AlignTop
            sourceSize.width: 1920
            asynchronous: true
            onStatusChanged: if (status === Image.Ready) art.arrived(this)
            Behavior on opacity { NumberAnimation { duration: 700; easing.type: Easing.InOutQuad } }
        }
        Picture { id: one; opacity: art.second ? 0 : 1 }
        Picture { id: two; opacity: art.second ? 1 : 0 }
    }

    // Links donkerder voor de tekst, onderaan voor de tegels
    Rectangle {
        anchors.fill: parent
        visible: !art.calm
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Qt.alpha(art.ground, art.wide ? 0.72 : 0.92) }
            GradientStop { position: 0.34; color: Qt.alpha(art.ground, art.wide ? 0.4 : 0.62) }
            GradientStop { position: 0.7; color: Qt.alpha(art.ground, 0) }
        }
    }
    Rectangle {
        anchors.fill: parent
        visible: !art.calm
        gradient: Gradient {
            GradientStop { position: 0.0; color: Qt.alpha(art.ground, 0.45) }
            GradientStop { position: 0.18; color: Qt.alpha(art.ground, 0.05) }
            GradientStop { position: 0.42; color: Qt.alpha(art.ground, 0.1) }
            GradientStop { position: 0.72; color: Qt.alpha(art.ground, art.wide ? 0.78 : 0.9) }
            GradientStop { position: 1.0; color: Qt.alpha(art.ground, art.wide ? 0.92 : 1) }
        }
    }
    Rectangle {
        anchors.fill: parent
        color: art.ground
        opacity: art.calm ? (art.wide ? 0.45 : 0.72) : 0
        Behavior on opacity { NumberAnimation { duration: 300 } }
    }
}
