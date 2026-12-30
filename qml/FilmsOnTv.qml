// Films op tv (4.33): alle films op je zenders, van nu tot morgennacht, met tijd en score.
// OK: kijken als hij nu bezig is, anders herinneren of opnemen. Gegevens uit filmguide.cpp, vormgeving uit MediaBrowser.qml.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: screen

    readonly property real unit: height / 100
    property Item returnFocusTo: null
    property string part: ""             // "" = overzicht met rijen, of een sleutel uit `parts`
    property var picked: null            // film waarvan het menu open staat
    readonly property alias browser: browser
    readonly property alias actions: actions
    readonly property var parts: [{ key: "now", title: qsTr("Nu bezig") }, { key: "today", title: qsTr("Vandaag") }, { key: "tonight", title: qsTr("Vanavond") },
                                  { key: "tomorrow", title: qsTr("Morgen") }, { key: "best", title: qsTr("Hoogste score") }]
    readonly property var filled: visible ? (filmGuide.revision, parts.filter(p => filmGuide.items(p.key, 1).length > 0)) : []
    signal watchRequested(var film)

    anchors.fill: parent
    visible: false
    z: 60

    function open(focusItem) {
        returnFocusTo = focusItem
        part = ""
        visible = true
        filmGuide.setActive(true)
        browser.reset()
        browser.focusContent()
    }
    function close() {
        actions.visible = false
        visible = false
        filmGuide.setActive(false)
        if (returnFocusTo) returnFocusTo.forceActiveFocus()
    }
    function back() {
        if (actions.visible) actions.back()
        else if (part !== "") choose("")
        else close()
    }
    function choose(key) {
        part = key
        browser.gridIndex = 0
        browser.focusContent()
    }
    function score(film) { return film.rating > 0 ? "★ " + Number(film.rating).toFixed(1).replace(".", uiLanguage === "en" ? "." : ",") : "" }
    function when(film) {
        const running = film.startSecs <= Date.now() / 1000
        return (running ? qsTr("Nu") : film.part === "tomorrow" ? qsTr("Morgen") : qsTr("Vandaag")) + " " + film.start + " – " + film.stop
    }
    function activate(film) {
        if (film.startSecs <= Date.now() / 1000) watchRequested(film)
        else openActions(film)
    }
    function openActions(film) {
        if (!film) return
        picked = film
        const list = []
        const running = film.startSecs <= Date.now() / 1000
        list.push({ label: running ? qsTr("Kijken") : qsTr("Zender nu bekijken"), action: "watch" })
        if (!running) list.unshift({ label: iptv.isReminder(film.url, film.startSecs) ? qsTr("Herinnering weghalen") : qsTr("Herinner mij"), action: "remind" })
        if (!film.web) list.push({ label: recorder.isScheduled(film.url, film.startSecs) ? qsTr("Opname annuleren") : qsTr("Opnemen"), action: "record" })
        list.push({ label: qsTr("Terug"), action: "" })
        actions.open(film.title, list, browser, when(film) + "  ·  " + film.channel)
    }
    function handle(action) {
        const film = picked
        if (!film) return
        if (action === "watch") {
            watchRequested(film)
        } else if (action === "remind") {
            iptv.toggleReminder(film.channel, film.url, film.logo || "", film.title, film.startSecs)
            root.showToast(iptv.isReminder(film.url, film.startSecs) ? qsTr("Je krijgt een melding als %1 begint").arg(film.title) : qsTr("Herinnering weggehaald"), 4000)
        } else if (action === "record") {
            recorder.toggleSchedule(film.channel, film.url, film.title, film.startSecs, film.stopSecs)
            root.showToast(recorder.isScheduled(film.url, film.startSecs) ? qsTr("● Wordt opgenomen: ") + film.title : qsTr("Opname geannuleerd: ") + film.title, 4000)
        }
        marks += 1
        browser.focusContent()
    }
    property int marks: 0                // omhoog = labels opnieuw bepalen (herinnering, opname)
    readonly property var gridItems: part === "" || !visible ? [] : (filmGuide.revision, filmGuide.items(part))

    // Alles voorbij in deze keuze: terug naar het overzicht
    onGridItemsChanged: if (visible && part !== "" && gridItems.length === 0) Qt.callLater(choose, "")

    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back || event.key === Qt.Key_Backspace) {
            back()
            event.accepted = true
        }
    }

    Rectangle { anchors.fill: parent; color: "#14161c" }
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; hoverEnabled: true }

    MediaBrowser {
        id: browser
        anchors.fill: parent
        focus: true
        unit: screen.unit
        hoverSelects: !actions.visible
        railItems: [{ label: qsTr("Overzicht"), glyph: "\uE80F", action: "", active: screen.part === "" }]
            .concat(streams.ready ? [] : [{ label: qsTr("Sleutel voor scores…"), glyph: "\uE192", action: "key" }],
                    [{ label: qsTr("Terug"), glyph: "\uE72B", action: "back" }])
        credit: qsTr("Tijden uit de tv-gids. Scores, posters en beschrijvingen van TMDB. Dit product gebruikt de TMDB API, maar is niet door TMDB goedgekeurd of gecertificeerd.")
        status: filmGuide.busy ? qsTr("Scores worden opgezocht…") : !streams.ready ? qsTr("Voor scores en meer films: vul een gratis sleutel van TMDB in") : ""
        chips: screen.filled.length === 0 ? [] : [{ label: qsTr("Overzicht"), key: "" }].concat(screen.filled.map(p => ({ label: p.title, key: p.key })))
        chip: screen.part
        overview: screen.part === ""
        rows: screen.filled
        itemsFor: (key, limit) => filmGuide.items(key, limit)
        revision: filmGuide.revision
        gridModel: screen.gridItems
        gridItemAt: (index) => screen.gridItems[index] || null
        badgeRevision: screen.marks
        badgeOf: (film) => !film.start ? "" : recorder.isScheduled(film.url, film.startSecs) ? "● " + film.start : iptv.isReminder(film.url, film.startSecs) ? "⏰ " + film.start
                           : [film.start, screen.score(film).replace("★ ", "★")].filter(t => t !== "").join("  ")
        progressOf: (film) => film.startSecs <= Date.now() / 1000 ? (Date.now() / 1000 - film.startSecs) / Math.max(1, film.stopSecs - film.startSecs) : -1
        metaFor: (film) => [screen.when(film), film.channel, screen.score(film), film.year ? String(film.year) : ""].filter(t => t !== "").join("    ·    ")
        emptyText: filmGuide.busy ? qsTr("Films worden opgezocht…")
                   : !streams.ready ? qsTr("Je tv-gids noemt nu geen films. Met een gratis sleutel van TMDB (Instellingen → Diensten en sleutels) herkent Kijkluister ze ook zelf.")
                   : qsTr("Geen films gevonden in de tv-gids van je zenders.")
        onActivated: (film) => screen.activate(film)
        onMenuRequested: (film) => screen.openActions(film)
        onChipChosen: (key) => screen.choose(key)
        onMoreRequested: (key) => screen.choose(key)
        onRailChosen: (action) => {
            if (action === "back") screen.close()
            else if (action === "key") keysOverlay.open(browser, "tmdb")
            else screen.choose(action)
        }

        PillButton {
            unit: screen.unit * 0.85
            enabled: browser.current !== null
            icon: "\uE712"
            text: qsTr("Kijken, herinneren of opnemen")
            onClicked: screen.openActions(browser.current)
        }
        PillButton {
            unit: screen.unit * 0.85
            icon: "\uE72B"
            text: qsTr("Terug")
            onClicked: screen.close()
        }
    }

    MenuOverlay {
        id: actions
        onChosen: (action) => screen.handle(action)
    }
}
