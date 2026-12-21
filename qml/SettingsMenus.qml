// Instellingen: alle menu's en wat een menukeuze doet (handleMenuAction).
// Losgehaald uit Main.qml (4.23). Gebruikt de id's uit Main.qml (menu, pinPad, picker, ...)
// en root.* voor de functies en eigenschappen van Main.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

QtObject {
    id: settingsMenus
    required property Item root

    // --- Instellingen: één menu met zes groepen (zie docs/volgende-versie.md) ---
    // Toestand altijd als "Naam:  waarde"; "Terug" gaat naar de groepenlijst, Esc sluit alles.
    property string settingsGroup: ""

    function onOff(v) { return v ? qsTr("aan") : qsTr("uit") }
    function escModeLabel() {
        const m = systemTools.globalSetting("escMode", "hold")
        return m === "double" ? qsTr("twee keer indrukken") : m === "direct" ? qsTr("direct") : qsTr("vasthouden")
    }

    function openPersonalizeMenu() {
        // Met kinderslot aan zijn de instellingen alleen met de pincode te openen
        if (parental.enabled && !parental.unlocked) {
            withPin(qsTr("Instellingen"), () => Qt.callLater(() => root.openSettings("")))
            return
        }
        openSettings("")
    }

    function openSettings(group) {
        settingsGroup = group
        console.info("Settings group", group === "" ? "top" : group)
        const back = { label: qsTr("Terug"), action: "personalize-menu" }
        if (group === "") {
            menu.open(qsTr("Instellingen"), [
                { label: qsTr("Startpagina…"), action: "grp:home" },
                { label: qsTr("Uiterlijk…"), action: "grp:look" },
                { label: qsTr("Gezin en veiligheid…"), action: "grp:family" },
                { label: qsTr("Geluid en apparaten…"), action: "grp:devices" },
                { label: qsTr("Opnames en sleutels…"), action: "grp:tv" },
                { label: qsTr("Onderhoud en hulp…"), action: "grp:system" },
                { label: qsTr("Sluiten"), action: "" }
            ], root.menuFocus(), qsTr("Kies een onderwerp"))
        } else if (group === "home") {
            const entries = [{ label: qsTr("Tegel toevoegen…"), action: "add" }]
            let hidden = appModel.hiddenCount
            for (const m of root.webModels) hidden += m.hiddenCount
            hidden += radio.hiddenCount
            if (hidden > 0) entries.push({ label: qsTr("Verwijderde tegels terugzetten (") + hidden + ")", action: "unhide" })
            entries.push({ label: qsTr("Weinig gebruikte rijen inklappen: ") + onOff(appModel.setting("autoCollapse", true)), action: "auto-collapse" })
            entries.push({ label: qsTr("Radio hervatten bij opstarten: ") + onOff(appModel.setting("resumeRadio", false)), action: "resume-radio" })
            entries.push({ label: qsTr("Radio-schermbeveiliging: ") + radioIdleLabel(), action: "radio-idle" })
            entries.push({ label: qsTr("Weer: ") + (weather.enabled ? (weather.place || qsTr("aan")) : qsTr("uit")), action: "weather" })
            entries.push({ label: qsTr("Welkomsthulp: diensten en apps kiezen…"), action: "welcome" })
            entries.push(back)
            menu.open(qsTr("Startpagina"), entries, root.menuFocus())
        } else if (group === "look") {
            menu.open(qsTr("Uiterlijk"), [
                { label: qsTr("Layout: ") + (root.layoutName === "tabs" ? qsTr("tabbladen") : qsTr("klassiek")), action: "layout" },
                { label: qsTr("Thema: ") + root.skinLabel(), action: "skin" },
                { label: qsTr("Achtergrond wijzigen…"), action: "background-menu" },
                { label: qsTr("Tekstgrootte: ") + (appModel.fontScale > 1 ? qsTr("groter") : qsTr("normaal")), action: "font-scale" },
                { label: qsTr("Grote naam en logo linksboven: ") + (appModel.showHero ? qsTr("tonen") : qsTr("verbergen")), action: "toggle-hero" },
                { label: qsTr("Logo doorzichtig: ") + logoOpacityLabel(), action: "logo-opacity" },
                { label: qsTr("Nachtmodus: ") + nightModeLabel(), action: "night" },
                { label: qsTr("Sfeerstand (Schilderij als je niets doet): ") + ambientLabel(), action: "ambient" },
                { label: "Taal / Language: " + (uiLanguage === "en" ? "English" : "Nederlands"), action: "language" },
                back
            ], root.menuFocus())
        } else if (group === "family") {
            menu.open(qsTr("Gezin en veiligheid"), [
                { label: qsTr("Profielen: ") + profiles.currentName, action: "profiles" },
                { label: qsTr("Bij opstarten vragen wie er kijkt: ") + onOff(systemTools.globalSetting("askProfile", true)), action: "ask-profile" },
                { label: qsTr("Kinderslot: ") + onOff(parental.enabled), action: "parental" },
                { label: qsTr("Kijktijd per dag") + (profiles.kids ? "" : qsTr(" (kinderprofiel)")) + ": " + kidsLimitLabel(), action: "kids-limit" },
                back
            ], root.menuFocus(), qsTr("Met kinderslot aan vragen deze instellingen de pincode."))
        } else if (group === "devices") {
            menu.open(qsTr("Geluid en apparaten"), [
                { label: qsTr("Geluid via: ") + (systemTools.audioOutputName() || qsTr("standaard")), action: "audio" },
                { label: qsTr("Tv-afstandsbediening (HDMI-CEC)…"), action: "cec" },
                { label: qsTr("Telefoon als afstandsbediening: ") + onOff(remote.enabled), action: "remote" },
                { label: qsTr("Terug naar de startpagina met Esc: ") + escModeLabel(), action: "esc-mode" },
                { label: qsTr("Windows: wifi, bluetooth, beeld en geluid…"), action: "windows" },
                back
            ], root.menuFocus())
        } else if (group === "tv") {
            menu.open(qsTr("Opnames en sleutels"), [
                { label: qsTr("Opnames opruimen…"), action: "cleanup-settings" },
                { label: qsTr("Sleutels voor films en foto's (TMDB, Unsplash)…"), action: "keys" },
                back
            ], root.menuFocus())
        } else {
            menu.open(qsTr("Onderhoud en hulp"), [
                { label: qsTr("Zoeken naar een nieuwe versie"), action: "update-check" },
                { label: qsTr("Release-info (versie ") + updater.current + ")", action: "release-info" },
                { label: qsTr("Back-up maken of terugzetten…"), action: "backup" },
                { label: qsTr("Vorige versie terugzetten…"), action: "rollback" },
                { label: qsTr("Starten bij opstarten van Windows: ") + onOff(systemTools.autostart), action: "autostart" },
                { label: qsTr("Sneltoetsen en hulp"), action: "help-open" },
                { label: qsTr("Logbestand delen (voor hulp aan de maker)"), action: "share-log" },
                back
            ], root.menuFocus(), "Kijkluister " + updater.current)
        }
    }

    // Opent de groep waar je net in zat (na een schakelaar blijft het menu zo open)
    function openMoreMenu() {
        openSettings(settingsGroup)
    }

    function ambientLabel() {
        const m = appModel.setting("ambientMinutes", 10)
        return m === 0 ? qsTr("uit") : qsTr("na ") + m + qsTr(" minuten")
    }
    function kidsLimitLabel() {
        const m = parental.kidsMinutes()
        return m === 0 ? qsTr("onbeperkt") : m < 60 ? m + qsTr(" minuten") : (m / 60) + qsTr(" uur")
    }
    function radioIdleLabel() {
        const m = appModel.setting("radioIdleMin", 1)
        return m === 0 ? qsTr("uit") : m === 1 ? qsTr("na 1 minuut") : qsTr("na ") + m + qsTr(" minuten")
    }
    function openAudioMenu(focusItem) {
        const outs = systemTools.audioOutputs()
        console.info("Audio outputs", outs.length, systemTools.audioOutputName())
        if (outs.length === 0) {
            root.showToast(qsTr("Geen geluidsuitgangen gevonden"), 4000)
            return
        }
        menu.open(qsTr("Geluid via"), outs.map(o => ({ label: (o.isDefault ? "✓  " : "      ") + o.name, action: o.isDefault ? "" : "audio-set:" + o.id }))
                  .concat([{ label: qsTr("Windows-instellingen voor geluid…"), action: "uri:ms-settings:sound" }, { label: qsTr("Sluiten"), action: "" }]),
                  focusItem, qsTr("Geldt voor alles: Kijkluister, Netflix, YouTube en de rest."))
    }

    // 4.23: logo (pictogram en naam linksboven) doorzichtig, instelbaar
    readonly property var logoOpacities: [100, 75, 50, 25]
    readonly property real logoOpacity: { root.settingsRevision; return Math.max(10, Math.min(100, Number(appModel.setting("logoOpacity", 100)))) / 100 }
    function logoOpacityLabel() {
        const p = Math.round(logoOpacity * 100)
        return p >= 100 ? qsTr("niet doorzichtig") : qsTr("%1% zichtbaar").arg(p)
    }

    function nightModeLabel() {
        const m = appModel.setting("night", "auto")
        return m === "on" ? qsTr("altijd aan") : m === "off" ? qsTr("uit") : qsTr("automatisch (22–7 uur)")
    }

    // --- Profielen ---
    property bool pendingKidsProfile: false
    function openProfileMenu() {
        const entries = profiles.list.map(p => ({
            label: (p.current ? "✓  " : "      ") + p.name + (p.kids ? qsTr("  (kind)") : ""),
            action: p.current ? "" : "profile-switch:" + p.id }))
        if (!profiles.kids) {
            entries.push({ label: qsTr("Profiel toevoegen…"), action: "profile-add" })
            entries.push({ label: qsTr("Kinderprofiel toevoegen…"), action: "profile-add-kids" })
            for (const p of profiles.list) {
                if (p.id !== "" && !p.current) entries.push({ label: qsTr("Profiel %1 verwijderen").arg(p.name), action: "profile-remove:" + p.id })
            }
        }
        entries.push({ label: qsTr("Sluiten"), action: "" })
        menu.open(qsTr("Profielen"), entries, root.menuFocus(),
                  qsTr("Nu: ") + profiles.currentName + qsTr(". Elk profiel heeft eigen tegels, rijen, radiozenders en Vaak gebruikt. Wisselen herstart Kijkluister."))
    }

    function openParentalMenu() {
        if (!parental.enabled) {
            menu.open(qsTr("Kinderslot"), [
                { label: qsTr("Kinderslot aanzetten…"), action: "parental-set" },
                { label: qsTr("Sluiten"), action: "" }
            ], root.menuFocus(), qsTr("Met een eigen pincode vergrendel je Live tv, Films, Series en tegels die je kiest. Zenders voor volwassenen zijn dan altijd vergrendeld."))
            return
        }
        menu.open(qsTr("Kinderslot"), [
            { label: qsTr("Nu vergrendelen"), action: "parental-lock-now" },
            { label: qsTr("Pincode wijzigen…"), action: "parental-change" },
            { label: qsTr("Kinderslot uitzetten…"), action: "parental-off" },
            { label: qsTr("Sluiten"), action: "" }
        ], root.menuFocus(), (parental.unlocked ? qsTr("Nu ontgrendeld (een uur na de pincode). ") : "")
                     + qsTr("Vergrendelde tegels: kies een tegel, druk op Menu en kies Kinderslot."))
    }

    function askNewPin() {
        pinPad.ask(qsTr("Nieuwe pincode"), qsTr("Kies vier cijfers die kinderen niet weten."), (first) => {
            Qt.callLater(() => pinPad.ask(qsTr("Pincode herhalen"), qsTr("Vul dezelfde vier cijfers nog een keer in."), (second) => {
                if (second !== first) {
                    root.showToast(qsTr("De pincodes waren niet gelijk. Probeer het opnieuw."), 5000)
                    return true
                }
                const wasOn = parental.enabled
                parental.setPin(first)
                root.showToast(wasOn ? qsTr("Nieuwe pincode ingesteld") : qsTr("Kinderslot staat aan: Live tv, Films en Series vragen nu om de pincode"), 6000)
                return true
            }, root.menuFocus()))
            return true
        }, root.menuFocus())
    }

    function withPin(title, action) {
        pinPad.ask(title, qsTr("Vul de pincode van het kinderslot in."), (pin) => {
            if (!parental.check(pin)) return false
            action(pin)
            return true
        }, root.currentSection ? root.currentSection.grid : quickRow)
    }

    function openCleanupMenu() {
        const days = recorder.keepDays
        const gb = recorder.minFreeGb
        menu.open(qsTr("Opnames opruimen"), [
            { label: qsTr("Bewaren: ") + (days > 0 ? days + qsTr(" dagen") : "altijd") + qsTr("  (wijzigen)"), action: "cleanup-days" },
            { label: qsTr("Ruimte vrijhouden: ") + (gb > 0 ? gb + qsTr(" GB") : qsTr("uit")) + qsTr("  (wijzigen)"), action: "cleanup-space" },
            { label: qsTr("Nu opruimen…"), action: "cleanup-now" },
            { label: qsTr("Sluiten"), action: "" }
        ], root.menuFocus(), recorder.diskText + qsTr(". Kijkluister vraagt het altijd eerst voordat er iets wordt gewist."))
    }

    function askCleanup(manual) {
        const list = recorder.cleanupCandidates()
        if (list.length === 0) {
            if (manual) root.showToast(qsTr("Er hoeft niets opgeruimd te worden"), 4000)
            return
        }
        let bytes = 0
        for (const r of list) bytes += r.size
        cleanupPaths = list.map(r => r.path)
        const sizeText = bytes >= 1e8 ? (bytes / 1e9).toFixed(1) + qsTr(" GB") : Math.max(1, Math.round(bytes / 1e6)) + qsTr(" MB")
        const names = list.slice(0, 3).map(r => "• " + r.name + " (" + r.date + ")").join("\n")
        menu.open(list.length === 1 ? qsTr("1 opname opruimen?") : list.length + qsTr(" opnames opruimen?"), [
            { label: qsTr("Wissen (") + sizeText + ")", action: "cleanup-confirm" },
            { label: qsTr("Laten staan"), action: "" }
        ], root.currentSection ? root.currentSection.grid : quickRow,
           qsTr("Reden: ") + list[0].reason + ".\n" + names + (list.length > 3 ? qsTr("\n… en ") + (list.length - 3) + qsTr(" meer") : ""))
    }
    property var cleanupPaths: []

    function openCecMenu() {
        const entries = []
        if (!cec.installed) {
            entries.push({ label: qsTr("libCEC ophalen en installeren"), action: "cec-install" })
        } else {
            entries.push({ label: qsTr("Opnieuw verbinden"), action: "cec-start" })
        }
        entries.push({ label: qsTr("Sluiten"), action: "" })
        menu.open(qsTr("Tv-afstandsbediening"), entries, root.menuFocus(),
                  (cec.installed ? cec.status + ". " : "")
                  + qsTr("Bedien Kijkluister met de afstandsbediening van je tv. Nodig: een USB-CEC-adapter van Pulse-Eight tussen computer en tv (HDMI)."))
    }

    function openSleepMenu(focusItem) {
        const entries = [15, 30, 45, 60, 90].map(m => ({ label: m + qsTr(" minuten"), action: "sleep-" + m }))
        if (sleepTimer.active) {
            entries.unshift({ label: qsTr("Slaaptimer uitzetten"), action: "sleep-0" })
        }
        entries.push({ label: qsTr("Annuleren"), action: "" })
        menu.open(qsTr("Slaaptimer"), entries, focusItem || quickRow,
                  sleepTimer.active ? qsTr("Nog %1. Daarna stoppen radio, tv en films vanzelf.").arg(sleepTimer.remainingText)
                                    : qsTr("Radio, tv en films stoppen vanzelf na de gekozen tijd."))
    }

    function handleMenuAction(action) {
        if (action === "background-menu") {
            const bg = [
                { label: qsTr("Gratis foto zoeken…"), action: "background-photo" },
                { label: qsTr("Eigen afbeelding kiezen…"), action: "background" }
            ]
            if (appModel.background !== "") bg.push({ label: qsTr("Standaardachtergrond herstellen"), action: "background-reset" })
            bg.push({ label: qsTr("Annuleren"), action: "" })
            menu.open(qsTr("Achtergrond wijzigen"), bg, root.menuFocus(),
                      photos.source === "Unsplash" ? qsTr("Gratis foto's van Unsplash.") : qsTr("Gratis foto's met een vrije licentie (Openverse)."))
        } else if (action === "background-photo") {
            root.openPicker("photo", qsTr("Gratis foto als achtergrond"), root.menuFocus(), "landschap")
        } else if (action === "layout") {
            const next = root.layoutName === "tabs" ? "classic" : "tabs"
            // De rijen worden opnieuw gemaakt: eerst loslaten, daarna de focus expliciet zetten
            root.currentSection = null
            appModel.setSetting("layout", next)
            root.layoutName = next
            root.tab = 0
            page.contentY = 0
            root.showToast(next === "tabs" ? qsTr("Layout: tabbladen") : qsTr("Layout: klassiek"))
            Qt.callLater(() => { if (root.tabsMode) tabList.forceActiveFocus(); else root.focusSection(0, 0, false) })
        } else if (action === "skin") {
            menu.open(qsTr("Thema"), ["standaard", "appletv", "googletv"].map(id => ({
                label: (id === root.skinName ? "✓  " : "      ") + root.skinLabel(id),
                action: id === root.skinName ? "" : "skin-set:" + id
            })).concat([{ label: qsTr("Sluiten"), action: "" }]), root.menuFocus(),
            qsTr("Kleuren en vorm van tegels en balken; de indeling (Layout) blijft hetzelfde."))
        } else if (action.startsWith("skin-set:")) {
            root.skinName = action.substring(9)
            appModel.setSetting("skin", root.skinName)
            root.showToast(qsTr("Thema: ") + root.skinLabel())
        } else if (action === "release-info") {
            releaseInfo.open(root.menuFocus())
        } else if (action === "section-collapse") {
            root.toggleCollapsed(root.editModel)
        } else if (action === "usage-remove") {
            usage.remove(root.editRow)
        } else if (action === "usage-open") {
            root.launch(usage, root.editRow)
        } else if (action === "profiles") {
            openProfileMenu()
        } else if (action.startsWith("profile-switch:")) {
            const id = action.substring(15)
            if (profiles.kids && parental.enabled) {
                withPin(qsTr("Ander profiel kiezen"), () => profiles.switchTo(id))
            } else {
                profiles.switchTo(id)
            }
        } else if (action === "profile-add" || action === "profile-add-kids") {
            pendingKidsProfile = action === "profile-add-kids"
            if (pendingKidsProfile && !parental.enabled) {
                root.showToast(qsTr("Stel eerst een pincode in voor het kinderslot"), 5000)
                askNewPin()
                return
            }
            root.openPicker("name", pendingKidsProfile ? qsTr("Naam van het kinderprofiel") : qsTr("Naam van het nieuwe profiel"), root.menuFocus())
        } else if (action.startsWith("profile-remove:")) {
            const pid = action.substring(15)
            const pname = profiles.nameOf(pid)
            profiles.remove(pid)
            root.showToast(qsTr("Profiel %1 verwijderd").arg(pname))
        } else if (action === "language") {
            menu.open("Taal / Language", [
                { label: (uiLanguage === "nl" ? "✓  " : "      ") + "Nederlands", action: uiLanguage === "nl" ? "" : "language-set:nl" },
                { label: (uiLanguage === "en" ? "✓  " : "      ") + "English", action: uiLanguage === "en" ? "" : "language-set:en" }
            ], root.menuFocus(), uiLanguage === "en" ? "Kijkluister restarts in the chosen language." : "Kijkluister start opnieuw in de gekozen taal.")
        } else if (action.startsWith("language-set:")) {
            systemTools.setGlobalSetting("language", action.substring(13))
            console.info("Language set", action.substring(13))
            systemTools.restart()
        } else if (action === "autostart") {
            systemTools.autostart = !systemTools.autostart
            root.showToast(systemTools.autostart ? qsTr("Kijkluister start voortaan met Windows") : qsTr("Kijkluister start niet meer met Windows"), 4000)
            openMoreMenu()
        } else if (action === "audio") {
            openAudioMenu(root.menuFocus())
        } else if (action.startsWith("audio-set:")) {
            const ok = systemTools.setAudioOutput(action.substring(10))
            root.showToast(ok ? qsTr("🔊 Geluid via ") + systemTools.audioOutputName() : qsTr("Wisselen lukte niet; kies het in Windows-instellingen → Geluid"), 4000)
        } else if (action === "remote") {
            remoteOverlay.open(root.menuFocus())
        } else if (action === "ambient") {
            const opts = [0, 5, 10, 20, 30]
            const cur = appModel.setting("ambientMinutes", 10)
            appModel.setSetting("ambientMinutes", opts[(opts.indexOf(cur) + 1) % opts.length])
            openMoreMenu()
        } else if (action === "ask-profile") {
            systemTools.setGlobalSetting("askProfile", !systemTools.globalSetting("askProfile", true))
            openMoreMenu()
        } else if (action === "kids-limit") {
            if (!profiles.kids) {
                root.showToast(qsTr("Stel dit in vanuit het kinderprofiel (met de pincode)"), 5000)
                return
            }
            withPin(qsTr("Kijktijd instellen"), () => Qt.callLater(() => menu.open(qsTr("Kijktijd per dag"), [0, 30, 60, 90, 120, 180].map(m => ({
                label: (m === parental.kidsMinutes() ? "✓  " : "      ") + (m === 0 ? qsTr("Onbeperkt") : m < 60 ? m + qsTr(" minuten") : (m / 60) + qsTr(" uur")),
                action: "kids-limit-" + m })), root.menuFocus(), qsTr("Daarna vraagt Kijkluister de pincode."))))
        } else if (action.startsWith("kids-limit-")) {
            parental.setKidsMinutes(parseInt(action.substring(11)))
            kidsTimer.check()
            root.showToast(qsTr("Kijktijd: ") + kidsLimitLabel())
        } else if (action === "backup") {
            const files = systemTools.backups()
            const entries = [{ label: qsTr("Back-up maken (op het bureaublad)"), action: "backup-make" }]
            for (const f of files.slice(0, 6)) entries.push({ label: qsTr("Terugzetten: ") + f.replace(qsTr("Kijkluister-backup "), "").replace(".ini", ""), action: "backup-restore:" + f })
            entries.push({ label: qsTr("Sluiten"), action: "" })
            menu.open(qsTr("Back-up"), entries, root.menuFocus(), qsTr("Bevat zenders, profielen, tegels en instellingen, ook inloggegevens van je tv-aanbieder. Bewaar hem goed."))
        } else if (action === "backup-make") {
            const name = systemTools.makeBackup()
            root.showToast(name ? qsTr("Back-up op het bureaublad: ") + name : qsTr("Back-up maken lukte niet"), 6000)
        } else if (action.startsWith("backup-restore:")) {
            const f = action.substring(15)
            menu.open(qsTr("Back-up terugzetten?"), [
                { label: qsTr("Terugzetten en opnieuw starten"), action: "backup-restore-yes:" + f },
                { label: qsTr("Annuleren"), action: "" }
            ], root.menuFocus(), qsTr("De huidige instellingen worden vervangen door ") + f + ".")
        } else if (action.startsWith("backup-restore-yes:")) {
            if (!systemTools.restoreBackup(action.substring(19))) root.showToast(qsTr("Dit bestand is geen geldige back-up"), 5000)
        } else if (action === "share-log") {
            const name = systemTools.shareLog()
            root.showToast(name ? qsTr("Logbestand op het bureaublad: ") + name : qsTr("Logbestand maken lukte niet"), 6000)
        } else if (action === "logo-opacity") {
            const cur = Math.round(logoOpacity * 100)
            const i = logoOpacities.indexOf(cur)
            appModel.setSetting("logoOpacity", logoOpacities[(i + 1) % logoOpacities.length])
            console.info("Logo opacity", appModel.setting("logoOpacity", 100))
            openMoreMenu()
        } else if (action === "night") {
            const order = ["auto", "on", "off"]
            appModel.setSetting("night", order[(order.indexOf(appModel.setting("night", "auto")) + 1) % 3])
            openMoreMenu()
        } else if (action === "resume-radio") {
            appModel.setSetting("resumeRadio", !appModel.setting("resumeRadio", false))
            openMoreMenu()
        } else if (action === "radio-idle") {
            const opts = [1, 2, 5, 10, 0]
            const cur = appModel.setting("radioIdleMin", 1)
            appModel.setSetting("radioIdleMin", opts[(opts.indexOf(cur) + 1) % opts.length])
            radioPlayer.idleMs = Math.max(0, appModel.setting("radioIdleMin", 1)) * 60000
            if (radioPlayer.visible) radioPlayer.wake()
            openMoreMenu()
        } else if (action === "auto-collapse") {
            appModel.setSetting("autoCollapse", !appModel.setting("autoCollapse", true))
            openMoreMenu()
        } else if (action === "section-up" || action === "section-down") {
            root.moveSection(root.editModel, action === "section-up" ? -1 : 1)
        } else if (action === "sleep-menu") {
            openSleepMenu(root.currentSection ? root.currentSection.grid : quickRow)
        } else if (action === "personalize-menu") {
            openSettings("")
        } else if (action.startsWith("grp:")) {
            openSettings(action.substring(4))
        } else if (action === "keys") {
            keysOverlay.open(root.menuFocus())
        } else if (action === "help-open") {
            helpOverlay.open(root.menuFocus())
        } else if (action === "esc-mode") {
            const cur = systemTools.globalSetting("escMode", "hold")
            menu.open(qsTr("Terug naar de startpagina met Esc"), [
                { label: (cur === "hold" ? "✓  " : "      ") + qsTr("Esc vasthouden (standaard)"), action: "esc-set:hold" },
                { label: (cur === "double" ? "✓  " : "      ") + qsTr("Esc twee keer snel indrukken"), action: "esc-set:double" },
                { label: (cur === "direct" ? "✓  " : "      ") + qsTr("Esc direct (sluit de app meteen)"), action: "esc-set:direct" },
                { label: qsTr("Terug"), action: "grp:devices" }
            ], root.menuFocus(), qsTr("Geldt voor apps en websites die Kijkluister opent. Bij 'direct' verlaat Esc ook geen volledig scherm meer in de app zelf."))
        } else if (action.startsWith("esc-set:")) {
            const mode = action.substring(8)
            systemTools.setGlobalSetting("escMode", mode)
            homeBridge.setEscMode(mode)
            root.showToast(qsTr("Esc: ") + escModeLabel())
            openSettings("devices")
        } else if (action === "windows") {
            menu.open(qsTr("Windows-instellingen"), [
                { label: qsTr("Wifi"), action: "uri:ms-settings:network-wifi" },
                { label: qsTr("Bluetooth (koptelefoon, controller, afstandsbediening)"), action: "uri:ms-settings:bluetooth" },
                { label: qsTr("Beeldscherm"), action: "uri:ms-settings:display" },
                { label: qsTr("Geluid"), action: "uri:ms-settings:sound" },
                { label: qsTr("Alle instellingen"), action: "uri:ms-settings:" },
                { label: qsTr("Sluiten"), action: "" }
            ], root.menuFocus())
        } else if (action.startsWith("uri:")) {
            appModel.openUri(action.substring(4))
        } else if (action === "more") {
            openMoreMenu()
        } else if (action === "parental") {
            openParentalMenu()
        } else if (action === "parental-set") {
            askNewPin()
        } else if (action === "parental-change") {
            withPin(qsTr("Pincode wijzigen"), () => Qt.callLater(askNewPin))
        } else if (action === "parental-off") {
            withPin(qsTr("Kinderslot uitzetten"), (pin) => { parental.disable(pin); root.showToast(qsTr("Kinderslot staat uit")) })
        } else if (action === "parental-lock-now") {
            parental.lockNow()
            root.showToast(qsTr("Vergrendeld"))
        } else if (action === "parental-lock-tile") {
            parental.setLocked(root.editModel.pathAt(root.editRow), true)
            root.showToast("🔒 " + root.editModel.nameAt(root.editRow) + qsTr(" vraagt nu om de pincode"))
        } else if (action === "parental-unlock-tile") {
            const m = root.editModel, r = root.editRow
            withPin(qsTr("Kinderslot van %1 halen").arg(m.nameAt(r)), () => { parental.setLocked(m.pathAt(r), false); root.showToast(m.nameAt(r) + qsTr(" is niet meer vergrendeld")) })
        } else if (action === "weather") {
            menu.open(qsTr("Weer"), [
                { label: qsTr("Plaats kiezen…"), action: "weather-place" },
                { label: weather.enabled ? qsTr("Weer niet tonen") : qsTr("Weer tonen"), action: "weather-toggle" },
                { label: qsTr("Sluiten"), action: "" }
            ], root.menuFocus(), weather.available ? weather.place + ": " + weather.summary + " (Open-Meteo)" : qsTr("Het weer staat naast de klok (Open-Meteo)."))
        } else if (action === "weather-place") {
            root.openPicker("place", qsTr("Plaats voor het weer"), root.menuFocus())
        } else if (action === "weather-toggle") {
            weather.enabled = !weather.enabled
        } else if (action === "cleanup-settings") {
            openCleanupMenu()
        } else if (action === "cleanup-days") {
            menu.open(qsTr("Opnames bewaren"), [0, 7, 14, 30, 60, 90].map(d => ({ label: d === 0 ? qsTr("Altijd") : d + qsTr(" dagen"), action: "cleanup-days-" + d })), root.menuFocus())
        } else if (action.startsWith("cleanup-days-")) {
            recorder.keepDays = parseInt(action.substring(13))
            openCleanupMenu()
        } else if (action === "cleanup-space") {
            menu.open(qsTr("Ruimte vrijhouden op de schijf"), [0, 5, 10, 25, 50].map(g => ({ label: g === 0 ? qsTr("Uit") : g + qsTr(" GB"), action: "cleanup-space-" + g })), quickRow,
                      qsTr("Is de schijf voller, dan stelt Kijkluister voor de oudste opnames te wissen."))
        } else if (action.startsWith("cleanup-space-")) {
            recorder.minFreeGb = parseInt(action.substring(14))
            openCleanupMenu()
        } else if (action === "cleanup-now") {
            askCleanup(true)
        } else if (action === "cleanup-confirm") {
            const n = recorder.cleanup(cleanupPaths)
            root.showToast(n === 1 ? qsTr("1 opname gewist") : n + qsTr(" opnames gewist"))
        } else if (action === "cec") {
            openCecMenu()
        } else if (action === "cec-install") {
            cec.install()
            root.showToast(qsTr("libCEC wordt opgehaald…"), 5000)
        } else if (action === "cec-start") {
            cec.start()
        } else if (action === "update-check") {
            updater.check(true)
            root.showToast(qsTr("Zoeken naar een nieuwe versie…"))
        } else if (action === "update-install") {
            updater.install()
        } else if (action === "rollback") {
            // 4.23: lijst met eerdere versies ophalen, daarna het keuzemenu (zie onOlderVersionsChanged)
            root.showToast(qsTr("Eerdere versies ophalen…"), 4000)
            updater.loadOlderVersions()
        } else if (action.startsWith("rollback-ask:")) {
            const v = action.substring(13)
            menu.open(qsTr("Terug naar Kijkluister %1?").arg(v), [
                { label: qsTr("Ja, versie %1 installeren").arg(v), action: "rollback-go:" + v },
                { label: qsTr("Annuleren"), action: "" }
            ], root.menuFocus(), qsTr("Je hebt nu %1. Windows vraagt om toestemming; daarna start Kijkluister opnieuw. Je instellingen blijven bewaard. Automatisch bijwerken wacht tot er een versie ná %2 is; met \"Zoeken naar een nieuwe versie\" haal je de nieuwste meteen terug.").arg(updater.current).arg(updater.latest !== "" ? updater.latest : updater.current))
        } else if (action.startsWith("rollback-go:")) {
            const v = action.substring(12)
            if (!updater.installVersion(v)) root.showToast(qsTr("Terugzetten lukte niet. Probeer het later nog eens."), 5000)
        } else if (action === "update-later") {
            updater.dismiss()
        } else if (action.startsWith("sleep-")) {
            sleepTimer.set(parseInt(action.substring(6)))
        } else if (action === "radio-add") {
            root.openRadioSearch()
        } else if (action === "radio-remove") {
            const name = radio.nameAt(root.editRow)
            if (radioPlayer.row === root.editRow) radioPlayer.stopPlayback()
            radio.remove(root.editRow)
            root.showToast(name + qsTr(" verwijderd"))
        } else if (action === "quit") {
            Qt.quit()
        } else if (action === "resume-play") {
            root.launch(resume, root.editRow)
        } else if (action === "radio-play") {
            root.launch(radio, root.editRow)
        } else if (action === "resume-remove") {
            resume.remove(root.editRow)
        } else if (action === "icon") {
            imageDialog.purpose = "icon"
            imageDialog.title = qsTr("Pictogram kiezen voor ") + root.editModel.nameAt(root.editRow)
            imageDialog.open()
        } else if (action === "icon-reset") {
            root.editModel.clearCustomIcon(root.editRow)
        } else if (action.startsWith("move-")) {
            const dir = action.substring(5)
            const section = root.sectionFor(root.editModel)
            const grid = section ? section.grid : quickRow
            placesPicker.open(root.editModel.nameAt(root.editRow) + ": " + root.moveLabels[dir].toLowerCase(),
                              dir === "up" || dir === "down" ? "rijen" : "plaatsen",
                              root.moveLimit(root.editModel, root.editRow, dir), grid)
            placesPicker.model = root.editModel
            placesPicker.row = root.editRow
            placesPicker.direction = dir
        } else if (action === "font-scale") {
            appModel.fontScale = appModel.fontScale > 1 ? 1.0 : 1.25
            root.showToast(appModel.fontScale > 1 ? qsTr("Tekst is nu groter") : qsTr("Tekst is weer normaal"))
        } else if (action === "welcome") {
            welcomeOverlay.open(root.menuFocus())
        } else if (action === "toggle-hero") {
            appModel.showHero = !appModel.showHero
        } else if (action === "hide") {
            const name = root.editModel.nameAt(root.editRow)
            root.editModel.hide(root.editRow)
            root.showToast(name + qsTr(" verwijderd"))
        } else if (action === "add") {
            addOverlay.open(root.menuFocus())
        } else if (action === "background") {
            imageDialog.purpose = "background"
            imageDialog.title = qsTr("Achtergrond kiezen")
            imageDialog.open()
        } else if (action === "background-reset") {
            appModel.clearBackground()
        } else if (action === "unhide") {
            radio.restoreHidden()
            appModel.restoreHidden()
            for (const m of root.webModels) {
                m.restoreHidden()
            }
            root.showToast(qsTr("Alle tegels staan weer op de startpagina"))
        }
    }
}
