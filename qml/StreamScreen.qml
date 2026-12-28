// Een film of serie uit het zoekscherm (4.27): waar staat hij in Nederland, wat kost huren of kopen,
// en met OK meteen naar die titel bij de dienst. Gegevens uit streamsearch.cpp.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: screen

    readonly property real unit: height / 100
    property Item returnFocusTo: null
    property var title: ({})
    property bool loading: false
    property var owned: null          // dezelfde titel in de eigen bibliotheek
    property alias optionCount: list.count
    signal optionChosen(var title, var option)
    signal ownedChosen(var item)
    signal keysRequested()

    anchors.fill: parent
    visible: false
    z: 90

    function open(item, ownedItem, focusItem) {
        title = item
        owned = ownedItem || null
        returnFocusTo = focusItem
        loading = true
        visible = true
        trailerButton.forceActiveFocus()
        streams.load(item)
    }
    // Zelfde titel nog een keer ophalen (na het invullen van een sleutel)
    function reload() { reloadTimer.restart() }
    Timer {
        id: reloadTimer
        interval: 300   // bij Bewaren veranderen alle sleutels vlak na elkaar
        onTriggered: if (screen.visible) { screen.loading = true; streams.load(screen.title) }
    }
    function close() {
        visible = false
        if (returnFocusTo) returnFocusTo.forceActiveFocus()
    }
    function optionAt(index) {
        return (title.options || [])[index]
    }
    function typeLabel(type) {
        return { subscription: qsTr("Bij je abonnement"), free: qsTr("Gratis"), ads: qsTr("Met reclame"),
                 addon: qsTr("Met een extra kanaal"), rent: qsTr("Huren"), buy: qsTr("Kopen") }[type] || ""
    }
    function howLabel(how) {
        return { direct: qsTr("Direct openen"), search: qsTr("Zoeken bij de dienst"), home: qsTr("Startpagina openen"),
                 page: qsTr("Bekijken bij TMDB") }[how] || ""
    }

    Connections {
        target: streams
        function onLoaded(found) {
            if (!screen.visible || found.key !== screen.title.key) return
            screen.title = found
            screen.loading = false
            // Het liefst staat de keuze meteen op de eerste dienst
            if (list.count > 0 && trailerButton.activeFocus) {
                list.currentIndex = 0
                list.forceActiveFocus()
            }
        }
    }

    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back || event.key === Qt.Key_Backspace) {
            close()
            event.accepted = true
        }
    }

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; hoverEnabled: true }
    MediaBackdrop {
        id: art
        anchors.fill: parent
        source: screen.visible ? screen.title.backdrop || "" : ""
        poster: screen.visible ? screen.title.poster || "" : ""
        pictureHeight: height * 0.62
    }

    Rectangle {
        id: poster
        x: screen.unit * 6
        y: screen.unit * 8
        width: screen.unit * 34
        height: width * 1.5
        radius: screen.unit
        color: "#1b1f26"
        Text {
            textFormat: Text.PlainText
            anchors.centerIn: parent
            text: "\uE8B2"
            font.family: "Segoe MDL2 Assets"
            font.pixelSize: screen.unit * 10
            color: "#a8acb3"
            visible: posterImage.status !== Image.Ready
        }
        Image {
            id: posterImage
            anchors.fill: parent
            source: screen.visible ? screen.title.poster || "" : ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }
    }

    Column {
        id: info
        anchors.left: poster.right
        anchors.leftMargin: screen.unit * 5
        anchors.right: parent.right
        anchors.rightMargin: screen.unit * 6
        anchors.top: poster.top
        spacing: screen.unit * 1.4

        Text {
            textFormat: Text.PlainText   // titel komt van internet
            width: parent.width
            elide: Text.ElideRight
            text: screen.title.title || ""
            color: "white"
            font.pixelSize: screen.unit * 5 * appModel.fontScale
            font.weight: Font.DemiBold
        }
        Text {
            textFormat: Text.PlainText
            width: parent.width
            elide: Text.ElideRight
            color: "#c4c7cc"
            font.pixelSize: screen.unit * 2.4 * appModel.fontScale
            text: {
                const t = screen.title
                const parts = [t.kind === "show" ? qsTr("Serie") : qsTr("Film")]
                if (t.year) parts.push(t.year)
                if (t.runtime > 0) parts.push(qsTr("%1 min").arg(t.runtime))
                if (t.seasons > 0) parts.push(t.seasons === 1 ? qsTr("1 seizoen") : qsTr("%1 seizoenen").arg(t.seasons))
                if (t.genres) parts.push(t.genres)
                if (t.rating > 0) parts.push("★ " + t.rating.toFixed(1).replace(".", uiLanguage === "en" ? "." : ","))
                return parts.join("  ·  ")
            }
        }
        Text {
            textFormat: Text.PlainText
            width: parent.width
            wrapMode: Text.WordWrap
            maximumLineCount: 4
            elide: Text.ElideRight
            color: "#e6e8eb"
            font.pixelSize: screen.unit * 2.4 * appModel.fontScale
            text: screen.title.overview || ""
            visible: text !== ""
        }
        Row {
            spacing: screen.unit * 1.5
            PillButton {
                id: ownedButton
                unit: screen.unit
                visible: screen.owned !== null
                text: qsTr("Je hebt hem zelf: openen")
                onClicked: screen.ownedChosen(screen.owned)
                KeyNavigation.right: trailerButton
                KeyNavigation.down: list.count > 0 ? list : null
            }
            PillButton {
                id: trailerButton
                unit: screen.unit
                icon: "\uE714"
                text: qsTr("Trailer")
                onClicked: library.findTrailer(screen.title)
                KeyNavigation.left: ownedButton.visible ? ownedButton : null
                KeyNavigation.right: keyButton.visible ? keyButton : backButton
                KeyNavigation.down: list.count > 0 ? list : null
            }
            PillButton {
                id: keyButton
                unit: screen.unit
                visible: !streams.exact
                text: qsTr("Prijzen aanzetten…")
                onClicked: screen.keysRequested()
                KeyNavigation.left: trailerButton
                KeyNavigation.right: backButton
                KeyNavigation.down: list.count > 0 ? list : null
            }
            PillButton {
                id: backButton
                unit: screen.unit
                text: qsTr("Terug")
                onClicked: screen.close()
                KeyNavigation.left: keyButton.visible ? keyButton : trailerButton
                KeyNavigation.down: list.count > 0 ? list : null
            }
        }
        Text {
            textFormat: Text.PlainText
            width: parent.width
            wrapMode: Text.WordWrap
            color: "#c4c7cc"
            font.pixelSize: screen.unit * 2.4 * appModel.fontScale
            visible: text !== ""
            text: screen.loading ? qsTr("Diensten opzoeken…")
                  : (screen.title.note || (list.count === 0 ? qsTr("Deze titel staat nu bij geen enkele streamingdienst in Nederland.") : ""))
        }
    }

    ListView {
        id: list
        anchors.left: info.left
        anchors.right: info.right
        anchors.top: info.bottom
        anchors.topMargin: screen.unit * 2
        anchors.bottom: source.top
        anchors.bottomMargin: screen.unit * 1.5
        clip: true
        spacing: screen.unit * 0.8
        model: screen.loading ? [] : (screen.title.options || [])
        highlightMoveDuration: 120

        delegate: Rectangle {
            id: row
            required property int index
            required property var modelData
            readonly property bool current: list.activeFocus && list.currentIndex === index
            width: list.width
            height: screen.unit * 7.6
            radius: screen.unit * 1.2
            color: current ? "#40ffffff" : "#1cffffff"
            border.width: current ? Math.max(2, screen.unit * 0.3) : 0
            border.color: "white"

            Rectangle {
                id: logo
                anchors.left: parent.left
                anchors.leftMargin: screen.unit * 1.2
                anchors.verticalCenter: parent.verticalCenter
                width: screen.unit * 5.4
                height: width
                radius: screen.unit
                color: "#2a2f38"
                clip: true
                Text {
                    textFormat: Text.PlainText
                    anchors.centerIn: parent
                    visible: logoImage.status !== Image.Ready
                    text: row.modelData.name.charAt(0)
                    color: "white"
                    font.pixelSize: screen.unit * 3
                }
                Image {
                    id: logoImage
                    anchors.fill: parent
                    source: row.modelData.logo || ""
                    asynchronous: true
                }
            }
            Column {
                anchors.left: logo.right
                anchors.leftMargin: screen.unit * 2
                anchors.right: how.left
                anchors.rightMargin: screen.unit * 2
                anchors.verticalCenter: parent.verticalCenter
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    elide: Text.ElideRight
                    text: row.modelData.name
                    color: "white"
                    font.pixelSize: screen.unit * 2.7 * appModel.fontScale
                }
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    elide: Text.ElideRight
                    text: screen.typeLabel(row.modelData.type) + (row.modelData.price ? "  ·  " + row.modelData.price : "")
                    color: row.current ? "#e6e8eb" : "#a8acb3"
                    font.pixelSize: screen.unit * 2.1 * appModel.fontScale
                }
            }
            Text {
                id: how
                textFormat: Text.PlainText
                anchors.right: parent.right
                anchors.rightMargin: screen.unit * 2
                anchors.verticalCenter: parent.verticalCenter
                text: screen.howLabel(row.modelData.how)
                color: row.current ? "white" : "#a8acb3"
                font.pixelSize: screen.unit * 2.1 * appModel.fontScale
            }
            MouseArea {
                anchors.fill: parent
                onClicked: { list.currentIndex = row.index; list.forceActiveFocus(); screen.optionChosen(screen.title, row.modelData) }
            }
        }
        Keys.onReturnPressed: if (currentIndex >= 0) screen.optionChosen(screen.title, screen.optionAt(currentIndex))
        Keys.onEnterPressed: if (currentIndex >= 0) screen.optionChosen(screen.title, screen.optionAt(currentIndex))
        Keys.onUpPressed: (event) => {
            if (currentIndex > 0) event.accepted = false
            else (ownedButton.visible ? ownedButton : trailerButton).forceActiveFocus()
        }
    }

    // Verplichte bronvermelding
    Text {
        id: source
        textFormat: Text.PlainText
        x: screen.unit * 6
        width: parent.width - screen.unit * 12
        y: parent.height - height - screen.unit * 4
        wrapMode: Text.WordWrap
        color: "#a8acb3"
        font.pixelSize: screen.unit * 1.8 * appModel.fontScale
        text: qsTr("Aanbod in Nederland: JustWatch, via TMDB.") + (screen.title.exact ? " " + qsTr("Prijzen en links: Streaming Availability API van Movie of the Night.") : "")
              + " " + qsTr("Dit product gebruikt de TMDB API, maar is niet door TMDB goedgekeurd of gecertificeerd.")
    }
}
