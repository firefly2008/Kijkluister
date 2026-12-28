// Zenders testen (channeltest.cpp) en dode zenders uitzetten.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: panel

    readonly property real unit: height / 100
    property string group: ""          // categorie waar je vandaan komt
    property bool showOff: false       // rechts: uitgezette zenders in plaats van dode
    property var rows: []
    readonly property int offCount: (iptv.manageRevision, iptv.offChannels().length)
    readonly property int deadCount: (iptv.manageRevision, iptv.deadChannels().length)
    signal closed()

    anchors.fill: parent
    visible: false
    z: 100

    function open(groupName) {
        group = iptv.isFixedGroup(groupName) ? "" : groupName
        showOff = false
        visible = true
        refresh()
        scopes.focusFirst()
        console.info("Channel test panel opened")
    }
    function close() {
        visible = false
        closed()
    }
    function refresh() {
        rows = showOff ? iptv.offChannels() : iptv.deadChannels()
        list.currentIndex = Math.max(0, Math.min(list.currentIndex, rows.length - 1))
    }
    function minutes(n) {
        return n === 0 ? "" : n * 4 < 90 ? qsTr("ongeveer 1 minuut") : n * 4 < 5400 ? qsTr("tot %1 minuten").arg(Math.ceil(n * 4 / 60)) : qsTr("tot %1 uur").arg(Math.ceil(n * 4 / 3600))
    }
    function start(scope) {
        showOff = false
        channelTest.start(scope, group)
        refresh()
        if (channelTest.running) stopButton.forceActiveFocus()
    }
    // Eén zender aan of uit
    function toggle(index) {
        const r = rows[index]
        if (!r) return
        iptv.setChannelsOff([r.url], !showOff)
    }
    Connections {
        target: iptv
        function onManageChanged() {
            if (!panel.visible) return
            panel.refresh()
            if (panel.rows.length === 0 && list.activeFocus) scopes.focusFirst()
        }
    }
    Connections {
        target: channelTest
        function onCompleted() {
            if (!panel.visible) return
            Qt.callLater(() => { if (disableButton.visible) disableButton.forceActiveFocus(); else scopes.focusFirst() })
        }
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

    component Line: Text {
        textFormat: Text.PlainText
        width: parent.width
        wrapMode: Text.Wrap
        color: "#d5d8dc"
        font.pixelSize: (panel.unit * 2.2) * appModel.fontScale
    }

    Column {
        id: left
        x: panel.unit * 8
        y: panel.unit * 6
        width: parent.width * 0.46
        spacing: panel.unit * 1.8
        Text {
            textFormat: Text.PlainText
            color: "white"
            font.pixelSize: (panel.unit * 4) * appModel.fontScale
            font.weight: Font.DemiBold
            text: qsTr("Zenders testen")
        }
        Line {
            color: "#9fb4d0"
            text: qsTr("Kijkluister opent elke zender kort en kijkt of er beeld komt en hoe scherp het is. Dat gaat één voor één, omdat je aanbieder vaak maar één verbinding toestaat. Ga je kijken of opnemen, dan wacht de test vanzelf.")
        }

        Column {
            id: scopes
            visible: !channelTest.running
            width: parent.width
            spacing: panel.unit * 1.2
            // Nieuwe telling zodra er iets verandert
            readonly property var counts: (iptv.manageRevision, iptv.favoriteCount, iptv.totalCount, channelTest.running, panel.visible,
                { group: panel.group !== "" ? channelTest.countFor("group", panel.group) : 0, favorites: channelTest.countFor("favorites"),
                  all: channelTest.countFor("all"), off: channelTest.countFor("off") })
            function focusFirst() {
                const first = [groupButton, favoritesButton, allButton, offButton, closeButton].find(b => b.visible)
                if (first && visible) first.forceActiveFocus()
                else if (channelTest.running) stopButton.forceActiveFocus()
            }
            function label(text, n) { return text + "  ·  " + n + "  ·  " + panel.minutes(n) }
            FocusButton {
                id: groupButton
                unit: panel.unit
                visible: scopes.counts.group > 0
                text: scopes.label(panel.group, scopes.counts.group)
                onClicked: panel.start("group")
                KeyNavigation.down: favoritesButton.visible ? favoritesButton : allButton
                Keys.onRightPressed: panel.toList()
            }
            FocusButton {
                id: favoritesButton
                unit: panel.unit
                visible: scopes.counts.favorites > 0
                text: scopes.label(qsTr("Favorieten"), scopes.counts.favorites)
                onClicked: panel.start("favorites")
                KeyNavigation.up: groupButton.visible ? groupButton : null
                KeyNavigation.down: allButton
                Keys.onRightPressed: panel.toList()
            }
            FocusButton {
                id: allButton
                unit: panel.unit
                visible: scopes.counts.all > 0
                text: scopes.label(qsTr("Alle zenders die je ziet"), scopes.counts.all)
                onClicked: panel.start("all")
                KeyNavigation.up: favoritesButton.visible ? favoritesButton : groupButton.visible ? groupButton : null
                KeyNavigation.down: offButton.visible ? offButton : disableButton.visible ? disableButton : viewButton.visible ? viewButton : closeButton
                Keys.onRightPressed: panel.toList()
            }
            FocusButton {
                id: offButton
                unit: panel.unit
                visible: scopes.counts.off > 0
                text: scopes.label(qsTr("Uitgezette zenders opnieuw proberen"), scopes.counts.off)
                onClicked: panel.start("off")
                KeyNavigation.up: allButton
                KeyNavigation.down: disableButton.visible ? disableButton : viewButton.visible ? viewButton : closeButton
                Keys.onRightPressed: panel.toList()
            }
        }

        // Voortgang en uitslag
        Column {
            visible: channelTest.running || channelTest.finished || channelTest.done > 0 || channelTest.unavailable
            width: parent.width
            spacing: panel.unit * 1.2
            Rectangle {
                visible: channelTest.running
                width: parent.width
                height: panel.unit * 1.2
                radius: height / 2
                color: "#40ffffff"
                Rectangle {
                    width: parent.width * channelTest.done / Math.max(1, channelTest.total)
                    height: parent.height
                    radius: height / 2
                    color: "#ffb74d"
                }
            }
            Line {
                color: "white"
                font.weight: Font.DemiBold
                text: channelTest.unavailable ? qsTr("Testen lukt nu niet: ffmpeg ontbreekt en kon niet worden opgehaald.")
                      : !channelTest.running ? (channelTest.finished ? qsTr("Klaar: ") : qsTr("Gestopt: ")) + channelTest.done + qsTr(" van ") + channelTest.total + qsTr(" zenders getest")
                      : channelTest.held ? qsTr("Wacht tot je klaar bent met kijken of opnemen  ·  ") + channelTest.done + qsTr(" van ") + channelTest.total
                      : channelTest.retrying ? qsTr("Wat niet werkte nog een keer proberen…")
                      : channelTest.done + qsTr(" van ") + channelTest.total + "  ·  " + qsTr("nog ongeveer %1 min").arg(channelTest.minutesLeft)
            }
            Line {
                visible: channelTest.running && channelTest.current !== ""
                wrapMode: Text.NoWrap
                elide: Text.ElideRight
                text: channelTest.current
            }
            Line {
                visible: !channelTest.unavailable
                text: "✓ " + channelTest.working + qsTr(" werken") + "    ✕ " + channelTest.dead + qsTr(" werken niet")
                      + (channelTest.refused > 0 ? "    ? " + channelTest.refused + qsTr(" onduidelijk") : "")
            }
            Line {
                visible: !channelTest.running && (channelTest.silentProviders > 0 || channelTest.refused > 0)
                color: "#ffcc80"
                text: channelTest.silentProviders > 0
                      ? qsTr("Een aanbieder gaf op geen enkele zender antwoord. Waarschijnlijk ligt hij er zelf uit of is je internet weg. Die zenders tellen niet als dood.")
                      : qsTr("Onduidelijk: je aanbieder weigerde deze zenders, bijvoorbeeld omdat er al iemand kijkt. Die tellen niet als dood.")
            }
            Row {
                visible: channelTest.running
                spacing: panel.unit * 1.2
                FocusButton {
                    id: stopButton
                    unit: panel.unit
                    text: qsTr("Stoppen")
                    onClicked: channelTest.stop()
                    KeyNavigation.right: backgroundButton
                }
                FocusButton {
                    id: backgroundButton
                    unit: panel.unit
                    text: qsTr("Op de achtergrond verder")
                    onClicked: panel.close()
                    KeyNavigation.left: stopButton
                    Keys.onRightPressed: panel.toList()
                }
            }
        }

        Column {
            visible: !channelTest.running
            spacing: panel.unit * 1.2
            FocusButton {
                id: disableButton
                unit: panel.unit
                visible: panel.deadCount > 0
                text: panel.deadCount === 1 ? qsTr("Dode zender uitzetten") : qsTr("%1 dode zenders uitzetten").arg(panel.deadCount)
                onClicked: {
                    iptv.setChannelsOff(iptv.deadChannels().map(r => r.url), true)
                    panel.showOff = true
                    panel.refresh()
                    viewButton.forceActiveFocus()
                }
                KeyNavigation.up: offButton.visible ? offButton : allButton
                KeyNavigation.down: viewButton.visible ? viewButton : closeButton
                Keys.onRightPressed: panel.toList()
            }
            Row {
                spacing: panel.unit * 1.2
                FocusButton {
                    id: viewButton
                    unit: panel.unit
                    visible: panel.offCount > 0
                    text: panel.showOff ? qsTr("Alle %1 weer aanzetten").arg(panel.offCount) : qsTr("Uitgezette zenders bekijken (%1)").arg(panel.offCount)
                    onClicked: {
                        if (panel.showOff) {
                            panel.showOff = false
                            closeButton.forceActiveFocus()
                            iptv.setChannelsOff(iptv.offChannels().map(r => r.url), false)
                        } else {
                            panel.showOff = true
                        }
                        panel.refresh()
                    }
                    KeyNavigation.up: disableButton.visible ? disableButton : offButton.visible ? offButton : allButton
                    KeyNavigation.right: closeButton
                    KeyNavigation.down: closeButton
                }
                FocusButton {
                    id: closeButton
                    unit: panel.unit
                    text: qsTr("Terug")
                    onClicked: panel.close()
                    KeyNavigation.left: viewButton.visible ? viewButton : null
                    KeyNavigation.up: disableButton.visible ? disableButton : viewButton.visible ? viewButton : offButton.visible ? offButton : allButton
                    Keys.onRightPressed: panel.toList()
                }
            }
        }
    }
    function toList() { if (rows.length > 0) list.forceActiveFocus() }

    Text {
        id: listTitle
        textFormat: Text.PlainText
        anchors.left: list.left
        y: panel.unit * 7
        color: "white"
        font.pixelSize: (panel.unit * 2.6) * appModel.fontScale
        font.weight: Font.DemiBold
        text: panel.showOff ? qsTr("Uitgezet (OK: weer aanzetten)") : panel.rows.length > 0 ? qsTr("Werkt niet (OK: uitzetten)") : ""
    }
    ListView {
        id: list
        anchors.top: listTitle.bottom
        anchors.bottom: parent.bottom
        anchors.left: left.right
        anchors.right: parent.right
        anchors.topMargin: panel.unit * 2
        anchors.leftMargin: panel.unit * 6
        anchors.rightMargin: panel.unit * 6
        anchors.bottomMargin: panel.unit * 4
        clip: true
        keyNavigationEnabled: true
        highlightMoveDuration: 100
        model: panel.rows
        delegate: Rectangle {
            id: row
            required property int index
            required property var modelData
            readonly property bool focused: list.activeFocus && list.currentIndex === index
            width: list.width
            height: panel.unit * 7
            radius: panel.unit * 1.2
            color: focused ? "#3d6fb4" : "transparent"
            Column {
                anchors.verticalCenter: parent.verticalCenter
                x: panel.unit * 2
                width: parent.width - x * 2
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    elide: Text.ElideRight
                    color: "white"
                    font.pixelSize: (panel.unit * 2.4) * appModel.fontScale
                    text: row.modelData.name
                }
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    elide: Text.ElideRight
                    color: row.focused ? "#e8eaed" : "#9a9ea6"
                    font.pixelSize: (panel.unit * 1.8) * appModel.fontScale
                    text: row.modelData.group
                }
            }
            MouseArea {
                anchors.fill: parent
                onClicked: { list.currentIndex = row.index; Qt.callLater(panel.toggle, row.index) }
            }
        }
        Keys.onReturnPressed: panel.toggle(currentIndex)
        Keys.onEnterPressed: panel.toggle(currentIndex)
        Keys.onLeftPressed: scopes.focusFirst()
    }
}
