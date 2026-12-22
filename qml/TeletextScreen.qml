// NOS Teletekst (4.25): schermvullend vanaf de startpagina, of over het beeld tijdens live tv.
// Links de pagina (TeletextPage tekent), rechts cijfers en knoppen voor wie geen cijfertoetsen heeft.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import Kijkluister.Teletext

FocusScope {
    id: ttx

    readonly property real unit: height / 100
    property Item returnFocusTo: null
    property bool overTv: false            // over live tv geopend: het beeld kan doorschijnen
    property bool seeThrough: false
    property string typed: ""              // cijfers tot nu toe
    property var history: []               // eerdere pagina's, voor Terug
    property int linkIndex: -1
    readonly property bool stale: nosTeletext.contentPage !== nosTeletext.page   // tekst hoort nog bij de vorige pagina
    readonly property var link: !stale && linkIndex >= 0 && linkIndex < nosTeletext.links.length ? nosTeletext.links[linkIndex] : null
    readonly property var colourList: ["#e53935", "#43a047", "#fdd835", "#1e88e5"]
    readonly property var colourNames: [qsTr("Rood"), qsTr("Groen"), qsTr("Geel"), qsTr("Blauw")]

    anchors.fill: parent
    visible: false
    z: 120

    function open(focusItem, tv) {
        returnFocusTo = focusItem
        overTv = tv
        seeThrough = tv && appModel.setting("teletextSeeThrough", "off") === "on"
        typed = ""
        history = []
        visible = true
        nosTeletext.active = true
        go("100", false)
        page.forceActiveFocus()
        console.info("Teletext opened", tv ? "over tv" : "")
    }

    function close() {
        visible = false
        typedTimer.stop()
        nosTeletext.active = false
        if (returnFocusTo) returnFocusTo.forceActiveFocus()
    }

    // remember: Terug gaat naar deze pagina terug (wel bij kiezen, niet bij bladeren)
    function go(target, remember) {
        const from = nosTeletext.contentPage   // een nummer dat niet bestaat telt niet mee
        if (!target || !nosTeletext.open(target)) return false
        if (remember && from !== "" && from !== target && from !== history[history.length - 1]) history = history.concat([from]).slice(-30)
        typed = ""
        linkIndex = -1
        return true
    }

    function back() {
        if (typed !== "") {
            typed = ""
        } else if (history.length > 0) {
            const previous = history[history.length - 1]
            history = history.slice(0, -1)
            go(previous, false)
        } else {
            close()
        }
    }

    function type(digit) {
        if (typed === "" && (digit === "0" || digit === "9")) return   // pagina's 100 t/m 899
        typed += digit
        typedTimer.restart()
        if (typed.length === 3) go(typed, true)
    }

    // Bladeren: eerst de subpagina's, anders de volgende of vorige pagina
    function turn(forward) {
        const sub = forward ? nosTeletext.nextSubPage : nosTeletext.prevSubPage
        go(sub !== "" ? sub : forward ? nosTeletext.nextPage : nosTeletext.prevPage, false)
    }

    function colour(i) {
        const list = nosTeletext.colourLinks
        if (i < list.length) go(list[i].page, true)
    }

    // Paginanummers op de pagina langs met ▲ en ▼
    function moveLink(step) {
        const n = nosTeletext.links.length
        const next = linkIndex + step
        if (next >= n) page.toPanel()
        else linkIndex = Math.max(n > 0 ? 0 : -1, next)
    }

    function toggleSeeThrough() {
        if (!overTv) return
        seeThrough = !seeThrough
        appModel.setSetting("teletextSeeThrough", seeThrough ? "on" : "off")
    }

    // Half getypt nummer na een paar tellen vergeten
    Timer { id: typedTimer; interval: 5000; onTriggered: ttx.typed = "" }

    Keys.onPressed: (event) => {
        event.accepted = true
        if (event.text.length === 1 && event.text >= "0" && event.text <= "9") type(event.text)
        else if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back || event.key === Qt.Key_Backspace) back()
        else if (event.key === Qt.Key_PageDown || event.key === Qt.Key_ChannelUp || event.key === Qt.Key_MediaNext) go(nosTeletext.nextPage, false)
        else if (event.key === Qt.Key_PageUp || event.key === Qt.Key_ChannelDown || event.key === Qt.Key_MediaPrevious) go(nosTeletext.prevPage, false)
        else if (event.key === Qt.Key_Red || event.key === Qt.Key_R) colour(0)
        else if (event.key === Qt.Key_Green || event.key === Qt.Key_G) colour(1)
        else if (event.key === Qt.Key_Yellow || event.key === Qt.Key_Y || event.key === Qt.Key_I) colour(2)   // I = Y op de controller
        else if (event.key === Qt.Key_Blue || event.key === Qt.Key_B) colour(3)
        else if (event.key === Qt.Key_M) toggleSeeThrough()
        else if (event.key === Qt.Key_T) close()
        else if (event.key === Qt.Key_HomePage || event.key === Qt.Key_VolumeUp || event.key === Qt.Key_VolumeDown || event.key === Qt.Key_VolumeMute) event.accepted = false
    }

    Rectangle {
        anchors.fill: parent
        color: ttx.seeThrough ? "transparent" : ttx.overTv ? "#b8000000" : "#0b0c0f"
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            hoverEnabled: true
            onWheel: (wheel) => ttx.go(wheel.angleDelta.y < 0 ? nosTeletext.nextPage : nosTeletext.prevPage, false)
        }
    }

    TeletextPage {
        id: page
        x: ttx.unit * 3
        anchors.verticalCenter: parent.verticalCenter
        width: Math.min(ttx.unit * 94 * 4 / 3, ttx.width - panel.width - ttx.unit * 9)
        height: width * 3 / 4
        source: nosTeletext
        seeThrough: ttx.seeThrough
        opacity: ttx.stale ? 0.35 : 1
        focus: true

        readonly property real cellWidth: width / 40
        readonly property real cellHeight: height / 25
        function toPanel() { panel.focusAt(0, 0) }

        Keys.onUpPressed: ttx.moveLink(-1)
        Keys.onDownPressed: ttx.moveLink(1)
        Keys.onLeftPressed: ttx.turn(false)
        Keys.onRightPressed: ttx.turn(true)
        Keys.onReturnPressed: if (ttx.link) ttx.go(ttx.link.page, true); else toPanel()
        Keys.onEnterPressed: if (ttx.link) ttx.go(ttx.link.page, true); else toPanel()
        Keys.onMenuPressed: toPanel()

        // Gekozen paginanummer
        Rectangle {
            visible: ttx.link !== null && page.activeFocus
            x: ttx.link ? ttx.link.column * page.cellWidth - ttx.unit * 0.5 : 0
            y: ttx.link ? ttx.link.row * page.cellHeight - ttx.unit * 0.2 : 0
            width: ttx.link ? ttx.link.length * page.cellWidth + ttx.unit : 0
            height: page.cellHeight + ttx.unit * 0.4
            radius: ttx.unit * 0.6
            color: "#30ff9100"
            border.color: "#ff9100"   // te zien op zwart, wit en blauw
            border.width: Math.max(2, ttx.unit * 0.35)
        }

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            function linkAt(mouse) {
                if (ttx.stale) return -1
                const column = mouse.x / page.cellWidth, row = Math.floor(mouse.y / page.cellHeight)
                return nosTeletext.links.findIndex(l => l.row === row && column >= l.column - 0.5 && column <= l.column + l.length + 0.5)
            }
            cursorShape: containsMouse && linkAt({ x: mouseX, y: mouseY }) >= 0 ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: (mouse) => {
                page.forceActiveFocus()
                const i = linkAt(mouse)
                if (i >= 0) ttx.go(nosTeletext.links[i].page, true)
            }
            onWheel: (wheel) => ttx.go(wheel.angleDelta.y < 0 ? nosTeletext.nextPage : nosTeletext.prevPage, false)
        }
    }

    // Pagina niet te tonen
    Rectangle {
        visible: ttx.stale && nosTeletext.error !== ""
        anchors.centerIn: page
        width: page.width * 0.8
        height: failure.implicitHeight + ttx.unit * 6
        radius: ttx.unit * 1.6
        color: "#f2202124"
        Text {
            id: failure
            textFormat: Text.PlainText
            anchors.centerIn: parent
            width: parent.width - ttx.unit * 6
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: nosTeletext.error === "missing" && nosTeletext.page === "888" ? qsTr("888 is de ondertiteling van een zender. Zet die aan tijdens live tv: menu (☰), Teletekst 888.")
                  : nosTeletext.error === "missing" ? qsTr("Pagina %1 is er niet. Typ een ander nummer, of ga naar 100.").arg(nosTeletext.page)
                  : qsTr("NOS Teletekst is nu niet bereikbaar. Kijkluister probeert het elke minuut opnieuw.")
            color: "white"
            font.pixelSize: ttx.unit * 3 * appModel.fontScale
        }
    }

    Rectangle {
        id: panel
        anchors.right: parent.right
        anchors.rightMargin: ttx.unit * 3
        anchors.verticalCenter: parent.verticalCenter
        width: ttx.unit * 42
        height: ttx.unit * 94
        radius: ttx.unit * 1.6
        color: ttx.overTv ? "#d9161a21" : "#161a21"

        // Eigen pijltjesnavigatie: rijen met knoppen; helemaal links terug naar de pagina
        readonly property var rows: [[k1, k2, k3], [k4, k5, k6], [k7, k8, k9], [kDel, k0, kStart], [prevSub, nextSub], [prevPage, nextPage],
                                     [red, green], [yellow, blue], ttx.overTv ? [mix, closeButton] : [closeButton]]
        function focusAt(r, c) { rows[r][Math.min(c, rows[r].length - 1)].forceActiveFocus() }
        function move(dr, dc) {
            for (let r = 0; r < rows.length; ++r) {
                const c = rows[r].findIndex(b => b.activeFocus)
                if (c < 0) continue
                if (dc < 0 && c === 0) page.forceActiveFocus()
                else if (dc !== 0) focusAt(r, c + dc)
                else if (r + dr >= 0 && r + dr < rows.length) {
                    // Drie naast elkaar boven twee naast elkaar: de dichtstbijzijnde
                    const from = rows[r].length, to = rows[r + dr].length
                    focusAt(r + dr, Math.min(to - 1, Math.floor((c + 0.5) * to / from)))
                }
                return
            }
        }
        Keys.onUpPressed: move(-1, 0)
        Keys.onDownPressed: move(1, 0)
        Keys.onLeftPressed: move(0, -1)
        Keys.onRightPressed: move(0, 1)
        Keys.onMenuPressed: page.forceActiveFocus()

        component PanelButton: FocusButton {
            unit: ttx.unit * Math.min(1, 1 / Math.sqrt(appModel.fontScale))
            height: ttx.unit * 6.2
            width: (keys.width - keys.gap) / 2
        }
        component DigitButton: PanelButton {
            width: (keys.width - 2 * keys.gap) / 3
            onClicked: ttx.type(text)
        }
        component ColourButton: Rectangle {
            id: colourButton
            required property int number
            readonly property var target: number < nosTeletext.colourLinks.length ? nosTeletext.colourLinks[number] : null
            signal clicked()
            width: (keys.width - keys.gap) / 2
            height: ttx.unit * 6.2
            radius: ttx.unit * 1
            color: activeFocus ? "#e8eaed" : "#33ffffff"
            Rectangle {
                x: ttx.unit * 1
                anchors.verticalCenter: parent.verticalCenter
                width: ttx.unit * 1.6
                height: ttx.unit * 3.6
                radius: ttx.unit * 0.4
                color: ttx.colourList[colourButton.number]
            }
            Text {
                textFormat: Text.PlainText   // titel komt van internet
                x: ttx.unit * 3.4
                width: parent.width - x - ttx.unit
                anchors.verticalCenter: parent.verticalCenter
                elide: Text.ElideRight
                text: colourButton.target && colourButton.target.title !== "" ? colourButton.target.title : ttx.colourNames[colourButton.number]
                color: colourButton.activeFocus ? "#111318" : colourButton.target ? "white" : "#80868f"
                font.pixelSize: ttx.unit * 2.1 * appModel.fontScale
                font.weight: Font.DemiBold
            }
            MouseArea { anchors.fill: parent; onClicked: { colourButton.forceActiveFocus(); colourButton.clicked() } }
            Keys.onReturnPressed: clicked()
            Keys.onEnterPressed: clicked()
            Keys.onSpacePressed: clicked()
            onClicked: ttx.colour(number)
        }

        Column {
            id: keys
            readonly property real gap: ttx.unit * 1
            x: ttx.unit * 2.5
            y: ttx.unit * 2
            width: parent.width - ttx.unit * 5
            spacing: ttx.unit * 1.1

            Text {
                textFormat: Text.PlainText
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: ttx.typed !== "" ? ttx.typed.padEnd(3, "–") : nosTeletext.page.replace("-", " / ")
                color: ttx.typed !== "" ? "#fdd835" : "white"
                font.pixelSize: ttx.unit * 6
                font.weight: Font.Bold
            }
            Text {
                textFormat: Text.PlainText
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: ttx.unit * 1.2
                text: nosTeletext.error === "offline" && !ttx.stale ? qsTr("Geen verbinding: dit is de laatst opgehaalde pagina")
                      : nosTeletext.loading && ttx.stale ? qsTr("Ophalen…") : qsTr("Typ of kies een paginanummer")
                color: "#a8acb3"
                font.pixelSize: ttx.unit * 1.9 * appModel.fontScale
            }

            Row { spacing: keys.gap; DigitButton { id: k1; text: "1" } DigitButton { id: k2; text: "2" } DigitButton { id: k3; text: "3" } }
            Row { spacing: keys.gap; DigitButton { id: k4; text: "4" } DigitButton { id: k5; text: "5" } DigitButton { id: k6; text: "6" } }
            Row { spacing: keys.gap; DigitButton { id: k7; text: "7" } DigitButton { id: k8; text: "8" } DigitButton { id: k9; text: "9" } }
            Row {
                spacing: keys.gap
                PanelButton { id: kDel; text: "⌫"; width: k1.width; onClicked: ttx.typed = ttx.typed.slice(0, -1) }
                DigitButton { id: k0; text: "0" }
                PanelButton { id: kStart; text: "100"; width: k1.width; onClicked: ttx.go("100", true) }
            }
            Row {
                spacing: keys.gap
                PanelButton { id: prevSub; text: qsTr("◀ Deel"); opacity: nosTeletext.prevSubPage !== "" ? 1 : 0.45; onClicked: ttx.go(nosTeletext.prevSubPage, false) }
                PanelButton { id: nextSub; text: qsTr("Deel ▶"); opacity: nosTeletext.nextSubPage !== "" ? 1 : 0.45; onClicked: ttx.go(nosTeletext.nextSubPage, false) }
            }
            Row {
                spacing: keys.gap
                PanelButton { id: prevPage; text: qsTr("◀ Pagina"); opacity: nosTeletext.prevPage !== "" ? 1 : 0.45; onClicked: ttx.go(nosTeletext.prevPage, false) }
                PanelButton { id: nextPage; text: qsTr("Pagina ▶"); opacity: nosTeletext.nextPage !== "" ? 1 : 0.45; onClicked: ttx.go(nosTeletext.nextPage, false) }
            }
            Row { spacing: keys.gap; ColourButton { id: red; number: 0 } ColourButton { id: green; number: 1 } }
            Row { spacing: keys.gap; ColourButton { id: yellow; number: 2 } ColourButton { id: blue; number: 3 } }
            Row {
                spacing: keys.gap
                PanelButton { id: mix; visible: ttx.overTv; text: ttx.seeThrough ? qsTr("Dicht") : qsTr("Doorzichtig"); onClicked: ttx.toggleSeeThrough() }
                PanelButton { id: closeButton; width: ttx.overTv ? mix.width : keys.width; text: qsTr("Sluiten"); onClicked: ttx.close() }
            }
            Text {
                textFormat: Text.PlainText
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: qsTr("▲ ▼ nummer kiezen  ·  ◀ ▶ bladeren\nBron: NOS Teletekst")
                color: "#a8acb3"
                font.pixelSize: ttx.unit * 1.6 * Math.min(1.2, appModel.fontScale)
            }
        }
    }
}
