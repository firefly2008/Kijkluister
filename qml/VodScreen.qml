// Films en series van de tv-aanbieder (4.27.1): bladeren per categorie, zoeken, details en afspelen.
// Staat in LibraryScreen.qml; de gegevens komen uit vod.cpp.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: vs

    property real unit: 10
    property var detail: null           // gekozen film of serie
    property bool loadingDetail: false
    property var progress: ({})
    property bool direct: false         // rechtstreeks bij een titel geopend (zoeken): Terug sluit alles
    readonly property var episodes: detail && detail.episodes ? detail.episodes : []
    readonly property bool playing: player.isOpen
    readonly property var player: vodPlayer
    readonly property var downloadList: downloadPanel
    readonly property var shown: detail !== null ? detail : (vod.kind, vod.count, vod.itemAt(grid.currentIndex))
    readonly property var sortModes: ["added", "title", "year", "rating"]
    signal closed()
    signal setupRequested()             // eigen mappen kiezen

    anchors.fill: parent
    visible: false
    z: 30

    Binding { target: downloads; property: "hideAdult"; value: parental.enabled && !parental.unlocked }
    // Veel abonnementen staan maar één verbinding toe: kijken en opnemen gaan voor
    Binding { target: downloads; property: "hold"; value: iptvScreen.playing || recorder.recording || deviceStream.active || channelTest.running || (vodPlayer.isOpen && !vodPlayer.local) }
    Binding { target: vod; property: "hideAdult"; value: parental.enabled && !parental.unlocked }

    function open(kind, item) {
        direct = !!item
        detail = null
        visible = true
        vod.sort = appModel.setting("vodSort", "added")
        vod.open(kind)
        grid.currentIndex = 0
        if (item) showDetail(item)
        else grid.forceActiveFocus()
        console.info("Vod screen", kind, vod.count, "titles")
    }
    function shut() {
        vodPlayer.shutDown()
        downloadMenu.visible = false
        downloadPanel.visible = false
        searchBox.visible = false
        detail = null
        visible = false
    }
    function back() {
        if (vodPlayer.isOpen) vodPlayer.back()
        else if (downloadMenu.visible) downloadMenu.close()
        else if (downloadPanel.visible) downloadPanel.back()
        else if (searchBox.visible) searchBox.close()
        else if (detail !== null && !direct) {
            detail = null
            grid.forceActiveFocus()
        } else {
            shut()
            closed()
        }
    }

    // "Alles" en "Verder kijken" komen uit vod.cpp; de rest zijn namen van de aanbieder
    function categoryLabel(name) {
        return name === "Alles" ? qsTr("Alles") : name === "Verder kijken" ? qsTr("Verder kijken") : name
    }
    function sortLabel(mode) {
        return mode === "title" ? qsTr("Titel") : mode === "year" ? qsTr("Jaar") : mode === "rating" ? qsTr("Score") : qsTr("Nieuw toegevoegd")
    }
    function metaLine(item) {
        if (!item || !item.title) return ""
        const parts = []
        if (item.rating > 0) parts.push("★ " + Number(item.rating).toFixed(1))
        if (item.year) parts.push(item.year)
        if (item.runtime) parts.push(qsTr("%1 min").arg(item.runtime))
        if (item.episodes) parts.push(item.episodes.length + (item.episodes.length === 1 ? qsTr(" aflevering") : qsTr(" afleveringen")))
        if (item.genres) parts.push(item.genres)
        else if (item.category) parts.push(item.category)
        return parts.join("    ·    ")
    }

    function showDetail(item) {
        if (!item || !item.key) return
        detail = item
        loadingDetail = true
        progress = vod.progressFor(item)
        vod.loadDetails(item)
        playButton.forceActiveFocus()
    }
    Connections {
        target: vod
        function onDetailsReady(item) {
            if (vs.detail === null || item.key !== vs.detail.key) return
            vs.loadingDetail = false
            vs.detail = item
            const i = vs.resumeIndex()
            episodeList.currentIndex = i
            episodeList.positionViewAtIndex(i, ListView.Contain)
            console.info("Vod detail", item.kind, "episodes", vs.episodes.length)
        }
    }
    // Aflevering waar je was, of de volgende als die uit is
    function resumeIndex() {
        const i = episodes.findIndex(e => e.id === progress.episode)
        if (i < 0) return 0
        return progress.finished ? Math.min(i + 1, episodes.length - 1) : i
    }
    readonly property bool canResume: detail !== null && progress.position > 5
    function play(fromStart) {
        if (!detail) return
        if (detail.kind !== "show") vodPlayer.play(detail, {}, fromStart ? 0 : progress.position || 0)
        else if (episodes.length > 0) playEpisode(resumeIndex(), fromStart)
    }
    function playEpisode(index, fromStart) {
        const e = episodes[index]
        if (!e) return
        episodeList.currentIndex = index
        vodPlayer.play(detail, e, !fromStart && progress.episode === e.id && !progress.finished ? progress.position || 0 : 0)
    }
    function afterPlaying() {
        if (downloadPanel.visible) {
            downloadPanel.focusList()
            return
        }
        progress = detail ? vod.progressFor(detail) : ({})
        if (episodes.length > 0) episodeList.forceActiveFocus()
        else playButton.forceActiveFocus()
    }
    // --- Downloaden om zonder internet te kijken ---
    function stateLabel(state) {
        return state === "done" ? qsTr("gedownload") : state === "active" ? qsTr("wordt gedownload") : state === "waiting" ? qsTr("in de wachtrij") : ""
    }
    function askDownload(index) {
        if (!detail) return
        const entries = []
        if (detail.kind !== "show") {
            entries.push({ label: qsTr("Downloaden"), action: "film" })
        } else {
            const e = episodes[index]
            if (!e) return
            const season = episodes.filter(x => x.season === e.season)
            entries.push({ label: qsTr("Aflevering ") + e.code, action: "episode:" + index })
            entries.push({ label: qsTr("Seizoen %1 (%2 afleveringen)").arg(e.season).arg(season.length), action: "season:" + e.season })
        }
        entries.push({ label: qsTr("Downloads bekijken"), action: "list" })
        entries.push({ label: qsTr("Terug"), action: "" })
        downloadMenu.open(detail.title, entries, episodes.length > 0 && episodeList.activeFocus ? episodeList : downloadButton,
                          qsTr("Download alleen als je abonnement dat toestaat. Het bestand komt in de map %1. Beveiligde titels kunnen niet.").arg(downloads.folder))
    }
    function handleDownload(action) {
        if (action === "list") {
            downloadPanel.open()
            return
        }
        if (!detail || action === "") return
        const wanted = action === "film" ? [{}] : action.startsWith("episode:") ? [episodes[parseInt(action.slice(8))]]
                     : episodes.filter(e => e.season === parseInt(action.slice(7)))
        let added = 0
        for (const e of wanted) if (downloads.add(detail, e)) added += 1
        root.showToast(added === 0 ? qsTr("Staat al bij je downloads") : added === 1 ? qsTr("Download toegevoegd") : qsTr("%1 downloads toegevoegd").arg(added), 4000)
    }
    function playDownload(job) {
        const p = vod.progressFor(job.item)
        const same = !job.episode.id || (p.episode === job.episode.id && !p.finished)
        vodPlayer.play(job.item, job.episode, same ? p.position || 0 : 0)
    }
    Connections {
        target: downloads
        function onDone(title) { root.showToast(qsTr("Download klaar: ") + title, 5000) }
        function onFailed(title, reason) { root.showToast(qsTr("Download mislukt: ") + title + ". " + reason, 7000) }
    }

    function choose(index) {
        const name = vod.categories[index]
        if (name === undefined) return
        vod.category = name
        grid.currentIndex = 0
        grid.forceActiveFocus()
    }

    // --- Achtergrond ---
    Rectangle { anchors.fill: parent; color: "#0b0c0f" }
    MouseArea { anchors.fill: parent }        // niets doorlaten naar de bibliotheek eronder
    Image {
        anchors.fill: parent
        source: vs.detail ? (vs.detail.backdrop || "") : ""
        sourceSize.width: 1920
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        opacity: status === Image.Ready ? 0.45 : 0
        Behavior on opacity { NumberAnimation { duration: 300 } }
    }

    // =====================================================================
    // Overzicht
    // =====================================================================
    Item {
        anchors.fill: parent
        visible: vs.detail === null

        Rectangle {
            id: sidebar
            width: vs.unit * 34
            height: parent.height
            color: "#c0101216"

            Text {
                textFormat: Text.PlainText
                id: sidebarTitle
                x: vs.unit * 4
                y: vs.unit * 4
                width: parent.width - vs.unit * 6
                elide: Text.ElideRight
                color: "white"
                font.pixelSize: (vs.unit * 3) * appModel.fontScale
                font.weight: Font.DemiBold
                text: qsTr("Tv-aanbieder")
            }
            Row {
                id: kinds
                x: vs.unit * 4
                anchors.top: sidebarTitle.bottom
                anchors.topMargin: vs.unit * 2.5
                spacing: vs.unit
                FocusButton {
                    id: moviesButton
                    unit: vs.unit * 0.75
                    text: qsTr("Films")
                    checked: vod.kind === "movie"
                    onClicked: vs.switchKind("movie")
                    KeyNavigation.right: showsButton
                    KeyNavigation.down: categoryList
                }
                FocusButton {
                    id: showsButton
                    unit: vs.unit * 0.75
                    text: qsTr("Series")
                    checked: vod.kind === "show"
                    onClicked: vs.switchKind("show")
                    Keys.onRightPressed: grid.forceActiveFocus()
                    KeyNavigation.left: moviesButton
                    KeyNavigation.down: categoryList
                }
            }
            ListView {
                id: categoryList
                anchors.top: kinds.bottom
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: vs.unit * 2
                clip: true
                keyNavigationEnabled: true
                highlightMoveDuration: 120
                model: vod.categories
                delegate: Rectangle {
                    id: categoryRow
                    required property int index
                    required property string modelData
                    readonly property bool current: categoryList.activeFocus && categoryList.currentIndex === index
                    width: categoryList.width
                    height: vs.unit * 5.6
                    radius: height / 2
                    color: current ? "#e8eaed" : modelData === vod.category && vod.search === "" ? "#2a2d33" : "transparent"
                    Text {
                        textFormat: Text.PlainText
                        anchors.verticalCenter: parent.verticalCenter
                        x: vs.unit * 2
                        width: parent.width - vs.unit * 4
                        elide: Text.ElideRight
                        color: categoryRow.current ? "#111318" : "white"
                        font.pixelSize: (vs.unit * 2.2) * appModel.fontScale
                        text: vs.categoryLabel(categoryRow.modelData)
                    }
                    MouseArea { anchors.fill: parent; onClicked: { categoryList.currentIndex = categoryRow.index; vs.choose(categoryRow.index) } }
                }
                Keys.onReturnPressed: vs.choose(currentIndex)
                Keys.onEnterPressed: vs.choose(currentIndex)
                Keys.onRightPressed: grid.forceActiveFocus()
                Keys.onUpPressed: (event) => {
                    if (currentIndex <= 0) (vod.kind === "show" ? showsButton : moviesButton).forceActiveFocus()
                    else event.accepted = false
                }
            }
        }

        Column {
            id: hero
            anchors.left: sidebar.right
            anchors.right: parent.right
            anchors.leftMargin: vs.unit * 4
            anchors.rightMargin: vs.unit * 4
            y: vs.unit * 4
            spacing: vs.unit
            Text {
                textFormat: Text.PlainText
                width: parent.width
                elide: Text.ElideRight
                color: "white"
                font.pixelSize: (vs.unit * 4.6) * appModel.fontScale
                font.weight: Font.DemiBold
                text: vs.shown && vs.shown.title ? vs.shown.title : " "
            }
            Text {
                textFormat: Text.PlainText
                width: parent.width
                elide: Text.ElideRight
                color: "#d0d3d8"
                font.pixelSize: (vs.unit * 2.2) * appModel.fontScale
                text: vs.metaLine(vs.shown) || " "
            }
            Row {
                spacing: vs.unit * 1.2
                FocusButton {
                    id: searchButton
                    unit: vs.unit * 0.75
                    checked: vod.search !== ""
                    text: vod.search !== "" ? "\u201C" + vod.search + "\u201D" : qsTr("Zoeken")
                    onClicked: searchBox.open()
                    Keys.onLeftPressed: categoryList.forceActiveFocus()
                    KeyNavigation.right: sortButton
                    KeyNavigation.down: grid
                }
                FocusButton {
                    id: sortButton
                    unit: vs.unit * 0.75
                    text: qsTr("Sorteren: ") + vs.sortLabel(vod.sort)
                    onClicked: {
                        vod.sort = vs.sortModes[(vs.sortModes.indexOf(vod.sort) + 1) % vs.sortModes.length]
                        appModel.setSetting("vodSort", vod.sort)
                        grid.currentIndex = 0
                    }
                    KeyNavigation.left: searchButton
                    KeyNavigation.right: reloadButton
                    KeyNavigation.down: grid
                }
                FocusButton {
                    id: reloadButton
                    unit: vs.unit * 0.75
                    text: qsTr("Bijwerken")
                    onClicked: vod.reload()
                    KeyNavigation.left: sortButton
                    KeyNavigation.right: downloadsButton
                    KeyNavigation.down: grid
                }
                FocusButton {
                    id: downloadsButton
                    unit: vs.unit * 0.75
                    text: qsTr("Downloads") + (downloads.count > 0 ? " (" + downloads.count + ")" : "")
                    onClicked: downloadPanel.open()
                    KeyNavigation.left: reloadButton
                    KeyNavigation.right: foldersButton.visible ? foldersButton : null
                    KeyNavigation.down: grid
                }
                FocusButton {
                    id: foldersButton
                    unit: vs.unit * 0.75
                    visible: !library.configured
                    text: qsTr("Eigen mappen kiezen")
                    onClicked: vs.setupRequested()
                    KeyNavigation.left: downloadsButton
                    KeyNavigation.down: grid
                }
                Text {
                    textFormat: Text.PlainText
                    anchors.verticalCenter: parent.verticalCenter
                    color: "#9fb4d0"
                    font.pixelSize: (vs.unit * 2) * appModel.fontScale
                    text: vod.status !== "" ? vod.status : vod.count > 0 ? qsTr("%1 titels").arg(vod.count) : ""
                }
            }
        }

        GridView {
            id: grid
            anchors.left: sidebar.right
            anchors.right: parent.right
            anchors.top: hero.bottom
            anchors.bottom: parent.bottom
            anchors.margins: vs.unit * 2
            readonly property int columns: Math.max(4, Math.round(width / (vs.unit * 22)))
            cellWidth: Math.floor(width / columns)
            cellHeight: Math.floor(cellWidth * 1.66)
            clip: true
            focus: true
            keyNavigationEnabled: true
            highlightMoveDuration: 150
            model: vod
            onCountChanged: if (currentIndex < 0 && count > 0) currentIndex = 0
            delegate: PosterTile {
                fontSize: vs.unit * 1.9
                width: grid.cellWidth
                height: grid.cellHeight
                selected: grid.activeFocus && grid.currentIndex === index
                onActivated: { grid.currentIndex = index; vs.showDetail(vod.itemAt(index)) }
                onHovered: if (!searchBox.visible && vs.detail === null) { grid.currentIndex = index; grid.forceActiveFocus() }
            }
            Keys.onReturnPressed: vs.showDetail(vod.itemAt(currentIndex))
            Keys.onEnterPressed: vs.showDetail(vod.itemAt(currentIndex))
            Keys.onUpPressed: (event) => {
                if (currentIndex < columns) searchButton.forceActiveFocus()
                else event.accepted = false
            }
            Keys.onLeftPressed: (event) => {
                if (count === 0 || currentIndex % columns === 0) {
                    categoryList.currentIndex = Math.max(0, vod.categories.indexOf(vod.category))
                    categoryList.forceActiveFocus()
                } else event.accepted = false
            }
            Keys.onPressed: (event) => {
                if (event.text.length === 1 && /[0-9A-Za-z\u00C0-\u024F]/.test(event.text) && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier))) {
                    searchBox.open(vod.search + event.text)
                    event.accepted = true
                }
            }
            Text {
                textFormat: Text.PlainText
                anchors.centerIn: parent
                width: parent.width * 0.8
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                visible: grid.count === 0
                color: "#9fb4d0"
                font.pixelSize: (vs.unit * 2.6) * appModel.fontScale
                text: vod.status !== "" ? vod.status : vod.search !== "" ? qsTr("Niets gevonden.")
                      : vod.kind === "show" ? qsTr("Je aanbieder heeft geen series.") : qsTr("Je aanbieder heeft geen films.")
            }
        }
    }
    function switchKind(kind) {
        vod.open(kind)
        grid.currentIndex = 0
    }

    // =====================================================================
    // Film of serie
    // =====================================================================
    Item {
        anchors.fill: parent
        visible: vs.detail !== null

        Rectangle {
            id: poster
            x: vs.unit * 6
            y: vs.unit * 7
            width: vs.unit * 31
            height: width * 1.5
            radius: vs.unit
            color: "#22252b"
            Text {
                textFormat: Text.PlainText
                anchors.centerIn: parent
                width: parent.width * 0.85
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                visible: posterImage.status !== Image.Ready
                color: "white"
                font.pixelSize: (vs.unit * 3) * appModel.fontScale
                text: vs.detail ? vs.detail.title : ""
            }
            Image {
                id: posterImage
                anchors.fill: parent
                source: vs.detail ? (vs.detail.poster || "") : ""
                sourceSize.width: 500
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
            }
        }
        Column {
            id: info
            anchors.left: poster.right
            anchors.right: parent.right
            anchors.top: poster.top
            anchors.leftMargin: vs.unit * 5
            anchors.rightMargin: vs.unit * 6
            spacing: vs.unit * 1.4
            Text {
                textFormat: Text.PlainText
                width: parent.width
                elide: Text.ElideRight
                color: "white"
                font.pixelSize: (vs.unit * 5.4) * appModel.fontScale
                font.weight: Font.DemiBold
                text: vs.detail ? vs.detail.title : ""
            }
            Text {
                textFormat: Text.PlainText
                width: parent.width
                elide: Text.ElideRight
                color: "#d0d3d8"
                font.pixelSize: (vs.unit * 2.2) * appModel.fontScale
                text: vs.metaLine(vs.detail)
            }
            Text {
                textFormat: Text.PlainText
                width: parent.width
                wrapMode: Text.Wrap
                maximumLineCount: vs.episodes.length > 0 ? 3 : 8
                elide: Text.ElideRight
                color: "#e8eaed"
                lineHeight: 1.15
                font.pixelSize: (vs.unit * 2.3) * appModel.fontScale
                text: !vs.detail ? "" : vs.loadingDetail ? qsTr("Laden…")
                      : vs.detail.overview || (vs.detail.failed ? qsTr("Je aanbieder geeft nu geen informatie over deze titel.") : qsTr("Geen beschrijving."))
            }
            Text {
                textFormat: Text.PlainText
                width: parent.width
                visible: text !== ""
                elide: Text.ElideRight
                color: "#b8bcc4"
                font.pixelSize: (vs.unit * 2) * appModel.fontScale
                text: vs.detail && vs.detail.castText ? qsTr("Met: ") + vs.detail.castText : ""
            }
            Row {
                spacing: vs.unit * 1.5
                FocusButton {
                    id: playButton
                    unit: vs.unit
                    enabled: vs.detail !== null && (vs.detail.kind !== "show" || vs.episodes.length > 0)
                    opacity: enabled ? 1 : 0.5
                    text: {
                        const e = vs.detail && vs.detail.kind === "show" ? vs.episodes[vs.resumeIndex()] : null
                        const code = e && vs.progress.episode ? "  " + e.code : ""
                        return vs.canResume ? qsTr("Verder kijken") + code + qsTr(" vanaf ") + vodPlayer.clock(vs.progress.position * 1000) : qsTr("▶  Afspelen") + code
                    }
                    onClicked: vs.play(false)
                    KeyNavigation.right: beginButton.visible ? beginButton : trailerButton
                    KeyNavigation.down: episodeList.visible ? episodeList : null
                }
                FocusButton {
                    id: beginButton
                    unit: vs.unit
                    visible: vs.canResume
                    text: qsTr("Vanaf het begin")
                    onClicked: vs.play(true)
                    KeyNavigation.left: playButton
                    KeyNavigation.right: trailerButton
                    KeyNavigation.down: episodeList.visible ? episodeList : null
                }
                FocusButton {
                    id: trailerButton
                    unit: vs.unit
                    text: qsTr("Trailer")
                    onClicked: library.findTrailer({ kind: vs.detail.kind, title: vs.detail.title, year: String(vs.detail.year || "") })
                    KeyNavigation.left: beginButton.visible ? beginButton : playButton
                    KeyNavigation.right: downloadButton
                    KeyNavigation.down: episodeList.visible ? episodeList : null
                }
                FocusButton {
                    id: downloadButton
                    unit: vs.unit
                    enabled: playButton.enabled && !vs.loadingDetail
                    opacity: enabled ? 1 : 0.5
                    readonly property string label: vs.detail && vs.detail.kind !== "show" ? vs.stateLabel((downloads.openCount, downloads.count, downloads.stateOf(vs.detail))) : ""
                    text: label !== "" ? "⭳  " + label : qsTr("Downloaden")
                    onClicked: vs.askDownload(Math.max(0, episodeList.currentIndex))
                    KeyNavigation.left: trailerButton
                    KeyNavigation.down: episodeList.visible ? episodeList : null
                }
            }
        }

        ListView {
            id: episodeList
            anchors.left: info.left
            anchors.right: info.right
            anchors.top: info.bottom
            anchors.bottom: parent.bottom
            anchors.topMargin: vs.unit * 3
            anchors.bottomMargin: vs.unit * 3
            visible: vs.episodes.length > 0
            clip: true
            spacing: vs.unit * 0.8
            keyNavigationEnabled: true
            highlightMoveDuration: 120
            model: vs.episodes
            delegate: Rectangle {
                id: row
                required property int index
                required property var modelData
                readonly property bool current: episodeList.activeFocus && episodeList.currentIndex === index
                readonly property string download: {
                    const label = vs.detail ? vs.stateLabel((downloads.openCount, downloads.count, downloads.stateOf(vs.detail, modelData))) : ""
                    return label !== "" ? "   ·   ⭳ " + label : ""
                }
                width: episodeList.width
                height: vs.unit * (current && modelData.overview ? 9.6 : 5.8)
                radius: vs.unit
                color: current ? "#e8eaed" : "#30ffffff"
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    x: vs.unit * 2
                    width: parent.width - vs.unit * 4
                    Text {
                        textFormat: Text.PlainText
                        width: parent.width
                        elide: Text.ElideRight
                        color: row.current ? "#111318" : "white"
                        font.pixelSize: (vs.unit * 2.3) * appModel.fontScale
                        text: (vs.progress.episode === row.modelData.id ? (vs.progress.finished ? "✓  " : "▶  ") : "") + row.modelData.code
                              + (row.modelData.title ? "   " + row.modelData.title : "") + row.download + (row.modelData.runtime ? "   ·   " + qsTr("%1 min").arg(row.modelData.runtime) : "")
                    }
                    Text {
                        textFormat: Text.PlainText
                        width: parent.width
                        visible: row.current && !!row.modelData.overview
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        color: "#3a3f48"
                        font.pixelSize: (vs.unit * 1.8) * appModel.fontScale
                        text: row.modelData.overview || ""
                    }
                }
                MouseArea { anchors.fill: parent; onClicked: vs.playEpisode(row.index, false) }
            }
            Keys.onReturnPressed: vs.playEpisode(currentIndex, false)
            Keys.onEnterPressed: vs.playEpisode(currentIndex, false)
            Keys.onMenuPressed: vs.askDownload(currentIndex)
            Keys.onUpPressed: (event) => {
                if (currentIndex <= 0) playButton.forceActiveFocus()
                else event.accepted = false
            }
        }
    }

    // --- Zoeken met het schermtoetsenbord; resultaten lopen mee ---
    FocusScope {
        id: searchBox
        anchors.fill: parent
        visible: false
        z: 20
        function open(start) {
            field.text = start !== undefined ? start : vod.search
            visible = true
            vod.search = field.text
            keyboard.forceActiveFocus()
        }
        function close() {
            visible = false
            grid.currentIndex = 0
            grid.forceActiveFocus()
        }
        Rectangle {
            anchors.fill: parent
            color: "#d90b0c0f"
            MouseArea { anchors.fill: parent; onClicked: searchBox.close() }
        }
        Column {
            x: vs.unit * 38
            y: vs.unit * 8
            spacing: vs.unit * 2.5
            Text {
                textFormat: Text.PlainText
                color: "white"
                font.pixelSize: (vs.unit * 3.4) * appModel.fontScale
                font.weight: Font.DemiBold
                text: (vod.kind === "show" ? qsTr("Zoek in series") : qsTr("Zoek in films")) + "   ·   " + vod.count
            }
            Rectangle {
                width: keyboard.width
                height: vs.unit * 7
                radius: vs.unit
                color: "#2a2d33"
                border.color: "#3d6fb4"
                border.width: 2
                TextInput {
                    id: field
                    anchors.fill: parent
                    anchors.margins: vs.unit * 1.5
                    verticalAlignment: TextInput.AlignVCenter
                    color: "white"
                    font.pixelSize: (vs.unit * 3) * appModel.fontScale
                    onTextChanged: if (searchBox.visible) searchDelay.restart()
                }
            }
            // Een grote lijst doorzoeken kost even: niet bij elke letter
            Timer { id: searchDelay; interval: 200; onTriggered: vod.search = field.text }
            OnScreenKeyboard {
                id: keyboard
                unit: vs.unit
                target: field
                focus: true
                onAccepted: searchBox.close()
                onExitRight: searchBox.close()
            }
            Text {
                textFormat: Text.PlainText
                color: "#9fb4d0"
                font.pixelSize: (vs.unit * 2) * appModel.fontScale
                text: qsTr("OK of Terug: naar de resultaten.  Wissen: alles tonen.")
            }
        }
    }

    VodDownloads {
        id: downloadPanel
        unit: vs.unit
        z: 25
        onPlayRequested: (job) => vs.playDownload(job)
        onClosed: if (vs.detail !== null) downloadButton.forceActiveFocus(); else downloadsButton.forceActiveFocus()
    }
    MenuOverlay {
        id: downloadMenu
        z: 35
        onChosen: (action) => vs.handleDownload(action)
    }

    VodPlayer {
        id: vodPlayer
        unit: vs.unit
        z: 40
        onClosed: vs.afterPlaying()
        onEnded: {
            const next = vs.detail && episode.id && !downloadPanel.visible ? vs.episodes.findIndex(e => e.id === episode.id) + 1 : 0
            if (next > 0 && next < vs.episodes.length) {
                vs.progress = ({})
                vs.playEpisode(next, true)
            } else {
                shutDown()
                vs.afterPlaying()
            }
        }
    }
}
