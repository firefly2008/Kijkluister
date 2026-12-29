// Melding met één knop: "Netflix verwijderd · Ongedaan maken". De knop heeft meteen de focus, dus OK zet het terug;
// elke andere toets of een paar seconden wachten laat het zoals het is.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: bar

    property real unit: 10
    property string message
    property var undo: null
    property var back: null          // functie: geeft waar de focus daarna heen moet
    readonly property Item button: undoButton

    visible: false
    z: 200
    width: row.width + unit * 6
    height: unit * 9

    function open(text, onUndo, focusBack) {
        message = text
        undo = onUndo
        back = focusBack
        visible = true
        undoButton.forceActiveFocus()
        timer.restart()
    }
    function close() {
        if (!visible) return
        const had = activeFocus
        timer.stop()
        visible = false
        undo = null
        if (had && back && back()) back().forceActiveFocus()
    }

    Timer { id: timer; interval: 8000; onTriggered: bar.close() }

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: "#f0101114"
        border.width: 1
        border.color: "#44ffffff"
        MouseArea { anchors.fill: parent }
    }
    Row {
        id: row
        anchors.centerIn: parent
        spacing: bar.unit * 3
        Text {
            textFormat: Text.PlainText
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, bar.unit * 80)
            elide: Text.ElideRight
            color: "white"
            font.pixelSize: bar.unit * 2.6 * appModel.fontScale
            text: bar.message
        }
        FocusButton {
            id: undoButton
            unit: bar.unit
            focus: true
            text: qsTr("Ongedaan maken")
            onClicked: {
                const again = bar.undo
                bar.close()
                if (again) again()
            }
        }
    }
    Keys.onPressed: (event) => {
        if ([Qt.Key_Left, Qt.Key_Right, Qt.Key_Up, Qt.Key_Down, Qt.Key_Escape, Qt.Key_Back, Qt.Key_Menu].includes(event.key)) {
            bar.close()
            event.accepted = true
        }
    }
}
