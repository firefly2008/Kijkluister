// Keuzemenu over het hele scherm, te bedienen met pijltjes/Enter/Esc en gamepad.
// Onthoudt hoe je er kwam: Esc of Terug gaat één menu terug, en je staat weer op de regel waar je was.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: overlay

    property string title
    property string message           // optionele uitleg onder de titel
    property var entries: []          // [{ label: "...", action: "..." }]
    property Item returnFocusTo: null
    property alias currentIndex: list.currentIndex
    // De menu's tot en met dit menu: [{ title, openedBy, entries, message, focusItem, index, action }]
    property var trail: []
    readonly property bool nested: trail.length > 1
    property bool following: false    // net gekozen: het volgende menu hoort bij dit menu
    property string followed: ""      // de keuze die dat volgende menu opent
    signal chosen(string action)

    anchors.fill: parent
    visible: false
    z: 100

    function isBackLabel(label) {
        return [qsTr("Terug"), qsTr("Sluiten"), qsTr("Annuleren")].includes(label)
    }

    function open(menuTitle, menuEntries, focusItem, menuMessage) {
        const steps = following ? trail.slice() : []
        const known = steps.findIndex(s => s.title === menuTitle)
        const before = known >= 0 ? steps[known] : { title: menuTitle, openedBy: following ? followed : "", index: -1, action: "" }
        following = false
        const parents = known >= 0 ? steps.slice(0, known) : steps
        let rows = menuEntries.slice()
        if (parents.length > 0) {
            // Vanuit een ander menu: de onderste regel gaat daarheen terug
            const last = rows[rows.length - 1]
            if (last && isBackLabel(last.label)) rows.pop()
            rows.push({ label: last && last.label === qsTr("Annuleren") ? last.label : qsTr("Terug"), action: "", back: true })
        }
        const step = { title: menuTitle, openedBy: before.openedBy, entries: rows, message: menuMessage || "", focusItem: focusItem,
                       index: before.index, action: before.action }
        trail = parents.concat([step])
        show(step)
    }

    function show(step) {
        title = step.title
        message = step.message
        entries = step.entries
        returnFocusTo = step.focusItem
        // Terug op de regel waar je was (na een schakelaar of uit een volgend menu); anders op wat nu gekozen is
        const same = step.action !== "" ? entries.findIndex(e => e.action === step.action) : -1
        const ticked = entries.filter(e => e.label.startsWith("✓"))
        list.currentIndex = same >= 0 ? same : step.index >= 0 ? Math.min(step.index, entries.length - 1)
                          : ticked.length === 1 ? entries.indexOf(ticked[0]) : 0
        visible = true
        list.forceActiveFocus()
        list.positionViewAtIndex(list.currentIndex, ListView.Contain)
    }

    function hide() {
        visible = false
        if (returnFocusTo) {
            returnFocusTo.forceActiveFocus()
        }
    }

    // Helemaal weg, ook de menu's waar je vandaan kwam
    function close() {
        following = false
        trail = []
        hide()
    }

    // Eén menu terug; vanuit het eerste menu: sluiten
    function back() {
        if (trail.length < 2) {
            // Zonder menu ervoor (bijvoorbeeld na de pincode) kan de onderste regel zelf zeggen waar Terug heen gaat
            const last = entries[entries.length - 1]
            if (last && isBackLabel(last.label) && last.action !== "") choose(entries.length - 1)
            else close()
            return
        }
        const steps = trail.slice(0, -1), step = steps[steps.length - 1]
        trail = steps
        if (step.openedBy === "") show(step)
        else follow(step.openedBy)     // opnieuw opbouwen: de waarden kunnen veranderd zijn
    }

    function follow(action) {
        hide()
        following = true
        followed = action
        followTimer.restart()
        // Na de klik uitvoeren: een actie die meteen een nieuw menu opent vervangt de regels,
        // en de regel waarop geklikt is mag niet weg zijn terwijl zijn klik nog loopt (crash)
        Qt.callLater(() => overlay.chosen(action))
    }
    Timer { id: followTimer; interval: 400; onTriggered: overlay.following = false }

    function choose(index) {
        const entry = entries[index]
        if (!entry) return
        if (entry.back === true) {
            Qt.callLater(back)
            return
        }
        const steps = trail.slice()
        if (steps.length > 0) steps[steps.length - 1] = Object.assign({}, steps[steps.length - 1], { index: index, action: entry.action })
        trail = steps
        follow(entry.action)
    }

    Rectangle {
        anchors.fill: parent
        color: "#b0000000"
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; hoverEnabled: true; onClicked: overlay.close() }
    }

    Rectangle {
        id: panel
        readonly property real unit: overlay.height / 100
        anchors.centerIn: parent
        width: Math.min(overlay.width * 0.8, unit * 70)
        height: titleLabel.height + (messageLabel.visible ? messageLabel.height + unit * 1.5 : 0) + list.height + unit * 9
        radius: unit * 2
        color: "#1d2a40"
        border.color: "#44ffffff"
        border.width: 1
        MouseArea { anchors.fill: parent }

        Text {
            textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
            id: titleLabel
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: panel.unit * 3
            color: "white"
            font.pixelSize: (panel.unit * 3.4) * appModel.fontScale
            elide: Text.ElideRight
            text: (overlay.nested ? "‹   " : "") + overlay.title
            MouseArea { anchors.fill: parent; enabled: overlay.nested; onClicked: Qt.callLater(overlay.back) }
        }
        Text {
            textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
            id: messageLabel
            visible: overlay.message !== ""
            anchors.top: titleLabel.bottom
            anchors.topMargin: panel.unit * 1.5
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: panel.unit * 3
            anchors.rightMargin: panel.unit * 3
            color: "#d5d8dc"
            font.pixelSize: panel.unit * 2.5 * appModel.fontScale
            wrapMode: Text.Wrap
            text: overlay.message
        }

        ListView {
            id: list
            anchors.top: messageLabel.visible ? messageLabel.bottom : titleLabel.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: panel.unit * 3
            // Lange menu's: hooguit tien regels zichtbaar (minder als de uitleg anders niet past), de rest schuift mee
            readonly property real used: titleLabel.height + (messageLabel.visible ? messageLabel.height + panel.unit * 1.5 : 0) + panel.unit * 13
            readonly property int rows: Math.max(3, Math.min(10, Math.floor((overlay.height - used) / (panel.unit * 8))))
            height: Math.min(count, rows) * panel.unit * 8
            model: overlay.entries
            focus: true
            interactive: count > rows
            clip: count > rows
            highlightMoveDuration: 100
            preferredHighlightBegin: panel.unit * 8
            preferredHighlightEnd: height - panel.unit * 8
            highlightRangeMode: count > rows ? ListView.ApplyRange : ListView.NoHighlightRange
            keyNavigationEnabled: true

            delegate: Rectangle {
                id: row
                required property int index
                required property var modelData
                width: list.width
                height: panel.unit * 8
                radius: panel.unit * 1.2
                color: list.currentIndex === index ? "#3d6fb4" : "transparent"

                Text {
                    textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.leftMargin: panel.unit * 2.5
                    anchors.right: parent.right
                    anchors.rightMargin: panel.unit * 2.5
                    elide: Text.ElideRight
                    color: "white"
                    font.pixelSize: (panel.unit * 2.8) * appModel.fontScale
                    text: row.modelData.label
                }
                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    onEntered: list.currentIndex = row.index
                    onClicked: overlay.choose(row.index)
                }
            }

            Keys.onReturnPressed: overlay.choose(currentIndex)
            Keys.onEnterPressed: overlay.choose(currentIndex)
            Keys.onEscapePressed: overlay.back()
            Keys.onPressed: (event) => {
                if (event.key === Qt.Key_Back) {
                    overlay.back()
                    event.accepted = true
                } else if (event.key === Qt.Key_Menu) {
                    overlay.close()
                    event.accepted = true
                }
            }
        }

        // Langer dan het scherm: laten zien dat er meer is
        Rectangle {
            visible: list.count > list.rows
            anchors.right: list.right
            anchors.rightMargin: -panel.unit * 1.8
            y: list.y + list.visibleArea.yPosition * list.height
            width: panel.unit * 0.5
            height: list.visibleArea.heightRatio * list.height
            radius: width / 2
            color: "#80ffffff"
        }
    }
}
