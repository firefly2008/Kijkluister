// Live tv: groepen en zoeken links, zenders als tegels, afspelen schermvullend
// in Bigscreen zelf. Pijltje omhoog/omlaag opent tijdens het kijken de zapbalk (ZapBar.qml).
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtMultimedia
import Kijkluister.Audio

FocusScope {
    id: tv

    readonly property real unit: height / 100
    property Item returnFocusTo: null
    signal vodRequested(Item focusItem)        // films en series van de aanbieder (4.27.1)
    signal teletextRequested(Item focusItem)   // NOS Teletekst over het beeld (4.25)
    property bool autoPlay: false          // alleen voor de geautomatiseerde test
    property bool playing: false
    property int playingRow: -1
    property var channel: ({})
    property string errorText: ""
    property int attempt: 0            // 0 = eerste poging, 1 = nogmaals na 403, 2 = via doorgifte met VLC-agent
    property bool viaRelay: false
    property string relayUrl: ""
    property string relayFor: ""       // adres dat de doorgifte nu ophaalt
    property string bufferUrl: ""      // 4.30: lokaal adres met voorraad (livebuffer.cpp)
    property string bufferFor: ""
    // --- 4.27.1: reservezender ---
    property var home: ({})            // de gekozen zender; channel is de zender die nu echt speelt
    property var tried: []             // adressen die net niet lukten
    property int steadySeconds: 0      // hoe lang het beeld al goed loopt
    property int stuckSeconds: 0
    property real lastPosition: -1
    readonly property bool onReserve: playing && !!home.url && channel.url !== home.url
    property bool retrying: false
    property string errorRaw: ""       // technische tekst van de speler, klein onderaan getoond
    property bool pinInfo: false           // test: balk blijft staan
    property bool autoGuide: false         // test: gids openen na afspelen
    property string demo: ""               // schermafbeeldingen voor de handleiding
    property bool autoGuideRecord: false   // test: vanuit de gids opnemen
    property string autoRecord: ""         // test: "record" neemt op, "recordpanel" toont het venster
    property alias guideStart: guidePanel.startIndex
    readonly property alias zapPanel: zapBar      // test
    readonly property alias guide: guidePanel     // test
    readonly property alias categories: categoryPanel   // test
    readonly property alias testPanel: channelTestPanel // test
    readonly property alias editor: channelEditor       // test
    readonly property alias countryGuides: guideCountries   // test
    // Gids van de zender die nu speelt; ververst als er nieuwe gidsgegevens zijn
    readonly property var nowNext: (iptv.epgRevision, epgClock.tick, playingRow >= 0 ? iptv.nowNext(playingRow) : ({}))
    // De speler bestaat alleen tijdens het kijken (snellere start, decoder weer vrij)
    readonly property var player: playerLoader.item ? playerLoader.item.mediaPlayer : null

    // --- 4.24: live tv pauzeren en terugspoelen (TimeShift in C++) ---
    property bool tsMode: false        // we kijken uit de buffer (of staan op pauze)
    property bool tsPaused: false
    property real tsPos: 0             // seconden sinds het begin van de pauze waar de speler nu is
    property string tsFrame: ""        // stilstaand beeld van het moment van pauzeren
    readonly property real tsBehind: tsMode ? Math.max(0, timeShift.bufferedSeconds - tsPos) : 0
    function fmtBehind(sec) {
        const s = Math.round(sec), m = Math.floor(s / 60)
        return m >= 60 ? Math.floor(m / 60) + ":" + String(m % 60).padStart(2, "0") + ":" + String(s % 60).padStart(2, "0")
                       : m + ":" + String(s % 60).padStart(2, "0")
    }

    // --- 4.25: begin gemist en terugkijken (het adres komt uit iptvcatchup.cpp) ---
    property bool replayMode: false
    property var replayProg: ({})      // { title, startSecs, stopSecs }
    property real replayBase: 0        // tijdstip waarop het huidige adres begint
    property real replayPos: 0         // tijdstip in de uitzending waar we nu zijn
    property bool replayPaused: false
    property real replayPausedAt: 0
    property int replayVariant: 0
    readonly property bool replayOver: replayMode && replayProg.stopSecs <= Date.now() / 1000
    function clock(secs) { return Qt.formatTime(new Date(secs * 1000), "HH:mm") }
    // Uitzending uit de gids van zender `row` bekijken vanaf het begin
    function startReplay(row, programme) {
        const ch = iptv.channelAt(row)
        if (!ch.url || !programme) return
        if (iptv.isWebChannel(row)) {
            play(row)                  // NPO en RTL: op hun eigen site
            return
        }
        if (!iptv.replayUrl(ch.url, programme.startSecs, programme.stopSecs, 0)) {
            toast(qsTr("Deze zender kan niet teruggekeken worden bij je aanbieder"))
            return
        }
        play(row, programme)
    }
    function replayFromStart() {
        if (replayMode) {
            replayTo(replayProg.startSecs)
        } else if (nowNext.nowStart) {
            startReplay(playingRow, { title: nowNext.nowTitle, startSecs: nowNext.nowStart, stopSecs: nowNext.nowStop })
        } else {
            toast(qsTr("Geen gidsinformatie voor deze zender"))
        }
    }
    function resetReplay() {
        replaySeekTimer.stop()
        replayMode = false
        replayPaused = false
        replayVariant = 0
    }
    function replayTo(secs) {
        if (secs > Date.now() / 1000 - 30) {
            goLive()
            toast(qsTr("Live"))
            return
        }
        replayPos = Math.max(secs, replayProg.startSecs - 1800)
        replayPaused = false
        replaySeekTimer.restart()      // vaker drukken: pas daarna opnieuw verbinden
        showInfo()
    }
    Timer {
        id: replaySeekTimer
        interval: 600
        onTriggered: {
            if (!tv.replayMode) return
            const step = iptv.replayStep(tv.channel.url)
            tv.replayBase = Math.floor(tv.replayPos / step) * step
            tv.replayPos = tv.replayBase
            tv.startPlayback(400)
        }
    }
    // Speler meldt een fout in het archief: andere schrijfwijze proberen, anders terug naar live
    function replayFailed(msg) {
        if (replayVariant === 0 && iptv.replayUrl(channel.url, replayBase, replayProg.stopSecs, 1)) {
            replayVariant = 1
            startPlayback(500)
            return
        }
        console.warn("Replay: not available")
        goLive()
        toast(qsTr("Deze uitzending is niet (meer) terug te kijken; terug naar live"))
    }
    Timer {
        interval: 1000
        repeat: true
        running: tv.replayMode && !tv.replayPaused && !replaySeekTimer.running && tv.player !== null
                 && tv.player.playbackState === MediaPlayer.PlayingState
                 && (tv.player.mediaStatus === MediaPlayer.BufferedMedia || (tv.player.mediaStatus === MediaPlayer.BufferingMedia && tv.player.hasVideo))
        onTriggered: tv.replayPos += 1
    }

    // --- 4.25: ondertitels, audiotaal en teletekst 888, per zender onthouden ---
    property string ttxUrl: ""         // zender waarvan de teletekst meeloopt
    property string ttxRelay: ""       // adres waarop de speler dan kijkt
    property bool ttxSearching: false
    property bool tracksApplied: false
    function trackPrefs() {
        try { return JSON.parse(appModel.setting("tracks/" + iptv.channelId(channel.url), "{}")) || {} } catch (e) { return {} }
    }
    function setTrackPref(key, value) {
        const p = trackPrefs()
        p[key] = value
        appModel.setSetting("tracks/" + iptv.channelId(channel.url), JSON.stringify(p))
    }
    function trackName(meta, i) {
        const language = meta.stringValue(MediaMetaData.Language), name = meta.stringValue(MediaMetaData.Title)
        return language && name ? language + " (" + name + ")" : language || name || qsTr("Spoor %1").arg(i + 1)
    }
    function trackNames(tracks) {
        const names = []
        for (let i = 0; i < tracks.length; ++i) names.push(trackName(tracks[i], i))
        return names
    }
    // Voorkeur van deze zender toepassen zodra de sporen bekend zijn
    function applyTracks() {
        if (tracksApplied || !player || (player.audioTracks.length === 0 && player.subtitleTracks.length === 0)) return
        tracksApplied = true
        const p = trackPrefs()
        const audio = p.audio ? trackNames(player.audioTracks).indexOf(p.audio) : -1
        if (audio >= 0 && audio !== player.activeAudioTrack) player.activeAudioTrack = audio
        const sub = p.sub ? trackNames(player.subtitleTracks).indexOf(p.sub) : -1
        if (sub !== player.activeSubtitleTrack) player.activeSubtitleTrack = sub
        console.info("IPTV tracks: audio", player.audioTracks.length, "subtitles", player.subtitleTracks.length, "chosen", audio, sub)
        if (quietWith === "track") quietWith = ""     // opnieuw geladen: opnieuw kiezen
        Qt.callLater(applyQuiet)
    }
    // --- 4.33: geluid uit = ondertitels aan, en bij geluid weer zoals het was (Playback.quiet) ---
    // Alleen voor nu: de voorkeur van de zender verandert niet
    property string quietWith: ""      // "track", "ttx" of "" = niets aangezet
    property int quietTrack: -1        // door ons gekozen spoor
    property int quietBefore: -1       // wat er daarvoor stond
    property bool quietTtx: false      // 888 meenemen bij het starten
    property var no888: ({})           // zenders waar al vergeefs naar 888 gezocht is
    readonly property bool ttxShown: ttxUrl !== "" && !(quietWith === "ttx" && !playback.quiet)
    function resetQuiet() {
        quietWith = ""
        quietTtx = false
    }
    function applyQuiet() {
        if (!playing || !player) return
        if (!playback.quiet) {
            // Loopt 888 mee, dan alleen de tekst weg (ttxShown): opnieuw verbinden zou het beeld onderbreken
            if (quietWith === "track" && player.activeSubtitleTrack === quietTrack) player.activeSubtitleTrack = quietBefore
            if (quietWith !== "") console.info("Quiet: sound back, subtitles off")
            if (quietWith === "track") quietWith = ""
            return
        }
        if (!tracksApplied || ttxUrl !== "" || quietWith !== "") return
        const count = player.subtitleTracks.length
        // 888 gaat voor: ondertitels die een zender als plaatje meestuurt kan de speler niet tonen
        if (count > 0 && !tsMode && !replayMode && recorder.available && !no888[channel.url]
                && !(recorder.recording && recorder.url === channel.url)) {
            console.info("Quiet: sound off, trying 888")
            quietWith = "ttx"
            quietTtx = true
            startLive(300)
            return
        }
        const track = playback.muteTrack(trackNames(player.subtitleTracks), player.activeSubtitleTrack)
        console.info("Quiet: sound off, subtitle track", track, "of", count)
        if (track >= 0) {
            quietBefore = player.activeSubtitleTrack
            quietTrack = track
            quietWith = "track"
            player.activeSubtitleTrack = track
        }
    }
    Connections {
        target: playback
        function onQuietChanged() { tv.applyQuiet() }
    }
    function setTeletext(on) {
        if (on && ttxUrl !== "") {     // loopt al mee door "geluid uit": alleen tonen en onthouden
            setTrackPref("ttx", true)
            resetQuiet()
            return
        }
        resetQuiet()
        if (on && (tsMode || replayMode)) {
            toast(qsTr("888 werkt alleen bij live kijken"))
            return
        }
        if (on && recorder.recording && recorder.url === channel.url) {
            toast(qsTr("888 kan niet terwijl deze zender wordt opgenomen"))
            return
        }
        setTrackPref("ttx", on)
        if (!on) {
            const was = ttxUrl !== ""
            stopTeletext()
            if (was) startPlayback(500)
            toast(qsTr("888 uit"))
            return
        }
        toast(qsTr("888 zoeken…"))
        startLive(500)
    }
    function stopTeletext() {
        ttxStartTimer.stop()
        teletext.stop()
        ttxUrl = ""
        ttxRelay = ""
        ttxSearching = false
    }
    // Live beginnen: met 888 als dat voor deze zender aan staat, anders rechtstreeks
    function startLive(delay) {
        stopTeletext()
        if (!(trackPrefs().ttx || quietTtx) || !recorder.available || (recorder.recording && recorder.url === channel.url) || !player) {
            startPlayback(delay)
            return
        }
        player.stop()
        player.source = ""
        retrying = true
        ttxSearching = true
        ttxUrl = channel.url
        ttxStartTimer.interval = Math.max(1, delay)
        ttxStartTimer.restart()
    }
    Timer { id: ttxStartTimer; onTriggered: if (tv.playing && tv.ttxUrl === tv.channel.url) teletext.start(tv.ttxUrl) }
    Connections {
        target: teletext
        function onReady(url, relay) {
            if (!tv.playing || url !== tv.channel.url || url !== tv.ttxUrl) return
            tv.ttxSearching = false
            tv.ttxRelay = relay
            tv.startPlayback(0)
        }
        function onUnavailable(url, reason) {
            if (!tv.playing || url !== tv.channel.url) return
            tv.stopTeletext()
            if (tv.quietTtx) {
                tv.no888[url] = true
                tv.resetQuiet()
            } else if (reason === "none") {
                tv.setTrackPref("ttx", false)
                tv.toast(qsTr("Deze zender heeft geen 888"))
            }
            tv.startPlayback(500)
        }
    }

    // --- 4.25: menu tijdens het kijken en bij een zender ---
    function openPlayerMenu() {
        if (!player) return
        const list = []
        const add = (label, action) => list.push({ label: label, action: action })
        if (replayMode || tsMode) add(qsTr("Terug naar live"), "live")
        if (replayMode || (nowNext.nowStart && iptv.archiveDays(home.url) > 0)) add(qsTr("⏮  Vanaf het begin"), "begin")
        add(iptv.archiveDays(home.url) > 0 ? qsTr("Tv-gids en terugkijken") : qsTr("Tv-gids"), "guide")
        const subs = player.subtitleTracks.length, active = player.activeSubtitleTrack
        if (subs > 0) add(qsTr("Ondertitels: ") + (active >= 0 ? trackName(player.subtitleTracks[active], active) : qsTr("uit")), "subs")
        add(qsTr("Teletekst 888: ") + (ttxShown ? qsTr("aan") : qsTr("uit")), "ttx")
        if (ttxShown) add(qsTr("888 eerder of later tonen: ") + (teletext.delayMs / 1000).toFixed(1).replace(".", Qt.locale().decimalPoint) + " s", "ttxdelay")
        add(qsTr("NOS Teletekst"), "nosttx")
        if (player.audioTracks.length > 1) add(qsTr("Audiotaal: ") + trackName(player.audioTracks[player.activeAudioTrack], player.activeAudioTrack), "audio")
        add(iptv.isFavoriteUrl(home.url) ? qsTr("Uit Favorieten halen") : qsTr("Toevoegen aan Favorieten"), "fav")
        add(qsTr("Opnemen"), "record")
        if (!replayMode && !tsMode && settingsMenus.reserveOn) {
            if (onReserve) add(qsTr("Terug naar de gewone zender"), "home")
            else if (reserveNext([home.url]).url) add(qsTr("Reservezender proberen"), "reserve")
        }
        add(qsTr("Verbindingsinfo: ") + settingsMenus.onOff(showConnection), "connection")
        if (!profiles.kids) add(qsTr("Privé kijken: ") + settingsMenus.onOff(playback.privateViewing), "private")
        if (!profiles.kids) add(qsTr("Andere gids kiezen…"), "guidepick")
        add(qsTr("Openen in andere speler"), "external")
        menuUrl = home.url
        tvMenu.open(channel.name || "", list, playerView)
    }
    property string menuUrl: ""
    function openChannelMenu(row) {
        const ch = iptv.channelAt(row)
        if (!ch.url) return
        const list = [{ label: qsTr("Kijken"), action: "play" }, { label: qsTr("Tv-gids"), action: "gridguide" }]
        list.push({ label: ch.favorite ? qsTr("Uit Favorieten halen") : qsTr("Toevoegen aan Favorieten"), action: "gridfav" })
        if (ch.favorite && iptv.favoriteCount > 1) {
            list.push({ label: qsTr("Nummer kiezen (nu %1)").arg(favoriteNumber(ch.url)), action: "number" })
        }
        if (!iptv.isWebChannel(row)) list.push({ label: qsTr("Opnemen"), action: "gridrecord" })
        if (!profiles.kids) {
            if (iptv.canMoveChannels()) list.push({ label: qsTr("Verplaatsen"), action: "gridmove" })
            list.push({ label: qsTr("Zender bewerken…"), action: "edit" })
            if (!ch.favorite && !iptv.isWebChannel(row)) list.push({ label: qsTr("Zender uitzetten"), action: "off" })
        }
        menuUrl = ch.url
        tvMenu.open(ch.name, list, grid)
    }
    // --- Zenderbeheer (iptvmanage.cpp, channeltest.cpp) ---
    property string menuGroup: ""
    property int movingRow: -1         // deze zender wordt met de pijltjes verplaatst
    function moveChannel(delta) {
        const row = iptv.moveChannel(movingRow, delta)
        if (row < 0) return
        movingRow = row
        grid.currentIndex = row
    }
    function endMove() {
        if (movingRow < 0) return
        movingRow = -1
        iptv.saveChannelOrder()
    }
    function openManageMenu() {
        const off = iptv.offChannels().length, hidden = iptv.hiddenGroupCount()
        const list = [{ label: qsTr("Bronnen: je zenderlijsten en tv-abonnement…"), action: "manage-sources" }]
        if (!profiles.kids) list.push(
            { label: channelTest.running ? qsTr("Zenders testen (bezig: %1 van %2)").arg(channelTest.done).arg(channelTest.total)
                                         : qsTr("Zenders testen") + (off > 0 ? "  ·  " + off + qsTr(" uitgezet") : ""), action: "manage-test" },
            { label: qsTr("Categorieën beheren") + (hidden > 0 ? "  ·  " + hidden + qsTr(" verborgen") : ""), action: "manage-groups" },
            { label: qsTr("Tv-gidsen per land"), action: "manage-countries" },
            { label: qsTr("Beste kwaliteit bovenaan: ") + (iptv.bestFirst ? qsTr("aan") : qsTr("uit")), action: "manage-best" })
        list.push({ label: qsTr("Zenders en gids opnieuw ophalen"), action: "manage-reload" }, { label: qsTr("Terug"), action: "" })
        tvMenu.open(qsTr("Zenders beheren"), list, manageButton,
                    profiles.kids ? "" : qsTr("Naam, logo of gids van één zender wijzigen kan met Menu (☰) op die zender."))
    }
    function openGroupMenu(index) {
        const name = iptv.groups[index]
        if (name === undefined || profiles.kids) return
        menuGroup = name
        const list = [{ label: qsTr("Zenders testen"), action: "manage-test" }]
        if (!iptv.isFixedGroup(name)) {
            list.unshift({ label: qsTr("Verbergen"), action: "group-hide" }, { label: qsTr("Omhoog"), action: "group-up" }, { label: qsTr("Omlaag"), action: "group-down" })
        }
        if (iptv.hasChannelOrder(name)) list.push({ label: qsTr("Volgorde van de zenders herstellen"), action: "group-reset" })
        list.push({ label: qsTr("Alle categorieën beheren…"), action: "manage-groups" })
        tvMenu.open(qsTr(name), list, groupList)
    }
    function handleManage(action) {
        if (action === "manage-test") channelTestPanel.open(menuGroup || iptv.group)
        else if (action === "manage-groups") categoryPanel.open()
        else if (action === "manage-sources") sources.open()
        else if (action === "manage-countries") guideCountries.open()
        else if (action === "manage-reload") iptv.reload()
        else if (action === "manage-best") {
            iptv.bestFirst = !iptv.bestFirst
            openManageMenu()
        } else if (action === "group-hide") {
            iptv.setGroupsHidden([menuGroup], true)
            toast(qsTr("%1 verborgen. Terughalen kan bij Zenders beheren.").arg(menuGroup))
        } else if (action === "group-reset") {
            iptv.resetChannelOrder(menuGroup)
        } else {
            const name = menuGroup
            iptv.moveGroup(name, action === "group-up" ? -1 : 1, true)
            groupList.currentIndex = iptv.groups.indexOf(name)
        }
        menuGroup = ""
    }
    function favoriteNumber(url) {
        for (let n = 1; n <= iptv.favoriteCount; ++n) {
            if (iptv.urlForNumber(n) === url) return n
        }
        return 0
    }
    function handleMenu(action) {
        if (action.startsWith("manage-") || action.startsWith("group-")) {
            handleManage(action)
            return
        }
        const row = iptv.rowOf(menuUrl)
        if (action === "live") goLive()
        else if (action === "connection") showConnection = !showConnection
        else if (action === "private") settingsMenus.togglePrivate()
        else if (action === "guidepick") channelEditor.pickGuide(menuUrl, playerView)
        else if (action === "edit") channelEditor.open(menuUrl, grid)
        else if (action === "gridmove") {
            movingRow = row
            grid.currentIndex = row
            grid.forceActiveFocus()
            toast(qsTr("Pijltjes: verplaatsen.  OK: klaar."))
        }
        else if (action === "off") {
            toast(qsTr("%1 uitgezet. Weer aanzetten kan bij Zenders beheren → Zenders testen.").arg(iptv.nameForUrl(menuUrl)))
            iptv.setChannelsOff([menuUrl], true)
            grid.currentIndex = Math.min(Math.max(0, row), iptv.count - 1)
        }
        else if (action === "begin") replayFromStart()
        else if (action === "guide") openGuide(playingRow)
        else if (action === "fav") toggleFavorite(playingRow)
        else if (action === "record") openRecord(playingRow)
        else if (action === "external") { if (iptv.openExternal(playingRow)) stop() }
        else if (action === "home") play(playingRow)
        else if (action === "reserve") { tried = []; tryReserve(qsTr("Reservezender")) }
        else if (action === "nosttx") teletextRequested(playerView)
        else if (action === "ttx") setTeletext(!ttxShown)
        else if (action === "ttxdelay") {
            tvMenu.open(qsTr("888 eerder of later tonen"), [0, 500, 900, 1500, 2000, 3000, 4000, 6000].map(ms => (
                { label: (ms === teletext.delayMs ? "✓  " : "") + qsTr("%1 seconden wachten").arg((ms / 1000).toFixed(1).replace(".", Qt.locale().decimalPoint)), action: "ttxdelay:" + ms })), playerView)
        } else if (action.startsWith("ttxdelay:")) teletext.delayMs = parseInt(action.slice(9))
        else if (action === "subs" || action === "audio") {
            const audio = action === "audio"
            const current = audio ? player.activeAudioTrack : player.activeSubtitleTrack
            const list = trackNames(audio ? player.audioTracks : player.subtitleTracks)
                         .map((name, i) => ({ label: (i === current ? "✓  " : "") + name, action: action + ":" + i }))
            if (!audio) list.unshift({ label: (current < 0 ? "✓  " : "") + qsTr("Uit"), action: "subs:-1" })
            tvMenu.open(audio ? qsTr("Audiotaal") : qsTr("Ondertitels"), list, playerView,
                        audio ? "" : qsTr("Zie je niets? Dan zendt deze zender ze uit als teletekst: zet 888 aan."))
        } else if (action.startsWith("subs:") && player) {
            const i = parseInt(action.slice(5))
            player.activeSubtitleTrack = i
            setTrackPref("sub", i >= 0 ? trackName(player.subtitleTracks[i], i) : "")
        } else if (action.startsWith("audio:") && player) {
            const i = parseInt(action.slice(6))
            player.activeAudioTrack = i
            setTrackPref("audio", trackName(player.audioTracks[i], i))
        } else if (row < 0) return
        else if (action === "play") play(row)
        else if (action === "gridguide") openGuide(row)
        else if (action === "gridfav") toggleFavorite(row)
        else if (action === "gridrecord") openRecord(row)
        else if (action === "number") {
            const list = []
            for (let n = 1; n <= iptv.favoriteCount; ++n) {
                const url = iptv.urlForNumber(n)
                list.push({ label: (url === menuUrl ? "✓  " : "") + n + "   " + iptv.nameForNumber(n), action: "number:" + n })
            }
            tvMenu.open(qsTr("Welk nummer krijgt %1?").arg(iptv.channelAt(row).name), list, grid)
        } else if (action.startsWith("number:")) {
            const n = parseInt(action.slice(7))
            iptv.moveFavorite(menuUrl, n)
            grid.currentIndex = Math.max(0, iptv.rowOf(menuUrl))
            toast(qsTr("%1 heeft nu nummer %2").arg(iptv.nameForNumber(n)).arg(n))
        }
    }

    // --- 4.25: kijkgeschiedenis voor "Aanbevolen op tv" (alleen op deze pc) ---
    Timer {
        interval: 60000
        repeat: true
        running: tv.playing && !tv.replayMode && tv.player !== null && tv.player.playbackState === MediaPlayer.PlayingState
        onTriggered: iptv.noteWatching(tv.home.url, 60)
    }

    function togglePause() {
        if (!player) return
        if (replayMode) {
            if (replayPaused) {
                replayPaused = false
                // Na een lange pauze heeft de aanbieder de verbinding meestal gesloten
                if (Date.now() / 1000 - replayPausedAt > 60) replayTo(replayPos)
                else player.play()
            } else {
                replayPaused = true
                replayPausedAt = Date.now() / 1000
                player.pause()
            }
            showInfo()
            return
        }
        if (ttxUrl !== "") stopTeletext()
        // Via de doorgifte of tijdens een opname van deze zender: gewoon de speler pauzeren
        const shared = recorder.recording && recorder.url === channel.url
        if (!tsMode) {
            if (shared || !recorder.available) {
                if (player.playbackState === MediaPlayer.PlayingState) player.pause(); else player.play()
                return
            }
            const url = channel.url
            let started = false
            const begin = () => {
                if (started) return
                started = true
                tsGrabFallback.stop()
                // Eerst de verbinding van de speler loslaten (veel aanbieders: één verbinding)
                player.stop()
                player.source = ""
                stopRelay()
                tsMode = true
                tsPaused = true
                tsPos = 0
                tsStartTimer.url = url
                tsStartTimer.restart()
                console.info("Timeshift: paused", channel.name)
                showInfo()
            }
            // Eerst een stilstaand beeld van dit moment; lukt dat niet (snel genoeg), dan zonder
            tsGrabFallback.done = false
            tsGrabFallback.action = begin
            tsGrabFallback.restart()
            if (!(playerLoader.item && playerLoader.item.grabToImage((result) => { tsFrame = result.url; begin() }))) begin()
            return
        }
        if (tsPaused) {
            tsPaused = false
            if (String(player.source) !== "" && player.playbackState === MediaPlayer.PausedState) player.play()
            else playFrom(tsPos)
        } else {
            player.pause()
            tsPaused = true
        }
        showInfo()
    }
    Timer {
        id: tsGrabFallback
        property var action: null
        property bool done: false
        interval: 700
        onTriggered: { const a = action; action = null; if (a) a(); done = true }
    }
    Timer {
        id: tsStartTimer
        property string url: ""
        interval: 500
        onTriggered: {
            if (!tv.tsMode || tv.channel.url !== url) return
            if (!timeShift.start(url)) {
                tv.toast(qsTr("Pauzeren lukt nu niet; terug naar live"))
                tv.goLive()
            }
        }
    }
    // Afspelen uit de buffer vanaf een plek (seconden sinds de pauze)
    function playFrom(pos) {
        const edge = timeShift.bufferedSeconds
        pos = Math.max(timeShift.bufferStart, pos)
        if (edge > 0 && edge - pos < 4) {
            goLive()
            return
        }
        const url = timeShift.playUrl(pos)
        if (url === "") {
            // Nog niets in de buffer (net gepauzeerd): zo opnieuw proberen
            tsRetry.pos = pos
            tsRetry.restart()
            return
        }
        tsPos = timeShift.snap(pos)
        tsPaused = false
        player.stop()
        player.source = url
        player.play()
        tsFrame = ""
    }
    Timer { id: tsRetry; property real pos: 0; interval: 1000; onTriggered: if (tv.tsMode) tv.playFrom(pos) }
    function seek(delta) {
        if (replayMode) {
            replayTo(replayPos + (delta < 0 ? -60 : 60))
            return
        }
        if (!tsMode) {
            if (delta < 0) {
                toast(iptv.archiveDays(home.url) > 0 ? qsTr("Vanaf het begin kijken: druk op B of kies het in het menu (☰)")
                                                        : qsTr("Terugspoelen kan nadat je op pauze hebt gedrukt (⏯ of spatie)"))
            }
            showInfo()
            return
        }
        playFrom(tsPos + delta)
        showInfo()
    }
    function goLive() {
        const was = tsMode || replayMode
        resetReplay()
        tsStartTimer.stop()
        tsRetry.stop()
        timeShift.stop()
        tsMode = false
        tsPaused = false
        tsPos = 0
        tsFrame = ""
        if (was && playing) {
            console.info("Timeshift: back to live")
            errorText = ""
            startLive(500)
        }
    }
    // Uit de buffer: elke seconde dat er beeld is, schuift de plek op
    Timer {
        interval: 1000
        repeat: true
        running: tv.tsMode && !tv.tsPaused && tv.player !== null && tv.player.playbackState === MediaPlayer.PlayingState
        onTriggered: {
            tv.tsPos += 1
            if (selfTest === "timeshift" && tv.tsPos >= 6 && !tv.tsLogged) {
                tv.tsLogged = true
                console.info("Timeshift ok", String(tv.player.source).indexOf("/live.m3u8") > 0, "behind", Math.round(tv.tsBehind))
            }
        }
    }
    property bool tsLogged: false
    Connections {
        target: timeShift
        function onFailed(message) {
            if (tv.tsMode && timeShift.bufferedSeconds < 2) {
                tv.toast(qsTr("Pauzeren lukt nu niet; terug naar live"))
                tv.goLive()
            }
        }
    }

    anchors.fill: parent
    visible: false
    z: 50

    function open(focusItem, group) {
        returnFocusTo = focusItem
        visible = true
        grid.forceActiveFocus()
        if (group) {
            // Tegel Regionale tv: meteen die groep, ook zonder eigen bron
            iptv.group = group
            grid.currentIndex = 0
        } else if (iptv.sources.length === 0) {
            sources.open()
        } else if (iptv.totalCount === 0 && !iptv.busy) {
            iptv.reload()
        } else if (autoPlay && iptv.count > 0) {
            autoPlay = false
            play(0)
        }
    }

    function openSources() {
        sources.open()
    }

    // Schermen klaarzetten voor de handleiding (alleen via BIGSCREEN_SELFTEST)
    Timer {
        id: demoTimer
        interval: 7000
        running: tv.demo !== "" && tv.visible
        onTriggered: {
            if (tv.demo === "m-channels") {
                grid.currentIndex = 6
                grid.forceActiveFocus()
            } else if (tv.demo === "m-search") {
                searchField.text = "tv"
                searchField.forceActiveFocus()
            } else if (tv.demo === "m-favorites") {
                for (const r of [0, 3, 5, 8]) iptv.toggleFavorite(r)
                iptv.group = "Favorieten"
                grid.currentIndex = 1
                grid.forceActiveFocus()
            } else if (tv.demo === "m-sources") {
                sources.open()
            } else if (tv.demo === "m-xtream") {
                sources.open()
                sources.demoXtream()
            } else if (tv.demo === "m-guidelist") {
                grid.currentIndex = 2
                tv.openGuide(2)
            }
        }
    }

    function close() {
        stop()
        visible = false
        if (returnFocusTo) {
            returnFocusTo.forceActiveFocus()
        }
    }

    signal pinRequired(int row)

    // Zender kiezen met cijfers (afstandsbediening): eerst de eigen zenders (Favorieten), daarna de huidige lijst
    property string numberEntry: ""
    function digit(d) {
        // 0 als eerste cijfer: terug naar de vorige zender
        if (d === "0" && numberEntry === "") {
            previousChannel()
            return
        }
        numberEntry = (numberEntry + d).slice(-5)
        numberTimer.restart()
    }
    Timer {
        id: numberTimer
        interval: 1500
        onTriggered: tv.commitNumber()
    }
    // Wachttijd voorbij of Enter. false = er was geen nummer getypt
    function commitNumber() {
        if (numberEntry === "") return false
        numberTimer.stop()
        const n = parseInt(numberEntry)
        numberEntry = ""
        const row = iptv.rowForNumber(n)
        if (row >= 0) {
            console.info("Channel by number", n, iptv.channelAt(row).name)
            play(row)
        } else {
            toast(qsTr("Geen zender met nummer %1").arg(n))
        }
        return true
    }

    // Vorige zender (knop 0 of Backspace tijdens het kijken)
    property string previousUrl: ""
    function previousChannel() {
        if (previousUrl === "") {
            toast(qsTr("Nog geen vorige zender"))
            return
        }
        let row = iptv.rowOf(previousUrl)
        if (row < 0) row = iptv.showChannel(previousUrl)
        console.info("Previous channel", row)
        if (row >= 0) play(row)
    }
    function openGrid() {
        guideGrid.open(playing ? playingRow : Math.max(0, grid.currentIndex), playing ? playerView : grid)
    }

    // replay: uitzending uit de gids om vanaf het begin te kijken (zie startReplay); leeg = live
    function play(row, replay) {
        const ch = iptv.channelAt(row)
        if (!ch.url) {
            return
        }
        // NPO en RTL: live kijken kan alleen op de site van de omroep
        if (iptv.isWebChannel(row)) {
            if (iptv.openWeb(row)) {
                console.info("IPTV web channel", ch.name)
            }
            return
        }
        if (playing && home.url && home.url !== ch.url) {
            previousUrl = home.url
        }
        // Kinderslot: zenders voor volwassenen alleen met de pincode
        if (parental.enabled && !parental.unlocked && parental.isAdultChannel(ch.group || "", ch.name || "")) {
            pinRequired(row)
            return
        }
        const wasPlaying = (playing && player !== null && String(player.source) !== "") || tsMode || ttxUrl !== ""
        stopTeletext()
        resetQuiet()
        resetReplay()
        if (tsMode) {
            tsStartTimer.stop(); tsRetry.stop(); timeShift.stop()
            tsMode = false; tsPaused = false; tsPos = 0; tsFrame = ""
        }
        playingRow = row
        channel = ch
        home = ch
        tried = []
        errorText = ""
        errorRaw = ""
        attempt = 0
        viaRelay = false
        resetWatch()
        stopRelay()
        playing = true
        // Bij zappen eerst de oude stream echt loslaten: veel aanbieders staan maar één verbinding toe
        if (replay) {
            const step = iptv.replayStep(ch.url)
            replayProg = { title: replay.title, startSecs: replay.startSecs, stopSecs: replay.stopSecs }
            replayBase = Math.floor(replay.startSecs / step) * step
            replayPos = replayBase
            replayMode = true
            console.info("Replay:", replay.title, "from", clock(replayBase))
            startPlayback(wasPlaying ? 500 : 0)
        } else {
            startLive(wasPlaying ? 500 : 0)
        }
        iptv.requestEpg(row)
        showInfo()
        playerView.forceActiveFocus()
        if (autoGuide) {
            autoGuide = false
            guideTestTimer.start()
        }
        if (autoRecord !== "") {
            const mode = autoRecord
            autoRecord = ""
            recordTestTimer.mode = mode
            recordTestTimer.start()
        }
    }
    function startPlayback(delay) {
        if (!player) {
            return
        }
        player.stop()
        tracksApplied = false
        resetWatch()
        if (delay <= 0) {
            retrying = false
            player.source = sourceFor(channel.url)
            player.play()
            return
        }
        player.source = ""
        retrying = true
        startTimer.url = channel.url
        startTimer.interval = delay
        startTimer.restart()
    }
    Timer {
        id: startTimer
        property string url: ""
        onTriggered: {
            tv.retrying = false
            if (!tv.playing || !tv.player || tv.channel.url !== url) {
                return
            }
            tv.player.source = tv.sourceFor(url)
            tv.player.play()
        }
    }
    // Foutmelding van de speler: 403 eerst nog een keer proberen, dan via de doorgifte met een
    // VLC-User-Agent; daarna een begrijpelijke melding in plaats van technische tekst
    function handleError(msg) {
        if (replayMode) {
            replayFailed(msg)
            return
        }
        if (ttxUrl !== "") {
            // De doorgifte met 888 hapert: gewoon rechtstreeks verder
            console.warn("Teletext: player error, back to direct")
            if (quietTtx) no888[channel.url] = true
            resetQuiet()
            stopTeletext()
            startPlayback(800)
            return
        }
        if (tsMode) {
            console.warn("Timeshift: player error, back to live:", msg)
            toast(qsTr("Terug naar live"))
            goLive()
            return
        }
        errorRaw = msg
        const forbidden = /403|forbidden/i.test(msg)
        const timeout = /-138|-110|time-?out|timed out/i.test(msg)
        if (forbidden && attempt === 0) {
            attempt = 1
            errorText = ""
            startPlayback(2000)
            return
        }
        if (forbidden && attempt === 1 && !recorder.recording && recorder.available) {
            attempt = 2
            viaRelay = true
            errorText = ""
            startPlayback(500)
            return
        }
        if (tryReserve()) return
        // Niets lukte: weer de gekozen zender tonen, met de melding
        if (onReserve) channel = home
        stopRelay()
        retrying = false
        errorText = forbidden ? qsTr("Je aanbieder weigert deze zender (misschien kijkt er al iemand anders).")
                  : timeout ? qsTr("Zender reageert niet.")
                  : qsTr("Soms zendt een zender even niet uit, of is hij alleen in een ander land te zien.")
        showWayOut()
    }
    // --- 4.29: dezelfde zender bij een dienst die je hebt (iptvalternatives.cpp) ---
    property var alternatives: []
    function showWayOut() {
        // Kinderprofiel: geen diensten van buiten
        alternatives = profiles.kids || !home.url ? [] : iptv.alternativesForUrl(home.url).filter(a => webVideo.liveOn(a.service)).slice(0, 4)
        console.info("IPTV: alternatives", alternatives.map(a => a.service + (a.direct ? " (channel)" : "")).join(", ") || "none")
        // Meteen een uitweg aanbieden: de eerste dienst, of anders "Volgende zender", krijgt de focus
        if (!playing) return
        const first = altRow.children.length > 0 && alternatives.length > 0 ? altButtons.itemAt(0) : null
        if (first) first.forceActiveFocus()
        else errorNext.forceActiveFocus()
    }
    // --- 4.27.1: reservezender: dezelfde zender op een ander adres (iptvreserve.cpp) ---
    property int stalls: 0
    property bool showConnection: false        // 4.30: verbindingsinfo in beeld (Menu, of V); blijft aan bij zappen
    readonly property alias connection: connectionInfo   // test
    function resetWatch() {
        steadySeconds = 0
        stuckSeconds = 0
        lastPosition = -1
    }
    function reserveNext(skip) {
        return iptv.reserveFor(home.url, skip, parental.enabled && !parental.unlocked)
    }
    // true = we proberen een ander adres. Hooguit vier keer achter elkaar; loopt een zender een minuut goed,
    // dan mag alles daarna weer.
    function tryReserve(reason) {
        if (!playing || !settingsMenus.reserveOn || replayMode || tsMode) return false
        if (recorder.recording && recorder.url === channel.url) return false
        const skip = steadySeconds >= 60 ? [channel.url] : tried.concat([channel.url])
        if (skip.length > 4) return false
        const next = reserveNext(skip)
        if (!next.url) return false
        tried = skip
        stopTeletext()
        player.stop()
        player.source = ""
        stopRelay()
        attempt = 0
        viaRelay = false
        errorText = ""
        // Naam, logo en nummer blijven die van de gekozen zender; de gids ook (playingRow)
        channel = next.url === home.url ? home
                : Object.assign({}, next, { name: home.name, logo: home.logo || next.logo, number: home.number, favorite: home.favorite })
        console.info("Reserve:", home.name, "via", next.source, "attempt", tried.length)
        toast(next.url === home.url ? qsTr("Terug naar de gewone zender")
                                    : (reason || qsTr("Deze zender hapert")) + qsTr(": nu via ") + (next.source || next.name))
        startLive(500)
        return true
    }
    // Een grotere buffer heeft langer nodig om vol te lopen: dan ook langer wachten
    readonly property int stuckLimit: 15 + (bufferUrl !== "" ? playback.liveBufferSeconds - 3 : 0)
    // Beeld staat stil zonder foutmelding, of de aanbieder heeft de verbinding gesloten
    Timer {
        interval: 1000
        repeat: true
        running: tv.playing && !tv.tsMode && !tv.replayMode && !tv.retrying && !tv.ttxSearching && tv.errorText === ""
                 && tv.player !== null && tv.player.playbackState === MediaPlayer.PlayingState
        onTriggered: {
            if (tv.player.position !== tv.lastPosition) {
                tv.lastPosition = tv.player.position
                if (tv.stuckSeconds >= 2) console.info("IPTV: picture froze for", tv.stuckSeconds, "s")
                tv.stuckSeconds = 0
                tv.steadySeconds += 1
                if (tv.steadySeconds > 20) tv.stalls = 0
                // Hij doet het: onthouden, met hoe scherp het beeld echt is
                if (tv.steadySeconds === 5) iptv.noteWorking(tv.channel.url, playerLoader.item ? playerLoader.item.pictureHeight : 0)
                return
            }
            tv.stuckSeconds += 1
            if (tv.stuckSeconds >= tv.stuckLimit) {
                console.warn("IPTV: no picture for", tv.stuckLimit, "s", tv.channel.name)
                tv.stuckSeconds = 0
                if (tv.tryReserve()) return
                // Geen reservezender: nog een keer verbinden, en blijft het beeld dan stilstaan, de uitweg tonen
                tv.stalls += 1
                if (tv.stalls === 1) {
                    startPlayback(500)
                } else {
                    tv.stalls = 0
                    if (tv.onReserve) tv.channel = tv.home
                    tv.player.stop()
                    tv.stopRelay()
                    tv.errorRaw = ""
                    tv.errorText = qsTr("Zender reageert niet.")
                    tv.showWayOut()
                }
            }
        }
    }
    function liveEnded() {
        // Een film in een zenderlijst heeft een lengte en mag gewoon aflopen
        if (tsMode || replayMode || retrying || ttxUrl !== "" || !player || player.duration > 0) return
        console.warn("IPTV: channel closed the connection", channel.name)
        if (steadySeconds >= 60) startPlayback(1000)      // liep goed: eerst gewoon opnieuw verbinden
        else handleError("closed")
    }

    // Doorgifte met de User-Agent en koppen uit de lijst (streamoptions.cpp), of die van VLC na een weigering
    function stopRelay() {
        streamRelay.stop()
        relayUrl = ""
        relayFor = ""
    }
    function relaySource(url) {
        if (relayFor !== url || !streamRelay.running()) {
            relayUrl = streamRelay.start(url)
            relayFor = relayUrl !== "" ? url : ""
        }
        return relayUrl !== "" ? relayUrl : url      // geen ffmpeg: rechtstreeks proberen
    }
    Connections {
        target: streamRelay
        function onFailed(url, message) {
            if (!tv.playing || url !== tv.relayFor) return
            tv.stopRelay()
            if (tv.player) { tv.player.stop(); tv.player.source = "" }
            tv.attempt = 2
            tv.handleError(message)
        }
    }

    Timer {
        id: guideTestTimer
        interval: 6000
        onTriggered: {
            tv.openGuide(tv.playingRow)
            if (tv.autoGuideRecord) {
                tv.autoGuideRecord = false
                guideRecordTimer.start()
            }
        }
    }
    Timer {
        id: guideRecordTimer
        interval: 2000
        onTriggered: {
            guidePanel.toggleRecord(guidePanel.nowIndex)       // loopt nu: begint meteen
            guidePanel.toggleRecord(guidePanel.nowIndex + 3)   // later: gepland
        }
    }
    Timer {
        id: recordTestTimer
        property string mode: ""
        interval: 4000
        onTriggered: {
            const ch = iptv.channelAt(tv.playingRow)
            if (mode !== "panelonly") {
                recorder.start(ch.name, ch.url, 0)
            }
            if (mode === "recordpanel" || mode === "panelonly") {
                tv.openRecord(tv.playingRow)
            } else {
                recordStopTimer.start()
            }
        }
    }
    Timer { id: recordStopTimer; interval: 20000; onTriggered: recorder.stop() }

    // Wordt deze zender opgenomen, dan kijken we via de lokale doorgifte van de opname
    // (één verbinding met de aanbieder; veel abonnementen staan er maar één toe)
    function sourceFor(url) {
        if (replayMode) {
            // Wat uitloop is prettig: programma's beginnen en eindigen zelden precies op tijd
            const now = Date.now() / 1000
            const stop = replayProg.stopSecs > now ? replayProg.stopSecs : Math.min(now, replayProg.stopSecs + 300)
            const archive = iptv.replayUrl(url, replayBase, stop, replayVariant)
            return iptv.hasOptions(url) && archive ? relaySource(iptv.shareOptions(url, archive)) : archive
        }
        if (ttxRelay !== "" && ttxUrl === url) return ttxRelay
        if (!(recorder.recording && recorder.url === url)) {
            if (viaRelay || iptv.hasOptions(url)) return relaySource(url)
        } else {
            stopRelay()      // de opname heeft de verbinding
        }
        return recorder.recording && recorder.url === url && recorder.relayUrl !== ""
               ? recorder.relayUrl + "?overrun_nonfatal=1&fifo_size=1000000&timeout=15000000" : bufferedSource(url)
    }
    // Zelfde zender = zelfde adres: opnieuw verbinden hoeft geen nieuw adres, en een lopende zender blijft staan
    function bufferedSource(url) {
        if (!playback.liveBuffer) return url
        if (bufferFor !== url) {
            bufferUrl = liveBuffer.serve(url, playback.liveBufferSeconds)
            bufferFor = url
        }
        return bufferUrl !== "" ? bufferUrl : url
    }

    Connections {
        target: recorder
        function onStateChanged() {
            if (!tv.playing || !tv.player || !tv.channel.url || tv.tsMode || tv.replayMode) {
                return
            }
            if (recorder.recording && recorder.url === tv.channel.url && tv.ttxUrl !== "") {
                tv.stopTeletext()      // één verbinding: de opname gaat voor
                tv.resetQuiet()
            }
            const wanted = tv.sourceFor(tv.channel.url)
            if (String(tv.player.source) !== wanted) {
                console.info("IPTV switch source:", wanted.startsWith("udp://") ? "relay" : "direct")
                tv.player.stop()
                tv.player.source = wanted
                tv.player.play()
            }
        }
    }

    function openRecord(row) {
        if (row >= 0 && iptv.isWebChannel(row)) {
            return   // NPO en RTL lopen via hun eigen site: niet op te nemen
        }
        recordPanel.open(onReserve && row === playingRow ? channel : row >= 0 ? iptv.channelAt(row) : channel, playing ? playerView : grid)
    }

    function openGuide(row) {
        iptv.requestEpg(row)
        guidePanel.open(row, iptv.channelAt(row), playing ? playerView : grid)
    }

    // Volgende of vorige zender; NPO en RTL (eigen site) worden overgeslagen
    function rowFrom(row, delta) {
        for (let i = 0; i < iptv.count; ++i) {
            row = (row + delta + iptv.count) % iptv.count
            if (!iptv.isWebChannel(row)) return row
        }
        return -1
    }
    function zap(delta) {
        const row = rowFrom(playingRow, delta)
        if (row >= 0) play(row)
    }

    function stop() {
        startTimer.stop()
        zapBar.visible = false
        resetReplay()
        stopTeletext()
        retrying = false
        stopRelay()
        tsStartTimer.stop(); tsRetry.stop(); timeShift.stop()
        tsMode = false; tsPaused = false; tsPos = 0; tsFrame = ""
        displayMode.restore()
        if (player) {
            player.stop()
        }
        if (bufferFor !== "") {
            bufferFor = ""
            bufferUrl = ""
            liveBuffer.stop()
        }
        if (playing) {
            playing = false
            grid.currentIndex = Math.max(0, playingRow)
            grid.forceActiveFocus()
        }
    }

    readonly property bool infoShown: infoTimer.running
    function showInfo() {
        infoTimer.restart()
    }

    function toast(text) {
        message.text = text
        messageTimer.restart()
    }

    function toggleFavorite(row) {
        if (row < 0) {
            return
        }
        const name = iptv.channelAt(row).name
        iptv.toggleFavorite(row)
        toast(iptv.isFavorite(row) ? name + qsTr(" toegevoegd aan Favorieten") : name + qsTr(" uit Favorieten gehaald"))
    }

    Keys.onEscapePressed: close()
    Keys.onBackPressed: close()

    Connections {
        target: iptv
        function onCountChanged() {
            if (tv.autoPlay && iptv.count > 0 && !tv.playing) {
                tv.autoPlay = false
                tv.play(0)
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#14213a" }
            GradientStop { position: 1.0; color: "#0b0c0f" }
        }
    }

    // =====================================================================
    // Zenderoverzicht
    // =====================================================================
    Item {
        anchors.fill: parent
        visible: !tv.playing

        Rectangle {
            id: sidebar
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            width: tv.unit * 32
            color: "#a00b0c0f"

            Text {
                textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                id: title
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.margins: tv.unit * 4
                color: "white"
                font.pixelSize: (tv.unit * 3.6) * appModel.fontScale
                font.weight: Font.DemiBold
                text: qsTr("Live tv")
            }

            // Zoeken
            Rectangle {
                id: searchBox
                anchors.top: title.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.topMargin: tv.unit * 3
                anchors.leftMargin: tv.unit * 2
                anchors.rightMargin: tv.unit * 2
                height: tv.unit * 6
                radius: height / 2
                color: "#0f1115"
                border.width: searchField.activeFocus ? 3 : 1
                border.color: searchField.activeFocus ? "#e8eaed" : "#33ffffff"
                Text {
                    textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                    id: searchIcon
                    anchors.left: parent.left
                    anchors.leftMargin: tv.unit * 2
                    anchors.verticalCenter: parent.verticalCenter
                    color: "#9a9ea6"
                    font.family: "Segoe MDL2 Assets"
                    font.pixelSize: tv.unit * 2.2
                    text: ""
                }
                TextInput {
                    id: searchField
                    anchors.left: searchIcon.right
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: tv.unit * 1.5
                    anchors.rightMargin: tv.unit * 2
                    color: "white"
                    font.pixelSize: (tv.unit * 2.3) * appModel.fontScale
                    clip: true
                    selectByMouse: true
                    onTextChanged: searchTimer.restart()
                    Keys.onDownPressed: groupList.forceActiveFocus()
                    Keys.onReturnPressed: grid.forceActiveFocus()
                    Keys.onEnterPressed: grid.forceActiveFocus()
                    Keys.onRightPressed: (event) => {
                        if (cursorPosition === text.length) {
                            grid.forceActiveFocus()
                        } else {
                            event.accepted = false
                        }
                    }
                    Text {
                        textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                        anchors.fill: parent
                        verticalAlignment: Text.AlignVCenter
                        visible: searchField.text === "" && !searchField.activeFocus
                        color: "#a8acb3"
                        font.pixelSize: (tv.unit * 2.3) * appModel.fontScale
                        text: qsTr("Zender zoeken")
                    }
                }
                Timer {
                    id: searchTimer
                    interval: 300
                    onTriggered: iptv.search = searchField.text
                }
            }

            // Groepen
            ListView {
                id: groupList
                anchors.top: searchBox.bottom
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.topMargin: tv.unit * 2
                anchors.bottomMargin: tv.unit * 3
                anchors.leftMargin: tv.unit * 2
                anchors.rightMargin: tv.unit * 2
                clip: true
                keyNavigationEnabled: true
                highlightMoveDuration: 120
                model: iptv.groups

                delegate: Rectangle {
                    id: groupRow
                    required property int index
                    required property string modelData
                    readonly property bool focused: groupList.activeFocus && groupList.currentIndex === index
                    readonly property bool chosen: iptv.search === "" && iptv.group === modelData
                    width: groupList.width
                    height: tv.unit * 5.6
                    radius: height / 2
                    color: focused ? "#e8eaed" : chosen ? "#2a2d33" : "transparent"
                    Text {
                        textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: tv.unit * 2.2
                        anchors.rightMargin: tv.unit * 1.5
                        elide: Text.ElideRight
                        color: groupRow.focused ? "#111318" : "white"
                        font.pixelSize: (tv.unit * 2.3) * appModel.fontScale
                        font.weight: groupRow.chosen ? Font.DemiBold : Font.Normal
                        text: (groupRow.index === 0 ? "★  " : "") + qsTr(groupRow.modelData)
                    }
                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onClicked: (mouse) => {
                            groupList.currentIndex = groupRow.index
                            if (mouse.button === Qt.RightButton) tv.openGroupMenu(groupRow.index)
                            else groupList.choose(groupRow.index)
                        }
                    }
                }

                function choose(index) {
                    searchField.text = ""
                    iptv.search = ""
                    iptv.group = model[index]
                    grid.currentIndex = 0
                    grid.forceActiveFocus()
                }

                Keys.onReturnPressed: choose(currentIndex)
                Keys.onEnterPressed: choose(currentIndex)
                Keys.onRightPressed: choose(currentIndex)
                Keys.onMenuPressed: tv.openGroupMenu(currentIndex)
                Keys.onUpPressed: (event) => {
                    if (currentIndex === 0) {
                        searchField.forceActiveFocus()
                    } else {
                        event.accepted = false
                    }
                }
            }
        }

        // Knoppen rechtsboven
        Row {
            id: buttons
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: tv.unit * 3
            spacing: tv.unit * 1.2
            FocusButton {
                id: vodButton
                unit: tv.unit
                visible: vod.available && !profiles.kids
                text: qsTr("Films & Series")
                onClicked: tv.vodRequested(vodButton)
                KeyNavigation.right: gridButton
                KeyNavigation.down: grid
            }
            FocusButton {
                id: gridButton
                unit: tv.unit
                text: qsTr("Gids")
                onClicked: tv.openGrid()
                KeyNavigation.left: vodButton.visible ? vodButton : null
                KeyNavigation.right: recordingsButton
                KeyNavigation.down: grid
            }
            FocusButton {
                id: recordingsButton
                unit: tv.unit
                text: recorder.recording ? qsTr("●  Opnames") : qsTr("Opnames")
                onClicked: recordPanel.open(iptv.channelAt(Math.max(0, grid.currentIndex)), recordingsButton)
                KeyNavigation.left: gridButton
                KeyNavigation.right: manageButton
                KeyNavigation.down: grid
            }
            FocusButton {
                id: manageButton
                unit: tv.unit
                text: qsTr("Zenders beheren")
                onClicked: tv.openManageMenu()
                KeyNavigation.left: recordingsButton
                KeyNavigation.right: backButton
                KeyNavigation.down: grid
            }
            FocusButton {
                id: backButton
                unit: tv.unit
                text: qsTr("Terug")
                onClicked: tv.close()
                KeyNavigation.left: manageButton
                KeyNavigation.down: grid
            }
        }

        Text {
            textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
            id: heading
            anchors.left: sidebar.right
            anchors.leftMargin: tv.unit * 4
            anchors.verticalCenter: buttons.verticalCenter
            width: buttons.x - x - tv.unit * 2
            elide: Text.ElideRight
            color: "white"
            font.pixelSize: (tv.unit * 3.4) * appModel.fontScale
            font.weight: Font.DemiBold
            text: iptv.search !== "" ? qsTr("Zoeken: ") + iptv.search : qsTr(iptv.group)
        }
        Text {
            textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
            id: statusLine
            anchors.left: heading.left
            anchors.top: heading.bottom
            anchors.topMargin: tv.unit * 0.6
            width: parent.width - x - tv.unit * 3
            elide: Text.ElideRight
            color: "#9fb4d0"
            font.pixelSize: (tv.unit * 2) * appModel.fontScale
            text: (channelTest.running ? qsTr("Zenders testen: %1 van %2").arg(channelTest.done).arg(channelTest.total) + "  ·  " : "")
                  + iptv.status + (iptv.count > 0 ? "  ·  " + iptv.count + qsTr(" zenders") : "")
                  + (gamepad.connectedCount > 0 ? qsTr("  ·  Ⓧ favoriet  ·  Ⓨ tv-gids  ·  RB opnemen") : qsTr("  ·  F2: favoriet  ·  Menu of rechtermuisknop: meer  ·  I: tv-gids  ·  G: gids alle zenders  ·  R: opnemen"))
        }

        GridView {
            id: grid
            readonly property real pad: tv.unit * 2
            readonly property int columns: Math.max(3, Math.round(width / (tv.unit * 38)))
            anchors.top: statusLine.bottom
            anchors.bottom: parent.bottom
            anchors.left: sidebar.right
            anchors.right: parent.right
            anchors.topMargin: tv.unit * 2
            anchors.leftMargin: tv.unit * 1.5
            anchors.rightMargin: tv.unit * 1.5
            leftMargin: pad
            rightMargin: pad
            topMargin: pad
            bottomMargin: pad
            cellWidth: Math.floor((width - pad * 2) / columns)
            cellHeight: Math.floor(cellWidth * 0.42)
            clip: true
            focus: true
            keyNavigationEnabled: true
            highlightMoveDuration: 120
            model: iptv

            delegate: BannerTile {
                required property string quality
                required property bool dead
                // Tijdens het verplaatsen duidelijk laten zien welke zender je vasthoudt
                opacity: tv.movingRow >= 0 && tv.movingRow !== index ? 0.45 : 1
                tag: tv.movingRow === index ? "◀  ▶" : dead ? qsTr("Werkt niet") : quality
                tagWarning: dead
                width: grid.cellWidth
                height: grid.cellHeight
                selected: grid.activeFocus && grid.currentIndex === index
                onActivated: {
                    if (tv.movingRow >= 0) {
                        tv.endMove()
                        return
                    }
                    grid.currentIndex = index
                    tv.play(index)
                }
                onHovered: {
                    if (!sources.visible && tv.movingRow < 0) {
                        grid.currentIndex = index
                        grid.forceActiveFocus()
                    }
                }
                onMenuRequested: {
                    grid.currentIndex = index
                    tv.openChannelMenu(index)
                }
            }

            onActiveFocusChanged: if (!activeFocus) tv.endMove()
            Keys.priority: Keys.BeforeItem
            Keys.onShortcutOverride: (event) => event.accepted = tv.movingRow >= 0 && event.key === Qt.Key_Escape
            Keys.onReturnPressed: if (tv.movingRow >= 0) tv.endMove(); else if (!tv.commitNumber()) tv.play(currentIndex)
            Keys.onEnterPressed: if (tv.movingRow >= 0) tv.endMove(); else if (!tv.commitNumber()) tv.play(currentIndex)
            Keys.onMenuPressed: tv.openChannelMenu(currentIndex)
            Keys.onEscapePressed: (event) => { if (tv.movingRow >= 0) tv.endMove(); else event.accepted = false }
            Keys.onBackPressed: (event) => { if (tv.movingRow >= 0) tv.endMove(); else event.accepted = false }
            Keys.onRightPressed: (event) => { if (tv.movingRow >= 0) tv.moveChannel(1); else event.accepted = false }
            Keys.onDownPressed: (event) => { if (tv.movingRow >= 0) tv.moveChannel(columns); else event.accepted = false }
            Keys.onPressed: (event) => {
                if (event.text.length === 1 && event.text >= "0" && event.text <= "9") {
                    tv.digit(event.text)
                    event.accepted = true
                } else if (event.key === Qt.Key_F2) {
                    tv.toggleFavorite(currentIndex)
                    event.accepted = true
                } else if (event.key === Qt.Key_I) {
                    tv.openGuide(currentIndex)
                    event.accepted = true
                } else if (event.key === Qt.Key_G) {
                    tv.openGrid()
                    event.accepted = true
                } else if (event.key === Qt.Key_R) {
                    tv.openRecord(currentIndex)
                    event.accepted = true
                }
            }
            Keys.onLeftPressed: (event) => {
                if (tv.movingRow >= 0) {
                    tv.moveChannel(-1)
                } else if (currentIndex % columns === 0) {
                    groupList.forceActiveFocus()
                } else {
                    event.accepted = false
                }
            }
            Keys.onUpPressed: (event) => {
                if (tv.movingRow >= 0) {
                    tv.moveChannel(-columns)
                } else if (currentIndex < columns) {
                    gridButton.forceActiveFocus()
                } else {
                    event.accepted = false
                }
            }

            Text {
                textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                anchors.centerIn: parent
                width: parent.width * 0.8
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                visible: iptv.count === 0
                color: "#9fb4d0"
                font.pixelSize: (tv.unit * 2.6) * appModel.fontScale
                text: iptv.busy ? qsTr("Zenders laden…")
                      : iptv.sources.length === 0 ? qsTr("Nog geen bron: kies Zenders beheren → Bronnen om een M3U-lijst of Xtream-account toe te voegen")
                      : iptv.search !== "" ? qsTr("Geen zender gevonden")
                      : iptv.group === "Favorieten" ? qsTr("Nog geen favorieten: druk F2 of X op een zender")
                      : qsTr("Geen zenders in deze groep")
            }
        }
    }

    // =====================================================================
    // Speler
    // =====================================================================
    FocusScope {
        id: playerView
        anchors.fill: parent
        visible: tv.playing

        Rectangle {
            anchors.fill: parent
            color: "black"
        }

        Loader {
            id: playerLoader
            anchors.fill: parent
            active: tv.playing
            sourceComponent: Item {
                property alias mediaPlayer: mediaPlayer
                readonly property int pictureHeight: video.sourceRect.height
                readonly property var sink: video.videoSink
                MediaPlayer {
                    id: mediaPlayer
                    audioOutput: AudioOutput { volume: loudness.gain }
                    videoOutput: video
                    onErrorOccurred: (error, errorString) => {
                        console.warn("IPTV play error:", errorString, tv.channel.url, "attempt", tv.attempt)
                        tv.handleError(errorString)
                    }
                    onTracksChanged: tv.applyTracks()
                    onMediaStatusChanged: {
                        if (mediaStatus === MediaPlayer.EndOfMedia && !tv.replayMode) Qt.callLater(tv.liveEnded)
                        if (mediaStatus === MediaPlayer.EndOfMedia && tv.replayMode && !replaySeekTimer.running) {
                            // Meteen klaar = de aanbieder heeft hier niets (meer) van
                            if (tv.replayPos - tv.replayBase < 5) {
                                tv.replayFailed("empty")
                            } else {
                                tv.goLive()
                                tv.toast(qsTr("Einde van de uitzending; terug naar live"))
                            }
                            return
                        }
                        if (mediaStatus === MediaPlayer.BufferedMedia) {
                            console.info("IPTV playing:", tv.channel.name, tv.replayMode ? "(replay)" : String(source).startsWith("udp://") ? "(relay)" : "")
                            tv.applyTracks()
                            // 4.24: beeldfrequentie van het scherm laten passen (Instellingen → Geluid en apparaten)
                            if (displayMode.enabled()) {
                                const fps = Number(metaData.value(MediaMetaData.VideoFrameRate) || 0)
                                if (fps > 0) displayMode.match(fps)
                            }
                        }
                    }
                }
                // 4.26: harde reclame zachter
                LoudnessMeter { id: loudness; player: mediaPlayer; active: playback.loudness }
                VideoOutput {
                    id: video
                    anchors.fill: parent
                    fillMode: VideoOutput.PreserveAspectFit
                }
            }
        }

        // Laden / fout
        Column {
            anchors.centerIn: parent
            spacing: tv.unit * 1.5
            visible: tv.errorText !== "" || tv.retrying || (tv.player !== null && (tv.player.mediaStatus === MediaPlayer.LoadingMedia
                     || tv.player.mediaStatus === MediaPlayer.StalledMedia
                     || (tv.player.mediaStatus === MediaPlayer.BufferingMedia && !tv.player.hasVideo)))
            Text {
                textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                anchors.horizontalCenter: parent.horizontalCenter
                color: "white"
                font.pixelSize: (tv.unit * 3.4) * appModel.fontScale
                font.weight: Font.DemiBold
                text: tv.errorText !== "" ? qsTr("Deze zender is nu niet te zien") : tv.ttxSearching ? qsTr("888 zoeken…") : qsTr("Laden…")
            }
            Text {
                textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(implicitWidth, tv.width * 0.7)
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                visible: tv.errorText !== ""
                color: "#d5d8dc"
                font.pixelSize: (tv.unit * 2.4) * appModel.fontScale
                text: tv.errorText
            }
            Row {
                id: altRow
                anchors.horizontalCenter: parent.horizontalCenter
                visible: tv.errorText !== "" && tv.alternatives.length > 0
                spacing: tv.unit * 1.5
                Repeater {
                    id: altButtons
                    model: tv.alternatives
                    FocusButton {
                        required property var modelData
                        required property int index
                        unit: tv.unit
                        text: modelData.direct ? qsTr("Kijk via %1").arg(modelData.service) : qsTr("Open %1").arg(modelData.service)
                        onClicked: root.openLiveService(modelData, tv.home.name)
                        Keys.onLeftPressed: { const b = altButtons.itemAt(index - 1); if (b) b.forceActiveFocus() }
                        Keys.onRightPressed: { const b = altButtons.itemAt(index + 1); if (b) b.forceActiveFocus() }
                        KeyNavigation.down: errorNext
                    }
                }
            }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: tv.errorText !== ""
                spacing: tv.unit * 1.5
                FocusButton {
                    id: errorNext
                    unit: tv.unit
                    text: qsTr("Volgende zender")
                    onClicked: tv.zap(1)
                    KeyNavigation.right: errorExternal
                    Keys.onUpPressed: (event) => { const b = altButtons.itemAt(0); if (b) b.forceActiveFocus(); else event.accepted = false }
                }
                FocusButton {
                    id: errorExternal
                    unit: tv.unit
                    text: qsTr("Probeer in andere speler")
                    onClicked: if (iptv.openExternal(tv.playingRow)) tv.stop()
                    KeyNavigation.left: errorNext
                }
            }
            Text {
                textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                anchors.horizontalCenter: parent.horizontalCenter
                visible: tv.errorText !== "" && tv.errorRaw !== ""
                color: "#a8acb3"
                font.pixelSize: (tv.unit * 1.7) * appModel.fontScale
                text: qsTr("Technische melding: ") + tv.errorRaw
            }
        }

        // 4.24: stilstaand beeld tijdens de pauze (de speler laat de zender dan los)
        Image {
            anchors.fill: parent
            visible: tv.tsMode && tv.tsFrame !== "" && (tv.tsPaused || !tv.player || tv.player.mediaStatus !== MediaPlayer.BufferedMedia)
            source: tv.tsFrame
            fillMode: Image.PreserveAspectFit
            cache: false
        }
        // 4.30: hapert het, en ligt dat aan de aanbieder?
        ConnectionInfo {
            id: connectionInfo
            unit: tv.unit
            visible: tv.showConnection && tv.playing && tv.errorText === "" && !tv.retrying
            player: tv.player
            sink: playerLoader.item ? playerLoader.item.sink : null
            buffered: tv.bufferFor !== "" && tv.bufferUrl !== "" && !tv.tsMode && !tv.replayMode && tv.player !== null && String(tv.player.source) === tv.bufferUrl
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.margins: tv.unit * 3
            z: 5
        }

        // 4.24: pauze / achter op live
        Rectangle {
            visible: tv.tsMode
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: tv.unit * 3
            z: 5
            width: tsRow.implicitWidth + tv.unit * 4
            height: tv.unit * 6
            radius: height / 2
            color: "#d0000000"
            Row {
                id: tsRow
                anchors.centerIn: parent
                spacing: tv.unit * 1.5
                Text {
                    textFormat: Text.PlainText
                    anchors.verticalCenter: parent.verticalCenter
                    color: "white"
                    font.pixelSize: (tv.unit * 3) * appModel.fontScale
                    text: tv.tsPaused ? "⏸" : "▶"
                }
                Text {
                    textFormat: Text.PlainText
                    anchors.verticalCenter: parent.verticalCenter
                    color: "white"
                    font.pixelSize: (tv.unit * 2.4) * appModel.fontScale
                    text: (tv.tsPaused ? qsTr("Gepauzeerd") + "  ·  " : "")
                          + (tv.tsBehind >= 1 ? qsTr("%1 achter live").arg(tv.fmtBehind(tv.tsBehind)) : qsTr("Bufferen…"))
                }
                Text {
                    textFormat: Text.PlainText
                    anchors.verticalCenter: parent.verticalCenter
                    color: "#b0b4bb"
                    font.pixelSize: (tv.unit * 2) * appModel.fontScale
                    text: qsTr("← 10 s terug   → 30 s vooruit   End = live")
                }
            }
        }

        // 4.25: terugkijken: wat, waar in de uitzending, en de toetsen
        Rectangle {
            visible: tv.replayMode
            opacity: infoTimer.running || tv.pinInfo || tv.replayPaused || replaySeekTimer.running ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 250 } }
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: tv.unit * 3
            z: 5
            width: replayColumn.width + tv.unit * 4
            height: replayColumn.height + tv.unit * 3
            radius: tv.unit * 1.5
            color: "#d0000000"
            Column {
                id: replayColumn
                anchors.centerIn: parent
                width: tv.unit * 62
                spacing: tv.unit
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    elide: Text.ElideRight
                    color: "white"
                    font.pixelSize: (tv.unit * 2.6) * appModel.fontScale
                    font.weight: Font.DemiBold
                    text: (tv.replayPaused ? "⏸  " : "⏮  ") + (tv.replayProg.title || "")
                }
                Rectangle {
                    width: parent.width
                    height: tv.unit * 0.7
                    radius: height / 2
                    color: "#40ffffff"
                    Rectangle {
                        width: parent.width * Math.max(0, Math.min(1, (tv.replayPos - tv.replayProg.startSecs) / Math.max(1, tv.replayProg.stopSecs - tv.replayProg.startSecs) || 0))
                        height: parent.height
                        radius: height / 2
                        color: "#ffb74d"
                    }
                }
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    elide: Text.ElideRight
                    color: "#d5d8dc"
                    font.pixelSize: (tv.unit * 2) * appModel.fontScale
                    text: tv.clock(tv.replayPos) + "   (" + tv.clock(tv.replayProg.startSecs || 0) + " – " + tv.clock(tv.replayProg.stopSecs || 0) + ")   "
                          + qsTr("← → 1 minuut   End = live")
                }
            }
        }

        // 4.25: teletekst-ondertitels (888); TeletextDecoder levert veilige opmaak (kleur en regeleinden)
        Rectangle {
            visible: teletext.text !== "" && tv.ttxRelay !== "" && tv.ttxShown
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: tv.unit * 7
            z: 4
            width: ttxText.width + tv.unit * 3
            height: ttxText.height + tv.unit * 1.5
            radius: tv.unit * 0.6
            color: playback.subBackgroundValue
            Text {
                id: ttxText
                anchors.centerIn: parent
                width: Math.min(implicitWidth, tv.width * 0.85)
                textFormat: Text.StyledText
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                color: playback.subColorValue
                style: playback.subBackground === "none" ? Text.Outline : Text.Normal
                styleColor: "black"
                font.pixelSize: (tv.unit * 4.4 * playback.subScale) * appModel.fontScale
                font.weight: Font.Medium
                text: teletext.text
            }
        }

        // Zenderbalk onderaan, verschijnt bij wisselen of OK
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: tv.unit * 26
            opacity: infoTimer.running || tv.pinInfo || playerBar.visible || tv.errorText !== "" ? 1 : 0
            visible: opacity > 0 && !zapBar.visible
            Behavior on opacity { NumberAnimation { duration: 250 } }
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#000b0c0f" }
                GradientStop { position: 0.5; color: "#c00b0c0f" }
                GradientStop { position: 1.0; color: "#f00b0c0f" }
            }

            Row {
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                anchors.leftMargin: tv.unit * 5
                anchors.bottomMargin: tv.unit * 4
                spacing: tv.unit * 3

                Rectangle {
                    width: tv.unit * 12
                    height: tv.unit * 9
                    radius: tv.unit
                    color: "#22252b"
                    Image {
                        anchors.fill: parent
                        anchors.margins: tv.unit
                        source: iptv.logoSource(tv.channel.logo || "")
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        onStatusChanged: if (status === Image.Error) iptv.markLogoFailed(tv.channel.logo || "")
                    }
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: tv.unit * 0.6
                    width: tv.width - tv.unit * 25
                    Text {
                        textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                        color: "white"
                        font.pixelSize: (tv.unit * 4) * appModel.fontScale
                        font.weight: Font.DemiBold
                        readonly property string quality: (iptv.manageRevision, iptv.qualityOf(tv.channel.url || ""))
                        text: (tv.channel.number || "") + "   " + (tv.channel.name || "") + (quality !== "" ? "   ·   " + quality : "")
                    }
                    // Gids: nu en straks
                    Row {
                        spacing: tv.unit * 1.5
                        visible: !!tv.nowNext.nowTitle
                        Text {
                            textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                            color: "#ffb74d"
                            font.pixelSize: (tv.unit * 2.4) * appModel.fontScale
                            font.weight: Font.DemiBold
                            text: qsTr("NU")
                        }
                        Text {
                            textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                            color: "white"
                            font.pixelSize: (tv.unit * 2.6) * appModel.fontScale
                            text: (tv.nowNext.nowTime || "") + "   " + (tv.nowNext.nowTitle || "")
                            elide: Text.ElideRight
                            width: Math.min(implicitWidth, tv.width * 0.6)
                        }
                    }
                    Rectangle {
                        visible: !!tv.nowNext.nowTitle
                        width: tv.unit * 40
                        height: tv.unit * 0.5
                        radius: height / 2
                        color: "#40ffffff"
                        Rectangle {
                            width: parent.width * Math.max(0, Math.min(1, tv.nowNext.nowProgress || 0))
                            height: parent.height
                            radius: height / 2
                            color: "#ffb74d"
                        }
                    }
                    Text {
                        textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                        visible: !!tv.nowNext.nextTitle
                        color: "#b0b4bb"
                        font.pixelSize: (tv.unit * 2.2) * appModel.fontScale
                        elide: Text.ElideRight
                        width: Math.min(implicitWidth, tv.width * 0.6)
                        text: qsTr("Straks  ") + (tv.nowNext.nextTime || "") + "   " + (tv.nowNext.nextTitle || "")
                    }
                    Text {
                        textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                        visible: !tv.nowNext.nowTitle && !tv.nowNext.nextTitle
                        color: "#a8acb3"
                        font.pixelSize: (tv.unit * 2.2) * appModel.fontScale
                        text: iptv.epgStatus === qsTr("Gids laden…") ? qsTr("Gids laden…") : qsTr("Geen gidsinformatie voor deze zender")
                    }
                    Item { visible: playerBar.visible; width: 1; height: playerBar.height + tv.unit * 0.6 }   // plek voor de knoppen
                    HintBar {
                        visible: !playerBar.visible
                        unit: tv.unit * 0.85
                        items: [
                            { pad: "✛", key: "↑ ↓", label: qsTr("Zapbalk") },
                            { pad: "A", key: qsTr("Enter"), label: qsTr("Knoppen") },
                            { pad: "☰", key: qsTr("Menu"), label: qsTr("888, taal, meer") },
                            { pad: "B", key: qsTr("Esc"), label: qsTr("Terug") }
                        ].filter(it => it.label !== "")
                    }
                }
            }
        }
        Timer { id: infoTimer; interval: settingsMenus.infoSeconds * 1000 }

        Keys.onEscapePressed: tv.stop()
        Keys.onBackPressed: tv.stop()
        Keys.onUpPressed: zapBar.open(tv.playingRow, -1)
        Keys.onDownPressed: zapBar.open(tv.playingRow, 1)
        Keys.onLeftPressed: tv.tsMode || tv.replayMode ? tv.seek(-10) : tv.showInfo()
        Keys.onRightPressed: tv.tsMode || tv.replayMode ? tv.seek(30) : tv.showInfo()
        Keys.onReturnPressed: if (!tv.commitNumber()) tv.openBar()
        Keys.onEnterPressed: if (!tv.commitNumber()) tv.openBar()
        Keys.onMenuPressed: tv.openPlayerMenu()
        Keys.onPressed: (event) => {
            if (event.text.length === 1 && event.text >= "0" && event.text <= "9") {
                tv.digit(event.text)
                event.accepted = true
            } else if (event.key === Qt.Key_F2) {
                tv.toggleFavorite(tv.playingRow)
                event.accepted = true
            } else if (event.key === Qt.Key_PageUp || event.key === Qt.Key_ChannelUp) {
                tv.zap(-1)
                event.accepted = true
            } else if (event.key === Qt.Key_PageDown || event.key === Qt.Key_ChannelDown) {
                tv.zap(1)
                event.accepted = true
            } else if (event.key === Qt.Key_MediaNext || event.key === Qt.Key_MediaPrevious) {
                // Mediatoetsen van een afstandsbediening: zappen
                tv.zap(event.key === Qt.Key_MediaNext ? 1 : -1)
                event.accepted = true
            } else if (event.key === Qt.Key_MediaStop) {
                tv.stop()
                event.accepted = true
            } else if (event.key === Qt.Key_MediaTogglePlayPause || event.key === Qt.Key_MediaPlay || event.key === Qt.Key_MediaPause || event.key === Qt.Key_Space) {
                // 4.24: pauzeren = bufferen; daarna verder kijken met achterstand op live
                const isPaused = tv.replayMode ? tv.replayPaused : tv.tsMode ? tv.tsPaused : (tv.player !== null && tv.player.playbackState !== MediaPlayer.PlayingState)
                if (event.key === Qt.Key_MediaPlay ? isPaused : event.key === Qt.Key_MediaPause ? !isPaused : true) tv.togglePause()
                event.accepted = true
            } else if (event.key === Qt.Key_AudioRewind) {
                tv.seek(-10)
                event.accepted = true
            } else if (event.key === Qt.Key_AudioForward) {
                tv.seek(30)
                event.accepted = true
            } else if (event.key === Qt.Key_End && (tv.tsMode || tv.replayMode)) {
                tv.goLive()
                tv.toast(qsTr("Live"))
                event.accepted = true
            } else if (event.key === Qt.Key_V) {
                tv.showConnection = !tv.showConnection
                event.accepted = true
            } else if (event.key === Qt.Key_T) {
                tv.teletextRequested(playerView)
                event.accepted = true
            } else if (event.key === Qt.Key_B) {
                tv.replayFromStart()
                event.accepted = true
            } else if (event.key === Qt.Key_Backspace) {
                tv.previousChannel()
                event.accepted = true
            } else if (event.key === Qt.Key_G) {
                tv.openGrid()
                event.accepted = true
            } else if (event.key === Qt.Key_I) {
                tv.openGuide(tv.playingRow)
                event.accepted = true
            } else if (event.key === Qt.Key_R) {
                tv.openRecord(tv.playingRow)
                event.accepted = true
            } else if (event.key === Qt.Key_E) {
                if (iptv.openExternal(tv.playingRow)) {
                    tv.stop()
                }
                event.accepted = true
            }
        }

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            onPositionChanged: tv.showInfo()
            onClicked: tv.openBar()
            onDoubleClicked: tv.stop()
        }
    }

    // --- Korte melding ---
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: tv.unit * 4
        width: message.implicitWidth + tv.unit * 6
        height: tv.unit * 7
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
            font.pixelSize: (tv.unit * 2.6) * appModel.fontScale
        }
    }
    Timer { id: messageTimer; interval: 2500 }

    // Elke minuut "nu" bijwerken
    Timer {
        id: epgClock
        property int tick: 0
        interval: 60000
        repeat: true
        running: tv.visible
        onTriggered: tick++
    }

    EpgPanel {
        id: guidePanel
        unit: tv.unit
        onReplayRequested: (row, programme) => tv.startReplay(row, programme)
        onWatchRequested: (row) => { if (tv.playing && row === tv.playingRow && !tv.replayMode) tv.showInfo(); else tv.play(row) }
    }

    ZapBar {
        id: zapBar
        rowFrom: tv.rowFrom
        returnFocusTo: playerView
        onChosen: (row) => { if (tv.playing && row !== tv.playingRow) tv.play(row) }
        onNotify: (text) => tv.toast(text)
        onNumberTyped: (digit) => tv.digit(digit)
    }

    // OK tijdens het kijken: knoppen onder de infobalk
    function openBar() {
        if (!playing || errorText !== "" || !player) return
        playerBar.open()
    }
    readonly property alias bar: playerBar         // test
    PlayerBar {
        id: playerBar
        tv: tv
        unit: tv.unit
        anchors.left: parent.left
        anchors.leftMargin: tv.unit * 20
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: tv.unit * 4
        z: 45
        returnFocusTo: playerView
        onDigitTyped: (digit) => tv.digit(digit)
    }
    onPlayingChanged: if (!playing) playerBar.visible = false
    onErrorTextChanged: if (errorText !== "") playerBar.close()

    MenuOverlay {
        id: tvMenu
        z: 60
        onChosen: (action) => tv.handleMenu(action)
    }

    GuideGrid {
        id: guideGrid
        onWatchRequested: (row) => tv.play(row)
        onReplayRequested: (row, programme) => tv.startReplay(row, programme)
    }

    RecordPanel {
        id: recordPanel
        unit: tv.unit
    }

    // Opname-indicator linksboven, zolang er opgenomen wordt, met stopknop (vierkantje)
    Rectangle {
        id: recIndicator
        visible: recorder.recording && tv.visible && !recordPanel.visible
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.margins: tv.unit * 3
        z: 30
        width: recRow.implicitWidth + tv.unit * 3
        height: tv.unit * 5.5
        radius: height / 2
        color: "#cc000000"
        Row {
            id: recRow
            anchors.centerIn: parent
            spacing: tv.unit
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: tv.unit * 1.6; height: width; radius: width / 2
                color: "#e53935"
                SequentialAnimation on opacity {
                    running: recorder.recording; loops: Animation.Infinite
                    NumberAnimation { to: 0.2; duration: 600 } NumberAnimation { to: 1; duration: 600 }
                }
            }
            Text {
                textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                id: recText
                color: "white"
                font.pixelSize: (tv.unit * 2.3) * appModel.fontScale
                text: qsTr("REC  ") + recorder.channel + "  " + recordPanel.fmtTime(recorder.elapsedSeconds)
            }
            // Stopknop: wit vierkantje; muis erop = "Opname stoppen"
            Rectangle {
                id: stopButton
                anchors.verticalCenter: parent.verticalCenter
                width: tv.unit * 3.6; height: width; radius: tv.unit * 0.6
                color: stopMouse.containsMouse ? "#e53935" : "#33ffffff"
                Rectangle {
                    anchors.centerIn: parent
                    width: parent.width * 0.42; height: width; radius: tv.unit * 0.2
                    color: "white"
                }
                MouseArea {
                    id: stopMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: { recorder.stop(); console.info("Recording stopped via stop button") }
                }
            }
        }
        // Uitleg bij de muis
        Rectangle {
            visible: stopMouse.containsMouse
            anchors.top: parent.bottom
            anchors.topMargin: tv.unit * 0.8
            anchors.right: parent.right
            width: tipText.implicitWidth + tv.unit * 2
            height: tv.unit * 4
            radius: tv.unit * 0.8
            color: "#ee16181d"
            Text {
                textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                id: tipText
                anchors.centerIn: parent
                text: qsTr("Opname stoppen")
                color: "white"
                font.pixelSize: (tv.unit * 2) * appModel.fontScale
            }
        }
    }

    // Getypt zendernummer, groot rechtsboven
    Rectangle {
        visible: tv.numberEntry !== "" && tv.visible
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: tv.unit * 4
        z: 40
        width: Math.max(tv.unit * 14, numberText.implicitWidth + tv.unit * 4)
        height: tv.unit * 12
        radius: tv.unit * 1.5
        color: "#e016181d"
        Column {
            anchors.centerIn: parent
            Text {
                textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                id: numberText
                anchors.horizontalCenter: parent.horizontalCenter
                text: tv.numberEntry
                color: "white"
                font.pixelSize: tv.unit * 6
                font.weight: Font.Bold
            }
            Text {
                textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                anchors.horizontalCenter: parent.horizontalCenter
                text: iptv.nameForNumber(parseInt(tv.numberEntry) || 0) || "—"
                color: "#c9ccd1"
                font.pixelSize: tv.unit * 2 * appModel.fontScale
            }
        }
    }

    CategoryPanel {
        id: categoryPanel
        onClosed: grid.forceActiveFocus()
    }
    ChannelTestPanel {
        id: channelTestPanel
        onClosed: grid.forceActiveFocus()
    }
    ChannelEditor {
        id: channelEditor
        onNotify: (text) => tv.toast(text)
        // Na bewerken kan de zender in een andere categorie of op een andere plaats staan
        onEdited: (url) => { if (!tv.playing) { const row = iptv.rowOf(url); grid.currentIndex = row >= 0 ? row : Math.min(Math.max(0, grid.currentIndex), iptv.count - 1) } }
    }

    GuideCountries {
        id: guideCountries
        onClosed: (message) => { grid.forceActiveFocus(); if (message !== "") tv.toast(message) }
    }

    IptvSources {
        id: sources
        onClosed: grid.forceActiveFocus()
    }
}
