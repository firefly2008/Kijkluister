// Lucht met het tijdstip en het weer van nu (4.36, keuze bij het Apple TV-thema), zie assets/shaders/sky.frag.
// Zonder weer (uitgezet of geen internet) volgt hij alleen het tijdstip.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

ShaderEffect {
    id: sky

    property var now: weather.sky(0)
    property bool smoothly: false           // de eerste stand meteen goed, daarna rustig overvloeien
    property real time: 40
    property real ratio: width / Math.max(1, height)
    property real sun: now.sun
    property real across: now.across
    property real moon: now.moon
    property real cloud: now.cloud
    property real rain: now.rain
    property real snow: now.snow
    property real fog: now.fog
    property real storm: now.storm
    function follow() { now = weather.sky(0) }

    component Slow: NumberAnimation { duration: 8000; easing.type: Easing.InOutQuad }
    Behavior on sun { enabled: sky.smoothly; Slow {} }
    Behavior on cloud { enabled: sky.smoothly; Slow {} }
    Behavior on rain { enabled: sky.smoothly; Slow {} }
    Behavior on snow { enabled: sky.smoothly; Slow {} }
    Behavior on fog { enabled: sky.smoothly; Slow {} }
    Behavior on storm { enabled: sky.smoothly; Slow {} }
    Component.onCompleted: smoothly = true

    Timer { interval: 60000; repeat: true; running: true; onTriggered: sky.follow() }
    Connections { target: weather; function onChanged() { sky.follow() } }

    fragmentShader: "qrc:/assets/shaders/sky.frag.qsb"
    layer.enabled: true
    layer.smooth: true
    layer.textureSize: Qt.size(960, 540)
}
