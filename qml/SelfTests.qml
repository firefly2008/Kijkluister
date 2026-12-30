// Zelftests en schermafbeeldingen voor de bouwstraat (alleen via BIGSCREEN_SELFTEST).
// Losgehaald uit Main.qml zodat die over de app zelf gaat. Gebruikt de id's uit Main.qml
// (libraryScreen, iptvScreen, ...) en root.* voor de functies en eigenschappen van Main.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import Kijkluister.Audio

QtObject {
    id: selfTests
    required property Item root
    readonly property LoudnessMeter loudnessTest: LoudnessMeter {}

    // Wordt aangeroepen vanuit Main.qml Component.onCompleted
    function start() {
        if (selfTest === "addtile") {
            addOverlay.open(quickRow)
        } else if (selfTest === "podcasts") {
            Qt.callLater(() => root.focusSection(root.sectionDefs.findIndex(d => d.model === webPodcasts), 1, false))
        } else if (selfTest === "moveask") {
            root.focusSection(0, 2, false)
            root.editModel = webVideo
            root.editRow = 2
            Qt.callLater(() => settingsMenus.handleMenuAction("move-down"))
        } else if (selfTest === "library") {
            libraryScreen.open("shows", root.mediaGrid())
        } else if (selfTest === "librarymovies") {
            libraryScreen.open("movies", root.mediaGrid())
        } else if (selfTest === "librarydetail") {
            libraryScreen.autoOpen = "detail"
            libraryScreen.open("shows", root.mediaGrid())
        } else if (selfTest === "libraryepisodes") {
            libraryScreen.open("shows", root.mediaGrid())
            testStep.run(30000, () => {
                const shows = library.shows
                let withInfo = 0
                for (let i = 0; i < shows.length; ++i) {
                    const eps = shows[i].episodes || []
                    for (let j = 0; j < eps.length; ++j) {
                        if (eps[j].overview) { ++withInfo; break }
                    }
                }
                console.info("Episode info", withInfo >= 1 ? "ok" : "fail", withInfo, "of", shows.length)
            })
        } else if (selfTest === "iptv" || selfTest === "iptvplay" || selfTest === "iptvsources") {
            // Test: openbare lijst met vrij beschikbare Nederlandse zenders (iptv-org)
            if (iptv.sources.length === 0) {
                iptv.addSource("m3u-url", "Test", "https://iptv-org.github.io/iptv/countries/nl.m3u", "", "")
            }
            iptvScreen.autoPlay = selfTest === "iptvplay"
            iptvScreen.open(root.mediaGrid())
            if (selfTest === "iptvsources") {
                iptvScreen.openSources()
            }
        } else if (selfTest === "iptvbar" || selfTest === "iptvepg") {
            iptv.group = "Alle zenders"   // test: de testzenders staan niet in de groep Nederland
            // Test: eigen lijst met gids (aangemaakt door de CI)
            if (iptv.sources.length === 0) {
                iptv.addSource("m3u-file", "Gids-test", selfTestM3u, "", "")
            }
            iptvScreen.autoPlay = true
            iptvScreen.pinInfo = selfTest === "iptvbar"
            iptvScreen.autoGuide = selfTest === "iptvepg"
            iptvScreen.open(root.mediaGrid())
        } else if (selfTest.startsWith("frame")) {
            // Test: frame-chicago, frame-met, frame-nature, frame-mix, frame-lijst, frame-settings
            const kinds = { "frame-chicago": 0, "frame-met": 1, "frame-nature": 2, "frame-unsplash": 3, "frame-mix": 4, "frame-lijst": 0, "frame-settings": 2, "frame-esc": 2, "frame-mouseesc": 0 }
            frame.source = kinds[selfTest] !== undefined ? kinds[selfTest] : 0
            frame.fill = selfTest !== "frame-lijst"
            frame.interval = 5
            frameScreen.open(root.mediaGrid())
            if (selfTest === "frame-settings") {
                frameScreen.openSettings()
            }
        } else if (selfTest === "record" || selfTest === "recordpanel") {
            iptv.group = "Alle zenders"   // test: de testzenders staan niet in de groep Nederland
            // Test: zender uit de testlijst 20 seconden opnemen naar een testmap
            if (iptv.sources.length === 0) {
                iptv.addSource("m3u-file", "Gids-test", selfTestM3u, "", "")
            }
            recorder.folder = selfTestRecordDir
            iptvScreen.autoPlay = true
            iptvScreen.autoRecord = selfTest
            iptvScreen.open(root.mediaGrid())
        } else if (selfTest === "recordlocal") {
            // 4.23: opnemen van een lokale stream (rooktest serveert die op 127.0.0.1), zonder internet
            if (!iptv.sources.some(s => s.name === "Lokale test")) iptv.addSource("m3u-file", "Lokale test", selfTestM3uLocal, "", "")
            recorder.folder = selfTestRecordDir
            testStep.run(6000, () => {
                iptv.group = "Alle zenders"
                iptv.search = "Lokale testzender"
                console.info("Local stream channels", iptv.count, iptv.count > 0 ? iptv.channelAt(0).name : "")
                iptvScreen.autoPlay = true
                iptvScreen.autoRecord = "record"
                iptvScreen.open(root.mediaGrid())
            })
        } else if (selfTest === "timeshift") {
            // 4.24: live tv pauzeren en verder kijken uit de buffer (lokale stream van de rooktest)
            if (!iptv.sources.some(s => s.name === "Lokale test")) iptv.addSource("m3u-file", "Lokale test", selfTestM3uLocal, "", "")
            testStep.run(6000, () => {
                iptv.group = "Alle zenders"
                iptv.search = "Lokale testzender"
                iptvScreen.autoPlay = true
                iptvScreen.open(root.mediaGrid())
                testStep.run(9000, () => {
                    iptvScreen.togglePause()
                    console.info("Timeshift paused", iptvScreen.tsMode, iptvScreen.tsPaused)
                    testStep.run(14000, () => {
                        console.info("Timeshift buffered", Math.round(timeShift.bufferedSeconds))
                        iptvScreen.togglePause()
                    })
                })
            })
        } else if (selfTest === "vod" || selfTest === "download" || selfTest === "reserve" || selfTest === "nieuw429") {
            // 4.27.1: films en series, reservezender en regels als #EXTVLCOPT (scripts/testtv.py)
            const add = (kind, name, url, user, pass) => { if (!iptv.sources.some(s => s.name === name)) iptv.addSource(kind, name, url, user, pass) }
            if (selfTest !== "reserve") {
                // Een M3U-link met gebruikersnaam en wachtwoord moet net zo goed werken als losse inloggegevens
                add("m3u-url", "Testaanbieder films", selfTestTv + "/get.php?username=u&password=w&type=m3u_plus&output=ts", "", "")
                testStep.run(3000, selfTest === "vod" ? testVod : selfTest === "nieuw429" ? testNew : testDownload)
            } else {
                add("m3u-url", "Eerste aanbieder", selfTestTv + "/uitval.m3u", "", "")
                add("m3u-url", "Tweede aanbieder", selfTestTv + "/tweede.m3u", "", "")
                const ready = (left) => testStep.run(1000, () => {
                    if ((iptv.groups.indexOf("Uitval") < 0 || iptv.groups.indexOf("Tweede") < 0) && left > 0) ready(left - 1)
                    else testReserve()
                })
                ready(60)
            }
        } else if (selfTest === "thema") {
            // 4.31: Google TV- en Apple TV-thema met de nieuwste films en series van de aanbieder (scripts/testtv.py, gebruiker "thema")
            appModel.setSetting("livingBackground", "")
            appModel.setSetting("layout", "classic")
            root.layoutName = "classic"
            appModel.setSetting("showcase", true)
            if (!iptv.sources.some(s => s.name === "Testaanbieder thema")) iptv.addSource("m3u-url", "Testaanbieder thema", selfTestTv + "/get.php?username=thema&password=w&type=m3u_plus&output=ts", "", "")
            testStep.run(3000, testThemes)
        } else if (selfTest === "nieuw432" || selfTest === "nieuw432-lang") {
            testNew432(selfTest === "nieuw432-lang")     // lang: wacht ook tot het kinderslot vanzelf dichtgaat
        } else if (selfTest === "menus") {
            // 4.31: menu's, tabblad Films & Series, het gezamenlijke filmscherm en de knoppen onder de infobalk
            appModel.setSetting("layout", "classic")
            root.layoutName = "classic"
            if (!iptv.sources.some(s => s.name === "Testaanbieder Xtream")) iptv.addSource("m3u-url", "Testaanbieder Xtream", selfTestTv + "/get.php?username=u&password=w&type=m3u_plus&output=ts", "", "")
            library.configureFolders([selfTestRecordDir], [], "")
            testStep.run(3000, testMenus)
        } else if (selfTest === "nieuw430") {
            iptv.addSource("m3u-url", "Hapertest", selfTestTv + "/hapert.m3u", "", "")
            const ready = (left) => testStep.run(1000, () => {
                if (iptv.groups.indexOf("Hapert") < 0 && left > 0) ready(left - 1)
                else testRound430()
            })
            ready(60)
        } else if (selfTest === "living") {
            // 4.30: kiezen, uitzetten en stil als er iets voor staat
            appModel.setSetting("livingBackground", "")     // een eerdere test zette hem uit
            const start = root.livingScene
            settingsMenus.handleMenuAction("living-set:off")
            const off = root.livingScene === "off" && !livingBackground.shown
            settingsMenus.handleMenuAction("living-set:sea")
            const sea = root.livingScene === "sea" && livingBackground.shown
            settingsMenus.handleMenuAction("living-set:" + "aurora")
            menu.close()
            testStep.run(6000, () => console.info("Living ok", start === "aurora" && off && sea && livingBackground.shown, root.livingScene))
        } else if (selfTest === "livebuffer") {
            // 4.30: voorraad voor live tv, tegen een zender die steeds even stokt (scripts/testtv.py)
            iptv.addSource("m3u-url", "Hapertest", selfTestTv + "/hapert.m3u", "", "")
            const ready = (left) => testStep.run(1000, () => {
                if (iptv.groups.indexOf("Hapert") < 0 && left > 0) ready(left - 1)
                else testLiveBuffer()
            })
            ready(60)
        } else if (selfTest === "landen" || selfTest === "landen-echt") {
            // Tv-gidsen per land. landen-echt: met de hand, eigen lijst in selfTestTv en de gidsen van internet
            const real = selfTest === "landen-echt"
            iptv.addSource("m3u-url", "Europa", real ? selfTestTv : selfTestTv + "/europa.m3u", "", "")
            const ready = (left) => testStep.run(1000, () => {
                if (iptv.groups.indexOf(real ? "SE | ALGEMEEN" : "Europa") < 0 && left > 0) { ready(left - 1); return }
                iptv.group = real ? "Alle zenders" : "Europa"
                testCountries(real)
            })
            ready(60)
        } else if (selfTest === "manage") {
            // Zenderbeheer: testen, categorieën, gids koppelen, kwaliteit en zelf bewerken (scripts/testtv.py)
            iptv.addSource("m3u-url", "Beheertest", selfTestTv + "/beheer.m3u", "", "")
            const ready = (left) => testStep.run(1000, () => {
                if (iptv.groups.indexOf("NL | BEHEER") < 0 && left > 0) ready(left - 1)
                else testManage()
            })
            ready(60)
        } else if (["catchup", "zapbar", "teletext", "nosteletext", "devices", "recommend", "reminderswitch", "margins", "watchlist", "quiet433"].indexOf(selfTest) >= 0) {
            // 4.25: tegen de nagebootste aanbieder (scripts/testtv.py)
            if (!iptv.sources.some(s => s.name === "Testaanbieder")) iptv.addSource("m3u-url", "Testaanbieder", selfTestTv + (selfTestTv.indexOf("get.php") > 0 ? "" : "/lijst.m3u"), "", "")
            // Wachten tot de zenders en hun gids er zijn (in de rooktest staan er ook andere bronnen in)
            const ready = (left) => testStep.run(1000, () => {
                if (iptv.groups.indexOf("Test") >= 0) iptv.group = "Test"
                const ok = iptv.group === "Test" && iptv.count === 4 && iptv.guide(0).length > 0
                if (!ok && left > 0) { ready(left - 1); return }
                console.info("Test provider channels", iptv.count, "guide", iptv.guide(0).length)
                testTv(selfTest)
            })
            ready(60)
        } else if (selfTest === "recordingsrow") {
            // 4.24: rij Opnames op de startpagina (rooktest zet een opname klaar)
            recorder.folder = selfTestRecordDir
            recordings.refresh()
            testStep.run(1500, () => {
                const sec = root.sectionFor(recordings)
                console.info("Recordings row ok", recordings.count > 0 && sec !== null, recordings.count, recordings.subtitleAt(0))
                recordings.setWatched(0, true)
                console.info("Recordings watched", recordings.watchedAt(0), recordings.subtitleAt(0))
            })
        } else if (selfTest === "refreshrate") {
            // 4.24: beeldfrequentie: welke frequenties kan dit scherm, en welke past bij 25 en 24 beelden per seconde
            const rates = displayMode.refreshRates()
            console.info("Refresh rates", JSON.stringify(rates), "pick 25 ->", displayMode.pickRefreshRate(25), "pick 23.976 ->", displayMode.pickRefreshRate(23.976))
            console.info("Refresh rate ok", rates.length > 0, "now", displayMode.currentRate())
        } else if (selfTest === "logoopacity") {
            // 4.23: logo doorzichtig (100 -> 75 %), daarna terug naar 100
            appModel.setSetting("logoOpacity", 100)
            settingsMenus.handleMenuAction("logo-opacity")
            testStep.run(800, () => {
                const ok = Math.abs(brandIcon.opacity - 0.75) < 0.01 && Math.abs(brand.opacity - 0.75) < 0.01
                console.info("Logo opacity ok", ok, brandIcon.opacity, brand.opacity)
                menu.close()
                appModel.setSetting("logoOpacity", 100)
            })
        } else if (selfTest === "voicesearch") {
            // 4.23: microfoonknop -> Zoeken open (dicteren zelf wordt in de test overgeslagen)
            root.voiceSearch()
            testStep.run(1500, () => console.info("Voice search ok", picker.visible && root.pickerMode === "all"))
        } else if (selfTest === "rollback") {
            // 4.23: lijst met eerdere versies (GitHub) in een menu, niets installeren
            settingsMenus.handleMenuAction("rollback")
            testStep.run(6000, () => {
                const list = updater.olderVersions
                console.info("Rollback menu ok", list.length > 0 && menu.visible, list.length, list.length > 0 ? list[0].version : "")
                menu.close()
            })
        } else if (selfTest === "volumeosd") {
            // 4.23: volumebalk verschijnt (ook in een onderdeel, hier Films & Series) en verdwijnt weer
            libraryScreen.open("movies", root.mediaGrid())
            testStep.run(2000, () => {
                homeBridge.testVolumeOsd(40)
                testStep.run(600, () => {
                    const shown = volumeOsd.visible && volumeOsd.level === 40
                    testStep.run(3000, () => console.info("Volume osd ok", shown && !volumeOsd.visible))
                })
            })
        } else if (selfTest === "iptvfreeguide") {
            // Test: gratis zenders met de echte nachtelijke gids; NPO 1 met de balk vast in beeld
            iptv.addFreeSources()
            iptv.group = "Alle zenders"
            iptv.search = "NPO 1"
            iptvScreen.autoPlay = true
            iptvScreen.pinInfo = true
            iptvScreen.open(root.mediaGrid())
        } else if (selfTest.startsWith("u-")) {
            root.runImprovementShot(selfTest)
        } else if (selfTest === "iptvfree") {
            iptvScreen.open(root.mediaGrid())
        } else if (selfTest.startsWith("m-")) {
            // Schermafbeeldingen voor de handleiding
            if (iptv.sources.length === 0) {
                iptv.addSource("m3u-file", "Nederlandse zenders", selfTestM3u, "", "")
            }
            if (selfTest === "m-home") {
                const media = root.sectionDefs.findIndex(d => d.model === appModel)
                root.focusSection(media, 2, false)
                return
            }
            iptvScreen.demo = selfTest
            iptvScreen.autoPlay = selfTest === "m-bar" || selfTest.startsWith("m-guide") && selfTest !== "m-guidelist"
            iptvScreen.pinInfo = selfTest === "m-bar"
            iptvScreen.autoGuide = selfTest === "m-guide" || selfTest === "m-guide2"
            iptvScreen.guideStart = selfTest === "m-guide2" ? 3 : 0
            iptvScreen.open(root.mediaGrid())
        } else if (selfTest === "radio") {
            // Test: alle zeven zenders na elkaar laten spelen (log: "Radio playing")
            radioPlayer.open(0, root.mediaGrid())
            radioTestTimer.start()
        } else if (selfTest === "search") {
            Qt.callLater(() => root.openPicker("all", qsTranslate("Main", "Zoeken"), quickRow, "npo"))
            testStep.run(2500, () => { if (picker.results.length > 0) console.info("Search results", picker.results.length) })
        } else if (selfTest === "radioadd") {
            Qt.callLater(() => { root.openRadioSearch(); picker.text = "gelderland" })
            testStep.run(8000, () => { root.pickResult(0); console.info("Radio count", radio.count) })
        } else if (selfTest === "parental") {
            parental.setPin("2468")
            console.info("Parental check wrong", parental.check("1111"))
            console.info("Parental check right", parental.check("2468"))
            parental.lockNow()
            testStep.run(1500, () => {
                for (let r = 0; r < appModel.count; ++r) {
                    if (appModel.pathAt(r) === "bigscreen:iptv") root.launch(appModel, r)
                }
                pinPad.press("1"); pinPad.press("3")
            })
        } else if (selfTest === "sleep") {
            radioPlayer.open(0, root.mediaGrid())
            sleepTimer.setSeconds(10)
        } else if (selfTest === "weather") {
            weather.refresh()
            // 4.25: weeroverzicht: via de bovenbalk (→ na de laatste knop, OK), zeven dagen; datum alleen in cijfers
            const look = (left) => testStep.run(1000, () => {
                if (!weather.available && left > 0) { look(left - 1); return }
                weatherLabel.forceActiveFocus()
                weatherLabel.openWeek()
                testStep.run(2500, () => console.info("Rain ok", weather.rain.length === 24 && /18:20/.test(weather.rainText), weather.rainText))
                const days = weather.days
                console.info("Weather week ok", weatherOverlay.visible && days.length === 7 && days.every(d => d.text !== "" && d.max >= d.min && d.windFrom !== ""), JSON.stringify(days[6]))
                console.info("Date ok", /^\d\d[-\/]\d\d[-\/]\d{4}$/.test(dateLabel.text), dateLabel.text)
            })
            look(10)
        } else if (selfTest === "update") {
            updater.check(true)
        } else if (selfTest === "cec") {
            Qt.callLater(() => root.focusSection(0, 0, false))
            testStep.run(2000, () => {
                cec.parseLine("NOTICE:  [    1532]	connection opened")
                cec.parseLine("DEBUG:   [    2012]	key pressed: right (4) current(ff) duration(0)")
                cec.parseLine("DEBUG:   [    2112]	key released: right (4) D:100ms")
                cec.parseLine("DEBUG:   [    2312]	key pressed: right (4) current(ff) duration(0)")
                cec.parseLine("DEBUG:   [    2412]	key released: right (4) D:100ms")
            })
        } else if (selfTest === "cleanup") {
            recorder.folder = selfTestRecordDir
            recorder.keepDays = 30
            testStep.run(1500, () => recorder.checkCleanup(true))
        } else if (selfTest === "radiobg") {
            radioPlayer.open(0, root.mediaGrid())
            testStep.run(5000, () => {
                radioPlayer.close()
                Qt.callLater(() => root.focusSection(root.sectionDefs.findIndex(d => d.model === appModel), 0, false))
            })
        } else if (selfTest === "radioprogramme") {
            radioPlayer.open(Math.max(0, radio.rowOfName("NPO Radio 2")), root.mediaGrid())
        } else if (selfTest === "nlchannels") {
            iptvScreen.open(root.mediaGrid(), "NPO & RTL")
            testStep.run(30000, () => {
                let withGuide = 0
                for (let r = 0; r < iptv.count; ++r) if (iptv.nowNext(r).nowTitle) ++withGuide
                console.info("NL guide", withGuide >= 8 ? "ok" : "fail", withGuide, "of", iptv.count)
                console.info("NL web channels", iptv.isWebChannel(0))
            })
        } else if (selfTest === "radioidle") {
            appModel.setSetting("radioIdleMin", 5)
            radioPlayer.idleMs = Math.max(0, appModel.setting("radioIdleMin", 1)) * 60000
            console.info("Radio idle", radioPlayer.idleMs === 300000 ? "ok" : "fail", radioPlayer.idleMs)
        } else if (selfTest === "tilecolors") {
            let reg = "", frame = ""
            for (let r = 0; r < appModel.count; ++r) {
                if (appModel.pathAt(r) === "bigscreen:regional") reg = appModel.accentAt(r).toString()
                if (appModel.pathAt(r) === "bigscreen:frame") frame = appModel.accentAt(r).toString()
            }
            console.info("Tile colors", (reg === "#00897b" && frame === "#ef6c00") ? "ok" : "fail", reg, frame)
        } else if (selfTest === "radiodrift") {
            radioPlayer.open(0, root.mediaGrid())
            radioPlayer.idleMs = 2000
            radioPlayer.wake()
                } else if (selfTest === "regional") {
            // Tegel Regionale tv: lijst, daarna eerste zender afspelen
            testStep.run(1500, () => {
                for (let r = 0; r < appModel.count; ++r) if (appModel.pathAt(r) === "bigscreen:regional") root.launch(appModel, r)
                console.info("Regional count", iptv.count, iptv.group)
                testStep.run(2500, () => iptvScreen.play(3))
            })
        } else if (selfTest === "nowplaying") {
            radioPlayer.open(0, root.mediaGrid())
            testStep.run(4000, () => {
                radioPlayer.close()
                Qt.callLater(() => {
                    root.focusSection(root.sectionDefs.findIndex(d => d.model === appModel), 0, false)
                    console.info("Media first tile:", appModel.nameAt(0))
                })
            })
        } else if (selfTest === "sections") {
            appModel.sectionOrder = []
            console.info("Section order default:", root.sectionDefs.map(d => d.title).join(","))
            root.moveSection(radio, -1)
            console.info("Section order moved:", root.sectionDefs.map(d => d.title).join(","))
            radio.move(radio.count - 1, 0)
            console.info("Radio first tile:", radio.nameAt(0), radio.count)
            Qt.callLater(() => root.focusSection(root.sectionDefs.findIndex(d => d.model === radio), 0, false))
        } else if (selfTest === "homekey") {
            homeBridge.externalLaunched()
            testStep.run(1500, () => homeBridge.goHome())
        } else if (selfTest === "releaseinfo") {
            Qt.callLater(() => releaseInfo.open(quickRow))
        } else if (selfTest === "news") {
            Qt.callLater(() => root.focusSection(root.sectionDefs.findIndex(d => d.model === webNews), 0, false))
        } else if (selfTest === "photo") {
            Qt.callLater(() => root.openPicker("photo", qsTranslate("Main", "Gratis foto als achtergrond"), quickRow, "bos"))
        } else if (selfTest === "keys") {
            Qt.callLater(() => {
                keysOverlay.open(quickRow)
                apiKeys.setUnsplashKey("test-only")
                console.info("Keys overlay opened", keysOverlay.visible, "set", apiKeys.unsplashSet)
                apiKeys.setUnsplashKey("")
                // Links: bereikbaar met pijltjes, openen met OK, en ze blijven staan na een mislukte test
                const opened = []
                const note = (kind, item) => opened.push(kind)
                keysOverlay.signupRequested.connect(note)
                const reach = keysOverlay.testLinks()
                keysOverlay.signupRequested.disconnect(note)
                console.info("Keys links ok", reach && opened.join(",") === "tmdb,streaming,opensubtitles,unsplash,pixabay", reach, opened.join(","))
            })
        } else if (selfTest === "settingsgroups") {
            if (parental.enabled) parental.check("2468")   // de test parental laat de pincode aan staan; dat die gevraagd wordt test "menus"
            const groups = ["home", "look", "family", "devices", "play", "tv", "radio", "services", "system"]
            let n = 0
            const next = () => {
                if (n >= groups.length) return
                settingsMenus.openSettings(groups[n++])
                testStep.run(700, next)
            }
            Qt.callLater(next)
        } else if (selfTest === "settingsmenu") {
            Qt.callLater(() => settingsMenus.openPersonalizeMenu())
        } else if (selfTest === "usage") {
            // Een paar keer iets openen: rij Vaak gebruikt verschijnt bovenaan
            usage.record("video", webVideo.pathAt(0)); usage.record("video", webVideo.pathAt(0))
            usage.record("video", webVideo.pathAt(1)); usage.record("radio", radio.pathAt(0))
            usage.record("media", appModel.pathAt(0))
            console.info("Usage count", usage.count, usage.nameAt(0))
            Qt.callLater(() => root.focusSection(0, 0, false))
        } else if (selfTest === "help") {
            Qt.callLater(() => helpOverlay.open(quickRow))
        } else if (selfTest === "night") {
            Qt.callLater(() => root.focusSection(0, 0, false))
        } else if (selfTest === "profiles") {
            const pid = profiles.add("Petra", false)
            console.info("Profiles count", profiles.count, profiles.nameOf(pid))
            Qt.callLater(() => settingsMenus.openProfileMenu())
        } else if (selfTest === "security") {
            // Inloggegevens mogen niet in het log komen (de test zoekt "geheimwachtwoord" in het logbestand)
            console.warn("Security test url http://voorbeeld.tv:8080/kees/geheimwachtwoord/1332 en get.php?username=kees&password=geheimwachtwoord")
            if (iptv.sources.length === 0) iptv.addSource("m3u-file", "Gids-test", selfTestM3u, "", "")
            // Raden van de code: na 5 foute pogingen geblokkeerd
            remote.enabled = true
            let n = 0
            const next = () => {
                const x = new XMLHttpRequest()
                const right = n >= 6
                x.open("POST", remote.address + "/k?c=" + (right ? remote.code : "99999" + n))
                x.onreadystatechange = () => {
                    if (x.readyState !== XMLHttpRequest.DONE) return
                    if (right) { console.info("Remote test blocked", x.status); return }
                    n++
                    next()
                }
                x.send("down")
            }
            testStep.run(1500, next)
        } else if (selfTest === "english") {
            console.info("English check:", qsTranslate("Main", "Instellingen"), "/", qsTranslate("Main", "Nu op tv"), "/", appModel.nameAt(0))
            Qt.callLater(() => settingsMenus.openMoreMenu())
        } else if (selfTest === "libraryesc") {
            // Test: Films & Series openen; de test stuurt een echte Esc (terug naar het startscherm)
            libraryScreen.open("movies", root.mediaGrid())
        } else if (selfTest === "okkey") {
            root.openPicker("name", qsTranslate("Main", "Naam van het nieuwe profiel"), quickRow, qsTranslate("Main", "Kees"))
            testStep.run(2500, () => picker.pressOk())
        } else if (selfTest === "nowtv" || selfTest === "guidegrid" || selfTest === "reminder" || selfTest === "series" || selfTest === "prevchannel") {
            iptv.group = "Alle zenders"
            if (iptv.sources.length === 0) iptv.addSource("m3u-file", "Gids-test", selfTestM3u, "", "")
            if (selfTest === "nowtv") {
                testStep.run(4000, () => {
                    for (let r = 0; r < 3; ++r) if (!iptv.isFavorite(r)) iptv.toggleFavorite(r)
                    nowTv.refresh()
                    console.info("Now tv count ok", nowTv.count >= 3, nowTv.count, nowTv.subtitleAt(0))
                    Qt.callLater(() => root.focusSection(root.sectionDefs.findIndex(d => d.model === nowTv), 0, false))
                })
            } else if (selfTest === "guidegrid") {
                iptvScreen.open(root.mediaGrid())
                testStep.run(5000, () => iptvScreen.openGrid())
            } else if (selfTest === "reminder") {
                testStep.run(4000, () => {
                    const ch = iptv.channelAt(0)
                    iptv.toggleReminder(ch.name, ch.url, ch.logo || "", "Testprogramma", Date.now() / 1000 + 60)
                })
            } else if (selfTest === "series") {
                iptvScreen.autoPlay = true
                iptvScreen.open(root.mediaGrid())
                testStep.run(7000, () => {
                    const g = iptv.guide(0)
                    const ch = iptv.channelAt(0)
                    console.info("Series test: guide", g.length)
                    if (g.length > 1) iptv.toggleSeries(ch.name, ch.url, g[1].title)
                    iptvScreen.openGuide(0)
                })
            } else {
                iptvScreen.autoPlay = true
                iptvScreen.open(root.mediaGrid())
                testStep.run(5000, () => {
                    iptvScreen.play(1)
                    testStep.run(3000, () => iptvScreen.previousChannel())
                })
            }
        } else if (selfTest.indexOf("tabs") === 0 && selfTest !== "tabs-teletext") {
            // Test: tabbladen-layout met favoriete zenders (Nu op tv) en Verder kijken
            iptv.group = "Alle zenders"
            if (iptv.sources.length === 0) iptv.addSource("m3u-file", "Gids-test", selfTestM3u, "", "")
            testStep.run(4000, () => {
                for (let r = 0; r < 3; ++r) if (!iptv.isFavorite(r)) iptv.toggleFavorite(r)
                nowTv.refresh()
                resume.refresh()
                Qt.callLater(() => root.tabsTest(selfTest))
            })
        } else if (selfTest === "ambient") {
            Qt.callLater(() => root.focusSection(0, 0, false))
        } else if (selfTest === "audio") {
            Qt.callLater(() => settingsMenus.openAudioMenu(quickRow))
        } else if (selfTest === "remote") {
            remote.enabled = true
            remoteOverlay.open(quickRow)
            testStep.run(2000, () => {
                // Zoals de telefoon: eerst een verkeerde code, dan de goede
                const send = (code, key) => {
                    const x = new XMLHttpRequest()
                    x.open("POST", remote.address + "/k?c=" + code)
                    x.onreadystatechange = () => { if (x.readyState === XMLHttpRequest.DONE) console.info("Remote test", key, code === remote.code ? "right code" : "wrong code", x.status) }
                    x.send(key)
                }
                send("0000", "up")
                send(remote.code, "down")
                // Als app: manifest en pictogram
                const m = new XMLHttpRequest()
                m.open("GET", remote.address + "/manifest.webmanifest?c=" + remote.code)
                m.onreadystatechange = () => { if (m.readyState === XMLHttpRequest.DONE) {
                    let ok = false
                    try { const j = JSON.parse(m.responseText); ok = j.display === "standalone" && j.icons.length === 3 && j.start_url.indexOf(remote.code) > 0 } catch (e) {}
                    console.info("Remote manifest", m.status, ok ? "standalone" : "bad")
                } }
                m.send()
                const ic = new XMLHttpRequest()
                ic.open("GET", remote.address + "/icon-192.png")
                ic.onreadystatechange = () => { if (ic.readyState === XMLHttpRequest.DONE) console.info("Remote icon", ic.status, ic.getResponseHeader("Content-Length")) }
                ic.send()
            })
        } else if (selfTest === "phonemedia") {
            // 4.24: foto van de telefoon naar de tv (eerst met een verkeerde code: moet geweigerd worden)
            remote.enabled = true
            testStep.run(2000, () => {
                const up = (code, name) => {
                    const x = new XMLHttpRequest()
                    x.open("POST", remote.address + "/u?c=" + code + "&n=" + name)
                    x.onreadystatechange = () => { if (x.readyState === XMLHttpRequest.DONE) console.info("Phone upload test", name, code === remote.code ? "right code" : "wrong code", x.status) }
                    x.send("Kijkluister-test-".repeat(400))
                }
                up("000000", "foto.jpg")
                up(remote.code, "script.exe")
                up(remote.code, "foto.jpg")
            })
        } else if (selfTest === "podcastfeed") {
            // 4.24: podcast uit een lokale RSS-feed (rooktest), afleveringen laden en de eerste afspelen
            podcasts.addFeed(selfTestPodcastFeed, "", "")
            testStep.run(3000, () => {
                const row = podcasts.count - 2
                console.info("Podcast tiles", podcasts.count, podcasts.nameAt(row))
                root.launch(podcasts, row)
                testStep.run(4000, () => {
                    console.info("Podcast episodes loaded", podcasts.episodes.length)
                    podcastScreen.playEpisode(0)
                    testStep.run(8000, () => console.info("Podcast playing", podcastScreen.playingNow, Math.round(podcastScreen.positionMs / 1000)))
                })
            })
        } else if (selfTest === "voicecommand") {
            // 4.24: spraakopdracht ("Zet Radio 538 aan.") herkennen zoals dicteren hem typt
            const target = root.parseVoiceCommand("Zet Radio 538 aan.")
            const items = root.searchAll(target.query)
            const hit = root.voiceCommandItem(target, items)
            console.info("Voice command ok", hit !== null, target.query, hit ? hit.name : "")
        } else if (selfTest === "wakeradio") {
            // 4.24: wekradio inplannen (over 1 minuut) en de wektimer van Windows zetten
            appModel.setSetting("wakeEnabled", true)
            const t = new Date(Date.now() + 60000)
            appModel.setSetting("wakeTime", t.getHours() * 60 + t.getMinutes())
            appModel.setSetting("wakeDays", "all")
            wakeRadio.plan()
            console.info("Wake radio planned", wakeRadio.nextText())
        } else if (selfTest === "whoswatching") {
            // startWhereLeft vraagt het (er zijn 2+ profielen uit eerdere tests)
        } else if (selfTest === "kidslimit") {
            parental.setKidsMinutes(30)
            parental.setKidsUsed(kidsTimer.today(), 40)
            testStep.run(2000, () => { kidsLock.open(); console.info("Kids lock shown", kidsLock.visible) })
        } else if (selfTest === "backup") {
            console.info("Backup made:", systemTools.makeBackup(), "log:", systemTools.shareLog(), "autostart", systemTools.autostart)
            systemTools.autostart = true
            console.info("Autostart on:", systemTools.autostart)
            systemTools.autostart = false
            console.info("Autostart off:", systemTools.autostart)
            Qt.callLater(() => { menu.open(qsTranslate("Main", "Back-up"), [{ label: qsTranslate("Main", "Back-up maken"), action: "" }].concat(systemTools.backups().map(f => ({ label: qsTranslate("Main", "Terugzetten: ") + f, action: "" }))), quickRow) })
        } else if (selfTest === "collapse") {
            appModel.setSetting("collapsed", ["Podcasts"])
            console.info("Collapsed Podcasts:", root.isCollapsed("Podcasts", webPodcasts))
            Qt.callLater(() => root.focusSection(0, 0, false))
        } else if (selfTest === "radiohome") {
            Qt.callLater(() => root.focusSection(root.sectionDefs.findIndex(d => d.model === radio), 0, false))
        } else if (selfTest === "resume") {
            // Test: tegel Verder kijken in de rij Media openen (geschiedenis door de test klaargezet)
            testStep.run(2000, () => {
                for (let r = 0; r < appModel.count; ++r) if (appModel.pathAt(r) === "bigscreen:resume") root.launch(appModel, r)
            })
        } else if (selfTest === "epgrecord") {
            iptv.group = "Alle zenders"   // test: de testzenders staan niet in de groep Nederland
            // Test: in de gids het programma van nu en een later programma laten opnemen
            if (iptv.sources.length === 0) {
                iptv.addSource("m3u-file", "Gids-test", selfTestM3u, "", "")
            }
            recorder.folder = selfTestRecordDir
            iptvScreen.autoPlay = true
            iptvScreen.autoGuide = true
            iptvScreen.autoGuideRecord = true
            iptvScreen.guideStart = 3
            iptvScreen.open(root.mediaGrid())
        } else if (selfTest === "mpcplay") {
            // Test: eerste serie openen en vanaf de eerste aflevering afspelen in MPC-HC
            libraryScreen.autoOpen = "play"
            libraryScreen.open("shows", root.mediaGrid())
        } else if (selfTest === "librarysetup") {
            libraryScreen.open("movies", root.mediaGrid())
            libraryScreen.openSetup()
        } else if (selfTest === "subtitles") {
            console.info("Subtitle pick", mpc.selfTestSubtitles() ? "ok" : "fail")
        } else if (selfTest === "trailer") {
            console.info("Trailer pick ok", library.selfTestTrailer())
            library.trailerReady.connect((title, url) => console.info("Trailer ok", title === "Testfilm" && url.indexOf("https://www.youtube.com/results?search_query=Testfilm") === 0))
            library.findTrailer({ kind: "movie", title: "Testfilm", year: "1999" })
        } else if (selfTest === "streaming") {
            // 4.27: nagemaakte diensten (scripts/teststreaming.py); de tweede sleutel (prijzen) komt er halverwege bij
            console.info("Streaming merge ok", streams.selfTest())
            const url = (name, type) => (streamScreen.title.options || []).filter(o => o.name === name && o.type === type).map(o => o.how + " " + o.url + " " + o.price)[0] || ""
            const row = (key) => root.pickerItems.findIndex(it => it.kind === "stream" && it.data.key === key)
            apiKeys.setStreamingKey("")
            root.openPicker("all", qsTranslate("Main", "Zoeken"), quickRow, "vuur & vlam")
            testStep.run(2500, () => {
                const film = root.pickerItems[row("movie/101")], show = root.pickerItems[row("tv/202")]
                console.info("Streaming search ok", root.pickerItems.filter(it => it.kind === "stream").length === 3 && picker.nameAt(row("tv/202")) === "Vuur aan de Kade"
                             && film.detail.endsWith("2024 · Netflix") && show.detail.endsWith("2022 · Videoland, Netflix")
                             && root.pickerItems[row("movie/303")].badge !== "", film.detail, "/", show.detail)
                root.pickResult(row("tv/202"))
                testStep.run(2000, () => {
                    // Zonder tweede sleutel: Netflix toch direct (nummer uit Wikidata), Videoland via de startpagina, Engelse beschrijving
                    console.info("Streaming direct ok", url("Netflix", "subscription") === "direct https://www.netflix.com/title/80000202 "
                                 && url("Videoland", "subscription") === "home https://www.videoland.com " && streamScreen.title.overview.startsWith("Three"))
                    streamScreen.close()
                    const back = picker.resultList.activeFocus
                    apiKeys.setStreamingKey("testsleutel2")
                    root.pickResult(row("movie/101"))
                    testStep.run(2000, () => {
                        console.info("Streaming prices ok", back && url("Netflix", "subscription").startsWith("direct https://www.netflix.com/title/81000101/")
                                     && url("Prime Video", "rent") === "direct https://www.primevideo.com/detail/TEST101 €\u00a03,99"
                                     && url("Apple TV", "buy").endsWith("€\u00a09,99") && url("Pathé Thuis", "rent").startsWith("home "), JSON.stringify(streamScreen.title.options.map(o => o.name + " " + o.type)))
                        root.openStream(streamScreen.title, streamScreen.optionAt(0))
                        // 4.29: meer zoals dit, met de dienst eronder; en de Engelse of Nederlandse beschrijving
                        streamScreen.close()
                        moreScreen.open({ kind: "movie", title: "Vuurproef", year: 0 }, quickRow)
                        testStep.run(2500, () => {
                            const t = moreScreen.titles[0]
                            console.info("More like ok", moreScreen.visible && moreScreen.count === 1 && t.key === "movie/101" && moreScreen.noteFor(t).indexOf("Netflix") >= 0,
                                         moreScreen.count, t ? moreScreen.noteFor(t) : moreScreen.message)
                            moreScreen.visible = false; picker.visible = false
                            // Titel van de aanbieder zonder jaar en met alleen namen: acteurs met foto van TMDB, voorletters waar geen foto is
                            libraryScreen.visible = true
                            const vodScreen = libraryScreen.vodScreen
                            vodScreen.visible = true
                            vodScreen.showDetail({ key: "zelftest|movie|1", kind: "movie", account: "zelftest", id: "1", title: "NL | De Laatste Vuurtoren", castText: "An de Vries, Cor Smit" })
                            const before = vodScreen.castNow.map(c => c.name).join()
                            testStep.run(2500, () => {
                                const c = vodScreen.castNow
                                console.info("Cast photos ok", before === "An de Vries,Cor Smit" && c.length === 2 && c[1].name === "Bo Jansen" && c[0].role === "De wachter"
                                             && vodScreen.castPhotoReady(0) && !vodScreen.castPhotoReady(1), before, JSON.stringify(c))
                            })
                        })
                    })
                })
            })
        } else if (selfTest === "nlziet") {
            // 4.28: directe tegels, alleen bij diensten die aan staan, meteen achter de gewone tegel; het kinderslot telt mee
            const names = () => Array.from({ length: webVideo.count }, (_, i) => webVideo.nameAt(i))
            const has = (name) => names().indexOf(name) >= 0
            webVideo.setDirect("NLZIET", false)
            const without = !has("NLZIET series") && !has("Netflix series") && has("NPO Start series") && has("KIJK films")
            settingsMenus.handleMenuAction("direct-set:NLZIET")
            const at = names().indexOf("NLZIET series")
            const path = at > 0 ? webVideo.pathAt(at) : ""
            const placed = at > 0 && names()[at - 1] === "NLZIET" && path === "https://app.nlziet.nl/zoeken/bladeren/explore-series"
            parental.setLocked("https://app.nlziet.nl", true)
            const locked = parental.isLocked(path)
            parental.setLocked("https://app.nlziet.nl", false)
            webVideo.hide(at)
            const hidden = !has("NLZIET series")
            webVideo.setDirect("NLZIET", false)
            webVideo.restoreHidden()   // Diensten kiezen mag hem zonder abonnement niet terugzetten
            const stays = !has("NLZIET series")
            webVideo.setDirect("NLZIET", true)
            console.info("NLZIET ok", without && placed && locked && !parental.isLocked(path) && hidden && stays && has("NLZIET series"), without, placed, locked, hidden, stays)
            const logo = "qrc:/assets/logos/nlziet.png"
            console.info("NLZIET logo ok", webVideo.iconAt(names().indexOf("NLZIET")) === logo && webVideo.iconAt(names().indexOf("NLZIET series")) === logo)
            // Eigen volgorde: nieuwe directe tegels komen achter hun dienst, waar die ook staat
            webVideo.move(names().indexOf("Netflix"), 4)
            const all = webVideo.directServices()
            for (const s of all) if (s.name !== "KIJK") webVideo.setDirect(s.name, true)
            const list = names()
            const kinds = ["series", "films", "films en series"]
            const behind = all.every(s => {
                const i = list.indexOf(s.name)
                const own = kinds.filter(k => list.indexOf(s.name + " " + k) >= 0)
                return i >= 0 && own.length > 0 && own.every((k, n) => list[i + 1 + n] === s.name + " " + k)
            })
            console.info("Direct tiles ok", all.length === 16 && behind, all.length, behind)
            for (const s of all) if (s.name !== "KIJK") webVideo.setDirect(s.name, s.name === "NLZIET")
            // Streamingzoeker: overzicht als de dienst aan staat, anders de startpagina
            root.openStream({ kind: "show", title: "Test" }, { service: "NLZIET", how: "home", url: "https://app.nlziet.nl", home: "https://app.nlziet.nl" })
            root.openStream({ kind: "movie", title: "Test" }, { service: "Viaplay", how: "home", url: "https://viaplay.com/nl-nl", home: "https://viaplay.com/nl-nl" })
            // Gewone tegel van de startpagina: de tegels die vanzelf aan stonden gaan mee, een eigen keuze blijft
            webVideo.setDirect("NPO Start", true)
            webVideo.hide(names().indexOf("KIJK"))
            webVideo.hide(names().indexOf("NPO Start"))
            testStep.run(300, () => {
                console.info("Direct hide ok", !has("KIJK series") && !has("KIJK films") && has("NPO Start series"))
                webVideo.restoreHidden()
                settingsMenus.handleMenuAction("direct")
            })
        } else if (selfTest === "youtube") {
            // 4.28: gratis kanalen op YouTube, met een nagemaakte lijst (scripts/testyoutube.md)
            const paths = Array.from({ length: webVideo.count }, (_, i) => webVideo.pathAt(i))
            const tile = paths.indexOf("bigscreen:youtube-free")
            console.info("YouTube tile ok", youtubeFree.selfTest() && tile > 0 && paths[tile - 1] === "https://www.youtube.com", tile)
            root.launch(webVideo, tile)
            testStep.run(2500, () => {
                const ys = youtubeScreen, names = (list) => list.map(c => c.title).join()
                youtubeFree.clips = false
                const parsed = youtubeFree.categories.join() === "Movies,TV Shows,Documentaries,Kids Media,Anime,VFX Breakdown" && youtubeFree.count === 11
                               && names(youtubeFree.items("Movies")) === "Western Bioscoop,Griezelfilms & meer,Klassiekers" && ys.browser.current.title === "Western Bioscoop"
                youtubeFree.clips = true
                const clips = youtubeFree.count === 13 && youtubeFree.items("Movies").length === 4
                youtubeFree.clips = false
                youtubeFree.kids = true
                const kids = youtubeFree.categories.join() === "Kids Media" && youtubeFree.search("film").length === 0 && youtubeFree.count === 2
                youtubeFree.kids = false
                console.info("YouTube list ok", ys.visible && parsed && clips && kids, parsed, clips, kids, youtubeFree.categories.join(), youtubeFree.count)
                const url = ys.browser.current.url
                if (youtubeFree.isFavorite(url)) youtubeFree.toggleFavorite(url)
                ys.toggleFavorite()
                testStep.run(700, () => {
                    ys.choose("favorites")
                    const kept = ys.gridItems.length === 1 && ys.gridItems[0].url === url
                    youtubeFree.toggleFavorite(url)
                    const gone = ys.overview && youtubeFree.favoriteCount === 0
                    ys.search = "sea"
                    const found = names(ys.gridItems) === "Onder Water"
                    ys.back()
                    parental.setLocked("https://www.youtube.com", true)
                    const locked = parental.isLocked("bigscreen:youtube-free")
                    parental.setLocked("https://www.youtube.com", false)
                    root.openYoutubeChannel(youtubeFree.items("Movies")[1], ys)
                    const all = root.searchAll("griezel").filter(i => i.kind === "youtube").length === 1
                    console.info("YouTube screen ok", kept && gone && found && ys.overview && ys.visible && locked && all, kept, gone, found, locked, all)
                })
            })
        } else if (selfTest === "streamkeys") {
            Qt.callLater(() => keysOverlay.open(quickRow, "streaming"))
        } else if (selfTest === "introskip") {
            // Twee afleveringen met dezelfde intro: 20-50 s en 8-38 s (scripts/testafleveringen.py)
            const near = (a, b) => Math.abs(a - b) <= 2.5
            introSkip.mode = "button"
            introSkip.setFile(selfTestIntro + "/Testserie.S01E01.mkv")
            const wait = (left) => testStep.run(1000, () => {
                if (introSkip.introEnd < 0 && left > 0) { wait(left - 1); return }
                const first = near(introSkip.introStart, 20) && near(introSkip.introEnd, 50)
                introSkip.setPosition(10)
                const before = introSkip.showButton
                introSkip.setPosition(25)
                console.info("Intro found ok", first && !before && introSkip.showButton, introSkip.introStart, introSkip.introEnd)
                testStep.run(3000, () => {
                    introSkip.skip()
                    const hidden = !introSkip.showButton
                    introSkip.setFile("")
                    introSkip.setFile(selfTestIntro + "/Testserie.S01E02.mkv")   // moet nu al bekend zijn
                    console.info("Intro neighbour ok", hidden && near(introSkip.introStart, 8) && near(introSkip.introEnd, 38), introSkip.introStart, introSkip.introEnd)
                    introSkip.setFile("")
                    if (Qt.platform.os !== "windows") return
                    // Echt in MPC-HC: de tweede aflevering springt zelf over de intro heen
                    introSkip.mode = "auto"
                    library.play(selfTestIntro + "/Testserie.S01E02.mkv")
                    const look = (left2) => testStep.run(1000, () => {
                        if (introSkip.position < 36 && left2 > 0) { look(left2 - 1); return }
                        console.info("Intro skip in player ok", introSkip.position >= 36 && left2 > 0, introSkip.position)
                    })
                    look(28)   // korter dan de aflevering tot daar: alleen door te springen haalbaar
                })
            })
            wait(60)
        } else if (selfTest === "playback") {
            // 4.26: rekenwerk achter gelijk volume, ondertitelstijl, reclameblokken, ondertitels zoeken en duimen
            console.info("Loudness ok", loudnessTest.selfTest())
            console.info("Playback ok", playback.selfTest())
            console.info("Ad blocks ok", adSkip.selfTest())
            console.info("Subtitle finder ok", subtitleFinder.selfTest())
            const film = { kind: "movie", title: "Testkomedie", year: "2020", genres: "Komedie / Misdaad" }
            ratings.rate(film, 1)
            const up = ratings.rating(film)
            ratings.rate(film, -1)
            const down = ratings.rating(film)
            ratings.rate(film, -1)
            console.info("Ratings ok", up === 1 && down === -1 && ratings.rating(film) === 0)
            playback.setSubtitle("size", "large"); playback.setSubtitle("color", "yellow"); playback.setSubtitle("background", "black")
            if (parental.enabled) parental.check("2468")
            settingsMenus.openSettings("play")
            subtitleSample.show()
            console.info("Subtitle look ok", subtitleSample.visible && playback.subScale > 1 && Qt.colorEqual(subtitleSample.color, "black"))
        } else if (selfTest === "tabs-teletext") {
            // 4.26: Teletekst als knop op TV & Gids en als keuze bij Tegel toevoegen
            root.selectTab(root.visibleTabs.findIndex(t => t.id === "tv"))
            testStep.run(1000, () => {
                root.teletextButton.forceActiveFocus()
                const shown = root.teletextButton.activeFocus && root.teletextButton.visible
                root.teletextButton.clicked()
                const opened = teletextScreen.visible
                teletextScreen.close()
                console.info("Teletext button ok", shown && opened && root.teletextButton.activeFocus)
                addOverlay.open(root.teletextButton)
                const first = addOverlay.builtins.model[0]
                testStep.run(1500, () => {
                    addOverlay.builtins.choose()
                    testStep.run(500, () => console.info("Teletext tile ok", first.path === "bigscreen:teletext" && appModel.pathAt(0) === first.path
                                                         && root.tabId() === "apps" && root.currentSection !== null && root.currentSection.model === appModel))
                })
            })
        } else if (selfTest === "subfind") {
            // 4.26: ondertitels bij de nagemaakte dienst (scripts/test426.py)
            const video = selfTest426 + "/film/Testfilm.2020.1080p.mkv"
            const answers = []
            subtitleFinder.tested.connect((answer) => {
                answers.push(answer)
                if (answers.length === 1) {
                    console.info("Subtitles found ok", answer.endsWith("Testfilm.2020.1080p.nl.srt"))
                    Qt.callLater(() => subtitleFinder.selfTestFind(video))
                } else {
                    console.info("Subtitles once ok", answer === "not wanted")
                }
            })
            subtitleFinder.selfTestFind(video)
        } else if (selfTest === "films433") {
            // 4.33: films uit de gids van scripts/testtv.py (/films.m3u), scores van scripts/teststreaming.py
            console.info("Films kind ok", filmGuide.selfTest())
            library.setApiKey("testsleutel")
            iptv.addSource("m3u-url", "Filmtest", selfTestTv + "/films.m3u", "", "")
            const ready = (left) => testStep.run(1000, () => {
                if (iptv.groups.indexOf("Films") < 0 && left > 0) { ready(left - 1); return }
                iptv.group = "Films"
                if (iptv.guide(0).length === 0 && left > 0) { ready(left - 1); return }
                let tile = -1
                for (let r = 0; r < appModel.count; ++r) if (appModel.pathAt(r) === "bigscreen:tvfilms") tile = r
                root.launch(appModel, tile)
                const scored = (n) => testStep.run(1000, () => {
                    if (n > 0 && (filmGuide.busy || filmGuide.items("all").length === 0)) { scored(n - 1); return }
                    testFilms()
                })
                scored(15)
            })
            ready(60)
        } else if (selfTest === "nieuw433") {
            // 4.33: echt in MPC-HC. Engels gesproken: Nederlandse ondertiteling aan; Nederlands gesproken: zo laten.
            // De uitkomst staat in de regels "MPC-HC: subtitles …" (scripts/rooktest.ps1)
            library.play(selfTest426 + "/film/Engels.2021.mkv")
            testStep.run(25000, () => {
                library.play(selfTest426 + "/film/Nederlands.2021.mkv")
                // Daarna: ondertitels uit, geluid uit = aan, geluid aan = weer uit
                testStep.run(12000, () => {
                    mpc.setSubtitle(-1)
                    testStep.run(3000, () => {
                        playback.testSoundOff(true)
                        testStep.run(4000, () => {
                            playback.testSoundOff(false)
                            testStep.run(4000, () => { mpc.stop(); console.info("Dutch subtitles done") })
                        })
                    })
                })
            })
        } else if (selfTest === "podcastspeed") {
            // 4.26: podcast op dubbele snelheid; plek en duur in de tijd van de aflevering zelf
            playback.podcastSpeed = 2
            podcasts.addFeed("http://127.0.0.1:18091/podcast.xml", "", "")
            testStep.run(3000, () => {
                root.launch(podcasts, podcasts.count - 2)
                testStep.run(3000, () => {
                    podcastScreen.playEpisode(0)
                    testStep.run(3000, () => {
                        const from = podcastScreen.positionMs, t = Date.now()
                        testStep.run(5000, () => {
                            const rate = (podcastScreen.positionMs - from) / (Date.now() - t)
                            console.info("Podcast speed ok", podcastScreen.relayed && Math.abs(rate - 2) < 0.4 && Math.abs(podcastScreen.durationMs - 120000) < 1500, rate, podcastScreen.durationMs)
                            console.info("Podcast loudness", podcastScreen.loudnessGain)
                            podcastScreen.seek(30000)
                            podcastScreen.seek(30000)
                            testStep.run(3000, () => {
                                const at = podcastScreen.positionMs
                                console.info("Podcast seek ok", podcastScreen.playingNow && at > 72000 && at < 95000, at)
                                playback.podcastSpeed = 1.75
                                podcastScreen.changeSpeed()   // 2×
                                podcastScreen.changeSpeed()   // na de snelste weer de langzaamste
                                console.info("Podcast slow ok", playback.podcastSpeed === 0.8 && Math.abs(podcastScreen.positionMs - at) < 3000)
                                playback.podcastSpeed = 1
                            })
                        })
                    })
                })
            })
        } else if (selfTest === "adskip") {
            // 4.26: reclame zoeken in een opname (blok van 40 tot 90 s); op Windows ook echt in MPC-HC, op dubbele snelheid
            recorder.folder = selfTest426 + "/opnames"
            const file = selfTest426 + "/opnames/Testopname.mkv"
            adSkip.mode = "button"
            adSkip.scanned.connect((path, count) => {
                adSkip.setFile(file)
                console.info("Ads found ok", count === 1 && Math.abs(adSkip.blockStart(0) - 40) < 1 && Math.abs(adSkip.blockEnd(0) - 90) < 1, count, adSkip.blockStart(0), adSkip.blockEnd(0))
                adSkip.setPosition(20)
                const before = adSkip.showButton
                adSkip.setPosition(45)
                const during = adSkip.showButton
                testStep.run(3000, () => {
                    adSkip.skip()
                    const after = adSkip.position()
                    adSkip.setPosition(10)
                    adSkip.jump()
                    console.info("Ads button ok", !before && during && !adSkip.showButton && Math.abs(after - 90) < 1 && Math.abs(adSkip.position() - 70) < 0.1)
                    adSkip.setFile("")
                    if (Qt.platform.os !== "windows") return
                    adSkip.mode = "auto"
                    playback.recordingSpeed = 2
                    playback.setSubtitle("size", "large")
                    recorder.play(file)
                    const wait = (left, ready, then) => testStep.run(500, () => { if (!ready() && left > 0) wait(left - 1, ready, then); else then(left > 0) })
                    wait(80, () => adSkip.position() > 4, () => {
                        const from = adSkip.position(), t = Date.now()
                        testStep.run(6000, () => {
                            const rate = (adSkip.position() - from) / ((Date.now() - t) / 1000)
                            console.info("Recording speed ok", Math.abs(rate - 2) < 0.35, rate)
                            wait(50, () => adSkip.position() >= 88, (ok) => {
                                console.info("Ads skip in player ok", ok && adSkip.position() < 110, adSkip.position())
                                playback.recordingSpeed = 1
                                mpc.stop()
                            })
                        })
                    })
                })
            })
            adSkip.scan(file)
        } else if (selfTest === "libraryfilter") {
            const list = [
                { title: "Zorro", year: "1998", rating: 6.1, added: 10, genres: "Avontuur" },
                { title: "Amélie", year: "2001", rating: 8.3, added: 30, genres: "Komedie / Romantiek" },
                { title: "Alien", year: "1979", rating: 8.5, added: 20, genres: "Horror / Sciencefiction" }
            ]
            const t = libraryScreen.viewOf(list, "", "title", "").map(i => i.title).join(",")
            const s1 = libraryScreen.viewOf(list, "amelie", "title", "").map(i => i.title).join(",")
            const g = libraryScreen.viewOf(list, "", "rating", "Horror").map(i => i.title).join(",")
            const n = libraryScreen.viewOf(list, "", "added", "").map(i => i.title).join(",")
            const y = libraryScreen.viewOf(list, "19", "year", "").map(i => i.title).join(",")
            const byGenre = libraryScreen.viewOf(list, "", "genre", "").map(i => i.title).join(",")
            const ok = t === "Alien,Amélie,Zorro" && s1 === "Amélie" && g === "Alien" && byGenre === "Zorro,Alien,Amélie"
                       && n === "Amélie,Alien,Zorro" && y === "Zorro,Alien"
                       && libraryScreen.genresOf(list).length === 5
            console.info("Library filter", ok ? "ok" : "fail", t, s1, g, n, y)
        } else if (selfTest === "continuefor") {
            const empty = resume.continueFor([])
            const one = resume.continueFor([{ path: "X:/none.mkv", code: "S01E01", runtime: 20 }])
            console.info("Continue for", (!empty.found && !one.found) ? "ok" : "fail")
        }
    }

    function runImprovementShot(mode) {
        appModel.fontScale = mode === "u-bigtext" ? 1.25 : 1.0
        iptv.search = ""
        const testSource = () => {
            if (!iptv.sources.some(s => s.name === "Gids-test")) iptv.addSource("m3u-file", "Gids-test", selfTestM3u, "", "")
        }
        const mediaIndex = () => root.sectionDefs.findIndex(d => d.model === appModel)
        if (mode === "u-library") {
            libraryScreen.open("movies", root.mediaGrid())
        } else if (mode === "u-home" || mode === "u-bigtext") {
            root.focusSection(0, 0, false)
        } else if (mode === "u-header") {
            quickRow.currentIndex = 0
            quickRow.forceActiveFocus()
        } else if (mode === "u-quit") {
            let quit = 0
            for (let i = 0; i < quickModel.count; ++i) if (quickModel.get(i).uri === "") quit = i
            quickRow.currentIndex = quit
            quickRow.forceActiveFocus()
            quickRow.trigger(quit)
        } else if (mode === "u-personalize") {
            if (parental.enabled) parental.check("2468")
            settingsMenus.openPersonalizeMenu()
        } else if (mode === "u-welcome") {
            welcomeOverlay.open(root.mediaGrid())
        } else if (mode === "u-sources") {
            testSource()
            iptvScreen.open(root.mediaGrid())
            iptvScreen.openSources()
        } else if (mode === "u-error") {
            iptv.addFreeSources(false)
            iptv.group = "Nederland"
            iptv.search = "NPO 1"
            iptvScreen.autoPlay = true
            iptvScreen.open(root.mediaGrid())
        } else if (mode === "u-guiderecord") {
            testSource()
            recorder.folder = selfTestRecordDir
            iptv.group = "Alle zenders"
            iptvScreen.autoPlay = true
            iptvScreen.autoGuide = true
            iptvScreen.autoGuideRecord = true
            iptvScreen.guideStart = 3
            iptvScreen.open(root.mediaGrid())
        } else if (mode === "u-badge") {
            Qt.callLater(() => root.focusSection(mediaIndex(), 2, false))
        } else if (mode === "u-recordpanel") {
            testSource()
            recorder.folder = selfTestRecordDir
            iptv.group = "Alle zenders"
            iptvScreen.autoPlay = true
            iptvScreen.autoRecord = "panelonly"
            iptvScreen.open(root.mediaGrid())
        } else if (mode === "u-libsetup") {
            libraryScreen.open("movies", root.mediaGrid())
            libraryScreen.openSetup()
        }
    }

    // --- 4.27.1: twee aanbieders met dezelfde zenders; bij de eerste werkt er niets ---
    function testReserve() {
        console.info("Reserve match ok", iptv.selfTestReserve())
        const live = () => iptvScreen.playing && iptvScreen.player !== null && iptvScreen.player.hasVideo && iptvScreen.errorText === ""
                           && iptvScreen.player.playbackState === 1
        const until = (left, test, next) => testStep.run(1000, () => { if (test() || left <= 0) next(); else until(left - 1, test, next) })
        iptv.group = "Uitval"
        iptvScreen.open(root.mediaGrid())
        iptvScreen.play(iptv.rowOf(selfTestTv + "/koppen/3.ts"))
        until(20, live, () => {
            console.info("Reserve headers ok", live() && !iptvScreen.onReserve && String(iptvScreen.player.source).startsWith("udp://"))
            iptvScreen.play(iptv.rowOf(selfTestTv + "/dood/1.ts"))
            until(25, () => live() && iptvScreen.onReserve, () => {
                console.info("Reserve error ok", live() && iptvScreen.channel.url === selfTestTv + "/live/1.ts?tweede" && iptvScreen.channel.name === "Uitvalzender"
                             && iptvScreen.channel.source === "Tweede aanbieder")
                iptvScreen.play(iptv.rowOf(selfTestTv + "/stil/2.ts"))
                until(45, () => live() && iptvScreen.onReserve, () => {
                    console.info("Reserve stall ok", live() && iptvScreen.channel.url === selfTestTv + "/live/2.ts?tweede")
                    iptvScreen.showInfo()
                })
            })
        })
    }

    // Hoe lang staat het beeld hooguit stil? Eerst zonder en dan met voorraad
    // 4.30: muisstand, privé kijken, verbindingsinfo, eigen muziek en casten
    function testRound430() {
        const until = (left, test, next) => testStep.run(500, () => { if (test() || left <= 0) next(); else until(left - 1, test, next) })
        const cast = () => {
            castReceiver.selfTest(selfTestTv + "/movie/u/w/501.mkv")
            testStep.run(28000, () => console.info("Round 430 done", phoneMedia.visible))
        }
        const pixabay = () => {
            let refused = ""
            const no = (kind, ok, message) => { if (kind === "pixabay") refused = String(ok) }
            apiKeys.tested.connect(no)
            apiKeys.test("pixabay", "fout")
            until(10, () => refused !== "", () => {
                apiKeys.tested.disconnect(no)
                apiKeys.setPixabayKey("test+sleutel")
                root.openPicker("living", "Gratis video van Pixabay", root.menuFocus(), "golven & zee")
                until(20, () => videoSearch.results.length > 0, () => {
                    const r = videoSearch.results, found = r.length === 1 && r[0].name === "Golven, zee, strand" && r[0].detail.indexOf("Noor") > 0
                    // 4.33: er speelt al een andere video; de nieuwe moet meteen in beeld komen
                    appModel.setSetting("livingVideo", selfTestTv + "/movie/u/w/503.mkv")
                    appModel.setSetting("livingBackground", "video")
                    until(20, () => livingBackground.videoRuns || !root.homeInFront, () => {
                    const before = livingBackground.videoRuns
                    root.pickResult(0)
                    until(30, () => root.livingScene === "video" && String(livingBackground.video).endsWith("pixabay-77.mp4") && (livingBackground.videoRuns || !root.homeInFront), () => {
                        console.info("Pixabay ok", refused === "false" && found && root.livingScene === "video" && !picker.visible && String(appModel.setting("livingVideo", "")).endsWith("/backgrounds/pixabay-77.mp4")
                                     && String(appModel.setting("livingCredit", "")).indexOf("Noor") > 0 && (livingBackground.videoRuns || !root.homeInFront), refused, found, before, livingBackground.videoRuns, root.homeInFront)
                        appModel.setSetting("livingBackground", "off")
                        apiKeys.setPixabayKey("")
                        songs()
                    })
                    })
                })
            })
        }
        const songs = () => {
            const ask = new XMLHttpRequest()
            ask.onreadystatechange = () => {
                if (ask.readyState !== XMLHttpRequest.DONE) return
                const folder = ask.responseText.trim()
                musicScreen.open(root.mediaGrid())
                music.addFolder((folder.startsWith("/") ? "file://" : "file:///") + folder)
                until(60, () => !music.scanning && music.trackCount > 0, () => {
                    const all = music.allTracks(), plate = music.albums.find(a => a.title === "Eerste plaat") || ({})
                    const names = music.tracksOf(plate.key || "").map(t => t.title).join("|")
                    const loose = all.find(t => t.title === "Zonder gegevens") || ({})
                    console.info("Music library ok", names === "Één met een hoes|Twee|Drie|Vier|Vijf" && plate.year === "1987" && plate.artist === "De Proefband" && String(plate.cover).length > 10
                                 && loose.artist === "Losse" && loose.album === "Oefenalbum" && loose.track === 3 && music.tracksBy("De Proefband").length === 5, names, JSON.stringify(plate), JSON.stringify(loose))
                    musicScreen.choose(music.albums.findIndex(a => a.key === plate.key))
                    musicScreen.playList(musicScreen.tracks, 0)
                    until(20, () => musicScreen.playing && musicScreen.position > 500, () => {
                        const first = musicScreen.playing && musicScreen.current.title === "Één met een hoes"
                        musicScreen.next(false)
                        until(20, () => musicScreen.playing && musicScreen.position > 500, () => {
                            const second = musicScreen.current.title === "Twee"
                            // Elk soort bestand moet ook echt spelen; na het laatste nummer stopt hij
                            const heard = []
                            const play = (i) => {
                                if (i >= 5) {
                                    musicScreen.close()
                                    const goesOn = musicScreen.active && !musicScreen.visible
                                    radioPlayer.stopPlayback()
                                    console.info("Music play ok", first && second && heard.length === 5 && goesOn && !musicScreen.active, first, second, heard.join(" "), goesOn)
                                    cast()
                                    return
                                }
                                musicScreen.playAt(i)
                                until(16, () => musicScreen.playing && musicScreen.position > 400, () => {
                                    if (musicScreen.playing && musicScreen.position > 400) heard.push(musicScreen.current.title)
                                    play(i + 1)
                                })
                            }
                            play(0)
                        })
                    })
                })
            }
            ask.open("GET", selfTestTv + "/muziek.txt")
            ask.send()
        }
        const info = () => {
            iptvScreen.open(root.mediaGrid())
            iptvScreen.play(iptv.rowOf(selfTestTv + "/hapert/2"))
            iptvScreen.showConnection = true
            until(50, () => ["provider", "silent"].indexOf(iptvScreen.connection.verdict) >= 0 && iptvScreen.connection.fps > 10, () => {
                const c = iptvScreen.connection
                console.info("Connection info ok", c.visible && ["provider", "silent"].indexOf(c.verdict) >= 0 && c.fps > 10 && c.stats.rate > 100000 && c.stats.stock >= 0, c.verdict, JSON.stringify(c.stats), c.fps)
                iptvScreen.showConnection = false
                iptvScreen.close()
                pixabay()
            })
        }
        iptv.group = "Hapert"
        const before = usage.count
        playback.privateViewing = true
        usage.record("video", webVideo.pathAt(0))
        const hidden = usage.count === before
        playback.privateViewing = false
        usage.record("video", webVideo.pathAt(0))
        console.info("Private ok", hidden && usage.count === before + 1, before, usage.count)
        homeBridge.testMouse()
        testStep.run(4000, info)
    }
    function testLiveBuffer() {
        iptv.group = "Hapert"
        iptvScreen.open(root.mediaGrid())
        // Naar de beelden zelf kijken: de plek van de speler loopt bij een hapering nog even door
        const watch = (secs, next) => {
            const sink = iptvScreen.player.videoOutput.videoSink
            let last = Date.now(), longest = 0
            const frame = () => { const now = Date.now(); longest = Math.max(longest, now - last); last = now }
            sink.videoFrameChanged.connect(frame)
            testStep.run(secs * 1000, () => { sink.videoFrameChanged.disconnect(frame); frame(); next(longest) })
        }
        const started = (left, next) => testStep.run(500, () => {
            if ((iptvScreen.player && iptvScreen.player.hasVideo && iptvScreen.player.position > 500) || left <= 0) next()
            else started(left - 1, next)
        })
        const measure = (on, path, next) => {
            playback.liveBuffer = on
            iptvScreen.play(iptv.rowOf(selfTestTv + path))
            started(40, () => watch(18, next))
        }
        measure(false, "/hapert/1.ts", (without) => {
            const direct = String(iptvScreen.player.source).startsWith(selfTestTv)
            measure(true, "/hapert/2", (longest) => {
                const local = !String(iptvScreen.player.source).startsWith(selfTestTv)
                console.info("Live buffer ok", direct && local && iptvScreen.errorText === "" && without > 500 && longest < without / 2, "longest freeze without", without, "with", longest, "ms")
            })
        })
    }

    function testCountries(real) {
        const until = (left, test, next) => testStep.run(1000, () => { if (test() || left <= 0) next(); else until(left - 1, test, next) })
        const now = (name) => { for (let i = 0; i < iptv.count; ++i) if (iptv.channelAt(i).name === name) return iptv.nowNext(i).nowTitle || ""; return "?" }
        const all = () => iptv.guideCountries().filter(c => c.on).map(c => c.code).sort()
        // De lijst van de test "manage" staat er op Windows nog bij en heeft Spaanse zenders
        const on = () => all().filter(c => real || c !== "es").join(",")
        const loaded = () => iptv.epgStatus !== "Gids laden…" && iptv.epgStatus !== "Loading guide…"
        if (real) {
            until(400, loaded, () => {
                console.info("Countries on", on())
                for (let i = 0; i < iptv.count; ++i) console.info("Country now", iptv.channelAt(i).name, "=>", iptv.nowNext(i).nowTitle || "-")
                iptvScreen.open(root.mediaGrid())
                iptvScreen.countryGuides.open()
                console.info("Countries done")
            })
            return
        }
        console.info("Countries units ok", iptv.selfTestCountries())
        iptvScreen.open(root.mediaGrid())
        until(60, () => now("SE: TV4 HD") !== "", () => {
            // De landen uit de lijst gaan vanzelf aan, en TV4 is in Zweden een andere zender dan in Polen
            console.info("Countries auto ok", on() === "gr,pl,se" && now("GR: ERT1") === "gr ΕΡΤ1 HD 0", on(), now("GR: ERT1"))
            console.info("Countries match ok", now("SE: SVT1 HD") === "se SVT 1 0" && now("SE: TV4 HD") === "se [TV4X] TV4 0" && now("|SE| Kanal 5") === "se Kanal 5 HD 0"
                         && now("PL: TV4 HD") === "pl TV 4 0" && now("PL: TVP Łódź") === "pl TVP Lodz 0" && now("Alleen Zweeds") === "se Alleen Zweeds 0" && now("Overal") === "",
                         [now("SE: SVT1 HD"), now("SE: TV4 HD"), now("PL: TV4 HD"), now("PL: TVP Łódź"), now("Alleen Zweeds"), now("Overal")].join(" / "))
            const screen = iptvScreen.countryGuides
            screen.open()
            const shown = screen.visible && screen.countries.length === 46
            screen.toggle(screen.countries.findIndex(c => c.code === "ee"))
            screen.toggle(screen.countries.findIndex(c => c.code === "pl"))
            const chosen = on() === "ee,gr,se"
            screen.close()
            until(60, () => now("PL: TV4 HD") === "", () => {
                console.info("Countries choose ok", shown && chosen && now("PL: TV4 HD") === "" && now("SE: TV4 HD") === "se [TV4X] TV4 0" && now("Overal") === "se Overal 0", now("Overal"))
                iptv.setAllGuideCountries("all")
                const every = iptv.guideCountries().every(c => c.on)
                iptv.setAllGuideCountries("none")
                const none = all().length === 0
                iptv.setAllGuideCountries("auto")
                console.info("Countries all ok", every && none && on() === "gr,pl,se")
                screen.open()
            })
        })
    }
    function testManage() {
        const until = (left, test, next) => testStep.run(1000, () => { if (test() || left <= 0) next(); else until(left - 1, test, next) })
        const names = () => { const l = []; for (let i = 0; i < iptv.count; ++i) l.push(iptv.channelAt(i).name); return l.join(",") }
        const at = (path) => selfTestTv + path
        console.info("Manage units ok", iptv.selfTestManage() && channelTest.selfTest())
        iptvScreen.open(root.mediaGrid())
        iptv.group = "NL | BEHEER"
        // Zelfde zender: 4K boven SD, op de plaats van de eerste
        const best = names() === "NL: Alfa 4K,NL: Alfa SD,NL: Dood TV,NL: Geweigerd,NL: Bravo" && iptv.qualityOf(at("/live/1.ts?b")) === "4K"
        iptv.bestFirst = false
        const plain = names().startsWith("NL: Alfa SD,NL: Dood TV,NL: Alfa 4K")
        iptv.bestFirst = true
        console.info("Manage quality ok", best && plain, names())

        const all = () => { iptv.group = "Alle zenders"; return names() }
        const before = all().indexOf("ES: Cine 1") >= 0
        iptv.setGroupsHidden(iptv.groupsWithPrefix(iptv.groupPrefix("ES | CINE")), true)
        const hidden = iptv.groups.indexOf("ES | CINE") < 0 && iptv.groups.indexOf("ES | LALIGA VIP") < 0 && all().indexOf("ES:") < 0 && iptv.searchAll("Cine", 10).length === 0
        iptv.moveGroup("UIT", 0)
        const top = iptv.groups[2] === "UIT" && iptv.groupSort === "own"
        iptv.groupSort = "alpha"
        const alpha = iptv.groups.indexOf("NL | BEHEER") < iptv.groups.indexOf("UIT")
        iptv.groupSort = "provider"
        // Een favoriet uit een verborgen categorie blijft te kiezen
        const fav = iptv.showChannel(at("/live/3.ts?d")) === 0 && iptv.group === "ES | LALIGA VIP"
        iptv.setGroupsHidden(["ES | LALIGA VIP"], false)
        console.info("Manage groups ok", before && hidden && top && alpha && fav && iptv.hiddenGroupCount() === 1, before, hidden, top, alpha, fav)

        iptv.group = "NL | BEHEER"
        iptvScreen.testPanel.open("NL | BEHEER")
        iptvScreen.testPanel.start("group")
        // Halverwege gaan kijken: de test wacht en gaat daarna verder
        until(20, () => channelTest.done >= 1, () => {
            iptvScreen.testPanel.close()
            iptvScreen.play(iptv.rowOf(at("/live/2.ts?c")))
            const held = channelTest.held && channelTest.running && channelTest.current === ""
            const doneThen = channelTest.done
            until(15, () => iptvScreen.steadySeconds >= 6, () => {
                const waited = channelTest.done === doneThen && iptvScreen.steadySeconds >= 6 && iptv.qualityOf(at("/live/2.ts?c")) === "SD"
                iptvScreen.stop()
                iptvScreen.testPanel.open("NL | BEHEER")
                until(60, () => channelTest.finished, () => {
                    console.info("Manage hold ok", held && waited && !channelTest.held, held, waited)
                    const dead = iptv.deadChannels()
                    console.info("Manage test ok", channelTest.done === 5 && channelTest.working === 3 && channelTest.dead === 1 && channelTest.refused === 1
                                 && dead.length === 1 && dead[0].name === "NL: Dood TV" && iptv.qualityOf(at("/live/1.ts?b")) === "SD",
                                 channelTest.done, channelTest.working, channelTest.dead, channelTest.refused)
                    iptv.setChannelsOff(dead.map(d => d.url), true)
                    const off = names().indexOf("Dood") < 0 && iptv.offChannels().length === 1 && iptv.searchAll("Dood TV", 5).length === 0
                    iptvScreen.testPanel.group = "UIT"
                    iptvScreen.testPanel.start("group")
                    until(60, () => channelTest.finished, () => {
                        console.info("Manage off ok", off && channelTest.silentProviders === 1 && channelTest.dead === 0 && iptv.deadChannels().length === 0, off, channelTest.silentProviders)
                        iptvScreen.testPanel.close()
                        testManageGuide(until, names, at)
                    })
                })
            })
        })
    }
    function testManageGuide(until, names, at) {
        const url = at("/live/1.ts?a"), other = at("/live/1.ts?b")
        iptv.group = "NL | BEHEER"
        until(30, () => iptv.guideChoices(url, "Testzender", 10).length === 4, () => {
            const none = !iptv.nowNext(iptv.rowOf(url)).nowTitle
            const pick = iptv.guideChoices(url, "Testzender 2", 10)
            const now = pick.length === 1 ? pick[0].now : ""
            const n = iptv.setGuideLink(url, "t2")
            until(30, () => !!iptv.nowNext(iptv.rowOf(url)).nowTitle, () => {
                const linked = now !== "" && iptv.nowNext(iptv.rowOf(url)).nowTitle === now && iptv.nowNext(iptv.rowOf(other)).nowTitle === now
                iptv.setGuideLink(url, "-")
                const off = !iptv.nowNext(iptv.rowOf(url)).nowTitle
                console.info("Manage guide ok", none && n === 2 && linked && off, none, n, linked, off, now)

                const renamed = iptv.setChannelName(url, "Mijn zender") && iptv.nameForUrl(url) === "Mijn zender"
                const moved = iptv.setChannelGroup(url, "Mijn lijst") && iptv.groups[2] === "Mijn lijst" && iptv.group === "NL | BEHEER" && names().indexOf("Mijn zender") < 0
                iptv.setChannelGroup(at("/live/2.ts?c"), "Mijn lijst")
                iptv.group = "Mijn lijst"
                const first = names()
                const row = iptv.moveChannel(0, 1)
                iptv.saveChannelOrder()
                const order = row === 1 && names() === first.split(",").reverse().join(",")
                const logos = iptv.logoChoices(url, "Testzender", 10)
                const logo = logos.length === 4 && iptv.setChannelLogo(url, logos[0].logo) && iptv.channelAt(iptv.rowOf(url)).logo === logos[0].logo
                             && !iptv.setChannelLogo(url, "file:///etc/x.png")
                const adult = !iptv.setChannelName(at("/live/4.ts?f"), "Kinderfilms") && !iptv.setChannelGroup(at("/live/4.ts?f"), "Mijn lijst")
                // Alles moet een nieuwe start van de zenderlijst overleven
                iptv.reload()
                until(30, () => !iptv.busy, () => {
                    iptv.group = "Mijn lijst"
                    const kept = names() === first.split(",").reverse().join(",") && iptv.channelAt(iptv.rowOf(url)).logo === logos[0].logo
                    iptv.resetChannel(url)
                    const reset = iptv.nameForUrl(url) === "NL: Alfa SD" && names() === "NL: Bravo" && !iptv.isEdited(url)
                    console.info("Manage edit ok", renamed && moved && order && logo && adult && kept && reset, renamed, moved, order, logo, adult, kept, reset)
                })
            })
        })
    }

    // Downloads: hervatten na een breuk, beveiligde en onbruikbare titels weigeren, daarna zonder aanbieder afspelen
    function testDownload() {
        const vs = libraryScreen.vodScreen, player = vs.player
        const until = (left, test, next) => testStep.run(1000, () => { if (test() || left <= 0) next(); else until(left - 1, test, next) })
        const running = () => player.isOpen && player.player !== null && player.player.hasVideo && player.player.position > 1500 && player.errorText === ""
        const film = (name) => vod.searchAll(name)[0]
        console.info("Download rules ok", downloads.selfTest())
        while (downloads.count > 0) downloads.remove(0)
        vod.prepare()
        until(20, () => vod.searchAll("testserie").length > 0, () => {
            root.openVod("movie", root.mediaGrid(), film("vuur"))
            for (const name of ["vuur", "grijze", "nachtfilm"]) downloads.add(film(name))
            const twice = downloads.add(film("vuur"))
            until(40, () => downloads.openCount === 0, () => {
                const states = ["vuur", "grijze", "nachtfilm"].map(n => downloads.stateOf(film(n)))
                console.info("Download files ok", !twice && states.join() === "done,failed,failed" && downloads.jobAt(0).detail.length > 5, states.join(), downloads.jobAt(1).detail, "/", downloads.jobAt(2).detail)
                vs.play(true)
                until(20, running, () => {
                    console.info("Download offline ok", running() && player.local && player.duration > 80000 && !downloads.hold)
                    vs.back()
                    vs.back()
                    root.openVod("show", root.mediaGrid(), film("testserie"))
                    until(10, () => vs.episodes.length === 3, () => {
                        vs.handleDownload("season:1")
                        until(20, () => downloads.openCount === 0, () => {
                            const season = [0, 1, 2].map(i => downloads.stateOf(vs.detail, vs.episodes[i])).join()
                            vs.playEpisode(2, true)         // niet gedownload: van de aanbieder, dus downloads wachten
                            until(20, running, () => {
                                const held = running() && !player.local && downloads.hold
                                vs.back()
                                downloads.remove(1)
                                const path = downloads.localPath(film("vuur"))
                                downloads.remove(0)
                                console.info("Download series ok", season === "done,done," && held && !downloads.hold && path !== "" && downloads.localPath(film("vuur")) === ""
                                             && downloads.count === 3, season, held, downloads.count)
                                vs.downloadList.open()
                            })
                        })
                    })
                })
            })
        })
    }

    // Films en series van een nagemaakt Xtream-account; film 502 weigert elke speler behalve VLC
    function testVod() {
        const vs = libraryScreen.vodScreen, player = vs.player
        const until = (left, test, next) => testStep.run(1000, () => { if (test() || left <= 0) next(); else until(left - 1, test, next) })
        const running = (from) => player.isOpen && player.player !== null && player.player.hasVideo && player.player.position > from && player.errorText === ""
        console.info("Vod parse ok", vod.selfTest())
        iptvScreen.open(root.mediaGrid())
        root.openVod("movie", root.mediaGrid())
        until(20, () => vod.count > 0, () => {
            const all = vod.count, titles = [0, 1, 2, 3].map(r => vod.itemAt(r).title)
            // 4.28: rijen per categorie, kleur uit de poster, en Terug gaat van een categorie naar het overzicht
            const browse = vs.browser, rows = browse.rows.map(r => r.key).join()
            const newest = vod.rowItems("Alles", 2).length === 2 && vod.rowItems("Drama", 9).length === 1 && browse.current !== null
            vs.choose("Drama")
            const chosen = !vs.overview && browse.gridCount === 1 && browse.current.category === "Drama"
            vs.back()
            console.info("Media browse ok", artColor.selfTest() && rows.startsWith("Alles,") && newest && chosen && vs.visible && vs.overview && vod.count === all, rows, newest, chosen)
            // 4.32: genre kiezen vanuit het overzicht, sorteren op genre, en Terug haalt de keuze weer weg
            vs.askGenre()
            const offered = vs.genreEntries(vod.genres, vod.genre).map(e => e.action).join()
            vs.back()
            vs.chooseGenre("genre:Actie")
            const action = !vs.overview && vod.count === 2 && browse.gridCount === 2 && [0, 1].every(r => vod.itemAt(r).category === "Actie")
            vs.back()
            const oldSort = vod.sort
            vod.sort = "genre"
            const byGenre = [0, 1, 2, 3].map(r => vod.itemAt(r).genres || "?").join()
            vod.sort = oldSort
            console.info("Vod genre ok", offered === "genre:,genre:Actie,genre:Drama,genre:?," && action && vs.overview && vod.genre === "" && vod.count === all && byGenre.replace(/Action/g, "Actie") === "Actie,Actie,Drama,?",
                         offered, action, byGenre)
            vod.hideAdult = true
            const safe = vod.count
            vod.hideAdult = false
            vod.category = "Drama"
            const drama = vod.count
            vod.search = "vuur"
            console.info("Vod list ok", vs.visible && !iptvScreen.visible && all === 4 && safe === 3 && drama === 1 && vod.count === 1 && vod.itemAt(0).year === 2021
                         && vod.categories.length === 4, titles.join(","), vod.categories.join(","))
            vs.showDetail(vod.itemAt(0))
            until(10, () => !vs.loadingDetail, () => {
                const detail = vs.detail.overview.indexOf("haven") > 0 && vs.detail.runtime === 2
                vs.play(false)
                until(20, () => running(1500), () => {
                    const started = running(1500) && player.duration > 80000 && player.player.subtitleTracks.length === 1 && player.player.audioTracks.length === 2
                    // 4.33: Nederlands gesproken: geen ondertiteling; Engels gesproken: de Nederlandse vanzelf aan
                    const quiet = player.player.activeSubtitleTrack
                    player.player.activeAudioTrack = 1
                    player.subAsked = false
                    player.autoSubtitles()
                    const shown = player.player.activeSubtitleTrack
                    playback.dutchSubtitles = false
                    player.player.activeSubtitleTrack = -1
                    player.subAsked = false
                    player.autoSubtitles()
                    console.info("Vod Dutch ok", quiet === -1 && shown === 0 && player.player.activeSubtitleTrack === -1, quiet, shown, player.player.activeSubtitleTrack)
                    // Geluid uit: ondertitels erbij, geluid aan: weer weg; een eigen keuze blijft staan
                    playback.testSoundOff(true)
                    const muted = player.player.activeSubtitleTrack
                    playback.testSoundOff(false)
                    const back = player.player.activeSubtitleTrack
                    player.player.activeSubtitleTrack = 0
                    playback.testSoundOff(true)
                    playback.testSoundOff(false)
                    console.info("Quiet film ok", muted === 0 && back === -1 && player.player.activeSubtitleTrack === 0, muted, back, player.player.activeSubtitleTrack)
                    player.player.activeSubtitleTrack = -1
                    playback.dutchSubtitles = true
                    player.player.activeAudioTrack = 0
                    player.seek(30)
                    player.seek(30)
                    until(10, () => running(58000), () => {
                        const seeked = running(58000)
                        vs.back()
                        const resume = vs.canResume && vs.progress.position > 55
                        console.info("Vod film ok", detail && started && seeked && resume && !player.isOpen, detail, started, seeked, resume)
                        vs.play(false)
                        until(20, () => running(55000), () => {
                            console.info("Vod resume ok", running(55000))
                            vs.back()
                            vs.back()
                            // 4.28: uit Verder kijken halen; het was de enige, dus de rij verdwijnt en de film begint weer vooraan
                            const seen = vod.itemAt(0)
                            vs.choose("Verder kijken")
                            const listed = vod.count === 1 && vod.categories.indexOf("Verder kijken") > 0
                            vs.askForget(seen)
                            vs.forgetTitle(seen)
                            vs.back()
                            vs.showDetail(seen)
                            const gone = vod.categories.indexOf("Verder kijken") < 0 && vod.rowItems("Verder kijken", 9).length === 0 && !vs.canResume
                            // Na een trailer staat dezelfde film er nog, met de focus op dezelfde knop
                            const focused = root.Window.window.activeFocusItem
                            homeBridge.externalLaunched(true, true)
                            homeBridge.leave()
                            console.info("Vod trailer ok", !homeBridge.external && libraryScreen.visible && vs.visible && vs.detail !== null && vs.detail.key === seen.key
                                         && focused !== null && root.Window.window.activeFocusItem === focused)
                            vs.back()
                            console.info("Vod forget ok", listed && gone && vs.visible && vs.overview && vod.count === 4, listed, gone, vs.visible, vod.count)
                            vod.search = "water"
                            vs.showDetail(vod.itemAt(0))
                            vs.play(false)
                            until(20, () => running(1500), () => {
                                console.info("Vod refused player ok", running(1500) && player.attempt === 1)
                                vs.back()
                                vs.back()
                                vs.switchKind("show")
                                until(20, () => vod.count > 0, () => {
                                    vs.showDetail(vod.itemAt(0))
                                    until(10, () => !vs.loadingDetail, () => {
                                        const three = vs.episodes.length === 3 && vs.episodes[2].code === "S02E01"
                                        vs.play(false)
                                        until(20, () => running(1500), () => {
                                            player.seek(80)      // vlak voor het einde: daarna vanzelf aflevering 2
                                            until(25, () => player.episode.code === "S01E02" && running(1000), () => {
                                                const next = player.episode.code === "S01E02" && running(1000)
                                                vs.back()
                                                vs.back()
                                                vs.back()
                                                const back = !libraryScreen.visible && iptvScreen.visible
                                                const found = root.searchAll("testfilm").filter(i => i.kind === "vod").length === 2
                                                console.info("Vod series ok", three && next && back && found, three, next, back, found)
                                                root.openVod("movie", root.mediaGrid())
                                            })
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

    // --- 4.29: Verder kijken op de startpagina, kijklijst, gezien, volgen, stijl, dienst bij een kapotte zender, slaaptimer, back-up ---
    function testNew() {
        const vs = libraryScreen.vodScreen, player = vs.player
        const until = (left, test, next) => testStep.run(1000, () => { if (test() || left <= 0) next(); else until(left - 1, test, next) })
        const running = (from) => player.isOpen && player.player !== null && player.player.hasVideo && player.player.position > from && player.errorText === ""
        const film = (name) => vod.searchAll(name)[0]
        // De vorige test (vod) laat een serie achter in Verder kijken: alleen naar deze film kijken
        const vodRow = () => { const f = film("vuur"); for (let r = 0; f && r < resume.count; ++r) if (resume.isVod(r) && resume.nameAt(r).indexOf(f.title) === 0) return r; return -1 }
        const backup = systemTools.selfTestBackup()
        console.info("New units ok", iptv.selfTestAlternatives() && backup)
        appModel.setSetting("mediaStyle", "new")
        vod.prepare()
        until(30, () => vod.searchAll("testserie").length > 0 && vod.searchAll("vuur").length > 0, () => {
            const fire = film("vuur"), show = film("testserie")
            // Gezien, ook met de hand; de kijklijst; en het vinkje op de poster
            root.openVod("movie", root.mediaGrid())
            vod.setSeen(fire, [], true)
            const seen = vod.isSeen(fire) && vs.badgeOf(fire) === "✓"
            vod.setSeen(fire, [], false)
            if (watchlist.hasTitle("vod:" + fire.key)) watchlist.toggleTitle(fire)
            const listed = watchlist.toggleTitle(fire) && watchlist.hasTitle("vod:" + fire.key) && watchlist.nameAt(0) === fire.title
            console.info("New seen ok", seen && !vod.isSeen(fire) && listed, seen, listed)
            // 4.32: een duim bij een titel van de aanbieder; dan komt een andere film in dat genre bij Aanbevolen
            const water = film("water")
            const tips = () => { recommended.refresh(); const out = []; for (let i = 0; i < recommended.count; ++i) if (recommended.itemAt(i).vod) out.push(recommended.nameAt(i)); return out.join() }
            vod.forget(water)
            vod.setSeen(water, [], false)
            for (const f of [fire, water]) ratings.rate(f, 0)
            const none = tips()
            ratings.rate(fire, 1)
            const same = ratings.rating({ key: "x", kind: "movie", title: "NL | Testfilm Vuur [4K]" }) === 1
            const tip = tips()
            ratings.rate(water, -1)
            const without = tips()
            for (const f of [fire, water]) ratings.rate(f, 0)
            console.info("New thumbs ok", none.indexOf("Testfilm") < 0 && same && tip === "Testfilm Water" && without === "", none, same, tip, without)
            // Klassieke stijl: alles in een raster, met de categorieën links
            const rowsBefore = vs.browser.overview
            appModel.setSetting("mediaStyle", "classic")
            testStep.run(1500, () => {
                const grid = vs.browser.classic && !vs.browser.overview && vs.browser.gridCount === vod.count && vod.count === 4 && vs.browser.chips.length === vod.categories.length
                vs.choose("Drama")
                const drama = vs.browser.gridCount === 1
                vs.back()
                const again = vs.visible && vs.browser.gridCount === 4
                vs.showDetail(show)
                testStep.run(2000, () => {
                vs.back()
                appModel.setSetting("mediaStyle", "new")
                console.info("New style ok", rowsBefore && grid && drama && again && vs.browser.overview, rowsBefore, grid, drama, again)
                vs.back()
                // Vanaf de kijklijst openen, kijken, en daarna verder kijken vanaf de startpagina
                root.launch(watchlist, 0)
                until(15, () => vs.detail !== null && !vs.loadingDetail, () => {
                    const opened = vs.visible && vs.detail !== null && vs.detail.key === fire.key
                    vs.play(false)
                    until(20, () => running(1500), () => {
                        player.seek(30)
                        player.seek(30)
                        until(12, () => running(62500), () => {     // pas na een minuut telt het als begonnen
                            vs.back()
                            vs.back()
                            until(5, () => vodRow() >= 0, () => {
                            const row = vodRow(), named = row >= 0 && resume.nameAt(row).indexOf(fire.title) === 0
                            if (row >= 0) root.launch(resume, row)
                            until(25, () => running(59000), () => {
                                const went = running(59000)
                                player.searchSubtitles()          // nagemaakte OpenSubtitles (scripts/test426.py)
                                until(8, () => player.cues.length > 0, () => {
                                console.info("New subtitles ok", player.cues.length > 0 && player.cueAt(player.cues[0].from + 1) !== "", player.cues.length)
                                vs.back()
                                vs.back()
                                if (vodRow() >= 0) resume.remove(vodRow())
                                console.info("New resume ok", opened && named && went && vodRow() < 0, opened, named, went, vodRow())
                                watchlist.toggleTitle(fire)
                                followAndRest(until, vs, show)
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
    function followAndRest(until, vs, show) {
        root.openVod("show", root.mediaGrid(), show)
        until(15, () => vs.episodes.length === 3, () => {
            if (!vod.follows(show)) vod.toggleFollow(show)
            vod.setSeen(show, [vs.episodes[0].id], true)
            const followed = vod.follows(show) && vod.isSeen(show, vs.episodes[0].id) && !vod.isSeen(show, vs.episodes[1].id) && vod.freshCodes(show).length === 0
            vod.setSeen(show, [vs.episodes[0].id], false)
            vod.toggleFollow(show)
            console.info("New follow ok", followed && !vod.follows(show))
            vs.back()
            // Een zender die nergens werkt: de knoppen naar de diensten, met de focus op de eerste
            webVideo.setLive("Ziggo GO", true)
            webVideo.setLive("NLZIET", true)
            iptvScreen.open(root.mediaGrid())
            iptvScreen.home = iptv.channelAt(0)
            iptvScreen.playing = true
            iptvScreen.showWayOut()
            const names = iptvScreen.alternatives.map(a => a.service).join()
            // Echt een kapotte zender: na de foutmelding staan de knoppen er
            iptvScreen.errorText = qsTranslate("IptvScreen", "Zender reageert niet.")
            testStep.run(1500, () => {
            iptvScreen.playing = false
            iptvScreen.close()
            console.info("New alternatives ok", names.indexOf("Ziggo GO") >= 0 && webVideo.liveOn("NLZIET"), names)
            // Slaaptimer die de pc uitzet (in de test gebeurt dat niet echt), en een toets houdt hem aan
            appModel.setSetting("sleepPowerOff", true)
            sleepTimer.setSeconds(1)
            until(6, () => powerOffCard.visible, () => {
                const counting = powerOffCard.visible
                powerOffCard.cancel()
                const kept = !powerOffCard.visible
                sleepTimer.setSeconds(1)
                testStep.run(6500, () => {
                    appModel.setSetting("sleepPowerOff", false)
                    console.info("New sleep ok", counting && kept && !powerOffCard.busy, counting, kept)
                    // Maximaal volume 's nachts: alleen kijken of het instellen niets stukmaakt
                    settingsMenus.settingsGroup = "devices"
                    settingsMenus.handleMenuAction("night-volume")
                    settingsMenus.handleMenuAction("sync")
                    settingsMenus.handleMenuAction("live-services")
                    settingsMenus.handleMenuAction("backup")
                    const file = systemTools.makeAutoBackup()
                    settingsMenus.handleMenuAction("backup-auto-list")
                    console.info("New menus ok", menu.visible && file !== "" && systemTools.autoBackups()[0] === file, file)
                })
            })
            })
        })
    }

    function testFilms() {
        // Er staan ook echte zenders met een gids in: alleen de testzenders tellen
        const own = (part) => filmGuide.items(part).filter(f => f.channel === "Film Een" || f.channel === "Gewoon Twee")
        const names = (part) => own(part).map(f => f.title).join(",")
        const all = own("all"), vuur = all.find(f => f.title === "De Laatste Vuurtoren")
        console.info("Films list ok", filmsScreen.visible && names("now") === "Vuurproef" && all.length === 4 && vuur !== undefined && vuur.rating > 7.8 && names("best").startsWith("De Laatste Vuurtoren")
                     && !all.some(f => f.title === "Praten met Piet" || f.title === "Kort Verhaal"), names("now"), "/", names("all"), "/", names("best"))
        const time = filmsScreen.browser.metaFor(vuur)
        console.info("Films line ok", time.indexOf(vuur.start + " – " + vuur.stop) >= 0 && time.indexOf(vuur.channel) >= 0 && time.indexOf("★ 7,8") >= 0, time)
        testStep.run(6000, () => {     // tijd voor een schermafdruk
            filmsScreen.activate(vuur)
            const menu = filmsScreen.actions.visible
            filmsScreen.handle("remind")
            const set = iptv.isReminder(vuur.url, vuur.startSecs)
            filmsScreen.handle("remind")
            const unset = !iptv.isReminder(vuur.url, vuur.startSecs)
            filmsScreen.handle("record")
            const recording = recorder.isScheduled(vuur.url, vuur.startSecs)
            filmsScreen.handle("record")
            const cancelled = !recorder.isScheduled(vuur.url, vuur.startSecs)
            filmsScreen.back()
            const open = filmsScreen.visible && !filmsScreen.actions.visible
            console.info("Films menu ok", menu && set && unset && recording && cancelled && open, menu, set, unset, recording, cancelled, open)
            filmsScreen.choose("best")
            testStep.run(4000, () => {
                const grid = filmsScreen.gridItems.length > 0
                filmsScreen.back()
                const overview = filmsScreen.visible && filmsScreen.part === ""
                filmsScreen.activate(filmGuide.items("now").find(f => f.channel === "Film Een"))
                testStep.run(6000, () => {
                    const playing = iptvScreen.visible && iptvScreen.playing && !filmsScreen.visible && iptvScreen.channel.name === "Film Een"
                    console.info("Films watch ok", grid && overview && playing, grid, overview, playing)
                })
            })
        })
    }

    // --- 4.25: de testzenders heten Testzender 1 t/m 4 en hebben archief, gids, twee audiotalen en 888 ---
    function testTv(mode) {
        const playing = () => iptvScreen.playing && iptvScreen.player !== null && iptvScreen.player.hasVideo && iptvScreen.errorText === ""
        const openAndPlay = (row, wait, next) => {
            iptvScreen.open(root.mediaGrid())
            iptvScreen.play(row)
            testStep.run(wait, next)
        }
        if (mode === "watchlist") {
            // Film, programma van nu en een titel die niet in de gids staat; daarna kijken en weer weghalen
            const now = iptv.guide(0).find(p => p.isNow)
            const added = watchlist.toggleTitle({ path: "/films/test.mkv", kind: "movie", title: "Testfilm", year: "1999" })
                          && watchlist.toggleProgramme("Bestaat Niet (afl. 2)", "Testzender 1", iptv.channelAt(0).url, "")
                          && watchlist.toggleProgramme(now.title + " (afl. 12)", "Testzender 1", iptv.channelAt(0).url, "")
            const tv = watchlist.itemAt(0)
            console.info("Watchlist items", watchlist.count, [0, 1, 2].map(r => watchlist.nameAt(r) + " = " + watchlist.subtitleAt(r)).join(" / "))
            const filled = added && watchlist.count === 3 && tv.isNow && tv.url === iptv.channelAt(0).url && watchlist.itemAt(1).found === false
                           && watchlist.hasProgramme(now.title) && watchlist.hasTitle("/films/test.mkv")
            testStep.run(1500, () => {
                root.focusSection(root.sectionDefs.findIndex(d => d.model === watchlist), 0, false)
                const row = root.sectionFor(watchlist) !== null
                testStep.run(4000, () => {
                    root.launch(watchlist, 0)
                    testStep.run(6000, () => {
                        const watched = playing()
                        iptvScreen.close()
                        watchlist.remove(1)
                        console.info("Watchlist ok", filled && row && watched && watchlist.count === 2 && !watchlist.hasProgramme("Bestaat niet"), filled, row, watched, watchlist.count)
                    })
                })
            })
        } else if (mode === "catchup") {
            console.info("Catch-up urls ok", iptv.selfTestCatchup())
            openAndPlay(0, 5000, () => {
                const past = iptv.guide(0, true).filter(p => p.isPast && p.canReplay)
                console.info("Catch-up past programmes", past.length, "live", playing())
                iptvScreen.startReplay(0, past[past.length - 4])
                testStep.run(6000, () => {
                    const before = iptvScreen.replayPos
                    console.info("Catch-up replay ok", iptvScreen.replayMode && playing() && before > iptvScreen.replayBase, iptvScreen.clock(before))
                    iptvScreen.seek(-1)
                    testStep.run(4000, () => {
                        console.info("Catch-up seek ok", iptvScreen.replayMode && playing() && iptvScreen.replayPos < before - 30)
                        iptvScreen.goLive()
                        testStep.run(4000, () => {
                            console.info("Catch-up live ok", !iptvScreen.replayMode && playing())
                            iptvScreen.replayFromStart()
                            testStep.run(4000, () => {
                                console.info("Catch-up from start ok", iptvScreen.replayMode && playing() && iptvScreen.replayProg.stopSecs > Date.now() / 1000)
                                iptvScreen.showInfo()
                            })
                        })
                    })
                })
            })
        } else if (mode === "zapbar") {
            appModel.setSetting("infoSeconds", 4)
            openAndPlay(0, 4000, () => {
                iptvScreen.zapPanel.open(0, 1)
                testStep.run(600, () => {
                    const shown = iptvScreen.zapPanel.visible && iptvScreen.zapPanel.rowsData.length === 4 && iptvScreen.playingRow === 0
                    testStep.run(4000, () => {
                        console.info("Zap bar ok", shown && !iptvScreen.zapPanel.visible && iptvScreen.playingRow === 1 && playing())
                        // Eigen lijst: zender 4 op nummer 1, zender 2 op nummer 2
                        for (const r of [1, 3]) if (!iptv.isFavorite(r)) iptv.toggleFavorite(r)
                        iptv.moveFavorite(iptv.channelAt(3).url, 1)
                        console.info("Channel numbers", iptv.nameForNumber(1), "/", iptv.nameForNumber(2), "/", iptv.nameForNumber(101))
                        iptvScreen.digit("1")
                        testStep.run(4500, () => {
                            console.info("Channel number ok", iptvScreen.channel.name === "Testzender 4" && iptv.group === "Favorieten" && playing(), iptvScreen.channel.name)
                            iptvScreen.showInfo()
                            // Ingesteld op 4 seconden: na 3 staat de infobalk er nog, na 5,5 niet meer
                            testStep.run(3000, () => {
                                const stays = iptvScreen.infoShown
                                testStep.run(2500, () => {
                                    console.info("Info bar ok", stays && !iptvScreen.infoShown, settingsMenus.infoSeconds)
                                    iptvScreen.zapPanel.open(iptvScreen.playingRow, 1)
                                })
                            })
                        })
                    })
                })
            })
        } else if (mode === "nosteletext") {
            // 4.25: eerst vanaf de startpagina (nagemaakte pagina's), daarna over live tv
            for (let r = 0; r < appModel.count; ++r) if (appModel.pathAt(r) === "bigscreen:teletext") root.launch(appModel, r)
            testStep.run(1200, () => {
                const t = nosTeletext, find = (p) => t.links.findIndex(l => l.page === p)
                const cafe = t.links[find("101-1")]
                console.info("NOS teletext parse ok", teletextScreen.visible && t.contentPage === "100" && t.links.length === 3 && cafe && cafe.row === 5 && cafe.column === 37
                             && cafe.length === 3 && t.rowText(5).startsWith("Café geopend & drukbezocht") && t.rowText(1).trim() === "" && t.colourLinks[2].page === "702-1", t.rowText(5))
                teletextScreen.moveLink(1)
                teletextScreen.go(teletextScreen.link.page, true)
                testStep.run(600, () => {
                    const first = t.links.length === 0 ? t.contentPage : ""   // het eigen nummer in de kopregel telt niet
                    teletextScreen.turn(true)
                    testStep.run(600, () => {
                        const second = t.contentPage === "101-2" && t.rowText(2).startsWith("Tweede deel")
                        for (const d of ["7", "9", "9"]) teletextScreen.type(d)
                        testStep.run(600, () => {
                            const missing = t.error === "missing" && teletextScreen.stale
                            for (const d of ["6", "0", "1"]) teletextScreen.type(d)
                            testStep.run(600, () => {
                                const plain = t.links.map(l => l.page).join() === "603"   // 1000 en 12.345 zijn geen pagina's
                                teletextScreen.colour(2)
                                testStep.run(600, () => {
                                    const colour = t.contentPage === "702-1"
                                    for (let i = 0; i < 3; ++i) teletextScreen.back()
                                    testStep.run(600, () => {
                                        const home = t.page === "100" && teletextScreen.visible
                                        teletextScreen.back()
                                        console.info("NOS teletext pages ok", first === "101-1" && second && missing && plain && colour && home && !teletextScreen.visible && !t.active,
                                                     first, second, missing, plain, colour, home)
                                        openAndPlay(0, 5000, () => {
                                            iptvScreen.handleMenu("nosttx")
                                            testStep.run(1500, () => {
                                                console.info("NOS teletext over tv ok", teletextScreen.visible && teletextScreen.overTv && t.contentPage === "100" && playing())
                                                teletextScreen.toggleSeeThrough()
                                            })
                                        })
                                    })
                                })
                            })
                        })
                    })
                })
            })
        } else if (mode === "teletext") {
            openAndPlay(0, 5000, () => {
                console.info("Teletext tracks ok", iptvScreen.player.audioTracks.length === 2)
                iptvScreen.handleMenu("audio:1")
                iptvScreen.setTeletext(true)
                let seen = ""
                const look = (left) => testStep.run(1000, () => {
                    if (teletext.text !== "") seen = teletext.text
                    if (left > 0 && seen === "") { look(left - 1); return }
                    console.info("Teletext text", seen)
                    console.info("Teletext ok", seen.indexOf("Een café in 888") >= 0 && playing() && iptvScreen.player.activeAudioTrack === 1)
                })
                look(25)
            })
        } else if (mode === "quiet433") {
            // 4.33: geluid uit = 888 erbij, geluid aan = tekst weg zonder het beeld te onderbreken; de voorkeur blijft zoals hij was
            // De test "teletext" deelt op Windows dit profiel en zet 888 voor deze zender blijvend aan
            for (const row of [0, 1]) appModel.setSetting("tracks/" + iptv.channelId(iptv.channelAt(row).url), "{}")
            openAndPlay(0, 5000, () => {
                const before = playing() && !iptvScreen.ttxShown
                playback.testSoundOff(true)
                let seen = ""
                const look = (left) => testStep.run(1000, () => {
                    if (teletext.text !== "" && iptvScreen.ttxShown) seen = teletext.text
                    if (left > 0 && seen === "") { look(left - 1); return }
                    const on = seen.indexOf("888") >= 0 && playing()
                    console.info("Quiet text", seen)
                    playback.testSoundOff(false)
                    const off = !iptvScreen.ttxShown && playing() && !iptvScreen.trackPrefs().ttx
                    playback.testSoundOff(true)
                    const again = iptvScreen.ttxShown
                    playback.muteSubtitles = false
                    const switched = !iptvScreen.ttxShown && !playback.quiet
                    playback.muteSubtitles = true
                    // Andere zender met het geluid nog uit: vanzelf weer
                    iptvScreen.play(1)
                    const reset = !iptvScreen.ttxShown
                    const next = (n) => testStep.run(1000, () => {
                        if (n > 0 && !(iptvScreen.ttxShown && iptvScreen.ttxRelay !== "" && playing())) { next(n - 1); return }
                        const zapped = iptvScreen.ttxShown && playing()
                        playback.testSoundOff(false)
                        console.info("Quiet tv ok", before && on && off && again && switched && reset && zapped, before, on, off, again, switched, reset, zapped)
                    })
                    next(25)
                })
                look(30)
            })
        } else if (mode === "devices") {
            recorder.folder = selfTestRecordDir
            remote.enabled = true
            remote.watchEnabled = true
            remoteOverlay.open(quickRow)
            const ask = (method, path, code, body, done) => {
                const x = new XMLHttpRequest()
                x.open(method, remote.address.replace(/\/\/[^:]+/, "//127.0.0.1") + path + (path.indexOf("?") >= 0 ? "&" : "?") + "c=" + code)
                x.onreadystatechange = () => { if (x.readyState === XMLHttpRequest.DONE) done(x.status, x.responseText) }
                x.send(body)
            }
            testStep.run(1500, () => ask("GET", "/api/info", "0000", "", (wrong) => {
                console.info("Devices wrong code", wrong)
                ask("GET", "/api/channels?q=Testzender", remote.code, "", (status, text) => {
                    const list = JSON.parse(text).channels
                    console.info("Devices channels", status, list.length, "address hidden", text.indexOf("/live/") < 0)
                    ask("POST", "/api/watch", remote.code, JSON.stringify({ id: list[1].id }), (st, t) => {
                        const url = JSON.parse(t).url
                        testStep.run(9000, () => ask("GET", url, "", "", (s2, playlist) => {
                            const segment = playlist.split("\n").find(l => l.indexOf("seg") === 0) || "geen"
                            ask("GET", url.replace("live.m3u8", segment.trim()), "", "", (s3) => {
                                console.info("Devices ok", wrong === 403 && s2 === 200 && s3 === 200 && deviceStream.active, st, s2, s3)
                            })
                        }))
                    })
                })
            }))
        } else if (mode === "recommend") {
            iptv.recommendEnabled = true
            iptv.clearHistory()
            iptv.noteWatching(iptv.channelAt(0).url, 1800)
            recommended.refresh()
            const first = recommended.itemAt(0)
            console.info("Recommend ok", recommended.count > 0 && first.reason !== "", recommended.count, recommended.nameAt(0), "-", recommended.subtitleAt(0))
            // 4.26: een duim omhoog werkt ook zonder kijkgeschiedenis, een duim omlaag haalt de titel weg
            const liked = { kind: "show", title: recommended.nameAt(0), year: "", genres: "" }
            iptv.clearHistory()
            ratings.rate(liked, 1)
            recommended.refresh()
            const thumbUp = recommended.count > 0 && recommended.nameAt(0) === liked.title
            ratings.rate(liked, -1)
            iptv.noteWatching(iptv.channelAt(0).url, 1800)
            recommended.refresh()
            let gone = true
            for (let i = 0; i < recommended.count; ++i) gone = gone && recommended.nameAt(i) !== liked.title
            ratings.rate(liked, -1)
            recommended.refresh()
            console.info("Recommend thumbs ok", thumbUp && gone && recommended.count > 0)
            Qt.callLater(() => root.focusSection(root.sectionDefs.findIndex(d => d.model === recommended), 0, false))
        } else if (mode === "reminderswitch") {
            openAndPlay(0, 4000, () => {
                const ch = iptv.channelAt(2)
                iptv.toggleReminder(ch.name, ch.url, "", "Testprogramma", Date.now() / 1000 + 8)
                testStep.run(1500, () => {
                    console.info("Reminder card", root.reminderData !== null)
                    reminderAtStart.clicked()
                    testStep.run(12000, () => console.info("Reminder switch ok", iptvScreen.channel.name === "Testzender 3" && playing() && iptvScreen.activeFocus, iptvScreen.channel.name))
                })
            })
        } else if (mode === "margins") {
            // Uitloop van het eerste programma wijkt voor het tweede; vijf minuten eerder beginnen
            recorder.folder = selfTestRecordDir
            recorder.marginBefore = 5
            recorder.marginAfter = 10
            const now = Date.now() / 1000
            recorder.toggleSchedule("Testzender 1", iptv.channelAt(0).url, "Eerste", now - 60, now + 5)
            console.info("Margins first", recorder.recording, recorder.channel)
            recorder.toggleSchedule("Testzender 2", iptv.channelAt(1).url, "Tweede", now + 8, now + 1800)
            testStep.run(33000, () => console.info("Margins ok", recorder.recording && recorder.channel === "Testzender 2", recorder.channel))
        }
    }

    // --- 4.32: tegel terug, kinderslot, zoeken in Instellingen, back-up met wachtwoord ---
    function testNew432(slow) {
        const say = (name, ok, ...more) => console.info("Extra " + name + " ok", ok, ...more)
        const names = (m) => { const out = []; for (let i = 0; i < m.count; ++i) out.push(m.nameAt(i)); return out.join("|") }
        const focus = () => root.Window.window ? root.Window.window.activeFocusItem : null
        const steps = []
        const add = (ms, fn) => steps.push([ms, fn])
        const next = () => { const s = steps.shift(); if (s) testStep.run(s[0], () => { s[1](); next() }) }
        const pick = (action) => menu.choose(menu.entries.findIndex(e => e.action === action))
        const at = () => menu.visible ? menu.title + ">" + menu.entries[menu.currentIndex].action : "-"
        if (parental.enabled) parental.disable("2468")

        // Eigen tegel, meegeleverde tegel en radiozender: weg, en met één druk op de knop terug op dezelfde plek
        const undo = []
        const removeAndBack = (label, model, row, action) => {
            let before = "", gone = false
            add(700, () => {
                before = names(model)
                root.focusSection(root.sectionDefs.findIndex(d => d.model === model), row(), false)
                root.openTileMenu(model, row(), root.menuFocus())
            })
            add(500, () => pick(action))
            add(700, () => {
                gone = names(model) !== before && undoBar.visible && undoBar.button.activeFocus
                undoBar.button.clicked()
            })
            add(700, () => undo.push([label, gone, names(model) === before, !undoBar.visible, root.focusModel === model && root.currentSection.grid.currentIndex === row()]))
        }
        webVideo.addTile("Testtegel", "https://voorbeeld.test/een")
        webVideo.addTile("Testtegel twee", "https://voorbeeld.test/twee")
        const own = () => names(webVideo).split("|").indexOf("Testtegel")
        add(100, () => webVideo.move(own(), 1))
        removeAndBack("eigen", webVideo, () => 1, "hide")
        removeAndBack("vast", webVideo, () => 2, "hide")
        removeAndBack("media", appModel, () => 1, "hide")
        removeAndBack("radio", radio, () => 1, "radio-remove")
        add(300, () => {
            say("undo", undo.length === 4 && undo.every(u => u.slice(1).every(v => v === true)), JSON.stringify(undo))
            // Een andere toets: de tegel blijft weg en de focus gaat terug naar de rij
            root.focusSection(root.sectionDefs.findIndex(d => d.model === webVideo), 1, false)
            root.openTileMenu(webVideo, 1, root.menuFocus())
        })
        add(500, () => pick("hide"))
        add(700, () => {
            const open = undoBar.visible
            undoBar.close()
            say("undo ignored", open && own() < 0 && root.focusModel === webVideo, String(focus()))
            const two = names(webVideo).split("|").indexOf("Testtegel twee")
            webVideo.hide(two)
            // Kinderslot
            parental.setPin("2468")
            const wrong = parental.setOpenMinutes(5, "1111")
            const standard = parental.openMinutes
            settingsMenus.settingsGroup = "family"
            settingsMenus.openParentalTime()
            for (const d of ["2", "4", "6", "8"]) pinPad.press(d)
            undo.push(!wrong && standard === 60)
        })
        add(900, () => { undo.push(at() === menu.title + ">parental-time-set:60"); pick("parental-time-set:15") })
        add(700, () => {
            say("lock time", undo.pop() && undo.pop() && parental.openMinutes === 15 && parental.unlocked && menu.visible && menu.entries.some(e => e.label.indexOf("15") > 0), at())
            menu.close()
            if (slow) {
                parental.setOpenMinutes(1, "2468")
                const revision = root.parentalRevision
                steps.unshift([63000, () => say("lock closes", !parental.unlocked && root.parentalRevision === revision + 1, root.parentalRevision - revision)])
            }
        })
        // Zoeken in Instellingen
        const found = []
        add(300, () => { parental.disable("2468"); settingsMenus.openPersonalizeMenu() })
        add(400, () => pick("settings-search"))
        add(500, () => {
            found.push(picker.visible && picker.results.length > 45)
            for (const [q, a] of [["ondertitels", "sub-size"], ["backup wachtwoord", "backup-safe-make"], ["wifi", "windows"], ["chromecast", "cast"], ["subtitles", "sub-size"], ["wekker", "wake-menu"]]) {
                const hit = settingsMenus.findSettings(q)[0]
                found.push(hit !== undefined && hit.action === a)
            }
            found.push(settingsMenus.findSettings("xyzzy").length === 0)
            picker.text = "Ondertitels kleur"
        })
        add(900, () => { found.push(picker.results.length === 1); picker.pressOk() })
        add(700, () => {
            found.push(at().endsWith(">sub-color") && !picker.visible)
            menu.back()
        })
        add(500, () => { found.push(menu.visible); pick("settings-search") })
        add(500, () => { picker.text = "wachtwoord terugzetten" })
        add(900, () => picker.pressOk())
        add(900, () => {
            found.push(at().endsWith(">backup-safe-restore"))
            menu.back()
        })
        add(500, () => { found.push(at().endsWith(">backup")); menu.close(); settingsMenus.openSettings("") })
        add(300, () => pick("settings-search"))
        add(500, () => picker.close())
        add(500, () => {
            say("search", found.every(v => v === true) && menu.visible && menu.trail.length === 1, JSON.stringify(found), at())
            menu.close()
            settingsMenus.askBackupPassword()
        })
        // Back-up met wachtwoord; te kort en ongelijk worden geweigerd
        const type = (word) => { passwordBox.text = word; passwordBox.close(true) }
        const safe = []
        let count = 0
        add(400, () => { count = systemTools.safeBackups().length; type("kort") })
        add(400, () => { safe.push(passwordBox.visible); type("Zomer in 2027") })
        add(400, () => { safe.push(passwordBox.visible && passwordBox.text === ""); type("Zomer in 2028") })
        add(400, () => { safe.push(passwordBox.visible && systemTools.safeBackups().length === count); type("Zomer in 2027") })
        add(400, () => type("Zomer in 2027"))
        add(1500, () => {
            const files = systemTools.safeBackups()
            safe.push(!passwordBox.visible && files.length >= 1)
            appModel.setSetting("testBackup", "daarna")
            settingsMenus.openSafeRestore()
            safe.push(menu.entries.length >= 3)
            pick("backup-safe-file:" + files[0])
        })
        add(500, () => { safe.push(passwordBox.visible); type("verkeerd wachtwoord") })
        add(2000, () => { safe.push(passwordBox.visible); type("Zomer in 2027") })
        add(2000, () => {
            safe.push(!passwordBox.visible)
            say("backup", safe.every(v => v === true), JSON.stringify(safe))
        })
        next()
    }

    // --- 4.31: menu's ---
    function testMenus() {
        const steps = []
        const add = (ms, fn) => steps.push([ms, fn])
        const next = () => { const s = steps.shift(); if (s) testStep.run(s[0], () => { s[1](); next() }) }
        // Vanuit een stap: eerst dit nog, dan pas de volgende stap
        const soon = (ms, fn) => steps.unshift([ms, fn])
        const wait = (left, ready, then) => soon(500, () => { if (ready() || left <= 0) then(); else wait(left - 1, ready, then) })
        const say = (name, ok, ...more) => console.info("Menu " + name + " ok", ok, ...more)
        const focus = () => root.Window.window ? root.Window.window.activeFocusItem : null
        const pick = (action) => menu.choose(menu.entries.findIndex(e => e.action === action))
        const at = () => menu.visible ? menu.title + ">" + menu.entries[menu.currentIndex].action : "-"
        const seen = []
        const note = () => seen.push(at())
        const vs = libraryScreen.vodScreen

        // Kinderslot: ook via het menu op een tegel en via een omweg naar een groep
        add(100, () => {
            parental.setPin("2468")
            parental.lockNow()
            root.focusSection(0, 0, false)
            root.openTileMenu(webVideo, 0, root.mediaGrid())
        })
        add(600, () => {
            const list = menu.entries.map(e => e.action)
            say("tile", list[0] === "tile-open" && list.indexOf("move-menu") > 0 && !list.some(a => /^(row|move)-(up|down|left|right)$/.test(a)) && list.length <= 9, list.join())
            pick("personalize-menu")
        })
        add(600, () => {
            const asked = pinPad.visible && !menu.visible
            pinPad.close()
            settingsMenus.handleMenuAction("grp:tv")
            soon(600, () => {
                const again = pinPad.visible && !menu.visible
                for (const digit of ["2", "4", "6", "8"]) pinPad.press(digit)
                soon(900, () => {
                    say("pin", asked && again && menu.visible && !pinPad.visible, asked, again, at())
                    menu.close()
                    parental.disable("2468")
                    settingsMenus.openPersonalizeMenu()
                })
            })
        })
        // Blijven staan na een schakelaar, en Esc is één stap terug
        add(2500, () => { note(); pick("grp:look") })
        add(500, () => { note(); pick("font-scale") })
        add(500, () => { note(); pick("font-scale") })
        add(500, () => { note(); menu.back() })
        add(500, () => { note(); pick("grp:play") })
        add(500, () => pick("intro-skip"))
        add(500, () => { note(); menu.back() })
        add(500, () => { note(); menu.back() })
        add(500, () => { note(); menu.back() })
        add(500, () => {
            note()
            say("steps", seen[1].endsWith(">layout") && seen[2].endsWith(">font-scale") && seen[3] === seen[2] && seen[4].endsWith(">grp:look")
                         && seen[6].endsWith(">intro-skip") && seen[7].endsWith(">grp:play") && seen[8] === "-", seen.join(" | "))
            // Tabblad Films & Series
            settingsMenus.handleMenuAction("layout")
        })
        add(1500, () => {
            if (menu.visible) menu.close()
            tabList.forceActiveFocus()
            root.selectTab(root.visibleTabs.findIndex(t => t.id === "films"))
            root.enterTabContent()
        })
        add(1500, () => {
            const button = homeTabs.filmsButton
            say("films tab", root.tabId() === "films" && button.activeFocus && button.visible, root.tabId(), String(button), String(focus()), focus() ? focus().text : "")
            button.clicked()
        })
        add(2500, () => wait(20, () => libraryScreen.rows.some(r => String(r.key).startsWith("vod:")), together))
        const together = () => {
            const keys = libraryScreen.rows.map(r => r.key)
            libraryScreen.setView("vuur", "title", "")
            const found = libraryScreen.items.some(i => i.key && /vuur/i.test(i.title))
            libraryScreen.setView("", "genre", "Actie")
            const both = libraryScreen.items.filter(i => i.key).length
            say("films together", libraryScreen.visible && libraryScreen.combined && keys.indexOf("vod:Alles") >= 0 && found && both === 2, keys.join(), found, both)
            libraryScreen.setView("", "title", "")
            libraryScreen.choose("overview")
            libraryScreen.openProvider(vod.searchAll("vuur")[0])
            soon(1500, () => {
                const there = vs.visible && vs.detail !== null
                vs.back()
                soon(700, () => {
                    const overview = libraryScreen.visible && !vs.visible
                    libraryScreen.close()
                    soon(700, () => {
                        say("films back", there && overview && !libraryScreen.visible && homeTabs.filmsButton.activeFocus, there, overview, String(focus()))
                        settingsMenus.handleMenuAction("layout")
                        menu.close()
                        playPart()
                    })
                })
            })
        }
        // OK tijdens live tv
        const playPart = () => {
            iptv.group = iptv.groups.indexOf("Test") >= 0 ? "Test" : iptv.groups[0]
            iptvScreen.open(root.mediaGrid())
            iptvScreen.play(0)
            soon(5000, () => {
                iptvScreen.openBar()
                soon(700, () => {
                    const bar = iptvScreen.bar, shown = bar.visible && bar.width > 500
                    const names = bar.buttons().map(b => b.text)
                    bar.move(1)
                    const moved = bar.buttons()[1].activeFocus
                    bar.close()
                    soon(500, () => {
                        say("player bar", shown && moved && !bar.visible && iptvScreen.playing, shown, moved, bar.width, String(focus()), focus() ? focus().text : "", names.join())
                        iptvScreen.openBar()
                        // Op Windows delen de tests hun instellingen: niets achterlaten voor de volgende test (vod)
                        library.configureFolders([], [], "")
                        iptv.removeSource(iptv.sources.findIndex(s => s.name === "Testaanbieder Xtream"))
                        soon(700, () => console.info("Menu test done", library.configured, iptv.sources.length))
                    })
                })
            })
        }
        next()
    }

    // --- 4.31: thema's ---
    function testThemes() {
        const steps = []
        const say = (name, ok, ...more) => console.info("Theme " + name + " ok", ok, ...more)
        const focus = () => root.Window.window ? root.Window.window.activeFocusItem : null
        const seen = () => { const f = focus(); return f !== null && f.visible }
        const tabOf = (id) => root.visibleTabs.findIndex(t => t.id === id)
        const go = (id) => { tabList.forceActiveFocus(); root.selectTab(tabOf(id)); root.enterTabContent() }
        const add = (ms, fn) => steps.push([ms, fn])
        const next = () => { const s = steps.shift(); if (s) testStep.run(s[0], () => { s[1](); next() }) }
        const wait = (left, ready, then) => testStep.run(500, () => { if (ready() || left <= 0) then(); else wait(left - 1, ready, then) })
        const newTiles = () => root.sectionDefs.length > 1 && root.sectionDefs[1].model === appModel
        settingsMenus.handleMenuAction("skin-set:googletv")
        wait(60, () => showcase.items.length >= 4 && showcaseBackdrop.ready, () => {
            const names = showcase.items.map(i => i.name)
            say("showcase", names.length === 4 && names.filter(n => n === "Sintel").length === 1 && names.indexOf("Nieuw XXX") < 0 && names.indexOf("Zonder beeld") < 0
                            && showcase.items.every(i => String(i.backdrop).startsWith("http")), names.join("|"))
            add(1500, () => {
                say("google", root.tabsMode && root.heroHere && root.heroOpen && themeHero.fits && root.appLook(webVideo) === "round" && seen(), root.sectionDefs.map(d => d.title).join(","))
                themeHero.enter()
            })
            add(2500, () => {
                const before = themeHero.index
                themeHero.step(1)
                say("hero", themeHero.activeFocus && themeHero.index !== before && themeHero.playItem.activeFocus)
            })
            add(2500, () => { say("google hero shot", true); go("apps") })
            add(2500, () => { say("google apps", !root.heroHere && root.currentSection !== null && root.currentSection.grid.activeFocus && !root.currentSection.strip); root.focusSection(1, 0, false) })
            add(2500, () => { say("google tiles", newTiles() && root.currentSection.index === 1 && seen()); settingsMenus.handleMenuAction("skin-set:appletv") })
            add(3000, () => { say("apple", root.tabsMode && root.heroHere && themeHero.fits && root.appLook(webVideo) === "wide" && seen()); themeHero.enter() })
            add(2500, () => { say("apple hero shot", true); go("apps") })
            add(2500, () => {
                say("apple apps", root.currentSection !== null && root.currentSection.columns === (root.width >= root.unit * 144 ? 6 : root.columnsFor(webVideo)) && root.currentSection.columns >= 3 && root.currentSection.dock && seen(), root.currentSection ? root.currentSection.columns : 0)
                root.openSidebar(root.currentSection.grid)
            })
            add(2500, () => {
                const open = sidebar.shown && sidebar.activeFocus
                sidebar.move(1)
                sidebar.close()
                say("sidebar", open && !sidebar.shown && root.currentSection.grid.activeFocus && sidebar.entries.some(e => e.action === "settings"))
                root.focusSection(1, 0, false)
            })
            add(2500, () => {
                say("apple tiles", newTiles() && root.currentSection.index === 1 && seen())
                go("tv")
            })
            add(2500, () => { say("apple tv", liveButton.activeFocus && liveButton.visible); go("foryou") })
            // 4.36: lucht met tijd en weer, aan en uit; films en series komen terug
            add(1500, () => { weather.refresh(); settingsMenus.handleMenuAction("sky"); menu.close() })
            add(4000, () => {
                const hours = []
                for (let h = 0; h < 24; ++h) hours.push(weather.sky(Date.UTC(2026, 2, 20, h)))     // begin van de lente: overal dag en nacht
                const day = hours.filter(s => s.sun > 5).length, night = hours.filter(s => s.sun < -5).length
                say("sky", root.livingScene === "sky" && !root.showcaseOn && root.glassBehind === livingBackground && livingBackground.shown && livingBackground.sky !== null
                           && day >= 9 && night >= 9 && hours.every(s => s.across >= 0.1 && s.across <= 0.9) && seen(), day, night, JSON.stringify(livingBackground.sky ? livingBackground.sky.now : null))
                settingsMenus.handleMenuAction("skin-set:googletv")
                const google = root.livingScene !== "sky"
                settingsMenus.handleMenuAction("skin-set:appletv")
                const again = root.livingScene === "sky"
                settingsMenus.handleMenuAction("showcase")
                menu.close()
                say("sky off", google && again && root.livingScene !== "sky" && root.showcaseOn, google, again, root.livingScene)
                go("foryou")
            })
            add(1500, () => themeHero.infoRequested(themeHero.item))
            add(3000, () => {
                const there = libraryScreen.visible && libraryScreen.vodScreen.detail !== null && libraryScreen.vodScreen.detail.key === themeHero.item.key
                libraryScreen.vodScreen.back()
                say("open title", there)
            })
            add(1500, () => {
                say("back", !libraryScreen.visible && themeHero.activeFocus, String(focus()))
                settingsMenus.handleMenuAction("layout")
            })
            add(2500, () => { say("apple classic", !root.tabsMode && root.heroHere && seen(), String(focus())); settingsMenus.handleMenuAction("skin-set:googletv") })
            add(2500, () => { say("google classic", !root.tabsMode && root.heroHere && seen()); root.focusSection(1, 0, false) })
            add(2000, () => { say("fold", !root.heroOpen && root.currentSection.index === 1); settingsMenus.handleMenuAction("showcase"); menu.close() })
            add(2500, () => { say("off", !root.showcaseOn && !themeHero.visible && seen()); settingsMenus.handleMenuAction("skin-set:standaard") })
            add(2500, () => {
                // Op Windows delen de tests hun instellingen: de volgende test (vod) verwacht alleen zijn eigen aanbieder
                appModel.setSetting("showcase", true)
                iptv.removeSource(iptv.sources.findIndex(s => s.name === "Testaanbieder thema"))
                say("standard", !root.themed && root.layoutName === "classic" && seen() && !iptv.sources.some(s => s.name === "Testaanbieder thema"), root.layoutName)
            })
            next()
        })
    }
}
