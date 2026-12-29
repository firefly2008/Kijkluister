// Podcasts (4.24): afleveringen van een podcast uit "Mijn podcasts", afspelen in Kijkluister zelf.
// ↑ ↓ aflevering kiezen, OK afspelen of pauze, ← → 15 s terug / 30 s vooruit tijdens het luisteren,
// S of Y: sneller of langzamer (4.26), Menu of X: podcast verwijderen, Esc of Terug: sluiten (de plek wordt onthouden: verder luisteren).
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtMultimedia
import Kijkluister.Audio

FocusScope {
    id: screen

    readonly property real unit: height / 100
    property Item returnFocusTo: null
    property int feedRow: -1
    property string playingUrl: ""
    property string playingTitle: ""
    readonly property bool playingNow: player.playbackState === MediaPlayer.PlayingState
    property real resumeAt: 0
    // 4.26: op een andere snelheid rekent ffmpeg het geluid om (tempo.h); de speler telt dan vanaf nul, in zijn eigen tijd
    property bool relayed: false
    property real relayBase: 0
    property real relayRate: 1
    readonly property real positionMs: relayed ? relayBase + player.position * relayRate : player.position
    readonly property real durationMs: relayed ? (tempo.duration > 0 ? tempo.duration * 1000 : knownDuration) : player.duration
    property real knownDuration: 0
    property real seekTarget: -1
    readonly property real loudnessGain: loudness.gain

    anchors.fill: parent
    visible: false
    z: 60

    function open(row, focusItem) {
        returnFocusTo = focusItem
        feedRow = row
        visible = true
        radioPlayer.stopPlayback()
        list.forceActiveFocus()
        list.currentIndex = 0
        podcasts.loadEpisodes(row)
        console.info("Podcast opened", podcasts.nameAt(row))
    }
    function close() {
        savePosition()
        stopPlayer()
        playingUrl = ""
        visible = false
        if (returnFocusTo) returnFocusTo.forceActiveFocus()
    }
    function fmt(ms) {
        const s = Math.max(0, Math.round(ms / 1000)), m = Math.floor(s / 60), h = Math.floor(m / 60)
        return (h > 0 ? h + ":" + String(m % 60).padStart(2, "0") : m) + ":" + String(s % 60).padStart(2, "0")
    }
    function savePosition() {
        if (playingUrl !== "" && positionMs > 0) podcasts.savePosition(playingUrl, positionMs, durationMs)
    }
    function playEpisode(i) {
        const e = podcasts.episodes[i]
        if (!e) return
        if (e.url === playingUrl) {
            if (playingNow) player.pause(); else player.play()
            return
        }
        savePosition()
        playingUrl = e.url
        playingTitle = e.title || ""
        knownDuration = (e.duration || 0) * 1000
        const from = podcasts.position(e.url)
        console.info("Podcast play", playingTitle, "from", Math.round(from / 1000))
        startAt(from)
    }
    function stopPlayer() {
        seekTimer.stop()
        seekTarget = -1
        player.stop()
        player.source = ""
        tempo.stop()
        relayed = false
    }
    // Deze aflevering vanaf hier afspelen, op de gekozen snelheid
    function startAt(ms) {
        const rate = playback.podcastSpeed
        const known = durationMs
        stopPlayer()
        if (known > 0) knownDuration = known
        const url = Math.abs(rate - 1) > 0.01 ? tempo.start(playingUrl, ms / 1000, rate) : ""
        relayed = url !== ""
        relayBase = ms
        relayRate = rate
        resumeAt = relayed ? 0 : ms
        // Zonder ffmpeg: de snelheid van de speler zelf (dan verandert de toonhoogte mee)
        player.playbackRate = relayed ? 1 : rate
        player.source = relayed ? url : playingUrl
        player.play()
    }
    function changeSpeed() {
        playback.podcastSpeed = playback.nextSpeed(playback.podcastSpeed)
        message.text = qsTr("Snelheid %1").arg(playback.speedText(playback.podcastSpeed))
        messageTimer.restart()
        if (playingUrl !== "") {
            savePosition()
            startAt(positionMs)
        }
    }
    function seek(deltaMs) {
        if (playingUrl === "") return
        if (relayed) {
            // Een paar keer achter elkaar drukken: pas springen als je klaar bent
            const from = seekTarget >= 0 ? seekTarget : positionMs
            seekTarget = Math.max(0, durationMs > 0 ? Math.min(durationMs - 1000, from + deltaMs) : from + deltaMs)
            seekTimer.restart()
            return
        }
        if (!player.seekable) return
        player.position = Math.max(1, Math.min(player.duration > 0 ? player.duration - 1000 : player.position + deltaMs, player.position + deltaMs))
    }

    Timer { id: seekTimer; interval: 450; onTriggered: { const to = screen.seekTarget; screen.startAt(to) } }
    LoudnessMeter { id: loudness; player: player; active: playback.loudness }
    MediaPlayer {
        id: player
        audioOutput: AudioOutput { id: audio; volume: loudness.gain }
        onMediaStatusChanged: {
            // Verder luisteren: pas zoeken als de aflevering geladen is
            if ((mediaStatus === MediaPlayer.LoadedMedia || mediaStatus === MediaPlayer.BufferedMedia) && screen.resumeAt > 0 && seekable) {
                position = screen.resumeAt
                screen.resumeAt = 0
            } else if (mediaStatus === MediaPlayer.LoadedMedia && position === 0 && seekable) {
                position = 1   // Qt 6.8: een mp3 met een hoes erin blijft anders op 0 staan (geen tijd, geen plek onthouden)
            }
            if (mediaStatus === MediaPlayer.EndOfMedia) {
                // Verbinding onderweg verbroken (bijvoorbeeld na een lange pauze): verder waar je was
                if (screen.relayed && screen.durationMs - screen.positionMs > 15000 && position > 5000) {
                    const at = screen.positionMs
                    Qt.callLater(() => screen.startAt(at))
                    return
                }
                const total = screen.durationMs > 0 ? screen.durationMs : screen.positionMs
                podcasts.savePosition(screen.playingUrl, total, total)
                screen.playingUrl = ""
            }
        }
        onErrorOccurred: (error, errorString) => {
            console.warn("Podcast play error:", errorString)
            message.text = qsTr("Deze aflevering is nu niet af te spelen.")
            messageTimer.restart()
        }
    }
    // Elke 10 seconden de plek bewaren
    Timer {
        interval: 10000
        repeat: true
        running: screen.playingNow
        onTriggered: screen.savePosition()
    }

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#2a1d3d" }
            GradientStop { position: 1.0; color: "#0b0c0f" }
        }
    }

    // Links: podcast
    Column {
        id: side
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.margins: screen.unit * 6
        width: screen.width * 0.28
        spacing: screen.unit * 2
        Rectangle {
            width: parent.width * 0.62
            height: width
            radius: screen.unit * 1.5
            color: "#22252b"
            clip: true
            Image {
                anchors.fill: parent
                source: screen.feedRow >= 0 && !podcasts.iconAt(screen.feedRow).startsWith("glyph:") ? (podcasts.revision, podcasts.iconAt(screen.feedRow)) : ""
                sourceSize.width: 600
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
            }
        }
        Text {
            width: parent.width
            textFormat: Text.PlainText
            color: "white"
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
            font.pixelSize: (screen.unit * 4) * appModel.fontScale
            font.weight: Font.DemiBold
            text: screen.feedRow >= 0 ? (podcasts.revision, podcasts.nameAt(screen.feedRow)) : ""
        }
        Text {
            width: parent.width
            textFormat: Text.PlainText
            color: "#b9a9d6"
            elide: Text.ElideRight
            font.pixelSize: (screen.unit * 2.4) * appModel.fontScale
            text: screen.feedRow >= 0 ? (podcasts.revision, podcasts.subtitleAt(screen.feedRow)) : ""
        }
        // Onder elkaar: naast elkaar liepen ze door de lijst heen
        Repeater {
            model: [
                { pad: "A", key: qsTr("Enter"), label: qsTr("Afspelen / pauze") },
                { pad: "", key: "← →", label: qsTr("15 s terug / 30 s vooruit") },
                { pad: "Y", key: "S", label: qsTr("Snelheid %1").arg(playback.speedText(playback.podcastSpeed)) },
                { pad: "X", key: qsTr("Menu"), label: qsTr("Verwijderen") },
                { pad: "B", key: qsTr("Esc"), label: qsTr("Terug") }
            ]
            HintBar {
                required property var modelData
                unit: screen.unit * 0.85
                items: [modelData]
            }
        }
    }

    // Rechts: afleveringen
    ListView {
        id: list
        anchors.left: side.right
        anchors.leftMargin: screen.unit * 5
        anchors.right: parent.right
        anchors.rightMargin: screen.unit * 5
        anchors.top: parent.top
        anchors.topMargin: screen.unit * 6
        anchors.bottom: bar.top
        anchors.bottomMargin: screen.unit * 2
        clip: true
        spacing: screen.unit * 1
        model: podcasts.episodes
        highlightMoveDuration: 120
        keyNavigationEnabled: true
        delegate: Rectangle {
            id: row
            required property int index
            required property var modelData
            readonly property bool current: ListView.isCurrentItem && list.activeFocus
            readonly property bool isPlaying: modelData.url === screen.playingUrl
            width: list.width
            height: screen.unit * 11
            radius: screen.unit * 1.2
            color: current ? "#3d6fb4" : "#1c1f26"
            Column {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: screen.unit * 2.5
                anchors.rightMargin: screen.unit * 2.5
                spacing: screen.unit * 0.6
                Text {
                    width: parent.width
                    textFormat: Text.PlainText
                    color: "white"
                    elide: Text.ElideRight
                    font.pixelSize: (screen.unit * 2.6) * appModel.fontScale
                    font.weight: row.isPlaying ? Font.Bold : Font.DemiBold
                    text: (row.isPlaying ? (screen.playingNow ? "▶  " : "⏸  ") : "") + (row.modelData.title || "")
                }
                Text {
                    width: parent.width
                    textFormat: Text.PlainText
                    color: row.current ? "#e8eefc" : "#a8acb3"
                    elide: Text.ElideRight
                    font.pixelSize: (screen.unit * 2) * appModel.fontScale
                    text: [row.modelData.date || "",
                           row.modelData.duration > 0 ? screen.fmt(row.modelData.duration * 1000) : "",
                           row.modelData.played ? qsTr("✓ beluisterd") : row.modelData.position > 0 ? qsTr("verder bij %1").arg(screen.fmt(row.modelData.position)) : "",
                           row.modelData.description || ""].filter(t => t !== "").join("  ·  ")
                }
            }
            MouseArea {
                anchors.fill: parent
                onClicked: { list.currentIndex = row.index; list.forceActiveFocus(); screen.playEpisode(row.index) }
            }
        }
        Keys.onReturnPressed: screen.playEpisode(currentIndex)
        Keys.onEnterPressed: screen.playEpisode(currentIndex)
        Keys.onSpacePressed: screen.playEpisode(currentIndex)
        Keys.onLeftPressed: screen.seek(-15000)
        Keys.onRightPressed: screen.seek(30000)
        Keys.onEscapePressed: screen.close()
        Keys.onBackPressed: screen.close()
        Keys.onMenuPressed: screen.askRemove()
        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_MediaTogglePlayPause || event.key === Qt.Key_MediaPlay || event.key === Qt.Key_MediaPause) {
                if (screen.playingUrl !== "") { if (screen.playingNow) player.pause(); else player.play() }
                event.accepted = true
            } else if (event.key === Qt.Key_S || event.key === Qt.Key_I) {
                screen.changeSpeed()
                event.accepted = true
            } else if (event.key === Qt.Key_X || event.key === Qt.Key_Delete) {
                screen.askRemove()
                event.accepted = true
            }
        }

        Text {
            anchors.centerIn: parent
            visible: list.count === 0
            textFormat: Text.PlainText
            color: "#a8acb3"
            font.pixelSize: (screen.unit * 2.6) * appModel.fontScale
            text: podcasts.loading ? qsTr("Afleveringen laden…") : podcasts.episodesError !== "" ? podcasts.episodesError : qsTr("Geen afleveringen gevonden")
        }
    }

    function askRemove() {
        const row = feedRow
        menu.open(podcasts.nameAt(row), [
            { label: qsTr("Podcast verwijderen"), action: "podcast-remove:" + row },
            { label: qsTr("Annuleren"), action: "" }
        ], list)
    }

    // Onderaan: wat er speelt
    Rectangle {
        id: bar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: screen.playingUrl !== "" ? screen.unit * 12 : 0
        visible: height > 0
        color: "#e016181d"
        Column {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: screen.unit * 6
            anchors.rightMargin: screen.unit * 6
            spacing: screen.unit * 1
            Text {
                width: parent.width
                textFormat: Text.PlainText
                color: "white"
                elide: Text.ElideRight
                font.pixelSize: (screen.unit * 2.4) * appModel.fontScale
                text: (screen.playingNow ? "▶  " : "⏸  ") + screen.playingTitle + (Math.abs(playback.podcastSpeed - 1) > 0.01 ? "   ·   " + playback.speedText(playback.podcastSpeed) : "")
            }
            Row {
                spacing: screen.unit * 2
                Text {
                    textFormat: Text.PlainText
                    color: "#c4c7cc"
                    font.pixelSize: (screen.unit * 2) * appModel.fontScale
                    text: screen.fmt(screen.seekTarget >= 0 ? screen.seekTarget : screen.positionMs)
                }
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: bar.width - screen.unit * 30
                    height: screen.unit * 0.6
                    radius: height / 2
                    color: "#40ffffff"
                    Rectangle {
                        width: screen.durationMs > 0 ? parent.width * Math.min(1, screen.positionMs / screen.durationMs) : 0
                        height: parent.height
                        radius: height / 2
                        color: "#b98cf0"
                    }
                }
                Text {
                    textFormat: Text.PlainText
                    color: "#c4c7cc"
                    font.pixelSize: (screen.unit * 2) * appModel.fontScale
                    text: screen.durationMs > 0 ? screen.fmt(screen.durationMs) : ""
                }
            }
        }
    }

    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: screen.unit * 3
        width: message.implicitWidth + screen.unit * 6
        height: screen.unit * 6
        radius: height / 2
        color: "#e6000000"
        visible: messageTimer.running
        Text {
            id: message
            anchors.centerIn: parent
            textFormat: Text.PlainText
            color: "white"
            font.pixelSize: (screen.unit * 2.4) * appModel.fontScale
        }
    }
    Timer { id: messageTimer; interval: 3500 }
}
