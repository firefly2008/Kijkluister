// Melkglas (Apple TV-thema): de achtergrond erachter, vervaagd, met een tint en een dun randje.
// behind is het beeld van de achtergrond (schermvullend); zonder beeld blijft alleen de tint over.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Effects

Item {
    id: glass

    property Item behind: null
    property color tint: "#40ffffff"
    property real radius: 20
    property real rimOpacity: 0.28
    property var track: 0                  // verandert mee als het glas over het scherm schuift
    readonly property bool blurred: behind !== null && behind.visible && visible && width > 1 && height > 1

    // Ruimer pakken dan het glas: anders wordt de rand van het vervaagde beeld doorzichtig
    readonly property real spare: 60

    Item {
        id: picture
        anchors.fill: parent
        visible: glass.blurred
        layer.enabled: glass.blurred
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: shape
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1
        }
        // Buiten het scherm is er niets om te vervagen: dan deze donkere grond, zodat er niets doorheen schijnt
        Rectangle { anchors.fill: parent; color: "#15171c" }
        ShaderEffectSource {
            id: grab
            anchors.fill: parent
            anchors.margins: -glass.spare
            visible: false
            sourceItem: glass.blurred ? glass.behind : null
            sourceRect: {
                glass.track
                const p = glass.behind ? glass.mapToItem(glass.behind, 0, 0) : Qt.point(0, 0)
                return Qt.rect(p.x - glass.spare, p.y - glass.spare, glass.width + glass.spare * 2, glass.height + glass.spare * 2)
            }
            // Klein genoeg om goedkoop zacht te worden
            textureSize: Qt.size((glass.width + glass.spare * 2) / 6, (glass.height + glass.spare * 2) / 6)
        }
        MultiEffect {
            anchors.fill: grab
            source: grab
            autoPaddingEnabled: false
            blurEnabled: true
            blur: 1
            blurMax: 48
            saturation: 0.15
        }
    }
    Rectangle {
        id: shape
        anchors.fill: parent
        radius: glass.radius
        visible: false
        layer.enabled: glass.blurred
    }
    Rectangle {
        anchors.fill: parent
        radius: glass.radius
        color: glass.tint
        border.width: Math.max(1, Math.round(Screen.devicePixelRatio))
        border.color: Qt.rgba(1, 1, 1, glass.rimOpacity)
    }
}
