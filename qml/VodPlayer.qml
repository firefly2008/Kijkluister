// Speler voor films en afleveringen van de tv-aanbieder (4.27.1): pauze, spoelen, ondertitels, audiotaal,
// verder kijken en (bij series) vanzelf de volgende aflevering.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtMultimedia
import Kijkluister.Audio

FocusScope {
    id: vp

    property real unit: 10
    property var item: ({})
    property var episode: ({})         // leeg bij een film
    property bool isOpen: false
    property string errorText: ""
    property string nextLabel: ""      // volgende aflevering
    readonly property bool local: address.startsWith("file:")
    property string address: ""        // adres dat nu speelt; niet tonen of loggen
    property int attempt: 0
    property real startAt: 0           // hier beginnen (ms), 0 = vooraan
    property real target: -1           // spoelt hierheen (ms)
    readonly property MediaPlayer player: loader.item ? loader.item.mediaPlayer : null
    readonly property bool paused: player !== null && player.playbackState === MediaPlayer.PausedState
    readonly property real position: target >= 0 ? target : startAt > 0 ? startAt : player ? player.position : 0
    readonly property real duration: player ? player.duration : 0
    // 4.29: Nederlandse ondertitels van OpenSubtitles, als de titel ze zelf niet heeft
    readonly property string subKey: item.key ? item.key + (episode.id ? "/" + episode.id : "") : ""
    property var cues: []              // [{ from, to (ms), text }], leeg = niet in gebruik
    property int cueShift: 0           // ms later (+) of eerder (-)
    property bool subAsked: false      // al gezocht voor deze titel
    property string cueText: ""
    signal ended()                     // helemaal afgespeeld
    signal closed()

    anchors.fill: parent
    visible: isOpen

    function play(newItem, newEpisode, seconds) {
        item = newItem
        episode = newEpisode || {}
        // Gedownload? Dan zonder internet en zonder verbinding met de aanbieder
        address = downloads.localUrl(item, episode) || vod.streamUrl(item, episode)
        errorText = ""
        attempt = 0
        cues = []
        cueShift = 0
        cueText = ""
        subAsked = false
        quietWith = ""
        target = -1
        startAt = Math.max(0, seconds || 0) * 1000
        radioPlayer.stopPlayback()
        streamProxy.stop()
        isOpen = true
        keys.forceActiveFocus()
        console.info("Vod play", item.kind, episode.code || "", "from", Math.round(startAt / 1000))
        start(address)
        showBar()
    }
    function start(url) {
        if (!player) return
        player.stop()
        player.source = url
        player.play()
    }
    function savePlace() {
        if (player && startAt === 0 && duration > 0 && position > 5000) {
            vod.savePosition(item, episode, position / 1000, duration / 1000)
        }
    }
    function stop() {
        if (!isOpen) return
        savePlace()
        shutDown()
        closed()
    }
    function shutDown() {
        seekTimer.stop()
        retryTimer.stop()
        if (tracks.visible) tracks.visible = false
        if (player) {
            player.stop()
            player.source = ""
        }
        streamProxy.stop()
        displayMode.restore()
        cues = []
        cueText = ""
        isOpen = false
        address = ""
    }
    // Esc of Terug: eerst het menu dicht
    function back() {
        if (tracks.visible) tracks.back()
        else stop()
    }

    function togglePause() {
        if (!player || errorText !== "") return
        if (paused) player.play()
        else { player.pause(); savePlace() }
        showBar()
    }
    // Snel achter elkaar drukken telt op; pas daarna echt spoelen
    function seek(seconds) {
        if (!player || duration <= 0 || !player.seekable) {
            showBar()
            return
        }
        target = Math.max(0, Math.min(duration - 5000, position + seconds * 1000))
        startAt = 0
        seekTimer.restart()
        showBar()
    }
    Timer {
        id: seekTimer
        interval: 450
        onTriggered: {
            if (vp.player && vp.target >= 0) vp.player.position = vp.target
            vp.target = -1
        }
    }

    function failed(message) {
        const at = position
        console.warn("Vod: player error", message, "attempt", attempt)
        attempt += 1
        if (attempt === 1 && !local) {
            // Weigert de aanbieder deze speler? Dan met de User-Agent van VLC, via deze pc zelf (streamproxy.cpp)
            const local = streamProxy.serve(address)
            if (local !== "") {
                startAt = at > 5000 ? at : 0
                if (cues.length === 0) subAsked = false   // de sporen worden opnieuw geladen
                if (quietWith === "track") quietWith = ""
                retryTimer.url = local
                retryTimer.restart()
                return
            }
        }
        if (player) player.stop()
        errorText = /403|forbidden/i.test(message) ? qsTr("Je aanbieder weigert deze titel (misschien kijkt er al iemand anders).")
                                                  : qsTr("Deze titel kan nu niet worden afgespeeld.")
    }
    Timer { id: retryTimer; interval: 1200; property string url: ""; onTriggered: vp.start(url) }

    // --- Ondertitels van OpenSubtitles ---
    function isDutch(track) {
        return /^(dutch|nederlands|dut|nld|nl)\b/i.test(String(track.stringValue(MediaMetaData.Language) || ""))
    }
    // 4.33: is de titel niet Nederlands gesproken, dan gaat zijn eigen Nederlandse ondertiteling vanzelf aan.
    // Vanzelf zoeken: alleen zonder Nederlandse ondertitels of Nederlands geluid
    function autoSubtitles() {
        if (subAsked || !player) return
        subAsked = true
        const dutch = playback.dutchTrack(iptvScreen.trackNames(player.audioTracks), player.activeAudioTrack,
                                          iptvScreen.trackNames(player.subtitleTracks), player.activeSubtitleTrack)
        if (dutch >= 0) {
            player.activeSubtitleTrack = dutch
            console.info("Vod Dutch subtitles on, track", dutch)
            return
        }
        const has = list => { for (let i = 0; i < list.length; ++i) if (isDutch(list[i])) return true; return false }
        if (has(player.subtitleTracks) || has(player.audioTracks)) return
        const stored = subtitleFinder.storedOnline(subKey)
        if (stored !== "") useSubtitles(stored)
        else if (!item.adult && subtitleFinder.wantedOnline(subKey)) searchSubtitles()
    }
    // --- 4.33: geluid uit = ondertitels aan, en bij geluid weer zoals het was (Playback.quiet) ---
    property string quietWith: ""      // "track", "cues", "search" of "" = niets aangezet
    property int quietTrack: -1
    property int quietBefore: -1
    function applyQuiet() {
        if (!isOpen || !player) return
        if (!playback.quiet) {
            if (quietWith === "track" && player.activeSubtitleTrack === quietTrack) player.activeSubtitleTrack = quietBefore
            if (quietWith === "cues") {
                cues = []
                cueText = ""
            }
            if (quietWith !== "") console.info("Quiet: sound back, subtitles off")
            quietWith = ""
            return
        }
        if (!subAsked || quietWith !== "" || cues.length > 0) return
        const names = iptvScreen.trackNames(player.subtitleTracks)
        const track = playback.muteTrack(names, player.activeSubtitleTrack)
        const ready = player.activeSubtitleTrack >= 0 && track < 0
        console.info("Quiet: sound off, subtitle track", track, "of", names.length)
        if (ready) return
        const stored = track >= 0 && isDutch(player.subtitleTracks[track]) ? "" : subtitleFinder.storedOnline(subKey)
        if (stored !== "") {
            quietWith = "cues"
            useSubtitles(stored)
        } else if (track >= 0) {
            quietBefore = player.activeSubtitleTrack
            quietTrack = track
            quietWith = "track"
            player.activeSubtitleTrack = track
        } else if (!item.adult && subtitleFinder.wantedOnline(subKey)) {
            quietWith = "search"
            searchSubtitles()
        }
    }
    Connections {
        target: playback
        function onQuietChanged() { vp.applyQuiet() }
    }
    function searchSubtitles() {
        subtitleFinder.findOnline({ key: subKey, kind: item.kind, title: item.title, year: Number(item.year) || 0, tmdbId: item.tmdbId || 0,
                                    season: episode.season || 0, episode: episode.episode || 0 })
    }
    function useSubtitles(file) {
        cues = subtitleFinder.cues(file)
        if (cues.length > 0 && player) player.activeSubtitleTrack = -1
        console.info("Vod subtitles", cues.length, "lines")
    }
    Connections {
        target: subtitleFinder
        function onOnline(key, file) {
            if (!vp.isOpen || key !== vp.subKey) return
            if (vp.quietWith === "search") vp.quietWith = file !== "" ? "cues" : ""
            if (file !== "") vp.useSubtitles(file)
            else if (vp.askedByHand) root.showToast(qsTr("Geen Nederlandse ondertitels gevonden"), 4000)
            vp.askedByHand = false
        }
    }
    property bool askedByHand: false
    // De regel die nu in beeld hoort; de lijst staat op tijd
    function cueAt(ms) {
        let low = 0, high = cues.length - 1
        while (low <= high) {
            const mid = (low + high) >> 1
            if (cues[mid].to <= ms) low = mid + 1
            else if (cues[mid].from > ms) high = mid - 1
            else return cues[mid].text
        }
        return ""
    }
    Timer {
        interval: 100
        repeat: true
        running: vp.isOpen && vp.cues.length > 0
        onTriggered: vp.cueText = vp.player && vp.target < 0 ? vp.cueAt(vp.player.position - vp.cueShift) : ""
    }
    function shiftLabel() {
        return cueShift === 0 ? qsTr("gelijk") : (cueShift > 0 ? "+" : "−") + Number(Math.abs(cueShift) / 1000).toFixed(1).replace(".", uiLanguage === "en" ? "." : ",") + " s"
    }

    function openMenu() {
        if (!player) return
        const list = []
        if (player.subtitleTracks.length > 0) list.push({ label: qsTr("Ondertitels"), action: "subs" })
        if (cues.length > 0) {
            list.push({ label: qsTr("Ondertitels van OpenSubtitles uitzetten"), action: "online:off" })
            list.push({ label: qsTr("Ondertitels eerder of later: ") + shiftLabel(), action: "online:shift" })
        } else {
            list.push({ label: qsTr("Nederlandse ondertitels zoeken"), action: "online:find" })
        }
        if (player.audioTracks.length > 1) list.push({ label: qsTr("Audiotaal"), action: "audio" })
        list.push({ label: qsTr("Vanaf het begin"), action: "begin" })
        list.push({ label: qsTr("Openen in andere speler"), action: "external" })
        tracks.open(item.title || "", list, keys)
    }
    function handleMenu(action) {
        if (!player) return
        if (action.startsWith("online:") || action.startsWith("subs:")) quietWith = ""   // zelf gekozen: dat blijft zo
        if (action.startsWith("online:")) {
            if (action === "online:off") {
                cues = []
                cueText = ""
            } else if (action === "online:find") {
                const stored = subtitleFinder.storedOnline(subKey)
                if (stored !== "") {
                    useSubtitles(stored)
                } else if (apiKeys.openSubtitlesKey === "") {
                    root.showToast(qsTr("Vul eerst een gratis sleutel van OpenSubtitles in: Instellingen → Diensten en sleutels"), 7000)
                } else {
                    askedByHand = true
                    root.showToast(qsTr("Ondertitels zoeken…"), 3000)
                    searchSubtitles()
                }
            } else {
                if (action !== "online:shift") cueShift += action === "online:later" ? 500 : -500
                tracks.open(qsTr("Ondertitels eerder of later"), [
                    { label: qsTr("Halve seconde eerder"), action: "online:earlier" },
                    { label: qsTr("Halve seconde later"), action: "online:later" },
                    { label: qsTr("Terug"), action: "" }
                ], keys, qsTr("Nu: ") + shiftLabel())
            }
            return
        }
        if (action === "subs" || action === "audio") {
            const audio = action === "audio", names = [], from = audio ? player.audioTracks : player.subtitleTracks
            const current = audio ? player.activeAudioTrack : player.activeSubtitleTrack
            for (let i = 0; i < from.length; ++i) {
                names.push({ label: (i === current ? "✓  " : "") + iptvScreen.trackName(from[i], i), action: action + ":" + i })
            }
            if (!audio) names.unshift({ label: (current < 0 ? "✓  " : "") + qsTr("Uit"), action: "subs:-1" })
            tracks.open(audio ? qsTr("Audiotaal") : qsTr("Ondertitels"), names, keys)
        } else if (action.startsWith("subs:")) {
            player.activeSubtitleTrack = parseInt(action.slice(5))
            cues = []                  // niet twee ondertitels door elkaar
            cueText = ""
        } else if (action.startsWith("audio:")) {
            player.activeAudioTrack = parseInt(action.slice(6))
        } else if (action === "begin") {
            startAt = 0
            target = -1
            player.position = 0
        } else if (action === "external") {
            const url = address, file = downloads.localPath(item, episode)
            stop()
            if (file !== "") {
                library.play(file)
                return
            }
            // De andere speler krijgt een adres op deze pc: zo komen je inloggegevens niet in zijn geschiedenis
            const local = streamProxy.serve(url)
            if (local !== "") iptv.openAddress(local)
        }
    }

    function clock(ms) {
        const s = Math.max(0, Math.floor(ms / 1000)), h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60
        const two = n => (n < 10 ? "0" : "") + n
        return h > 0 ? h + ":" + two(m) + ":" + two(s % 60) : m + ":" + two(s % 60)
    }
    function showBar() { barTimer.restart() }
    Timer { id: barTimer; interval: settingsMenus.infoSeconds * 1000 }
    Timer { interval: 10000; repeat: true; running: vp.isOpen && vp.player !== null && vp.player.playbackState === MediaPlayer.PlayingState; onTriggered: vp.savePlace() }

    Rectangle { anchors.fill: parent; color: "black" }
    MouseArea { anchors.fill: parent; hoverEnabled: true; onPositionChanged: vp.showBar(); onClicked: vp.togglePause() }

    Loader {
        id: loader
        anchors.fill: parent
        active: vp.isOpen
        sourceComponent: Item {
            property alias mediaPlayer: media
            MediaPlayer {
                id: media
                audioOutput: AudioOutput { volume: loudness.gain }
                videoOutput: video
                onErrorOccurred: (error, message) => vp.failed(message)
                onMediaStatusChanged: {
                    if (mediaStatus === MediaPlayer.EndOfMedia) {
                        // Verbinding weg halverwege is geen einde
                        if (duration > 0 && position < duration * 0.9 - 30000) Qt.callLater(vp.failed, "closed")
                        else {
                            vp.startAt = 0
                            vod.savePosition(vp.item, vp.episode, Math.max(1, duration / 1000), Math.max(1, duration / 1000))
                            Qt.callLater(vp.ended)
                        }
                    } else if (mediaStatus === MediaPlayer.BufferedMedia || mediaStatus === MediaPlayer.LoadedMedia) {
                        if (vp.startAt > 0 && seekable) {
                            position = vp.startAt
                            vp.startAt = 0
                        }
                        if (mediaStatus === MediaPlayer.BufferedMedia) {
                            console.info("Vod playing", vp.item.kind, vp.episode.code || "", vp.local ? "(local)" : vp.attempt > 0 ? "(proxy)" : "", "duration", Math.round(duration / 1000))
                            const fps = Number(metaData.value(MediaMetaData.VideoFrameRate) || 0)
                            if (displayMode.enabled() && fps > 0) displayMode.match(fps)
                            vp.autoSubtitles()
                            vp.applyQuiet()
                        }
                    }
                }
            }
            LoudnessMeter { id: loudness; player: media; active: playback.loudness }
            VideoOutput { id: video; anchors.fill: parent; fillMode: VideoOutput.PreserveAspectFit }
        }
    }

    // Ondertitels van OpenSubtitles, in het gekozen uiterlijk; schuift omhoog als de knoppen in beeld zijn
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: vp.unit * (controls.opacity > 0.5 ? 25 : 6)
        visible: vp.cueText !== "" && vp.errorText === ""
        width: cueLabel.width + vp.unit * 3
        height: cueLabel.height + vp.unit * 1.2
        radius: vp.unit * 0.6
        color: playback.subBackgroundValue
        Text {
            id: cueLabel
            anchors.centerIn: parent
            width: Math.min(implicitWidth, vp.width * 0.8)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            textFormat: Text.PlainText   // van internet
            color: playback.subColorValue
            style: playback.subBackground === "none" ? Text.Outline : Text.Normal
            styleColor: "black"
            font.pixelSize: (vp.unit * 4.4 * playback.subScale) * appModel.fontScale
            font.weight: Font.Medium
            text: vp.cueText
        }
    }

    Column {
        anchors.centerIn: parent
        spacing: vp.unit * 1.5
        width: parent.width * 0.7
        visible: vp.errorText !== "" || !vp.player || !vp.player.hasVideo || vp.player.mediaStatus === MediaPlayer.StalledMedia
        Text {
            textFormat: Text.PlainText
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: "white"
            font.pixelSize: (vp.unit * 3.4) * appModel.fontScale
            font.weight: Font.DemiBold
            text: vp.errorText || qsTr("Laden…")
        }
        Text {
            textFormat: Text.PlainText
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            visible: vp.errorText !== ""
            color: "#d0d3d8"
            font.pixelSize: (vp.unit * 2.2) * appModel.fontScale
            text: qsTr("Terug: andere titel kiezen")
        }
    }

    // Titel, knoppen, tijd en voortgang
    component RoundButton: Rectangle {
        id: round
        property string glyph
        signal pressed()
        width: vp.unit * 9
        height: width
        radius: width / 2
        anchors.verticalCenter: parent.verticalCenter
        color: roundMouse.containsMouse ? "#c0303238" : "#99101114"
        border.width: 1
        border.color: "#30ffffff"
        Text {
            textFormat: Text.PlainText
            anchors.centerIn: parent
            color: "white"
            font.family: "Segoe MDL2 Assets"
            font.pixelSize: round.width * 0.36
            text: round.glyph
        }
        MouseArea { id: roundMouse; anchors.fill: parent; hoverEnabled: true; onPositionChanged: vp.showBar(); onClicked: round.pressed() }
    }
    component GlassPill: Rectangle {
        id: glass
        property string glyph
        property string label
        signal pressed()
        width: glassRow.width + vp.unit * 4
        height: vp.unit * 5
        radius: height / 2
        color: glassMouse.containsMouse ? "#d0303238" : "#b0101114"
        border.width: 1
        border.color: "#30ffffff"
        Row {
            id: glassRow
            anchors.centerIn: parent
            spacing: vp.unit
            Text {
                textFormat: Text.PlainText
                anchors.verticalCenter: parent.verticalCenter
                color: "white"
                font.family: "Segoe MDL2 Assets"
                font.pixelSize: vp.unit * 2
                text: glass.glyph
            }
            Text {
                textFormat: Text.PlainText
                anchors.verticalCenter: parent.verticalCenter
                color: "white"
                font.pixelSize: (vp.unit * 1.9) * appModel.fontScale
                width: Math.min(implicitWidth, vp.width * 0.4)
                elide: Text.ElideRight
                font.weight: Font.DemiBold
                text: glass.label
            }
        }
        MouseArea { id: glassMouse; anchors.fill: parent; hoverEnabled: true; onPositionChanged: vp.showBar(); onClicked: glass.pressed() }
    }
    Item {
        id: controls
        anchors.fill: parent
        opacity: (barTimer.running || vp.paused || vp.target >= 0) && vp.errorText === "" ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 200 } }
        Rectangle {
            width: parent.width
            height: vp.unit * 20
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#c0000000" }
                GradientStop { position: 1.0; color: "#00000000" }
            }
        }
        Rectangle {
            width: parent.width
            height: vp.unit * 28
            anchors.bottom: parent.bottom
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#00000000" }
                GradientStop { position: 1.0; color: "#e0000000" }
            }
        }
        Row {
            x: vp.unit * 5
            y: vp.unit * 4
            spacing: vp.unit * 2
            RoundButton { width: vp.unit * 6; glyph: "\uE72B"; onPressed: vp.back() }
            Column {
                anchors.verticalCenter: parent.verticalCenter
                width: vp.width * 0.7
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    elide: Text.ElideRight
                    color: "white"
                    font.pixelSize: (vp.unit * 3) * appModel.fontScale
                    font.weight: Font.Bold
                    text: vp.item.title || ""
                }
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    visible: text !== ""
                    elide: Text.ElideRight
                    color: "#d0d3d8"
                    font.pixelSize: (vp.unit * 2) * appModel.fontScale
                    text: vp.episode.code ? vp.episode.code + (vp.episode.title ? "  " + vp.episode.title : "") : vp.item.year || ""
                }
            }
        }
        Row {
            anchors.centerIn: parent
            spacing: vp.unit * 4
            visible: vp.player !== null && vp.player.hasVideo
            RoundButton { glyph: "\uEB9E"; onPressed: vp.seek(-10) }
            RoundButton { width: vp.unit * 12; glyph: vp.paused ? "\uE768" : "\uE769"; onPressed: vp.togglePause() }
            RoundButton { glyph: "\uEB9D"; onPressed: vp.seek(30) }
        }
        GlassPill {
            anchors.right: parent.right
            anchors.rightMargin: vp.unit * 6
            anchors.bottom: timeline.top
            anchors.bottomMargin: vp.unit * 2
            visible: vp.nextLabel !== ""
            glyph: "\uE893"
            label: qsTr("Hierna: ") + vp.nextLabel
            onPressed: { vp.savePlace(); vp.ended() }
        }
        Item {
            id: timeline
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: pills.top
            anchors.margins: vp.unit * 6
            anchors.bottomMargin: vp.unit * 2
            height: vp.unit * 3
            Text {
                id: elapsed
                textFormat: Text.PlainText
                anchors.verticalCenter: parent.verticalCenter
                color: "white"
                font.pixelSize: (vp.unit * 2) * appModel.fontScale
                font.weight: Font.DemiBold
                text: vp.clock(vp.position)
            }
            Rectangle {
                anchors.left: elapsed.right
                anchors.right: total.left
                anchors.margins: vp.unit * 2
                anchors.verticalCenter: parent.verticalCenter
                height: vp.unit * 0.7
                radius: height / 2
                color: "#55ffffff"
                Rectangle {
                    height: parent.height
                    radius: height / 2
                    color: "white"
                    width: vp.duration > 0 ? parent.width * Math.min(1, vp.position / vp.duration) : 0
                }
            }
            Text {
                id: total
                textFormat: Text.PlainText
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                color: "white"
                font.pixelSize: (vp.unit * 2) * appModel.fontScale
                font.weight: Font.DemiBold
                text: vp.duration > 0 ? vp.clock(vp.duration) : ""
            }
        }
        Column {
            id: pills
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: vp.unit * 3
            spacing: vp.unit * 1.5
            GlassPill {
                anchors.horizontalCenter: parent.horizontalCenter
                glyph: "\uE7F0"
                label: qsTr("Taal en ondertitels")
                onPressed: vp.openMenu()
            }
            Text {
                textFormat: Text.PlainText
                color: "#b8bcc4"
                font.pixelSize: (vp.unit * 1.7) * appModel.fontScale
                text: qsTr("OK: pauze   ←/→: spoelen   Omlaag of Menu: taal en ondertitels   Terug: stoppen")
            }
        }
    }

    Item {
        id: keys
        focus: true
        Keys.onReturnPressed: vp.togglePause()
        Keys.onEnterPressed: vp.togglePause()
        Keys.onLeftPressed: vp.seek(-10)
        Keys.onRightPressed: vp.seek(30)
        Keys.onUpPressed: vp.showBar()
        Keys.onDownPressed: vp.openMenu()
        Keys.onMenuPressed: vp.openMenu()
        Keys.onPressed: (event) => {
            event.accepted = true
            if (event.key === Qt.Key_Space || event.key === Qt.Key_MediaTogglePlayPause) vp.togglePause()
            else if (event.key === Qt.Key_MediaPlay) { if (vp.paused) vp.togglePause() }
            else if (event.key === Qt.Key_MediaPause) { if (!vp.paused) vp.togglePause() }
            else if (event.key === Qt.Key_MediaStop) vp.stop()
            else if (event.key === Qt.Key_AudioRewind) vp.seek(-60)
            else if (event.key === Qt.Key_AudioForward) vp.seek(60)
            else if (event.key === Qt.Key_MediaNext && vp.episode.id) { vp.savePlace(); vp.ended() }
            else event.accepted = false
        }
    }

    MenuOverlay {
        id: tracks
        onChosen: (action) => vp.handleMenu(action)
    }
}
