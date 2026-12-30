// Tv-gidsen per land: Kijkluister kiest zelf de landen van je zenders, hier zet je er een bij of uit.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: screen

    readonly property real unit: height / 100
    property var countries: []
    property string before: ""
    readonly property alias grid: grid          // test
    signal closed(string message)

    anchors.fill: parent
    visible: false
    z: 100

    function active() { return countries.filter(c => c.on).map(c => c.code).join(",") }
    function open() {
        countries = iptv.guideCountries()
        before = active()
        visible = true
        grid.currentIndex = 0
        grid.positionViewAtBeginning()
        grid.forceActiveFocus()
        console.info("Guide countries opened", countries.length, "on:", before)
    }
    // Pas bij het sluiten ophalen: anders begint het downloaden bij elke keuze opnieuw
    function close() {
        visible = false
        const changed = active() !== before
        if (changed) iptv.reloadEpg()
        closed(changed ? qsTr("De tv-gidsen worden opgehaald. Bij veel landen kan dat even duren.") : "")
    }
    function toggle(index) {
        const c = countries[index]
        if (!c) return
        iptv.setGuideCountry(c.code, !c.on)
        refresh()
    }
    function setAll(mode) {
        iptv.setAllGuideCountries(mode)
        refresh()
    }
    function refresh() {
        const at = grid.currentIndex, y = grid.contentY
        countries = iptv.guideCountries()
        grid.currentIndex = at
        grid.contentY = y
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
        x: screen.unit * 8
        y: screen.unit * 6
        width: parent.width - x * 2
        spacing: screen.unit * 1.6
        Text {
            textFormat: Text.PlainText
            color: "white"
            font.pixelSize: (screen.unit * 4) * appModel.fontScale
            font.weight: Font.DemiBold
            text: qsTr("Tv-gidsen per land")
        }
        Text {
            textFormat: Text.PlainText
            width: parent.width
            wrapMode: Text.Wrap
            color: "#9fb4d0"
            font.pixelSize: (screen.unit * 2.1) * appModel.fontScale
            text: qsTr("Landen waarvan je zenders hebt gaan vanzelf aan. Zet er hier een bij of uit; de gids van Nederland staat altijd aan. Hoe meer landen, hoe langer het ophalen duurt.")
        }
        Row {
            spacing: screen.unit * 1.2
            FocusButton {
                id: autoButton
                unit: screen.unit
                checked: !screen.countries.some(c => c.chosen)
                text: qsTr("Automatisch")
                onClicked: screen.setAll("auto")
                KeyNavigation.right: allButton
                KeyNavigation.down: grid
            }
            FocusButton {
                id: allButton
                unit: screen.unit
                text: qsTr("Heel Europa")
                onClicked: screen.setAll("all")
                KeyNavigation.left: autoButton
                KeyNavigation.right: noneButton
                KeyNavigation.down: grid
            }
            FocusButton {
                id: noneButton
                unit: screen.unit
                text: qsTr("Alles uit")
                onClicked: screen.setAll("none")
                KeyNavigation.left: allButton
                KeyNavigation.right: backButton
                KeyNavigation.down: grid
            }
            FocusButton {
                id: backButton
                unit: screen.unit
                text: qsTr("Klaar")
                onClicked: screen.close()
                KeyNavigation.left: noneButton
                KeyNavigation.down: grid
            }
        }
    }
    GridView {
        id: grid
        readonly property int columns: 4
        anchors.top: head.bottom
        anchors.bottom: parent.bottom
        anchors.topMargin: screen.unit * 2.5
        anchors.bottomMargin: screen.unit * 4
        x: head.x
        width: head.width
        clip: true
        cellWidth: width / columns
        cellHeight: screen.unit * 10
        keyNavigationEnabled: true
        model: screen.countries
        delegate: Item {
            id: cell
            required property int index
            required property var modelData
            readonly property bool focused: grid.activeFocus && grid.currentIndex === index
            width: grid.cellWidth
            height: grid.cellHeight
            Rectangle {
                anchors.fill: parent
                anchors.margins: screen.unit * 0.6
                radius: screen.unit * 1.2
                color: cell.focused ? "#3d6fb4" : cell.modelData.on ? "#33ffffff" : "#14ffffff"
                border.width: cell.focused ? 3 : 0
                border.color: "#e8eaed"
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    x: screen.unit * 2
                    width: parent.width - x * 2
                    Text {
                        textFormat: Text.PlainText
                        width: parent.width
                        elide: Text.ElideRight
                        color: cell.modelData.on || cell.focused ? "white" : "#a8acb3"
                        font.pixelSize: (screen.unit * 2.5) * appModel.fontScale
                        text: (cell.modelData.on ? "✓  " : "") + cell.modelData.name
                    }
                    Text {
                        textFormat: Text.PlainText
                        visible: cell.modelData.channels > 0
                        width: parent.width
                        elide: Text.ElideRight
                        color: cell.focused ? "#e8eaed" : "#9a9ea6"
                        font.pixelSize: (screen.unit * 1.8) * appModel.fontScale
                        text: cell.modelData.channels === 1 ? qsTr("1 zender") : qsTr("%1 zenders").arg(cell.modelData.channels)
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: { grid.currentIndex = cell.index; grid.forceActiveFocus(); screen.toggle(cell.index) }
                }
            }
        }
        Keys.onReturnPressed: screen.toggle(currentIndex)
        Keys.onEnterPressed: screen.toggle(currentIndex)
        Keys.onSpacePressed: screen.toggle(currentIndex)
        Keys.onUpPressed: (event) => {
            if (currentIndex < columns) autoButton.forceActiveFocus()
            else event.accepted = false
        }
    }
}
