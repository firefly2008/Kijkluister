// "Meer zoals dit" (4.29): titels die op een film of serie lijken, met de streamingdienst in Nederland eronder.
// OK opent het scherm van streamsearch (StreamScreen.qml), met prijzen en de knop naar de dienst.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: more

    readonly property real unit: height / 100
    property Item returnFocusTo: null
    property var item: ({})
    property var titles: []
    property string message: ""
    property bool needsKey: false
    readonly property alias count: grid.count
    signal titleChosen(var title, Item back)
    signal keysRequested()

    anchors.fill: parent
    visible: false
    z: 85

    function open(like, focusItem) {
        item = like
        returnFocusTo = focusItem
        visible = true
        ask()
    }
    function ask() {
        titles = []
        needsKey = false
        message = qsTr("Zoeken…")
        backButton.forceActiveFocus()
        streams.more(item)
    }
    function close() {
        visible = false
        titles = []
        if (returnFocusTo) returnFocusTo.forceActiveFocus()
    }
    function choose(index) {
        const t = titles[index]
        if (t) titleChosen(t, grid)
    }
    function noteFor(t) {
        if (!t.services) return ""
        return t.services.length === 0 ? qsTr("Nu nergens") : (t.paidOnly ? qsTr("Huur of koop: ") : "") + t.services.join(", ")
    }

    Connections {
        target: streams
        function onMoreFound(like, found, error) {
            if (!more.visible) return
            more.titles = found
            more.needsKey = error === "key"
            more.message = error === "key" ? qsTr("Hiervoor is een gratis sleutel van TMDB nodig.")
                         : error === "net" ? qsTr("Geen verbinding met TMDB. Probeer het later opnieuw.")
                         : found.length === 0 ? qsTr("Geen titels gevonden die hierop lijken.") : ""
            if (found.length > 0) {
                grid.currentIndex = 0
                grid.forceActiveFocus()
            } else if (more.needsKey) {
                keyButton.forceActiveFocus()
            }
        }
        function onUpdated(title) {
            const i = more.visible ? more.titles.findIndex(t => t.key === title.key) : -1
            if (i < 0) return
            more.titles[i] = title
            more.revision += 1
        }
        function onChanged() { if (more.visible && more.needsKey) more.ask() }
    }
    property int revision: 0

    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back || event.key === Qt.Key_Backspace) {
            close()
            event.accepted = true
        }
    }

    Rectangle { anchors.fill: parent; color: "#14161c" }
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; hoverEnabled: true }

    Text {
        id: title
        textFormat: Text.PlainText   // titel van de aanbieder
        x: more.unit * 7
        y: more.unit * 5
        width: buttons.x - x - more.unit * 3
        elide: Text.ElideRight
        color: "white"
        font.pixelSize: (more.unit * 4) * appModel.fontScale
        font.weight: Font.Bold
        text: qsTr("Meer zoals %1").arg(more.item.title || "")
    }
    Row {
        id: buttons
        anchors.right: parent.right
        anchors.rightMargin: more.unit * 7
        anchors.verticalCenter: title.verticalCenter
        spacing: more.unit * 1.5
        PillButton {
            id: keyButton
            unit: more.unit * 0.85
            visible: more.needsKey
            text: qsTr("Sleutel invullen…")
            onClicked: more.keysRequested()
            KeyNavigation.right: backButton
        }
        PillButton {
            id: backButton
            unit: more.unit * 0.85
            icon: "\uE72B"
            text: qsTr("Terug")
            onClicked: more.close()
            Keys.onDownPressed: if (grid.count > 0) grid.forceActiveFocus()
        }
    }
    Text {
        textFormat: Text.PlainText
        anchors.centerIn: grid
        width: grid.width * 0.7
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        color: "#d6d9de"
        font.pixelSize: (more.unit * 2.8) * appModel.fontScale
        text: more.message
    }

    GridView {
        id: grid
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: title.bottom
        anchors.bottom: source.top
        anchors.leftMargin: more.unit * 6
        anchors.rightMargin: more.unit * 6
        anchors.topMargin: more.unit * 2.5
        anchors.bottomMargin: more.unit
        readonly property int columns: Math.max(4, Math.floor(width / (more.unit * 26)))
        cellWidth: Math.floor(width / columns)
        cellHeight: sample.implicitHeight + (cellWidth - sample.implicitWidth) * sample.ratio + more.unit * 1.5
        clip: true
        keyNavigationEnabled: true
        highlightMoveDuration: 150
        model: more.titles.length
        delegate: PosterTile {
            unit: more.unit
            width: grid.cellWidth
            height: grid.cellHeight
            modelData: (more.revision, more.titles[index]) || ({})
            note: more.noteFor(modelData)
            selected: grid.activeFocus && grid.currentIndex === index
            onActivated: { grid.currentIndex = index; grid.forceActiveFocus(); more.choose(index) }
            onHovered: { grid.currentIndex = index; grid.forceActiveFocus() }
        }
        Keys.onReturnPressed: more.choose(currentIndex)
        Keys.onEnterPressed: more.choose(currentIndex)
        Keys.onUpPressed: (event) => {
            if (currentIndex < columns) backButton.forceActiveFocus()
            else event.accepted = false
        }
    }
    PosterTile { id: sample; visible: false; unit: more.unit; modelData: ({}); index: -1 }

    // Verplichte bronvermelding
    Text {
        id: source
        textFormat: Text.PlainText
        x: more.unit * 7
        width: parent.width - more.unit * 14
        y: parent.height - height - more.unit * 3
        wrapMode: Text.WordWrap
        color: "#a8acb3"
        font.pixelSize: more.unit * 1.7 * appModel.fontScale
        text: qsTr("Aanbod in Nederland: JustWatch, via TMDB.") + " " + qsTr("Dit product gebruikt de TMDB API, maar is niet door TMDB goedgekeurd of gecertificeerd.")
    }
}
