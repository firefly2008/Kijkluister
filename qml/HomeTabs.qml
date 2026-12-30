// Tabbladen-layout (sinds 4.8): de tabbalk en het grote vlak boven de rijen.
// Losgehaald uit Main.qml (4.24). Gebruikt root.* en de id's uit Main.qml (quickRow, menu, ...).
// 4.24: op het tabblad TV & Gids speelt rechts een klein live beeld (zonder geluid) van de zender
// uit Nu op tv waar je op staat (of de eerste), als Instellingen → Uiterlijk → Live voorbeeld aan staat.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtMultimedia

Item {
    id: homeTabs
    property alias tabList: tabList
    property alias liveButton: liveButton
    property alias guideButton: guideButton
    property alias teletextButton: teletextButton
    property alias tvFilmsButton: tvFilmsButton
    property alias filmsButton: filmsButton
    readonly property bool buttonFocused: filmsButton.activeFocus || showsButton.activeFocus || findButton.activeFocus || freeButton.activeFocus
    function heroNumbers() { return [heroText.mapToItem(tabsHero, 0, 0).y, openButton.mapToItem(tabsHero, 0, openButton.height).y, tabsHero.height, heroText.implicitHeight, heroText.scale].map(n => n.toFixed(2)).join(" ") }
    // Staat de knop Openen helemaal in het vlak? (zelftest)
    function openButtonFits() {
        return openButton.visible && openButton.mapToItem(tabsHero, 0, openButton.height).y <= tabsHero.height + 0.5
                && heroText.mapToItem(tabsHero, 0, 0).y >= -0.5
    }
    property alias previewActive: previewLoader.active
    visible: root.tabsMode
    height: root.tabsMode ? tabBar.height + tabsHero.anchors.topMargin + tabsHero.height : 0
    // Thema's: het grote vlak alleen nog op TV & Gids en Films & Series, en bij Voor jou zolang er geen films van de aanbieder zijn
    readonly property bool bigArea: root.tabsMode && (!root.themed || root.tabId() === "tv" || root.tabId() === "films" || (root.tabId() === "foryou" && !root.showcaseOn))

    // Geen voorbeeld van zenders die via de site van de omroep lopen of achter het kinderslot zitten
    function previewOk(url, name) {
        if (url.startsWith("web:")) return false
        return !(parental.enabled && !parental.unlocked && parental.isAdultChannel("", name || ""))
    }

        // --- Tabbladen (alleen in de tabbladen-layout) ---
        Item {
            id: tabBar
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: root.unit * 4
            anchors.rightMargin: root.unit * 4
            height: root.tabsMode ? root.unit * 6.5 : 0
            visible: root.tabsMode

            // Apple TV: de tabbladen in een balk van melkglas, midden bovenin
            Glass {
                visible: root.skinApple
                anchors.fill: tabList
                anchors.topMargin: root.unit * 0.1
                anchors.bottomMargin: root.unit * 0.1
                behind: root.glassBehind
                radius: height / 2
                tint: "#33ffffff"
            }
            ListView {
                id: tabList
                x: root.skinApple ? (parent.width - width) / 2 : 0
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(parent.width, contentWidth)
                height: parent.height
                orientation: ListView.Horizontal
                spacing: root.skinApple ? 0 : root.unit * 1.2
                interactive: false
                keyNavigationEnabled: false
                model: root.visibleTabs
                currentIndex: root.tab
                Keys.onLeftPressed: {
                    if (root.skinApple && root.tab === 0) quickRow.forceActiveFocus()   // knop van het zijmenu
                    else root.selectTab(root.tab - 1)
                }
                Keys.onRightPressed: root.selectTab(root.tab + 1)
                Keys.onUpPressed: quickRow.forceActiveFocus()
                Keys.onDownPressed: root.enterTabContent()
                Keys.onReturnPressed: root.enterTabContent()
                Keys.onEnterPressed: root.enterTabContent()

                delegate: Item {
                    id: tabItem
                    required property int index
                    required property var modelData
                    readonly property bool current: index === root.tab
                    width: tabLabel.implicitWidth + root.unit * 4
                    height: tabList.height
                    // Google TV en Apple TV: een lichte pil om het gekozen tabblad; Standaard: zoals vanouds een vage pil bij focus.
                    readonly property bool lit: root.themed && current && (root.skinApple || tabList.activeFocus)
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: root.unit * 0.5
                        radius: height / 2
                        color: root.themed ? (tabItem.lit ? (tabList.activeFocus ? "white" : "#d9ffffff") : tabItem.current ? "#40ffffff" : "transparent")
                             : tabList.activeFocus && tabItem.current ? "#40ffffff" : "transparent"
                    }
                    Text {
                        id: tabLabel
                        textFormat: Text.PlainText
                        anchors.centerIn: parent
                        color: root.themed ? (tabItem.lit ? "#0b0c0f" : root.skinApple || tabItem.current ? "white" : "#c4c7cc") : (tabItem.current ? "white" : "#aab0b8")
                        font.pixelSize: (root.unit * (root.themed ? 2.4 : 2.7)) * appModel.fontScale
                        font.weight: tabItem.current || root.skinApple ? Font.DemiBold : Font.Normal
                        text: tabItem.modelData.label
                    }
                    // Onderstreping: alleen bij het standaardthema (Apple TV en Google TV laten dit weg)
                    Rectangle {
                        visible: tabItem.current && !root.themed
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: root.unit * 0.3
                        width: parent.width - root.unit * 3
                        height: Math.max(3, root.unit * 0.35)
                        radius: height / 2
                        color: "white"
                    }
                    MouseArea {
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: { tabList.forceActiveFocus(); root.selectTab(tabItem.index) }
                        onEntered: { if (root.mouseActive() && !menu.visible) { tabList.forceActiveFocus(); root.selectTab(tabItem.index) } }
                    }
                }
            }
        }

        // --- Groot vlak boven de rijen in de tabbladen-layout: wat heeft focus (of de eerste tegel) ---
        Item {
            id: tabsHero
            visible: homeTabs.bigArea
            anchors.top: tabBar.bottom
            anchors.topMargin: homeTabs.bigArea ? root.unit * 1.5 : 0
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: root.unit * 4
            anchors.rightMargin: root.unit * 4
            height: homeTabs.bigArea ? root.unit * 22 : 0
            clip: true

            readonly property var heroModel: root.focusModel ? root.focusModel : (root.sectionDefs.length > 0 ? root.sectionDefs[0].model : null)
            readonly property int heroRow: root.focusModel ? root.focusRow : (heroModel && heroModel.count > 0 ? 0 : -1)
            readonly property string heroName: heroModel && heroRow >= 0 ? (heroModel.revision, heroModel.nameAt(heroRow)) : ""
            readonly property string heroKind: root.focusModel ? root.focusKind : (root.sectionDefs.length > 0 ? (root.sectionDefs[0].label || root.sectionDefs[0].title) : "")
            readonly property string heroSub: heroModel && heroRow >= 0 && heroModel.subtitleAt ? (heroModel.revision, heroModel.subtitleAt(heroRow)) : ""
            readonly property string ownBackdrop: heroModel && heroRow >= 0 && heroModel.backdropAt ? (heroModel.revision, heroModel.backdropAt(heroRow)) : ""
            // Alleen beeld dat bij de getoonde titel hoort
            readonly property string heroBackdrop: filmsTab && !root.focusModel ? "" : ownBackdrop
            readonly property bool tvTab: root.tabId() === "tv"
            readonly property bool filmsTab: root.tabId() === "films"
            readonly property bool buttonTab: tvTab || filmsTab     // vaste tekst met knoppen

            // 4.24: klein live beeld op TV & Gids (zonder geluid). Alleen als niets anders de verbinding
            // met de aanbieder nodig heeft (live tv, opname), en pas na even stilstaan op het tabblad.
            readonly property string previewUrl: {
                if (!tvTab) return ""
                const m = root.focusModel === nowTv ? root.focusRow : 0
                return nowTv.count > m && m >= 0 ? (nowTv.revision, nowTv.urlAt(m)) : ""
            }
            readonly property bool previewAllowed: tvTab && root.tabsMode && homeTabs.visible && previewUrl !== ""
                && (root.settingsRevision, appModel.setting("livePreview", true)) && !iptvScreen.visible && !recorder.recording
                && Qt.application.state === Qt.ApplicationActive && homeTabs.previewOk(previewUrl, nowTv.nameAt(root.focusModel === nowTv ? root.focusRow : 0))
            onPreviewAllowedChanged: previewDelay.restart()
            onPreviewUrlChanged: previewDelay.restart()
            Timer {
                id: previewDelay
                interval: 1500
                onTriggered: {
                    previewLoader.active = tabsHero.previewAllowed
                    if (previewLoader.active && previewLoader.item) previewLoader.item.load(tabsHero.previewUrl)
                }
            }
            Connections {
                target: tabsHero
                function onPreviewAllowedChanged() { if (!tabsHero.previewAllowed) previewLoader.active = false }
            }

            Rectangle {
                id: previewCard
                visible: previewLoader.active
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                height: parent.height - root.unit * 2
                width: height * 1.7778
                radius: root.unit * 1
                color: "#000000"
                clip: true
                z: 2
                Loader {
                    id: previewLoader
                    anchors.fill: parent
                    active: false
                    onLoaded: item.load(tabsHero.previewUrl)
                    sourceComponent: Item {
                        function load(url) {
                            if (String(previewPlayer.source) === url) return
                            previewPlayer.stop()
                            previewPlayer.source = url
                            previewPlayer.play()
                            console.info("Live preview:", url !== "" ? "start" : "stop")
                        }
                        MediaPlayer {
                            id: previewPlayer
                            audioOutput: AudioOutput { muted: true; volume: 0 }
                            videoOutput: previewVideo
                            onMediaStatusChanged: if (mediaStatus === MediaPlayer.BufferedMedia) console.info("Live preview playing")
                            onErrorOccurred: (error, errorString) => console.warn("Live preview error:", errorString)
                        }
                        VideoOutput {
                            id: previewVideo
                            anchors.fill: parent
                            fillMode: VideoOutput.PreserveAspectCrop
                        }
                        Component.onDestruction: previewPlayer.stop()
                    }
                }
                Rectangle {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.margins: root.unit
                    width: liveTag.implicitWidth + root.unit * 2
                    height: root.unit * 3.4
                    radius: root.unit * 0.6
                    color: "#d32f2f"
                    Text {
                        id: liveTag
                        textFormat: Text.PlainText
                        anchors.centerIn: parent
                        color: "white"
                        font.pixelSize: (root.unit * 1.8) * appModel.fontScale
                        font.weight: Font.DemiBold
                        text: qsTr("LIVE")
                    }
                }
            }

            // Plaatje rechts
            Rectangle {
                id: heroCard
                visible: heroImage.status === Image.Ready
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                height: parent.height - root.unit * 2
                width: height * 1.7778
                radius: root.unit * 1
                color: "#22000000"
                clip: true
                Image {
                    id: heroImage
                    anchors.fill: parent
                    source: tabsHero.heroBackdrop
                    sourceSize.width: 960
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                }
            }

            Column {
                id: heroText
                anchors.left: parent.left
                anchors.leftMargin: root.unit * 1.5
                y: (tabsHero.height - height * scale) / 2   // anchors rondt af op hele pixels: dan steekt de kolom net uit
                width: parent.width * (heroCard.visible ? 0.5 : 0.8)
                spacing: root.unit * 0.8
                // Grote letters of een hoog lettertype: het geheel iets kleiner, zodat de knop nooit wordt afgesneden
                transformOrigin: Item.TopLeft
                scale: Math.min(1, tabsHero.height / Math.max(1, implicitHeight))

                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    color: "#c4c7cc"
                    font.pixelSize: (root.unit * 2.2) * appModel.fontScale
                    elide: Text.ElideRight
                    text: tabsHero.tvTab ? qsTr("TV & Gids") : tabsHero.filmsTab ? qsTr("Films & Series") : tabsHero.heroKind
                }
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    color: "white"
                    font.pixelSize: (root.unit * 6.2) * appModel.fontScale
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    text: tabsHero.tvTab ? qsTr("Kijk live of bekijk de gids")
                          : tabsHero.filmsTab ? (vod.available && !profiles.kids ? qsTr("Van jezelf en van je tv-aanbieder") : qsTr("Al je films en series")) : tabsHero.heroName
                }
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    visible: text !== "" && !tabsHero.buttonTab
                    color: "#d5d8dc"
                    font.pixelSize: (root.unit * 2.4) * appModel.fontScale
                    elide: Text.ElideRight
                    text: tabsHero.heroSub
                }
                // De tegel die hier staat: OK op de tegel zelf, of met de muis op deze knop
                Rectangle {
                    id: openButton
                    visible: !tabsHero.buttonTab && tabsHero.heroName !== ""
                    width: openLabel.implicitWidth + root.unit * 3.6
                    height: root.unit * 4.2
                    radius: height / 2
                    color: openMouse.containsMouse ? "#5486cc" : "#3d6fb4"
                    function run() { root.launch(tabsHero.heroModel, tabsHero.heroRow) }
                    Accessible.role: Accessible.Button
                    Accessible.name: openLabel.text
                    MouseArea { id: openMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: openButton.run() }
                    Text {
                        id: openLabel
                        textFormat: Text.PlainText
                        anchors.centerIn: parent
                        color: "white"
                        font.pixelSize: (root.unit * 2.1) * appModel.fontScale
                        font.weight: Font.DemiBold
                        text: qsTr("Openen")
                    }
                }
                // Tabblad TV & Gids: live tv en de gids
                Row {
                    visible: tabsHero.tvTab
                    spacing: root.unit * 1.5
                    FocusButton {
                        id: liveButton
                        unit: root.unit
                        text: qsTr("Live tv kijken")
                        onClicked: root.openLiveTv()
                        KeyNavigation.right: guideButton
                        Keys.onUpPressed: tabList.forceActiveFocus()
                        Keys.onDownPressed: root.focusSection(0, 0, false)
                    }
                    FocusButton {
                        id: guideButton
                        unit: root.unit
                        text: qsTr("Tv-gids")
                        onClicked: root.openTvGuide()
                        KeyNavigation.left: liveButton
                        KeyNavigation.right: teletextButton
                        Keys.onUpPressed: tabList.forceActiveFocus()
                        Keys.onDownPressed: root.focusSection(0, 0, false)
                    }
                    FocusButton {
                        id: teletextButton
                        unit: root.unit
                        text: qsTr("Teletekst")
                        onClicked: root.openTeletext(teletextButton)
                        KeyNavigation.left: guideButton
                        KeyNavigation.right: tvFilmsButton
                        Keys.onUpPressed: tabList.forceActiveFocus()
                        Keys.onDownPressed: root.focusSection(0, 0, false)
                    }
                    FocusButton {
                        id: tvFilmsButton
                        unit: root.unit
                        text: qsTr("Films op tv")
                        onClicked: filmsScreen.open(tvFilmsButton)
                        KeyNavigation.left: teletextButton
                        Keys.onUpPressed: tabList.forceActiveFocus()
                        Keys.onDownPressed: root.focusSection(0, 0, false)
                    }
                }
                // Tabblad Films & Series
                Row {
                    visible: tabsHero.filmsTab
                    spacing: root.unit * 1.5
                    FocusButton {
                        id: filmsButton
                        unit: root.unit
                        text: qsTr("Films")
                        onClicked: root.openFilms("movies", filmsButton)
                        KeyNavigation.right: showsButton
                        Keys.onUpPressed: tabList.forceActiveFocus()
                        Keys.onDownPressed: root.focusSection(0, 0, false)
                    }
                    FocusButton {
                        id: showsButton
                        unit: root.unit
                        text: qsTr("Series")
                        onClicked: root.openFilms("shows", showsButton)
                        KeyNavigation.left: filmsButton
                        KeyNavigation.right: findButton
                        Keys.onUpPressed: tabList.forceActiveFocus()
                        Keys.onDownPressed: root.focusSection(0, 0, false)
                    }
                    FocusButton {
                        id: findButton
                        unit: root.unit
                        text: qsTr("Zoeken")
                        onClicked: root.openPicker("all", qsTr("Zoeken"), findButton)
                        KeyNavigation.left: showsButton
                        KeyNavigation.right: freeButton.visible ? freeButton : null
                        Keys.onUpPressed: tabList.forceActiveFocus()
                        Keys.onDownPressed: root.focusSection(0, 0, false)
                    }
                    FocusButton {
                        id: freeButton
                        unit: root.unit
                        visible: !profiles.kids
                        text: qsTr("Gratis op YouTube")
                        onClicked: root.openYoutubeFree()
                        KeyNavigation.left: findButton
                        Keys.onUpPressed: tabList.forceActiveFocus()
                        Keys.onDownPressed: root.focusSection(0, 0, false)
                    }
                }
            }
        }
}
