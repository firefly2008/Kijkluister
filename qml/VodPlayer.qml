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
    readonly property bool local: address.startsWith("file:")
    property string address: ""        // adres dat nu speelt; niet tonen of loggen
    property int attempt: 0
    property real startAt: 0           // hier beginnen (ms), 0 = vooraan
    property real target: -1           // spoelt hierheen (ms)
    readonly property MediaPlayer player: loader.item ? loader.item.mediaPlayer : null
    readonly property bool paused: player !== null && player.playbackState === MediaPlayer.PausedState
    readonly property real position: target >= 0 ? target : startAt > 0 ? startAt : player ? player.position : 0
    readonly property real duration: player ? player.duration : 0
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
        isOpen = false
        address = ""
    }
    // Esc of Terug: eerst het menu dicht
    function back() {
        if (tracks.visible) tracks.close()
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

    function openMenu() {
        if (!player) return
        const list = []
        if (player.subtitleTracks.length > 0) list.push({ label: qsTr("Ondertitels"), action: "subs" })
        if (player.audioTracks.length > 1) list.push({ label: qsTr("Audiotaal"), action: "audio" })
        list.push({ label: qsTr("Vanaf het begin"), action: "begin" })
        list.push({ label: qsTr("Openen in andere speler"), action: "external" })
        tracks.open(item.title || "", list, keys)
    }
    function handleMenu(action) {
        if (!player) return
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
                        }
                    }
                }
            }
            LoudnessMeter { id: loudness; player: media; active: playback.loudness }
            VideoOutput { id: video; anchors.fill: parent; fillMode: VideoOutput.PreserveAspectFit }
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

    // Titel, tijd en voortgang
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: vp.unit * 24
        opacity: (barTimer.running || vp.paused || vp.target >= 0) && vp.errorText === "" ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 200 } }
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#00000000" }
            GradientStop { position: 1.0; color: "#f0000000" }
        }
        Column {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: vp.unit * 5
            spacing: vp.unit * 1.2
            Text {
                textFormat: Text.PlainText
                width: parent.width
                elide: Text.ElideRight
                color: "white"
                font.pixelSize: (vp.unit * 3.2) * appModel.fontScale
                font.weight: Font.DemiBold
                text: (vp.paused ? "❚❚  " : "") + (vp.item.title || "") + (vp.episode.code ? "   ·   " + vp.episode.code + (vp.episode.title ? "  " + vp.episode.title : "") : "")
            }
            Rectangle {
                width: parent.width
                height: vp.unit * 0.9
                radius: height / 2
                color: "#55ffffff"
                Rectangle {
                    height: parent.height
                    radius: height / 2
                    color: "#3d6fb4"
                    width: vp.duration > 0 ? parent.width * Math.min(1, vp.position / vp.duration) : 0
                }
            }
            Item {
                width: parent.width
                height: hint.height
                Text {
                    textFormat: Text.PlainText
                    color: "white"
                    font.pixelSize: (vp.unit * 2.1) * appModel.fontScale
                    text: vp.clock(vp.position) + (vp.duration > 0 ? "  /  " + vp.clock(vp.duration) : "")
                }
                Text {
                    id: hint
                    textFormat: Text.PlainText
                    anchors.right: parent.right
                    color: "#b8bcc4"
                    font.pixelSize: (vp.unit * 1.9) * appModel.fontScale
                    text: qsTr("OK: pauze   ←/→: spoelen   Omlaag of Menu: taal en ondertitels   Terug: stoppen")
                }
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
