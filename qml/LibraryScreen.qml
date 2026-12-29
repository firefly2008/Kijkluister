// Bibliotheek: films en series uit de eigen mappen, met informatie die op dezelfde
// manier wordt opgehaald als de Kodi-scrapers dat doen (zie medialibrary.h).
// 4.31: staat er ook een tv-aanbieder klaar, dan staan diens films en series in hetzelfde overzicht (combined);
// alles van één categorie, de details en het afspelen daarvan doet VodScreen.qml.
// Indeling: MediaBrowser.qml (menu links, groot beeld boven, rijen posters onder); Enter
// opent MediaDetail.qml met achtergrond, cast en (bij series) afleveringen.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: lib

    readonly property real unit: height / 100
    property string section: "movies"
    readonly property var allItems: section === "movies" ? library.movies : library.shows
    // Zoeken, sorteren en genre-filter (alleen in de weergave; de bibliotheek zelf blijft gelijk)
    property string searchText: ""
    property string sortMode: "title"     // title | year | rating | added | genre
    property string genreFilter: ""       // "" = alle genres
    readonly property var sortModes: ["title", "added", "year", "rating", "genre"]
    readonly property var genres: genresOf(allItems)
    // Ook films en series van de tv-aanbieder in dit scherm
    readonly property bool combined: library.configured && vod.available && !profiles.kids && !root.classicMedia
    readonly property string vodKind: section === "shows" ? "show" : "movie"
    property int vodRevision: 0
    readonly property var vodMatches: {
        vodRevision
        if (combined && genreFilter !== "" && vod.kind === vodKind) return vod.genreItems(genreFilter, searchText)
        return combined && searchText !== "" && genreFilter === "" ? vod.searchAll(searchText, 60).filter(i => i.kind === vodKind) : []
    }
    readonly property var items: genreFilter !== "" && vodMatches.length > 0 ? viewOf(viewOf(allItems, searchText, sortMode, genreFilter).concat(vodMatches), "", sortMode, "")
                                                                            : viewOf(allItems, searchText, sortMode, genreFilter).concat(vodMatches)
    readonly property bool filtered: searchText !== "" || genreFilter !== ""

    function normalize(text) {
        return String(text || "").toLowerCase().normalize("NFD").replace(/[\u0300-\u036f]/g, "")
    }

    function genresOf(list) {
        const seen = {}
        for (let i = 0; i < (list ? list.length : 0); ++i) {
            const g = String(list[i].genres || "").split(" / ")
            for (let j = 0; j < g.length; ++j) {
                if (g[j] !== "") seen[g[j]] = true
            }
        }
        return Object.keys(seen).sort((a, b) => a.localeCompare(b))
    }

    // De eigen genres heten zoals bij TMDB; die van de aanbieder (vod.cpp) kunnen anders heten: "Action & Adventure" is ook Actie
    function genreTest(genre) {
        if (genre === "") return () => true
        if (genre === "?") return it => !it.genres
        const exact = it => String(it.genres || "").split(" / ").indexOf(genre) >= 0
        if (genres.includes(genre)) return exact
        const keys = vod.genreKeys(genre)
        return it => exact(it) || vod.genreKeys(String(it.genres || "")).some(k => keys.includes(k))
    }
    function genreName(key) {
        const found = genres.includes(key) ? undefined : vod.allGenres().find(g => g.key === key)
        return found ? found.label : key
    }
    function askGenre() {
        const list = genres.map(g => ({ key: g, label: g, count: viewOf(allItems, "", "title", g).length + (combined ? vod.genreCount(g) : 0) }))
        const more = combined && vod.kind === vodKind ? vod.allGenres().filter(g => !genres.includes(g.label)) : []
        for (const g of more) list.push({ key: g.key, label: g.label, count: g.count + viewOf(allItems, "", "title", g.key).length })
        list.sort((a, b) => (a.key === "?") - (b.key === "?") || a.label.localeCompare(b.label))
        genreMenu.open(qsTr("Genre"), vodScreen.genreEntries(list, genreFilter), browser)
    }
    function chooseGenre(action) {
        if (!action.startsWith("genre:")) return
        const key = action.slice(6)
        if (key === "" && searchText === "") {
            choose("overview")
            return
        }
        setView(searchText, sortMode, key)
        browser.focusContent()
    }

    function viewOf(list, search, sort, genre) {
        const fits = genreTest(genre)
        const words = normalize(search).split(/\s+/).filter(w => w !== "")
        const out = []
        for (let i = 0; i < (list ? list.length : 0); ++i) {
            const it = list[i]
            if (!fits(it)) continue
            if (words.length > 0) {
                const hay = normalize((it.title || "") + " " + (it.year || "") + " " + (it.genres || ""))
                if (!words.every(w => hay.indexOf(w) >= 0)) continue
            }
            out.push(it)
        }
        const byTitle = (a, b) => String(a.title || "").localeCompare(String(b.title || ""), undefined, { sensitivity: "base", numeric: true })
        if (sort === "year") {
            out.sort((a, b) => (Number(b.year) || 0) - (Number(a.year) || 0) || byTitle(a, b))
        } else if (sort === "rating") {
            out.sort((a, b) => (Number(b.rating) || 0) - (Number(a.rating) || 0) || byTitle(a, b))
        } else if (sort === "added") {
            out.sort((a, b) => (Number(b.added) || 0) - (Number(a.added) || 0) || byTitle(a, b))
        } else if (sort === "genre") {
            const first = (it) => String(it.genres || "").split(" / ")[0]
            out.sort((a, b) => (first(a) === "") - (first(b) === "") || first(a).localeCompare(first(b)) || byTitle(a, b))
        } else {
            out.sort(byTitle)
        }
        return out
    }

    function sortLabel(mode) {
        return mode === "year" ? qsTr("Jaar") : mode === "rating" ? qsTr("Score")
             : mode === "added" ? qsTr("Nieuw toegevoegd") : mode === "genre" ? qsTr("Genre") : qsTr("Titel")
    }

    // Rijen op het overzicht; pas bij drie titels krijgt een genre een eigen rij
    property bool overview: true
    readonly property var rows: combinedRows(rowsOf(allItems, (resume.revision, vodRevision, started())), combined ? (vodRevision, vod.categories) : [])
    // Verder kijken, dan het nieuwste van jezelf en van de aanbieder, en daarna alle genres en categorieën
    function combinedRows(own, categories) {
        const rest = categories.filter(c => !["Alles", "Verder kijken", "Gevolgd"].includes(c))
        if (!combined || vod.kind !== vodKind || categories.length === 0) return own
        const label = (key) => key === "added" ? qsTr("Nieuw in je eigen mappen") : ""
        const out = own.map(r => label(r.key) !== "" ? { title: label(r.key), key: r.key } : r)
        const extra = [{ title: qsTr("Nieuw bij je tv-aanbieder"), key: "vod:Alles" }]
        if (categories.includes("Gevolgd")) extra.unshift({ title: qsTr("Je volgt"), key: "vod:Gevolgd" })
        const at = out.findIndex(r => r.key === "added") + 1
        out.splice(at, 0, ...extra)
        if (out[0].key !== "going" && going().length > 0) out.unshift({ title: qsTr("Verder kijken"), key: "going" })
        return out.concat(rest.map(c => ({ title: c, key: "vod:" + c })))
    }
    // Begonnen titels van jezelf en van de aanbieder door elkaar; het laatst bekeken eerst
    function going() {
        const own = started()
        if (!combined || vod.kind !== vodKind) return own
        const place = (i) => { const r = resume.rowOf(i); return r >= 0 ? r : 1000 }
        return own.concat(vod.rowItems("Verder kijken", 20)).map((item, n) => ({ item: item, place: place(item), n: n }))
                  .sort((a, b) => a.place - b.place || a.n - b.n).map(f => f.item)
    }
    Connections {
        target: vod
        function onLoaded(kind) { lib.vodRevision += 1 }
        function onWatchChanged() { lib.vodRevision += 1 }
    }
    readonly property bool adultHidden: vod.hideAdult
    onAdultHiddenChanged: vodRevision += 1
    // De lijst van de aanbieder hoort bij Films of Series, net als de eigen bestanden
    function loadProvider() {
        if (!combined) return
        vod.open(vodKind)
        vod.category = "Alles"
        vodRevision += 1
    }
    // Eén titel, of alles van een categorie, van de aanbieder
    function openProvider(item, category) {
        vodScreen.open(vodKind, item || undefined, false, category || "")
    }
    // Blijf je even op een titel van de aanbieder staan, dan komen beeld en beschrijving erbij
    Timer {
        id: extraTimer
        interval: 900
        onTriggered: {
            const item = browser.current
            if (lib.visible && lib.detail === null && !vodScreen.visible && item && item.key && !vodScreen.extra[item.key]) vod.loadDetails(item)
        }
    }
    function started() {
        const found = []
        for (const item of allItems) {
            const row = resume.rowOf(item)
            if (row >= 0) found.push({ item: item, row: row })
        }
        return found.sort((a, b) => a.row - b.row).map(f => f.item)
    }
    function rowsOf(list, going) {
        if (!list || list.length === 0) return []
        const out = going.length > 0 ? [{ title: qsTr("Verder kijken"), key: "going" }] : []
        out.push({ title: qsTr("Nieuw toegevoegd"), key: "added" })
        if (list.filter(i => Number(i.rating) > 0).length > 5) out.push({ title: qsTr("Hoog gewaardeerd"), key: "rating" })
        return out.concat(genresOf(list).filter(g => viewOf(list, "", "title", g).length >= 3).map(g => ({ title: g, key: "genre:" + g })))
    }
    function rowItems(key, limit) {
        if (key.startsWith("vod:")) return vod.rowItems(key.slice(4), limit)
        const list = key === "going" ? going() : key.startsWith("genre:") ? viewOf(allItems, "", "added", key.slice(6)) : viewOf(allItems, "", key, "")
        return list.slice(0, limit)
    }
    function progressOf(item) {
        if (item && item.key) return vodScreen.progressOf(item)
        const row = resume.rowOf(item)
        return row >= 0 ? resume.progressAt(row) : -1
    }
    // 4.29: Menu op een poster
    function askTitle(item) {
        if (!item) return
        if (item.key) {
            titleMenu.item = item
            titleMenu.open(item.title, vodScreen.titleEntries(item), browser)
            return
        }
        const entries = [{ label: watchlist.hasTitle(item.path) ? qsTr("Van kijklijst halen") : qsTr("＋  Op kijklijst"), action: "watchlist" }]
        if (!profiles.kids) entries.push({ label: qsTr("Meer zoals dit"), action: "more" })
        if (resume.rowOf(item) >= 0) entries.push({ label: qsTr("Verwijderen uit Verder kijken"), action: "forget" })
        entries.push({ label: qsTr("Terug"), action: "" })
        titleMenu.item = item
        titleMenu.open(item.title, entries, browser)
    }
    function handleTitle(action, item) {
        if (action === "forget") forgetTitle(item)
        else if (action === "more") root.openMore(item, browser)
        else if (action === "follow" || action === "seen" || item.key) vodScreen.handleTitle(action, item)
        else if (action === "watchlist") toggleWatchlist(item)
    }
    function toggleWatchlist(item) {
        message.text = watchlist.toggleTitle(item) ? qsTr("Op je kijklijst gezet") : qsTr("Van je kijklijst gehaald")
        messageTimer.restart()
    }
    function forgetTitle(item) {
        if (item.key) {
            vod.forget(item)
            vodRevision += 1
            message.text = qsTr("Uit Verder kijken gehaald")
            messageTimer.restart()
            browser.focusContent()
            return
        }
        const row = resume.rowOf(item)
        if (row < 0) return
        resume.remove(row)
        message.text = qsTr("Uit Verder kijken gehaald")
        messageTimer.restart()
        if (detail !== null) playButton.forceActiveFocus()
        else browser.focusContent()
    }
    function choose(key) {
        if (key === "overview") {
            searchText = ""
            genreFilter = ""
            overview = true
        } else if (key === "provider" || key.startsWith("vod:")) {
            openProvider(null, key === "provider" ? "Alles" : key.slice(4))
            return
        } else {
            setView("", key === "added" || key === "rating" ? key : sortMode, key.startsWith("genre:") ? key.slice(6) : "")
        }
        browser.focusContent()
    }

    function setView(search, sort, genre) {
        overview = false
        savedIndex = 0
        searchText = search
        sortMode = sort
        genreFilter = genre
        appModel.setSetting("librarySort", sort)
    }

    function cycleSort() {
        setView(searchText, sortModes[(sortModes.indexOf(sortMode) + 1) % sortModes.length], genreFilter)
    }

    property var detail: null
    property string autoOpen: ""          // alleen voor de geautomatiseerde test
    property Item returnFocusTo: null
    property bool scannedThisSession: false
    property int savedIndex: 0
    property bool restoring: false

    anchors.fill: parent
    visible: false
    z: 50

    function open(which, focusItem) {
        section = which
        returnFocusTo = focusItem
        detail = null
        savedIndex = 0
        searchText = ""
        genreFilter = ""
        sortMode = appModel.setting("librarySort", "title")
        overview = true
        visible = true
        if (!library.configured) {
            if (vod.available && !profiles.kids) vodScreen.open(which === "shows" ? "show" : "movie")
            else setup.open(true)
            return
        }
        if (!scannedThisSession) {
            scannedThisSession = true
            library.scan(false)
        }
        loadProvider()
        browser.reset()
        browser.focusContent()
    }

    // 4.27.1: films en series van de tv-aanbieder; item = meteen deze titel
    property alias vodScreen: vodScreen
    property bool vodOnly: false
    function openVod(kind, focusItem, item, playNow) {
        returnFocusTo = focusItem
        detail = null
        vodOnly = true
        visible = true
        vodScreen.open(kind, item, playNow)
    }

    function openSetup() {
        setup.open(!library.configured)
    }

    signal vodLeft()                 // Terug vanuit films en series van de aanbieder
    function close() {
        vodScreen.shut()
        vodOnly = false
        visible = false
        detail = null
        if (returnFocusTo) {
            returnFocusTo.forceActiveFocus()
        }
        vodLeft()
    }

    function switchSection(which) {
        if (section !== which) {
            section = which
            savedIndex = 0
            loadProvider()
            browser.reset()
        }
        choose("overview")
    }

    property var continueInfo: null

    function showDetail(item) {
        if (!item) {
            return
        }
        if (item.key) {
            openProvider(item)
            return
        }
        detail = item
        continueInfo = (item.kind === "show" && item.episodes && item.episodes.length > 0)
                       ? resume.continueFor(item.episodes) : null
        Qt.callLater(function() {
            if (page.hasEpisodes) page.showEpisode(lib.continueInfo && lib.continueInfo.found ? lib.continueInfo.index : 0)
            playButton.forceActiveFocus()
        })
    }

    function hideDetail() {
        continueInfo = null
        detail = null
        browser.focusContent()
    }

    function play(path) {
        message.text = library.play(path) ? qsTr("Afspelen…") : qsTr("Bestand niet gevonden")
        messageTimer.restart()
    }

    // Serie: vanaf deze aflevering alles achter elkaar
    function playFrom(index) {
        const eps = detail && detail.episodes ? detail.episodes : []
        const paths = []
        for (let i = Math.max(0, index); i < eps.length; ++i) {
            paths.push(eps[i].path)
        }
        message.text = paths.length > 0 && library.playEpisodes(paths) ? qsTr("Afspelen…") : qsTr("Bestand niet gevonden")
        messageTimer.restart()
    }

    function formatRuntime(minutes) {
        if (!minutes) {
            return ""
        }
        const h = Math.floor(minutes / 60)
        const m = minutes % 60
        return h > 0 ? h + "u " + (m < 10 ? "0" : "") + m + "m" : m + "m"
    }

    function episodeMeta(e) {
        if (!e) {
            return ""
        }
        const parts = []
        if (e.air) {
            const d = new Date(e.air)
            parts.push(isNaN(d.getTime()) ? e.air : Qt.formatDate(d, "d MMM yyyy"))
        }
        if (e.runtime) {
            parts.push(formatRuntime(e.runtime))
        }
        if (e.rating) {
            parts.push("★ " + Number(e.rating).toFixed(1))
        }
        return parts.join("   ·   ")
    }

    // Losse gegevens onder de knoppen
    function factsOf(item) {
        if (!item) return []
        const out = []
        if (item.rating) out.push({ star: true, text: Number(item.rating).toFixed(1) + " TMDB" })
        if (item.kind === "movie" && item.runtime) out.push({ glyph: "\uE823", text: formatRuntime(item.runtime) })
        if (item.kind === "show" && item.episodes) {
            const seasons = new Set(item.episodes.map(e => e.season)).size
            out.push({ glyph: "\uE8FD", text: seasons === 1 ? qsTr("1 seizoen") : qsTr("%1 seizoenen").arg(seasons) })
        }
        return out
    }

    function metaLine(item) {
        if (!item) {
            return ""
        }
        const parts = []
        if (item.rating) {
            parts.push("★ " + Number(item.rating).toFixed(1))
        }
        if (item.year) {
            parts.push(item.year)
        }
        if (item.kind === "movie" && item.runtime) {
            parts.push(formatRuntime(item.runtime))
        }
        if (item.kind === "show" && item.episodes) {
            parts.push(item.episodes.length + (item.episodes.length === 1 ? qsTr(" aflevering") : qsTr(" afleveringen")))
        }
        if (item.genres) {
            parts.push(item.genres)
        }
        return parts.join("    ·    ")
    }

    // Lijst ververst tijdens het ophalen: selectie op dezelfde plek houden
    onItemsChanged: {
        restoring = true
        Qt.callLater(function() {
            browser.gridIndex = Math.max(0, Math.min(lib.savedIndex, lib.items.length - 1))
            lib.restoring = false
            if ((lib.autoOpen === "detail" || lib.autoOpen === "play") && lib.detail === null && lib.items.length > 0 && !library.busy) {
                const playToo = lib.autoOpen === "play"
                lib.autoOpen = ""
                lib.showDetail(lib.items[0])
                if (playToo) {
                    lib.playFrom(0)
                }
            }
        })
    }

    // Esc/Terug: één stap terug (instellingen → detail → lijst → startscherm), waar de focus ook staat
    function back() {
        if (vodScreen.visible) {
            vodScreen.back()
        } else if (titleMenu.visible) {
            titleMenu.back()
        } else if (genreMenu.visible) {
            genreMenu.back()
        } else if (searchBox.visible) {
            searchBox.close()
        } else if (setup.visible) {
            setup.close()
            if (!library.configured) lib.close()
            else browser.focusContent()
        } else if (lib.detail !== null) {
            lib.hideDetail()
        } else if (!lib.overview && library.configured) {
            lib.choose("overview")
        } else {
            lib.close()
        }
        console.info("Library back; visible", lib.visible)
    }
    Keys.onEscapePressed: lib.back()
    Keys.onBackPressed: lib.back()
    // Ook als een knop, zoekveld of lijst de toets zelf zou houden, of de focus kwijt is
    Shortcut {
        sequences: ["Esc", "Back"]
        context: Qt.WindowShortcut
        enabled: lib.visible && !moreScreen.visible && !streamScreen.visible && !keysOverlay.visible && !powerOffCard.visible
        onActivated: lib.back()
    }

    Rectangle { anchors.fill: parent; color: "#14161c" }
    MouseArea { anchors.fill: parent }

    MediaBrowser {
        id: browser
        anchors.fill: parent
        visible: lib.detail === null
        focus: true
        unit: lib.unit
        hoverSelects: !setup.visible && !searchBox.visible && !vodScreen.visible
        railItems: [
            { label: qsTr("Films"), glyph: "\uE8B2", action: "movies", active: lib.section === "movies" },
            { label: qsTr("Series"), glyph: "\uE8FD", action: "shows", active: lib.section === "shows" }
        ].concat((vod.available || downloads.count > 0) && !profiles.kids ? [lib.combined ? { label: vodScreen.downloadsLabel, glyph: "\uE896", action: "downloads" }
                                                                                          : { label: qsTr("Van je tv-aanbieder"), glyph: "\uE7F4", action: "vod" }] : [], [
            { label: qsTr("Bijwerken"), glyph: "\uE72C", action: "scan" },
            { label: qsTr("Mappen kiezen"), glyph: "\uE8B7", action: "setup" },
            { label: qsTr("Terug"), glyph: "\uE72B", action: "back" }
        ])
        credit: qsTr("Gegevens: TMDB en TVmaze. Dit product gebruikt de TMDB API, maar is niet door TMDB goedgekeurd of gecertificeerd.")
        status: library.status !== "" ? library.status : lib.combined && vod.status !== "" ? vod.status : lib.filtered ? qsTr("%1 titels").arg(lib.items.length) : ""
        chips: (classic ? [] : [{ label: qsTr("Overzicht"), key: "overview" }]).concat([{ label: lib.combined ? qsTr("Eigen bestanden") : qsTr("Alles"), key: "all" }],
               lib.combined ? [{ label: qsTr("Van je tv-aanbieder"), key: "provider" }] : [], lib.genres.map(g => ({ label: g, key: "genre:" + g })))
        chip: lib.overview && !classic ? "overview" : lib.genreFilter !== "" ? "genre:" + lib.genreFilter : lib.searchText === "" ? "all" : ""
        classic: root.classicMedia
        overview: lib.overview && !classic
        rows: lib.rows
        itemsFor: lib.rowItems
        revision: resume.revision + lib.vodRevision
        badgeOf: (item) => item && item.key ? vodScreen.badgeOf(item) : ""
        badgeRevision: vod.watchRevision
        details: current && current.key && (vodScreen.extra[current.key] || vodScreen.known[current.key]) ? vodScreen.enriched(vodScreen.extra[current.key] || current) : null
        gridModel: lib.overview && !classic ? [] : lib.items
        gridItemAt: (index) => lib.items[index] || null
        progressOf: lib.progressOf
        metaFor: (item) => item && item.key ? vodScreen.metaLine(item) : lib.metaLine(item)
        emptyText: library.busy ? qsTr("Bezig met zoeken…")
                   : lib.filtered && lib.allItems.length > 0 ? qsTr("Niets gevonden. Pas het zoeken of het genre aan.")
                   : lib.section === "movies"
                     ? (library.moviesFolder !== "" ? qsTr("Geen films gevonden in ") + library.moviesFolders.join(", ") : qsTr("Nog geen map met films gekozen: kies \"Mappen kiezen\""))
                     : (library.showsFolder !== "" ? qsTr("Geen series gevonden in ") + library.showsFolders.join(", ") : qsTr("Nog geen map met series gekozen: kies \"Mappen kiezen\""))
        onGridIndexChanged: if (!lib.restoring && !lib.overview) lib.savedIndex = gridIndex
        onCurrentChanged: extraTimer.restart()
        onActivated: (item) => lib.showDetail(item)
        onMenuRequested: (item) => lib.askTitle(item)
        onChipChosen: (key) => lib.choose(key)
        onMoreRequested: (key) => lib.choose(key)
        onTyped: (text) => searchBox.open(lib.searchText + text)
        onRailChosen: (action) => {
            if (action === "movies" || action === "shows") lib.switchSection(action)
            else if (action === "vod") vodScreen.open(lib.section === "shows" ? "show" : "movie")
            else if (action === "downloads") vodScreen.openDownloads(lib.vodKind)
            else if (action === "scan") {
                library.scan(false)
                if (lib.combined) vod.reload()
            }
            else if (action === "setup") setup.open(false)
            else lib.close()
        }

        PillButton {
            unit: lib.unit * 0.85
            checked: lib.searchText !== ""
            accent: browser.backdrop.accent
            icon: "\uE721"
            text: lib.searchText !== "" ? "\u201C" + lib.searchText + "\u201D" : qsTr("Zoeken")
            onClicked: searchBox.open()
        }
        PillButton {
            unit: lib.unit * 0.85
            visible: lib.genres.length > 0 || lib.genreFilter !== "" || (lib.combined && vod.genres.length > 0)
            checked: lib.genreFilter !== ""
            accent: browser.backdrop.accent
            icon: "\uE71C"
            text: lib.genreFilter === "" ? qsTr("Genre") : qsTr("Genre: ") + lib.genreName(lib.genreFilter)
            onClicked: lib.askGenre()
        }
        PillButton {
            unit: lib.unit * 0.85
            visible: !lib.overview || browser.classic
            icon: "\uE8CB"
            text: qsTr("Sorteren: ") + lib.sortLabel(lib.sortMode)
            onClicked: lib.cycleSort()
        }
    }

    // =====================================================================
    // Detailscherm
    // =====================================================================
    MediaDetail {
        id: page
        anchors.fill: parent
        visible: lib.detail !== null
        unit: lib.unit
        classic: root.classicMedia
        item: lib.detail
        meta: lib.detail ? [lib.detail.year, lib.detail.genres].filter(t => !!t).join("    ·    ") : ""
        note: lib.detail && lib.detail.maker ? lib.detail.makerLabel + ": " + lib.detail.maker : ""
        about: lib.detail ? lib.detail.overview || qsTr("Geen beschrijving gevonden.") : ""
        episodes: lib.detail && lib.detail.kind === "show" ? lib.detail.episodes || [] : []
        cast: lib.detail && lib.detail.cast ? lib.detail.cast : []
        facts: lib.factsOf(lib.detail)
        episodeTitle: (e) => e.code + (e.title ? "   " + e.title : "")
        episodeMeta: lib.episodeMeta
        onEpisodeChosen: (index) => lib.playFrom(index)

        PillButton {
            id: playButton
            unit: lib.unit
            primary: true
            accent: "white"
            icon: "\uE768"
            text: lib.continueInfo && lib.continueInfo.found ? lib.continueInfo.label
                  : (lib.detail && lib.detail.kind === "show" ? qsTr("Eerste aflevering afspelen") : qsTr("Afspelen"))
            onClicked: {
                if (!lib.detail) return
                if (lib.detail.kind !== "show") lib.play(lib.detail.path)
                else if (lib.detail.episodes.length > 0) lib.playFrom(lib.continueInfo && lib.continueInfo.found ? lib.continueInfo.index : 0)
            }
        }
        PillButton {
            unit: lib.unit
            visible: !!lib.continueInfo && lib.continueInfo.found === true
            icon: "\uE892"
            text: qsTr("Eerste aflevering")
            onClicked: lib.playFrom(0)
        }
        PillButton {
            unit: lib.unit
            icon: "\uE714"
            text: qsTr("Trailer")
            onClicked: {
                message.text = qsTr("Trailer zoeken…")
                messageTimer.restart()
                library.findTrailer(lib.detail)
            }
        }
        PillButton {
            unit: lib.unit
            readonly property bool listed: lib.detail !== null && (watchlist.revision, watchlist.hasTitle(lib.detail.path))
            icon: listed ? "\uE73E" : "\uE710"
            text: qsTr("Kijklijst")
            onClicked: lib.toggleWatchlist(lib.detail)
        }
        PillButton {
            id: moreButton
            unit: lib.unit
            visible: !profiles.kids
            icon: "\uE8B2"
            text: qsTr("Meer zoals dit")
            onClicked: root.openMore(lib.detail, moreButton)
        }
        PillButton {
            unit: lib.unit
            visible: lib.detail !== null && (resume.revision, resume.rowOf(lib.detail)) >= 0
            icon: "\uE74D"
            text: qsTr("Uit Verder kijken")
            onClicked: lib.forgetTitle(lib.detail)
        }
        ThumbButton {
            unit: lib.unit
            value: 1
            item: lib.detail
            accent: page.accent
            onRated: (text) => { message.text = text; messageTimer.restart() }
        }
        ThumbButton {
            unit: lib.unit
            value: -1
            item: lib.detail
            accent: page.accent
            onRated: (text) => { message.text = text; messageTimer.restart() }
        }
        PillButton {
            unit: lib.unit
            icon: "\uE72B"
            Accessible.name: qsTr("Terug")
            onClicked: lib.hideDetail()
        }
    }

    // --- Korte melding (afspelen) ---
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: lib.unit * 6
        width: message.implicitWidth + lib.unit * 6
        height: lib.unit * 7
        radius: height / 2
        color: "#e6000000"
        opacity: messageTimer.running ? 1 : 0
        visible: opacity > 0
        z: 10
        Behavior on opacity { NumberAnimation { duration: 200 } }
        Text {
            textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
            id: message
            anchors.centerIn: parent
            color: "white"
            font.pixelSize: (lib.unit * 2.6) * appModel.fontScale
        }
    }
    Timer { id: messageTimer; interval: 2500 }

    // --- Zoekvak: live filteren terwijl je typt (schermtoetsenbord of gewoon toetsenbord) ---
    FocusScope {
        id: searchBox
        anchors.fill: parent
        visible: false
        z: 20

        function open(start) {
            field.text = start !== undefined ? start : lib.searchText
            visible = true
            keyboard.forceActiveFocus()
        }
        function close() {
            visible = false
            if (lib.searchText === "" && lib.genreFilter === "") lib.overview = true
            browser.gridIndex = 0
            browser.focusContent()
        }

        Rectangle {
            anchors.fill: parent
            color: Qt.alpha(browser.backdrop.ambient, 0.96)
            MouseArea { anchors.fill: parent; onClicked: searchBox.close() }
        }

        Column {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.topMargin: lib.unit * 8
            anchors.leftMargin: lib.unit * 34
            spacing: lib.unit * 2.5

            Text {
                textFormat: Text.PlainText
                color: "white"
                font.pixelSize: (lib.unit * 3.4) * appModel.fontScale
                font.weight: Font.DemiBold
                text: (lib.section === "movies" ? qsTr("Zoek in films") : qsTr("Zoek in series"))
                      + "   ·   " + lib.items.length
            }
            Rectangle {
                width: keyboard.width
                height: lib.unit * 7
                radius: lib.unit * 1.8
                color: "#24ffffff"
                border.color: browser.backdrop.accent
                border.width: 2
                TextInput {
                    id: field
                    anchors.fill: parent
                    anchors.margins: lib.unit * 1.5
                    verticalAlignment: TextInput.AlignVCenter
                    color: "white"
                    font.pixelSize: (lib.unit * 3) * appModel.fontScale
                    onTextChanged: if (searchBox.visible) lib.setView(text, lib.sortMode, lib.genreFilter)
                }
                Text {
                    textFormat: Text.PlainText
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.leftMargin: lib.unit * 1.5
                    visible: field.text === ""
                    color: "#6f737a"
                    font.pixelSize: (lib.unit * 3) * appModel.fontScale
                    text: qsTr("Titel, jaar of genre")
                }
            }
            OnScreenKeyboard {
                id: keyboard
                unit: lib.unit
                target: field
                focus: true
                onAccepted: searchBox.close()
                onExitRight: searchBox.close()
            }
            Text {
                textFormat: Text.PlainText
                color: "#9fb4d0"
                font.pixelSize: (lib.unit * 2) * appModel.fontScale
                text: qsTr("OK of Terug: naar de resultaten.  Wissen: alles tonen.")
            }
        }
    }

    MenuOverlay {
        id: genreMenu
        z: 35
        onChosen: (action) => lib.chooseGenre(action)
    }
    MenuOverlay {
        id: titleMenu
        property var item: null
        z: 35
        onChosen: (action) => lib.handleTitle(action, item)
    }

    VodScreen {
        id: vodScreen
        unit: lib.unit
        // Zonder eigen mappen (of vanuit zoeken en live tv) is dit het hele scherm
        onClosed: {
            if (lib.vodOnly || !library.configured) {
                lib.close()
            } else if (lib.combined) {
                // Terug in het gezamenlijke overzicht; in de tussentijd kan er van Films naar Series zijn gewisseld
                lib.section = vod.kind === "show" ? "shows" : "movies"
                lib.loadProvider()
                browser.focusContent()
            } else {
                browser.focusRail()
            }
        }
        onSetupRequested: { vodScreen.shut(); lib.vodOnly = false; setup.open(!library.configured) }
    }

    LibrarySetup {
        id: setup
        onSaved: {
            lib.scannedThisSession = true
            browser.focusContent()
        }
        onCancelled: {
            if (!library.configured) {
                lib.close()
            } else {
                browser.focusContent()
            }
        }
    }
}
