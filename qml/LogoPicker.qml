// Logo kiezen voor een zender: uit alle lijsten en gidsen, een eigen plaatje of een internetadres.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Dialogs

FocusScope {
    id: picker

    readonly property real unit: height / 100
    property string url: ""
    property string name: ""
    property string query: ""
    property var choices: []
    signal chosen(string logo)
    signal fileChosen(url file)
    signal closed()

    anchors.fill: parent
    visible: false
    z: 100

    function open(channelUrl, channelName) {
        url = channelUrl
        name = channelName
        query = ""
        visible = true
        refresh()
        if (choices.length > 0) grid.forceActiveFocus()
        else searchButton.forceActiveFocus()
        console.info("Logo picker opened", choices.length)
    }
    function close() {
        visible = false
        closed()
    }
    function refresh() {
        choices = iptv.logoChoices(url, query)
        grid.currentIndex = 0
        grid.positionViewAtBeginning()
    }
    function choose(index) {
        const c = choices[index]
        if (!c) return
        close()
        chosen(c.logo)
    }

    Keys.onEscapePressed: close()
    Keys.onBackPressed: close()

    FileDialog {
        id: fileDialog
        title: qsTr("Logo kiezen")
        nameFilters: [qsTr("Afbeeldingen (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.svg)")]
        onAccepted: { picker.close(); picker.fileChosen(selectedFile) }
    }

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
        spacing: picker.unit * 2
        Text {
            textFormat: Text.PlainText
            width: parent.width
            elide: Text.ElideRight
            color: "white"
            font.pixelSize: (picker.unit * 4) * appModel.fontScale
            font.weight: Font.DemiBold
            text: qsTr("Logo kiezen voor ") + picker.name
        }
        Row {
            spacing: picker.unit * 1.2
            FocusButton {
                id: searchButton
                unit: picker.unit
                checked: picker.query !== ""
                text: picker.query !== "" ? "\u201C" + picker.query + "\u201D" : qsTr("Zoeken")
                onClicked: search.open(picker.query)
                KeyNavigation.right: fileButton
                KeyNavigation.down: grid
            }
            FocusButton {
                id: fileButton
                unit: picker.unit
                text: qsTr("Plaatje van deze computer…")
                onClicked: fileDialog.open()
                KeyNavigation.left: searchButton
                KeyNavigation.right: addressButton
                KeyNavigation.down: grid
            }
            FocusButton {
                id: addressButton
                unit: picker.unit
                text: qsTr("Internetadres…")
                onClicked: address.open("https://")
                KeyNavigation.left: fileButton
                KeyNavigation.right: backButton
                KeyNavigation.down: grid
            }
            FocusButton {
                id: backButton
                unit: picker.unit
                text: qsTr("Terug")
                onClicked: picker.close()
                KeyNavigation.left: addressButton
                KeyNavigation.down: grid
            }
        }
    }
    GridView {
        id: grid
        anchors.top: head.bottom
        anchors.bottom: parent.bottom
        anchors.topMargin: picker.unit * 3
        x: head.x
        width: head.width
        cellWidth: Math.floor(width / 6)
        cellHeight: Math.floor(cellWidth * 0.8)
        clip: true
        keyNavigationEnabled: true
        highlightMoveDuration: 100
        model: picker.choices
        delegate: Item {
            id: cell
            required property int index
            required property var modelData
            readonly property bool focused: grid.activeFocus && grid.currentIndex === index
            width: grid.cellWidth
            height: grid.cellHeight
            Rectangle {
                anchors.fill: parent
                anchors.margins: picker.unit
                radius: picker.unit
                color: "#2a2d33"
                border.color: cell.focused ? "white" : "transparent"
                border.width: picker.unit * 0.4
                Image {
                    anchors.fill: parent
                    anchors.margins: picker.unit * 1.5
                    anchors.bottomMargin: picker.unit * 5
                    sourceSize: Qt.size(256, 256)
                    source: cell.modelData.logo
                    asynchronous: true
                    fillMode: Image.PreserveAspectFit
                    onStatusChanged: if (status === Image.Error) iptv.markLogoFailed(cell.modelData.logo)
                }
                Text {
                    textFormat: Text.PlainText
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: picker.unit
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    color: "#d5d8dc"
                    font.pixelSize: (picker.unit * 1.9) * appModel.fontScale
                    text: cell.modelData.name
                }
            }
            MouseArea { anchors.fill: parent; onClicked: Qt.callLater(picker.choose, cell.index) }
        }
        Keys.onReturnPressed: picker.choose(currentIndex)
        Keys.onEnterPressed: picker.choose(currentIndex)
        Keys.onUpPressed: (event) => {
            if (currentIndex < 6) searchButton.forceActiveFocus()
            else event.accepted = false
        }
        Text {
            textFormat: Text.PlainText
            anchors.centerIn: parent
            visible: picker.choices.length === 0
            color: "#9fb4d0"
            font.pixelSize: (picker.unit * 2.6) * appModel.fontScale
            text: picker.query !== "" ? qsTr("Geen logo gevonden") : qsTr("Geen passend logo in je lijsten: zoek op een andere naam of kies zelf een plaatje")
        }
    }
    KeyboardSearch {
        id: search
        unit: picker.unit
        title: qsTr("Zoek een logo op zendernaam")
        onSearched: (text) => { if (text !== picker.query) { picker.query = text; picker.refresh() } }
        onClosed: if (picker.choices.length > 0) grid.forceActiveFocus(); else searchButton.forceActiveFocus()
    }
    KeyboardSearch {
        id: address
        unit: picker.unit
        entry: true
        title: qsTr("Internetadres van het logo")
        hint: qsTr("Typen of plakken gaat het makkelijkst met een gewoon toetsenbord.")
        onClosed: addressButton.forceActiveFocus()
        onAccepted: (text) => { picker.close(); picker.chosen(text) }
    }
}
