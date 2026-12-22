// Zapbalk (4.25): ↑↓ tijdens het kijken toont de zenders eromheen met wat er nu en straks is.
// Even wachten of Enter = overschakelen, → = het volgende programma (Enter: herinnering), Esc = blijven kijken.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: zap

    readonly property real unit: height / 100
    readonly property int rowsShown: 7
    property Item returnFocusTo: null
    property var rowFrom: null           // (rij, stap) -> volgende rij die hier te zien is, of -1
    property int playingRow: -1
    property int selRow: -1
    property int firstRow: 0
    property bool onNext: false          // rechts: het volgende programma gekozen
    property var rowsData: []
    readonly property var selected: rowsData[selRow - firstRow] || null
    signal chosen(int row)
    signal notify(string text)
    signal numberTyped(string digit)

    anchors.fill: parent
    visible: false
    z: 35

    function open(row, delta) {
        playingRow = row
        selRow = row
        onNext = false
        visible = true
        forceActiveFocus()
        move(delta)
        console.info("Zap bar opened", rowsData.length, "channels")
    }
    function close() {
        switchTimer.stop()
        if (!visible) return
        visible = false
        if (returnFocusTo) returnFocusTo.forceActiveFocus()
    }
    function commit() {
        const row = selRow
        close()
        zap.chosen(row)
    }
    function move(delta) {
        const row = rowFrom(selRow, delta)
        if (row < 0) return
        selRow = row
        onNext = false
        refresh()
        switchTimer.restart()
    }
    function refresh() {
        firstRow = Math.max(0, Math.min(selRow - Math.floor(rowsShown / 2), iptv.count - rowsShown))
        const now = Date.now() / 1000
        rowsData = iptv.guideGrid(firstRow, rowsShown, now, now + 6 * 3600)
        for (let r = firstRow; r < firstRow + rowsShown && r < iptv.count; ++r) iptv.requestEpg(r)
    }
    function nowOf(data) { return data ? data.programmes.find(p => p.isNow) || null : null }
    function nextOf(data) { return data ? data.programmes.find(p => p.startSecs > Date.now() / 1000) || null : null }
    function activate() {
        const p = nextOf(selected)
        if (!onNext || !p) {
            commit()
            return
        }
        iptv.toggleReminder(selected.name, selected.url, selected.logo || "", p.title, p.startSecs)
        zap.notify(iptv.isReminder(selected.url, p.startSecs) ? qsTr("🔔 Herinnering: ") + p.title + qsTr(" om ") + p.start
                                                              : qsTr("Herinnering weg: ") + p.title)
        close()
    }

    Timer { id: switchTimer; interval: 1500; onTriggered: zap.commit() }
    // Bij het volgende programma blijven staan: niet vanzelf overschakelen, wel na een tijdje weg
    Timer { interval: 12000; running: zap.visible && zap.onNext; onTriggered: zap.close() }
    Connections {
        target: iptv
        function onEpgChanged() { if (zap.visible) zap.refresh() }
    }

    Keys.onUpPressed: move(-1)
    Keys.onDownPressed: move(1)
    Keys.onRightPressed: if (nextOf(selected)) { onNext = true; switchTimer.stop() }
    Keys.onLeftPressed: { onNext = false; switchTimer.restart() }
    Keys.onReturnPressed: activate()
    Keys.onEnterPressed: activate()
    Keys.onEscapePressed: close()
    Keys.onBackPressed: close()
    Keys.onPressed: (event) => {
        if (event.text.length === 1 && event.text >= "0" && event.text <= "9") {
            close()
            zap.numberTyped(event.text)
            event.accepted = true
        } else if (event.key === Qt.Key_PageUp || event.key === Qt.Key_ChannelUp) {
            move(-1)
            event.accepted = true
        } else if (event.key === Qt.Key_PageDown || event.key === Qt.Key_ChannelDown) {
            move(1)
            event.accepted = true
        }
    }

    MouseArea { anchors.fill: parent; onClicked: zap.close() }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: column.height + zap.unit * 8
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#000b0c0f" }
            GradientStop { position: 0.12; color: "#d00b0c0f" }
            GradientStop { position: 1.0; color: "#f40b0c0f" }
        }
        Column {
            id: column
            x: zap.unit * 5
            anchors.bottom: parent.bottom
            anchors.bottomMargin: zap.unit * 3
            width: parent.width - x * 2
            spacing: zap.unit * 0.6
            Repeater {
                model: zap.rowsData
                Rectangle {
                    id: line
                    required property var modelData
                    readonly property bool current: modelData.row === zap.selRow
                    readonly property var now: zap.nowOf(modelData)
                    readonly property var next: zap.nextOf(modelData)
                    width: column.width
                    height: zap.unit * 7
                    radius: zap.unit
                    color: current && !zap.onNext ? "#e8eaed" : current ? "#2b3340" : "#8015181d"
                    readonly property color ink: current && !zap.onNext ? "#111318" : "white"
                    readonly property color soft: current && !zap.onNext ? "#4a4e55" : "#b0b4bb"
                    MouseArea {
                        anchors.fill: parent
                        onClicked: { zap.selRow = line.modelData.row; zap.commit() }
                    }
                    Text {
                        id: number
                        textFormat: Text.PlainText
                        anchors.verticalCenter: parent.verticalCenter
                        x: zap.unit * 1.5
                        width: zap.unit * 7
                        color: line.soft
                        font.pixelSize: zap.unit * 2.4 * appModel.fontScale
                        text: line.modelData.number
                    }
                    Image {
                        id: logo
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: number.right
                        width: zap.unit * 8
                        height: zap.unit * 4.6
                        source: iptv.logoSource(line.modelData.logo || "")
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        onStatusChanged: if (status === Image.Error) iptv.markLogoFailed(line.modelData.logo || "")
                    }
                    Text {
                        id: name
                        textFormat: Text.PlainText
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: logo.right
                        anchors.leftMargin: zap.unit * 1.5
                        width: parent.width * 0.2
                        elide: Text.ElideRight
                        color: line.ink
                        font.pixelSize: zap.unit * 2.4 * appModel.fontScale
                        font.weight: Font.DemiBold
                        text: (line.modelData.row === zap.playingRow ? "▶ " : "") + line.modelData.name
                    }
                    Column {
                        id: nowColumn
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: name.right
                        anchors.leftMargin: zap.unit * 2
                        width: (parent.width - x - zap.unit * 4) * 0.55
                        spacing: zap.unit * 0.6
                        Text {
                            textFormat: Text.PlainText
                            width: parent.width
                            elide: Text.ElideRight
                            color: line.ink
                            font.pixelSize: zap.unit * 2.3 * appModel.fontScale
                            text: line.now ? line.now.title : line.modelData.web ? qsTr("Op de eigen site") : qsTr("Geen gidsinformatie")
                        }
                        Rectangle {
                            visible: line.now !== null
                            width: parent.width
                            height: zap.unit * 0.4
                            radius: height / 2
                            color: "#40808080"
                            Rectangle {
                                width: line.now ? parent.width * Math.max(0, Math.min(1, (Date.now() / 1000 - line.now.startSecs) / Math.max(1, line.now.stopSecs - line.now.startSecs))) : 0
                                height: parent.height
                                radius: height / 2
                                color: "#ffb74d"
                            }
                        }
                    }
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: nowColumn.right
                        anchors.leftMargin: zap.unit * 1.5
                        anchors.right: parent.right
                        anchors.rightMargin: zap.unit * 0.8
                        height: parent.height - zap.unit * 1.6
                        radius: zap.unit * 0.8
                        readonly property bool chosen: line.current && zap.onNext
                        color: chosen ? "#e8eaed" : "transparent"
                        Text {
                            textFormat: Text.PlainText
                            anchors.verticalCenter: parent.verticalCenter
                            x: zap.unit
                            width: parent.width - zap.unit * 2
                            elide: Text.ElideRight
                            color: parent.chosen ? "#111318" : line.soft
                            font.pixelSize: zap.unit * 2.1 * appModel.fontScale
                            text: line.next ? line.next.start + "  " + line.next.title : ""
                        }
                    }
                }
            }
            HintBar {
                unit: zap.unit * 0.85
                items: [
                    { pad: "✛", key: "↑ ↓", label: qsTr("Andere zender") },
                    { pad: "A", key: qsTr("Enter"), label: zap.onNext ? qsTr("Herinner me") : qsTr("Kijken") },
                    { pad: "→", key: "→", label: qsTr("Straks") },
                    { pad: "B", key: qsTr("Esc"), label: qsTr("Terug") }
                ]
            }
        }
    }
}
