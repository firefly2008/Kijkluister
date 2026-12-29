// Film of serie, gedeeld door de eigen bibliotheek en de tv-aanbieder: beeld over de volle breedte, knoppen,
// gegevens, cast en bij series de afleveringen met een plaatje. Bij de afleveringen schuift de pagina omhoog.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: page

    property real unit: 10
    property bool classic: false           // 4.29, de stijl van voor 4.28: poster links, effen achtergrond
    property var item: null
    property string meta: ""
    property string note: ""               // bijvoorbeeld de regisseur
    property string about: ""
    property var facts: []                 // [{ glyph, text }]
    property var episodes: []
    property var cast: []                  // [{ name, role, photo }]
    property var episodeTitle: (e) => ""
    property var episodeMeta: (e) => ""
    property var episodeProgress: (e) => -1
    readonly property alias accent: art.accent
    readonly property alias episodeList: list
    readonly property alias castView: castList   // test
    default property alias actions: actionRow.data
    signal episodeChosen(int index)
    signal episodeMenu(int index)

    readonly property bool hasEpisodes: episodes.length > 0
    readonly property bool scrolled: hasEpisodes && list.activeFocus

    function showEpisode(index) {
        list.currentIndex = index
        list.positionViewAtIndex(index, ListView.Beginning)
    }
    function focusActions() {
        const b = actionRow.buttons()[0]
        if (b) b.forceActiveFocus()
    }

    MediaBackdrop {
        id: art
        anchors.fill: parent
        source: page.item && !page.classic ? page.item.backdrop || "" : ""
        poster: page.item && !page.classic ? page.item.poster || "" : ""
        pictureHeight: page.unit * (page.hasEpisodes ? 54 : 62)
        offset: body.y
    }

    Item {
        id: body
        width: parent.width
        height: parent.height
        y: page.scrolled ? -(lower.y - page.unit * 3) : 0
        Behavior on y { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }

        RoundedImage {
            id: cover
            visible: page.classic
            x: page.unit * 6
            y: page.unit * 7
            width: page.unit * 31
            height: width * 1.5
            radius: page.unit
            ground: art.ambient
            empty: "#24ffffff"
            source: page.classic && page.item ? page.item.poster || "" : ""
        }
        Column {
            id: info
            x: page.unit * (page.classic ? 42 : 8)
            // Onderaan uitgelijnd boven de cast, zodat een lange titel gewoon hoger begint
            y: page.classic ? cover.y : Math.max(page.unit * 5, (page.hasEpisodes ? page.unit * 57 : castTitle.visible ? page.unit * 65 : page.unit * 86) - height)
            width: page.classic ? page.width - x - page.unit * 8 : page.unit * 104
            spacing: page.unit * 1.6
            readonly property bool large: appModel.fontScale > 1.1
            Text {
                textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                width: parent.width
                wrapMode: Text.Wrap
                maximumLineCount: info.large ? 1 : 2
                elide: Text.ElideRight
                color: "white"
                font.pixelSize: (page.unit * (page.classic ? 4.8 : 6.6)) * appModel.fontScale
                font.weight: Font.Bold
                lineHeight: 0.95
                text: page.item ? page.item.title || "" : ""
            }
            Text {
                textFormat: Text.PlainText
                width: parent.width
                visible: text !== ""
                elide: Text.ElideRight
                color: "#e8eaed"
                font.pixelSize: (page.unit * 2.2) * appModel.fontScale
                font.weight: Font.DemiBold
                text: page.meta
            }
            Flow {                             // grote letters of veel knoppen: op een tweede regel verder
                id: actionRow
                width: page.classic ? info.width : page.width - page.unit * 16
                spacing: page.unit * 1.3
                function buttons() {
                    return Array.from(children).filter(b => b.visible && b.enabled && b.clicked !== undefined)
                }
                function move(step) {
                    const all = buttons(), i = all.findIndex(b => b.activeFocus) + step
                    if (i >= 0 && i < all.length) all[i].forceActiveFocus()
                }
                Keys.onLeftPressed: move(-1)
                Keys.onRightPressed: move(1)
                Keys.onUpPressed: (event) => { event.accepted = true }
                Keys.onDownPressed: if (page.hasEpisodes) list.forceActiveFocus()
            }
            Row {
                spacing: page.unit
                visible: page.facts.length > 0
                Repeater {
                    model: page.facts
                    Rectangle {
                        id: fact
                        required property var modelData
                        width: factRow.width + page.unit * 2.8
                        height: page.unit * 3.8
                        radius: height / 2
                        color: "#24ffffff"
                        border.width: 1
                        border.color: "#26ffffff"
                        Row {
                            id: factRow
                            anchors.centerIn: parent
                            spacing: page.unit * 0.8
                            Text {
                                textFormat: Text.PlainText
                                anchors.verticalCenter: parent.verticalCenter
                                color: fact.modelData.star ? "#ffc83d" : "#d6d9de"
                                font.family: fact.modelData.star ? Qt.application.font.family : "Segoe MDL2 Assets"
                                font.pixelSize: page.unit * 1.7
                                text: fact.modelData.star ? "★" : fact.modelData.glyph
                            }
                            Text {
                                textFormat: Text.PlainText
                                anchors.verticalCenter: parent.verticalCenter
                                color: "white"
                                font.pixelSize: (page.unit * 1.7) * appModel.fontScale
                                font.weight: Font.DemiBold
                                text: fact.modelData.text
                            }
                        }
                    }
                }
            }
            Text {
                textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                width: parent.width
                wrapMode: Text.Wrap
                maximumLineCount: info.large ? 2 : page.hasEpisodes ? 3 : castTitle.visible ? 4 : 8
                elide: Text.ElideRight
                color: "#e8eaed"
                font.pixelSize: (page.unit * 2.1) * appModel.fontScale
                lineHeight: 1.18
                text: page.about
            }
            Text {
                textFormat: Text.PlainText
                width: parent.width
                visible: text !== ""
                elide: Text.ElideRight
                color: "#b8bcc4"
                font.pixelSize: (page.unit * 1.9) * appModel.fontScale
                text: page.note
            }
        }

        // --- Afleveringen ---
        Item {
            id: lower
            y: info.y + info.height + page.unit * 4
            width: parent.width
            height: page.height - page.unit * 3
        }
        Text {
            id: episodeHeading
            textFormat: Text.PlainText
            x: info.x
            anchors.top: lower.top
            width: list.width - episodeCount.width - page.unit * 4
            visible: page.hasEpisodes
            elide: Text.ElideRight
            color: "white"
            font.pixelSize: (page.unit * 2.7) * appModel.fontScale
            font.weight: Font.Bold
            text: page.scrolled && page.item ? page.item.title : qsTr("Afleveringen")
        }
        Text {
            id: episodeCount
            textFormat: Text.PlainText
            anchors.right: list.right
            anchors.rightMargin: page.unit
            anchors.baseline: episodeHeading.baseline
            visible: page.hasEpisodes
            color: "#b8bcc4"
            font.pixelSize: (page.unit * 1.9) * appModel.fontScale
            text: page.episodes.length === 1 ? qsTr("1 aflevering") : qsTr("%1 afleveringen").arg(page.episodes.length)
        }
        ListView {
            id: list
            anchors.left: info.left
            anchors.top: episodeHeading.bottom
            anchors.topMargin: page.unit * 1.5
            anchors.bottom: lower.bottom
            width: page.classic ? info.width : page.width - page.unit * (castList.count > 0 ? 70 : 16)
            visible: page.hasEpisodes
            enabled: page.hasEpisodes
            clip: true
            keyNavigationEnabled: true
            highlightMoveDuration: 140
            bottomMargin: page.unit * 3
            model: page.episodes
            delegate: Rectangle {
                id: row
                required property int index
                required property var modelData
                readonly property bool current: list.activeFocus && list.currentIndex === index
                readonly property real progress: page.episodeProgress(modelData)
                width: list.width
                height: Math.max(page.unit * (page.classic ? 6 : 12.4), lines.height + page.unit * 2)
                radius: page.unit * 1.4
                // Dekkend, want de ronde hoeken van het plaatje worden met deze kleur afgedekt
                color: current ? Qt.tint(art.ambient, "#38ffffff") : art.ambient
                border.width: current ? Math.max(2, page.unit * 0.3) : 0
                border.color: "white"
                Rectangle {
                    anchors.bottom: parent.bottom
                    x: page.unit * 1.2
                    width: parent.width - page.unit * 2.4
                    height: 1
                    color: "#1cffffff"
                    visible: !row.current
                }
                RoundedImage {
                    id: still
                    visible: !page.classic
                    x: page.unit * 1.2
                    anchors.verticalCenter: parent.verticalCenter
                    width: page.classic ? 0 : page.unit * 17.8
                    height: width * 9 / 16
                    radius: page.unit
                    ground: row.color
                    empty: "#24ffffff"
                    source: page.classic ? "" : row.modelData.still || (page.item ? page.item.backdrop || "" : "")
                    Text {
                        textFormat: Text.PlainText
                        anchors.centerIn: parent
                        visible: !still.ready
                        color: "#b8bcc4"
                        font.pixelSize: page.unit * 2.2
                        text: row.modelData.code || ""
                    }
                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: page.unit * 0.8
                        visible: row.progress >= 0
                        height: page.unit * 0.5
                        radius: height / 2
                        color: "#99000000"
                        Rectangle {
                            width: parent.width * Math.max(0.04, Math.min(1, row.progress))
                            height: parent.height
                            radius: height / 2
                            color: "white"
                        }
                    }
                }
                Column {
                    id: lines
                    anchors.left: still.right
                    anchors.leftMargin: page.unit * 2
                    anchors.right: parent.right
                    anchors.rightMargin: page.unit * 2
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: page.unit * 0.4
                    Text {
                        textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                        width: parent.width
                        elide: Text.ElideRight
                        color: "white"
                        font.pixelSize: (page.unit * 2.3) * appModel.fontScale
                        font.weight: Font.DemiBold
                        text: page.episodeTitle(row.modelData)
                    }
                    Text {
                        textFormat: Text.PlainText
                        width: parent.width
                        visible: text !== ""
                        elide: Text.ElideRight
                        color: "#c8ccd3"
                        font.pixelSize: (page.unit * 1.7) * appModel.fontScale
                        text: page.episodeMeta(row.modelData)
                    }
                    Text {
                        textFormat: Text.PlainText
                        width: parent.width
                        visible: text !== ""
                        wrapMode: Text.Wrap
                        maximumLineCount: row.current ? 4 : 2
                        elide: Text.ElideRight
                        color: row.current ? "#e8eaed" : "#b8bcc4"
                        font.pixelSize: (page.unit * 1.7) * appModel.fontScale
                        text: page.classic && !row.current ? "" : row.modelData.overview || ""
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: (mouse) => {
                        list.currentIndex = row.index
                        list.forceActiveFocus()
                        if (mouse.button === Qt.RightButton) page.episodeMenu(row.index)
                        else page.episodeChosen(row.index)
                    }
                }
            }
            Keys.onReturnPressed: page.episodeChosen(currentIndex)
            Keys.onEnterPressed: page.episodeChosen(currentIndex)
            Keys.onMenuPressed: page.episodeMenu(currentIndex)
            Keys.onUpPressed: (event) => {
                if (currentIndex <= 0) page.focusActions()
                else event.accepted = false
            }
        }

        // --- Cast: bij films onder de gegevens, bij series naast de afleveringen ---
        Text {
            id: castTitle
            textFormat: Text.PlainText
            x: castList.x
            y: page.hasEpisodes ? lower.y : page.unit * 69
            visible: castList.count > 0
            color: "white"
            font.pixelSize: (page.unit * 2.7) * appModel.fontScale
            font.weight: Font.Bold
            text: qsTr("Cast")
        }
        GridView {
            id: castList
            readonly property int perRow: Math.floor(width / cellWidth)
            x: page.hasEpisodes ? page.width - page.unit * 56 : info.x
            anchors.top: castTitle.bottom
            anchors.topMargin: page.unit * 1.5
            width: page.hasEpisodes ? page.unit * 50 : page.width - info.x - page.unit * 8
            height: cellHeight * (page.hasEpisodes ? 3 : 1)
            cellWidth: page.unit * (page.hasEpisodes ? 12.5 : 13.5)
            cellHeight: page.unit * 24.5
            interactive: false
            clip: true
            model: page.classic && page.hasEpisodes ? [] : page.cast.slice(0, perRow * (page.hasEpisodes ? 3 : 1))
            delegate: Item {
                id: person
                required property var modelData
                readonly property bool photoReady: photo.ready   // test
                width: castList.cellWidth
                height: castList.cellHeight
                RoundedImage {
                    id: photo
                    width: parent.width - page.unit * 1.5
                    height: width * 1.35
                    radius: page.unit * 1.2
                    ground: art.ambient
                    empty: "#24ffffff"
                    source: person.modelData.photo || ""
                    picture.sourceSize.width: 200
                    Text {
                        // Voorletters zolang er geen foto is
                        textFormat: Text.PlainText
                        anchors.centerIn: parent
                        visible: !photo.ready
                        color: "#d6d9de"
                        font.pixelSize: page.unit * 2.8
                        font.weight: Font.DemiBold
                        text: String(person.modelData.name || "").split(" ").filter(w => w !== "").map(w => w[0]).filter((c, i, all) => i === 0 || i === all.length - 1).join("").toUpperCase()
                    }
                }
                Text {
                    id: personName
                    textFormat: Text.PlainText   // geen HTML uit zenderlijsten/gidsen uitvoeren
                    anchors.top: photo.bottom
                    anchors.topMargin: page.unit * 0.7
                    width: photo.width
                    elide: Text.ElideRight
                    color: "white"
                    font.pixelSize: (page.unit * 1.6) * appModel.fontScale
                    font.weight: Font.DemiBold
                    text: person.modelData.name || ""
                }
                Text {
                    textFormat: Text.PlainText
                    anchors.top: personName.bottom
                    width: photo.width
                    elide: Text.ElideRight
                    color: "#b8bcc4"
                    font.pixelSize: (page.unit * 1.4) * appModel.fontScale
                    text: person.modelData.role || ""
                }
            }
        }
    }
}
