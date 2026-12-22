// Weeroverzicht (4.25): regen voor de komende twee uur (Buienradar) en het weer voor een week. Opent met een klik (of OK) op het weer naast de klok.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: week

    readonly property real unit: height / 100
    property Item returnFocusTo: null
    signal settingsRequested()

    anchors.fill: parent
    visible: false
    z: 120

    function open(focusItem) {
        returnFocusTo = focusItem
        visible = true
        weather.refreshRain()
        closeButton.forceActiveFocus()
        console.info("Weather week opened", weather.days.length, "days")
    }

    function close() {
        visible = false
        if (returnFocusTo) returnFocusTo.forceActiveFocus()
    }

    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back || event.key === Qt.Key_Backspace) {
            close()
            event.accepted = true
        }
    }

    Rectangle {
        anchors.fill: parent
        color: "#f20b0c0f"
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onClicked: week.close() }
    }

    Column {
        x: week.unit * 6
        y: week.unit * 6
        width: parent.width - week.unit * 12
        spacing: week.unit * 1

        Text {
            textFormat: Text.PlainText   // plaatsnaam komt van internet
            width: parent.width
            elide: Text.ElideRight
            text: weather.place ? qsTr("Weer deze week in %1").arg(weather.place) : qsTr("Weer deze week")
            color: "white"
            font.pixelSize: week.unit * 4.2 * appModel.fontScale
            font.weight: Font.DemiBold
        }
        Text {
            textFormat: Text.PlainText
            text: qsTr("Nu: ") + weather.icon + " " + weather.summary
            color: "#c4c7cc"
            font.pixelSize: week.unit * 2.8 * appModel.fontScale
        }
    }

    Timer {
        interval: 5 * 60000
        running: week.visible
        repeat: true
        onTriggered: weather.refreshRain()
    }

    // --- Regen: een staafje per vijf minuten ---
    Rectangle {
        id: rainPanel
        visible: weather.rainArea
        x: week.unit * 6
        y: week.unit * 18
        width: parent.width - week.unit * 12
        height: week.unit * 21
        radius: week.unit * 1.6
        color: "#1a1f27"

        Column {
            id: rainInfo
            x: week.unit * 2.5
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width * 0.32
            spacing: week.unit * 0.8
            Text {
                textFormat: Text.PlainText
                text: qsTr("Regen, komende twee uur")
                color: "#a8acb3"
                font.pixelSize: week.unit * 2 * appModel.fontScale
            }
            Text {
                textFormat: Text.PlainText
                width: parent.width
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
                text: weather.rainText
                color: "white"
                font.pixelSize: week.unit * 2.8 * appModel.fontScale
                font.weight: Font.DemiBold
            }
        }

        Item {
            id: chart
            anchors.left: rainInfo.right
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.leftMargin: week.unit * 3
            anchors.rightMargin: week.unit * 3
            anchors.topMargin: week.unit * 2
            anchors.bottomMargin: week.unit * 4.6
            visible: weather.rain.length > 0
            // Wortelschaal tot 10 mm per uur: ook motregen is te zien
            function bar(mm) { return mm < 0.1 ? 0 : Math.max(0.06, Math.min(1, Math.sqrt(mm / 10))) * height }

            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: Math.max(1, week.unit * 0.15); color: "#5a606b" }
            Repeater {
                model: weather.rain
                Item {
                    id: slot
                    required property var modelData
                    required property int index
                    x: index * width
                    width: chart.width / Math.max(1, weather.rain.length)
                    height: chart.height
                    Rectangle {
                        anchors.bottom: parent.bottom
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: parent.width * 0.7
                        height: chart.bar(slot.modelData.mm)
                        radius: week.unit * 0.3
                        color: "#5aa9f0"
                    }
                    Text {
                        textFormat: Text.PlainText
                        visible: slot.index % 6 === 0
                        anchors.top: parent.bottom
                        anchors.topMargin: week.unit * 0.6
                        text: slot.modelData.time
                        color: "#a8acb3"
                        font.pixelSize: week.unit * 1.8 * appModel.fontScale
                    }
                }
            }
        }
    }

    Row {
        id: cards
        x: week.unit * 6
        y: weather.rainArea ? week.unit * 41 : week.unit * 23
        width: parent.width - week.unit * 12
        height: weather.rainArea ? week.unit * 43 : week.unit * 58
        spacing: week.unit * 1.4

        Repeater {
            model: weather.days
            Rectangle {
                id: card
                required property var modelData
                required property int index
                width: (cards.width - cards.spacing * (weather.days.length - 1)) / Math.max(1, weather.days.length)
                height: cards.height
                radius: week.unit * 1.6
                color: index === 0 ? "#2a3a52" : "#1a1f27"

                component Line: Text {
                    textFormat: Text.PlainText
                    width: card.width - week.unit * 1.6
                    horizontalAlignment: Text.AlignHCenter
                    fontSizeMode: Text.HorizontalFit
                    minimumPixelSize: week.unit * 1.2
                    elide: Text.ElideRight
                    color: "#c4c7cc"
                    font.pixelSize: week.unit * 2.2 * appModel.fontScale
                }

                Column {
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: week.unit * (weather.rainArea ? 0.6 : 1.2)
                    Line { text: card.modelData.day; color: "white"; font.pixelSize: week.unit * 2.8 * appModel.fontScale; font.weight: Font.DemiBold }
                    Line { text: card.modelData.date }
                    Line { text: card.modelData.icon; font.pixelSize: week.unit * (weather.rainArea ? 5.5 : 8) }
                    Line { text: card.modelData.text; color: "white" }
                    Line { text: card.modelData.max + "°"; color: "white"; font.pixelSize: week.unit * (weather.rainArea ? 4 : 5) * appModel.fontScale; font.weight: Font.DemiBold }
                    Line { text: qsTr("min. %1°").arg(card.modelData.min) }
                    Line { text: "💧 " + card.modelData.rain + "%  ·  " + card.modelData.millimeters + " mm" }
                    Line { text: qsTr("Wind %1 %2").arg(card.modelData.windFrom).arg(card.modelData.beaufort) }
                }
            }
        }
    }

    Row {
        x: week.unit * 6
        y: week.unit * 86
        spacing: week.unit * 2
        FocusButton {
            id: closeButton
            unit: week.unit
            text: qsTr("Sluiten")
            onClicked: week.close()
            KeyNavigation.right: settingsButton
        }
        FocusButton {
            id: settingsButton
            unit: week.unit
            text: qsTr("Plaats of instellingen…")
            onClicked: { week.close(); week.settingsRequested() }
        }
        Text {
            textFormat: Text.PlainText
            height: closeButton.height
            verticalAlignment: Text.AlignVCenter
            text: weather.rainArea ? qsTr("Wind in Beaufort  ·  Bron: Open-Meteo, regen: Buienradar") : qsTr("Wind in Beaufort  ·  Bron: Open-Meteo")
            color: "#a8acb3"
            font.pixelSize: week.unit * 2 * appModel.fontScale
        }
    }
}
