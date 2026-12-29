// Zelf een gids aan een zender koppelen, als de programma's ontbreken of van een andere zender zijn.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: picker

    readonly property real unit: height / 100
    property string url: ""
    property string name: ""
    property string query: ""
    property var choices: []
    readonly property string link: (iptv.manageRevision, iptv.guideLink(url))
    readonly property alias list: list          // test
    signal closed(string message)

    anchors.fill: parent
    visible: false
    z: 100

    function open(channelUrl, channelName) {
        url = channelUrl
        name = channelName
        query = ""
        visible = true
        refresh()
        list.forceActiveFocus()
        console.info("Guide picker opened", choices.length)
    }
    function close(message) {
        visible = false
        closed(message || "")
    }
    function refresh() {
        choices = iptv.guideChoices(url, query)
        list.currentIndex = 0
        list.positionViewAtBeginning()
    }
    function link_(id, label) {
        const n = iptv.setGuideLink(url, id)
        const what = id === "" ? qsTr("Kijkluister zoekt de gids weer zelf") : id === "-" ? qsTr("Geen gids voor deze zender") : qsTr("Gids gekoppeld: ") + label
        close(what + (n > 1 ? qsTr(" (voor %1 versies)").arg(n) : ""))
    }
    Connections {
        target: iptv
        function onEpgChanged() { if (picker.visible && picker.choices.length === 0) picker.refresh() }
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
        x: picker.unit * 8
        y: picker.unit * 6
        width: parent.width - x * 2
        spacing: picker.unit * 1.6
        Text {
            textFormat: Text.PlainText
            width: parent.width
            elide: Text.ElideRight
            color: "white"
            font.pixelSize: (picker.unit * 4) * appModel.fontScale
            font.weight: Font.DemiBold
            text: qsTr("Gids kiezen voor ") + picker.name
        }
        Text {
            textFormat: Text.PlainText
            width: parent.width
            wrapMode: Text.Wrap
            color: "#9fb4d0"
            font.pixelSize: (picker.unit * 2.1) * appModel.fontScale
            text: qsTr("Rechts staat wat er volgens die gids nu op is: vergelijk dat met wat je op de zender ziet. De best passende staan bovenaan.")
        }
        Row {
            spacing: picker.unit * 1.2
            FocusButton {
                id: searchButton
                unit: picker.unit
                checked: picker.query !== ""
                text: picker.query !== "" ? "\u201C" + picker.query + "\u201D" : qsTr("Zoeken")
                onClicked: search.open(picker.query)
                KeyNavigation.right: autoButton
                KeyNavigation.down: list
            }
            FocusButton {
                id: autoButton
                unit: picker.unit
                checked: picker.link === ""
                text: qsTr("Automatisch")
                onClicked: picker.link_("", "")
                KeyNavigation.left: searchButton
                KeyNavigation.right: noneButton
                KeyNavigation.down: list
            }
            FocusButton {
                id: noneButton
                unit: picker.unit
                checked: picker.link === "-"
                text: qsTr("Geen gids")
                onClicked: picker.link_("-", "")
                KeyNavigation.left: autoButton
                KeyNavigation.right: backButton
                KeyNavigation.down: list
            }
            FocusButton {
                id: backButton
                unit: picker.unit
                text: qsTr("Terug")
                onClicked: picker.close()
                KeyNavigation.left: noneButton
                KeyNavigation.down: list
            }
        }
    }
    ListView {
        id: list
        anchors.top: head.bottom
        anchors.bottom: parent.bottom
        anchors.topMargin: picker.unit * 2.5
        anchors.bottomMargin: picker.unit * 4
        x: head.x
        width: head.width
        clip: true
        keyNavigationEnabled: true
        highlightMoveDuration: 100
        model: picker.choices
        function choose(index) {
            const c = picker.choices[index]
            if (c) picker.link_(c.id, c.name)
        }
        delegate: Rectangle {
            id: row
            required property int index
            required property var modelData
            readonly property bool focused: list.activeFocus && list.currentIndex === index
            width: list.width
            height: picker.unit * 7.6
            radius: picker.unit * 1.2
            color: focused ? "#3d6fb4" : "transparent"
            Column {
                anchors.verticalCenter: parent.verticalCenter
                x: picker.unit * 2
                width: parent.width * 0.45
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    elide: Text.ElideRight
                    color: "white"
                    font.pixelSize: (picker.unit * 2.6) * appModel.fontScale
                    text: (row.modelData.chosen ? "✓  " : "") + row.modelData.name
                }
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    elide: Text.ElideRight
                    color: row.focused ? "#e8eaed" : "#9a9ea6"
                    font.pixelSize: (picker.unit * 1.8) * appModel.fontScale
                    text: row.modelData.id
                }
            }
            Text {
                textFormat: Text.PlainText
                anchors.verticalCenter: parent.verticalCenter
                x: parent.width * 0.5
                width: parent.width * 0.48
                elide: Text.ElideRight
                color: "#d5d8dc"
                font.pixelSize: (picker.unit * 2.4) * appModel.fontScale
                text: row.modelData.now ? qsTr("Nu: ") + row.modelData.now : ""
            }
            MouseArea {
                anchors.fill: parent
                onClicked: Qt.callLater(list.choose, row.index)
            }
        }
        Keys.onReturnPressed: choose(currentIndex)
        Keys.onEnterPressed: choose(currentIndex)
        Keys.onUpPressed: (event) => {
            if (currentIndex <= 0) searchButton.forceActiveFocus()
            else event.accepted = false
        }
        Text {
            textFormat: Text.PlainText
            anchors.centerIn: parent
            width: parent.width * 0.8
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            visible: picker.choices.length === 0
            color: "#9fb4d0"
            font.pixelSize: (picker.unit * 2.6) * appModel.fontScale
            text: iptv.epgStatus === qsTr("Gids laden…") ? qsTr("Gids laden…")
                  : picker.query !== "" ? qsTr("Niets gevonden. Probeer een korter stukje van de naam.")
                  : qsTr("Er is nog geen gids geladen. Een extra gidsadres toevoegen kan bij Zenders beheren → Bronnen.")
        }
    }
    KeyboardSearch {
        id: search
        unit: picker.unit
        title: qsTr("Zoek een zender in de gids")
        onSearched: (text) => { if (text !== picker.query) { picker.query = text; picker.refresh() } }
        onClosed: list.forceActiveFocus()
    }
}
