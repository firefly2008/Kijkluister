// Overzicht van films of series, gedeeld door de eigen bibliotheek en de tv-aanbieder: smal menu links,
// groot beeld van de gekozen titel, categorieën als knoppen en daaronder rijen posters (overview) of een raster.
// Vormgeving naar het voorbeeld van MOME (github.com/tpxlegend/mome-movies); er is geen code van overgenomen.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: browser

    property real unit: 10
    property var railItems: []             // [{ label, glyph, action, active }]
    property string credit: ""             // bronvermelding, onderaan het opengeklapte menu
    property string status: ""
    property var chips: []                 // [{ label, key }]
    property string chip: ""               // gekozen knop
    property bool overview: true           // rijen (true) of alles van een categorie in een raster
    property var rows: []                  // [{ title, key }]
    property var itemsFor: (key, limit) => []
    property int revision: 0               // omhoog = rijen opnieuw vullen
    property var gridModel: []
    property var gridItemAt: (index) => null
    property var progressOf: (item) => -1
    property var badgeOf: (item) => ""     // klein label op de poster, bijvoorbeeld een vinkje
    property int badgeRevision: 0          // omhoog = labels opnieuw bepalen
    property var metaFor: (item) => ""
    property var details: null             // meer gegevens bij de gekozen titel (beeld, beschrijving)
    property string emptyText: ""
    property bool hoverSelects: true
    property bool classic: false           // 4.29, de stijl van voor 4.28: vaste lijst met categorieën links en alles in een raster
    property bool wide: false              // liggende vlakken in plaats van posters
    property alias gridIndex: grid.currentIndex
    readonly property alias gridCount: grid.count
    readonly property alias backdrop: art
    readonly property var tools: toolRow
    default property alias toolButtons: extraTools.data
    property var current: null             // titel in het grote beeld
    readonly property var shown: details !== null && current && details.key === current.key ? details : current
    readonly property int rowLimit: 20
    signal railChosen(string action)
    signal chipChosen(string key)
    signal moreRequested(string key)
    signal activated(var item)
    signal menuRequested(var item)         // menuknop, rechtermuisknop of lang indrukken op een poster
    signal typed(string text)

    onRevisionChanged: Qt.callLater(refresh)
    onRowsChanged: { Qt.callLater(restoreRow); Qt.callLater(refresh) }
    onOverviewChanged: Qt.callLater(refresh)

    // Wat er nu gekozen is, ook als de lijst net veranderd is
    function refresh() {
        if (waiting && activeFocus && (overview ? rowList.count : grid.count) > 0) focusContent()
        const item = overview ? (rowList.currentItem ? rowList.currentItem.selectedItem() : null) : gridItemAt(grid.currentIndex)
        if (item && !item.more && item.title) current = item
        else if (overview ? rows.length === 0 : grid.count === 0) current = null
    }
    property bool waiting: false           // de lijst is nog leeg: zodra er iets staat, daarheen
    function focusContent() {
        waiting = false
        if (overview && rowList.count > 0) rowList.forceActiveFocus()
        else if (!overview && grid.count > 0) grid.forceActiveFocus()
        else {
            if (chipList.count > 0 && !classic) chipList.forceActiveFocus()
            else focusRail()
            waiting = true
        }
    }
    function focusRail() {
        waiting = false
        if (classic && catList.count > 0) {
            catList.forceActiveFocus()
            return
        }
        rail.currentIndex = Math.max(0, railItems.findIndex(r => r.active === true))
        rail.forceActiveFocus()
    }
    // Komt er een rij bij of gaat er een weg, dan blijf je op dezelfde rij staan
    function restoreRow() {
        const i = rows.findIndex(r => r.key === rowList.key)
        if (i > 0 && rowList.currentIndex !== i) rowList.currentIndex = i
    }
    function reset() {
        rowList.key = ""
        rowList.places = {}
        rowList.currentIndex = 0
        if (rowList.currentItem) rowList.currentItem.toStart()
        rowList.positionViewAtBeginning()
        grid.currentIndex = 0
        chipList.positionViewAtBeginning()
        refresh()
    }
    function focusChips() {
        if (classic) toolRow.enter()
        else chipList.forceActiveFocus()
    }
    readonly property bool contentFocused: rowList.activeFocus || grid.activeFocus

    MediaBackdrop {
        id: art
        anchors.fill: parent
        source: browser.shown && !browser.classic ? browser.shown.backdrop || "" : ""
        poster: browser.shown && !browser.classic ? browser.shown.poster || "" : ""
        pictureHeight: chipList.y + chipList.height + browser.unit
    }

    // --- Gekozen titel ---
    Column {
        id: hero
        x: browser.unit * (browser.classic ? 39 : 13)
        anchors.bottom: chipList.top
        anchors.bottomMargin: browser.unit * 2.2
        width: browser.classic ? parent.width - x - browser.unit * 4 : parent.width * 0.52
        spacing: browser.unit * 1.3
        readonly property bool large: appModel.fontScale > 1.1
        Text {
            textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
            width: parent.width
            wrapMode: Text.Wrap
            maximumLineCount: hero.large || browser.classic ? 1 : 2
            elide: Text.ElideRight
            color: "white"
            font.pixelSize: (browser.unit * (browser.classic ? 3.8 : 5.4)) * appModel.fontScale
            font.weight: Font.Bold
            lineHeight: 0.95
            text: browser.shown ? browser.shown.title || "" : ""
        }
        Text {
            textFormat: Text.PlainText
            width: parent.width
            visible: text !== ""
            elide: Text.ElideRight
            color: "#e8eaed"
            font.pixelSize: (browser.unit * 2) * appModel.fontScale
            font.weight: Font.DemiBold
            text: browser.shown ? browser.metaFor(browser.shown) : ""
        }
        Text {
            textFormat: Text.PlainText
            width: parent.width
            visible: text !== ""
            wrapMode: Text.Wrap
            maximumLineCount: hero.large ? 1 : 3
            elide: Text.ElideRight
            color: "#d6d9de"
            font.pixelSize: (browser.unit * 2) * appModel.fontScale
            lineHeight: 1.12
            text: browser.shown && !browser.classic ? browser.shown.overview || "" : ""
        }
        Row {
            id: toolRow
            spacing: browser.unit * 1.2
            function buttons() {
                return [watchButton].concat(Array.from(extraTools.children)).filter(b => b.visible && b.enabled && b.clicked !== undefined)
            }
            function move(step) {
                const list = buttons(), i = list.findIndex(b => b.activeFocus) + step
                if (i < 0) browser.focusRail()
                else if (i < list.length) list[i].forceActiveFocus()
            }
            function enter() {
                const list = buttons()
                if (list.length > 0) list[0].forceActiveFocus()
            }
            Keys.onLeftPressed: move(-1)
            Keys.onRightPressed: move(1)
            Keys.onDownPressed: browser.classic ? browser.focusContent() : chipList.forceActiveFocus()
            Keys.onUpPressed: (event) => { event.accepted = true }
            PillButton {
                id: watchButton
                unit: browser.unit * 0.85
                primary: true
                accent: art.accent
                enabled: browser.current !== null
                icon: "\uE768"
                text: qsTr("Bekijken")
                onClicked: browser.activated(browser.current)
            }
            Row {
                id: extraTools
                spacing: toolRow.spacing
            }
        }
    }
    Text {
        textFormat: Text.PlainText
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: browser.unit * 3
        width: Math.min(implicitWidth, parent.width * 0.4)
        elide: Text.ElideRight
        color: "white"
        font.pixelSize: (browser.unit * 1.9) * appModel.fontScale
        text: browser.status
        Rectangle {
            z: -1
            anchors.fill: parent
            anchors.margins: -browser.unit * 1.1
            visible: parent.text !== ""
            radius: height / 2
            color: "#80000000"
        }
    }

    // --- Categorieën ---
    ListView {
        id: chipList
        x: browser.unit * 8
        y: browser.unit * (browser.classic ? 22 : 42)
        width: parent.width - x
        height: browser.classic ? 0 : browser.unit * 5
        visible: !browser.classic
        orientation: ListView.Horizontal
        // Geen leftMargin: die telt niet mee in positionViewAtBeginning
        header: Item { width: browser.unit * 5; height: 1 }
        footer: Item { width: browser.unit * 5; height: 1 }
        spacing: browser.unit
        clip: true
        keyNavigationEnabled: true
        highlightMoveDuration: 120
        preferredHighlightBegin: browser.unit * 12
        preferredHighlightEnd: width - browser.unit * 24
        highlightRangeMode: ListView.ApplyRange
        model: browser.chips
        onActiveFocusChanged: if (activeFocus) currentIndex = Math.max(0, browser.chips.findIndex(c => c.key === browser.chip))
        delegate: PillButton {
            required property var modelData
            required property int index
            unit: browser.unit * 0.8
            accent: art.accent
            checked: modelData.key === browser.chip
            text: modelData.label
            scale: 1
            onClicked: { chipList.currentIndex = index; browser.chipChosen(modelData.key) }
        }
        Keys.onUpPressed: toolRow.enter()
        Keys.onDownPressed: browser.focusContent()
        Keys.onLeftPressed: (event) => {
            if (currentIndex <= 0) browser.focusRail()
            else event.accepted = false
        }
    }

    // --- Rijen ---
    ListView {
        id: rowList
        property string key: ""           // rij waar je het laatst op stond
        property var places: ({})          // per rij de gekozen poster, ook als de rij even weg is
        anchors.left: parent.left
        anchors.leftMargin: browser.unit * (browser.classic ? 34 : 8)
        anchors.right: parent.right
        anchors.top: chipList.bottom
        anchors.topMargin: browser.unit * 1.8
        anchors.bottom: parent.bottom
        visible: browser.overview
        focus: browser.overview
        clip: true
        keyNavigationEnabled: true
        highlightMoveDuration: 200
        highlightRangeMode: ListView.ApplyRange
        preferredHighlightBegin: 0
        preferredHighlightEnd: Math.min(height, browser.unit * 40)
        bottomMargin: browser.unit * 3
        model: browser.rows
        onCurrentItemChanged: Qt.callLater(browser.refresh)
        Keys.onUpPressed: (event) => {
            if (currentIndex <= 0) browser.focusChips()
            else event.accepted = false
        }
        delegate: FocusScope {
            id: section
            required property var modelData
            required property int index
            readonly property var items: {
                browser.revision
                const list = browser.itemsFor(modelData.key, browser.rowLimit + 1)
                return list.length > browser.rowLimit ? list.slice(0, browser.rowLimit).concat([{ more: true, title: qsTr("Alles bekijken") }]) : list
            }
            function selectedItem() { return items[posters.currentIndex] || null }
            function toStart() { posters.currentIndex = 0; posters.positionViewAtBeginning() }
            width: rowList.width
            height: rowTitle.height + posters.height + browser.unit * 3.2
            onItemsChanged: posters.currentIndex = Math.min(rowList.places[modelData.key] || 0, Math.max(0, items.length - 1))

            Text {
                id: rowTitle
                textFormat: Text.PlainText   // naam van de aanbieder
                x: browser.unit * 5
                width: parent.width * 0.7
                elide: Text.ElideRight
                color: "white"
                font.pixelSize: (browser.unit * 2.5) * appModel.fontScale
                font.weight: Font.Bold
                text: section.modelData.title
            }
            Text {
                textFormat: Text.PlainText
                anchors.right: parent.right
                anchors.rightMargin: browser.unit * 5
                anchors.baseline: rowTitle.baseline
                visible: section.items.length > browser.rowLimit
                color: art.accent
                font.pixelSize: (browser.unit * 1.9) * appModel.fontScale
                font.weight: Font.DemiBold
                text: qsTr("Alles bekijken")
                MouseArea { anchors.fill: parent; anchors.margins: -browser.unit; onClicked: browser.moreRequested(section.modelData.key) }
            }
            ListView {
                id: posters
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: rowTitle.bottom
                anchors.topMargin: browser.unit * 0.7      // ruimte voor de rand om de gekozen poster
                height: sample.implicitHeight
                orientation: ListView.Horizontal
                focus: true
                header: Item { width: browser.unit * 4; height: 1 }
                footer: Item { width: browser.unit * 4; height: 1 }
                keyNavigationEnabled: true
                highlightMoveDuration: 150
                highlightRangeMode: ListView.ApplyRange
                preferredHighlightBegin: browser.unit * 4
                preferredHighlightEnd: width - browser.unit * 14
                model: section.items
                onCurrentIndexChanged: {
                    if (!activeFocus) return
                    rowList.places[section.modelData.key] = currentIndex
                    browser.refresh()
                }
                onActiveFocusChanged: if (activeFocus) { rowList.currentIndex = section.index; rowList.key = section.modelData.key; browser.refresh() }
                delegate: PosterTile {
                    unit: browser.unit
                    wide: browser.wide
                    ground: art.ambient
                    height: posters.height
                    selected: posters.activeFocus && posters.currentIndex === index
                    progress: more ? -1 : (browser.revision, browser.progressOf(modelData))
                    badge: more ? "" : (browser.badgeRevision, browser.badgeOf(modelData))
                    onActivated: { posters.currentIndex = index; posters.forceActiveFocus(); section.choose(index) }
                    onMenuRequested: { posters.currentIndex = index; posters.forceActiveFocus(); section.menu(index) }
                    onHovered: if (browser.hoverSelects) { posters.currentIndex = index; posters.forceActiveFocus() }
                }
                Keys.onReturnPressed: section.choose(currentIndex)
                Keys.onEnterPressed: section.choose(currentIndex)
                Keys.onMenuPressed: section.menu(currentIndex)
                Keys.onLeftPressed: (event) => {
                    if (currentIndex <= 0) browser.focusRail()
                    else event.accepted = false
                }
            }
            function choose(index) {
                const item = items[index]
                if (!item) return
                if (item.more) browser.moreRequested(modelData.key)
                else browser.activated(item)
            }
            function menu(index) {
                const item = items[index]
                if (item && !item.more) browser.menuRequested(item)
            }
        }
    }
    PosterTile { id: sample; visible: false; unit: browser.unit; wide: browser.wide; modelData: ({}); index: -1 }

    // --- Alles van een categorie ---
    GridView {
        id: grid
        anchors.fill: rowList
        anchors.leftMargin: browser.unit * 4
        visible: !browser.overview
        focus: !browser.overview
        readonly property int columns: Math.max(4, Math.floor(width / sample.implicitWidth))
        cellWidth: Math.floor(width / columns)
        cellHeight: sample.implicitHeight + (cellWidth - sample.implicitWidth) * sample.ratio + browser.unit * 1.5
        bottomMargin: browser.unit * 3
        clip: true
        keyNavigationEnabled: true
        highlightMoveDuration: 150
        model: browser.gridModel
        onCountChanged: {
            if (currentIndex < 0 && count > 0) currentIndex = 0
            Qt.callLater(browser.refresh)
        }
        onCurrentIndexChanged: browser.refresh()
        delegate: PosterTile {
            unit: browser.unit
            wide: browser.wide
            ground: art.ambient
            width: grid.cellWidth
            height: grid.cellHeight
            selected: grid.activeFocus && grid.currentIndex === index
            progress: (browser.revision, browser.progressOf(modelData))
            badge: (browser.badgeRevision, browser.badgeOf(modelData))
            onActivated: { grid.currentIndex = index; grid.forceActiveFocus(); browser.activated(modelData) }
            onMenuRequested: { grid.currentIndex = index; grid.forceActiveFocus(); browser.menuRequested(modelData) }
            onHovered: if (browser.hoverSelects) { grid.currentIndex = index; grid.forceActiveFocus() }
        }
        Keys.onReturnPressed: if (count > 0) browser.activated(browser.gridItemAt(currentIndex))
        Keys.onEnterPressed: if (count > 0) browser.activated(browser.gridItemAt(currentIndex))
        Keys.onMenuPressed: if (count > 0) browser.menuRequested(browser.gridItemAt(currentIndex))
        Keys.onUpPressed: (event) => {
            if (currentIndex < columns) browser.focusChips()
            else event.accepted = false
        }
        Keys.onLeftPressed: (event) => {
            if (count === 0 || currentIndex % columns === 0) browser.focusRail()
            else event.accepted = false
        }
    }
    Text {
        textFormat: Text.PlainText
        anchors.centerIn: rowList
        width: rowList.width * 0.7
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        visible: browser.overview ? rowList.count === 0 : grid.count === 0
        color: "#d6d9de"
        font.pixelSize: (browser.unit * 2.6) * appModel.fontScale
        text: browser.emptyText
    }

    // Letters op een gewoon toetsenbord: meteen zoeken
    Keys.onPressed: (event) => {
        if (event.text.length === 1 && /[0-9A-Za-z\u00C0-\u024F]/.test(event.text) && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier))) {
            browser.typed(event.text)
            event.accepted = true
        }
    }

    // --- Menu: smal met pictogrammen, met de namen erbij zodra je erin staat ---
    Rectangle {
        id: railBox
        readonly property bool wide: browser.classic || rail.activeFocus || railHover.hovered
        width: browser.unit * (wide ? 34 : 8)
        height: parent.height
        clip: true
        Behavior on width { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
        color: Qt.darker(art.ambient, wide ? 1.7 : 1.9)
        HoverHandler { id: railHover }
        ListView {
            id: rail
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: browser.unit
            y: browser.unit * (browser.classic ? 3 : 6)
            height: contentHeight
            interactive: false
            keyNavigationEnabled: true
            spacing: browser.unit * (browser.classic ? 0.2 : 0.8)
            model: browser.railItems
            delegate: Rectangle {
                id: entry
                required property int index
                required property var modelData
                readonly property bool focused: rail.activeFocus && rail.currentIndex === index
                width: rail.width
                height: browser.unit * (browser.classic ? 4.8 : 6)
                radius: browser.unit * 1.4
                color: focused ? "white" : modelData.active || entryMouse.containsMouse ? "#2cffffff" : "transparent"
                border.width: modelData.active && !focused ? 1 : 0
                border.color: "#40ffffff"
                Accessible.role: Accessible.Button
                Accessible.name: modelData.label
                Text {
                    textFormat: Text.PlainText
                    x: (browser.unit * 6 - width) / 2
                    anchors.verticalCenter: parent.verticalCenter
                    color: entry.focused ? "#111318" : "white"
                    font.family: "Segoe MDL2 Assets"
                    font.pixelSize: browser.unit * 2.5
                    text: entry.modelData.glyph
                }
                Text {
                    textFormat: Text.PlainText
                    x: browser.unit * 7
                    width: browser.unit * 24
                    anchors.verticalCenter: parent.verticalCenter
                    visible: railBox.wide
                    elide: Text.ElideRight
                    color: entry.focused ? "#111318" : "white"
                    font.pixelSize: (browser.unit * 2.2) * appModel.fontScale
                    font.weight: entry.modelData.active ? Font.Bold : Font.Normal
                    text: entry.modelData.label
                }
                MouseArea {
                    id: entryMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: { rail.currentIndex = entry.index; browser.railChosen(entry.modelData.action) }
                }
            }
            onCurrentIndexChanged: if (activeFocus) browser.waiting = false
            Keys.onReturnPressed: browser.railChosen(browser.railItems[currentIndex].action)
            Keys.onEnterPressed: browser.railChosen(browser.railItems[currentIndex].action)
            Keys.onRightPressed: browser.focusContent()
            Keys.onDownPressed: (event) => {
                if (browser.classic && currentIndex === count - 1 && catList.count > 0) catList.forceActiveFocus()
                else event.accepted = false
            }
        }
        // Klassieke stijl: alle categorieën onder elkaar
        ListView {
            id: catList
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: browser.unit
            anchors.rightMargin: browser.unit
            anchors.top: rail.bottom
            anchors.topMargin: browser.unit * 2.5
            anchors.bottom: creditText.visible ? creditText.top : parent.bottom
            anchors.bottomMargin: browser.unit * 2
            visible: browser.classic
            clip: true
            keyNavigationEnabled: true
            highlightMoveDuration: 100
            model: browser.classic ? browser.chips : []
            onActiveFocusChanged: if (activeFocus) currentIndex = Math.max(0, browser.chips.findIndex(c => c.key === browser.chip))
            delegate: Rectangle {
                id: cat
                required property int index
                required property var modelData
                readonly property bool focused: catList.activeFocus && catList.currentIndex === index
                width: catList.width
                height: browser.unit * 4.6
                radius: browser.unit * 0.8
                color: focused ? "white" : modelData.key === browser.chip ? "#2cffffff" : catMouse.containsMouse ? "#18ffffff" : "transparent"
                Accessible.role: Accessible.Button
                Accessible.name: modelData.label
                Text {
                    textFormat: Text.PlainText   // naam van de aanbieder
                    anchors.verticalCenter: parent.verticalCenter
                    x: browser.unit * 2
                    width: parent.width - browser.unit * 3
                    elide: Text.ElideRight
                    color: cat.focused ? "#111318" : "white"
                    font.pixelSize: (browser.unit * 2.1) * appModel.fontScale
                    font.weight: cat.modelData.key === browser.chip ? Font.Bold : Font.Normal
                    text: cat.modelData.label
                }
                MouseArea {
                    id: catMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: { catList.currentIndex = cat.index; browser.chipChosen(cat.modelData.key) }
                }
            }
            Keys.onReturnPressed: if (currentIndex >= 0) browser.chipChosen(browser.chips[currentIndex].key)
            Keys.onEnterPressed: if (currentIndex >= 0) browser.chipChosen(browser.chips[currentIndex].key)
            Keys.onRightPressed: browser.focusContent()
            Keys.onUpPressed: (event) => {
                if (currentIndex > 0) { event.accepted = false; return }
                rail.currentIndex = rail.count - 1
                rail.forceActiveFocus()
            }
        }
        Text {
            id: creditText
            textFormat: Text.PlainText
            anchors.bottom: parent.bottom
            anchors.bottomMargin: browser.unit * 3
            x: browser.unit * 2.5
            width: browser.unit * 29
            visible: railBox.wide && text !== ""
            wrapMode: Text.Wrap
            color: "#a8acb3"
            font.pixelSize: (browser.unit * 1.5) * appModel.fontScale
            text: browser.credit
        }
    }
}
