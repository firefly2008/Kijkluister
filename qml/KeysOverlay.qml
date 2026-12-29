// Eigen sleutels voor gratis diensten (TMDB: films en series, OpenSubtitles: ondertitels, Movie of the Night: prijzen bij streamingdiensten, Unsplash: achtergrondfoto's, Pixabay: bewegende achtergrond).
// Per dienst: waar je de sleutel aanmaakt (adres + QR-code voor de telefoon), een invoerveld en een testknop.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

FocusScope {
    id: overlay

    property Item returnFocusTo: null
    readonly property real unit: height / 100
    // Adres van een dienst aangeklikt: openen in de browser. item: hier komt de focus terug
    signal signupRequested(string kind, Item item)

    anchors.fill: parent
    visible: false
    z: 100

    function open(focusItem, kind) {
        returnFocusTo = focusItem
        tmdbBlock.field.text = library.apiKey
        unsplashBlock.field.text = apiKeys.unsplashKey
        subtitlesBlock.field.text = apiKeys.openSubtitlesKey
        streamingBlock.field.text = apiKeys.streamingKey
        pixabayBlock.field.text = apiKeys.pixabayKey
        pixabayBlock.result = ""
        streamingBlock.result = ""
        subtitlesBlock.result = ""
        tmdbBlock.result = ""
        unsplashBlock.result = ""
        visible = true
        ;(kind === "streaming" ? streamingBlock : kind === "pixabay" ? pixabayBlock : tmdbBlock).field.forceActiveFocus()
    }
    function close() {
        visible = false
        if (returnFocusTo) returnFocusTo.forceActiveFocus()
    }
    function save() {
        library.setApiKey(tmdbBlock.field.text)
        apiKeys.setUnsplashKey(unsplashBlock.field.text)
        apiKeys.setOpenSubtitlesKey(subtitlesBlock.field.text)
        apiKeys.setStreamingKey(streamingBlock.field.text)
        apiKeys.setPixabayKey(pixabayBlock.field.text)
        close()
    }

    // Alleen voor de test: van veld naar veld via de pijltjes, en elke link openen
    function testLinks() {
        const blocks = [tmdbBlock, streamingBlock, subtitlesBlock, unsplashBlock, pixabayBlock]
        const ok = blocks.every((b, i) => {
            b.result = "test"
            b.link.forceActiveFocus()
            const fine = b.link.visible && b.link.activeFocus && b.link.KeyNavigation.down === b.field && b.field.KeyNavigation.up === b.link
                && (i === 0 || blocks[i - 1].downTarget === b.link)
            b.link.open()
            b.result = ""
            return fine
        })
        tmdbBlock.field.forceActiveFocus()
        return ok
    }

    Keys.onEscapePressed: close()

    Connections {
        target: apiKeys
        function onTested(kind, ok, message) {
            const b = kind === "tmdb" ? tmdbBlock : kind === "opensubtitles" ? subtitlesBlock : kind === "streaming" ? streamingBlock : kind === "pixabay" ? pixabayBlock : unsplashBlock
            b.result = message
            b.ok = ok
        }
    }

    Rectangle {
        anchors.fill: parent
        color: "#c0000000"
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; hoverEnabled: true }
    }

    component KeyBlock: Item {
        id: block
        property string kind
        property string title
        property string purpose
        property alias field: input
        property alias link: link
        property string result: ""
        property bool ok: false
        property Item upTarget: null
        property Item downTarget: null
        width: parent.width
        height: Math.max(col.height, qr.height)

        Image {
            id: qr
            anchors.right: parent.right
            anchors.top: parent.top
            width: overlay.unit * 14; height: width
            sourceSize.width: 256; sourceSize.height: 256
            smooth: false
            source: apiKeys.qrFor(block.kind)
        }
        Column {
            id: col
            anchors.left: parent.left
            anchors.right: qr.left
            anchors.rightMargin: overlay.unit * 2
            spacing: overlay.unit * 1
            Text {
                textFormat: Text.PlainText
                color: "white"
                font.pixelSize: (overlay.unit * 3) * appModel.fontScale
                font.weight: Font.DemiBold
                text: block.title
            }
            // Na het testen staat de uitslag op de plek van de uitleg: zo passen vijf diensten op één scherm en
            // blijft de link staan, juist als de sleutel niet werkt
            Item {
                width: parent.width
                height: Math.max(purposeText.height, resultText.height)
                Text {
                    id: purposeText
                    textFormat: Text.PlainText
                    width: parent.width
                    wrapMode: Text.Wrap
                    visible: block.result === ""
                    color: "#9fb4d0"
                    font.pixelSize: (overlay.unit * 2) * appModel.fontScale
                    text: block.purpose
                }
                Text {
                    id: resultText
                    textFormat: Text.PlainText
                    width: parent.width
                    wrapMode: Text.Wrap
                    visible: block.result !== ""
                    color: block.ok ? "#7ee2a8" : "#ffb4a8"
                    font.pixelSize: (overlay.unit * 2) * appModel.fontScale
                    text: block.result
                }
            }
            Row {
                Text {
                    id: linkLabel
                    textFormat: Text.PlainText
                    color: "#c4c7cc"
                    font.pixelSize: (overlay.unit * 2) * appModel.fontScale
                    text: qsTr("Sleutel aanmaken: ")
                }
                // Aanklikbaar met de muis, en met pijltjes + OK op de afstandsbediening
                Text {
                    id: link
                    function open() { overlay.signupRequested(block.kind, link) }
                    textFormat: Text.PlainText
                    width: Math.min(implicitWidth, col.width - linkLabel.width)
                    elide: Text.ElideRight
                    activeFocusOnTab: true
                    color: activeFocus ? "#111318" : linkMouse.containsMouse ? "white" : "#8ab4ff"
                    font.pixelSize: linkLabel.font.pixelSize
                    font.underline: true
                    text: apiKeys.signupUrl(block.kind)
                    Keys.onReturnPressed: open()
                    Keys.onEnterPressed: open()
                    Keys.onSpacePressed: open()
                    KeyNavigation.up: block.upTarget
                    KeyNavigation.down: input
                    Rectangle {
                        z: -1
                        anchors.fill: parent
                        anchors.margins: -overlay.unit * 0.4
                        radius: overlay.unit * 0.6
                        color: "#e8eaed"
                        visible: link.activeFocus
                    }
                    MouseArea {
                        id: linkMouse
                        anchors.fill: parent
                        anchors.margins: -overlay.unit * 0.5
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: { link.forceActiveFocus(); link.open() }
                    }
                }
            }
            Item {
                width: parent.width
                height: Math.max(overlay.unit * 6, testButton.height)
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: testButton.left
                    anchors.rightMargin: overlay.unit * 1.5
                    anchors.verticalCenter: parent.verticalCenter
                    height: overlay.unit * 6
                    radius: overlay.unit
                    color: "#0f1826"
                    border.width: input.activeFocus ? 3 : 1
                    border.color: input.activeFocus ? "#5b9bff" : "#44ffffff"
                    TextInput {
                        id: input
                        anchors.fill: parent
                        anchors.margins: overlay.unit * 1.5
                        verticalAlignment: TextInput.AlignVCenter
                        color: "white"
                        font.pixelSize: (overlay.unit * 2.3) * appModel.fontScale
                        clip: true
                        selectByMouse: true
                        echoMode: TextInput.PasswordEchoOnEdit
                        KeyNavigation.down: testButton
                        KeyNavigation.up: link
                        onAccepted: testButton.forceActiveFocus()
                        onTextChanged: block.result = ""
                    }
                    Text {
                        textFormat: Text.PlainText
                        anchors.fill: input
                        verticalAlignment: Text.AlignVCenter
                        visible: input.text === "" && !input.activeFocus
                        color: "#a8acb3"
                        font.pixelSize: (overlay.unit * 2.2) * appModel.fontScale
                        text: qsTr("Plak hier je sleutel of token")
                    }
                }
                FocusButton {
                    id: testButton
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    unit: overlay.unit
                    text: qsTr("Testen")
                    onClicked: { block.result = qsTr("Testen…"); block.ok = false; apiKeys.test(block.kind, input.text) }
                    KeyNavigation.up: input
                    KeyNavigation.left: input
                    KeyNavigation.down: block.downTarget
                }
            }
        }
    }

    Rectangle {
        id: panel
        anchors.centerIn: parent
        width: Math.min(overlay.width * 0.9, overlay.unit * 110)
        height: content.height + overlay.unit * 6
        scale: Math.min(1, overlay.height * 0.97 / height)   // ook met grote letters helemaal in beeld
        radius: overlay.unit * 2
        color: "#1d2a40"
        border.color: "#44ffffff"
        border.width: 1

        Column {
            id: content
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: overlay.unit * 3
            spacing: overlay.unit * 2

            Text {
                textFormat: Text.PlainText
                color: "white"
                font.pixelSize: (overlay.unit * 3.8) * appModel.fontScale
                text: qsTr("Sleutels")
            }
            Text {
                textFormat: Text.PlainText
                width: parent.width
                wrapMode: Text.Wrap
                color: "#c4c7cc"
                font.pixelSize: (overlay.unit * 2.1) * appModel.fontScale
                text: qsTr("Kijkluister heeft geen eigen sleutels meer. Maak gratis een eigen sleutel aan (klik op de link, of scan de QR-code met je telefoon). Ze worden versleuteld op deze pc bewaard.")
            }
            KeyBlock {
                id: tmdbBlock
                kind: "tmdb"
                title: qsTr("TMDB: films en series, ook bij streamingdiensten")
                purpose: qsTr("Zonder sleutel komen series van TVmaze, tonen films alleen hun titel en zoekt Kijkluister alleen in wat je zelf hebt.")
                downTarget: streamingBlock.link
            }
            KeyBlock {
                id: streamingBlock
                kind: "streaming"
                title: qsTr("Movie of the Night: prijzen en directe links")
                purpose: qsTr("Voor streamingdiensten; hoeft niet. Met een sleutel zie je wat huren en kopen kost en opent elke dienst meteen de goede titel (gratis tot 1000 titels per maand).")
                upTarget: tmdbBlock.field
                downTarget: subtitlesBlock.link
            }
            KeyBlock {
                id: subtitlesBlock
                kind: "opensubtitles"
                title: qsTr("OpenSubtitles: ontbrekende Nederlandse ondertitels")
                purpose: qsTr("Met een sleutel haalt Kijkluister ondertitels vanzelf op zodra je een film of serie start die ze nog niet heeft.")
                upTarget: streamingBlock.field
                downTarget: unsplashBlock.link
            }
            KeyBlock {
                id: unsplashBlock
                kind: "unsplash"
                title: qsTr("Unsplash: natuurfoto's voor achtergrond en schilderij")
                purpose: qsTr("Zonder sleutel zoekt Achtergrond → Gratis foto via Openverse, en is de bron Unsplash in Schilderij niet beschikbaar.")
                upTarget: subtitlesBlock.field
                downTarget: pixabayBlock.link
            }
            KeyBlock {
                id: pixabayBlock
                kind: "pixabay"
                title: qsTr("Pixabay: video's als bewegende achtergrond")
                purpose: qsTr("Meld je gratis aan bij Pixabay en open dit adres: je sleutel staat dan bij \"key\". Zonder sleutel blijven de vier eigen achtergronden en je eigen video over.")
                upTarget: unsplashBlock.field
                downTarget: saveButton
            }
            Row {
                spacing: overlay.unit * 2
                FocusButton {
                    id: saveButton
                    unit: overlay.unit
                    text: qsTr("Bewaren")
                    onClicked: overlay.save()
                    KeyNavigation.up: pixabayBlock.field
                    KeyNavigation.right: cancelButton
                }
                FocusButton {
                    id: cancelButton
                    unit: overlay.unit
                    text: qsTr("Terug")
                    onClicked: overlay.close()
                    KeyNavigation.up: pixabayBlock.field
                    KeyNavigation.left: saveButton
                }
            }
        }
    }
}
