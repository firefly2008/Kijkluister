// Foto's en video's van de telefoon op de tv (4.24). De telefoonpagina (Telefoon als afstandsbediening)
// heeft een knop "Foto of video op de tv"; wat binnenkomt verschijnt hier meteen schermvullend.
// Foto's: ← → bladeren door wat er deze keer is gestuurd. Video: OK = pauze, ← → 10 s terug/vooruit.
// Esc of Terug sluit. Sinds 4.30 ook wat een andere app op de telefoon stuurt (casten, castreceiver.cpp): film, muziek of foto.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtMultimedia

FocusScope {
    id: viewer

    readonly property real unit: height / 100
    property Item returnFocusTo: null
    property var items: []            // [{ url, video, audio, title, cast }]
    property int index: -1
    readonly property var current: index >= 0 && index < items.length ? items[index] : null

    anchors.fill: parent
    visible: false
    z: 120

    readonly property bool plays: current !== null && (current.video || current.audio === true)
    readonly property bool casting: visible && current !== null && current.cast === true
    property real level: 1            // volume dat de telefoon vraagt

    function showCast(url, kind, title) {
        items = items.filter(i => !i.cast)      // wat net is gecast niet laten staan
        add({ url: url, video: kind === "video", audio: kind === "audio", title: title, cast: true })
    }
    function show(url, video) { add({ url: url, video: video }) }
    function add(item) {
        const video = item.video || item.audio === true
        const list = items.slice()
        list.push(item)
        while (list.length > 50) list.shift()
        items = list
        index = items.length - 1
        if (!visible) {
            returnFocusTo = viewer.Window.activeFocusItem && viewer.Window.activeFocusItem !== viewer ? viewer.Window.activeFocusItem : null
            visible = true
        }
        // Radio en live tv geven de ruimte (anders twee geluiden tegelijk)
        if (video) radioPlayer.stopPlayback()
        if (iptvScreen.visible) iptvScreen.close()
        if (video && libraryScreen.vodScreen.player.isOpen) libraryScreen.vodScreen.player.stop()
        homeBridge.raiseWindow()
        forceActiveFocus()
        load()
        console.info("Phone media shown", video ? "video" : "photo", items.length)
    }
    function load() {
        player.stop()
        if (plays) {
            player.source = current.url
            player.play()
        } else {
            player.source = ""
        }
        hintTimer.restart()
    }
    function step(d) {
        if (plays) {
            player.position = Math.max(1, Math.min(player.duration, player.position + d * 10000))
        } else if (items.length > 1) {
            index = (index + d + items.length) % items.length
            load()
        }
        hintTimer.restart()
    }
    function close() {
        const cast = casting
        player.stop()
        player.source = ""
        visible = false
        if (cast) {
            castReceiver.report("stopped", 0, 0)
            items = items.filter(i => !i.cast)
            index = items.length - 1
        }
        if (returnFocusTo) returnFocusTo.forceActiveFocus()
        console.info("Phone media closed")
    }

    Rectangle { anchors.fill: parent; color: "black" }

    Image {
        anchors.fill: parent
        visible: viewer.current !== null && !viewer.plays
        source: viewer.current && !viewer.plays ? viewer.current.url : ""
        fillMode: Image.PreserveAspectFit
        autoTransform: true          // foto's van de telefoon staan vaak "gedraaid" opgeslagen (EXIF)
        asynchronous: true
        sourceSize.width: 3840
        sourceSize.height: 2160
    }

    MediaPlayer {
        id: player
        audioOutput: AudioOutput { volume: viewer.casting ? viewer.level : 1 }
        onPositionChanged: viewer.tell()
        onDurationChanged: viewer.tell()
        onPlaybackStateChanged: viewer.tell()
        onMediaStatusChanged: {
            if (mediaStatus === MediaPlayer.LoadedMedia && position === 0 && seekable && !viewer.current.video) position = 1   // mp3 met hoes, zie MusicScreen
            if (mediaStatus === MediaPlayer.EndOfMedia && viewer.casting) Qt.callLater(viewer.close)
            else viewer.tell()
        }
        videoOutput: video
        onErrorOccurred: (error, errorString) => {
            console.warn("Phone media error:", errorString)
            if (viewer.casting) {
                castReceiver.failed()
                root.showToast(qsTr("Dit kan Kijkluister niet afspelen. Sommige apps sturen beveiligde beelden, die werken niet."), 6000)
                Qt.callLater(viewer.close)
            }
        }
    }
    VideoOutput {
        id: video
        anchors.fill: parent
        visible: viewer.current !== null && viewer.current.video
        fillMode: VideoOutput.PreserveAspectFit
    }

    // De telefoon volgt hoe ver het is
    function tell() {
        if (!casting || !plays) return
        const loading = player.mediaStatus === MediaPlayer.LoadingMedia || player.mediaStatus === MediaPlayer.StalledMedia
        castReceiver.report(loading ? "loading" : player.playbackState === MediaPlayer.PlayingState ? "playing"
                            : player.playbackState === MediaPlayer.PausedState ? "paused" : "loading", player.position, player.duration)
    }
    Connections {
        target: castReceiver
        function onLoad(url, kind, title) { viewer.showCast(url, kind, title) }
        function onPlay() { if (viewer.casting) player.play() }
        function onPause() { if (viewer.casting) { player.pause(); hintTimer.restart() } }
        function onStop() { if (viewer.casting) viewer.close() }
        function onSeek(ms) { if (viewer.casting) { player.position = Math.max(1, ms); hintTimer.restart() } }
        function onVolume(level) { viewer.level = level }
    }
    // Muziek heeft geen beeld: titel groot
    Text {
        anchors.centerIn: parent
        visible: viewer.current !== null && viewer.current.audio === true
        width: parent.width * 0.7
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: "white"
        font.pixelSize: (viewer.unit * 5) * appModel.fontScale
        font.weight: Font.DemiBold
        text: "♫\n" + (viewer.current && viewer.current.title ? viewer.current.title : qsTr("Muziek van je telefoon"))
    }

    // Uitleg en voortgang, verdwijnt na een paar seconden
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: viewer.unit * 5
        width: hintText.implicitWidth + viewer.unit * 5
        height: viewer.unit * 6
        radius: height / 2
        color: "#d0000000"
        opacity: hintTimer.running || (viewer.plays && player.playbackState !== MediaPlayer.PlayingState) ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 250 } }
        Text {
            id: hintText
            anchors.centerIn: parent
            textFormat: Text.PlainText
            color: "white"
            font.pixelSize: (viewer.unit * 2.3) * appModel.fontScale
            text: viewer.plays
                  ? (player.playbackState === MediaPlayer.PlayingState ? "▶  " : "⏸  ") + (viewer.current.title && !viewer.current.audio ? viewer.current.title : qsTr("Van je telefoon")) + "   ·   "
                    + qsTr("OK pauze   ← → 10 s   Esc sluiten")
                  : qsTr("Van je telefoon") + (viewer.items.length > 1 ? "  (" + (viewer.index + 1) + "/" + viewer.items.length + ")   ·   " + qsTr("← → bladeren") : "")
                    + "   ·   " + qsTr("Esc sluiten")
        }
    }
    Timer { id: hintTimer; interval: 4000 }

    Keys.onEscapePressed: close()
    Keys.onBackPressed: close()
    Keys.onLeftPressed: step(-1)
    Keys.onRightPressed: step(1)
    Keys.onReturnPressed: togglePlay()
    Keys.onEnterPressed: togglePlay()
    Keys.onSpacePressed: togglePlay()
    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_MediaTogglePlayPause || event.key === Qt.Key_MediaPlay || event.key === Qt.Key_MediaPause) {
            togglePlay()
            event.accepted = true
        }
    }
    function togglePlay() {
        if (plays) {
            if (player.playbackState === MediaPlayer.PlayingState) player.pause(); else player.play()
        }
        hintTimer.restart()
    }

    MouseArea {
        anchors.fill: parent
        onClicked: viewer.togglePlay()
        onDoubleClicked: viewer.close()
    }
}
