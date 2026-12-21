// Foto's en video's van de telefoon op de tv (4.24). De telefoonpagina (Telefoon als afstandsbediening)
// heeft een knop "Foto of video op de tv"; wat binnenkomt verschijnt hier meteen schermvullend.
// Foto's: ← → bladeren door wat er deze keer is gestuurd. Video: OK = pauze, ← → 10 s terug/vooruit.
// Esc of Terug sluit.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtMultimedia

FocusScope {
    id: viewer

    readonly property real unit: height / 100
    property Item returnFocusTo: null
    property var items: []            // [{ url, video }]
    property int index: -1
    readonly property var current: index >= 0 && index < items.length ? items[index] : null

    anchors.fill: parent
    visible: false
    z: 120

    function show(url, video) {
        const list = items.slice()
        list.push({ url: url, video: video })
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
        homeBridge.raiseWindow()
        forceActiveFocus()
        load()
        console.info("Phone media shown", video ? "video" : "photo", items.length)
    }
    function load() {
        player.stop()
        if (current && current.video) {
            player.source = current.url
            player.play()
        } else {
            player.source = ""
        }
        hintTimer.restart()
    }
    function step(d) {
        if (current && current.video) {
            player.position = Math.max(0, Math.min(player.duration, player.position + d * 10000))
        } else if (items.length > 1) {
            index = (index + d + items.length) % items.length
            load()
        }
        hintTimer.restart()
    }
    function close() {
        player.stop()
        player.source = ""
        visible = false
        if (returnFocusTo) returnFocusTo.forceActiveFocus()
        console.info("Phone media closed")
    }

    Rectangle { anchors.fill: parent; color: "black" }

    Image {
        anchors.fill: parent
        visible: viewer.current !== null && !viewer.current.video
        source: viewer.current && !viewer.current.video ? viewer.current.url : ""
        fillMode: Image.PreserveAspectFit
        autoTransform: true          // foto's van de telefoon staan vaak "gedraaid" opgeslagen (EXIF)
        asynchronous: true
        sourceSize.width: 3840
        sourceSize.height: 2160
    }

    MediaPlayer {
        id: player
        audioOutput: AudioOutput {}
        videoOutput: video
        onErrorOccurred: (error, errorString) => console.warn("Phone media error:", errorString)
    }
    VideoOutput {
        id: video
        anchors.fill: parent
        visible: viewer.current !== null && viewer.current.video
        fillMode: VideoOutput.PreserveAspectFit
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
        opacity: hintTimer.running || (viewer.current && viewer.current.video && player.playbackState !== MediaPlayer.PlayingState) ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 250 } }
        Text {
            id: hintText
            anchors.centerIn: parent
            textFormat: Text.PlainText
            color: "white"
            font.pixelSize: (viewer.unit * 2.3) * appModel.fontScale
            text: viewer.current && viewer.current.video
                  ? (player.playbackState === MediaPlayer.PlayingState ? "▶  " : "⏸  ") + qsTr("Van je telefoon") + "   ·   "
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
        if (current && current.video) {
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
