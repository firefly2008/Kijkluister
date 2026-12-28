// Categorieën van de aanbieder verbergen, tonen en sorteren (iptvmanage.cpp).
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: panel

    readonly property real unit: height / 100
    property string filter: ""
    property var rows: []
    readonly property var names: rows.map(r => r.name)
    readonly property bool allHidden: rows.length > 0 && rows.every(r => r.hidden)
    readonly property alias list: groups       // test
    readonly property alias itemMenu: menu     // test
    signal closed()

    anchors.fill: parent
    visible: false
    z: 100

    function open() {
        filter = ""
        visible = true
        refresh("")
        groups.currentIndex = 0
        groups.forceActiveFocus()
        console.info("Categories opened", rows.length)
    }
    function close() {
        visible = false
        closed()
    }
    // Lijst opnieuw ophalen; name = welke categorie gekozen blijft
    function refresh(name) {
        const keep = name !== undefined ? -1 : groups.currentIndex
        rows = iptv.groupRows(filter)
        const at = name ? rows.findIndex(r => r.name === name) : keep
        groups.currentIndex = Math.max(0, Math.min(at, rows.length - 1))
        groups.positionViewAtIndex(groups.currentIndex, ListView.Contain)
    }
    function toggle(index) {
        const r = rows[index]
        if (!r) return
        iptv.setGroupsHidden([r.name], !r.hidden)
        refresh(r.name)
    }
    function sortLabel(mode) {
        return mode === "alpha" ? qsTr("A tot Z") : mode === "own" ? qsTr("eigen volgorde") : qsTr("zoals je aanbieder")
    }
    function openMenu(index) {
        const r = rows[index]
        if (!r) return
        menu.name = r.name
        const list = [{ label: r.hidden ? qsTr("Tonen") : qsTr("Verbergen"), action: "toggle" }]
        const prefix = iptv.groupPrefix(r.name), same = prefix ? iptv.groupsWithPrefix(prefix).length : 0
        if (same > 1) {
            list.push({ label: qsTr("Alle %1 categorieën met %2 verbergen").arg(same).arg(prefix), action: "prefix-hide" })
            list.push({ label: qsTr("Alle %1 categorieën met %2 tonen").arg(same).arg(prefix), action: "prefix-show" })
        }
        if (filter === "") {
            list.push({ label: qsTr("Omhoog"), action: "up" }, { label: qsTr("Omlaag"), action: "down" })
        }
        list.push({ label: qsTr("Helemaal bovenaan"), action: "top" })
        menu.open(r.name, list, groups)
    }
    function handle(action) {
        const name = menu.name
        if (action === "toggle") toggle(rows.findIndex(r => r.name === name))
        else if (action.startsWith("prefix-")) iptv.setGroupsHidden(iptv.groupsWithPrefix(iptv.groupPrefix(name)), action === "prefix-hide")
        else if (action.startsWith("sort:")) iptv.groupSort = action.slice(5)
        else {
            iptv.moveGroup(name, action === "up" ? -1 : action === "down" ? 1 : 0)
            // Meteen nog een stap kunnen zetten
            if (action !== "top") Qt.callLater(() => { openMenu(rows.findIndex(r => r.name === name)); menu.select(action) })
        }
        refresh(action.startsWith("sort:") ? undefined : name)
    }

    Keys.onEscapePressed: close()
    Keys.onBackPressed: close()

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#14213a" }
            GradientStop { position: 1.0; color: "#0b0c0f" }
        }
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; hoverEnabled: true }
    }

    Column {
        id: head
        x: panel.unit * 8
        y: panel.unit * 6
        width: parent.width - x * 2
        spacing: panel.unit * 1.6
        Text {
            textFormat: Text.PlainText
            color: "white"
            font.pixelSize: (panel.unit * 4) * appModel.fontScale
            font.weight: Font.DemiBold
            text: qsTr("Categorieën")
        }
        Text {
            textFormat: Text.PlainText
            width: parent.width
            wrapMode: Text.Wrap
            color: "#9fb4d0"
            font.pixelSize: (panel.unit * 2.1) * appModel.fontScale
            text: qsTr("OK: verbergen of tonen.  Menu (☰) of →: verplaatsen, of alle categorieën van een land tegelijk. Zenders uit verborgen categorieën staan ook niet in Alle zenders en in de zoekresultaten; je favorieten blijven altijd staan.")
        }
        Row {
            spacing: panel.unit * 1.2
            FocusButton {
                id: searchButton
                unit: panel.unit
                checked: panel.filter !== ""
                text: panel.filter !== "" ? "\u201C" + panel.filter + "\u201D" : qsTr("Zoeken")
                onClicked: search.open(panel.filter)
                KeyNavigation.right: allButton
                KeyNavigation.down: groups
            }
            FocusButton {
                id: allButton
                unit: panel.unit
                text: (panel.allHidden ? qsTr("Alles tonen") : qsTr("Alles verbergen")) + (panel.filter !== "" ? " (" + panel.rows.length + ")" : "")
                onClicked: { iptv.setGroupsHidden(panel.names, !panel.allHidden); panel.refresh() }
                KeyNavigation.left: searchButton
                KeyNavigation.right: sortButton
                KeyNavigation.down: groups
            }
            FocusButton {
                id: sortButton
                unit: panel.unit
                text: qsTr("Volgorde: ") + panel.sortLabel(iptv.groupSort)
                onClicked: menu.open(qsTr("Volgorde van de categorieën"), ["provider", "alpha", "own"].map(m => (
                    { label: (m === iptv.groupSort ? "✓  " : "") + panel.sortLabel(m), action: "sort:" + m })), sortButton)
                KeyNavigation.left: allButton
                KeyNavigation.right: doneButton
                KeyNavigation.down: groups
            }
            FocusButton {
                id: doneButton
                unit: panel.unit
                text: qsTr("Klaar")
                onClicked: panel.close()
                KeyNavigation.left: sortButton
                KeyNavigation.down: groups
            }
        }
    }

    ListView {
        id: groups
        anchors.top: head.bottom
        anchors.bottom: parent.bottom
        anchors.topMargin: panel.unit * 2.5
        anchors.bottomMargin: panel.unit * 4
        x: head.x
        width: head.width
        clip: true
        keyNavigationEnabled: true
        highlightMoveDuration: 100
        model: panel.rows
        delegate: Rectangle {
            id: row
            required property int index
            required property var modelData
            readonly property bool focused: groups.activeFocus && groups.currentIndex === index
            width: groups.width
            height: panel.unit * 6.4
            radius: panel.unit * 1.2
            color: focused ? "#3d6fb4" : "transparent"
            opacity: modelData.hidden && !focused ? 0.55 : 1
            Text {
                id: mark
                textFormat: Text.PlainText
                anchors.verticalCenter: parent.verticalCenter
                x: panel.unit * 2
                width: panel.unit * 5
                color: row.modelData.hidden ? "#d5d8dc" : "#81c784"
                font.pixelSize: (panel.unit * 2.8) * appModel.fontScale
                text: row.modelData.hidden ? "–" : "✓"
            }
            Text {
                textFormat: Text.PlainText
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: mark.right
                anchors.right: count.left
                anchors.rightMargin: panel.unit * 2
                elide: Text.ElideRight
                color: "white"
                font.pixelSize: (panel.unit * 2.6) * appModel.fontScale
                text: qsTr(row.modelData.name)
            }
            Text {
                id: count
                textFormat: Text.PlainText
                anchors.verticalCenter: parent.verticalCenter
                anchors.right: parent.right
                anchors.rightMargin: panel.unit * 2.5
                color: "#d5d8dc"
                font.pixelSize: (panel.unit * 2.2) * appModel.fontScale
                text: (row.modelData.hidden ? qsTr("verborgen") + "  ·  " : "") + row.modelData.count + qsTr(" zenders")
            }
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onClicked: (mouse) => {
                    groups.currentIndex = row.index
                    groups.forceActiveFocus()
                    if (mouse.button === Qt.RightButton) panel.openMenu(row.index)
                    else Qt.callLater(panel.toggle, row.index)
                }
            }
        }
        Keys.onReturnPressed: panel.toggle(currentIndex)
        Keys.onEnterPressed: panel.toggle(currentIndex)
        Keys.onSpacePressed: panel.toggle(currentIndex)
        Keys.onMenuPressed: panel.openMenu(currentIndex)
        Keys.onRightPressed: panel.openMenu(currentIndex)
        Keys.onUpPressed: (event) => {
            if (currentIndex <= 0) searchButton.forceActiveFocus()
            else event.accepted = false
        }
        Text {
            textFormat: Text.PlainText
            anchors.centerIn: parent
            visible: panel.rows.length === 0
            color: "#9fb4d0"
            font.pixelSize: (panel.unit * 2.6) * appModel.fontScale
            text: qsTr("Geen categorie gevonden")
        }
    }

    KeyboardSearch {
        id: search
        unit: panel.unit
        title: qsTr("Zoek een categorie")
        onSearched: (text) => { if (text !== panel.filter) { panel.filter = text; panel.refresh("") } }
        onClosed: groups.forceActiveFocus()
    }
    MenuOverlay {
        id: menu
        property string name: ""
        function select(action) { currentIndex = Math.max(0, entries.findIndex(e => e.action === action)) }
        onChosen: (action) => panel.handle(action)
    }
}
