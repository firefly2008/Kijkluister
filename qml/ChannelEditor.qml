// Eén zender bewerken: naam, categorie, logo en gids (iptvedit.cpp en iptvmanage.cpp).
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

Item {
    id: editor

    property string url: ""
    property Item returnFocusTo: null
    readonly property alias guidePicker: guide     // test
    readonly property alias logoPicker: logo       // test
    readonly property alias nameField: naming      // test
    readonly property alias menu: menu             // test
    signal notify(string text)
    signal edited(string url)

    anchors.fill: parent
    z: 100

    function open(channelUrl, focusItem, action) {
        url = channelUrl
        returnFocusTo = focusItem
        const list = []
        if (iptv.canRename(url)) list.push({ label: qsTr("Naam wijzigen…"), action: "name" }, { label: qsTr("Naar een andere categorie…"), action: "group" })
        list.push({ label: qsTr("Logo kiezen…"), action: "logo" }, { label: qsTr("Andere gids kiezen…"), action: "guide" })
        if (iptv.isEdited(url)) list.push({ label: qsTr("Alles terugzetten zoals bij je aanbieder"), action: "reset" })
        menu.open(iptv.nameForUrl(url), list, focusItem, iptv.canRename(url) ? "" : qsTr("Naam en categorie van zenders voor volwassenen staan vast, vanwege het kinderslot."))
        if (action) menu.currentIndex = Math.max(0, list.findIndex(e => e.action === action))
    }
    function pickGuide(channelUrl, focusItem) {
        url = channelUrl
        returnFocusTo = focusItem
        guide.open(url, iptv.nameForUrl(url))
    }
    function back() { if (returnFocusTo) returnFocusTo.forceActiveFocus() }
    function handle(action) {
        if (action === "name") {
            naming.group = false
            naming.title = qsTr("Naam van de zender")
            naming.caps = false
            naming.open(iptv.nameForUrl(url))
        } else if (action === "group") {
            const list = [{ label: qsTr("＋  Nieuwe categorie…"), action: "group-new" }]
            for (const r of iptv.groupRows("")) list.push({ label: qsTr(r.name), action: "to:" + r.name })
            menu.open(qsTr("Naar welke categorie gaat %1?").arg(iptv.nameForUrl(url)), list, returnFocusTo)
        } else if (action === "group-new") {
            naming.group = true
            naming.title = qsTr("Naam van de nieuwe categorie")
            naming.caps = true
            naming.open("")
        } else if (action.startsWith("to:")) toGroup(action.slice(3))
        else if (action === "logo") logo.open(url, iptv.nameForUrl(url))
        else if (action === "guide") guide.open(url, iptv.nameForUrl(url))
        else if (action === "reset") {
            iptv.resetChannel(url)
            done(qsTr("Teruggezet zoals bij je aanbieder"))
        }
    }
    function toGroup(name) {
        if (name.trim() === "") return
        if (iptv.setChannelGroup(url, name)) done(qsTr("%1 staat nu bij %2").arg(iptv.nameForUrl(url)).arg(name))
        else notify(qsTr("Die naam kan niet voor een categorie"))
    }
    function done(text) {
        edited(url)
        notify(text)
    }
    function logoResult(ok) {
        if (ok) done(qsTr("Logo aangepast"))
        else notify(qsTr("Dat is geen bruikbaar plaatje of adres"))
    }

    MenuOverlay {
        id: menu
        onChosen: (action) => editor.handle(action)
    }
    KeyboardSearch {
        id: naming
        property bool group: false
        unit: editor.height / 100
        z: 100
        entry: true
        hint: group ? "" : qsTr("Leeg laten: de naam van je aanbieder.")
        onClosed: editor.back()
        onAccepted: (text) => {
            if (group) editor.toGroup(text)
            else if (iptv.setChannelName(editor.url, text)) editor.done(qsTr("Heet nu ") + iptv.nameForUrl(editor.url))
        }
    }
    LogoPicker {
        id: logo
        onClosed: editor.back()
        onChosen: (address) => editor.logoResult(iptv.setChannelLogo(editor.url, address))
        onFileChosen: (file) => editor.logoResult(iptv.setChannelLogoFile(editor.url, file))
    }
    GuidePicker {
        id: guide
        onClosed: (message) => {
            editor.back()
            if (message !== "") editor.notify(message)
        }
    }
}
