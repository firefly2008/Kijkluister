// Bewegende achtergrond van de startpagina (4.30): door Kijkluister zelf getekend (assets/shaders/background.frag)
// of een eigen video, zonder geluid en steeds opnieuw. Staat stil zolang de startpagina niet in beeld is.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtMultimedia

Item {
    id: living

    property string scene: "off"         // aurora, sea, clouds, lights, sky (tijd en weer), video of off
    property url video: ""
    property bool moving: false
    readonly property var scenes: ["aurora", "sea", "clouds", "lights"]
    readonly property bool shown: scene !== "off"
    readonly property real clock: drawing.time          // test
    readonly property bool videoRuns: loader.item !== null && loader.item.runs   // test
    signal videoFailed()

    visible: shown

    ShaderEffect {
        id: drawing
        anchors.fill: parent
        visible: living.scenes.indexOf(living.scene) >= 0
        property real time: 40
        property real ratio: width / Math.max(1, height)
        property int scene: Math.max(0, living.scenes.indexOf(living.scene))
        fragmentShader: "qrc:/assets/shaders/background.frag.qsb"
        // Klein tekenen en uitrekken: zachte beelden, en ook op een 4K-tv weinig werk voor de videokaart
        layer.enabled: true
        layer.smooth: true
        layer.textureSize: Qt.size(960, 540)
    }
    Timer {
        interval: 33
        repeat: true
        running: living.moving && (drawing.visible || skyLoader.active)
        property real last: 0
        onRunningChanged: last = 0
        onTriggered: {
            const now = Date.now()
            if (last > 0) drawing.time = (drawing.time + Math.min(200, now - last) / 1000) % 3600
            last = now
        }
    }

    // 4.36: lucht met het tijdstip en het weer van nu
    readonly property Item sky: skyLoader.item          // test
    Loader {
        id: skyLoader
        anchors.fill: parent
        active: living.scene === "sky"
        sourceComponent: SkyBackground { time: drawing.time }
    }

    Loader {
        id: loader
        anchors.fill: parent
        active: living.scene === "video" && String(living.video) !== ""
        sourceComponent: Item {
            readonly property bool runs: player.playbackState === MediaPlayer.PlayingState && player.position > 0
            MediaPlayer {
                id: player
                source: living.video
                videoOutput: output
                loops: MediaPlayer.Infinite
                onErrorOccurred: (error, text) => {
                    console.warn("Living background: video", text)
                    Qt.callLater(living.videoFailed)
                }
            }
            VideoOutput { id: output; anchors.fill: parent; fillMode: VideoOutput.PreserveAspectCrop }
            readonly property bool wanted: living.moving
            function follow() { wanted ? player.play() : player.pause() }
            onWantedChanged: follow()
            Component.onCompleted: follow()
            // Een andere video zet de speler stil: opnieuw starten, anders blijft het oude beeld staan
            Connections { target: player; function onSourceChanged() { Qt.callLater(follow) } }
        }
    }

    // Links en onder donkerder, zodat tekst en tegels leesbaar blijven (zoals bij een eigen foto).
    // De lucht met tijd en weer is zelf al niet te licht en mag dus meer te zien zijn
    readonly property real shade: scene === "sky" ? 0.6 : 1
    Rectangle {
        anchors.fill: parent
        opacity: living.shade
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#900b0c0f" }
            GradientStop { position: 0.6; color: "#300b0c0f" }
            GradientStop { position: 1.0; color: "#100b0c0f" }
        }
    }
    Rectangle {
        anchors.fill: parent
        opacity: living.shade
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#300b0c0f" }
            GradientStop { position: 0.45; color: "#500b0c0f" }
            GradientStop { position: 1.0; color: "#c80b0c0f" }
        }
    }
}
