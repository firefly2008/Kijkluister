// Verbindingsinfo bij live tv (4.30): in één oogopslag of een hapering van de aanbieder komt of van deze pc.
// Aanbieder: gemeten in de voorraad (livebuffer.cpp), dus voordat de speler er iets mee doet.
// Beeld: de tijd tussen twee beelden die echt op het scherm kwamen.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtMultimedia

Rectangle {
    id: info

    required property real unit
    property var player: null
    property var sink: null
    property bool buffered: false

    // Gemeten sinds deze zender begon (of het venster open ging)
    property int frames: 0
    property real fps: 0
    property int freezes: 0
    property real longestFreeze: 0
    property real lastFreeze: 0      // tijdstip
    property real lastFrame: 0
    property real counting: 0        // beelden tellen sinds
    property real started: 0
    readonly property var stats: buffered ? liveBuffer.stats : ({})
    readonly property bool measured: stats.rate !== undefined

    // "good", "silent" (nu stil), "provider" (haperde net), "pc" (beeld stond stil terwijl alles binnenkwam), "unknown"
    readonly property string verdict: {
        const recently = lastFreeze > 0 && lastFrame - lastFreeze < 120000
        if (!measured) return recently ? "stutter" : "unknown"
        if (stats.silent >= 1500) return "silent"
        if (stats.lastGap >= 0 && stats.lastGap < 120000) return "provider"
        return recently ? "pc" : "good"
    }
    readonly property string headline: verdict === "good" ? qsTr("De verbinding is goed")
                                     : verdict === "silent" ? qsTr("De aanbieder stuurt nu niets")
                                     : verdict === "provider" ? qsTr("De aanbieder hapert")
                                     : verdict === "pc" ? qsTr("Het beeld haperde, maar de aanbieder leverde door")
                                     : verdict === "stutter" ? qsTr("Het beeld haperde")
                                     : qsTr("Het beeld loopt goed")

    function restart() {
        frames = 0; fps = 0; freezes = 0; longestFreeze = 0; lastFreeze = 0; lastFrame = 0
        counting = started = Date.now()
    }
    function mbit(bits) { return (bits / 1000000).toFixed(1).replace(".", Qt.locale().decimalPoint) + " Mbit/s" }
    function secs(s) { return s.toFixed(1).replace(".", Qt.locale().decimalPoint) + " s" }
    function ago(ms) { return ms < 60000 ? qsTr("%1 s geleden").arg(Math.round(ms / 1000)) : qsTr("%1 min geleden").arg(Math.round(ms / 60000)) }
    function meta(key) { return player && player.metaData ? player.metaData.stringValue(key) : "" }

    onVisibleChanged: if (visible) restart()
    onSinkChanged: restart()
    Connections {
        target: info.player
        function onSourceChanged() { info.restart() }
    }
    Connections {
        target: info.sink
        enabled: info.visible
        function onVideoFrameChanged() {
            const now = Date.now()
            // De eerste tellen van een zender tellen niet mee: dan is hij nog aan het beginnen
            if (info.lastFrame > 0 && now - info.lastFrame >= 700 && now - info.started > 5000) {
                info.freezes += 1
                info.longestFreeze = Math.max(info.longestFreeze, now - info.lastFrame)
                info.lastFreeze = now
            }
            info.lastFrame = now
            info.frames += 1
        }
    }
    Timer {
        interval: 2000
        repeat: true
        running: info.visible
        onTriggered: {
            const now = Date.now()
            info.fps = info.frames * 1000 / Math.max(1, now - info.counting)
            info.frames = 0
            info.counting = now
        }
    }

    width: column.width + unit * 4
    height: column.height + unit * 3
    radius: unit * 1.5
    color: "#d8101216"

    Column {
        id: column
        anchors.centerIn: parent
        spacing: info.unit * 0.9
        Row {
            spacing: info.unit * 1.2
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: info.unit * 1.8
                height: width
                radius: width / 2
                color: info.verdict === "good" || info.verdict === "unknown" ? "#4caf50" : info.verdict === "silent" ? "#f44336" : "#ffb74d"
            }
            Text {
                textFormat: Text.PlainText
                color: "white"
                font.pixelSize: info.unit * 2.4 * appModel.fontScale
                font.weight: Font.DemiBold
                text: info.headline
            }
        }
        Repeater {
            model: [
                [qsTr("Beeld"), [info.sink && info.sink.videoSize.width > 0 ? info.sink.videoSize.width + " × " + info.sink.videoSize.height : "",
                                info.fps > 1 ? qsTr("%1 beelden per seconde").arg(Math.round(info.fps)) : "", info.meta(MediaMetaData.VideoCodec)].filter(t => t !== "").join("  ·  ")],
                [qsTr("Geluid"), info.meta(MediaMetaData.AudioCodec)],
                [qsTr("Snelheid"), info.measured ? info.mbit(info.stats.rate) : ""],
                [qsTr("Voorraad"), !info.measured ? qsTr("niet bij deze zender") : info.stats.holding ? qsTr("wordt aangevuld") : info.stats.stock >= 0 ? info.secs(info.stats.stock) : qsTr("niet bij deze zender")],
                [qsTr("Aanbieder"), !info.measured ? "" : info.stats.gaps === 0 ? qsTr("geen haperingen")
                                  : qsTr("%1 haperingen, langste %2").arg(info.stats.gaps).arg(info.secs(info.stats.longest / 1000)) + "  ·  " + info.ago(info.stats.lastGap)],
                [qsTr("Op het scherm"), info.freezes === 0 ? qsTr("geen haperingen") : qsTr("%1 haperingen, langste %2").arg(info.freezes).arg(info.secs(info.longestFreeze / 1000))]
            ].filter(r => r[1] !== "")
            Row {
                required property var modelData
                Text {
                    textFormat: Text.PlainText
                    width: info.unit * 18 * appModel.fontScale
                    color: "#9aa0a8"
                    font.pixelSize: info.unit * 2 * appModel.fontScale
                    text: parent.modelData[0]
                }
                Text {
                    textFormat: Text.PlainText
                    color: "#e6e8eb"
                    font.pixelSize: info.unit * 2 * appModel.fontScale
                    text: parent.modelData[1]
                }
            }
        }
    }
}
