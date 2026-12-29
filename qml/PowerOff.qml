// Slaaptimer met "pc uitzetten" (4.29): eerst een minuut aftellen. Elke toets of klik houdt de pc aan.
// Loopt er een opname, dan wacht het uitzetten tot die klaar is.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: card

    readonly property real unit: height / 100
    property int seconds: 0                   // seconden
    property bool waiting: false           // wacht op een opname
    property Item returnFocusTo: null
    readonly property bool busy: visible || waiting

    anchors.fill: parent
    visible: false
    z: 950

    function start(focusItem) {
        returnFocusTo = focusItem
        if (recorder.recording) {
            waiting = true
            root.showToast(qsTr("De pc gaat uit zodra de opname klaar is"), 10000)
            return
        }
        waiting = false
        seconds = selfTest === "" ? 60 : 3
        visible = true
        forceActiveFocus()
        if (homeBridge.external) homeBridge.raiseWindow()
        console.info("Power off countdown", seconds)
    }
    function cancel() {
        waiting = false
        if (!visible) return
        visible = false
        if (returnFocusTo) returnFocusTo.forceActiveFocus()
        root.showToast(qsTr("De pc blijft aan"), 4000)
    }
    Connections {
        target: recorder
        function onStateChanged() { if (card.waiting && !recorder.recording) card.start(card.returnFocusTo) }
    }
    Timer {
        interval: 1000
        repeat: true
        running: card.visible
        onTriggered: {
            card.seconds -= 1
            if (card.seconds > 0) return
            card.visible = false
            if (!systemTools.powerOff()) root.showToast(qsTr("De pc uitzetten lukte niet"), 8000)
        }
    }

    Keys.onPressed: (event) => { event.accepted = true; card.cancel() }

    Rectangle { anchors.fill: parent; color: "#e6000000" }
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onClicked: card.cancel() }
    Column {
        anchors.centerIn: parent
        spacing: card.unit * 3
        Text {
            textFormat: Text.PlainText
            anchors.horizontalCenter: parent.horizontalCenter
            color: "white"
            font.pixelSize: (card.unit * 5) * appModel.fontScale
            font.weight: Font.DemiBold
            text: qsTr("De pc gaat uit over %1").arg(card.seconds)
        }
        Text {
            textFormat: Text.PlainText
            anchors.horizontalCenter: parent.horizontalCenter
            color: "#d0d3d8"
            font.pixelSize: (card.unit * 2.8) * appModel.fontScale
            text: qsTr("Druk op een knop om hem aan te laten")
        }
    }
}
