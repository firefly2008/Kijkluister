// Knoppen onder de infobalk van live tv (4.31): OK tijdens het kijken opent ze, zodat je geen toetsen hoeft te onthouden.
// Hoort bij IptvScreen.qml; staat buiten de speler, zodat de focus na sluiten gewoon weer op het beeld ligt.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: bar

    required property var tv
    property real unit: 10
    property Item returnFocusTo: null
    readonly property bool live: !tv.tsMode && !tv.replayMode
    readonly property bool paused: tv.replayMode ? tv.replayPaused : tv.tsPaused
    signal digitTyped(string digit)

    visible: false
    height: unit * 5.2

    function open() {
        visible = true
        hideTimer.restart()
        pauseButton.forceActiveFocus()
        console.info("Player bar open")
    }
    function close() {
        if (!visible) return
        visible = false
        if (returnFocusTo) returnFocusTo.forceActiveFocus()
    }
    // Eerst dicht, dan pas doen: de keuze kan zelf een venster openen
    function leaveFor(action) {
        close()
        action()
    }
    function buttons() { return Array.from(row.children).filter(b => b.visible && b.clicked !== undefined) }
    function move(step) {
        const list = buttons(), i = list.findIndex(b => b.activeFocus) + step
        if (i >= 0 && i < list.length) list[i].forceActiveFocus()
    }

    Timer { id: hideTimer; interval: Math.max(10, settingsMenus.infoSeconds) * 1000; onTriggered: bar.close() }

    Keys.onPressed: (event) => {
        hideTimer.restart()
        event.accepted = true
        if (event.key === Qt.Key_Left) move(-1)
        else if (event.key === Qt.Key_Right) move(1)
        else if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back || event.key === Qt.Key_Up || event.key === Qt.Key_Down) close()
        else if (event.key === Qt.Key_Menu) leaveFor(() => tv.openPlayerMenu())
        else if (event.text.length === 1 && event.text >= "0" && event.text <= "9") leaveFor(() => bar.digitTyped(event.text))
        else event.accepted = false
    }

    component BarButton: PillButton {
        unit: bar.unit * 0.82
        onActiveFocusChanged: if (activeFocus) hideTimer.restart()
    }
    Row {
        id: row
        // Smal scherm (4:3) of lange teksten: alles iets kleiner, zodat de laatste knop erop past
        transformOrigin: Item.Left
        scale: Math.min(1, (bar.width - bar.unit * 2) / Math.max(1, implicitWidth))
        spacing: bar.unit * 1.1
        BarButton {
            id: pauseButton
            icon: bar.paused ? "\uE768" : "\uE769"
            text: bar.paused ? qsTr("Verder") : qsTr("Pauze")
            onClicked: bar.tv.togglePause()
        }
        BarButton {
            visible: !bar.live
            icon: "\uE893"
            text: qsTr("Terug naar live")
            onClicked: bar.leaveFor(() => bar.tv.goLive())
        }
        BarButton {
            visible: bar.tv.replayMode || (!!bar.tv.nowNext.nowStart && iptv.archiveDays(bar.tv.home.url || "") > 0)
            icon: "\uE892"
            text: qsTr("Vanaf het begin")
            onClicked: bar.leaveFor(() => bar.tv.replayFromStart())
        }
        BarButton {
            icon: "\uE787"
            text: qsTr("Tv-gids")
            onClicked: bar.leaveFor(() => bar.tv.openGuide(bar.tv.playingRow))
        }
        BarButton {
            icon: "\uE7C8"
            text: qsTr("Opnemen")
            onClicked: bar.leaveFor(() => bar.tv.openRecord(bar.tv.playingRow))
        }
        BarButton {
            icon: "\uE81C"
            text: qsTr("Vorige zender")
            onClicked: bar.leaveFor(() => bar.tv.previousChannel())
        }
        BarButton {
            icon: "\uE712"
            text: qsTr("888, taal, meer")
            onClicked: bar.leaveFor(() => bar.tv.openPlayerMenu())
        }
        BarButton {
            icon: "\uE72B"
            Accessible.name: qsTr("Stoppen met kijken")
            onClicked: bar.leaveFor(() => bar.tv.stop())
        }
    }
}
