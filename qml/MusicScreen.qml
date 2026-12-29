// Mijn muziek (4.30): albums en artiesten uit de eigen map met muziek (musiclibrary.cpp), afspelen in Kijkluister zelf.
// OK opent een album of speelt een nummer, ⏯ of spatie pauze, ⏭ ⏮ (of N en P) volgend en vorig nummer, S door elkaar.
// Esc of Terug gaat een stap terug; op het startscherm speelt de muziek door tot je iets anders aanzet.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtMultimedia
import Kijkluister.Audio

FocusScope {
    id: screen

    readonly property real unit: height / 100
    property Item returnFocusTo: null
    property string view: "albums"          // albums of artists
    property string artist: ""              // gekozen artiest
    property var album: null                // geopend album: { title, artist, year, cover }
    property var tracks: []                 // nummers van het geopende album
    property var items: []                  // wat het raster toont
    property int gridBack: 0                // plek in de artiestenlijst

    // Wat er speelt
    property var queue: []                  // in de volgorde waarin ze spelen
    property var ordered: []                // zoals op het album
    property int at: -1
    property bool shuffle: false
    property int failures: 0
    readonly property var current: at >= 0 && at < queue.length ? queue[at] : null
    readonly property bool active: current !== null
    readonly property bool playing: player.playbackState === MediaPlayer.PlayingState
    readonly property real position: player.position         // test

    anchors.fill: parent
    visible: false
    z: 60

    function open(focusItem) {
        returnFocusTo = focusItem
        visible = true
        music.open()
        refill()
        focusMain()
        console.info("Music opened", music.trackCount)
    }
    function close() {
        visible = false
        if (returnFocusTo) returnFocusTo.forceActiveFocus()
        if (playing) root.showToast(qsTr("De muziek speelt door. Stoppen: open Mijn muziek en druk op X"), 4000)
    }
    function refill() {
        const keep = grid.currentIndex
        items = artist !== "" ? music.albumsBy(artist) : view === "artists" ? music.artists : music.albums
        grid.currentIndex = Math.min(Math.max(0, keep), items.length - 1)
    }
    function focusMain() {
        if (album) list.forceActiveFocus()
        else if (items.length > 0) grid.forceActiveFocus()
        else albumsButton.forceActiveFocus()
    }
    function show(name) {
        view = name
        artist = ""
        album = null
        refill()
        grid.currentIndex = 0
        grid.positionViewAtBeginning()
    }
    function choose(i) {
        const it = items[i]
        if (!it) return
        if (view === "artists" && artist === "") {
            gridBack = i
            artist = it.title
            refill()
            grid.currentIndex = 0
            return
        }
        tracks = music.tracksOf(it.key)
        album = it
        const now = tracks.findIndex(t => current && t.url === current.url)
        list.currentIndex = Math.max(0, now)
        list.forceActiveFocus()
    }
    function back() {
        if (album) {
            album = null
            focusMain()
        } else if (artist !== "") {
            artist = ""
            refill()
            grid.currentIndex = gridBack
            grid.forceActiveFocus()
        } else {
            close()
        }
    }

    // --- afspelen ---
    function mix(tracks, first) {
        const rest = tracks.filter((t, i) => i !== first)
        for (let i = rest.length - 1; i > 0; --i) {
            const j = Math.floor(Math.random() * (i + 1))
            const swap = rest[i]; rest[i] = rest[j]; rest[j] = swap
        }
        return first >= 0 ? [tracks[first]].concat(rest) : rest
    }
    function playList(list, index) {
        if (list.length === 0) return
        radioPlayer.stopPlayback()     // stopt ook wat hier nog speelde
        ordered = list
        queue = shuffle ? mix(list, index) : list
        failures = 0
        playAt(shuffle ? 0 : Math.max(0, index))
    }
    function playAt(i) {
        at = i
        player.stop()
        player.source = ""          // altijd opnieuw laden, ook bij hetzelfde nummer (zie onMediaStatusChanged)
        player.source = queue[i].url
        player.play()
        console.info("Music play", queue[i].title)
    }
    function next(automatic) {
        if (!active) return
        if (at + 1 < queue.length) playAt(at + 1)
        else if (automatic) stop()
        else playAt(0)
    }
    function previous() {
        if (!active) return
        if (player.position > 4000 || at === 0) player.position = 1
        else playAt(at - 1)
    }
    function toggle() {
        if (!active) return
        if (playing) player.pause(); else player.play()
    }
    function toggleShuffle() {
        shuffle = !shuffle
        if (active) {
            const now = current
            const index = ordered.findIndex(t => t.url === now.url)
            queue = shuffle ? mix(ordered, index) : ordered
            at = shuffle ? 0 : index
        }
        message.text = shuffle ? qsTr("Door elkaar") : qsTr("Op volgorde")
        messageTimer.restart()
    }
    function mixAll() {
        shuffle = true
        const all = music.allTracks()
        playList(all, Math.floor(Math.random() * all.length))
    }
    function stop() {
        if (!active) return
        console.info("Music stopped")
        at = -1
        queue = []
        ordered = []
        player.stop()
        player.source = ""
    }
    function seek(ms) {
        if (active && player.seekable) player.position = Math.max(1, Math.min(player.duration - 1000, player.position + ms))
    }
    function fmt(ms) {
        const s = Math.max(0, Math.round(ms / 1000))
        return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0")
    }
    // Mediatoetsen werken ook op het startscherm
    function mediaKey(key) {
        if (!active) return false
        if (key === Qt.Key_MediaTogglePlayPause || key === Qt.Key_MediaPlay || key === Qt.Key_MediaPause) toggle()
        else if (key === Qt.Key_MediaNext) next(false)
        else if (key === Qt.Key_MediaPrevious) previous()
        else if (key === Qt.Key_MediaStop) stop()
        else return false
        return true
    }
    function openFolders() {
        const entries = music.folders.map(f => ({ label: qsTr("Weghalen: ") + f, action: "music-folder-remove:" + f }))
        menu.open(qsTr("Mappen met muziek"), [{ label: qsTr("Map toevoegen…"), action: "music-folder-add" }, { label: qsTr("Opnieuw zoeken"), action: "music-scan" }]
                  .concat(entries).concat([{ label: qsTr("Sluiten"), action: "" }]), foldersButton,
                  qsTr("Kijkluister zoekt hierin naar albums en artiesten. Er wordt niets gewijzigd of gewist."))
    }

    Connections {
        target: music
        function onChanged() { if (screen.visible) { const had = screen.items.length > 0; screen.refill(); if (!had && !menu.visible) screen.focusMain() } }
    }

    LoudnessMeter { id: loudness; player: player; active: playback.loudness }
    MediaPlayer {
        id: player
        audioOutput: AudioOutput { volume: loudness.gain }
        onPositionChanged: if (position > 1000) screen.failures = 0
        onMediaStatusChanged: {
            // Qt 6.8: een mp3 met een hoes erin blijft anders op 0 staan
            if (mediaStatus === MediaPlayer.LoadedMedia && position === 0) position = 1
            else if (mediaStatus === MediaPlayer.EndOfMedia) Qt.callLater(() => screen.next(true))
        }
        onErrorOccurred: (error, errorString) => {
            console.warn("Music play error:", errorString)
            message.text = qsTr("Dit nummer kan niet worden afgespeeld")
            messageTimer.restart()
            // Eén kapot bestand overslaan; ligt het aan de schijf of NAS, dan niet de hele lijst aflopen
            screen.failures += 1
            Qt.callLater(() => { if (screen.failures < 4) screen.next(true); else screen.stop() })
        }
    }

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#3a1428" }
            GradientStop { position: 0.6; color: "#0b0c0f" }
        }
    }
    MouseArea { anchors.fill: parent }     // klikken niet doorlaten naar de startpagina

    // --- Bovenaan ---
    Item {
        id: header
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: screen.unit * 5
        anchors.topMargin: screen.unit * 4
        height: screen.unit * 7
        Text {
            id: title
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, screen.width * 0.3)
            elide: Text.ElideRight
            textFormat: Text.PlainText
            color: "white"
            font.pixelSize: (screen.unit * 4) * appModel.fontScale
            font.weight: Font.DemiBold
            text: screen.artist !== "" ? screen.artist : qsTr("Mijn muziek")
        }
        Row {
            id: buttons
            anchors.left: title.right
            anchors.leftMargin: screen.unit * 4
            anchors.verticalCenter: parent.verticalCenter
            spacing: screen.unit * 1.5
            PillButton {
                id: albumsButton
                unit: screen.unit; text: qsTr("Albums"); checked: screen.view === "albums"
                onClicked: screen.show("albums")
                KeyNavigation.right: artistsButton
            }
            PillButton {
                id: artistsButton
                unit: screen.unit; text: qsTr("Artiesten"); checked: screen.view === "artists"
                onClicked: screen.show("artists")
                KeyNavigation.right: mixButton
            }
            PillButton {
                id: mixButton
                unit: screen.unit; text: qsTr("Alles door elkaar"); icon: "\uE8B1"
                enabled: music.trackCount > 0
                onClicked: screen.mixAll()
                KeyNavigation.right: foldersButton
            }
            PillButton {
                id: foldersButton
                unit: screen.unit; text: qsTr("Mappen…"); icon: "\uE8B7"
                visible: !profiles.kids
                onClicked: screen.openFolders()
            }
        }
        Text {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            textFormat: Text.PlainText
            color: "#c4a9b6"
            font.pixelSize: (screen.unit * 2) * appModel.fontScale
            text: music.scanning && music.trackCount === 0 ? qsTr("Zoeken… %1 nummers").arg(music.found) : qsTr("%1 nummers").arg(music.trackCount)
        }
        Keys.onDownPressed: screen.focusMain()
    }

    // --- Albums of artiesten ---
    GridView {
        id: grid
        readonly property int columns: Math.max(3, Math.floor(width / (screen.unit * 25)))
        anchors.top: header.bottom
        anchors.topMargin: screen.unit * 2
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: bar.top
        anchors.leftMargin: screen.unit * 4
        anchors.rightMargin: screen.unit * 4
        visible: screen.album === null
        clip: true
        cellWidth: width / columns
        cellHeight: cellWidth + screen.unit * 7 * appModel.fontScale
        cacheBuffer: cellHeight
        model: screen.items
        highlightMoveDuration: 120
        delegate: Item {
            id: cell
            required property int index
            required property var modelData
            readonly property bool current: GridView.isCurrentItem && grid.activeFocus
            readonly property bool byArtist: screen.view === "artists" && screen.artist === ""
            width: grid.cellWidth
            height: grid.cellHeight
            Rectangle {
                anchors.fill: parent
                anchors.margins: screen.unit * 0.8
                radius: screen.unit * 1.2
                color: cell.current ? "#ad1457" : "transparent"
                Rectangle {
                    id: art
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.margins: screen.unit * 0.8
                    height: width
                    radius: screen.unit * 0.8
                    color: "#2b2026"
                    clip: true
                    Text {
                        anchors.centerIn: parent
                        visible: picture.status !== Image.Ready
                        textFormat: Text.PlainText
                        font.family: "Segoe MDL2 Assets"
                        font.pixelSize: screen.unit * 6
                        color: "#7d5a6b"
                        text: cell.byArtist ? "\uE77B" : "\uE8D6"
                    }
                    Image {
                        id: picture
                        anchors.fill: parent
                        source: cell.modelData.cover || ""
                        sourceSize.width: 400
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                    }
                }
                Column {
                    anchors.top: art.bottom
                    anchors.topMargin: screen.unit * 0.7
                    anchors.left: art.left
                    anchors.right: art.right
                    Text {
                        width: parent.width
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: "white"
                        font.pixelSize: (screen.unit * 2.1) * appModel.fontScale
                        font.weight: Font.DemiBold
                        text: cell.modelData.title
                    }
                    Text {
                        width: parent.width
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: cell.current ? "#f3dbe5" : "#a8acb3"
                        font.pixelSize: (screen.unit * 1.8) * appModel.fontScale
                        text: cell.byArtist ? (cell.modelData.count === 1 ? qsTr("1 album") : qsTr("%1 albums").arg(cell.modelData.count))
                                            : [cell.modelData.artist, cell.modelData.year].filter(t => t).join("  ·  ")
                    }
                }
            }
            MouseArea {
                anchors.fill: parent
                onClicked: { grid.currentIndex = cell.index; grid.forceActiveFocus(); screen.choose(cell.index) }
            }
        }
        Keys.onReturnPressed: screen.choose(currentIndex)
        Keys.onEnterPressed: screen.choose(currentIndex)
        Keys.onUpPressed: (event) => {
            if (currentIndex < columns) (screen.view === "artists" ? artistsButton : albumsButton).forceActiveFocus()
            else event.accepted = false
        }
    }

    Text {
        anchors.centerIn: grid
        visible: screen.album === null && screen.items.length === 0
        width: screen.width * 0.6
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: "#c4c7cc"
        font.pixelSize: (screen.unit * 2.8) * appModel.fontScale
        text: music.scanning ? qsTr("Muziek zoeken…") : qsTr("Geen muziek gevonden. Kies bij Mappen de map waar je muziek staat.")
    }

    // --- Eén album ---
    Item {
        anchors.fill: grid
        visible: screen.album !== null
        Column {
            id: side
            width: parent.width * 0.26
            anchors.left: parent.left
            anchors.leftMargin: screen.unit
            spacing: screen.unit * 1.5
            Rectangle {
                width: parent.width * 0.9
                height: width
                radius: screen.unit
                color: "#2b2026"
                clip: true
                Image {
                    anchors.fill: parent
                    source: screen.album ? screen.album.cover || "" : ""
                    sourceSize.width: 700
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                }
            }
            Text {
                width: parent.width
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                color: "white"
                font.pixelSize: (screen.unit * 3) * appModel.fontScale
                font.weight: Font.DemiBold
                text: screen.album ? screen.album.title : ""
            }
            Text {
                width: parent.width
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: "#d9b6c6"
                font.pixelSize: (screen.unit * 2.2) * appModel.fontScale
                text: screen.album ? [screen.album.artist, screen.album.year].filter(t => t).join("  ·  ") : ""
            }
        }
        ListView {
            id: list
            anchors.left: side.right
            anchors.leftMargin: screen.unit * 3
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            clip: true
            spacing: screen.unit * 0.6
            model: screen.tracks
            highlightMoveDuration: 120
            delegate: Rectangle {
                id: row
                required property int index
                required property var modelData
                readonly property bool chosen: ListView.isCurrentItem && list.activeFocus
                readonly property bool sounding: screen.current !== null && screen.current.url === modelData.url
                width: list.width
                height: screen.unit * 6.4 * appModel.fontScale
                radius: screen.unit * 0.9
                color: chosen ? "#ad1457" : "#1affffff"
                Text {
                    id: number
                    anchors.left: parent.left
                    anchors.leftMargin: screen.unit * 2
                    anchors.verticalCenter: parent.verticalCenter
                    width: screen.unit * 5
                    textFormat: Text.PlainText
                    color: row.sounding ? "#ff80ab" : "#b9bdc4"
                    font.pixelSize: (screen.unit * 2.2) * appModel.fontScale
                    text: row.sounding ? (screen.playing ? "▶" : "⏸") : row.modelData.track > 0 ? row.modelData.track : row.index + 1
                }
                Text {
                    anchors.left: number.right
                    anchors.right: by.left
                    anchors.rightMargin: screen.unit * 2
                    anchors.verticalCenter: parent.verticalCenter
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    color: "white"
                    font.pixelSize: (screen.unit * 2.3) * appModel.fontScale
                    font.weight: row.sounding ? Font.Bold : Font.Normal
                    text: row.modelData.title
                }
                Text {
                    id: by
                    anchors.right: parent.right
                    anchors.rightMargin: screen.unit * 2
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, row.width * 0.35)
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    color: row.chosen ? "#f3dbe5" : "#a8acb3"
                    font.pixelSize: (screen.unit * 1.9) * appModel.fontScale
                    text: screen.album && row.modelData.artist !== screen.album.artist ? row.modelData.artist : ""
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: { list.currentIndex = row.index; list.forceActiveFocus(); list.start() }
                }
            }
            function start() {
                const t = screen.tracks[currentIndex]
                if (t && screen.current && t.url === screen.current.url) screen.toggle()
                else screen.playList(screen.tracks, currentIndex)
            }
            Keys.onReturnPressed: start()
            Keys.onEnterPressed: start()
            Keys.onLeftPressed: screen.seek(-10000)
            Keys.onRightPressed: screen.seek(30000)
        }
    }

    // --- Onderaan: wat er speelt ---
    Rectangle {
        id: bar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: screen.active ? screen.unit * 13 : screen.unit * 7
        color: screen.active ? "#e016181d" : "transparent"
        Image {
            id: barCover
            visible: screen.active
            anchors.left: parent.left
            anchors.leftMargin: screen.unit * 5
            anchors.verticalCenter: parent.verticalCenter
            width: screen.unit * 9
            height: width
            source: screen.current ? screen.current.cover || "" : ""
            sourceSize.width: 200
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }
        Column {
            visible: screen.active
            anchors.left: barCover.right
            anchors.leftMargin: screen.unit * 2
            anchors.verticalCenter: parent.verticalCenter
            width: screen.width * 0.45
            spacing: screen.unit * 0.9
            Text {
                width: parent.width
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: "white"
                font.pixelSize: (screen.unit * 2.4) * appModel.fontScale
                font.weight: Font.DemiBold
                text: screen.current ? (screen.playing ? "▶  " : "⏸  ") + screen.current.title + (screen.current.artist ? "  ·  " + screen.current.artist : "") : ""
            }
            Row {
                spacing: screen.unit * 1.5
                Text {
                    textFormat: Text.PlainText
                    color: "#c4c7cc"
                    font.pixelSize: (screen.unit * 1.8) * appModel.fontScale
                    text: screen.fmt(player.position) + (player.duration > 0 ? " / " + screen.fmt(player.duration) : "") + (screen.shuffle ? "   ·   " + qsTr("door elkaar") : "")
                }
            }
            Rectangle {
                width: parent.width
                height: screen.unit * 0.6
                radius: height / 2
                color: "#40ffffff"
                Rectangle {
                    width: player.duration > 0 ? parent.width * Math.min(1, player.position / player.duration) : 0
                    height: parent.height
                    radius: height / 2
                    color: "#ff80ab"
                }
            }
        }
        HintBar {
            anchors.right: parent.right
            anchors.rightMargin: screen.unit * 5
            anchors.verticalCenter: parent.verticalCenter
            unit: screen.unit * 0.8
            items: screen.active ? [
                { pad: "", key: "⏯", label: qsTr("Pauze") },
                { pad: "RB", key: "N", label: qsTr("Volgende") },
                { pad: "Y", key: "S", label: qsTr("Door elkaar") },
                { pad: "X", key: "X", label: qsTr("Stoppen") },
                { pad: "B", key: qsTr("Esc"), label: qsTr("Terug") }
            ] : [{ pad: "A", key: qsTr("Enter"), label: qsTr("Openen") }, { pad: "B", key: qsTr("Esc"), label: qsTr("Terug") }]
        }
    }

    Keys.onEscapePressed: back()
    Keys.onBackPressed: back()
    Keys.onSpacePressed: toggle()
    Keys.onMenuPressed: stop()             // X op de controller
    Keys.onPressed: (event) => {
        event.accepted = true
        if (mediaKey(event.key)) return
        if (event.key === Qt.Key_N || event.key === Qt.Key_R || event.key === Qt.Key_PageDown) next(false)
        else if (event.key === Qt.Key_P || event.key === Qt.Key_PageUp) previous()
        else if (event.key === Qt.Key_S || event.key === Qt.Key_I) toggleShuffle()
        else if (event.key === Qt.Key_X || event.key === Qt.Key_Delete) stop()
        else event.accepted = false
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
    Timer { id: messageTimer; interval: 3000 }
}
