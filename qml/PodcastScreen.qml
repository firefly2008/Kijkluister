// Podcasts (4.24): afleveringen van een podcast uit "Mijn podcasts", afspelen in Kijkluister zelf.
// ↑ ↓ aflevering kiezen, OK afspelen of pauze, ← → 15 s terug / 30 s vooruit tijdens het luisteren,
// Menu of X: podcast verwijderen, Esc of Terug: sluiten (de plek wordt onthouden: verder luisteren).
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtMultimedia

FocusScope {
    id: screen

    readonly property real unit: height / 100
    property Item returnFocusTo: null
    property int feedRow: -1
    property string playingUrl: ""
    property string playingTitle: ""
    readonly property bool playingNow: player.playbackState === MediaPlayer.PlayingState
    readonly property real positionMs: player.position
    property real resumeAt: 0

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
        player.stop()
        player.source = ""
        playingUrl = ""
        visible = false
        if (returnFocusTo) returnFocusTo.forceActiveFocus()
    }
    function fmt(ms) {
        const s = Math.max(0, Math.round(ms / 1000)), m = Math.floor(s / 60), h = Math.floor(m / 60)
        return (h > 0 ? h + ":" + String(m % 60).padStart(2, "0") : m) + ":" + String(s % 60).padStart(2, "0")
    }
    function savePosition() {
        if (playingUrl !== "" && player.position > 0) podcasts.savePosition(playingUrl, player.position, player.duration)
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
        resumeAt = podcasts.position(e.url)
        player.stop()
        player.source = e.url
        player.play()
        console.info("Podcast play", playingTitle, "from", Math.round(resumeAt / 1000))
    }
    function seek(deltaMs) {
        if (playingUrl === "" || !player.seekable) return
        player.position = Math.max(0, Math.min(player.duration > 0 ? player.duration - 1000 : player.position + deltaMs, player.position + deltaMs))
    }

    MediaPlayer {
        id: player
        audioOutput: AudioOutput { id: audio }
        onMediaStatusChanged: {
            // Verder luisteren: pas zoeken als de aflevering geladen is
            if ((mediaStatus === MediaPlayer.LoadedMedia || mediaStatus === MediaPlayer.BufferedMedia) && screen.resumeAt > 0 && seekable) {
                position = screen.resumeAt
                screen.resumeAt = 0
            }
            if (mediaStatus === MediaPlayer.EndOfMedia) {
                podcasts.savePosition(screen.playingUrl, duration, duration)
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
            width: parent.width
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
        HintBar {
            unit: screen.unit * 0.85
            items: [
                { pad: "A", key: qsTr("Enter"), label: qsTr("Afspelen / pauze") },
                { pad: "", key: "← →", label: qsTr("15 s terug / 30 s vooruit") },
                { pad: "X", key: qsTr("Menu"), label: qsTr("Verwijderen") },
                { pad: "B", key: qsTr("Esc"), label: qsTr("Terug") }
            ]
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
                text: (screen.playingNow ? "▶  " : "⏸  ") + screen.playingTitle
            }
            Row {
                spacing: screen.unit * 2
                Text {
                    textFormat: Text.PlainText
                    color: "#c4c7cc"
                    font.pixelSize: (screen.unit * 2) * appModel.fontScale
                    text: screen.fmt(player.position)
                }
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: bar.width - screen.unit * 30
                    height: screen.unit * 0.6
                    radius: height / 2
                    color: "#40ffffff"
                    Rectangle {
                        width: player.duration > 0 ? parent.width * Math.min(1, player.position / player.duration) : 0
                        height: parent.height
                        radius: height / 2
                        color: "#b98cf0"
                    }
                }
                Text {
                    textFormat: Text.PlainText
                    color: "#c4c7cc"
                    font.pixelSize: (screen.unit * 2) * appModel.fontScale
                    text: player.duration > 0 ? screen.fmt(player.duration) : ""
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
