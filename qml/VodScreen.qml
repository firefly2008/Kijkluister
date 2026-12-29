// Films en series van de tv-aanbieder (4.27.1): bladeren per categorie, zoeken, details en afspelen.
// Staat in LibraryScreen.qml; de gegevens komen uit vod.cpp, de vormgeving uit MediaBrowser.qml en MediaDetail.qml.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: vs

    property real unit: 10
    property var detail: null           // gekozen film of serie
    property bool loadingDetail: false
    property var progress: ({})
    property bool direct: false         // rechtstreeks bij een titel geopend (zoeken): Terug sluit alles
    readonly property var episodes: detail && detail.episodes ? detail.episodes : []
    readonly property bool playing: player.isOpen
    readonly property var player: vodPlayer
    readonly property var downloadList: downloadPanel
    readonly property alias browser: browser
    readonly property alias castNow: page.cast   // test
    function castPhotoReady(i) { const p = page.castView.itemAtIndex(i); return p !== null && p.photoReady }
    property bool overview: true        // rijen per categorie, of alles van een categorie
    property int revision: 0            // omhoog = rijen opnieuw vullen
    property var extra: ({})            // al opgehaalde beschrijving en beeld, per titel
    property var known: ({})            // tekst en beeld van TMDB in de gekozen taal, per titel
    property bool autoPlay: false       // meteen afspelen zodra de gegevens er zijn (Verder kijken op het startscherm)
    readonly property var sortModes: ["added", "title", "year", "rating", "genre"]
    signal closed()
    signal setupRequested()             // eigen mappen kiezen

    anchors.fill: parent
    visible: false
    z: 30

    Binding { target: downloads; property: "hideAdult"; value: parental.enabled && !parental.unlocked }
    // Veel abonnementen staan maar één verbinding toe: kijken en opnemen gaan voor
    Binding { target: downloads; property: "hold"; value: iptvScreen.playing || recorder.recording || deviceStream.active || channelTest.running || (vodPlayer.isOpen && !vodPlayer.local) }
    Binding { target: vod; property: "hideAdult"; value: parental.enabled && !parental.unlocked }

    // Met eigen bestanden erbij staat het overzicht in LibraryScreen (lib.combined): hier dan alleen een categorie of een titel
    readonly property bool combined: lib.combined && !lib.vodOnly
    readonly property string downloadsLabel: qsTr("Downloads") + (downloads.count > 0 ? " (" + downloads.count + ")" : "")
    property bool onlyDownloads: false  // rechtstreeks bij de downloads geopend: Terug sluit alles
    function openDownloads(kind) {
        open(kind)
        onlyDownloads = true
        downloadPanel.open()
    }
    function open(kind, item, playNow, category) {
        onlyDownloads = false
        direct = !!item
        detail = null
        visible = true
        vod.sort = appModel.setting("vodSort", "added")
        vod.open(kind)
        toOverview()
        if (category) vod.category = category
        browser.reset()
        if (item) {
            showDetail(item)
            autoPlay = playNow === true
        } else {
            browser.focusContent()
        }
        console.info("Vod screen", kind, vod.count, "titles")
    }
    function shut() {
        vodPlayer.shutDown()
        downloadMenu.visible = false
        titleMenu.visible = false
        episodeMenu.visible = false
        genreMenu.visible = false
        downloadPanel.visible = false
        searchBox.visible = false
        detail = null
        autoPlay = false
        visible = false
    }
    function back() {
        if (vodPlayer.isOpen) vodPlayer.back()
        else if (downloadMenu.visible) downloadMenu.back()
        else if (titleMenu.visible) titleMenu.back()
        else if (episodeMenu.visible) episodeMenu.back()
        else if (genreMenu.visible) genreMenu.back()
        else if (downloadPanel.visible) downloadPanel.back()
        else if (searchBox.visible) searchBox.close()
        else if (detail !== null && !direct) {
            detail = null
            autoPlay = false
            revision += 1                // "Verder kijken" kan veranderd zijn
            if (!overview && vod.search === "" && vod.category !== listed) toOverview()   // de lijst is leeg en dus weg
            browser.focusContent()
        } else if (!overview && !direct && (!combined || vod.search !== "")) {
            toOverview()
            browser.focusContent()
        } else {
            shut()
            closed()
        }
    }

    function toOverview() {
        vod.category = "Alles"           // wist ook het zoeken
        overview = !combined
    }
    readonly property var rows: {
        const own = ["Verder kijken", "Gevolgd"]
        const going = vod.categories.filter(c => own.includes(c)), rest = vod.categories.filter(c => !own.includes(c))
        return rest.length < 2 ? [] : going.concat(rest).map(c => ({ key: c, title: c === "Alles" ? qsTr("Nieuw toegevoegd") : categoryLabel(c) }))
    }
    Connections {
        target: vod
        function onLoaded(kind) { if (kind === vod.kind) vs.revision += 1 }
    }
    // Kinderslot aan of uit: ook de rijen opnieuw
    readonly property bool adultHidden: vod.hideAdult
    onAdultHiddenChanged: revision += 1
    function progressOf(item) {
        const p = vod.progressFor(item)
        return p.duration > 0 && !p.finished ? p.position / p.duration : -1
    }
    // Blijf je even op een titel staan, dan komen het brede beeld en de beschrijving erbij (hooguit één verzoek tegelijk)
    Timer {
        id: extraTimer
        interval: 900
        onTriggered: {
            const item = browser.current
            if (vs.visible && vs.detail === null && !vodPlayer.isOpen && item && item.key && !vs.extra[item.key]) vod.loadDetails(item)
        }
    }

    // "Alles", "Verder kijken" en "Gevolgd" komen uit vod.cpp; de rest zijn namen van de aanbieder
    function categoryLabel(name) {
        return name === "Alles" ? qsTr("Alles") : name === "Verder kijken" ? qsTr("Verder kijken") : name === "Gevolgd" ? qsTr("Je volgt") : name
    }
    // Vinkje op de poster van een film die je gezien hebt; bij een gevolgde serie het aantal nieuwe afleveringen
    function badgeOf(item) {
        if (!item || !item.key) return ""
        if (item.kind !== "show") return vod.isSeen(item) ? "✓" : ""
        const fresh = vod.freshCodes(item).length
        return fresh > 0 ? qsTr("%1 nieuw").arg(fresh) : ""
    }
    // Beschrijving in de gekozen taal gaat voor die van de aanbieder; jaar en score blijven van de aanbieder
    function enriched(item) {
        const found = item ? known[item.key] : undefined
        return found ? Object.assign({}, item, found, { backdrop: item.backdrop || found.backdrop || "" }) : item
    }
    function sortLabel(mode) {
        return mode === "title" ? qsTr("Titel") : mode === "year" ? qsTr("Jaar") : mode === "rating" ? qsTr("Score") : mode === "genre" ? qsTr("Genre") : qsTr("Nieuw toegevoegd")
    }
    // --- Genre kiezen binnen deze categorie of zoekopdracht; vanuit het overzicht: uit alles ---
    readonly property string genreText: {
        const found = vod.genres.find(g => g.key === vod.genre)
        return vod.genre === "" ? qsTr("Genre") : qsTr("Genre: ") + (found ? found.label : vod.genre)
    }
    function askGenre() {
        genreMenu.open(qsTr("Genre"), genreEntries(vod.genres, vod.genre), browser)
    }
    function genreEntries(list, chosen) {
        const row = (label, key) => ({ label: (key === chosen ? "✓  " : "") + label, action: "genre:" + key })
        return [row(qsTr("Alle genres"), "")].concat(list.map(g => row(g.label + "   (" + g.count + ")", g.key)), [{ label: qsTr("Terug"), action: "" }])
    }
    function chooseGenre(action) {
        if (!action.startsWith("genre:")) return
        const key = action.slice(6)
        if (key !== "") overview = false
        vod.genre = key
        browser.gridIndex = 0
        browser.focusContent()
        console.info("Vod genre", vod.count, "titles")
    }
    function metaLine(item) {
        if (!item || !item.title) return ""
        const parts = []
        if (item.rating > 0) parts.push("★ " + Number(item.rating).toFixed(1))
        if (item.year) parts.push(item.year)
        if (item.runtime) parts.push(qsTr("%1 min").arg(item.runtime))
        if (item.episodes) parts.push(item.episodes.length + (item.episodes.length === 1 ? qsTr(" aflevering") : qsTr(" afleveringen")))
        if (item.genres) parts.push(item.genres)
        else if (item.category) parts.push(item.category)
        return parts.join("    ·    ")
    }

    property bool infoAsked: false
    property string listed: ""          // categorie waar de titel in gekozen is
    function showDetail(item) {
        if (!item || !item.key) return
        listed = vod.category
        autoPlay = false
        detail = enriched(item)
        loadingDetail = true
        progress = vod.progressFor(item)
        vod.loadDetails(item)
        // Zonder jaar kan TMDB een andere film met dezelfde naam geven: dan eerst de gegevens van de aanbieder afwachten
        infoAsked = Number(item.year) > 0
        if (infoAsked && !item.adult) streams.info(item)
        playButton.forceActiveFocus()
    }
    Connections {
        target: vod
        function onDetailsReady(item) {
            const all = Object.assign({}, vs.extra)
            all[item.key] = item
            vs.extra = all
            if (vs.detail === null || item.key !== vs.detail.key || !vs.loadingDetail) return
            vs.loadingDetail = false
            vs.detail = vs.enriched(item)
            if (!vs.infoAsked && !item.adult) streams.info(item)
            vs.infoAsked = true
            vod.clearFresh(item)
            page.showEpisode(vs.resumeIndex())
            console.info("Vod detail", item.kind, "episodes", vs.episodes.length)
            if (vs.autoPlay) {
                vs.autoPlay = false
                if (vs.visible && !vodPlayer.isOpen) vs.play(false)
            }
        }
    }
    Connections {
        target: streams
        function onInfoFound(key, info) {
            const all = Object.assign({}, vs.known)
            all[key] = info
            vs.known = all
            if (vs.detail !== null && vs.detail.key === key) vs.detail = vs.enriched(vs.detail)
        }
        // Andere taal gekozen: opnieuw ophalen zodra een titel weer opengaat
        function onChanged() { vs.known = ({}) }
    }
    // Aflevering waar je was, of de volgende als die uit is; anders de eerste na wat je al gezien hebt
    function resumeIndex() {
        const i = episodes.findIndex(e => e.id === progress.episode)
        if (i >= 0) return progress.finished ? Math.min(i + 1, episodes.length - 1) : i
        let last = -1
        episodes.forEach((e, n) => { if (vod.isSeen(detail, e.id)) last = n })
        return Math.max(0, Math.min(last + 1, episodes.length - 1))
    }
    readonly property bool canResume: detail !== null && progress.position > 5
    function play(fromStart) {
        if (!detail) return
        if (detail.kind !== "show") vodPlayer.play(detail, {}, fromStart ? 0 : progress.position || 0)
        else if (episodes.length > 0) playEpisode(resumeIndex(), fromStart)
    }
    function playEpisode(index, fromStart) {
        const e = episodes[index]
        if (!e) return
        episodeList.currentIndex = index
        vodPlayer.play(detail, e, !fromStart && progress.episode === e.id && !progress.finished ? progress.position || 0 : 0)
    }
    function afterPlaying() {
        if (downloadPanel.visible) {
            downloadPanel.focusList()
            return
        }
        progress = detail ? vod.progressFor(detail) : ({})
        if (episodes.length > 0) episodeList.forceActiveFocus()
        else playButton.forceActiveFocus()
    }
    // --- Menuknop op een poster ---
    function askTitle(item) {
        if (!item || !item.key) return
        titleMenu.item = item
        titleMenu.open(item.title, titleEntries(item), browser)
    }
    function titleEntries(item) {
        const entries = []
        if (item.kind === "show") entries.push({ label: vod.follows(item) ? qsTr("Niet meer volgen") : qsTr("Volgen: melding bij nieuwe afleveringen"), action: "follow" })
        else entries.push({ label: vod.isSeen(item) ? qsTr("Markeren als niet gezien") : qsTr("Markeren als gezien"), action: "seen" })
        entries.push({ label: watchlist.hasTitle("vod:" + item.key) ? qsTr("Van kijklijst halen") : qsTr("＋  Op kijklijst"), action: "watchlist" })
        if (!item.adult) entries.push({ label: qsTr("Meer zoals dit"), action: "more" })
        if (vod.progressFor(item).when > 0) entries.push({ label: qsTr("Verwijderen uit Verder kijken"), action: "forget" })
        entries.push({ label: qsTr("Terug"), action: "" })
        return entries
    }
    function handleTitle(action, item) {
        if (action === "forget") forgetTitle(item)
        else if (action === "follow") toggleFollow(item)
        else if (action === "seen") toggleSeen(item)
        else if (action === "watchlist") toggleWatchlist(item)
        else if (action === "more") root.openMore(item, browser)
    }
    function toggleFollow(item) {
        // Vanaf de poster zijn de afleveringen er vaak nog niet: de eerste controle haalt ze op
        const on = vod.toggleFollow(extra[item.key] || item)
        if (on) vod.checkFollowed()
        root.showToast(on ? qsTr("Je krijgt een melding als er een nieuwe aflevering van %1 is").arg(item.title) : qsTr("Je volgt %1 niet meer").arg(item.title), 5000)
        settle()
    }
    function toggleWatchlist(item) {
        root.showToast(watchlist.toggleTitle(item) ? qsTr("Op je kijklijst gezet") : qsTr("Van je kijklijst gehaald"), 3000)
    }
    function toggleSeen(item, ids) {
        const list = ids || []
        const seen = list.length > 0 ? !list.every(id => vod.isSeen(item, id)) : !vod.isSeen(item)
        vod.setSeen(item, list, seen)
        root.showToast(seen ? qsTr("Gemarkeerd als gezien") : qsTr("Gemarkeerd als niet gezien"), 3000)
    }
    // Is de lijst waar je in stond leeg en dus weg, dan terug naar het overzicht
    function settle() {
        revision += 1
        if (detail === null && !overview && vod.search === "" && browser.gridCount === 0) {
            toOverview()
            browser.focusContent()
        }
    }
    // --- Uit Verder kijken halen: menuknop op een poster, of de knop bij de titel zelf ---
    function askForget(item) {
        if (!item || !item.key || !(vod.progressFor(item).when > 0)) return
        titleMenu.item = item
        titleMenu.open(item.title, [
            { label: qsTr("Verwijderen uit Verder kijken"), action: "forget" },
            { label: qsTr("Terug"), action: "" }
        ], detail !== null ? forgetButton : browser, qsTr("Kijkluister vergeet dan ook waar je gebleven was."))
    }
    function forgetTitle(item) {
        const index = browser.gridIndex, category = vod.category
        vod.forget(item)
        revision += 1
        if (detail !== null) {
            progress = vod.progressFor(detail)
            page.showEpisode(0)
            playButton.forceActiveFocus()
        } else {
            if (!overview && vod.search === "" && vod.category !== category) toOverview()   // de lijst is leeg en dus weg
            else browser.gridIndex = Math.min(index, vod.count - 1)
            browser.focusContent()
        }
        root.showToast(qsTr("Uit Verder kijken gehaald"), 3000)
    }
    // --- Downloaden om zonder internet te kijken ---
    function stateLabel(state) {
        return state === "done" ? qsTr("gedownload") : state === "active" ? qsTr("wordt gedownload") : state === "waiting" ? qsTr("in de wachtrij") : ""
    }
    // Menuknop op een aflevering: gezien of niet, en downloaden
    function askEpisode(index) {
        const e = detail ? episodes[index] : undefined
        if (!e) return
        const season = episodes.filter(x => x.season === e.season)
        const until = episodes.slice(0, index + 1)
        const entries = [{ label: vod.isSeen(detail, e.id) ? qsTr("Markeren als niet gezien") : qsTr("Markeren als gezien"), action: "seen:one" }]
        if (index > 0 && !until.every(x => vod.isSeen(detail, x.id))) entries.push({ label: qsTr("Alles tot en met deze gezien"), action: "seen:until" })
        entries.push({ label: (season.every(x => vod.isSeen(detail, x.id)) ? qsTr("Seizoen %1 niet gezien") : qsTr("Seizoen %1 gezien")).arg(e.season), action: "seen:season" })
        entries.push({ label: qsTr("Downloaden…"), action: "download" })
        entries.push({ label: qsTr("Terug"), action: "" })
        episodeMenu.index = index
        episodeMenu.open(e.code + (e.title ? "   " + e.title : ""), entries, episodeList)
    }
    function handleEpisode(action, index) {
        const e = detail ? episodes[index] : undefined
        if (!e) return
        if (action === "seen:one") toggleSeen(detail, [e.id])
        else if (action === "seen:until") toggleSeen(detail, episodes.slice(0, index + 1).map(x => x.id))
        else if (action === "seen:season") toggleSeen(detail, episodes.filter(x => x.season === e.season).map(x => x.id))
        else if (action === "download") askDownload(index)
    }
    function askDownload(index) {
        if (!detail) return
        const entries = []
        if (detail.kind !== "show") {
            entries.push({ label: qsTr("Downloaden"), action: "film" })
        } else {
            const e = episodes[index]
            if (!e) return
            const season = episodes.filter(x => x.season === e.season)
            entries.push({ label: qsTr("Aflevering ") + e.code, action: "episode:" + index })
            entries.push({ label: qsTr("Seizoen %1 (%2 afleveringen)").arg(e.season).arg(season.length), action: "season:" + e.season })
        }
        entries.push({ label: qsTr("Downloads bekijken"), action: "list" })
        entries.push({ label: qsTr("Terug"), action: "" })
        downloadMenu.open(detail.title, entries, episodes.length > 0 && episodeList.activeFocus ? episodeList : downloadButton,
                          qsTr("Download alleen als je abonnement dat toestaat. Het bestand komt in de map %1. Beveiligde titels kunnen niet.").arg(downloads.folder))
    }
    function handleDownload(action) {
        if (action === "list") {
            downloadPanel.open()
            return
        }
        if (!detail || action === "") return
        const wanted = action === "film" ? [{}] : action.startsWith("episode:") ? [episodes[parseInt(action.slice(8))]]
                     : episodes.filter(e => e.season === parseInt(action.slice(7)))
        let added = 0
        for (const e of wanted) if (downloads.add(detail, e)) added += 1
        root.showToast(added === 0 ? qsTr("Staat al bij je downloads") : added === 1 ? qsTr("Download toegevoegd") : qsTr("%1 downloads toegevoegd").arg(added), 4000)
    }
    function playDownload(job) {
        const p = vod.progressFor(job.item)
        const same = !job.episode.id || (p.episode === job.episode.id && !p.finished)
        vodPlayer.play(job.item, job.episode, same ? p.position || 0 : 0)
    }
    Connections {
        target: downloads
        function onDone(title) { root.showToast(qsTr("Download klaar: ") + title, 5000) }
        function onFailed(title, reason) { root.showToast(qsTr("Download mislukt: ") + title + ". " + reason, 7000) }
    }

    function choose(name) {
        if (name === "" && combined) {
            shut()
            closed()
            return
        }
        if (name === "") {
            toOverview()
        } else {
            vod.category = name
            overview = false
            browser.gridIndex = 0
        }
        browser.focusContent()
    }

    Rectangle { anchors.fill: parent; color: "#14161c" }
    MouseArea { anchors.fill: parent }        // niets doorlaten naar de bibliotheek eronder

    // =====================================================================
    // Overzicht
    // =====================================================================
    MediaBrowser {
        id: browser
        anchors.fill: parent
        visible: vs.detail === null
        focus: true
        unit: vs.unit
        hoverSelects: !searchBox.visible && vs.detail === null
        railItems: [
            { label: qsTr("Films"), glyph: "\uE8B2", action: "movie", active: vod.kind === "movie" },
            { label: qsTr("Series"), glyph: "\uE8FD", action: "show", active: vod.kind === "show" },
            { label: vs.downloadsLabel, glyph: "\uE896", action: "downloads" },
            { label: qsTr("Bijwerken"), glyph: "\uE72C", action: "reload" },
            { label: library.configured ? qsTr("Mappen kiezen") : qsTr("Eigen mappen kiezen"), glyph: "\uE8B7", action: "setup" },
            { label: qsTr("Terug"), glyph: "\uE72B", action: "back" }
        ]
        status: vod.status !== "" ? vod.status : (!vs.overview || classic) && vod.count > 0 ? qsTr("%1 titels").arg(vod.count) : ""
        chips: vod.categories.length < 2 ? [] : (classic ? [] : [{ label: qsTr("Overzicht"), key: "" }]).concat(vod.categories.map(c => ({ label: vs.categoryLabel(c), key: c })))
        chip: vs.overview && !classic ? "" : vod.search !== "" ? "\n" : vod.category
        classic: root.classicMedia
        overview: vs.overview && !classic
        rows: vs.rows
        itemsFor: (key, limit) => vod.rowItems(key, limit)
        revision: vs.revision
        gridModel: vs.overview && !classic ? [] : vod
        gridItemAt: (index) => vod.itemAt(index)
        progressOf: vs.progressOf
        badgeOf: vs.badgeOf
        badgeRevision: vod.watchRevision
        details: current && current.key && (vs.extra[current.key] || vs.known[current.key]) ? vs.enriched(vs.extra[current.key] || current) : null
        metaFor: vs.metaLine
        emptyText: vod.status !== "" ? vod.status : vod.search !== "" || vod.genre !== "" ? qsTr("Niets gevonden.")
                   : vod.kind === "show" ? qsTr("Je aanbieder heeft geen series.") : qsTr("Je aanbieder heeft geen films.")
        onCurrentChanged: extraTimer.restart()
        onActivated: (item) => vs.showDetail(item)
        onMenuRequested: (item) => vs.askTitle(item)
        onChipChosen: (key) => vs.choose(key)
        onMoreRequested: (key) => vs.choose(key)
        onTyped: (text) => searchBox.open(vod.search + text)
        onRailChosen: (action) => {
            if (action === "movie" || action === "show") { vs.switchKind(action); browser.focusContent() }
            else if (action === "downloads") downloadPanel.open()
            else if (action === "reload") vod.reload()
            else if (action === "setup") vs.setupRequested()
            else { vs.toOverview(); vs.back() }     // het menu links: meteen helemaal terug
        }

        PillButton {
            unit: vs.unit * 0.85
            checked: vod.search !== ""
            accent: browser.backdrop.accent
            icon: "\uE721"
            text: vod.search !== "" ? "\u201C" + vod.search + "\u201D" : qsTr("Zoeken")
            onClicked: searchBox.open()
        }
        PillButton {
            unit: vs.unit * 0.85
            visible: vod.genres.length > 0 || vod.genre !== ""
            checked: vod.genre !== ""
            accent: browser.backdrop.accent
            icon: "\uE71C"
            text: vs.genreText
            onClicked: vs.askGenre()
        }
        PillButton {
            unit: vs.unit * 0.85
            visible: !vs.overview || browser.classic
            icon: "\uE8CB"
            text: qsTr("Sorteren: ") + vs.sortLabel(vod.sort)
            onClicked: {
                vod.sort = vs.sortModes[(vs.sortModes.indexOf(vod.sort) + 1) % vs.sortModes.length]
                appModel.setSetting("vodSort", vod.sort)
                browser.gridIndex = 0
            }
        }
    }
    function switchKind(kind) {
        vod.open(kind)
        toOverview()
        revision += 1
        browser.reset()
    }

    // =====================================================================
    // Film of serie
    // =====================================================================
    MediaDetail {
        id: page
        anchors.fill: parent
        visible: vs.detail !== null
        unit: vs.unit
        classic: root.classicMedia
        item: vs.detail
        meta: vs.detail ? [vs.detail.year, vs.detail.genres].filter(t => !!t).join("    ·    ") : ""
        about: !vs.detail ? "" : vs.loadingDetail ? qsTr("Laden…")
               : vs.detail.overview || (vs.detail.failed ? qsTr("Je aanbieder geeft nu geen informatie over deze titel.") : qsTr("Geen beschrijving."))
        facts: {
            const d = vs.detail, out = []
            if (!d) return out
            if (d.rating > 0) out.push({ star: true, text: Number(d.rating).toFixed(1) })
            if (d.runtime) out.push({ glyph: "\uE823", text: qsTr("%1 min").arg(d.runtime) })
            if (vs.episodes.length > 0) {
                const seasons = new Set(vs.episodes.map(e => e.season)).size
                out.push({ glyph: "\uE8FD", text: seasons === 1 ? qsTr("1 seizoen") : qsTr("%1 seizoenen").arg(seasons) })
            }
            if (d.category) out.push({ glyph: "\uE7F4", text: d.category })
            return out
        }
        episodes: vs.episodes
        // Van TMDB met foto (streams.info); de aanbieder geeft alleen namen
        cast: vs.detail && vs.detail.cast && vs.detail.cast.length > 0 ? vs.detail.cast
            : vs.detail && vs.detail.castText ? String(vs.detail.castText).split(",").map(n => ({ name: n.trim() })).filter(c => c.name !== "") : []
        episodeTitle: (e) => ((vod.watchRevision, vs.detail !== null && vod.isSeen(vs.detail, e.id)) ? "✓  " : "") + e.code + (e.title ? "   " + e.title : "")
        episodeMeta: (e) => {
            const label = vs.detail ? vs.stateLabel((downloads.openCount, downloads.count, downloads.stateOf(vs.detail, e))) : ""
            return [e.runtime ? qsTr("%1 min").arg(e.runtime) : "", label].filter(t => t !== "").join("   ·   ")
        }
        episodeProgress: (e) => vs.progress.episode === e.id && !vs.progress.finished && vs.progress.duration > 0 ? vs.progress.position / vs.progress.duration : -1
        onEpisodeChosen: (index) => vs.playEpisode(index, false)
        onEpisodeMenu: (index) => vs.askEpisode(index)

        PillButton {
            id: playButton
            unit: vs.unit
            primary: true
            accent: "white"
            enabled: vs.detail !== null && (vs.detail.kind !== "show" || vs.episodes.length > 0)
            icon: "\uE768"
            text: {
                const e = vs.detail && vs.detail.kind === "show" ? vs.episodes[vs.resumeIndex()] : null
                const code = e && vs.progress.episode ? "  " + e.code : ""
                return vs.canResume ? qsTr("Verder kijken") + code + qsTr(" vanaf ") + vodPlayer.clock(vs.progress.position * 1000) : qsTr("Afspelen") + code
            }
            onClicked: vs.play(false)
        }
        PillButton {
            unit: vs.unit
            visible: vs.canResume
            icon: "\uE892"
            text: qsTr("Vanaf het begin")
            onClicked: vs.play(true)
        }
        PillButton {
            unit: vs.unit
            icon: "\uE714"
            text: qsTr("Trailer")
            onClicked: streams.trailer({ kind: vs.detail.kind, title: vs.detail.title, year: String(vs.detail.year || ""), tmdbId: vs.detail.tmdbId || 0 })
        }
        PillButton {
            unit: vs.unit
            visible: vs.detail !== null && vs.detail.kind === "show"
            enabled: !vs.loadingDetail
            checked: vs.detail !== null && (vod.watchRevision, vod.follows(vs.detail))
            accent: page.accent
            icon: checked ? "\uE73E" : "\uEA8F"
            text: checked ? qsTr("Je volgt deze serie") : qsTr("Volgen")
            onClicked: vs.toggleFollow(vs.detail)
        }
        PillButton {
            unit: vs.unit
            checked: vs.detail !== null && (watchlist.revision, watchlist.hasTitle("vod:" + vs.detail.key))
            accent: page.accent
            icon: checked ? "\uE73E" : "\uE710"
            text: qsTr("Kijklijst")
            onClicked: vs.toggleWatchlist(vs.detail)
        }
        ThumbButton {
            unit: vs.unit
            visible: vs.detail !== null && !vs.detail.adult
            value: 1
            item: vs.detail
            accent: page.accent
            onRated: (text) => root.showToast(text, 4000)
        }
        ThumbButton {
            unit: vs.unit
            visible: vs.detail !== null && !vs.detail.adult
            value: -1
            item: vs.detail
            accent: page.accent
            onRated: (text) => root.showToast(text, 4000)
        }
        PillButton {
            unit: vs.unit
            visible: vs.detail !== null && vs.detail.kind !== "show"
            checked: vs.detail !== null && (vod.watchRevision, vod.isSeen(vs.detail))
            accent: page.accent
            icon: checked ? "\uE73E" : "\uE7B3"
            text: checked ? qsTr("Gezien") : qsTr("Nog niet gezien")
            onClicked: vs.toggleSeen(vs.detail)
        }
        PillButton {
            id: moreButton
            unit: vs.unit
            visible: vs.detail !== null && !vs.detail.adult
            icon: "\uE8B2"
            text: qsTr("Meer zoals dit")
            onClicked: root.openMore(vs.detail, moreButton)
        }
        PillButton {
            id: downloadButton
            unit: vs.unit
            enabled: playButton.enabled && !vs.loadingDetail
            readonly property string label: vs.detail && vs.detail.kind !== "show" ? vs.stateLabel((downloads.openCount, downloads.count, downloads.stateOf(vs.detail))) : ""
            icon: "\uE896"
            text: label !== "" ? label : qsTr("Downloaden")
            onClicked: vs.askDownload(Math.max(0, episodeList.currentIndex))
        }
        PillButton {
            id: forgetButton
            unit: vs.unit
            visible: vs.progress.when > 0
            icon: "\uE74D"
            text: qsTr("Uit Verder kijken")
            onClicked: vs.askForget(vs.detail)
        }
        PillButton {
            unit: vs.unit
            icon: "\uE72B"
            Accessible.name: qsTr("Terug")
            onClicked: vs.back()
        }
    }
    readonly property var episodeList: page.episodeList

    // --- Zoeken met het schermtoetsenbord; resultaten lopen mee ---
    FocusScope {
        id: searchBox
        anchors.fill: parent
        visible: false
        z: 20
        function open(start) {
            field.text = start !== undefined ? start : vod.search
            visible = true
            vs.overview = false
            vod.search = field.text
            keyboard.forceActiveFocus()
        }
        function close() {
            visible = false
            if (field.text === "") vs.toOverview()
            else vod.search = field.text
            browser.gridIndex = 0
            browser.focusContent()
        }
        Rectangle {
            anchors.fill: parent
            color: Qt.alpha(browser.backdrop.ambient, 0.96)
            MouseArea { anchors.fill: parent; onClicked: searchBox.close() }
        }
        Column {
            x: vs.unit * 38
            y: vs.unit * 8
            spacing: vs.unit * 2.5
            Text {
                textFormat: Text.PlainText
                color: "white"
                font.pixelSize: (vs.unit * 3.4) * appModel.fontScale
                font.weight: Font.DemiBold
                text: (vod.kind === "show" ? qsTr("Zoek in series") : qsTr("Zoek in films")) + "   ·   " + vod.count
            }
            Rectangle {
                width: keyboard.width
                height: vs.unit * 7
                radius: vs.unit * 1.8
                color: "#24ffffff"
                border.color: browser.backdrop.accent
                border.width: 2
                TextInput {
                    id: field
                    anchors.fill: parent
                    anchors.margins: vs.unit * 1.5
                    verticalAlignment: TextInput.AlignVCenter
                    color: "white"
                    font.pixelSize: (vs.unit * 3) * appModel.fontScale
                    onTextChanged: if (searchBox.visible) searchDelay.restart()
                }
            }
            // Een grote lijst doorzoeken kost even: niet bij elke letter
            Timer { id: searchDelay; interval: 200; onTriggered: vod.search = field.text }
            OnScreenKeyboard {
                id: keyboard
                unit: vs.unit
                target: field
                focus: true
                onAccepted: searchBox.close()
                onExitRight: searchBox.close()
            }
            Text {
                textFormat: Text.PlainText
                color: "#9fb4d0"
                font.pixelSize: (vs.unit * 2) * appModel.fontScale
                text: qsTr("OK of Terug: naar de resultaten.  Wissen: alles tonen.")
            }
        }
    }

    VodDownloads {
        id: downloadPanel
        unit: vs.unit
        ambient: browser.backdrop.ambient
        accent: browser.backdrop.accent
        z: 25
        onPlayRequested: (job) => vs.playDownload(job)
        onClosed: if (vs.onlyDownloads) { vs.shut(); vs.closed() } else if (vs.detail !== null) downloadButton.forceActiveFocus(); else browser.focusContent()
    }
    MenuOverlay {
        id: downloadMenu
        z: 35
        onChosen: (action) => vs.handleDownload(action)
    }
    MenuOverlay {
        id: titleMenu
        property var item: null
        z: 35
        onChosen: (action) => vs.handleTitle(action, item)
    }
    MenuOverlay {
        id: genreMenu
        z: 35
        onChosen: (action) => vs.chooseGenre(action)
    }
    MenuOverlay {
        id: episodeMenu
        property int index: 0
        z: 35
        onChosen: (action) => vs.handleEpisode(action, index)
    }

    VodPlayer {
        id: vodPlayer
        unit: vs.unit
        z: 40
        nextLabel: {
            const n = vs.detail && episode.id && !downloadPanel.visible ? vs.episodes.findIndex(e => e.id === episode.id) + 1 : 0
            const e = n > 0 ? vs.episodes[n] : undefined
            return e ? e.code + (e.title ? "  " + e.title : "") : ""
        }
        onClosed: vs.afterPlaying()
        onEnded: {
            const next = vs.detail && episode.id && !downloadPanel.visible ? vs.episodes.findIndex(e => e.id === episode.id) + 1 : 0
            if (next > 0 && next < vs.episodes.length) {
                vs.progress = ({})
                vs.playEpisode(next, true)
            } else {
                shutDown()
                vs.afterPlaying()
            }
        }
    }
}
