import QtQuick

// Zachte schaduw onder een afgeronde kaart. RectangularShadow bestaat pas vanaf Qt 6.9, dus hier een paar doorzichtige randen over elkaar.
Item {
    id: shadow
    property real radius: 0
    property real blur: 16
    property real strength: 0.55
    property real offsetY: 0
    readonly property int layers: 10

    Repeater {
        model: shadow.visible ? shadow.layers : 0
        Rectangle {
            required property int index
            readonly property real grow: shadow.blur * (0.5 - index / shadow.layers)
            x: -grow
            y: shadow.offsetY - grow
            width: shadow.width + grow * 2
            height: shadow.height + grow * 2
            radius: Math.max(0, shadow.radius + grow)
            color: "black"
            opacity: 1 - Math.pow(1 - shadow.strength, 1 / shadow.layers)
        }
    }
}
