// Startpagina van Bigscreen voor Windows: klok, snelknoppen en rijen onder elkaar
// (Video, Muziek, Podcasts, Media) die meescrollen. Volledig te bedienen met
// pijltjestoetsen, Enter en een gamepad.
// Eigen QtQuick-versie van containments/homescreen (die aan Plasma vastzit).
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Dialogs
import QtQuick.Effects

Rectangle {
    id: root

    readonly property real unit: height / 100
    readonly property int columns: unit > 0 ? Math.max(4, Math.floor(width / (unit * 25))) : 5

    // Model en rij van de tegel waarvoor het aanpas-menu of de bestandskiezer open staat
    property var editModel: appModel
    property int editRow: -1

    color: skinBg

    // Typen op het startscherm: meteen zoeken
    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_HomePage) {
            goHomeScreen()
            event.accepted = true
            return
        }
        if (musicScreen.mediaKey(event.key)) {   // eigen muziek op de achtergrond
            event.accepted = true
            return
        }
        const overlayOpen = iptvScreen.visible || libraryScreen.visible || frameScreen.visible || radioPlayer.visible || musicScreen.visible || menu.visible
                            || picker.visible || welcomeOverlay.visible || addOverlay.visible || pinPad.visible || placesPicker.visible
                            || resumeScreen.visible || releaseInfo.visible || helpOverlay.visible || weatherOverlay.visible || teletextScreen.visible || streamScreen.visible || moreScreen.visible || powerOffCard.visible || youtubeScreen.visible || filmsScreen.visible || remoteOverlay.visible || kidsLock.visible || sidebar.shown
                            || passwordBox.visible || undoBar.visible
        // F3 (of Zoeken op de telefoon): zoekscherm
        if (!overlayOpen && (event.key === Qt.Key_F3 || event.key === Qt.Key_Search)) {
            root.openPicker("all", qsTr("Zoeken"), root.currentSection ? root.currentSection.grid : quickRow)
            event.accepted = true
            return
        }
        // Cijfers 1-9: tegel 1-9 van de bovenste rij openen
        if (!overlayOpen && event.text.length === 1 && /[1-9]/.test(event.text) && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier))) {
            const top = sectionDefs.length > 0 ? sectionDefs[0].model : null
            const n = parseInt(event.text) - 1
            if (top && n < top.count) {
                console.info("Number key", event.text, top.nameAt(n))
                launch(top, n)
            }
            event.accepted = true
            return
        }
        if (!overlayOpen && event.text.length === 1 && /[a-zA-Z0]/.test(event.text) && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier))) {
            root.openPicker("all", qsTr("Zoeken"), root.currentSection ? root.currentSection.grid : quickRow, event.text)
            event.accepted = true
        }
    }

    // De rijen op de startpagina, van boven naar beneden
    // Rijen in de volgorde die je zelf kiest (Menu op een tegel: Rij omhoog/omlaag).
    // Standaard staat Verder kijken onder Media.
    readonly property var allSectionDefs: [
        { title: "Vaak gebruikt", label: qsTr("Vaak gebruikt"), model: usage },
        { title: "Nu op tv", label: qsTr("Nu op tv"), model: nowTv },
        { title: "Aanbevolen op tv", label: qsTr("Aanbevolen op tv"), model: recommended },
        { title: "Kijklijst", label: qsTr("Kijklijst"), model: watchlist },
        { title: "Opnames", label: qsTr("Opnames"), model: recordings },
        { title: "Video", label: qsTr("Video"), model: webVideo },
        { title: "Muziek", label: qsTr("Muziek"), model: webMusic },
        { title: "Radio", label: qsTr("Radio"), model: radio },
        { title: "Mijn podcasts", label: qsTr("Mijn podcasts"), model: podcasts },
        { title: "Podcasts", label: qsTr("Podcasts"), model: webPodcasts },
        { title: "Nieuws", label: qsTr("Nieuws"), model: webNews },
        { title: "Media", label: qsTr("Media"), model: appModel }
    ]
    // Layout: "classic" (rijen onder elkaar) of "tabs" (tabbladen bovenin, rijen die zijwaarts scrollen).
    // Per profiel instelbaar via Instellingen; in de rooktests gebruiken alleen de tabs-tests de tabbladen.
    property string layoutName: appModel.setting("layout", themed ? "tabs" : "classic")   // de thema's horen bij tabbladen
    readonly property bool tabsMode: (selfTest === "" || selfTest === "thema" || selfTest === "menus" || selfTest.indexOf("tabs") === 0) && layoutName === "tabs"
    property int tab: 0

    // Thema (skin): verandert kleuren en vorm van de balken en tegels, los van de layout
    // (werkt zowel bij Klassiek als bij Tabbladen). "standaard" = huidig uiterlijk, ongewijzigd.
    property string skinName: appModel.setting("skin", "standaard")
    readonly property bool skinApple: skinName === "appletv"
    readonly property bool skinGoogle: skinName === "googletv"
    readonly property bool themed: skinApple || skinGoogle
    // 4.31: de nieuwste films en series van de tv-aanbieder als achtergrond (showcase.cpp), met de titel groot erboven.
    // Niet in het kinderprofiel, en niet zolang Films achter het kinderslot zit
    property int parentalRevision: 0
    Connections { target: parental; function onChanged() { root.parentalRevision++ } }
    // 4.36: Apple TV-thema met een lucht die het tijdstip en het weer volgt, in plaats van films en series of een andere achtergrond
    readonly property bool skyOn: { settingsRevision; return skinApple && appModel.setting("skyBackground", false) }
    function setLiving(scene) {
        if (skyOn) appModel.setSetting("skyBackground", false)      // anders zie je de nieuwe keuze niet
        appModel.setSetting("livingBackground", scene)
    }
    readonly property bool showcaseWanted: {
        settingsRevision; parentalRevision
        return themed && !skyOn && !profiles.kids && (selfTest === "" || selfTest === "thema") && appModel.setting("showcase", true) && !parental.needsPin("bigscreen:movies")
    }
    Binding { target: showcase; property: "active"; value: root.showcaseWanted }
    readonly property bool showcaseOn: showcaseWanted && showcase.items.length > 0
    readonly property bool heroHere: showcaseOn && (!tabsMode || tabId() === "foryou")
    // Lager op de pagina klapt de grote titel in, zodat er meer rijen in beeld zijn
    readonly property bool heroOpen: heroHere && !(currentSection !== null && currentSection.index > 0
                                                   && !themeHero.activeFocus && !tabList.activeFocus && !quickRow.activeFocus && !weatherLabel.activeFocus)
    // Wat er achter melkglas te zien is
    readonly property Item glassBehind: !skinApple ? null : showcaseOn ? showcaseBackdrop : livingBackground.shown ? livingBackground : null
    // Rijen met apps, zenders en diensten krijgen in een thema ronde iconen of brede logotegels; de rest zijn kaarten met beeld
    function appLook(model) {
        const apps = model === usage || model === radio || model === podcasts || model === appModel || webModels.indexOf(model) >= 0
        return !themed || !apps ? "" : skinGoogle ? "round" : "wide"
    }
    // Eén rij die zijwaarts schuift. Apps staan onder elkaar bij Apple TV, en bij Google TV op het tabblad Apps
    function stripFor(model) {
        const look = appLook(model)
        return look === "" ? tabsMode || themed : look === "round" && !(tabsMode && tabId() === "apps")
    }
    function columnsFor(model) {
        const look = appLook(model)
        return look === "" ? columns : look === "wide" ? Math.max(3, Math.min(6, Math.floor(width / (unit * 24)))) : Math.max(4, Math.floor(width / (unit * 17.5)))
    }
    readonly property color skinBg: skinApple ? "#000000" : skinGoogle ? "#10131a" : "#0b0c0f"
    function skinLabel(name) {
        const n = name === undefined ? skinName : name
        return n === "appletv" ? "Apple TV" : n === "googletv" ? "Google TV" : qsTr("Standaard")
    }
    readonly property var tabDefs: [
        { id: "foryou", label: qsTr("Voor jou"), titles: ["Verder kijken", "Kijklijst", "Aanbevolen op tv", "Nu op tv", "Vaak gebruikt"] },
        { id: "tv", label: qsTr("TV & Gids"), titles: ["Nu op tv", "Aanbevolen op tv", "Opnames"] },
        { id: "films", label: qsTr("Films & Series"), titles: ["Verder kijken", "Kijklijst"] },
        { id: "apps", label: qsTr("Apps"), titles: ["Video", "Media"] },
        { id: "listen", label: qsTr("Luisteren"), titles: ["Radio", "Mijn podcasts", "Muziek", "Podcasts"] },
        { id: "news", label: qsTr("Nieuws"), titles: ["Nieuws"] }
    ]
    readonly property var tabPool: allSectionDefs.concat([{ title: "Verder kijken", label: qsTr("Verder kijken"), model: resume }])
    function sectionShown(d) {
        return d.model === usage ? usage.count >= 3 && (selfTest === "" || selfTest === "usage")
             : d.model === nowTv ? nowTv.count > 0 && (selfTest === "" || selfTest === "nowtv" || selfTest === "thema" || selfTest.indexOf("tabs") === 0)
             : d.model === recommended ? recommended.count > 0 && (selfTest === "" || selfTest === "recommend")
             : d.model === watchlist ? watchlist.count > 0 && (selfTest === "" || selfTest === "watchlist" || selfTest === "thema")
             : d.model === recordings ? recordings.count > 0 && (selfTest === "" || selfTest === "recordingsrow")
             : d.model === podcasts ? selfTest === "" || selfTest === "podcastfeed"
             : d.model.count > 0
    }
    function tabSections(t) {
        const pick = (titles) => titles.map(n => tabPool.find(d => d.title === n)).filter(d => d && sectionShown(d))
        const list = pick(t.titles)
        // Voor jou nog leeg (geen geschiedenis, geen favoriete zenders): dan de eigen tegels
        return list.length === 0 && t.id === "foryou" ? pick(["Media"]) : list
    }
    // Tabs zonder inhoud verdwijnen (TV & Gids en Films & Series blijven: daar staan knoppen)
    readonly property var visibleTabs: tabDefs.filter(t => t.id === "foryou" || t.id === "tv" || t.id === "films" || tabSections(t).length > 0)
    readonly property var sectionDefs: {
        if (tabsMode) {
            const t = visibleTabs[Math.min(tab, visibleTabs.length - 1)]
            return t ? tabSections(t) : []
        }
        const order = appModel.sectionOrder
        // (In de rooktests alleen bij de test "usage", zodat de rijvolgorde van andere tests klopt)
        const defs = allSectionDefs.filter(d => sectionShown(d) && !(d.model === nowTv && selfTest.indexOf("tabs") === 0))
        const rank = (d) => { const i = order.indexOf(d.title); return i >= 0 ? i : 100 + allSectionDefs.indexOf(d) }
        return defs.slice().sort((a, b) => rank(a) - rank(b))
    }
    function selectTab(i) {
        if (i === tab || i < 0 || i >= visibleTabs.length) return
        // De rijen worden opnieuw gemaakt: eerst loslaten, de focus blijft op de tabbalk
        currentSection = null
        tab = i
        page.contentY = 0
    }
    function tabId() {
        const t = visibleTabs[Math.min(tab, visibleTabs.length - 1)]
        return t ? t.id : ""
    }
    // Van de tabbalk naar de inhoud van het tabblad
    function enterTabContent() {
        if (tabId() === "tv") liveButton.forceActiveFocus()
        else if (tabId() === "films") homeTabs.filmsButton.forceActiveFocus()
        else if (heroHere) themeHero.enter()
        else focusSection(0, 0, false)
    }
    // Boven de eerste rij: terug naar de tabbalk (of de knoppen op het tv-tabblad)
    function focusTabTop() {
        if (tabId() === "tv") liveButton.forceActiveFocus()
        else if (tabId() === "films") homeTabs.filmsButton.forceActiveFocus()
        else if (heroHere) themeHero.enter()
        else tabList.forceActiveFocus()
    }
    function openLiveTv() {
        const go = () => { radioPlayer.stopPlayback(); iptvScreen.open(liveButton) }
        if (parental.needsPin("bigscreen:iptv")) {
            pinPad.ask(qsTr("Live tv is vergrendeld"), qsTr("Vul de pincode van het kinderslot in."), (pin) => { if (!parental.check(pin)) return false; go(); return true }, liveButton)
        } else {
            go()
        }
    }
    function openTvGuide() {
        const go = () => {
            radioPlayer.stopPlayback()
            iptvScreen.open(liveButton)
            if (iptv.sources.length > 0) iptvScreen.openGrid()
        }
        if (parental.needsPin("bigscreen:iptv")) {
            pinPad.ask(qsTr("Live tv is vergrendeld"), qsTr("Vul de pincode van het kinderslot in."), (pin) => { if (!parental.check(pin)) return false; go(); return true }, liveButton)
        } else {
            go()
        }
    }
    function moveSection(model, step) {
        const titles = allSectionDefs.slice().sort((a, b) => {
            const order = appModel.sectionOrder
            const ra = order.indexOf(a.title) >= 0 ? order.indexOf(a.title) : 100 + allSectionDefs.indexOf(a)
            const rb = order.indexOf(b.title) >= 0 ? order.indexOf(b.title) : 100 + allSectionDefs.indexOf(b)
            return ra - rb
        }).map(d => d.title)
        const title = allSectionDefs.find(d => d.model === model).title
        // Over verborgen rijen (lege Verder kijken) heen springen
        const visible = sectionDefs.map(d => d.title)
        const vi = visible.indexOf(title)
        const target = visible[vi + step]
        if (target === undefined) return
        titles.splice(titles.indexOf(title), 1)
        titles.splice(titles.indexOf(target) + (step > 0 ? 1 : 0), 0, title)
        appModel.sectionOrder = titles
        showToast(qsTr("Rij ") + title + (step < 0 ? qsTr(" staat nu hoger") : qsTr(" staat nu lager")))
        Qt.callLater(() => { const sec = sectionFor(model); if (sec) sec.grid.forceActiveFocus() })
    }
    // Categorie van een rij (voor Vaak gebruikt en inklappen)
    function categoryOf(model) {
        return model === appModel ? "media" : model === webVideo ? "video" : model === webMusic ? "muziek"
             : model === webPodcasts ? "podcasts" : model === webNews ? "nieuws" : model === radio ? "radio" : ""
    }
    // Rij ingeklapt? Zelf ingeklapt, of (automatisch) twee weken niet gebruikt
    property int settingsRevision: 0
    Connections { target: appModel; function onSettingsChanged() { root.settingsRevision++ } }
    function isCollapsed(title, model) {
        settingsRevision
        // Lege lijst komt uit het ini-bestand als "ongeldig" terug, één naam als tekst
        const asList = (v) => !v ? [] : typeof v === "string" ? [v] : v
        const manual = asList(appModel.setting("collapsed", []))
        const expanded = asList(appModel.setting("expanded", []))
        if (manual.indexOf(title) >= 0) return true
        if (expanded.indexOf(title) >= 0 || model === usage || model === appModel || model === nowTv || model === recommended || model === watchlist) return false
        return appModel.setting("autoCollapse", true) && usage.daysUnused(categoryOf(model)) > 14
    }
    function toggleCollapsed(model) {
        const title = allSectionDefs.find(d => d.model === model).title
        const now = isCollapsed(title, model)
        const asList = (v) => !v ? [] : typeof v === "string" ? [v] : v
        let manual = asList(appModel.setting("collapsed", [])).filter(t => t !== title)
        let expanded = asList(appModel.setting("expanded", [])).filter(t => t !== title)
        if (now) expanded.push(title); else manual.push(title)
        appModel.setSetting("collapsed", manual)
        appModel.setSetting("expanded", expanded)
        showToast(now ? qsTr("Rij ") + title + qsTr(" staat weer open") : qsTr("Rij ") + title + qsTr(" is ingeklapt (kies hem om te openen)"))
    }
    // Alles om deze tegel en zijn rij te verplaatsen (menu Verplaatsen); row -1 = alleen de rij
    function moveEntries(model, row) {
        const visible = sectionDefs.map(d => d.model)
        const i = visible.indexOf(model)
        const entries = []
        for (const dir of ["left", "right", "up", "down"]) {
            if (row >= 0 && root.moveLimit(model, row, dir) > 0) entries.push({ label: root.moveLabels[dir] + "…", action: "move-" + dir })
        }
        if (i > 0) entries.push({ label: qsTr("Hele rij omhoog"), action: "section-up" })
        if (i >= 0 && i < visible.length - 1) entries.push({ label: qsTr("Hele rij omlaag"), action: "section-down" })
        return entries
    }
    property int arrangeRow: -1
    function arrangeEntries(model, row) {
        arrangeRow = row
        const entries = moveEntries(model, row).length > 0 ? [{ label: qsTr("Verplaatsen…"), action: "move-menu" }] : []
        const def = allSectionDefs.find(d => d.model === model)
        if (def && model !== usage && !tabsMode) entries.push({ label: isCollapsed(def.title, model) ? qsTr("Rij uitklappen") : qsTr("Rij inklappen"), action: "section-collapse" })
        return entries
    }
    readonly property var webModels: [webVideo, webMusic, webPodcasts, webNews]
    // Rij "Verder kijken" verschijnt of verdwijnt: de rijen worden opnieuw gemaakt, focus terugzetten
    onSectionDefsChanged: Qt.callLater(() => {
        if (!frameScreen.visible && !iptvScreen.visible && !libraryScreen.visible && !radioPlayer.visible && !musicScreen.visible && !weatherOverlay.visible && !teletextScreen.visible && !youtubeScreen.visible && !filmsScreen.visible && !weatherLabel.activeFocus && root.currentSection === null
                && !quickRow.activeFocus && !themeHero.activeFocus && !sidebar.shown && !tabList.activeFocus && !homeTabs.buttonFocused && !liveButton.activeFocus && !guideButton.activeFocus && !teletextButton.activeFocus && !homeTabs.tvFilmsButton.activeFocus
                && !menu.visible && !welcomeOverlay.visible && !addOverlay.visible && !undoBar.visible && !passwordBox.visible) {
            focusSection(0, 0, false)
        }
    })

    // Rij en tegel die nu focus hebben
    property Item currentSection: null
    readonly property var focusModel: currentSection !== null && currentSection.grid.activeFocus ? currentSection.model : null
    readonly property int focusRow: focusModel ? currentSection.grid.currentIndex : -1
    readonly property bool focusIsWeb: focusModel ? focusModel !== appModel : false

    // Muis telt alleen als hij echt bewogen is, niet als tegels onder een stilstaande
    // cursor doorschuiven tijdens het scrollen met pijltjes of controller
    property double lastMouseMove: 0
    function mouseMoved() { return Date.now() - lastMouseMove < 400 }
    function mouseActive() {
        // Muis boven een volledig scherm (schilderij, live tv, bibliotheek): de tegels
        // eronder mogen dan geen focus pakken, anders werken Esc/B niet meer
        if (sidebar.shown || frameScreen.visible || iptvScreen.visible || libraryScreen.visible || radioPlayer.visible || musicScreen.visible || weatherOverlay.visible || teletextScreen.visible || youtubeScreen.visible || filmsScreen.visible) {
            return false
        }
        return mouseMoved()
    }

    // Naam en soort van de tegel die nu focus heeft (voor het grote tekstvlak bovenaan)
    readonly property string focusName: focusModel ? focusModel.nameAt(focusRow)
                                       : quickRow.activeFocus ? quickRow.model.get(quickRow.currentIndex).label : ""
    readonly property string focusKind: focusModel ? currentSection.title
                                       : quickRow.activeFocus ? quickRow.model.get(quickRow.currentIndex).about : ""
    // (revision in de binding: opnieuw opvragen zodra een logo binnen is of wijzigt)
    readonly property string focusIconRaw: focusModel ? (focusModel.revision, focusModel.iconAt(focusRow)) : ""
    // Pictogrammen uit het lettertype (Films, Series) niet als afbeelding laden
    readonly property string focusIcon: focusIconRaw.startsWith("glyph:") ? "" : focusIconRaw
    // Vaag achter de rijen: niet voor onze eigen getekende tegels (Live tv, Films & Series), dat wordt een vlek
    readonly property string focusArt: focusIcon.startsWith("qrc:") ? "" : focusIcon
    // Achtergrondkleur: de kleur van het logo van de dienst met focus
    readonly property color accent: focusIsWeb && focusRow >= 0 ? (focusModel.revision, focusModel.accentAt(focusRow)) : "#1d3557"

    MouseArea {
        anchors.fill: parent
        z: 1000
        acceptedButtons: Qt.NoButton
        hoverEnabled: true
        onPositionChanged: root.lastMouseMove = Date.now()
    }
    readonly property bool heroShown: appModel.showHero

    // Achtergrond: neemt de kleur van de gekozen streamingdienst aan, naar onder donker
    Rectangle {
        anchors.fill: parent
        visible: appModel.background === "" && !livingBackground.shown
        color: root.accent
        Behavior on color { ColorAnimation { duration: 450 } }
        // Meebewegende achtergrond: het logo van de gekozen tegel, groot en wazig (zoals Apple TV)
        Image {
            id: ambientIcon
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.rightMargin: -parent.width * 0.05
            width: parent.width * 0.55
            height: width
            source: root.focusArt
            fillMode: Image.PreserveAspectFit
            sourceSize: Qt.size(256, 256)
            asynchronous: true
            visible: false
        }
        // Eén keer vervagen en als plaatje bewaren (layer): anders rekent de vervaging bij elk videobeeld mee.
        // Verborgen zolang een volledig scherm (tv, bibliotheek, schilderij, radio) open is.
        Item {
            anchors.fill: ambientIcon
            visible: !(iptvScreen.visible || libraryScreen.visible || frameScreen.visible || radioPlayer.visible || musicScreen.visible)
            layer.enabled: visible
            opacity: root.focusArt !== "" ? 0.28 : 0
            Behavior on opacity { NumberAnimation { duration: 450 } }
            MultiEffect {
                anchors.fill: parent
                source: ambientIcon
                blurEnabled: true
                blur: 1.0
                blurMax: 32
            }
        }
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#300b0c0f" }
                GradientStop { position: 0.45; color: "#b00b0c0f" }
                GradientStop { position: 1.0; color: "#f20b0c0f" }
            }
        }
    }

    function sectionFor(model) {
        for (let i = 0; i < sections.count; ++i) {
            const item = sections.itemAt(i)
            if (item && item.model === model) {
                return item
            }
        }
        return null
    }

    // Zender kijken vanuit Nu op tv, een herinnering of het zoekscherm (met kinderslot)
    // programme (4.25): die uitzending vanaf het begin in plaats van live
    function watchChannel(url, back, programme) {
        const playChannel = () => {
            radioPlayer.stopPlayback()
            iptvScreen.open(back || mediaGrid())
            let row = iptv.rowOf(url)
            if (row < 0) row = iptv.showChannel(url)
            if (row >= 0 && programme) iptvScreen.startReplay(row, programme)
            else if (row >= 0) iptvScreen.play(row)
        }
        if (parental.needsPin("bigscreen:iptv")) {
            pinPad.ask(qsTr("Live tv is vergrendeld"), qsTr("Vul de pincode van het kinderslot in."), (pin) => { if (!parental.check(pin)) return false; playChannel(); return true }, back || quickRow)
        } else {
            playChannel()
        }
    }

    function mediaGrid() {
        const media = sectionFor(appModel)
        return media ? media.grid : quickRow
    }

    // Focus naar rij i; lege (verborgen) rijen worden overgeslagen
    function focusSection(i, column, fromBelow) {
        while (i >= 0 && i < sections.count) {
            const item = sections.itemAt(i)
            if (item && item.enter(column, fromBelow)) {
                return
            }
            i += fromBelow ? -1 : 1
        }
        if (i < 0) {
            if (root.tabsMode) root.focusTabTop()
            else if (root.heroHere) themeHero.enter()
            else quickRow.forceActiveFocus()
            page.contentY = 0
        }
    }

    // Pagina zo scrollen dat de gekozen tegel (en bij de eerste rij de titel) in beeld is
    function scrollTo(section) {
        const g = section.grid
        const row = section.strip ? 0 : Math.floor(Math.max(0, g.currentIndex) / section.columns)
        const top = row === 0 ? section.y : section.y + g.y + g.topMargin + row * g.cellHeight - root.unit * 2
        const bottom = section.y + g.y + g.topMargin + (row + 1) * g.cellHeight + root.unit * 2
        if (top < page.contentY) {
            page.contentY = Math.max(0, top)
        } else if (bottom > page.contentY + page.height) {
            page.contentY = Math.max(0, Math.min(page.contentHeight - page.height, bottom - page.height))
        }
    }

    // YouTube-/Netflix-knop van de afstandsbediening: tegel met die naam openen
    function launchByName(name) {
        const wanted = String(name).toLowerCase()
        for (let i = 0; i < allSectionDefs.length; ++i) {
            const m = allSectionDefs[i].model
            if (!m || m === usage || m === nowTv || m === recommended || m === watchlist || !m.nameAt) continue
            for (let r = 0; r < m.count; ++r) {
                if (String(m.nameAt(r)).toLowerCase() === wanted) {
                    console.info("Service key:", name)
                    launch(m, r)
                    return true
                }
            }
        }
        showToast(qsTr("Geen tegel %1 gevonden").arg(name))
        return false
    }

    function launchWatchlist(row) {
        const it = watchlist.itemAt(row)
        const back = sectionFor(watchlist) ? sectionFor(watchlist).grid : quickRow
        if (it.kind === "movie" || it.kind === "show") {
            const found = (it.kind === "show" ? library.shows : library.movies).find(m => m.path === it.key)
            if (found) openLibraryItem(found, back)
            else showToast(it.title + qsTr(" staat niet meer in Films & Series"), 5000)
        } else if (it.kind === "vod") {
            openVod(it.item.kind, back, it.item)
        } else if (it.isNow) {
            watchChannel(it.url, back)
        } else if (it.found && it.canReplay) {
            watchChannel(it.url, back, it)
        } else if (it.found && it.startSecs > Date.now() / 1000) {
            iptv.toggleReminder(it.channel, it.url, it.logo || "", it.title, it.startSecs)
            showToast(iptv.isReminder(it.url, it.startSecs) ? qsTr("🔔 Herinnering: ") + it.title + "  ·  " + it.time : qsTr("Herinnering weg: ") + it.title, 5000)
        } else {
            showToast(it.title + qsTr(" staat nog niet in de tv-gids. Mirasono blijft zoeken."), 5000)
        }
    }

    function openLibraryItem(item, back) {
        const open = () => {
            libraryScreen.open(item.kind === "show" ? "shows" : "movies", back || mediaGrid())
            libraryScreen.showDetail(item)
        }
        if (parental.needsPin("bigscreen:movies")) {
            pinPad.ask(item.title + qsTr(" is vergrendeld"), qsTr("Vul de pincode van het kinderslot in."), (pin) => { if (!parental.check(pin)) return false; open(); return true }, back || quickRow)
        } else {
            open()
        }
    }

    // 4.27.1: films en series van de tv-aanbieder; item = meteen deze titel
    property bool vodFromTv: false
    function openVod(kind, back, item, playNow) {
        const fromTv = iptvScreen.visible
        const open = () => {
            if (fromTv) iptvScreen.close()
            vodFromTv = fromTv
            // Zonder titel: het gewone scherm, met de eigen bestanden erbij
            if (!item && libraryScreen.combined) libraryScreen.open(kind === "show" ? "shows" : "movies", fromTv ? mediaGrid() : back)
            else libraryScreen.openVod(kind, fromTv ? mediaGrid() : back, item, playNow)
        }
        if (parental.needsPin("bigscreen:movies")) {
            pinPad.ask((item ? item.title : qsTr("Films & Series")) + (item ? qsTr(" is vergrendeld") : qsTr(" zijn vergrendeld")), qsTr("Vul de pincode van het kinderslot in."),
                       (pin) => { if (!parental.check(pin)) return false; open(); return true }, back || quickRow)
        } else {
            open()
        }
    }

    // 4.29: titel van de tv-aanbieder uit Verder kijken. Een nieuwe aflevering kies je zelf, de rest speelt meteen verder
    Connections {
        target: resume
        function onVodRequested(item) {
            const back = resumeScreen.visible ? mediaGrid() : root.menuFocus()
            resumeScreen.visible = false
            root.openVod(item.kind, back, item, vod.freshCodes(item).length === 0)
        }
    }
    Binding { target: resume; property: "withVod"; value: !profiles.kids }
    Binding { target: recommended; property: "withVod"; value: !profiles.kids }
    Binding { target: watchlist; property: "hideAdult"; value: parental.enabled && !parental.unlocked }
    // 4.29: gevolgde series: is er een nieuwe aflevering bij de aanbieder?
    Timer {
        interval: 30 * 60000
        repeat: true
        running: selfTest === "" && !profiles.kids
        onTriggered: vod.checkFollowed()
        Component.onCompleted: if (running) followStart.start()
    }
    Timer { id: followStart; interval: 20000; onTriggered: vod.checkFollowed() }
    Connections {
        target: vod
        function onNewEpisodes(item, codes) {
            if (profiles.kids || (item.adult && vod.hideAdult)) return
            root.showToast(codes.length === 1 ? qsTr("Nieuwe aflevering van %1: %2").arg(item.title).arg(codes[0])
                                              : qsTr("%1 nieuwe afleveringen van %2").arg(codes.length).arg(item.title), 12000)
        }
    }
    // 4.29: live zender die uitvalt: dezelfde zender bij een andere dienst. Daarna kom je terug bij live tv
    function openLiveService(alternative, channel) {
        console.info("Live alternative", alternative.service, alternative.url)
        if (selfTest !== "") return
        const home = alternative.service === "NLZIET" ? "https://app.nlziet.nl" : alternative.service === "NPO Start" ? "https://npo.nl/start" : alternative.url
        const open = () => {
            if (!appModel.openWebsite(alternative.url)) {
                showToast(alternative.service + qsTr(" kon niet worden geopend. Probeer het opnieuw."), 5000)
                return
            }
            homeBridge.externalLaunched(true)
            showToast(alternative.direct ? qsTr("%1 wordt geopend bij %2…").arg(channel).arg(alternative.service)
                                         : qsTr("%1 wordt geopend. Kies daar %2.").arg(alternative.service).arg(channel), 12000)
        }
        if (parental.needsPin(home)) {
            pinPad.ask(alternative.service + qsTr(" is vergrendeld"), qsTr("Vul de pincode van het kinderslot in."),
                       (pin) => { if (!parental.check(pin)) return false; open(); return true }, iptvScreen)
        } else {
            open()
        }
    }
    // 4.29: "Meer zoals dit"
    function openMore(item, back) {
        moreScreen.open({ key: item.key || item.path || "", kind: item.kind, title: item.title, year: Number(item.year) || 0, tmdbId: Number(item.tmdbId) || 0 }, back)
    }
    MoreLike {
        id: moreScreen
        onTitleChosen: (title, back) => {
            const own = (title.kind === "show" ? library.shows : library.movies).find(m => m.tmdbId === title.tmdbId)
            streamScreen.open(title, own, back)
        }
        onKeysRequested: keysOverlay.open(moreScreen)
    }
    // Weekelijkse back-up op een rustig moment na het starten
    Timer { interval: 5 * 60000; running: selfTest === ""; repeat: true; onTriggered: { interval = 6 * 3600000; systemTools.autoBackupIfDue() } }

    // Programma op de kijklijst zetten of eraf halen (tegelmenu's; de gids doet het zelf)
    function toggleWatchProgramme(title, channel, url, logo) {
        const on = watchlist.toggleProgramme(title, channel, url, logo || "")
        showToast(watchText(on, title), 4000)
    }
    function watchText(on, title) {
        return (on ? qsTr("Op je kijklijst: ") : qsTr("Van je kijklijst af: ")) + title
    }

    // Trailer (4.25) op YouTube, schermvullend zoals de YouTube-tegel; met hetzelfde kinderslot
    function openTrailer(title, url) {
        console.info("Trailer:", url)
        if (selfTest !== "") return
        const open = () => {
            radioPlayer.stopPlayback()
            if (appModel.openTrailer(url)) {
                // 4.28: na de trailer terug naar de film. Bij zoekresultaten gaat Terug eerst naar de vorige pagina
                homeBridge.externalLaunched(true, url.indexOf("/watch?") > 0)
                showToast(qsTr("Trailer van %1 wordt geopend…").arg(title), 12000)
            } else {
                showToast(qsTr("Trailer kon niet worden geopend"), 5000)
            }
        }
        withYoutube(streamScreen.visible ? streamScreen : moreScreen.visible ? moreScreen : libraryScreen, open)
    }

    function launch(model, row, pinOk) {
        if (row < 0) {
            return
        }
        // Vaak gebruikt: de echte tegel in zijn eigen rij openen
        if (model === usage) {
            const cat = usage.categoryAt(row)
            const src = usage.sourceModel(cat)
            const r = usage.sourceRow(cat, usage.pathAt(row))
            if (src && r >= 0) launch(src, r, pinOk)
            return
        }
        // Nu op tv: meteen de zender kijken
        if (model === nowTv) {
            console.info("Now on tv:", nowTv.nameAt(row))
            watchChannel(nowTv.urlAt(row), sectionFor(nowTv) ? sectionFor(nowTv).grid : quickRow)
            return
        }
        // 4.25: Aanbevolen op tv: nu bezig = kijken, later = herinnering
        if (model === recommended) {
            const it = recommended.itemAt(row)
            if (it.library) {
                openLibraryItem(it.library, sectionFor(recommended) ? sectionFor(recommended).grid : quickRow)
                return
            }
            if (it.vod) {
                openVod(it.vod.kind, sectionFor(recommended) ? sectionFor(recommended).grid : quickRow, it.vod)
                return
            }
            if (!it.url) return
            if (it.isNow) {
                watchChannel(it.url, sectionFor(recommended) ? sectionFor(recommended).grid : quickRow)
            } else {
                iptv.toggleReminder(it.channel, it.url, it.logo || "", it.title, it.startSecs)
                showToast(iptv.isReminder(it.url, it.startSecs) ? qsTr("🔔 Herinnering: ") + it.title + "  ·  " + it.time : qsTr("Herinnering weg: ") + it.title, 5000)
            }
            return
        }
        // 4.29: titel van de tv-aanbieder: speelt in Kijkluister zelf
        if (model === resume && resume.isVod(row)) {
            radioPlayer.stopPlayback()
            resume.launch(row)
            return
        }
        // 4.25: Kijklijst: film of serie in de bibliotheek; programma kijken, terugkijken of een herinnering
        if (model === watchlist) {
            launchWatchlist(row)
            return
        }
        // 4.24: Mijn podcasts: afleveringen in Kijkluister zelf, of een podcast zoeken
        if (model === podcasts) {
            if (podcasts.isAddTile(row)) {
                openPodcastSearch()
                return
            }
            const section = sectionFor(podcasts)
            podcastScreen.open(row, section ? section.grid : mediaGrid())
            return
        }
        if (model === radio) {
            if (radio.isAddTile(row)) {
                openRadioSearch()
                return
            }
            // Radio speelt in Kijkluister zelf
            usage.record("radio", radio.pathAt(row))
            const section = sectionFor(radio)
            radioPlayer.open(row, section ? section.grid : mediaGrid())
            return
        }
        const path = model.pathAt ? model.pathAt(row) : ""
        const name = model.nameAt(row)
        // Kinderslot: eerst de pincode
        if (!pinOk && parental.needsPin(path)) {
            pinPad.ask(name + qsTr(" is vergrendeld"), qsTr("Vul de pincode van het kinderslot in."),
                       (pin) => { if (!parental.check(pin)) return false; root.launch(model, row, true); return true },
                       currentSection ? currentSection.grid : quickRow)
            return
        }
        // Een andere app of film: radio stoppen (bij het schilderij mag hij doorspelen)
        if ((radioPlayer.row >= 0 || musicScreen.active) && path !== "bigscreen:frame" && path !== "bigscreen:music") {
            radioPlayer.stopPlayback()
        }
        if (path !== "bigscreen:radio-now" && path !== "bigscreen:resume" && categoryOf(model) !== "") {
            usage.record(categoryOf(model), path)
        }
        if (model.launch(row)) {
            // App of website voorop: Home-knop en Home-toets brengen je terug
            if (!path.startsWith("bigscreen:")) {
                homeBridge.externalLaunched()
                // Blijft staan tot het venster echt open is (Kijkluister gaat dan naar de achtergrond)
                showToast(name + qsTr(" wordt geopend…"), 12000)
                launchSlowTimer.name = name
                launchSlowTimer.restart()
            }
        } else {
            showToast(name + qsTr(" kon niet worden geopend. Probeer het opnieuw."), 5000)
        }
    }

    function showToast(message, ms) {
        toast.text = message
        toastTimer.interval = ms || 3500
        toastTimer.restart()
    }

    // Duurt het openen lang en staat Kijkluister nog steeds voorop: een uitweg bieden
    Timer {
        id: launchSlowTimer
        property string name
        interval: 10000
        onTriggered: if (Qt.application.state === Qt.ApplicationActive)
                         root.showToast(name + qsTr(" opent nog niet. Duurt het lang? Kies de tegel nog een keer."), 6000)
    }
    Connections {
        target: Qt.application
        function onStateChanged() {
            if (Qt.application.state !== Qt.ApplicationActive) {
                launchSlowTimer.stop()
                toastTimer.stop()
            }
        }
    }

    function openTileMenu(model, row, focusItem) {
        if (row < 0) {
            return
        }
        editModel = model
        editRow = row
        if (model === radio) {
            const entries = [{ label: qsTr("Luisteren"), action: "radio-play" }, { label: qsTr("Radiozender toevoegen…"), action: "radio-add" }]
            entries.push(...arrangeEntries(model, row))
            if (!radio.isAddTile(row)) entries.push({ label: qsTr("Van startpagina verwijderen"), action: "radio-remove" })
            entries.push(...commonMenuEntries())
            menu.open(model.nameAt(row), entries, focusItem)
            return
        }
        if (model === usage) {
            menu.open(model.nameAt(row), [
                { label: qsTr("Openen"), action: "usage-open" },
                { label: qsTr("Uit Vaak gebruikt halen"), action: "usage-remove" }
            ].concat(arrangeEntries(model, -1)).concat(commonMenuEntries()), focusItem)
            return
        }
        if (model === recordings) {
            menu.open(model.nameAt(row), [
                { label: qsTr("Afspelen"), action: "recording-play" },
                { label: qsTr("Snelheid: ") + playback.speedText(playback.recordingSpeed), action: "speed-recording" },
                { label: recordings.watchedAt(row) ? qsTr("Markeren als nieuw") : qsTr("Markeren als gezien"), action: "recording-watched" },
                { label: qsTr("Opname wissen…"), action: "recording-remove" }
            ].concat(arrangeEntries(model, -1)).concat(commonMenuEntries()), focusItem)
            return
        }
        if (model === recommended) {
            const it = recommended.itemAt(row)
            if (it.library || it.vod) {
                menu.open(it.title, [
                    { label: qsTr("Openen"), action: "tip-open" },
                    { label: qsTr("👎  Niet voor mij"), action: "tip-dislike" },
                    { label: qsTr("Aanbevelingen instellen…"), action: "grp:home" }
                ].concat(arrangeEntries(model, -1)).concat(commonMenuEntries()), focusItem)
                return
            }
            const entries = [{ label: it.isNow ? qsTr("Kijken") : iptv.isReminder(it.url, it.startSecs) ? qsTr("Herinnering weg") : qsTr("🔔  Herinner me"), action: "tip-open" }]
            if (it.isNow && iptv.archiveDays(it.url) > 0) entries.push({ label: qsTr("⏮  Vanaf het begin"), action: "tip-begin" })
            entries.push({ label: recorder.isScheduled(it.url, it.startSecs) ? qsTr("Opname annuleren") : qsTr("●  Dit programma opnemen"), action: "tip-record" })
            entries.push({ label: watchlist.hasProgramme(it.title) ? qsTr("Van kijklijst halen") : qsTr("＋  Op kijklijst"), action: "tip-watchlist" })
            entries.push({ label: qsTr("Aanbevelingen instellen…"), action: "grp:home" })
            menu.open(it.title, entries.concat(arrangeEntries(model, -1)).concat(commonMenuEntries()), focusItem)
            return
        }
        if (model === watchlist) {
            const it = watchlist.itemAt(row)
            const later = it.kind === "tv" && it.found && !it.isNow && !it.canReplay
            const entries = [{ label: it.kind !== "tv" ? qsTr("Openen") : it.isNow ? qsTr("Kijken") : it.found && it.canReplay ? qsTr("Terugkijken")
                                      : later && iptv.isReminder(it.url, it.startSecs) ? qsTr("Herinnering weg") : qsTr("🔔  Herinner me"), action: "watch-open" }]
            if (it.kind === "tv" && !it.found) entries.shift()
            if (it.isNow && it.canReplay) entries.push({ label: qsTr("⏮  Vanaf het begin"), action: "watch-begin" })
            if (it.isNow || later) entries.push({ label: recorder.isScheduled(it.url, it.startSecs) ? qsTr("Opname annuleren") : qsTr("●  Dit programma opnemen"), action: "watch-record" })
            entries.push({ label: qsTr("Van kijklijst halen"), action: "watch-remove" })
            menu.open(it.title, entries.concat(arrangeEntries(model, -1)).concat(commonMenuEntries()), focusItem)
            return
        }
        if (model === resume) {
            menu.open(model.nameAt(row), [
                { label: qsTr("Verder kijken"), action: "resume-play" },
                { label: qsTr("Uit deze rij halen"), action: "resume-remove" }
            ].concat(arrangeEntries(model, -1)).concat(commonMenuEntries()), focusItem)
            return
        }
        const entries = [{ label: qsTr("Openen"), action: "tile-open" }]
        const direct = model === webVideo ? webVideo.directServiceFor(model.pathAt(row)) : {}
        if (model === webVideo && model.pathAt(row) === "https://www.youtube.com") {
            entries.push({ label: qsTr("Gratis films en series op YouTube"), action: "youtube-free" })
        }
        if (direct.name) {
            entries.push({ label: (direct.subscription ? qsTr("Ik heb een abonnement op %1: ") : qsTr("Tegels voor series en films van %1: ")).arg(direct.name)
                                  + (direct.on ? qsTr("aan") : qsTr("uit")), action: "direct-tile:" + direct.name })
        }
        entries.push(...arrangeEntries(model, row))
        entries.push({ label: qsTr("Pictogram wijzigen…"), action: "icon" })
        if (model.hasCustomIcon(row)) {
            entries.push({ label: qsTr("Standaardpictogram herstellen"), action: "icon-reset" })
        }
        if (parental.enabled && model.pathAt) {
            entries.push(parental.isLocked(model.pathAt(row))
                         ? { label: qsTr("🔓 Kinderslot van deze tegel halen"), action: "parental-unlock-tile" }
                         : { label: qsTr("🔒 Kinderslot op deze tegel"), action: "parental-lock-tile" })
        }
        if (model.pathAt && model.pathAt(row) !== "bigscreen:radio-now") {
            entries.push({ label: qsTr("Van startpagina verwijderen"), action: "hide" })
        }
        entries.push(...commonMenuEntries())
        menu.open(model.nameAt(row), entries, focusItem)
    }

    // Onderaan elk tegelmenu: de knoppen die vroeger in de bovenbalk stonden
    // Waar de focus na een menu heen gaat: de tegel waar je was, anders de bovenbalk
    function menuFocus() {
        return currentSection ? currentSection.grid : quickRow
    }

    function commonMenuEntries() {
        return [
            ...(playback.privateViewing ? [{ label: qsTr("Privé kijken uitzetten"), action: "private-off" }] : []),
            { label: qsTr("⚙  Instellingen…"), action: "personalize-menu" },
            { label: qsTr("Annuleren"), action: "" }
        ]
    }

    readonly property var moveLabels: ({ left: qsTr("Naar links"), right: qsTr("Naar rechts"), up: qsTr("Naar boven"), down: qsTr("Naar onder") })

    // Hoeveel plaatsen een tegel maximaal kan schuiven (omhoog/omlaag: in rijen)
    function moveLimit(model, row, dir) {
        const last = model.count - 1
        if (dir === "left") return row
        if (dir === "right") return last - row
        if (dir === "up") return Math.floor(row / root.columns)
        return Math.ceil((last - row) / root.columns)
    }

    function moveTile(model, row, dir, places) {
        const step = dir === "left" ? -1 : dir === "right" ? 1 : dir === "up" ? -root.columns : root.columns
        const to = Math.max(0, Math.min(model.count - 1, row + step * places))
        if (to === row) {
            return
        }
        model.move(row, to)
        const section = sectionFor(model)
        if (section) {
            section.grid.currentIndex = to
            section.grid.forceActiveFocus()
        }
    }

    // Instellingen en alle menu's, zie SettingsMenus.qml
    SettingsMenus {
        id: settingsMenus
        root: root
    }

    // Schermafbeeldingen van de verbeteringen (alleen via BIGSCREEN_SELFTEST=u-...)
    function runImprovementShot(mode) {
        selfTests.runImprovementShot(mode)
    }

    function openTeletext(focusItem) {
        teletextScreen.open(focusItem, false)
    }

    // Een tegel van Kijkluister zelf: vooraan in de rij Media, en er meteen naartoe
    function addBuiltin(name, path) {
        if (!appModel.showBuiltin(path)) return
        if (tabsMode) selectTab(visibleTabs.findIndex(t => t.id === "apps"))
        showToast(tabsMode ? qsTr("%1 staat nu vooraan bij Apps, rij Media").arg(name) : qsTr("%1 staat nu vooraan in de rij Media").arg(name), 5000)
        Qt.callLater(() => {
            const i = sectionDefs.findIndex(d => d.model === appModel)
            if (i >= 0) focusSection(i, 0, false)
        })
    }

    function addTile(name, target) {
        // Een pad naar een bestand is een programma; al het andere een webadres
        const isFile = /^[a-zA-Z]:[\\/]/.test(target.trim()) || target.trim().startsWith("\\\\")
                       || target.trim().startsWith("\"") || target.trim().startsWith("file:")
        // Website: in de rij waar je het laatst was (Muziek, Podcasts, ...), anders bij Video
        const webTarget = currentSection && currentSection.model !== appModel ? currentSection.model : webVideo
        const ok = isFile ? appModel.addTile(name, target) : webTarget.addTile(name, target)
        if (!ok) {
            showToast(qsTr("Toevoegen mislukt: controleer het adres of pad (of de tegel bestaat al)"))
        } else {
            showToast(qsTr("Tegel toegevoegd"))
        }
    }

    Component.onCompleted: {
        if (selfTest.indexOf("tabs") === 0) layoutName = "tabs"
        focusSection(0, 0, false)
        startWhereLeft.start()
        // Eerste keer: welkomststap (diensten kiezen)
        if ((selfTest === "" && !appModel.welcomeDone) || selfTest === "welcome") {
            Qt.callLater(() => welcomeOverlay.open(mediaGrid()))
        }
        selfTests.start()
        // 4.23: de waakhond heeft Kijkluister na een storing opnieuw gestart
        if (crashRestarts > 0) {
            console.info("Restarted after crash", crashRestarts)
            showToast(qsTr("Mirasono is opnieuw gestart na een storing"), 6000)
        }
    }

    // Eigen achtergrond, met een donkere laag erover zodat tekst leesbaar blijft
    Image {
        anchors.fill: parent
        visible: appModel.background !== ""
        source: appModel.background
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        cache: false
        // Links en onder donkerder, zodat tekst en tegels leesbaar blijven
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: "#d00b0c0f" }
                GradientStop { position: 0.6; color: "#500b0c0f" }
                GradientStop { position: 1.0; color: "#200b0c0f" }
            }
        }
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#000b0c0f" }
                GradientStop { position: 0.45; color: "#600b0c0f" }
                GradientStop { position: 1.0; color: "#e80b0c0f" }
            }
        }
    }

    // 4.30: bewegende achtergrond. Aan zolang er geen eigen foto is gekozen; uit te zetten bij Uiterlijk
    readonly property string livingScene: {
        settingsRevision
        if (skyOn) return "sky"
        const chosen = String(appModel.setting("livingBackground", ""))
        return chosen !== "" ? chosen : appModel.background !== "" || (selfTest !== "" && selfTest !== "living") ? "off" : "aurora"
    }
    // Staat er iets over de startpagina heen, of iets anders voorop, dan beweegt er niets
    readonly property bool homeInFront: Qt.application.state === Qt.ApplicationActive && !homeBridge.external && !mpc.running
        && !iptvScreen.visible && !libraryScreen.visible && !frameScreen.visible && !radioPlayer.visible && !musicScreen.visible && !weatherOverlay.visible
        && !teletextScreen.visible && !youtubeScreen.visible && !filmsScreen.visible && !streamScreen.visible && !moreScreen.visible && !resumeScreen.visible
        && !podcastScreen.visible && !phoneMedia.visible
    LivingBackground {
        id: livingBackground
        anchors.fill: parent
        scene: root.livingScene
        video: { root.settingsRevision; return appModel.setting("livingVideo", "") }
        moving: root.homeInFront && !root.showcaseOn
        onVideoFailed: {
            root.setLiving("aurora")
            root.showToast(qsTr("Deze video kan niet worden afgespeeld"), 5000)
        }
    }

    // 4.31: Google TV- en Apple TV-thema: film of serie van de aanbieder achter de hele startpagina.
    // Sta je lager op een kaart met een eigen beeld, dan zie je dat
    ShowcaseBackdrop {
        id: showcaseBackdrop
        readonly property string tileArt: root.heroHere && !root.heroOpen && root.focusModel && root.appLook(root.focusModel) === "" && root.focusModel.backdropAt
                                          ? (root.focusModel.revision, root.focusModel.backdropAt(root.focusRow)) : ""
        anchors.fill: parent
        visible: root.showcaseOn
        wide: root.skinApple
        ground: root.skinBg
        source: !root.showcaseOn ? "" : tileArt !== "" ? tileArt : themeHero.item && themeHero.item.backdrop ? themeHero.item.backdrop : ""
        poster: root.showcaseOn && themeHero.item && themeHero.item.poster ? themeHero.item.poster : ""
        calm: !root.heroOpen
    }

    // Apple TV: in plaats van de snelknoppen één knop voor het zijmenu
    ListModel {
        id: sideModel
        ListElement { label: qsTr("Menu"); code: 0xE700; uri: "sidebar"; about: qsTr("Zoeken, live tv, apps en instellingen") }
    }
    ListModel {
        id: quickModel
        ListElement { label: qsTr("Zoeken"); code: 0xE721; uri: "search"; about: qsTr("Zoek apps, zenders, programma's, films en radio") }
        ListElement { label: qsTr("Slaaptimer"); code: 0xE708; uri: "sleep"; about: qsTr("Radio, tv en films stoppen vanzelf") }
        ListElement { label: qsTr("Instellingen"); code: 0xE713; uri: "personalize"; about: qsTr("Tegels, geluid, kinderslot, hulp en meer") }
        ListElement { label: qsTr("Sluiten"); code: 0xE711; uri: ""; about: qsTr("Mirasono sluiten (de computer blijft aan)") }
    }

    // --- Bovenbalk: naam links, snelknoppen in het midden, klok rechts ---
    Item {
        id: header
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: root.unit * 3
        height: root.unit * 6

        Image {
            id: brandIcon
            visible: !root.skinApple
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            width: root.unit * 4.4
            height: width
            source: "qrc:/assets/mirasono-256.png"
            sourceSize: Qt.size(128, 128)
            smooth: true
            opacity: settingsMenus.logoOpacity
        }
        Text {
            textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
            id: brand
            visible: !root.skinApple
            anchors.left: brandIcon.right
            anchors.leftMargin: root.unit * 1.2
            anchors.verticalCenter: parent.verticalCenter
            color: "white"
            font.pixelSize: (root.unit * 3.2) * appModel.fontScale
            font.weight: Font.DemiBold
            opacity: settingsMenus.logoOpacity
            text: qsTr("Mirasono")
        }

        Text {
            textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
            id: clock
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            color: "white"
            font.pixelSize: (root.unit * 3.2) * appModel.fontScale
        }
        Text {
            textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
            id: dateLabel
            anchors.right: clock.left
            anchors.rightMargin: root.unit * 2
            anchors.baseline: clock.baseline
            visible: !(root.skinApple && root.tabsMode)   // daar staan de tabbladen in het midden
            color: "#c4c7cc"
            font.pixelSize: (root.unit * 2.4) * appModel.fontScale
        }
        // Weer (Open-Meteo) en de slaaptimer naast de datum
        Row {
            id: statusRow
            anchors.right: dateLabel.visible ? dateLabel.left : clock.left
            anchors.rightMargin: root.unit * 2
            anchors.verticalCenter: parent.verticalCenter
            spacing: root.unit * 1.6
            Text {
                textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                visible: playback.privateViewing
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("🔒 Privé")
                color: "#ffb74d"
                font.pixelSize: (root.unit * 2.4) * appModel.fontScale
            }
            Text {
                textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                visible: sleepTimer.active
                anchors.verticalCenter: parent.verticalCenter
                text: "🌙 " + sleepTimer.remainingText
                color: "#c4c7cc"
                font.pixelSize: (root.unit * 2.4) * appModel.fontScale
            }
            Text {
                textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                id: weatherLabel
                visible: weather.available
                anchors.verticalCenter: parent.verticalCenter
                text: weather.icon + " " + weather.summary
                color: activeFocus ? "#111318" : "#c4c7cc"
                font.pixelSize: (root.unit * 2.4) * appModel.fontScale
                // Ook met de afstandsbediening: → na de laatste snelknop, dan OK
                function openWeek() { weatherOverlay.open(weatherLabel) }
                Keys.onReturnPressed: openWeek()
                Keys.onEnterPressed: openWeek()
                Keys.onLeftPressed: { quickRow.currentIndex = quickRow.count - 1; quickRow.forceActiveFocus() }
                Keys.onDownPressed: quickRow.goDown()
                onVisibleChanged: if (!visible && activeFocus) quickRow.forceActiveFocus()
                Rectangle {
                    z: -1
                    anchors.fill: parent
                    anchors.margins: -root.unit * 0.8
                    radius: height / 2
                    color: weatherLabel.activeFocus ? "#e8eaed" : weatherMouse.containsMouse ? "#33ffffff" : "transparent"
                }
                MouseArea {
                    id: weatherMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: weatherOverlay.open(root.menuFocus())
                }
            }
        }
    }

    Timer {
        interval: 1000; running: true; repeat: true; triggeredOnStart: true
        onTriggered: {
            const now = new Date()
            clock.text = Qt.formatTime(now, qsTr("HH:mm"))
            dateLabel.text = Qt.formatDate(now, qsTr("dd-MM-yyyy"))
        }
    }

    // --- Snelknoppen in de bovenbalk ---
    ListView {
        id: quickRow
        z: 5   // labeltje onder een knop valt over het tekstvlak eronder
        anchors.verticalCenter: header.verticalCenter
        anchors.left: header.left
        anchors.leftMargin: root.skinApple ? 0 : brand.x + brand.width + root.unit * 3
        width: root.skinApple ? root.unit * 15 : Math.min(root.unit * 19 * quickModel.count,
                        header.width - brand.x - brand.width - clock.width - dateLabel.width - statusRow.width - root.unit * 12)
        height: root.unit * 5.6
        orientation: ListView.Horizontal
        model: root.skinApple ? sideModel : quickModel
        onModelChanged: currentIndex = 0
        keyNavigationEnabled: true
        interactive: false

        function trigger(index) {
            const item = model.get(index)
            if (item.uri === "sidebar") root.openSidebar(quickRow)
            else run(item)
        }
        function run(item) {
            if (item.uri === "") {
                // Eerst vragen: de computer blijft aan, geplande opnames gaan niet door
                menu.open(qsTr("Mirasono sluiten?"), [
                    { label: qsTr("Sluiten"), action: "quit" },
                    { label: qsTr("Annuleren"), action: "" }
                ], root.menuFocus(), recorder.schedule.length > 0
                    ? qsTr("Je computer blijft aan. Geplande opnames gaan niet door zolang Mirasono dicht is.")
                    : qsTr("Je computer blijft aan."))
            } else if (item.uri === "personalize") {
                settingsMenus.openPersonalizeMenu()
            } else if (item.uri === "profile") {
                settingsMenus.openProfileMenu()
            } else if (item.uri === "sleep") {
                settingsMenus.openSleepMenu(quickRow)
            } else if (item.uri === "search") {
                root.openPicker("all", qsTr("Zoeken"), root.menuFocus())
            } else if (item.uri === "sleep") {
                settingsMenus.openSleepMenu(quickRow)
            } else if (item.uri === "radio") {
                radioPlayer.show(quickRow)
            } else {
                appModel.openUri(item.uri)
                root.showToast(item.label + qsTr(" openen…"))
            }
        }

        delegate: QuickTile {
            required property int code
            glyph: String.fromCharCode(code)
            width: quickRow.width / Math.max(1, quickRow.count)
            height: quickRow.height
            compact: !root.skinApple && width < root.unit * 16
            skin: root.skinName
            selected: quickRow.activeFocus && quickRow.currentIndex === index
            onActivated: { quickRow.currentIndex = index; quickRow.trigger(index) }
            onHovered: { if (!menu.visible && !addOverlay.visible && root.mouseActive()) { quickRow.currentIndex = index; quickRow.forceActiveFocus() } }
        }

        Keys.onReturnPressed: trigger(currentIndex)
        Keys.onEnterPressed: trigger(currentIndex)
        function goDown() { if (root.skinApple && root.tabsMode) root.enterTabContent(); else if (!root.tabsMode && root.heroHere) themeHero.enter(); else if (root.tabsMode) tabList.forceActiveFocus(); else root.focusSection(0, 0, false) }
        Keys.onDownPressed: goDown()
        Keys.onLeftPressed: (event) => {
            if (root.skinApple) root.openSidebar(quickRow)
            else event.accepted = false
        }
        Keys.onRightPressed: (event) => {
            if (root.skinApple && root.tabsMode) tabList.forceActiveFocus()
            else if (currentIndex === count - 1 && weatherLabel.visible) weatherLabel.forceActiveFocus()
            else event.accepted = false
        }
    }

    // --- Tabbladen-layout: tabbalk en groot vlak (qml/HomeTabs.qml) ---
    HomeTabs {
        id: homeTabs
        // Apple TV: op dezelfde hoogte als de klok, tenzij het scherm daar te smal voor is
        readonly property bool inHeader: root.skinApple && root.width > root.unit * 150 * appModel.fontScale
        anchors.top: inHeader ? header.top : header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
    }
    property alias tabList: homeTabs.tabList
    property alias liveButton: homeTabs.liveButton
    property alias guideButton: homeTabs.guideButton
    property alias teletextButton: homeTabs.teletextButton

    // --- 4.31: zijmenu van het Apple TV-thema ---
    Sidebar {
        id: sidebar
        unit: root.unit
        behind: root.glassBehind
        profile: profiles.currentName
        time: clock.text
        entries: {
            if (!root.skinApple) return []
            const extra = []
            for (let i = 0; i < quickModel.count; ++i) {
                const q = quickModel.get(i)
                if (q.uri !== "search" && q.uri !== "personalize") extra.push({ label: q.uri === "profile" ? qsTr("Ander profiel") : q.label, glyph: String.fromCharCode(q.code), action: "quick:" + i })
            }
            const apps = []
            webVideo.revision
            for (let r = 0; r < Math.min(8, webVideo.count); ++r) {
                const icon = webVideo.iconAt(r)
                apps.push({ label: webVideo.nameAt(r), icon: icon.startsWith("glyph:") ? "" : icon, glyph: icon.startsWith("glyph:") ? icon.substring(6) : "\uE714",
                            accent: webVideo.accentAt(r), action: "app:" + r })
            }
            return [{ label: qsTr("Zoeken"), glyph: "\uE721", action: "search" },
                    { label: qsTr("Start"), glyph: "\uE80F", action: "home" },
                    { label: qsTr("Live tv"), glyph: "\uE7F4", action: "live" },
                    { label: qsTr("Tv-gids"), glyph: "\uE787", action: "guide" },
                    { label: qsTr("Films"), glyph: "\uE8B2", action: "movies" },
                    { label: qsTr("Series"), glyph: "\uE8FD", action: "shows" },
                    { label: qsTr("Instellingen"), glyph: "\uE713", action: "settings" }]
                .concat(apps.length > 0 ? [{ header: qsTr("Zenders en apps") }] : [], apps, [{ header: qsTr("Meer") }], extra)
        }
        onChosen: (action) => {
            console.info("Sidebar:", action)
            if (action === "search") root.openPicker("all", qsTr("Zoeken"), root.menuFocus())
            else if (action === "home") { root.tab = 0; root.goHomeScreen() }
            else if (action === "live") root.openLiveTv()
            else if (action === "guide") root.openTvGuide()
            else if (action === "movies" || action === "shows") {
                root.openFilms(action, root.menuFocus())
            }
            else if (action === "settings") settingsMenus.openPersonalizeMenu()
            else if (action.startsWith("quick:")) quickRow.run(quickModel.get(parseInt(action.substring(6))))
            else if (action.startsWith("app:")) root.launch(webVideo, parseInt(action.substring(4)))
        }
    }
    function openSidebar(back) { sidebar.open(back) }
    // Films & Series: eigen bestanden en die van de tv-aanbieder in één scherm
    function openFilms(kind, back) {
        const go = () => libraryScreen.open(kind, back)
        if (parental.needsPin("bigscreen:movies")) {
            pinPad.ask(qsTr("Films & Series") + qsTr(" zijn vergrendeld"), qsTr("Vul de pincode van het kinderslot in."), (pin) => { if (!parental.check(pin)) return false; go(); return true }, back)
        } else {
            go()
        }
    }

    // --- 4.31: uitgelichte titel van de aanbieder (Google TV- en Apple TV-thema) ---
    ThemeHero {
        id: themeHero
        anchors.top: root.tabsMode ? homeTabs.bottom : header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        unit: root.unit
        apple: root.skinApple
        items: root.showcaseOn ? showcase.items : []
        turning: root.homeInFront && root.heroOpen && !menu.visible && !picker.visible && !sidebar.shown
        visible: root.heroHere
        opacity: root.heroOpen ? 1 : 0
        // Precies zo hoog dat de eerste rij eronder past, met een stukje van de volgende
        height: root.heroOpen ? Math.max(root.unit * 38, root.height - y - root.unit * 36) : 0
        clip: height < root.unit * 36
        Behavior on height { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
        Behavior on opacity { NumberAnimation { duration: 200 } }
        onExitUp: if (root.tabsMode) tabList.forceActiveFocus(); else quickRow.forceActiveFocus()
        onExitDown: root.focusSection(0, 0, false)
        onPlayRequested: (item) => { if (item) root.openVod(item.kind, playItem, item, true) }
        onInfoRequested: (item) => { if (item) root.openVod(item.kind, playItem, item) }
        onListRequested: (item) => root.showToast(watchlist.toggleTitle(item) ? qsTr("Op je kijklijst gezet") : qsTr("Van je kijklijst gehaald"), 3000)
        Keys.onLeftPressed: (event) => {
            if (root.skinApple) root.openSidebar(playItem)
            else event.accepted = false
        }
        onVisibleChanged: if (!visible && activeFocus) root.focusSection(0, 0, false)
    }

    // --- Groot tekstvlak: wat heeft nu focus ---
    Item {
        id: hero
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.unit * 4
        anchors.rightMargin: root.unit * 4
        // Ingeklapt als er (nog) niets te tonen is, zodat er geen leeg vlak boven de rijen staat
        readonly property bool filled: !root.tabsMode && !root.showcaseOn && root.heroShown && root.focusName !== ""
        height: filled ? root.unit * 21 : root.unit * 1
        opacity: filled ? 1 : 0
        clip: true
        Behavior on height { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
        Behavior on opacity { NumberAnimation { duration: 180 } }

        Image {
            id: heroIcon
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.bottomMargin: root.unit * 2.5
            width: root.focusIcon !== "" ? root.unit * 13 : 0
            height: root.unit * 13
            sourceSize: Qt.size(256, 256)
            source: root.focusIcon
            fillMode: Image.PreserveAspectFit
            asynchronous: true
        }

        Column {
            anchors.left: heroIcon.right
            anchors.leftMargin: heroIcon.width > 0 ? root.unit * 3 : 0
            anchors.bottom: parent.bottom
            anchors.bottomMargin: root.unit * 2.5
            width: parent.width * 0.7
            spacing: root.unit

            Text {
                textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                width: parent.width
                color: "white"
                font.pixelSize: (root.unit * 7.5) * appModel.fontScale
                font.weight: Font.DemiBold
                elide: Text.ElideRight
                text: root.focusName
            }
            Text {
                textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                color: "#c4c7cc"
                font.pixelSize: (root.unit * 2.4) * appModel.fontScale
                text: root.focusKind
            }
        }
    }

    // --- Rijen onder elkaar: Video, Muziek, Podcasts, Media (scrollt) ---
    Flickable {
        id: page
        anchors.top: root.heroHere ? themeHero.bottom : root.tabsMode ? homeTabs.bottom : hero.bottom
        anchors.bottom: root.themed ? parent.bottom : hint.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.topMargin: root.unit
        anchors.leftMargin: root.unit * 1.5
        anchors.rightMargin: root.unit * 1.5
        contentWidth: width
        contentHeight: sectionColumn.height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        // Na een maatwijziging (start, ander scherm) de gekozen tegel weer in beeld brengen
        onHeightChanged: if (root.currentSection) root.scrollTo(root.currentSection)
        onContentHeightChanged: if (root.currentSection) root.scrollTo(root.currentSection)
        Behavior on contentY { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }

        Column {
            id: sectionColumn
            width: page.width
            spacing: root.unit * 0.5

            Repeater {
                id: sections
                model: root.sectionDefs
                delegate: SectionGrid {
                    id: sectionItem
                    required property int index
                    required property var modelData
                    width: sectionColumn.width
                    title: modelData.label || modelData.title
                    model: modelData.model
                    collapsed: !root.tabsMode && root.isCollapsed(modelData.title, modelData.model)
                    strip: root.stripFor(modelData.model)
                    columns: root.columnsFor(modelData.model)
                    appLook: root.appLook(modelData.model)
                    dock: root.skinApple && index === 0 && appLook === "wide"
                    glassBehind: root.glassBehind
                    glassTrack: page.contentY + page.y
                    unit: root.unit
                    skin: root.skinName
                    canHover: () => !menu.visible && !addOverlay.visible && !placesPicker.visible && !picker.visible && !pinPad.visible && root.mouseActive()
                    onExitLeft: (event) => {
                        event.accepted = root.skinApple
                        if (root.skinApple) root.openSidebar(sectionItem.grid)
                    }
                    onExitUp: (column) => root.focusSection(index - 1, column, true)
                    onExitDown: (column) => root.focusSection(index + 1, column, false)
                    onLaunchRequested: (row) => root.launch(sectionItem.model, row)
                    onMenuRequested: (row) => root.openTileMenu(sectionItem.model, row, sectionItem.grid)
                    onTileFocused: {
                        root.currentSection = sectionItem
                        root.scrollTo(sectionItem)
                    }
                }
            }
        }
    }

    HintBar {
        id: hint
        visible: !root.themed
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottomMargin: root.unit * 1.5
        unit: root.unit
        items: [
            { pad: "✛", key: qsTr("Pijltjes"), label: qsTr("Kiezen") },
            { pad: "A", key: qsTr("Enter"), label: qsTr("Openen") },
            { pad: "X", key: qsTr("Menu"), label: qsTr("Opties") }
        ]
    }

    // --- Korte melding ---
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.unit * 8
        width: toast.implicitWidth + root.unit * 6
        height: root.unit * 7
        radius: height / 2
        color: "#e6000000"
        opacity: toastTimer.running ? 1 : 0
        visible: opacity > 0
        z: 200
        Behavior on opacity { NumberAnimation { duration: 200 } }

        Text {
            textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
            id: toast
            anchors.centerIn: parent
            color: "white"
            font.pixelSize: (root.unit * 2.6) * appModel.fontScale
        }
    }
    Timer { id: toastTimer; interval: 3500 }

    // 4.32: tegel weggehaald, met de knop Ongedaan maken
    UndoBar {
        id: undoBar
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.unit * 7
        unit: root.unit
    }
    function offerUndo(model, name) {
        toastTimer.stop()
        undoBar.open(name + qsTr(" verwijderd"), () => {
            const row = model.undoHide()
            if (row < 0) return
            // De rijen kunnen opnieuw gemaakt zijn
            Qt.callLater(() => {
                const section = sectionFor(model)
                if (section) {
                    section.grid.currentIndex = row
                    section.grid.forceActiveFocus()
                }
                showToast(name + qsTr(" staat weer op zijn plek"))
            })
        }, () => root.menuFocus())
    }

    // 4.32: wachtwoord van een back-up
    KeyboardSearch {
        id: passwordBox
        property var done: null
        unit: root.unit
        z: 110
        entry: true
        secret: true
        onClosed: root.menuFocus().forceActiveFocus()
        onAccepted: (typed) => { const next = done; done = null; if (next) next(typed) }
        onVisibleChanged: if (!visible) Qt.callLater(() => { if (!passwordBox.visible) passwordBox.text = "" })
        function ask(boxTitle, boxHint, next) {
            passwordBox.title = boxTitle
            passwordBox.hint = boxHint
            done = next
            passwordBox.caps = false
            open("")
        }
    }
    FileDialog {
        id: backupDialog
        title: qsTr("Back-up kiezen")
        nameFilters: [qsTr("Back-up van Mirasono (*.mirasono *.kijkluister)")]
        onAccepted: settingsMenus.askRestore(selectedFile.toString())
    }

    // Eenmalige tip, de eerste keer op het startscherm
    Timer {
        id: tipTimer
        interval: 2500
        running: selfTest === "" && appModel.welcomeDone && !appModel.tipShown("hold")
        onTriggered: {
            appModel.markTipShown("hold")
            root.showToast(qsTr("Tip: houd ") + (gamepad.connectedCount > 0 ? "Ⓐ" : "Enter") + qsTr(" ingedrukt om een tegel te verplaatsen of te verwijderen"), 7000)
        }
    }

    // --- Dialogen ---
    FileDialog {
        id: imageDialog
        property string purpose
        nameFilters: [qsTr("Afbeeldingen (*.png *.jpg *.jpeg *.bmp *.gif *.webp *.ico *.svg)")]
        onAccepted: {
            const ok = purpose === "icon" ? root.editModel.setCustomIcon(root.editRow, selectedFile)
                                          : appModel.setBackground(selectedFile)
            if (!ok) {
                root.showToast(qsTr("Deze afbeelding kon niet gebruikt worden"))
            } else if (purpose !== "icon") {
                root.setLiving("off")   // anders zie je de foto niet
            }
        }
    }

    // 4.30
    FileDialog {
        id: livingVideoDialog
        title: qsTr("Video als achtergrond kiezen")
        nameFilters: [qsTr("Video's (*.mp4 *.mkv *.mov *.webm *.avi *.m4v *.ts)")]
        onAccepted: {
            appModel.setSetting("livingVideo", String(selectedFile))
            appModel.setSetting("livingCredit", "")
            root.setLiving("video")
        }
    }
    FolderDialog {
        id: musicFolderDialog
        title: qsTr("Map met muziek kiezen")
        onAccepted: music.addFolder(selectedFolder)
    }

    // 4.29: gedeelde map voor verder kijken op een andere pc
    FolderDialog {
        id: syncFolderDialog
        title: qsTr("Gedeelde map kiezen")
        onAccepted: {
            watchSync.folder = watchSync.localPath(selectedFolder)
            root.showToast(qsTr("Kies op je andere pc dezelfde map"), 6000)
        }
    }
    FileDialog {
        id: programDialog
        title: qsTr("Programma kiezen")
        nameFilters: [qsTr("Programma's en snelkoppelingen (*.exe *.lnk *.bat *.cmd *.url)"), qsTr("Alle bestanden (*)")]
        onAccepted: addOverlay.targetText = selectedFile.toString()
    }

    PlacesPicker {
        id: placesPicker
        property var model: null
        property int row: -1
        property string direction: ""
        onAccepted: (places) => root.moveTile(model, row, direction, places)
    }

    MenuOverlay {
        id: menu
        onChosen: (action) => settingsMenus.handleMenuAction(action)
    }

    KeysOverlay {
        id: keysOverlay
        onSignupRequested: (kind, item) => {
            console.info("Key link", kind, apiKeys.signupUrl(kind))
            if (selfTest !== "") return
            const open = () => {
                if (apiKeys.openSignup(kind)) {
                    // Daarna terug bij de sleutels; de eigen browser blijft open
                    homeBridge.externalLaunched(true, false, true)
                    showToast(qsTr("De link wordt geopend in je browser…"), 6000)
                } else {
                    showToast(qsTr("De link kon niet worden geopend. Scan de QR-code met je telefoon."), 6000)
                }
            }
            // Een gewone browser geeft toegang tot alles, dus met kinderslot eerst de pincode
            if (parental.enabled && !parental.unlocked) {
                pinPad.ask(qsTr("Link openen"), qsTr("Vul de pincode van het kinderslot in."),
                           (pin) => { if (!parental.check(pin)) return false; open(); return true }, item)
            } else {
                open()
            }
        }
    }

    AddTileOverlay {
        id: addOverlay
        onAccepted: (name, target) => root.addTile(name, target)
        onBrowseRequested: programDialog.open()
        onBuiltinChosen: (name, path) => root.addBuiltin(name, path)
    }

    // Live tv: zenderlijst en speler
    IptvScreen {
        onPinRequired: (row) => pinPad.ask(iptv.channelAt(row).name + qsTr(" is vergrendeld"), qsTr("Zender voor volwassenen. Vul de pincode van het kinderslot in."),
                                           (pin) => { if (!parental.check(pin)) return false; iptvScreen.play(row); return true }, iptvScreen)
        id: iptvScreen
        onTeletextRequested: (focusItem) => teletextScreen.open(focusItem, true)
        onVodRequested: (focusItem) => root.openVod("movie", focusItem)
    }
    // Zenders testen wacht zolang de verbinding met de aanbieder ergens anders voor nodig is
    Binding {
        target: channelTest
        property: "held"
        value: iptvScreen.playing || recorder.recording || deviceStream.active || libraryScreen.vodScreen.playing
    }

    // Schilderij: kunst of natuurfoto's
    FrameScreen {
        id: frameScreen
    }

    // Welkomststap: welke diensten gebruik je
    WelcomeOverlay {
        id: welcomeOverlay
        onDone: root.showToast(qsTr("Klaar! Kies een tegel en druk op ") + (gamepad.connectedCount > 0 ? "Ⓐ" : "Enter") + qsTr(" om te beginnen"))
    }

    // Melding als Kijkluister MPC-HC of ffmpeg ophaalt (op de achtergrond): bovenaan, uit de weg
    Rectangle {
        z: 950
        visible: components.status !== ""
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: root.height * 0.02
        width: toastRow.implicitWidth + root.height * 0.05
        height: root.height * 0.06
        radius: height / 2
        color: "#e6202124"
        border.color: "#33ffffff"
        Row {
            id: toastRow
            anchors.centerIn: parent
            spacing: root.height * 0.015
            Text {
                textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                anchors.verticalCenter: parent.verticalCenter
                color: "white"
                font.pixelSize: (root.height * 0.024) * appModel.fontScale
                text: components.status
            }
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                visible: components.progress >= 0
                width: root.height * 0.18
                height: root.height * 0.008
                radius: height / 2
                color: "#40ffffff"
                Rectangle {
                    width: parent.width * Math.max(0, components.progress) / 100
                    height: parent.height
                    radius: height / 2
                    color: "#ffb74d"
                }
            }
        }
    }

    // Radio: zenders luisteren in Kijkluister zelf
    RadioPlayer {
        id: radioPlayer
        sleepText: sleepTimer.active ? sleepTimer.remainingText : ""
        onSleepRequested: settingsMenus.openSleepMenu(radioPlayer)
        // Speelt hij op de achtergrond: knop qsTr("Radio") in de bovenbalk
        onInBackgroundChanged: root.syncRadioButton()
        onRowChanged: root.syncRadioButton()
    }

    // Speelt de radio op de achtergrond: tegel "Nu op de radio" vooraan in de rij Media
    function syncRadioButton() {
        if (radioPlayer.inBackground) {
            const icon = radio.iconAt(radioPlayer.row)
            appModel.setNowPlaying(radio.nameAt(radioPlayer.row), icon.startsWith("glyph:") ? "" : icon, radio.accentAt(radioPlayer.row))
        } else {
            appModel.setNowPlaying("", "", "")
        }
    }

    Connections {
        target: radio
        function onAddRequested() { root.openRadioSearch() }
    }

    // --- Slaaptimer: na de gekozen tijd stopt alles wat speelt ---
    Item {
        id: sleepTimer
        // 4.29: daarna ook de pc uitzetten
        readonly property bool powerOff: { root.settingsRevision; return appModel.setting("sleepPowerOff", false) }
        property double endAt: 0
        property double now: Date.now()
        readonly property bool active: endAt > 0
        readonly property int remainingMinutes: active ? Math.max(0, Math.ceil((endAt - now) / 60000)) : 0
        readonly property string remainingText: remainingMinutes + qsTr(" min")

        function set(minutes) {
            setSeconds(minutes * 60)
            root.showToast(minutes <= 0 ? qsTr("Slaaptimer staat uit") : powerOff ? qsTr("Slaaptimer: over %1 minuten gaat de pc uit").arg(minutes)
                                                                                  : qsTr("Slaaptimer: over ") + minutes + qsTr(" minuten stopt alles"))
        }
        function setSeconds(seconds) {
            endAt = seconds > 0 ? Date.now() + seconds * 1000 : 0
            now = Date.now()
            warned = false
            powerOffCard.cancel()
            console.info("Sleep timer", seconds, "s")
        }
        property bool warned: false

        Timer {
            interval: 1000
            repeat: true
            running: sleepTimer.active
            onTriggered: {
                sleepTimer.now = Date.now()
                const left = sleepTimer.endAt - sleepTimer.now
                if (!sleepTimer.warned && left < 60000 && left > 5000) {
                    sleepTimer.warned = true
                    root.showToast(sleepTimer.powerOff ? qsTr("Slaaptimer: over een minuut stopt alles en gaat de pc uit") : qsTr("Slaaptimer: over een minuut stopt alles"), 8000)
                }
                if (left <= 0) {
                    sleepTimer.endAt = 0
                    root.sleepNow()
                }
            }
        }
    }

    function sleepNow() {
        console.info("Sleep timer fired")
        radioPlayer.stopPlayback()
        if (iptvScreen.visible) iptvScreen.close()
        if (libraryScreen.vodScreen.player.isOpen) libraryScreen.vodScreen.player.stop()
        mpc.stop()
        if (sleepTimer.powerOff) powerOffCard.start(root.menuFocus())
        else showToast(qsTr("Slaaptimer: alles is gestopt. Welterusten!"), 10000)
    }
    PowerOff { id: powerOffCard }

    // --- Zoeken (alles, radiozenders, plaats voor het weer) ---
    property string pickerMode: ""
    property var pickerItems: []

    function openPicker(mode, title, focusItem, startText) {
        pickerMode = mode
        streamQuery = ""
        if (mode === "all" && vod.available && !profiles.kids) vod.prepare()
        if (mode === "all") youtubeFree.load()
        picker.busy = false
        picker.iconScale = mode === "photo" || mode === "living" ? 2 : 1
        picker.voice = mode === "all" || mode === "radio" || mode === "photo" || mode === "living"
        picker.placeholder = mode === "radio" ? qsTr("Naam van de zender, bv. Omroep Gelderland")
                           : mode === "podcast" ? qsTr("Naam van de podcast, of een RSS-adres")
                           : mode === "photo" ? qsTr("Waar wil je een foto van? Bv. bos, zee, bergen")
                           : mode === "living" ? qsTr("Waar wil je een video van? Bv. zee, bos, sneeuw")
                           : mode === "place" ? qsTr("Naam van je woonplaats")
                           : mode === "settings" ? qsTr("Bv. ondertitels, volume of pincode")
                           : qsTr("Zoek een app, zender, programma, film of radiozender")
        picker.pickLabel = mode === "radio" || mode === "podcast" ? qsTr("Toevoegen") : mode === "place" || mode === "photo" || mode === "living" ? qsTr("Kiezen") : qsTr("Openen")
        picker.emptyText = mode === "radio" ? qsTr("Geen zender gevonden. Probeer een ander woord.")
                         : mode === "podcast" ? qsTr("Geen podcast gevonden. Probeer een ander woord.") : qsTr("Niets gevonden")
        picker.open(title, focusItem, startText)
    }

    // 4.23: microfoonknop van de afstandsbediening: Zoeken openen en meteen Windows-dicteren starten
    function voiceSearch() {
        console.info("Voice search")
        if (libraryScreen.visible) libraryScreen.close()
        if (!picker.visible || pickerMode !== "all") {
            openPicker("all", qsTr("Zoeken"), root.currentSection ? root.currentSection.grid : quickRow)
        }
        if (selfTest === "voicesearch") {
            console.info("Voice search dictation (skipped in test)")   // geen Win+H op de bouwmachine
            return
        }
        voiceListening = true
        Qt.callLater(() => picker.startVoice())
    }

    // --- 4.24: spraakopdrachten. Wat Windows-dicteren in het zoekveld typt, wordt na een korte stilte
    // als opdracht gelezen: "Zet NPO 1 aan", "Radio 538", "Luister naar Qmusic", "Open Netflix",
    // "Kijk naar RTL 4", "Live tv", "Tv-gids". Bij precies één passende tegel/zender gaat die meteen open;
    // anders blijven de zoekresultaten gewoon staan.
    property bool voiceListening: false
    function parseVoiceCommand(text) {
        const t = String(text).toLowerCase().replace(/[.!?,;:]/g, " ").replace(/\s+/g, " ").trim()
        if (t === "") return null
        if (/^(live tv|live televisie|tv kijken|televisie kijken|televisie)$/.test(t)) return { special: "live", query: "", prefer: "" }
        if (/^(open )?(de )?(tv[- ]?gids|gids|televisiegids)$/.test(t)) return { special: "guide", query: "", prefer: "" }
        const patterns = [
            [/^(?:zet|doe)\s+(.+?)\s+(?:aan|op)$/, "any"],
            [/^(?:luister naar|speel|start)\s+(radio\s+.+)$/, "radio"],
            [/^(?:luister naar|speel)\s+(.+)$/, "radio"],
            [/^radio\s+(.+)$/, "radio"],
            [/^(?:kijk naar|kijk|ga naar zender|zender|zap naar)\s+(.+)$/, "channel"],
            [/^(?:open|start|ga naar|toon)\s+(.+)$/, "app"]
        ]
        for (const p of patterns) {
            const m = t.match(p[0])
            if (m) return { special: "", query: m[1].trim(), prefer: p[1] }
        }
        return null
    }
    function voiceCommandItem(cmd, items) {
        if (!cmd || cmd.query === "") return null
        const norm = (s) => String(s).toLowerCase().replace(/[^a-z0-9]/g, "")
        const q = norm(cmd.query), qRadio = norm(cmd.query.replace(/^radio\s+/, ""))
        const usable = items.filter(it => it.kind === "app" || it.kind === "radio" || it.kind === "channel")
        const rank = (it) => (cmd.prefer === it.kind ? 0 : cmd.prefer === "any" ? (it.kind === "channel" ? 1 : it.kind === "radio" ? 2 : 3) : 5)
        const sorted = (list) => list.slice().sort((a, b) => rank(a) - rank(b))
        let hits = usable.filter(it => norm(it.name) === q || (cmd.prefer === "radio" && norm(it.name) === "radio" + qRadio))
        if (hits.length > 0) return sorted(hits)[0]
        hits = usable.filter(it => norm(it.name).indexOf(cmd.prefer === "radio" ? qRadio : q) >= 0)
        hits = sorted(hits)
        // Alleen bij één duidelijke kandidaat (of één van de voorkeurssoort) meteen openen
        if (hits.length === 1 || (hits.length > 1 && rank(hits[0]) < rank(hits[1]))) return hits[0]
        return null
    }
    function runVoiceCommand() {
        if (!voiceListening || !picker.visible || pickerMode !== "all") return
        const cmd = parseVoiceCommand(picker.text)
        if (!cmd) return
        if (cmd.special !== "") {
            voiceListening = false
            picker.close()
            console.info("Voice command", cmd.special)
            if (cmd.special === "live") openLiveTv(); else openTvGuide()
            return
        }
        pickerItems = searchAll(cmd.query)
        picker.results = pickerItems
        searchStreams(cmd.query)
        const hit = voiceCommandItem(cmd, pickerItems)
        if (!hit) return
        voiceListening = false
        console.info("Voice command", hit.kind, hit.name)
        showToast("🎤 " + hit.name, 3000)
        pickResult(pickerItems.indexOf(hit))
    }
    Timer { id: voiceCommandTimer; interval: 1600; onTriggered: root.runVoiceCommand() }

    function openPodcastSearch() {
        const section = sectionFor(podcasts)
        openPicker("podcast", qsTr("Podcast toevoegen"), section ? section.grid : quickRow)
    }

    function openRadioSearch() {
        const section = sectionFor(radio)
        openPicker("radio", qsTr("Radiozender toevoegen"), section ? section.grid : quickRow)
    }

    function searchAll(q) {
        const items = []
        if (q.length < 2) return items
        const lower = q.toLowerCase()
        const models = [appModel].concat(webModels)
        for (const m of models) {
            for (let r = 0; r < m.count; ++r) {
                const name = m.nameAt(r)
                if (name.toLowerCase().indexOf(lower) >= 0) {
                    const icon = m.iconAt(r)
                    items.push({ name: name, detail: "", icon: icon.startsWith("glyph:") ? icon : icon, section: qsTr("Apps en diensten"),
                                 kind: "app", model: m, row: r, badge: parental.enabled && parental.isLocked(m.pathAt(r)) ? "🔒" : "" })
                }
            }
        }
        for (let r = 0; r < radio.count; ++r) {
            if (radio.isStation(r) && radio.nameAt(r).toLowerCase().indexOf(lower) >= 0) {
                items.push({ name: radio.nameAt(r), detail: radio.subtitleAt(r), icon: radio.iconAt(r), section: qsTr("Radio"), kind: "radio", row: r })
            }
        }
        const lib = []
        for (const item of library.movies.concat(library.shows)) {
            if ((item.title || "").toLowerCase().indexOf(lower) >= 0) {
                lib.push({ name: item.title, detail: (item.kind === "show" ? qsTr("Serie") : qsTr("Film")) + (item.year ? " · " + item.year : ""),
                           icon: item.localPoster || item.poster || "glyph:\uE8B2", section: qsTr("Films en series"), kind: "library", item: item })
            }
        }
        items.push(...lib.slice(0, 20))
        if (vod.available && !profiles.kids) {
            for (const v of vod.searchAll(q, 10)) {
                items.push({ name: v.title, detail: (v.kind === "show" ? qsTr("Serie") : qsTr("Film")) + (v.year ? " · " + v.year : "") + " · " + v.category,
                             icon: v.poster || "glyph:\uE8B2", section: qsTr("Van je tv-aanbieder"), kind: "vod", item: v })
            }
        }
        for (const c of youtubeFree.search(q, 10)) {
            items.push({ name: c.title, detail: youtubeScreen.label(c.category) + (c.content ? " · " + youtubeScreen.contentLabel(c.content) : ""),
                         icon: "glyph:\uE714", section: qsTr("Gratis op YouTube"), kind: "youtube", item: c,
                         badge: parental.enabled && parental.isLocked("https://www.youtube.com") ? "🔒" : "" })
        }
        for (const r of iptv.searchAll(q, 25)) {
            const programme = r.kind === "programme"
            const scheduled = programme && recorder.isScheduled(r.url, r.startSecs)
            items.push({ name: r.name, detail: r.detail, icon: r.icon || "glyph:\uE7F4",
                         section: programme ? qsTr("Tv-gids") : qsTr("Live tv"), kind: r.kind, data: r,
                         badge: programme ? (r.isNow ? qsTr("Nu op tv") : scheduled ? qsTr("● Opname gepland") : qsTr("Menu: opnemen")) : "" })
        }
        return items
    }

    // --- 4.27: alle films en series, met de streamingdiensten in Nederland (streamsearch.cpp) ---
    property string streamQuery: ""
    function searchStreams(q) {
        // Kinderprofiel: geen titels van buiten de eigen bibliotheek
        streamQuery = profiles.kids ? "" : q
        if (streamQuery.length < 2) {
            picker.busy = false
            streams.search("")
        } else if (!streams.ready) {
            insertStreams([streamKeyRow(qsTr("Zoeken in alle films en series"), qsTr("Vul eenmalig een gratis sleutel van TMDB in"))])
        } else {
            picker.busy = true
            streams.search(q)
        }
    }
    function streamKeyRow(name, detail) {
        return { name: name, detail: detail, icon: "glyph:\uE8D7", section: qsTr("Bij streamingdiensten"), kind: "streamkey" }
    }
    function streamRow(t) {
        const services = t.services || null
        return { name: t.title, icon: t.poster || "glyph:\uE8B2", section: qsTr("Bij streamingdiensten"), kind: "stream", data: t,
                 detail: (t.kind === "show" ? qsTr("Serie") : qsTr("Film")) + (t.year ? " · " + t.year : "")
                         + (services && services.length > 0 ? " · " + (t.paidOnly ? qsTr("Huur of koop: ") : "") + services.join(", ") : ""),
                 badge: services && services.length === 0 ? qsTr("Nu nergens") : "" }
    }
    // Onder de eigen apps, zenders en films, boven live tv en de tv-gids
    function insertStreams(rows) {
        let at = pickerItems.findIndex(it => it.kind === "channel" || it.kind === "programme")
        if (at < 0) at = pickerItems.length
        pickerItems = pickerItems.slice(0, at).concat(rows, pickerItems.slice(at))
        picker.insertResults(at, rows, pickerItems)
    }
    function openStream(t, option) {
        // Dienst staat aan bij Mijn diensten: begin bij het overzicht met series of films in plaats van op de startpagina
        const url = option.how === "home" && webVideo.directUrl(option.home || "", t.kind) || option.url
        console.info("Stream open", option.how, url)
        if (selfTest !== "") return
        const open = () => {
            radioPlayer.stopPlayback()
            if (!appModel.openWebsite(url)) {
                showToast(option.service + qsTr(" kon niet worden geopend. Probeer het opnieuw."), 5000)
                return
            }
            homeBridge.externalLaunched()
            showToast(option.how === "home" ? qsTr("%1 wordt geopend. Zoek daar naar “%2”.").arg(option.service).arg(t.title)
                                            : option.service + qsTr(" wordt geopend…"), 12000)
        }
        if (option.home && parental.needsPin(option.home)) {
            pinPad.ask(option.service + qsTr(" is vergrendeld"), qsTr("Vul de pincode van het kinderslot in."),
                       (pin) => { if (!parental.check(pin)) return false; open(); return true }, streamScreen)
        } else {
            open()
        }
    }
    Connections {
        target: streams
        function onFound(query, titles, error) {
            if (!picker.visible || root.pickerMode !== "all" || query !== root.streamQuery) return
            picker.busy = false
            if (error === "key") {
                root.insertStreams([root.streamKeyRow(qsTr("Zoeken in alle films en series"), qsTr("TMDB weigert je sleutel. Kies dit om hem te controleren."))])
            } else if (titles.length > 0) {
                root.insertStreams(titles.map(root.streamRow))
            }
        }
        function onUpdated(title) {
            const i = root.pickerMode === "all" ? root.pickerItems.findIndex(it => it.kind === "stream" && it.data.key === title.key) : -1
            if (i < 0) return
            const row = root.streamRow(title)
            root.pickerItems[i].data = title
            root.pickerItems[i].detail = row.detail
            root.pickerItems[i].badge = row.badge
            picker.setDetail(i, row.detail, row.badge)
        }
        // Sleutel ingevuld vanuit het zoekscherm: meteen opnieuw zoeken
        function onChanged() {
            if (streamScreen.visible) streamScreen.reload()
            else if (picker.visible && root.pickerMode === "all" && root.pickerItems.some(it => it.kind === "streamkey")) picker.query(picker.text.trim())
        }
    }
    StreamScreen {
        id: streamScreen
        onOptionChosen: (title, option) => root.openStream(title, option)
        onOwnedChosen: (item) => {
            const back = picker.returnFocusTo
            visible = false
            picker.visible = false
            root.openLibraryItem(item, back)
        }
        onKeysRequested: keysOverlay.open(streamScreen, "streaming")
    }

    SearchPicker {
        id: picker
        onQuery: (q) => {
            if (root.pickerMode === "radio") {
                radio.searchStations(q)
            } else if (root.pickerMode === "photo") {
                photos.search(q)
            } else if (root.pickerMode === "living") {
                pixabayTimer.query = q         // pas zoeken als je even niet typt (Pixabay telt elke vraag)
                pixabayTimer.restart()
            } else if (root.pickerMode === "name") {
                picker.results = q.length > 0 ? [{ name: qsTr("Opslaan als “") + q + "”", detail: qsTr("Enter om het profiel te maken"), icon: "glyph:\uE77B" }] : []
            } else if (root.pickerMode === "settings") {
                picker.results = settingsMenus.findSettings(q)
            } else if (root.pickerMode === "place") {
                if (q.length >= 2) weather.searchPlaces(q)
            } else if (root.pickerMode === "podcast") {
                if (q.length >= 2) podcasts.search(q)
            } else {
                root.pickerItems = root.searchAll(q)
                picker.results = root.pickerItems
                console.info("Search", q, root.pickerItems.length)
                root.searchStreams(q)
                if (root.voiceListening) voiceCommandTimer.restart()
            }
        }
        onPicked: (index) => root.pickResult(index)
        onSecondary: (index) => root.pickResult(index, true)
    }
    Connections {
        target: radio
        function onResultsChanged() {
            if (root.pickerMode !== "radio") return
            picker.busy = radio.searching
            picker.results = radio.results.map((r, i) => ({ name: r.name, detail: r.detail, icon: r.logo,
                                                             badge: radio.hasResult(i) ? qsTr("✓ Toegevoegd") : "" }))
        }
    }
    Connections {
        target: podcasts
        function onResultsChanged() {
            if (root.pickerMode !== "podcast") return
            picker.busy = podcasts.searching
            picker.results = podcasts.results.map(r => ({ name: r.title, detail: r.author, icon: r.image || "glyph:\uE720" }))
        }
    }
    Connections {
        target: picker
        function onVisibleChanged() {
            if (picker.visible) return
            root.voiceListening = false
            // Zoeken in Instellingen: Terug gaat naar het menu waar je vandaan kwam
            if (root.pickerMode === "settings") {
                root.pickerMode = ""
                Qt.callLater(() => settingsMenus.openSettings(""))
            }
        }
    }
    Connections {
        target: photos
        function onResultsChanged() {
            if (root.pickerMode !== "photo") return
            picker.busy = photos.busy
            picker.results = photos.results.map(p => ({ name: p.name, detail: p.detail, icon: p.thumb }))
        }
        function onDownloaded(file, credit) {
            if (appModel.setBackground(file)) {
                root.setLiving("off")
                picker.close()
                root.showToast(qsTr("Nieuwe achtergrond. ") + credit, 6000)
            }
        }
        function onFailed(message) { root.showToast(message, 5000) }
    }
    Timer { id: pixabayTimer; property string query; interval: 600; onTriggered: if (root.pickerMode === "living") videoSearch.search(query) }
    Connections {
        target: videoSearch
        function onResultsChanged() {
            if (root.pickerMode !== "living") return
            picker.busy = videoSearch.busy
            picker.results = videoSearch.results.map(p => ({ name: p.name, detail: p.detail, icon: p.thumb }))
        }
        function onProgress(percent) { root.showToast(qsTr("Video wordt opgehaald… %1%").arg(percent), 20000) }
        function onDownloaded(file, credit) {
            appModel.setSetting("livingVideo", String(file))
            appModel.setSetting("livingCredit", credit)
            root.setLiving("video")
            if (root.pickerMode === "living" && picker.visible) picker.close()
            root.showToast(qsTr("Nieuwe achtergrond. ") + credit, 6000)
        }
        function onFailed(message) { root.showToast(message, 6000) }
    }
    Connections {
        target: weather
        function onPlacesChanged() {
            if (root.pickerMode !== "place") return
            picker.results = weather.places.map(p => ({ name: p.name, detail: p.detail, icon: "📍" }))
        }
    }

    function pickResult(index, secondary) {
        if (index < 0) return
        if (pickerMode === "settings") {
            const hit = picker.results[index]
            if (!hit || secondary) return
            pickerMode = ""
            picker.close()
            settingsMenus.showSetting(hit)
            return
        }
        if (pickerMode === "radio") {
            if (radio.addResult(index)) {
                showToast(picker.nameAt(index) + qsTr(" staat nu in de rij Radio"))
                picker.results = radio.results.map((r, i) => ({ name: r.name, detail: r.detail, icon: r.logo,
                                                                 badge: radio.hasResult(i) ? qsTr("✓ Toegevoegd") : "" }))
            } else {
                showToast(picker.nameAt(index) + qsTr(" staat al in de rij Radio"))
            }
            return
        }
        if (pickerMode === "podcast") {
            if (podcasts.addResult(index)) {
                showToast(picker.nameAt(index) + qsTr(" staat nu in Mijn podcasts"))
                picker.close()
            }
            return
        }
        if (pickerMode === "name") {
            const name = picker.text.trim()
            if (name === "") return
            const id = profiles.add(name, settingsMenus.pendingKidsProfile)
            picker.close()
            menu.open(qsTr("Profiel %1 is gemaakt").arg(name), [
                { label: qsTr("Nu naar ") + name + qsTr(" wisselen"), action: "profile-switch:" + id },
                { label: qsTr("Later"), action: "" }
            ], root.menuFocus())
            return
        }
        if (pickerMode === "photo") {
            showToast(qsTr("Foto wordt opgehaald…"), 20000)
            photos.download(index)
            return
        }
        if (pickerMode === "living") {
            showToast(qsTr("Video wordt opgehaald…"), 20000)
            videoSearch.download(index)
            return
        }
        if (pickerMode === "place") {
            weather.choosePlace(index)
            picker.close()
            showToast(qsTr("Weer voor ") + picker.nameAt(index))
            return
        }
        const it = pickerItems[index]
        if (!it) return
        if (it.kind === "programme" && (secondary || !it.data.isNow)) {
            // Toekomstig programma: opnemen in- of uitplannen
            const d = it.data
            recorder.toggleSchedule(d.channel, d.url, d.name, d.startSecs, d.stopSecs)
            const on = recorder.isScheduled(d.url, d.startSecs)
            showToast(on ? qsTr("● Wordt opgenomen: ") + d.name : qsTr("Opname geannuleerd: ") + d.name, 5000)
            pickerItems[index].badge = on ? qsTr("● Opname gepland") : qsTr("Menu: opnemen")
            picker.results = pickerItems
            return
        }
        if (it.kind === "stream") {
            // Het zoekscherm blijft eronder staan: Terug brengt je bij de resultaten
            const own = (it.data.kind === "show" ? library.shows : library.movies).find(m => m.tmdbId === it.data.tmdbId)
            streamScreen.open(it.data, own, picker.resultList)
            return
        }
        if (it.kind === "streamkey") {
            keysOverlay.open(picker.resultList)
            return
        }
        picker.visible = false
        const back = picker.returnFocusTo
        if (back) back.forceActiveFocus()
        if (it.kind === "app") {
            launch(it.model, it.row)
        } else if (it.kind === "radio") {
            radioPlayer.open(it.row, back || quickRow)
        } else if (it.kind === "library") {
            openLibraryItem(it.item, back)
        } else if (it.kind === "youtube") {
            openYoutubeChannel(it.item, back || quickRow)
        } else if (it.kind === "vod") {
            openVod(it.item.kind, back || quickRow, it.item)
        } else {
            const playChannel = () => {
                radioPlayer.stopPlayback()
                iptvScreen.open(back || mediaGrid())
                const row = iptv.showChannel(it.data.url)
                if (row >= 0) iptvScreen.play(row)
            }
            if (parental.needsPin("bigscreen:iptv")) {
                pinPad.ask(qsTr("Live tv is vergrendeld"), qsTr("Vul de pincode van het kinderslot in."), (pin) => { if (!parental.check(pin)) return false; playChannel(); return true }, back || quickRow)
            } else {
                playChannel()
            }
        }
    }

    PinPad {
        id: pinPad
    }

    RemoteOverlay {
        id: remoteOverlay
    }

    // --- Herinnering: melding 2 minuten voor een programma, ook als er iets anders voorop staat ---
    // 4.25: "Bij het begin overschakelen" zet de tv vanzelf over zodra het programma begint
    property var reminderData: null
    property Item reminderBack: null        // hier was de focus voor de melding
    property var reminderSwitch: null       // melding waarvoor straks vanzelf wordt overgeschakeld
    function closeReminder() {
        reminderTimer.stop()
        reminderData = null
        const back = reminderBack && reminderBack.visible ? reminderBack : menuFocus()
        reminderBack = null
        if (back) back.forceActiveFocus()
    }
    function switchToReminder(r) {
        console.info("Reminder: switching to", r.channel)
        if (homeBridge.external) homeBridge.goHome()
        watchChannel(r.url, menuFocus())
    }
    Timer {
        interval: 1000
        repeat: true
        running: root.reminderSwitch !== null
        onTriggered: {
            const r = root.reminderSwitch
            if (r && Date.now() / 1000 >= r.start) {
                root.reminderSwitch = null
                if (root.reminderData && root.reminderData.url === r.url) { reminderTimer.stop(); root.reminderData = null }
                root.switchToReminder(r)
            }
        }
    }
    Connections {
        target: iptv
        function onReminderDue(r) {
            const w = root.Window.window
            if (root.reminderData === null) root.reminderBack = w ? w.activeFocusItem : null
            root.reminderData = r
            reminderTimer.restart()
            homeBridge.raiseWindow()
            Qt.callLater(() => reminderWatch.forceActiveFocus())
        }
    }
    Timer { id: reminderTimer; interval: 90000; onTriggered: root.closeReminder() }
    Rectangle {
        id: reminderCard
        visible: root.reminderData !== null
        z: 350
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: root.unit * 3
        width: Math.max(root.unit * 62, reminderButtons.implicitWidth + root.unit * 5)
        height: reminderColumn.implicitHeight + root.unit * 5
        radius: root.unit * 1.5
        color: "#f01d2026"
        border.color: "#ffb74d"
        border.width: 2
        Column {
            id: reminderColumn
            x: root.unit * 2.5
            y: root.unit * 2.5
            width: parent.width - root.unit * 5
            spacing: root.unit * 1.2
            Text {
                textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                width: parent.width
                color: "#ffb74d"
                font.pixelSize: root.unit * 2.2 * appModel.fontScale
                text: root.reminderData ? qsTr("🔔  Om ") + root.reminderData.time + qsTr(" op ") + root.reminderData.channel : ""
            }
            Text {
                textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                width: parent.width
                wrapMode: Text.Wrap
                color: "white"
                font.pixelSize: root.unit * 3.2 * appModel.fontScale
                font.weight: Font.DemiBold
                text: root.reminderData ? root.reminderData.title : ""
            }
            Row {
                id: reminderButtons
                spacing: root.unit * 1.2
                FocusButton {
                    id: reminderWatch
                    unit: root.unit
                    text: qsTr("Nu overschakelen")
                    onClicked: {
                        const r = root.reminderData
                        root.closeReminder()
                        if (r) root.switchToReminder(r)
                    }
                    KeyNavigation.right: reminderAtStart
                    Keys.onEscapePressed: reminderLater.clicked()
                }
                FocusButton {
                    id: reminderAtStart
                    unit: root.unit
                    text: qsTr("Bij het begin")
                    onClicked: {
                        const r = root.reminderData
                        root.closeReminder()
                        if (r) {
                            root.reminderSwitch = r
                            root.showToast(qsTr("Om %1 schakelt Mirasono over naar %2").arg(r.time).arg(r.channel), 5000)
                        }
                    }
                    KeyNavigation.left: reminderWatch
                    KeyNavigation.right: reminderLater
                    Keys.onEscapePressed: reminderLater.clicked()
                }
                FocusButton {
                    id: reminderLater
                    unit: root.unit
                    text: qsTr("Sluiten")
                    onClicked: root.closeReminder()
                    KeyNavigation.left: reminderAtStart
                    Keys.onEscapePressed: clicked()
                }
            }
        }
    }

    // --- Sfeerstand: na een tijd niets doen vanzelf naar Schilderij ---
    Timer {
        id: ambientTimer
        interval: selfTest === "ambient" ? 2000 : 20000
        repeat: true
        running: true
        onTriggered: {
            const minutes = selfTest === "ambient" ? 0.05 : appModel.setting("ambientMinutes", 10)
            if (minutes <= 0 || systemTools.idleSeconds() < minutes * 60) return
            if (Qt.application.state !== Qt.ApplicationActive && selfTest !== "ambient") return
            if (homeBridge.external || sidebar.shown || frameScreen.visible || iptvScreen.visible || libraryScreen.visible || mpc.running
                || menu.visible || picker.visible || pinPad.visible || welcomeOverlay.visible || resumeScreen.visible
                || passwordBox.visible || remoteOverlay.visible || kidsLock.visible || reminderCard.visible || recorder.recording && iptvScreen.visible) return
            console.info("Ambient mode: frame after", systemTools.idleSeconds(), "s")
            radioPlayer.visible && radioPlayer.close()
            frameScreen.open(root.menuFocus())
        }
    }

    // --- Kijktijd kinderprofiel: minuten per dag tellen, daarna pincode ---
    Timer {
        id: kidsTimer
        interval: 60000
        repeat: true
        running: profiles.kids
        property bool warned: false
        function today() { return Qt.formatDate(new Date(), "yyyy-MM-dd") }
        function used() { return parental.kidsUsed(today()) }
        function check() {
            // Oudere versies bewaarden de kijktijd per profiel in settings.ini: eenmalig overnemen
            const old = appModel.setting("kidsMinutes", 0)
            if (old > 0 && parental.kidsMinutes() === 0) { parental.setKidsMinutes(old); appModel.setSetting("kidsMinutes", 0) }
            const limit = parental.kidsMinutes()
            if (!profiles.kids || limit <= 0) return
            const left = limit - used() + parental.kidsExtra(today())
            if (left <= 5 && left > 0 && !warned) {
                warned = true
                if (homeBridge.external) homeBridge.raiseWindow()
                root.showToast(qsTr("Nog %1 minuten kijktijd voor vandaag").arg(left), 8000)
            }
            if (left <= 0 && !kidsLock.visible) {
                console.info("Kids limit reached", used(), limit)
                if (homeBridge.external) homeBridge.goHome()
                iptvScreen.visible && iptvScreen.close()
                libraryScreen.visible && libraryScreen.close()
                radioPlayer.stopPlayback()
                kidsLock.open()
            }
        }
        onTriggered: {
            // Alleen tellen als er iets gebeurt: Kijkluister voorop of een dienst/film open
            if (Qt.application.state === Qt.ApplicationActive || homeBridge.external || mpc.running) {
                parental.setKidsUsed(today(), used() + 1)
            }
            check()
        }
    }
    FocusScope {
        id: kidsLock
        anchors.fill: parent
        visible: false
        z: 380
        function open() { visible = true; kidsLockButton.forceActiveFocus() }
        Rectangle { anchors.fill: parent; color: "#f00b0c0f"; MouseArea { anchors.fill: parent } }
        Column {
            anchors.centerIn: parent
            spacing: root.unit * 2.5
            Text {
                textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                anchors.horizontalCenter: parent.horizontalCenter
                color: "white"
                font.pixelSize: root.unit * 5 * appModel.fontScale
                font.weight: Font.DemiBold
                text: qsTr("De kijktijd voor vandaag is op")
            }
            Text {
                textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                anchors.horizontalCenter: parent.horizontalCenter
                color: "#c9ccd1"
                font.pixelSize: root.unit * 2.6 * appModel.fontScale
                text: qsTr("Morgen kan ") + profiles.currentName + qsTr(" weer kijken. Met de pincode kan het nog een half uur.")
            }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: root.unit * 1.5
                FocusButton {
                    id: kidsLockButton
                    unit: root.unit
                    text: qsTr("Pincode: half uur erbij")
                    onClicked: pinPad.ask(qsTr("Nog een half uur"), qsTr("Vul de pincode van het kinderslot in."), (pin) => {
                        if (!parental.check(pin)) return false
                        parental.setKidsExtra(kidsTimer.today(), parental.kidsExtra(kidsTimer.today()) + 30)
                        kidsTimer.warned = false
                        kidsLock.visible = false
                        root.menuFocus().forceActiveFocus()
                        return true
                    }, kidsLockButton)
                    KeyNavigation.right: kidsSwitchButton
                }
                FocusButton {
                    id: kidsSwitchButton
                    visible: profiles.count > 1
                    unit: root.unit
                    text: qsTr("Ander profiel")
                    onClicked: settingsMenus.openProfileMenu()
                    KeyNavigation.left: kidsLockButton
                }
            }
        }
        Keys.onPressed: (event) => { event.accepted = true }
    }

    // --- Bij opstarten: wie kijkt er? ---
    function askWhoIsWatching() {
        const entries = profiles.list.map(p => ({ label: p.name + (p.kids ? qsTr("  (kind)") : "") + (p.current ? "   ✓" : ""),
                                                  action: p.current ? "" : "profile-switch:" + p.id }))
        menu.open(qsTr("Wie kijkt er?"), entries, root.menuFocus(), qsTr("Uitzetten kan in Instellingen → Gezin en veiligheid."))
        console.info("Who is watching:", profiles.count)
    }

    ReleaseInfo {
        id: releaseInfo
    }

    HelpOverlay {
        id: helpOverlay
    }

    WeatherOverlay {
        id: weatherOverlay
        onSettingsRequested: settingsMenus.handleMenuAction("weather-settings")
    }

    TeletextScreen {
        id: teletextScreen
    }

    // 4.33: alleen op het volume letten zolang er iets speelt (HomeBridge::checkSound)
    Binding {
        target: playback
        property: "watching"
        value: iptvScreen.playing || libraryScreen.vodScreen.player.isOpen
    }

    // --- 4.33: films op je zenders (filmguide.cpp) ---
    FilmsOnTv {
        id: filmsScreen
        onWatchRequested: (film) => {
            close()
            root.watchChannel(film.url, returnFocusTo)
        }
    }

    // --- 4.28: gratis officiële kanalen op YouTube (youtubefree.cpp) ---
    YoutubeFreeScreen {
        id: youtubeScreen
        onChannelChosen: (channel) => root.openYoutubeChannel(channel, youtubeScreen)
    }
    function openYoutubeFree() {
        const back = menuFocus()
        withYoutube(back, () => youtubeScreen.open(back))
    }
    function openYoutubeChannel(channel, back) {
        console.info("YouTube channel", channel.url)
        if (selfTest !== "") return
        withYoutube(back, () => {
            radioPlayer.stopPlayback()
            if (appModel.openWebsite(channel.url)) {
                homeBridge.externalLaunched(youtubeScreen.visible)   // de Home-knop brengt je terug bij de lijst met kanalen
                showToast(channel.title + qsTr(" wordt geopend…"), 12000)
            } else {
                showToast(channel.title + qsTr(" kon niet worden geopend. Probeer het opnieuw."), 5000)
            }
        })
    }
    // Is YouTube vergrendeld, dan eerst de pincode
    function withYoutube(back, action) {
        if (!parental.needsPin("https://www.youtube.com")) {
            action()
            return
        }
        pinPad.ask(qsTr("YouTube is vergrendeld"), qsTr("Vul de pincode van het kinderslot in."),
                   (pin) => { if (!parental.check(pin)) return false; action(); return true }, back)
    }

    // Nachtmodus: 22-7 uur (of altijd) gedimd en warmer beeld, radio zachter, slaaptimer in de bovenbalk
    property bool nightActive: false
    // 4.29: Films en series in de nieuwe stijl of die van voor 4.28
    readonly property bool classicMedia: { settingsRevision; return appModel.setting("mediaStyle", "new") === "classic" }
    function updateNight() {
        const mode = appModel.setting("night", "auto")
        const h = new Date().getHours()
        nightActive = selfTest === "night" || mode === "on" || (mode === "auto" && (h >= 22 || h < 7))
        // 4.29: maximaal volume 's nachts; geldt ook als het beeld niet wordt gedimd
        homeBridge.setMaxVolume(nightActive || h >= 22 || h < 7 ? Number(systemTools.globalSetting("nightVolume", 100)) || 100 : 100)
    }
    Timer {
        interval: 60000
        repeat: true
        running: true
        triggeredOnStart: true
        onTriggered: root.updateNight()
    }
    Connections { target: appModel; function onSettingsChanged() { root.updateNight() } }
    onNightActiveChanged: {
        console.info("Night mode", nightActive)
        radioPlayer.maxVolume = nightActive ? 0.5 : 1.0
    }
    Rectangle {
        anchors.fill: parent
        z: 400
        visible: root.nightActive
        color: "#3a1a0c00"   // warm en iets donkerder
        enabled: false
    }

    // Profielknop in de bovenbalk zodra er meer dan één profiel is
    Connections {
        target: profiles
        function onChanged() { root.syncProfileButton() }
    }
    function syncProfileButton() {
        let index = -1
        for (let i = 0; i < quickModel.count; ++i) if (quickModel.get(i).uri === "profile") index = i
        if (profiles.count > 1 && index < 0) {
            quickModel.insert(0, { label: profiles.currentName, code: 0xE77B, uri: "profile", about: qsTr("Ander profiel kiezen") })
        } else if (profiles.count <= 1 && index >= 0) {
            quickModel.remove(index)
        }
    }

    // Opstarten waar je was: kader op de laatst geopende tegel; radio eventueel hervatten
    Timer {
        id: startWhereLeft
        interval: 400
        onTriggered: {
            root.syncProfileButton()
            kidsTimer.check()
            if ((selfTest === "" || selfTest === "whoswatching") && profiles.count > 1 && systemTools.globalSetting("askProfile", true)
                && !systemTools.hasArgument("--profile-chosen") && !welcomeOverlay.visible) {
                root.askWhoIsWatching()
                return
            }
            const cat = usage.lastCategory
            const src = cat !== "" ? usage.sourceModel(cat) : null
            const row = src ? usage.sourceRow(cat, usage.lastPath) : -1
            if (cat === "radio" && row >= 0 && appModel.setting("resumeRadio", false) && selfTest === "") {
                radioPlayer.open(row, mediaGrid())
                radioPlayer.close()
            }
            const sec = src ? sectionFor(src) : null
            if (sec && row >= 0 && !welcomeOverlay.visible && selfTest === "") {
                sec.grid.currentIndex = row
                sec.grid.forceActiveFocus()
                console.info("Start where left:", src.nameAt(row))
            }
        }
    }

    // Tegel Verder kijken (rij Media, naast Schilderij)
    ResumeScreen {
        id: resumeScreen
        onPlayRequested: (row) => { resumeScreen.visible = false; root.launch(resume, row) }
        onMenuRequested: (row) => {
            editModel = resume
            editRow = row
            menu.open(resume.nameAt(row), [
                { label: qsTr("Verder kijken"), action: "resume-play" },
                { label: qsTr("Uit de lijst halen"), action: "resume-remove" },
                { label: qsTr("Annuleren"), action: "" }
            ], resumeScreen)
        }
    }
    Connections {
        target: resume
        function onCountChanged() { appModel.setResumeCount(resume.count) }
        Component.onCompleted: appModel.setResumeCount(resume.count)
    }

    // Stil bijwerken: klein bericht rechtsonder; installeren zodra er niets speelt
    Rectangle {
        id: updateBanner
        readonly property bool shown: updater.phase !== "" && !iptvScreen.visible && !libraryScreen.visible && !frameScreen.visible
                                      && !radioPlayer.visible && !picker.visible
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.rightMargin: root.unit * 2
        anchors.bottomMargin: root.unit * 7
        z: 40
        width: updateText.implicitWidth + root.unit * 4
        height: root.unit * 5
        radius: height / 2
        color: "#e61d2a40"
        border.color: "#55ffffff"
        border.width: 1
        opacity: shown ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 300 } }
        Text {
            textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
            id: updateText
            anchors.centerIn: parent
            color: "white"
            font.pixelSize: root.unit * 2 * appModel.fontScale
            text: updater.phase === "downloading" ? qsTr("⬇  Nieuwe versie ") + updater.latest + qsTr(" wordt op de achtergrond gedownload…")
                : updater.phase === "ready" ? qsTr("✓  Mirasono ") + updater.latest + qsTr(" wordt geïnstalleerd zodra er niets speelt")
                : qsTr("⟳  Mirasono ") + updater.latest + qsTr(" wordt geïnstalleerd en start zo opnieuw…")
        }
    }
    Timer {
        interval: 10000
        repeat: true
        running: updater.phase === "ready"
        onTriggered: {
            const idle = !radioPlayer.active && !musicScreen.active && !phoneMedia.visible && !iptvScreen.visible && !libraryScreen.visible && !mpc.running && !recorder.recording
                         && !homeBridge.external && !menu.visible && !picker.visible && !pinPad.visible && !frameScreen.visible
            if (idle) updater.installNow()
        }
    }

    // Zwevende Home-knop bovenaan, rechts van het midden, zolang een app of website voorop staat
    HomeButton {}
    MousePointer {}
    IntroButton {}
    // 4.26: voorbeeld terwijl je bij Instellingen het uiterlijk van ondertitels kiest
    Rectangle {
        id: subtitleSample
        function show() { sampleTimer.restart() }
        visible: sampleTimer.running && menu.visible
        z: 200
        // Naast het menu, dat het midden van het scherm vult
        anchors.left: parent.left
        anchors.leftMargin: root.unit * 3
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.unit * 10
        width: sampleText.width + root.unit * 3
        height: sampleText.height + root.unit * 1.5
        radius: root.unit * 0.6
        color: playback.subBackgroundValue
        Timer { id: sampleTimer; interval: 8000 }
        Text {
            id: sampleText
            anchors.centerIn: parent
            width: Math.min(implicitWidth, root.width * 0.24)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            color: playback.subColorValue
            style: playback.subBackground === "none" ? Text.Outline : Text.Normal
            styleColor: "black"
            font.pixelSize: (root.unit * 4.4 * playback.subScale) * appModel.fontScale
            font.weight: Font.Medium
            text: qsTr("Zo zien de ondertitels eruit")
        }
    }
    Connections {
        target: subtitleFinder
        function onMessage(text) { root.showToast(text, 6000) }
    }

    // --- 4.24 ---
    PodcastScreen { id: podcastScreen }
    PhoneMedia { id: phoneMedia }
    MusicScreen { id: musicScreen }
    WakeRadio { id: wakeRadio; root: root }
    Connections {
        target: remote
        function onMediaReceived(url, video) { phoneMedia.show(url, video) }
        // 4.25: telefoon of andere pc: deze zender op de tv, of de tv laat de verbinding met de aanbieder los
        function onShowOnTv(url) {
            if (homeBridge.external) homeBridge.goHome()
            root.watchChannel(url, root.menuFocus())
        }
        function onTakeOver() {
            if (iptvScreen.playing) {
                iptvScreen.stop()
                root.showToast(qsTr("Een ander apparaat kijkt nu verder"))
            }
        }
    }
    // Volumebalk bij volume hoger/lager (ook boven andere apps), zie VolumeOsd.qml
    VolumeOsd { id: volumeOsd }

    // Home-toets, Home-knop, Esc lang ingedrukt of Guide op de controller: terug naar de tegels
    Connections {
        target: gamepad
        function onHomeRequested() { root.goHomeScreen() }
    }
    // Alleen voor de tests van de tabbladen-layout: na menu's en omschakelen moet de focus op een zichtbaar item staan
    function tabsTest(mode) {
        const focusOk = (what) => {
            const f = root.Window.window ? root.Window.window.activeFocusItem : null
            const inGrid = currentSection !== null && currentSection.grid.activeFocus
            console.info("Tabs focus", what, "ok", f !== null && f.visible, "grid", inGrid, "tabs", tabsMode, "sections", sectionDefs.length,
                         "current", currentSection !== null, "item", f ? String(f).split("(")[0] : "none")
        }
        const tabIndex = (id) => visibleTabs.findIndex(t => t.id === id)
        console.info("Tabs visible:", visibleTabs.map(t => t.id).join(","), "first section", sectionDefs.length > 0 ? sectionDefs[0].title : "-")
        if (mode === "tabs-apps" || mode === "tabs-tv" || mode === "tabs-films") {
            tabList.forceActiveFocus()
            selectTab(tabIndex(mode.slice(5)))
            Qt.callLater(() => {
                enterTabContent()
                testStep.run(1500, () => focusOk(mode))
            })
            return
        }
        focusSection(0, 0, false)
        testStep.run(1200, () => {
            focusOk("content")
            // Tabblad wisselen en terug
            tabList.forceActiveFocus()
            selectTab(1)
            selectTab(0)
            Qt.callLater(() => {
                focusSection(0, 0, false)
                // Tegelmenu openen en sluiten
                testStep.run(800, () => {
                    openTileMenu(sectionDefs[0].model, 0, currentSection.grid)
                    testStep.run(1000, () => {
                        menu.close()
                        testStep.run(800, () => {
                            focusOk("after-menu")
                            // Terug naar klassiek en weer naar tabbladen
                            settingsMenus.handleMenuAction("layout")
                            testStep.run(1500, () => {
                                focusOk("classic")
                                settingsMenus.handleMenuAction("layout")
                                testStep.run(1500, () => {
                                    focusSection(0, 0, false)
                                    testStep.run(800, () => {
                                        focusOk("tabs-again")
                                        // Knop Openen past in het vlak, ook met grote letters
                                        const normal = homeTabs.openButtonFits()
                                        appModel.fontScale = 1.25
                                        testStep.run(700, () => {
                                            console.info("Open button ok", normal && homeTabs.openButtonFits(), normal, homeTabs.heroNumbers())
                                            appModel.fontScale = 1.0
                                        })
                                    })
                                })
                            })
                        })
                    })
                })
            })
        })
    }

    function goHomeScreen() {
        console.info("Home screen")
        if (pickerMode === "settings") pickerMode = ""     // niet terug naar het menu
        if (undoBar.visible) undoBar.close()
        if (passwordBox.visible) passwordBox.close()
        if (sidebar.shown) sidebar.close()
        if (menu.visible) menu.close()
        if (streamScreen.visible) streamScreen.close()
        if (moreScreen.visible) moreScreen.close()
        if (picker.visible) picker.close()
        if (pinPad.visible) pinPad.close()
        if (radioPlayer.visible) radioPlayer.close()
        if (musicScreen.visible) musicScreen.close()
        if (phoneMedia.visible) phoneMedia.close()
        if (iptvScreen.visible) iptvScreen.close()
        if (libraryScreen.visible) libraryScreen.close()
        if (frameScreen.visible) frameScreen.close()
        if (resumeScreen.visible) resumeScreen.close()
        if (releaseInfo.visible) releaseInfo.close()
        if (weatherOverlay.visible) weatherOverlay.close()
        if (teletextScreen.visible) teletextScreen.close()
        if (youtubeScreen.visible) youtubeScreen.close()
        if (filmsScreen.visible) filmsScreen.close()
        Qt.callLater(() => focusSection(0, 0, false))
    }

    // Zelftests (BIGSCREEN_SELFTEST), zie SelfTests.qml
    SelfTests {
        id: selfTests
        root: root
    }

    // Alleen voor de tests: iets later uitvoeren
    Timer {
        id: testStep
        property var action: null
        function run(ms, fn) { action = fn; interval = ms; restart() }
        onTriggered: if (action) action()
    }

    // Opruimen van opnames: Kijkluister vraagt het eerst
    Connections {
        target: recorder
        function onCleanupSuggested(count, reason) {
            if (iptvScreen.visible || libraryScreen.visible || radioPlayer.visible || musicScreen.visible || menu.visible) {
                return   // later nog eens (de opnemer vraagt het hooguit eens per dag)
            }
            settingsMenus.askCleanup(false)
        }
    }

    // Nieuwe versie
    Connections {
        target: updater
        function onChecked(manual) {
            const onHold = updater.held !== "" && !updater.shouldOffer() && !manual
            if (onHold) {
                return   // teruggezet naar een eerdere versie: niet opnieuw aanbieden
            } else if (updater.silent && updater.updateAvailable) {
                if (manual) root.showToast(qsTr("Mirasono ") + updater.latest + qsTr(" wordt op de achtergrond opgehaald en geïnstalleerd"), 6000)
            } else if (updater.shouldOffer() || (manual && updater.updateAvailable)) {
                menu.open(qsTr("Mirasono ") + updater.latest + qsTr(" is er"), [
                    { label: qsTr("Nu bijwerken"), action: "update-install" },
                    { label: qsTr("Later"), action: "update-later" }
                ], root.currentSection ? root.currentSection.grid : quickRow,
                   qsTr("Je hebt nu ") + updater.current + qsTr(". Bijwerken duurt ongeveer een minuut; daarna start Mirasono vanzelf weer."))
            } else if (manual) {
                root.showToast(updater.status, 6000)
            }
        }
    }
    Connections {
        target: updater
        function onOlderVersionsChanged(ok) {
            const list = updater.olderVersions
            if (!ok || list.length === 0) {
                root.showToast(ok ? qsTr("Er zijn geen eerdere versies te vinden") : qsTr("Eerdere versies ophalen lukte niet. Is er internet?"), 5000)
                return
            }
            menu.open(qsTr("Vorige versie terugzetten"),
                      list.map(o => ({ label: qsTr("Mirasono %1").arg(o.version) + (o.date ? "   (" + o.date + ")" : ""), action: "rollback-ask:" + o.version }))
                          .concat([{ label: qsTr("Terug"), action: "grp:system" }]),
                      root.menuFocus(), qsTr("Handig als er na een update iets niet meer goed werkt. Nu geïnstalleerd: %1.").arg(updater.current))
        }
        function onChanged() {
            if (updater.phase === "" && updater.busy && updater.progress > 0 && updater.status !== "") {
                root.showToast(updater.status + (updater.progress > 0 ? "  " + Math.round(updater.progress * 100) + "%" : ""), 60000)
            }
        }
    }
    Connections {
        target: cec
        function onChanged() {
            if (cec.connected) root.showToast(qsTr("📺 Tv-afstandsbediening verbonden"), 4000)
        }
    }
    // Test: volgende zender zodra deze speelt of echt niet lukt (reserve-adressen krijgen de tijd)
    Timer {
        id: radioTestTimer
        property int waited: 0
        interval: 1000
        repeat: true
        onTriggered: {
            waited += 1
            if (waited < 4 || (radioPlayer.loading && waited < 25)) {
                return
            }
            waited = 0
            const next = radio.nextStation(radioPlayer.row, 1)
            if (next <= radioPlayer.row) {
                stop()
            } else {
                radioPlayer.tune(next)
            }
        }
    }

    // Films en Series: eigen scherm met de bibliotheek
    LibraryScreen {
        id: libraryScreen
        // Vanuit live tv geopend: Terug gaat weer naar de zenderlijst
        onVodLeft: {
            if (root.vodFromTv) iptvScreen.open(root.mediaGrid())
            root.vodFromTv = false
        }
    }
    Connections {
        target: webVideo
        function onInternalRequested(target) { youtubeScreen.open(root.menuFocus()) }
    }

    Connections {
        target: library
        function onTrailerReady(title, url) { root.openTrailer(title, url) }
    }

    Connections {
        target: appModel
        function onInternalRequested(target) {
            if (target === "bigscreen:resume") {
                resumeScreen.open(mediaGrid())
            } else if (target === "bigscreen:radio-now") {
                radioPlayer.show(mediaGrid())
            } else if (target === "bigscreen:regional") {
                iptvScreen.open(mediaGrid(), "Regionale tv")
            } else if (target === "bigscreen:iptv") {
                iptvScreen.open(mediaGrid())
            } else if (target === "bigscreen:frame") {
                frameScreen.open(mediaGrid())
            } else if (target === "bigscreen:teletext") {
                teletextScreen.open(mediaGrid(), false)
            } else if (target === "bigscreen:tvfilms") {
                filmsScreen.open(mediaGrid())
            } else if (target === "bigscreen:music") {
                musicScreen.open(mediaGrid())
            } else {
                libraryScreen.open(target === "bigscreen:shows" ? "shows" : "movies", mediaGrid())
            }
        }
    }
}
