// Gratis op YouTube (4.28): officiële kanalen met hele films, series en documentaires, per categorie.
// Een kanaal opent op YouTube zelf. Gegevens uit youtubefree.cpp, vormgeving uit MediaBrowser.qml.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: screen

    readonly property real unit: height / 100
    property Item returnFocusTo: null
    property string category: ""         // "" = overzicht met rijen, "all", "favorites" of een categorie uit de lijst
    property string search: ""
    property int revision: 0
    readonly property alias browser: browser
    readonly property alias searchBox: searchBox
    readonly property bool overview: category === "" && search === ""
    signal channelChosen(var channel)

    anchors.fill: parent
    visible: false
    z: 60

    function open(focusItem) {
        returnFocusTo = focusItem
        category = ""
        search = ""
        visible = true
        youtubeFree.load()
        browser.reset()
        browser.focusContent()
        console.info("YouTube free screen", youtubeFree.count)
    }
    function close() {
        searchBox.visible = false
        visible = false
        if (returnFocusTo) returnFocusTo.forceActiveFocus()
    }
    function back() {
        if (searchBox.visible) searchBox.close()
        else if (!overview) choose("")
        else close()
    }
    function choose(key) {
        search = ""
        category = key
        browser.gridIndex = 0
        browser.focusContent()
    }
    function label(name) {
        return { "all": qsTr("Alles"), "favorites": qsTr("Mijn kanalen"), "Movies": qsTr("Films"), "TV Shows": qsTr("Series en tv-programma's"),
                 "Documentaries": qsTr("Documentaires"), "Kids Media": qsTr("Voor kinderen"), "Cartoons": qsTr("Tekenfilms"), "Anime": qsTr("Anime"),
                 "Short Films": qsTr("Korte films"), "Sport": qsTr("Sport"), "Esport": qsTr("E-sport"), "Misc/Channels": qsTr("Overige kanalen"),
                 "VFX Breakdown": qsTr("Speciale effecten"), "Tech & Security": qsTr("Techniek en beveiliging") }[name] || name
    }
    function contentLabel(content) {
        return { full: qsTr("Hele films of afleveringen"), some: qsTr("Soms hele afleveringen"), clips: qsTr("Fragmenten en trailers") }[content] || ""
    }
    function withCaption(list) {
        return list.map(c => Object.assign(c, { caption: contentLabel(c.content) }))
    }
    function toggleFavorite() {
        const channel = browser.current
        if (!channel) return
        root.showToast((youtubeFree.toggleFavorite(channel.url) ? qsTr("Staat nu bij Mijn kanalen: ") : qsTr("Niet meer bij Mijn kanalen: ")) + channel.title, 4000)
    }

    readonly property var gridItems: overview || !visible ? [] : (revision, withCaption(search !== "" ? youtubeFree.search(search) : youtubeFree.items(category === "all" ? "" : category)))
    Connections {
        target: youtubeFree
        function onChanged() {
            screen.revision += 1
            // De laatste eigen kanalen of een hele categorie weg: terug naar het overzicht
            if (screen.category === "favorites" && youtubeFree.favoriteCount === 0) screen.choose("")
            else if (screen.category !== "" && screen.category !== "all" && screen.category !== "favorites"
                     && youtubeFree.categories.indexOf(screen.category) < 0) screen.choose("")
        }
    }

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
        hoverSelects: !searchBox.visible
        wide: true
        railItems: [{ label: qsTr("Overzicht"), glyph: "\uE80F", action: "", active: screen.overview }]
            .concat(youtubeFree.favoriteCount > 0 ? [{ label: qsTr("Mijn kanalen"), glyph: "\uE734", action: "favorites", active: screen.category === "favorites" }] : [], [
                { label: qsTr("Zoeken"), glyph: "\uE721", action: "search", active: screen.search !== "" },
                { label: youtubeFree.clips ? qsTr("Zonder fragmenten") : qsTr("Met fragmenten"), glyph: "\uE71C", action: "clips" },
                { label: qsTr("Bijwerken"), glyph: "\uE72C", action: "reload" },
                { label: qsTr("Terug"), glyph: "\uE72B", action: "back" }
            ])
        credit: qsTr("Kanalen uit de lijst Free Official YouTube Content op GitHub, gemaakt door vrijwilligers. De uitleg is in het Engels. Niet elke video is in Nederland te zien.")
        status: youtubeFree.loading ? qsTr("Lijst wordt opgehaald…") : youtubeFree.count === 0 ? ""
                : qsTr("%1 kanalen").arg(screen.overview ? youtubeFree.count : screen.gridItems.length)
        chips: youtubeFree.count === 0 ? [] : [{ label: qsTr("Overzicht"), key: "" }]
            .concat(youtubeFree.favoriteCount > 0 ? [{ label: qsTr("Mijn kanalen"), key: "favorites" }] : [],
                    [{ label: qsTr("Alles"), key: "all" }], youtubeFree.categories.map(c => ({ label: screen.label(c), key: c })))
        chip: screen.search !== "" ? "\n" : screen.category
        overview: screen.overview
        rows: (youtubeFree.favoriteCount > 0 ? ["favorites"] : []).concat(youtubeFree.categories).map(c => ({ key: c, title: screen.label(c) }))
        itemsFor: (key, limit) => screen.withCaption(youtubeFree.items(key, limit))
        revision: screen.revision
        gridModel: screen.gridItems
        gridItemAt: (index) => screen.gridItems[index] || null
        metaFor: (item) => [screen.label(item.category), screen.contentLabel(item.content)].filter(t => t !== "").join("    ·    ")
        emptyText: youtubeFree.loading ? qsTr("Lijst wordt opgehaald…") : youtubeFree.failed ? qsTr("De lijst met kanalen kon niet worden opgehaald. Controleer de internetverbinding en kies Bijwerken in het menu links.")
                   : qsTr("Niets gevonden.")
        onActivated: (item) => screen.channelChosen(item)
        onChipChosen: (key) => screen.choose(key)
        onMoreRequested: (key) => screen.choose(key)
        onTyped: (text) => searchBox.open(text)
        onRailChosen: (action) => {
            if (action === "search") searchBox.open(screen.search)
            else if (action === "clips") youtubeFree.clips = !youtubeFree.clips
            else if (action === "reload") youtubeFree.reload()
            else if (action === "back") screen.close()
            else screen.choose(action)
        }

        PillButton {
            unit: screen.unit * 0.85
            readonly property bool saved: browser.current ? (screen.revision, youtubeFree.isFavorite(browser.current.url)) : false
            enabled: browser.current !== null
            icon: saved ? "\uE735" : "\uE734"
            text: saved ? qsTr("Bewaard") : qsTr("Bewaren")
            onClicked: screen.toggleFavorite()
        }
        PillButton {
            unit: screen.unit * 0.85
            checked: screen.search !== ""
            accent: browser.backdrop.accent
            icon: "\uE721"
            text: screen.search !== "" ? "\u201C" + screen.search + "\u201D" : qsTr("Zoeken")
            onClicked: searchBox.open(screen.search)
        }
    }

    KeyboardSearch {
        id: searchBox
        unit: screen.unit
        title: qsTr("Zoek een kanaal")
        hint: qsTr("Zoekt in de namen en de uitleg. OK of Terug: naar de resultaten.")
        onSearched: (text) => { screen.search = text.trim(); browser.gridIndex = 0 }
        onClosed: browser.focusContent()
    }
}
