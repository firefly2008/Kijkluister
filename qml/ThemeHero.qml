// Uitgelichte titel boven de rijen (Google TV- en Apple TV-thema): de nieuwste films en series van de tv-aanbieder,
// met knoppen en stippen. De titels komen uit showcase.cpp, het beeld staat in ShowcaseBackdrop.qml.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: hero

    property real unit: 10
    property bool apple: false
    property var items: []
    property int index: 0
    property bool turning: false           // vanzelf naar de volgende titel
    readonly property var item: items.length > 0 ? items[Math.min(index, items.length - 1)] : null
    readonly property real side: unit * 4
    signal playRequested(var item)
    signal infoRequested(var item)
    signal listRequested(var item)
    signal exitUp()
    signal exitDown()

    function enter() { playButton.forceActiveFocus() }
    function step(by) { if (items.length > 0) index = (index + by + items.length) % items.length }
    readonly property Item playItem: playButton
    // Staat alles in het vlak? (zelftest)
    readonly property bool fits: content.height <= height

    onItemsChanged: if (index >= items.length) index = 0

    Timer {
        interval: 9000
        repeat: true
        // Heb je een knop vast, dan verandert de titel niet onder je vingers
        running: hero.visible && hero.turning && !hero.activeFocus && hero.items.length > 1
        onTriggered: hero.step(1)
    }

    function metaLine(it) {
        if (!it) return ""
        const parts = [it.kind === "show" ? qsTr("Serie") : qsTr("Film")]
        if (it.genres) parts.push(String(it.genres).split(/[,\/]/).slice(0, 2).map(g => g.trim()).filter(g => g !== "").join(", "))
        if (it.year) parts.push(it.year)
        if (it.runtime) parts.push(qsTr("%1 min").arg(it.runtime))
        if (it.rating > 0) parts.push("★ " + Number(it.rating).toFixed(1))
        return parts.join("  ·  ")
    }

    Keys.onUpPressed: exitUp()
    Keys.onDownPressed: exitDown()

    Column {
        id: content
        x: hero.side
        anchors.bottom: parent.bottom
        anchors.bottomMargin: hero.unit * 2.5
        width: Math.min(parent.width * 0.5, hero.unit * 88)
        spacing: hero.unit * 1.3

        Text {
            textFormat: Text.PlainText   // titel van de aanbieder
            width: parent.width
            color: hero.apple ? "white" : "#c4c7cc"
            opacity: hero.apple ? 0.85 : 1
            font.pixelSize: hero.unit * 2 * appModel.fontScale
            font.weight: Font.DemiBold
            text: qsTr("Nieuw bij je tv-aanbieder")
        }
        Text {
            textFormat: Text.PlainText
            width: parent.width
            color: "white"
            font.pixelSize: hero.unit * (hero.apple ? 7.6 : 6.4) * Math.min(1.1, appModel.fontScale)
            font.weight: hero.apple ? Font.Black : Font.DemiBold
            minimumPixelSize: hero.unit * 4
            fontSizeMode: Text.Fit
            height: Math.min(implicitHeight, hero.unit * (hero.apple ? 18 : 15))
            lineHeight: 0.95
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
            text: hero.item ? hero.item.name || hero.item.title : ""
        }
        Text {
            textFormat: Text.PlainText
            width: parent.width
            color: "#e3e5e8"
            font.pixelSize: hero.unit * 2.1 * appModel.fontScale
            font.weight: Font.Medium
            elide: Text.ElideRight
            text: hero.metaLine(hero.item)
        }
        Text {
            textFormat: Text.PlainText
            width: parent.width
            visible: text !== ""
            color: "#c9ccd1"
            font.pixelSize: hero.unit * 2.1 * appModel.fontScale
            lineHeight: 1.15
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
            text: hero.item && hero.item.overview ? hero.item.overview : ""
        }
        Item { width: 1; height: hero.unit * 0.2 }
        Row {
            spacing: hero.unit * 1.4
            PillButton {
                id: playButton
                focus: true
                unit: hero.unit
                height: hero.unit * 5.6
                primary: true
                accent: hero.apple ? "#e8eaed" : "#d3e3fd"
                icon: "\uE768"
                text: qsTr("Speel af")
                onClicked: hero.playRequested(hero.item)
                KeyNavigation.right: listButton
            }
            PillButton {
                id: listButton
                readonly property bool on: { watchlist.revision; return hero.item !== null && watchlist.hasTitle("vod:" + hero.item.key) }
                unit: hero.unit
                height: hero.unit * 5.6
                icon: on ? "\uE73E" : "\uE710"
                Accessible.name: on ? qsTr("Van kijklijst halen") : qsTr("Op kijklijst")
                onClicked: hero.listRequested(hero.item)
                KeyNavigation.right: infoButton
            }
            PillButton {
                id: infoButton
                unit: hero.unit
                height: hero.unit * 5.6
                icon: "\uE946"
                Accessible.name: qsTr("Meer informatie")
                onClicked: hero.infoRequested(hero.item)
                KeyNavigation.right: nextButton
            }
            PillButton {
                id: nextButton
                visible: hero.items.length > 1
                unit: hero.unit
                height: hero.unit * 5.6
                icon: "\uE76C"
                Accessible.name: qsTr("Volgende titel")
                onClicked: hero.step(1)
            }
        }
    }

    // Stippen: midden (Apple TV) of rechts (Google TV); de gekozen is een streepje
    Rectangle {
        visible: hero.items.length > 1
        anchors.bottom: parent.bottom
        anchors.bottomMargin: hero.unit * 3
        x: hero.apple ? (parent.width - width) / 2 : parent.width - width - hero.side
        width: dots.width + hero.unit * 2.4
        height: hero.unit * 2.4
        radius: height / 2
        color: hero.apple ? "#33ffffff" : "transparent"
        Row {
            id: dots
            anchors.centerIn: parent
            spacing: hero.unit * 1
            Repeater {
                model: hero.items.length
                Rectangle {
                    required property int index
                    readonly property bool here: index === hero.index
                    width: hero.unit * (here ? 2.6 : 0.8)
                    height: hero.unit * 0.8
                    radius: height / 2
                    color: here ? "white" : "#80ffffff"
                    Behavior on width { NumberAnimation { duration: 200 } }
                    MouseArea { anchors.fill: parent; anchors.margins: -hero.unit * 0.6; onClicked: hero.index = parent.index }
                }
            }
        }
    }
}
