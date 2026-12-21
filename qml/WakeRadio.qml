// Wekradio (4.24): op een gekozen tijd (elke dag, werkdagen of weekend) start een radiozender, eerst zacht en
// in drie minuten naar het gewone volume. Staat de pc in slaapstand, dan wekt een Windows-wektimer hem een
// minuut eerder (Windows: Energiebeheer → "Wektimers toestaan" moet aan staan; Kijkluister moet draaien).
// Instellingen → Startpagina → Wekradio. Instellingen per profiel (appModel.setting).
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

Item {
    id: wake
    required property Item root
    property double nextAt: 0           // ms sinds 1970; 0 = uit
    property double firedAt: 0

    readonly property bool enabled: { root.settingsRevision; return !!appModel.setting("wakeEnabled", false) }
    readonly property int minutes: { root.settingsRevision; return Number(appModel.setting("wakeTime", 420)) }
    readonly property string days: { root.settingsRevision; return String(appModel.setting("wakeDays", "weekdays")) }
    readonly property string station: { root.settingsRevision; return String(appModel.setting("wakeStation", "")) }

    function timeText(m) { return String(Math.floor(m / 60)).padStart(2, "0") + ":" + String(m % 60).padStart(2, "0") }
    function daysText(d) { return d === "all" ? qsTr("elke dag") : d === "weekend" ? qsTr("weekend") : qsTr("werkdagen") }
    function stationName() {
        if (station !== "" && radio.rowOfName(station) >= 0) return station
        for (let r = 0; r < radio.count; ++r) if (radio.isStation(r)) return radio.nameAt(r)
        return ""
    }
    function label() {
        return enabled ? timeText(minutes) + ", " + daysText(days) + ", " + stationName() : qsTr("uit")
    }
    function dayOk(date) {
        const d = date.getDay()   // 0 = zondag
        return days === "all" || (days === "weekend" ? (d === 0 || d === 6) : (d >= 1 && d <= 5))
    }
    // Eerstvolgende wektijd uitrekenen en de wektimer van Windows zetten
    function plan() {
        if (!enabled) {
            nextAt = 0
            displayMode.scheduleWake(0)
            return
        }
        const now = new Date()
        for (let i = 0; i < 8; ++i) {
            const t = new Date(now.getFullYear(), now.getMonth(), now.getDate() + i, Math.floor(minutes / 60), minutes % 60, 0)
            if (t.getTime() > now.getTime() + 5000 && dayOk(t)) {
                nextAt = t.getTime()
                displayMode.scheduleWake(Math.floor(nextAt / 1000) - 60)
                console.info("Wake radio next", t.toString())
                return
            }
        }
        nextAt = 0
    }
    function nextText() {
        return nextAt > 0 ? new Date(nextAt).toLocaleString(Qt.locale(), "ddd d MMM HH:mm") : qsTr("uit")
    }
    function fire() {
        const name = stationName()
        const row = radio.rowOfName(name)
        console.info("Wake radio fired", name, row)
        firedAt = Date.now()
        if (row < 0) return
        displayMode.keepAwake(true)
        awakeTimer.restart()
        if (homeBridge.external) homeBridge.goHome()
        homeBridge.raiseWindow()
        radioPlayer.open(row, root.currentSection ? root.currentSection.grid : quickRow)
        radioPlayer.fadeIn(180)
        root.showToast(qsTr("Goedemorgen! Wekradio: ") + name, 8000)
    }

    // Elke 15 seconden kijken (ook na de slaapstand loopt dit meteen weer)
    Timer {
        interval: 15000
        repeat: true
        running: wake.nextAt > 0
        onTriggered: {
            const now = Date.now()
            if (now >= wake.nextAt) {
                // Meer dan een kwartier te laat (pc stond uit): niet meer afspelen
                if (now - wake.nextAt < 15 * 60000) wake.fire()
                wake.plan()
            }
        }
    }
    // Na een uur mag de pc weer zelf in slaap vallen (de radio speelt door tot de slaaptimer of jij hem stopt)
    Timer { id: awakeTimer; interval: 60 * 60000; onTriggered: displayMode.keepAwake(false) }

    Connections { target: appModel; function onSettingsChanged() { Qt.callLater(wake.plan) } }
    Component.onCompleted: if (selfTest === "") plan()
}
