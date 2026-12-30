// Instellingen: alle menu's en wat een menukeuze doet (handleMenuAction).
// Losgehaald uit Main.qml (4.23). Gebruikt de id's uit Main.qml (menu, pinPad, picker, ...)
// en root.* voor de functies en eigenschappen van Main.
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick

QtObject {
    id: settingsMenus
    required property Item root

    // --- Instellingen: één menu met zeven groepen (zie docs/volgende-versie.md) ---
    // Toestand altijd als "Naam:  waarde"; "Terug" gaat naar de groepenlijst, Esc sluit alles.
    property string settingsGroup: ""

    function onOff(v) { return v ? qsTr("aan") : qsTr("uit") }
    function escModeLabel() {
        const m = systemTools.globalSetting("escMode", "hold")
        return m === "double" ? qsTr("twee keer indrukken") : m === "direct" ? qsTr("direct") : qsTr("vasthouden")
    }

    // Met kinderslot aan zijn de instellingen alleen met de pincode te openen, langs welke weg je ook komt
    function openPersonalizeMenu() { openSettings("") }

    function openSettings(group) {
        if (parental.enabled && !parental.unlocked) {
            withPin(qsTr("Instellingen"), () => Qt.callLater(() => openSettings(group)))
            return
        }
        settingsGroup = group
        console.info("Settings group", group === "" ? "top" : group)
        const p = settingsPage(group)
        menu.open(p.title, p.entries, root.menuFocus(), p.message)
    }
    readonly property var settingsGroups: ["home", "look", "family", "devices", "play", "tv", "radio", "services", "system"]
    function page(title, entries, message) { return { title: title, entries: entries, message: message || "" } }
    // De regels van één groep ("" = de groepenlijst); ook gebruikt door Zoeken in Instellingen
    function settingsPage(group) {
        const back = { label: qsTr("Terug"), action: "personalize-menu" }
        if (group === "") {
            return page(qsTr("Instellingen"), [
                { label: qsTr("Zoeken in Instellingen…"), action: "settings-search" },
                { label: qsTr("Startpagina…"), action: "grp:home" },
                { label: qsTr("Uiterlijk…"), action: "grp:look" },
                { label: qsTr("Gezin en veiligheid…"), action: "grp:family" },
                { label: qsTr("Geluid en apparaten…"), action: "grp:devices" },
                { label: qsTr("Afspelen en ondertitels…"), action: "grp:play" },
                { label: qsTr("Live tv en opnames…"), action: "grp:tv" },
                { label: qsTr("Radio, podcasts en weer…"), action: "grp:radio" },
                { label: qsTr("Diensten en sleutels…"), action: "grp:services" },
                { label: qsTr("Onderhoud en hulp…"), action: "grp:system" },
                { label: qsTr("Sluiten"), action: "" }
            ], qsTr("Kies een onderwerp"))
        } else if (group === "home") {
            const entries = [{ label: qsTr("Tegel toevoegen…"), action: "add" }]
            let hidden = appModel.hiddenCount
            for (const m of root.webModels) hidden += m.hiddenCount
            hidden += radio.hiddenCount
            if (hidden > 0) entries.push({ label: qsTr("Verwijderde tegels terugzetten (") + hidden + ")", action: "unhide" })
            entries.push(
                { label: qsTr("Welkomsthulp: diensten en apps kiezen…"), action: "welcome" },
                { label: qsTr("Weinig gebruikte rijen inklappen: ") + onOff(appModel.setting("autoCollapse", true)), action: "auto-collapse" },
                { label: qsTr("Aanbevelingen op basis van wat je kijkt: ") + onOff(iptv.recommendEnabled), action: "recommend" },
                { label: qsTr("Grote naam en logo linksboven: ") + (appModel.showHero ? qsTr("tonen") : qsTr("verbergen")), action: "toggle-hero" },
                { label: qsTr("Logo doorzichtig: ") + logoOpacityLabel(), action: "logo-opacity" },
                { label: qsTr("Live voorbeeld op TV & Gids (tabbladen): ") + onOff(appModel.setting("livePreview", true)), action: "live-preview" },
                back)
            return page(qsTr("Startpagina"), entries)
        } else if (group === "look") {
            return page(qsTr("Uiterlijk"), [
                { label: qsTr("Layout: ") + (root.layoutName === "tabs" ? qsTr("tabbladen") : qsTr("klassiek")), action: "layout" },
                { label: qsTr("Thema: ") + root.skinLabel(), action: "skin" },
                ...(root.themed ? [{ label: qsTr("Nieuwste films en series als achtergrond: ") + onOff(!root.skyOn && appModel.setting("showcase", true)), action: "showcase" }] : []),
                ...(root.skinApple ? [{ label: qsTr("Achtergrond met tijd en weer: ") + onOff(root.skyOn), action: "sky" }] : []),
                { label: qsTr("Bewegende achtergrond: ") + livingLabel(root.livingScene), action: "living" },
                { label: qsTr("Achtergrond wijzigen…"), action: "background-menu" },
                { label: qsTr("Tekstgrootte: ") + (appModel.fontScale > 1 ? qsTr("groter") : qsTr("normaal")), action: "font-scale" },
                { label: qsTr("Stijl van Films & Series: ") + (root.classicMedia ? qsTr("klassiek") : qsTr("nieuw")), action: "media-style" },
                { label: qsTr("Nachtmodus: ") + nightModeLabel(), action: "night" },
                { label: qsTr("Sfeerstand (Schilderij als je niets doet): ") + ambientLabel(), action: "ambient" },
                back
            ])
        } else if (group === "family") {
            return page(qsTr("Gezin en veiligheid"), [
                { label: qsTr("Profielen: ") + profiles.currentName, action: "profiles" },
                { label: qsTr("Bij opstarten vragen wie er kijkt: ") + onOff(systemTools.globalSetting("askProfile", true)), action: "ask-profile" },
                { label: qsTr("Kinderslot: ") + onOff(parental.enabled), action: "parental" },
                { label: qsTr("Kijktijd per dag") + (profiles.kids ? "" : qsTr(" (kinderprofiel)")) + ": " + kidsLimitLabel(), action: "kids-limit" },
                ...(profiles.kids ? [] : [{ label: qsTr("Privé kijken: ") + onOff(playback.privateViewing), action: "private" }]),
                { label: qsTr("Kijkgeschiedenis wissen"), action: "history-clear" },
                back
            ], qsTr("Met kinderslot aan vragen deze instellingen de pincode."))
        } else if (group === "devices") {
            return page(qsTr("Geluid en apparaten"), [
                { label: qsTr("Geluid via: ") + (systemTools.audioOutputName() || qsTr("standaard")), action: "audio" },
                { label: qsTr("Maximaal volume 's nachts (22–7 uur): ") + nightVolumeLabel(), action: "night-volume" },
                { label: qsTr("Telefoon als afstandsbediening: ") + onOff(remote.enabled), action: "remote" },
                { label: qsTr("Casten vanaf je telefoon (DLNA): ") + onOff(castReceiver.enabled), action: "cast" },
                { label: qsTr("Tv kijken op telefoon of andere pc: ") + onOff(remote.watchEnabled), action: "watch-devices" },
                { label: qsTr("Verder kijken op een andere pc: ") + onOff(watchSync.folder !== ""), action: "sync" },
                { label: qsTr("Tv-afstandsbediening (HDMI-CEC)…"), action: "cec" },
                { label: qsTr("Terug naar de startpagina met Esc: ") + escModeLabel(), action: "esc-mode" },
                { label: qsTr("Muisstand voor websites (OK vasthouden): ") + onOff(homeBridge.mouseEnabled), action: "mouse-mode" },
                { label: qsTr("Windows: wifi, bluetooth, beeld en geluid…"), action: "windows" },
                back
            ])
        } else if (group === "play") {
            // 4.26
            return page(qsTr("Afspelen en ondertitels"), [
                { label: qsTr("Gelijk volume (harde reclame zachter): ") + onOff(playback.loudness), action: "loudness" },
                { label: qsTr("Beeldfrequentie aanpassen aan de video: ") + onOff(displayMode.enabled()), action: "match-rate" },
                { label: qsTr("Ondertitels, grootte: ") + subLabel("size", playback.subSize), action: "sub-size" },
                { label: qsTr("Ondertitels, kleur: ") + subLabel("color", playback.subColor), action: "sub-color" },
                { label: qsTr("Ondertitels, achtergrond: ") + subLabel("background", playback.subBackground), action: "sub-background" },
                { label: qsTr("Nederlandse ondertiteling vanzelf aan bij anderstalige films: ") + onOff(playback.dutchSubtitles), action: "sub-dutch" },
                { label: qsTr("Geluid uit = ondertitels aan: ") + onOff(playback.muteSubtitles), action: "sub-mute" },
                { label: qsTr("Nederlandse ondertitels ophalen: ") + (!subtitleFinder.enabled ? qsTr("uit") : apiKeys.openSubtitlesKey === "" ? qsTr("sleutel nodig") : qsTr("aan")), action: "sub-find" },
                { label: qsTr("Reclame overslaan in opnames: ") + skipLabel(adSkip.mode), action: "ad-skip" },
                { label: qsTr("Intro overslaan bij series: ") + skipLabel(introSkip.mode), action: "intro-skip" },
                { label: qsTr("Snelheid van opnames: ") + playback.speedText(playback.recordingSpeed), action: "speed-recording" },
                back
            ])
        } else if (group === "tv") {
            return page(qsTr("Live tv en opnames"), [
                { label: qsTr("Infobalk tijdens het kijken: ") + infoSeconds + qsTr(" seconden"), action: "info-seconds" },
                { label: qsTr("Buffer tegen haperen (live tv): ") + (playback.liveBuffer ? playback.liveBufferSeconds + qsTr(" seconden") : qsTr("uit")), action: "live-buffer" },
                { label: qsTr("Reservezender als een zender uitvalt: ") + onOff(reserveOn), action: "reserve" },
                { label: qsTr("Zender valt uit, ook aanbieden: ") + webVideo.liveServices().filter(s => s.on).length + qsTr(" diensten"), action: "live-services" },
                { label: qsTr("Opnemen: eerder beginnen: ") + recorder.marginBefore + qsTr(" min"), action: "margin-before" },
                { label: qsTr("Opnemen: langer doorgaan: ") + recorder.marginAfter + qsTr(" min"), action: "margin-after" },
                { label: qsTr("Series die worden opgenomen: ") + iptv.seriesRules.length, action: "series-list" },
                { label: qsTr("Opnames opruimen…"), action: "cleanup-settings" },
                back
            ])
        } else if (group === "radio") {
            return page(qsTr("Radio, podcasts en weer"), [
                { label: qsTr("Wekradio: ") + wakeRadio.label(), action: "wake-menu" },
                { label: qsTr("Radio hervatten bij opstarten: ") + onOff(appModel.setting("resumeRadio", false)), action: "resume-radio" },
                { label: qsTr("Radio-schermbeveiliging: ") + radioIdleLabel(), action: "radio-idle" },
                { label: qsTr("Snelheid van podcasts: ") + playback.speedText(playback.podcastSpeed), action: "speed-podcast" },
                { label: qsTr("Weer: ") + (weather.enabled ? (weather.place || qsTr("aan")) : qsTr("uit")), action: "weather" },
                back
            ])
        } else if (group === "services") {
            return page(qsTr("Diensten en sleutels"), [
                { label: qsTr("Mijn diensten: ") + webVideo.directServices().filter(s => s.on).length + qsTr(" aan"), action: "direct" },
                { label: qsTr("Taal van film- en serie-informatie: ") + (library.infoLanguage === "en" ? qsTr("Engels") : qsTr("Nederlands")), action: "info-language" },
                { label: qsTr("Sleutels voor films en foto's…"), action: "keys" },
                back
            ], qsTr("Sleutels zijn gratis en van jou: TMDB, Movie of the Night, OpenSubtitles, Unsplash en Pixabay."))
        } else {
            return page(qsTr("Onderhoud en hulp"), [
                { label: qsTr("Sneltoetsen en hulp"), action: "help-open" },
                { label: qsTr("Zoeken naar een nieuwe versie"), action: "update-check" },
                { label: qsTr("Release-info (versie ") + updater.current + ")", action: "release-info" },
                { label: qsTr("Back-up maken of terugzetten…"), action: "backup" },
                { label: qsTr("Vorige versie terugzetten…"), action: "rollback" },
                { label: qsTr("Starten bij opstarten van Windows: ") + onOff(systemTools.autostart), action: "autostart" },
                { label: "Taal / Language: " + (uiLanguage === "en" ? "English" : "Nederlands"), action: "language" },
                { label: qsTr("Logbestand delen (voor hulp aan de maker)"), action: "share-log" },
                back
            ], "Mirasono " + updater.current)
        }
    }

    // --- 4.32: Zoeken in Instellingen ---
    // Andere woorden waarop een regel te vinden is, Nederlands en Engels door elkaar (niet in beeld)
    readonly property var searchWords: ({
        "add": "app website snelkoppeling programma shortcut", "unhide": "herstellen weg verborgen restore hidden", "welcome": "wizard begin netflix videoland setup",
        "auto-collapse": "rij rijen verbergen rows", "recommend": "tips suggesties suggestions", "toggle-hero": "kop header", "logo-opacity": "transparant transparent",
        "live-preview": "beeld tv preview", "layout": "indeling tabs startpagina home", "skin": "google apple tv kleur stijl theme design", "showcase": "hero foto background", "sky": "lucht zon regen sneeuw wolken dag nacht weather time sky background",
        "living": "animatie video beweging animation motion", "background-menu": "foto wallpaper behang afbeelding unsplash image", "font-scale": "letters groot lettergrootte leesbaar slechtziend font text size",
        "media-style": "mome uiterlijk design", "night": "donker dimmen avond dark", "ambient": "screensaver schermbeveiliging kunst schilderij foto",
        "profiles": "gebruiker gebruikers account kind kinderen user", "ask-profile": "wie kijkt er start", "parental": "pincode pin code kinderen vergrendelen slot wachtwoord lock kids",
        "kids-limit": "schermtijd kinderen tijd screen time", "private": "incognito geschiedenis onthouden history", "history-clear": "verwijderen onthouden privacy delete",
        "audio": "speaker soundbar koptelefoon luidspreker uitgang sound output", "night-volume": "geluid zacht hard loud sound", "remote": "mobiel app qr phone", "cast": "chromecast airplay telefoon phone",
        "watch-devices": "tablet laptop stream", "sync": "onedrive nas gelijk", "cec": "hdmi remote", "esc-mode": "terug knop home back", "mouse-mode": "cursor pijl mouse pointer",
        "windows": "netwerk internet beeldscherm network display", "loudness": "geluid stem stemmen reclame normaliseren sound voice", "match-rate": "hz hertz schokken haperen refresh rate",
        "sub-size": "ondertiteling groot klein letters subtitles", "sub-color": "ondertiteling kleur subtitles colour", "sub-background": "ondertiteling zwart rand subtitles", "sub-dutch": "ondertiteling engels taal standaard automatisch subtitles english default", "sub-mute": "ondertiteling dempen mute stil geluid uit subtitles muted", "sub-find": "ondertiteling opensubtitles zoeken subtitles",
        "ad-skip": "commercials blok ads", "intro-skip": "begintune aflevering", "speed-recording": "sneller langzamer tempo afspeelsnelheid speed", "speed-podcast": "sneller langzamer tempo afspeelsnelheid speed",
        "info-seconds": "balk tijd zapbalk osd", "live-buffer": "hapert vastlopen stotteren haperende stutter", "reserve": "storing uitval backup zender", "live-services": "storing uitval ziggo nlziet npo",
        "margin-before": "opname marge eerder record", "margin-after": "opname uitloop later record", "series-list": "opname serie record", "cleanup-settings": "schijf ruimte vol wissen disk space",
        "wake-menu": "wekker alarm opstaan clock", "resume-radio": "autoplay start", "radio-idle": "screensaver scherm", "weather": "plaats regen buienradar temperatuur stad city",
        "direct": "netflix videoland nlziet disney abonnement streaming subscription", "info-language": "engels nederlands taal beschrijving language", "keys": "tmdb api key unsplash pixabay opensubtitles",
        "help-open": "knoppen toetsen toetsenbord uitleg handleiding keyboard shortcuts", "update-check": "update bijwerken upgrade", "release-info": "nieuw wijzigingen versie changelog", "backup": "bewaren herstellen nieuwe pc restore",
        "rollback": "oude terug downgrade", "autostart": "aanzetten boot startup", "language": "engels english dutch", "share-log": "fout storing probleem help bug",
        "parental-time": "minuten uur open tijd pin lock", "parental-lock-now": "pin slot dicht lock", "parental-change": "pin code slot wijzigen", "backup-safe-make": "nieuwe andere pc computer verhuizen password",
        "backup-safe-restore": "nieuwe andere pc computer verhuizen herstellen password restore", "backup-auto": "wekelijks bewaren weekly", "backup-auto-list": "wekelijks herstellen weekly"
    })
    function plainWords(text) {
        return text.toLowerCase().normalize("NFD").replace(/[\u0300-\u036f]/g, "").replace(/[-–'’]/g, "").replace(/[^a-z0-9]+/g, " ").trim()
    }
    // Alle regels uit de groepen, plus die van Kinderslot en Back-up een menu dieper
    function allSettings() {
        const list = []
        const add = (group, title, parent, entries) => {
            for (const e of entries) {
                if (e.action === "" || e.action === "personalize-menu") continue
                list.push({ name: e.label.replace(/…$/, ""), detail: title, icon: "glyph:\uE713", group: group, parent: parent, action: e.action })
            }
        }
        for (const group of settingsGroups) {
            const p = settingsPage(group)
            add(group, p.title, "", p.entries)
            if (group === "family") add(group, p.title + "  ›  " + qsTr("Kinderslot"), "parental", parentalEntries())
            if (group === "system") add(group, p.title + "  ›  " + qsTr("Back-up"), "backup", backupEntries())
        }
        return list
    }
    // Elk woord moet ergens voorkomen; een woord uit de naam zelf telt zwaarder dan een ander woord ervoor
    function findSettings(query) {
        const words = plainWords(query).split(" ").filter(w => w !== "")
        const all = allSettings()
        if (words.length === 0) return all
        const scored = []
        all.forEach((s, i) => {
            const name = " " + plainWords(s.name), extra = " " + plainWords(searchWords[s.action] || ""), where = " " + plainWords(s.detail)
            let score = 0
            for (const w of words) {
                const points = name.startsWith(" " + w) ? 0 : name.includes(" " + w) ? 1 : name.includes(w) ? 2 : extra.includes(" " + w) ? 3 : where.includes(" " + w) ? 5 : -1
                if (points < 0) return
                score += points
            }
            scored.push({ s: s, score: score, i: i })
        })
        scored.sort((a, b) => a.score - b.score || a.i - b.i)
        return scored.map(x => x.s)
    }
    // Het menu openen met de keuze op deze regel
    function showSetting(hit) {
        const go = () => {
            openSettings(hit.group)
            const row = (action) => menu.entries.findIndex(e => e.action === action)
            menu.currentIndex = Math.max(0, row(hit.parent || hit.action))
            if (!hit.parent) return
            menu.choose(menu.currentIndex)       // een menu dieper; Terug gaat daarna gewoon naar deze groep
            Qt.callLater(() => Qt.callLater(() => { menu.currentIndex = Math.max(0, row(hit.action)) }))
        }
        if (parental.enabled && !parental.unlocked) withPin(qsTr("Instellingen"), () => Qt.callLater(go))
        else go()
    }

    // 4.28: welke diensten je hebt; die krijgen tegels die meteen het overzicht met series en films openen
    function openDirectMenu(row) {
        menu.open(qsTr("Mijn diensten"), webVideo.directServices().map(s => ({
            label: (s.on ? "✓  " : "      ") + s.name + (s.subscription ? "" : qsTr("  (geen abonnement nodig)")), action: "direct-set:" + s.name }))
            .concat([{ label: qsTr("Terug"), action: "direct-back" }]), root.menuFocus(),
            qsTr("Kies wat je hebt. Achter de tegel van die dienst komen tegels die meteen de series en films openen."))
        menu.currentIndex = row || 0
    }
    function toggleDirect(name) {
        const on = !webVideo.directServices().find(s => s.name === name).on
        webVideo.setDirect(name, on)
        root.showToast((on ? qsTr("Achter de tegel %1 staat nu het overzicht van die dienst") : qsTr("De extra tegels van %1 zijn weg")).arg(name), 4000)
    }

    // --- 4.30 ---
    function livingLabel(id) {
        return ({ off: qsTr("uit"), sky: qsTr("tijd en weer"), aurora: qsTr("noorderlicht"), sea: qsTr("zee bij zonsondergang"), clouds: qsTr("wolken"), lights: qsTr("zachte lichtjes"), video: qsTr("eigen video") })[id] || id
    }
    function openLivingMenu() {
        const now = root.livingScene, credit = appModel.setting("livingCredit", "")
        menu.open(qsTr("Bewegende achtergrond"), ["off", "aurora", "sea", "clouds", "lights"].map(id => ({ label: (id === now ? "✓  " : "      ") + livingLabel(id), action: "living-set:" + id }))
                  .concat([{ label: (now === "video" ? "✓  " : "      ") + qsTr("eigen video kiezen…"), action: "living-video" },
                           { label: "      " + qsTr("gratis video van Pixabay zoeken…"), action: "living-pixabay" }, { label: qsTr("Terug"), action: "grp:" + settingsGroup }]), root.menuFocus(),
                  qsTr("Beweegt alleen als je op de startpagina bent. Gaat voor een eigen foto; zet hem uit om je foto weer te zien.") + (now === "video" && credit !== "" ? "\n" + credit : ""))
        menu.currentIndex = Math.max(0, ["off", "aurora", "sea", "clouds", "lights", "video"].indexOf(now))
    }
    // Tijdelijk niets onthouden: na opnieuw starten staat het vanzelf weer uit
    function togglePrivate() {
        playback.privateViewing = !playback.privateViewing
        const text = playback.privateViewing ? qsTr("Privé kijken aan: wat je nu kijkt wordt nergens onthouden") : qsTr("Privé kijken uit: Mirasono onthoudt weer waar je was")
        if (iptvScreen.visible) iptvScreen.toast(text)
        else root.showToast(text, 5000)
    }

    // --- 4.29 ---
    function nightVolumeLabel() {
        const v = Number(systemTools.globalSetting("nightVolume", 100)) || 100
        return v >= 100 ? qsTr("uit") : v + "%"
    }
    // Diensten die je krijgt aangeboden als een live zender uitvalt
    function openLiveMenu(row) {
        menu.open(qsTr("Als een zender uitvalt"), webVideo.liveServices().map(s => ({ label: (s.on ? "✓  " : "      ") + s.name, action: "live-set:" + s.name }))
                  .concat([{ label: qsTr("Terug"), action: "grp:" + settingsGroup }]), root.menuFocus(),
                  qsTr("Kies wat je hebt. Werkt een zender niet, dan krijg je een knop naar dezelfde zender bij die dienst. NLZIET en NPO Start openen meteen de zender; bij de andere kies je hem daar zelf."))
        menu.currentIndex = row || 0
    }
    function openSyncMenu() {
        const on = watchSync.folder !== ""
        const entries = [{ label: on ? qsTr("Andere map kiezen…") : qsTr("Gedeelde map kiezen…"), action: "sync-folder" }]
        if (on) {
            entries.push({ label: qsTr("Nu bijwerken"), action: "sync-now" })
            entries.push({ label: qsTr("Uitzetten"), action: "sync-off" })
        }
        entries.push({ label: qsTr("Terug"), action: "grp:" + settingsGroup })
        menu.open(qsTr("Verder kijken op een andere pc"), entries, root.menuFocus(),
                  on ? watchSync.folder + "\n" + watchSync.status
                     : qsTr("Kies op elke pc dezelfde map, bijvoorbeeld in OneDrive of op je NAS. Daarin komt alleen waar je gebleven bent en wat je gezien hebt, geen inloggegevens."))
    }
    // Back-ups van vóór 4.35 heten nog Kijkluister-backup
    function backupDate(file) { return file.replace(/^(Kijkluister|Mirasono)-backup /, "").replace(/\.(ini|kijkluister|mirasono)$/, "") }
    function autoBackupDate(file) { return file.replace("kijkluister-", "").replace(".kbak", "") }

    // Opent de groep waar je net in zat (na een schakelaar blijft het menu zo open)
    function openMoreMenu() {
        openSettings(settingsGroup)
    }

    // 4.26: afspelen en ondertitels
    readonly property var subChoices: ({
        size: [["small", qsTr("klein")], ["normal", qsTr("normaal")], ["large", qsTr("groot")], ["xlarge", qsTr("extra groot")]],
        color: [["white", qsTr("wit")], ["yellow", qsTr("geel")], ["green", qsTr("groen")], ["cyan", qsTr("lichtblauw")]],
        background: [["none", qsTr("geen (zwarte rand)")], ["half", qsTr("half doorzichtig")], ["black", qsTr("zwart")]]
    })
    function subLabel(part, value) {
        const c = subChoices[part].find(o => o[0] === value)
        return c ? c[1] : value
    }
    function skipLabel(mode) {
        return mode === "auto" ? qsTr("automatisch") : mode === "off" ? qsTr("uit") : qsTr("knop")
    }
    function nextSub(part, value) {
        const list = subChoices[part].map(o => o[0])
        playback.setSubtitle(part, list[(list.indexOf(value) + 1) % list.length])
        subtitleSample.show()
        openMoreMenu()
    }
    function openSpeedMenu(kind) {
        const now = kind === "podcast" ? playback.podcastSpeed : playback.recordingSpeed
        menu.open(kind === "podcast" ? qsTr("Snelheid van podcasts") : qsTr("Snelheid van opnames"), playback.speeds().map(s => ({
            label: (Math.abs(s - now) < 0.01 ? "✓  " : "      ") + playback.speedText(s) + (s === 1 ? qsTr("  (gewoon)") : ""),
            action: "speed-set:" + kind + ":" + s })).concat([{ label: qsTr("Terug"), action: "" }]), root.menuFocus(),
            kind === "podcast" ? qsTr("In het podcastscherm wissel je met S (of Y op de controller).")
                               : qsTr("Tijdens het kijken wissel je met de Menu-toets (of ☰ op de controller)."))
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
                  focusItem, qsTr("Geldt voor alles: Mirasono, Netflix, YouTube en de rest."))
    }

    // 4.23: logo (pictogram en naam linksboven) doorzichtig, instelbaar
    readonly property var logoOpacities: [100, 75, 50, 25]
    readonly property real logoOpacity: { root.settingsRevision; return Math.max(10, Math.min(100, Number(appModel.setting("logoOpacity", 100)))) / 100 }
    // Hoe lang de infobalk blijft staan bij live tv (4.25)
    readonly property bool reserveOn: { root.settingsRevision; return appModel.setting("reserveChannel", "on") !== "off" }
    readonly property int infoSeconds: { root.settingsRevision; return Math.max(2, Math.min(60, Number(appModel.setting("infoSeconds", 5)) || 5)) }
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
                  qsTr("Nu: ") + profiles.currentName + qsTr(". Elk profiel heeft eigen tegels, rijen, radiozenders en Vaak gebruikt. Wisselen herstart Mirasono."))
    }

    function openParentalMenu() {
        if (!parental.enabled) {
            menu.open(qsTr("Kinderslot"), [
                { label: qsTr("Kinderslot aanzetten…"), action: "parental-set" },
                { label: qsTr("Sluiten"), action: "" }
            ], root.menuFocus(), qsTr("Met een eigen pincode vergrendel je Live tv, Films, Series en tegels die je kiest. Zenders voor volwassenen zijn dan altijd vergrendeld."))
            return
        }
        menu.open(qsTr("Kinderslot"), parentalEntries().concat([{ label: qsTr("Sluiten"), action: "" }]), root.menuFocus(),
                     (parental.unlocked ? qsTr("Nu ontgrendeld (tot %1 na de pincode). ").arg(openTimeLabel(parental.openMinutes)) : "")
                     + qsTr("Vergrendelde tegels: kies een tegel, druk op Menu en kies Kinderslot."))
    }

    function parentalEntries() {
        return !parental.enabled ? [] : [
            { label: qsTr("Nu vergrendelen"), action: "parental-lock-now" },
            { label: qsTr("Blijft open na de pincode: ") + openTimeLabel(parental.openMinutes), action: "parental-time" },
            { label: qsTr("Pincode wijzigen…"), action: "parental-change" },
            { label: qsTr("Kinderslot uitzetten…"), action: "parental-off" }
        ]
    }
    function openTimeLabel(m) { return m < 60 ? qsTr("%1 minuten").arg(m) : m === 60 ? qsTr("1 uur") : qsTr("%1 uur").arg(m / 60) }
    // Met de pincode: een kind dat de instellingen open vindt staan, mag de tijd niet verlengen
    property string openTimePin: ""
    function openParentalTime() {
        withPin(qsTr("Kinderslot"), (pin) => {
            openTimePin = pin
            Qt.callLater(() => menu.open(qsTr("Hoelang blijft alles open?"), [5, 15, 30, 60, 120].map(m => ({
                label: (m === parental.openMinutes ? "✓  " : "      ") + openTimeLabel(m), action: "parental-time-set:" + m }))
                .concat([{ label: qsTr("Terug"), action: "parental" }]), root.menuFocus(),
                qsTr("Zolang hoef je na de pincode niet opnieuw te typen. Daarna gaat het slot vanzelf dicht; wat je op dat moment kijkt loopt gewoon door.")))
        })
    }

    // --- 4.32: back-up met een eigen wachtwoord ---
    function backupEntries() {
        const own = systemTools.autoBackups()
        const entries = [{ label: qsTr("Back-up met wachtwoord maken (ook voor een andere pc)…"), action: "backup-safe-make" },
                         { label: qsTr("Back-up met wachtwoord terugzetten…"), action: "backup-safe-restore" },
                         { label: qsTr("Back-up zonder wachtwoord maken (op het bureaublad)"), action: "backup-make" },
                         { label: qsTr("Elke week automatisch: ") + onOff(systemTools.globalSetting("autoBackup", true)), action: "backup-auto" }]
        if (own.length > 0) entries.push({ label: qsTr("Automatische back-ups (") + own.length + ")…", action: "backup-auto-list" })
        return entries
    }
    readonly property int shortestPassword: 8
    function askBackupPassword() {
        passwordBox.ask(qsTr("Kies een wachtwoord"), qsTr("Minstens 8 tekens. Onthoud het goed: zonder dit wachtwoord is de back-up niet te openen, ook niet door de maker van Mirasono."), (first) => {
            if (first.length < shortestPassword) {
                root.showToast(qsTr("Het wachtwoord is te kort: neem minstens 8 tekens"), 5000)
                Qt.callLater(askBackupPassword)
                return
            }
            Qt.callLater(() => passwordBox.ask(qsTr("Herhaal het wachtwoord"), qsTr("Typ hetzelfde wachtwoord nog een keer."), (second) => {
                if (second !== first) {
                    root.showToast(qsTr("De wachtwoorden waren niet gelijk. Probeer het opnieuw."), 5000)
                    Qt.callLater(askBackupPassword)
                    return
                }
                const name = systemTools.makeSafeBackup(first)
                root.showToast(name ? qsTr("Back-up op het bureaublad: ") + name : qsTr("Back-up maken lukte niet"), 8000)
            }))
        })
    }
    function openSafeRestore() {
        menu.open(qsTr("Back-up met wachtwoord terugzetten"), systemTools.safeBackups().slice(0, 6).map(f => ({
            label: backupDate(f), action: "backup-safe-file:" + f }))
            .concat([{ label: qsTr("Bestand kiezen (bijvoorbeeld op een usb-stick)…"), action: "backup-safe-pick" }, { label: qsTr("Terug"), action: "backup" }]), root.menuFocus(),
            qsTr("Je huidige instellingen worden vervangen en Mirasono start opnieuw."))
    }
    function askRestore(file) {
        passwordBox.ask(qsTr("Wachtwoord van de back-up"), qsTr("Na OK worden je huidige instellingen vervangen en start Mirasono opnieuw."), (password) => {
            const wrong = systemTools.restoreSafeBackup(file, password)
            console.info("Restore backup", wrong === "" ? "ok" : wrong)
            if (wrong === "wachtwoord") {
                root.showToast(qsTr("Het wachtwoord klopt niet, of het bestand is beschadigd"), 5000)
                Qt.callLater(() => askRestore(file))
            } else {
                root.showToast(wrong === "" ? qsTr("Back-up wordt teruggezet…") : qsTr("Dit bestand is geen geldige back-up"), 5000)
            }
        })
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
        ], root.menuFocus(), recorder.diskText + qsTr(". Mirasono vraagt het altijd eerst voordat er iets wordt gewist."))
    }

    // 4.25: extra minuten rond een geplande opname
    function openMarginMenu(before) {
        const now = before ? recorder.marginBefore : recorder.marginAfter
        menu.open(before ? qsTr("Hoeveel minuten eerder beginnen?") : qsTr("Hoeveel minuten langer doorgaan?"),
                  (before ? [0, 2, 5, 10, 15] : [0, 5, 10, 15, 30, 60]).map(m => ({ label: (m === now ? "✓  " : "") + m + qsTr(" min"), action: (before ? "margin-b:" : "margin-a:") + m })),
                  root.menuFocus(), qsTr("Geldt voor alle geplande opnames en series: programma's beginnen en eindigen zelden precies op tijd."))
    }
    function openSeriesMenu() {
        const rules = iptv.seriesRules
        const entries = rules.map((r, i) => ({ label: r.title + "  ·  " + r.channel, action: "series-ask:" + i }))
        entries.push({ label: qsTr("Terug"), action: "grp:" + settingsGroup })
        menu.open(qsTr("Series die worden opgenomen"), entries, root.menuFocus(),
                  rules.length > 0 ? qsTr("Kies een serie om te stoppen met opnemen.") : qsTr("Nog geen series. Kies in de tv-gids bij een programma \"Serie opnemen\" (of druk op S)."))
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
                  + qsTr("Bedien Mirasono met de afstandsbediening van je tv. Nodig: een USB-CEC-adapter van Pulse-Eight tussen computer en tv (HDMI)."))
    }

    function openSleepMenu(focusItem) {
        const entries = [15, 30, 45, 60, 90].map(m => ({ label: m + qsTr(" minuten"), action: "sleep-" + m }))
        if (sleepTimer.active) {
            entries.unshift({ label: qsTr("Slaaptimer uitzetten"), action: "sleep-0" })
        }
        entries.push({ label: qsTr("Daarna de pc uitzetten: ") + onOff(sleepTimer.powerOff), action: "poweroff-toggle" })
        entries.push({ label: qsTr("Annuleren"), action: "" })
        const off = !sleepTimer.powerOff ? "" : qsTr(" Daarna gaat de pc uit. Een lopende opname wordt eerst afgemaakt; opnames die later gepland staan gaan dan niet door.")
        menu.open(qsTr("Slaaptimer"), entries, focusItem || quickRow,
                  sleepTimer.active ? qsTr("Nog %1. Daarna stoppen radio, tv en films vanzelf.").arg(sleepTimer.remainingText) + off
                                    : qsTr("Radio, tv en films stoppen vanzelf na de gekozen tijd.") + off)
    }

    // 4.24: menukeuzes als tabel: actie -> functie (exacte namen), daarna voorvoegsels ("skin-set:" e.d.)
    readonly property var menuActions: ({
        // --- 4.29 ---
        "media-style": function(action) {
            appModel.setSetting("mediaStyle", root.classicMedia ? "new" : "classic")
            openMoreMenu()
        },
        "night-volume": function(action) {
            const now = Number(systemTools.globalSetting("nightVolume", 100)) || 100
            menu.open(qsTr("Maximaal volume 's nachts"), [100, 80, 60, 50, 40, 30, 20].map(v => ({
                label: (v === now ? "✓  " : "      ") + (v >= 100 ? qsTr("Geen maximum") : v + "%"), action: "night-v:" + v }))
                .concat([{ label: qsTr("Terug"), action: "grp:" + settingsGroup }]), root.menuFocus(),
                qsTr("Tussen 22 en 7 uur, en zolang de nachtmodus aan staat, gaat het volume van de pc niet hoger dan dit. Ook niet in Netflix of YouTube. Het volume van de tv zelf blijft zoals het is."))
        },
        "info-language": function(action) {
            library.infoLanguage = library.infoLanguage === "en" ? "nl" : "en"
            root.showToast(library.infoLanguage === "en" ? qsTr("Filminformatie in het Engels") : qsTr("Filminformatie in het Nederlands; Engels waar die er niet is"), 4000)
            openMoreMenu()
        },
        "live-services": function(action) { openLiveMenu(0) },
        "sync": function(action) { openSyncMenu() },
        "sync-folder": function(action) { syncFolderDialog.open() },
        "sync-now": function(action) {
            watchSync.syncNow()
            root.showToast(qsTr("Kijkstand wordt bijgewerkt…"), 3000)
        },
        "sync-off": function(action) {
            watchSync.folder = ""
            root.showToast(qsTr("Verder kijken op een andere pc staat uit"), 4000)
            openMoreMenu()
        },
        "poweroff-toggle": function(action) {
            appModel.setSetting("sleepPowerOff", !sleepTimer.powerOff)
            openSleepMenu(root.currentSection ? root.currentSection.grid : quickRow)
        },
        "backup-auto": function(action) {
            const on = !systemTools.globalSetting("autoBackup", true)
            systemTools.setGlobalSetting("autoBackup", on)
            if (on) systemTools.autoBackupIfDue()
            handleMenuAction("backup")
        },
        "backup-auto-list": function(action) {
            menu.open(qsTr("Automatische back-ups"), systemTools.autoBackups().map(f => ({ label: qsTr("Terugzetten: ") + autoBackupDate(f), action: "backup-auto-ask:" + f }))
                      .concat([{ label: qsTr("Terug"), action: "backup" }]), root.menuFocus(),
                      qsTr("Versleuteld bewaard en alleen op deze pc te gebruiken. Voor een nieuwe pc maak je een back-up met wachtwoord."))
        },
        // --- 4.32 ---
        "settings-search": function(action) {
            root.openPicker("settings", qsTr("Zoeken in Instellingen"), root.menuFocus())
            picker.results = findSettings("")
        },
        "parental-time": function(action) { openParentalTime() },
        "backup-safe-make": function(action) { askBackupPassword() },
        "backup-safe-restore": function(action) { openSafeRestore() },
        "backup-safe-pick": function(action) { backupDialog.open() },
        "background-menu": function(action) {
            const bg = [
                { label: qsTr("Gratis foto zoeken…"), action: "background-photo" },
                { label: qsTr("Eigen afbeelding kiezen…"), action: "background" }
            ]
            if (appModel.background !== "") bg.push({ label: qsTr("Standaardachtergrond herstellen"), action: "background-reset" })
            bg.push({ label: qsTr("Annuleren"), action: "" })
            menu.open(qsTr("Achtergrond wijzigen"), bg, root.menuFocus(),
                      photos.source === "Unsplash" ? qsTr("Gratis foto's van Unsplash.") : qsTr("Gratis foto's met een vrije licentie (Openverse)."))
        },
        "background-photo": function(action) {
            root.openPicker("photo", qsTr("Gratis foto als achtergrond"), root.menuFocus(), "landschap")
        },
        "layout": function(action) {
            const next = root.layoutName === "tabs" ? "classic" : "tabs"
            // De rijen worden opnieuw gemaakt: eerst loslaten, daarna de focus expliciet zetten
            root.currentSection = null
            appModel.setSetting("layout", next)
            root.layoutName = next
            root.tab = 0
            page.contentY = 0
            root.showToast(next === "tabs" ? qsTr("Layout: tabbladen") : qsTr("Layout: klassiek"))
            Qt.callLater(() => { if (root.tabsMode) root.tabList.forceActiveFocus(); else root.focusSection(0, 0, false) })
        },
        "skin": function(action) {
            menu.open(qsTr("Thema"), ["standaard", "appletv", "googletv"].map(id => ({
                label: (id === root.skinName ? "✓  " : "      ") + root.skinLabel(id),
                action: id === root.skinName ? "" : "skin-set:" + id
            })).concat([{ label: qsTr("Sluiten"), action: "" }]), root.menuFocus(),
            qsTr("Apple TV en Google TV tonen de nieuwste films en series van je tv-aanbieder groot op de startpagina, met tabbladen erboven."))
        },
        "showcase": function(action) {
            // De lucht met tijd en weer gaat voor; aanzetten haalt die dus weg
            const on = root.skyOn || !appModel.setting("showcase", true)
            if (root.skyOn) appModel.setSetting("skyBackground", false)
            appModel.setSetting("showcase", on)
            openSettings("look")
        },
        "sky": function(action) {
            const row = menu.currentIndex
            appModel.setSetting("skyBackground", !root.skyOn)
            openSettings("look")
            menu.currentIndex = row
            if (root.skyOn && !weather.enabled) root.showToast(qsTr("Het weer staat uit: de achtergrond volgt nu alleen het tijdstip"), 6000)
        },
        "release-info": function(action) {
            releaseInfo.open(root.menuFocus())
        },
        "section-collapse": function(action) {
            root.toggleCollapsed(root.editModel)
        },
        "usage-remove": function(action) {
            usage.remove(root.editRow)
        },
        "usage-open": function(action) {
            root.launch(usage, root.editRow)
        },
        "profiles": function(action) {
            openProfileMenu()
        },
        "profile-add": function(action) {
            pendingKidsProfile = action === "profile-add-kids"
            if (pendingKidsProfile && !parental.enabled) {
                root.showToast(qsTr("Stel eerst een pincode in voor het kinderslot"), 5000)
                askNewPin()
                return
            }
            root.openPicker("name", pendingKidsProfile ? qsTr("Naam van het kinderprofiel") : qsTr("Naam van het nieuwe profiel"), root.menuFocus())
        },
        "profile-add-kids": function(action) {
            pendingKidsProfile = action === "profile-add-kids"
            if (pendingKidsProfile && !parental.enabled) {
                root.showToast(qsTr("Stel eerst een pincode in voor het kinderslot"), 5000)
                askNewPin()
                return
            }
            root.openPicker("name", pendingKidsProfile ? qsTr("Naam van het kinderprofiel") : qsTr("Naam van het nieuwe profiel"), root.menuFocus())
        },
        "language": function(action) {
            menu.open("Taal / Language", [
                { label: (uiLanguage === "nl" ? "✓  " : "      ") + "Nederlands", action: uiLanguage === "nl" ? "" : "language-set:nl" },
                { label: (uiLanguage === "en" ? "✓  " : "      ") + "English", action: uiLanguage === "en" ? "" : "language-set:en" }
            ], root.menuFocus(), uiLanguage === "en" ? "Mirasono restarts in the chosen language." : "Mirasono start opnieuw in de gekozen taal.")
        },
        "autostart": function(action) {
            systemTools.autostart = !systemTools.autostart
            root.showToast(systemTools.autostart ? qsTr("Mirasono start voortaan met Windows") : qsTr("Mirasono start niet meer met Windows"), 4000)
            openMoreMenu()
        },
        "audio": function(action) {
            openAudioMenu(root.menuFocus())
        },
        "remote": function(action) {
            remoteOverlay.open(root.menuFocus())
        },
        "ambient": function(action) {
            const opts = [0, 5, 10, 20, 30]
            const cur = appModel.setting("ambientMinutes", 10)
            appModel.setSetting("ambientMinutes", opts[(opts.indexOf(cur) + 1) % opts.length])
            openMoreMenu()
        },
        "ask-profile": function(action) {
            systemTools.setGlobalSetting("askProfile", !systemTools.globalSetting("askProfile", true))
            openMoreMenu()
        },
        "kids-limit": function(action) {
            if (!profiles.kids) {
                root.showToast(qsTr("Stel dit in vanuit het kinderprofiel (met de pincode)"), 5000)
                return
            }
            withPin(qsTr("Kijktijd instellen"), () => Qt.callLater(() => menu.open(qsTr("Kijktijd per dag"), [0, 30, 60, 90, 120, 180].map(m => ({
                label: (m === parental.kidsMinutes() ? "✓  " : "      ") + (m === 0 ? qsTr("Onbeperkt") : m < 60 ? m + qsTr(" minuten") : (m / 60) + qsTr(" uur")),
                action: "kids-limit-" + m })), root.menuFocus(), qsTr("Daarna vraagt Mirasono de pincode."))))
        },
        "backup": function(action) {
            const files = systemTools.backups()
            const entries = backupEntries()
            for (const f of files.slice(0, 6)) entries.push({ label: qsTr("Terugzetten: ") + backupDate(f), action: "backup-restore:" + f })
            entries.push({ label: qsTr("Sluiten"), action: "" })
            menu.open(qsTr("Back-up"), entries, root.menuFocus(), qsTr("Bevat zenders, profielen, tegels en instellingen, ook inloggegevens van je tv-aanbieder. Zonder wachtwoord kan iedereen die het bestand heeft ze lezen."))
        },
        "backup-make": function(action) {
            const name = systemTools.makeBackup()
            root.showToast(name ? qsTr("Back-up op het bureaublad: ") + name : qsTr("Back-up maken lukte niet"), 6000)
        },
        "share-log": function(action) {
            const name = systemTools.shareLog()
            root.showToast(name ? qsTr("Logbestand op het bureaublad: ") + name : qsTr("Logbestand maken lukte niet"), 6000)
        },
        "logo-opacity": function(action) {
            const cur = Math.round(logoOpacity * 100)
            const i = logoOpacities.indexOf(cur)
            appModel.setSetting("logoOpacity", logoOpacities[(i + 1) % logoOpacities.length])
            console.info("Logo opacity", appModel.setting("logoOpacity", 100))
            openMoreMenu()
        },
        "night": function(action) {
            const order = ["auto", "on", "off"]
            appModel.setSetting("night", order[(order.indexOf(appModel.setting("night", "auto")) + 1) % 3])
            openMoreMenu()
        },
        "resume-radio": function(action) {
            appModel.setSetting("resumeRadio", !appModel.setting("resumeRadio", false))
            openMoreMenu()
        },
        "radio-idle": function(action) {
            const opts = [1, 2, 5, 10, 0]
            const cur = appModel.setting("radioIdleMin", 1)
            appModel.setSetting("radioIdleMin", opts[(opts.indexOf(cur) + 1) % opts.length])
            radioPlayer.idleMs = Math.max(0, appModel.setting("radioIdleMin", 1)) * 60000
            if (radioPlayer.visible) radioPlayer.wake()
            openMoreMenu()
        },
        "auto-collapse": function(action) {
            appModel.setSetting("autoCollapse", !appModel.setting("autoCollapse", true))
            openMoreMenu()
        },
        "section-up": function(action) {
            root.moveSection(root.editModel, action === "section-up" ? -1 : 1)
        },
        "section-down": function(action) {
            root.moveSection(root.editModel, action === "section-up" ? -1 : 1)
        },
        "sleep-menu": function(action) {
            openSleepMenu(root.currentSection ? root.currentSection.grid : quickRow)
        },
        "loudness": function(action) {
            playback.loudness = !playback.loudness
            openMoreMenu()
        },
        "sub-size": function(action) { nextSub("size", playback.subSize) },
        "sub-color": function(action) { nextSub("color", playback.subColor) },
        "sub-background": function(action) { nextSub("background", playback.subBackground) },
        "sub-dutch": function(action) {
            playback.dutchSubtitles = !playback.dutchSubtitles
            openMoreMenu()
        },
        "sub-mute": function(action) {
            playback.muteSubtitles = !playback.muteSubtitles
            openMoreMenu()
        },
        "sub-find": function(action) {
            // Zonder sleutel werkt het niet: dan meteen naar het invullen
            if (subtitleFinder.enabled && apiKeys.openSubtitlesKey === "") {
                root.showToast(qsTr("Vul eenmalig een gratis sleutel van OpenSubtitles in"), 6000)
                keysOverlay.open(root.menuFocus())
                return
            }
            subtitleFinder.enabled = !subtitleFinder.enabled
            openMoreMenu()
        },
        "ad-skip": function(action) {
            const order = ["button", "auto", "off"]
            adSkip.mode = order[(order.indexOf(adSkip.mode) + 1) % 3]
            openMoreMenu()
        },
        "speed-recording": function(action) { openSpeedMenu("recording") },
        "speed-podcast": function(action) { openSpeedMenu("podcast") },
        "tip-dislike": function(action) {
            const it = recommended.itemAt(root.editRow)
            if (it.library || it.vod) ratings.rate(it.library || it.vod, -1)
            root.showToast(qsTr("Je ziet hier minder van bij Aanbevolen"), 4000)
        },
        "personalize-menu": function(action) {
            openSettings("")
        },
        "keys": function(action) {
            keysOverlay.open(root.menuFocus())
        },
        "help-open": function(action) {
            helpOverlay.open(root.menuFocus())
        },
        "living": function(action) { openLivingMenu() },
        "living-video": function(action) { livingVideoDialog.open() },
        "living-pixabay": function(action) {
            if (apiKeys.pixabayKey === "") {
                keysOverlay.open(root.menuFocus(), "pixabay")
                root.showToast(qsTr("Voor Pixabay heb je een eigen gratis sleutel nodig"), 6000)
            } else {
                root.openPicker("living", qsTr("Gratis video van Pixabay"), root.menuFocus(), "natuur")
            }
        },
        "cast": function(action) {
            menu.open(qsTr("Casten vanaf je telefoon"), [
                { label: castReceiver.enabled ? qsTr("Uitzetten") : qsTr("Aanzetten"), action: "cast-toggle" },
                { label: qsTr("Terug"), action: "grp:" + settingsGroup }
            ], root.menuFocus(), castReceiver.enabled
                ? qsTr("Kies in de app op je telefoon het cast-teken en dan %1. Werkt met apps die DLNA kennen, zoals BubbleUPnP en Web Video Caster. Netflix en YouTube gebruiken Chromecast en werken hier niet mee.").arg(castReceiver.name)
                : qsTr("Stuur films, muziek en foto's van je telefoon naar dit scherm. Iedereen op je eigen wifi kan dan iets afspelen."))
        },
        "cast-toggle": function(action) {
            castReceiver.enabled = !castReceiver.enabled
            handleMenuAction("cast")
        },
        "music-folder-add": function(action) { musicFolderDialog.open() },
        "music-scan": function(action) { music.scan() },
        "mouse-mode": function(action) {
            homeBridge.mouseEnabled = !homeBridge.mouseEnabled
            systemTools.setGlobalSetting("mouseMode", homeBridge.mouseEnabled)
            openMoreMenu()
        },
        "private": function(action) {
            togglePrivate()
            openMoreMenu()
        },
        "private-off": function(action) { if (playback.privateViewing) togglePrivate() },
        "esc-mode": function(action) {
            const cur = systemTools.globalSetting("escMode", "hold")
            menu.open(qsTr("Terug naar de startpagina met Esc"), [
                { label: (cur === "hold" ? "✓  " : "      ") + qsTr("Esc vasthouden (standaard)"), action: "esc-set:hold" },
                { label: (cur === "double" ? "✓  " : "      ") + qsTr("Esc twee keer snel indrukken"), action: "esc-set:double" },
                { label: (cur === "direct" ? "✓  " : "      ") + qsTr("Esc direct (sluit de app meteen)"), action: "esc-set:direct" },
                { label: qsTr("Terug"), action: "grp:" + settingsGroup }
            ], root.menuFocus(), qsTr("Geldt voor apps en websites die Mirasono opent. Bij 'direct' verlaat Esc ook geen volledig scherm meer in de app zelf."))
        },
        "windows": function(action) {
            menu.open(qsTr("Windows-instellingen"), [
                { label: qsTr("Wifi"), action: "uri:ms-settings:network-wifi" },
                { label: qsTr("Bluetooth (koptelefoon, controller, afstandsbediening)"), action: "uri:ms-settings:bluetooth" },
                { label: qsTr("Beeldscherm"), action: "uri:ms-settings:display" },
                { label: qsTr("Geluid"), action: "uri:ms-settings:sound" },
                { label: qsTr("Alle instellingen"), action: "uri:ms-settings:" },
                { label: qsTr("Sluiten"), action: "" }
            ], root.menuFocus())
        },
        "more": function(action) {
            openMoreMenu()
        },
        "parental": function(action) {
            openParentalMenu()
        },
        "parental-set": function(action) {
            askNewPin()
        },
        "parental-change": function(action) {
            withPin(qsTr("Pincode wijzigen"), () => Qt.callLater(askNewPin))
        },
        "parental-off": function(action) {
            withPin(qsTr("Kinderslot uitzetten"), (pin) => { parental.disable(pin); root.showToast(qsTr("Kinderslot staat uit")) })
        },
        "parental-lock-now": function(action) {
            parental.lockNow()
            root.showToast(qsTr("Vergrendeld"))
        },
        "parental-lock-tile": function(action) {
            parental.setLocked(root.editModel.pathAt(root.editRow), true)
            root.showToast("🔒 " + root.editModel.nameAt(root.editRow) + qsTr(" vraagt nu om de pincode"))
        },
        "parental-unlock-tile": function(action) {
            const m = root.editModel, r = root.editRow
            withPin(qsTr("Kinderslot van %1 halen").arg(m.nameAt(r)), () => { parental.setLocked(m.pathAt(r), false); root.showToast(m.nameAt(r) + qsTr(" is niet meer vergrendeld")) })
        },
        "weather-week": function(action) { weatherOverlay.open(root.menuFocus()) },
        "weather-settings": function(action) { handleMenuAction("weather") },
        "weather": function(action) {
            menu.open(qsTr("Weer"), (weather.available ? [{ label: qsTr("Weer deze week"), action: "weather-week" }] : []).concat([
                { label: qsTr("Plaats kiezen…"), action: "weather-place" },
                { label: weather.enabled ? qsTr("Weer niet tonen") : qsTr("Weer tonen"), action: "weather-toggle" },
                { label: qsTr("Sluiten"), action: "" }
            ]), root.menuFocus(), weather.available ? weather.place + ": " + weather.summary + " (Open-Meteo)" : qsTr("Het weer staat naast de klok (Open-Meteo)."))
        },
        "weather-place": function(action) {
            root.openPicker("place", qsTr("Plaats voor het weer"), root.menuFocus())
        },
        "weather-toggle": function(action) {
            weather.enabled = !weather.enabled
            handleMenuAction("weather")
        },
        "cleanup-settings": function(action) {
            openCleanupMenu()
        },
        "cleanup-days": function(action) {
            menu.open(qsTr("Opnames bewaren"), [0, 7, 14, 30, 60, 90].map(d => ({ label: d === 0 ? qsTr("Altijd") : d + qsTr(" dagen"), action: "cleanup-days-" + d })), root.menuFocus())
        },
        "cleanup-space": function(action) {
            menu.open(qsTr("Ruimte vrijhouden op de schijf"), [0, 5, 10, 25, 50].map(g => ({ label: g === 0 ? qsTr("Uit") : g + qsTr(" GB"), action: "cleanup-space-" + g })), quickRow,
                      qsTr("Is de schijf voller, dan stelt Mirasono voor de oudste opnames te wissen."))
        },
        "cleanup-now": function(action) {
            askCleanup(true)
        },
        "cleanup-confirm": function(action) {
            const n = recorder.cleanup(cleanupPaths)
            root.showToast(n === 1 ? qsTr("1 opname gewist") : n + qsTr(" opnames gewist"))
        },
        "cec": function(action) {
            openCecMenu()
        },
        "cec-install": function(action) {
            cec.install()
            root.showToast(qsTr("libCEC wordt opgehaald…"), 5000)
        },
        // --- 4.25 ---
        "watch-devices": function(action) {
            remote.watchEnabled = !remote.watchEnabled
            if (remote.watchEnabled) {
                // Zelfde adres en code als de afstandsbediening: die hoort dan ook aan te staan
                if (!remote.enabled) remote.enabled = true
                remoteOverlay.open(root.menuFocus())
            } else {
                openMoreMenu()
            }
        },
        "info-seconds": function(action) {
            menu.open(qsTr("Hoe lang blijft de infobalk staan?"),
                      [2, 3, 5, 8, 10, 15, 30].map(s => ({ label: (s === infoSeconds ? "✓  " : "") + s + qsTr(" seconden"), action: "info-s:" + s })),
                      root.menuFocus(), qsTr("De balk met zender en programma, bij live tv en terugkijken."))
        },
        "direct": function(action) { openDirectMenu(0) },
        "direct-back": function(action) { openMoreMenu() },
        "live-buffer": function(action) {
            const now = playback.liveBuffer ? playback.liveBufferSeconds : 0
            menu.open(qsTr("Buffer tegen haperen bij live tv"),
                      [0, 3, 6, 10].map(s => ({ label: (s === now ? "✓  " : "") + (s === 0 ? qsTr("Uit") : s + qsTr(" seconden") + (s === 3 ? qsTr(" (standaard)") : "")), action: "live-buf:" + s })),
                      root.menuFocus(), qsTr("Hapert het beeld nog, kies dan een grotere buffer. Een zender start dan later en je loopt verder achter op live. Geldt vanaf de volgende zender."))
        },
        "reserve": function(action) {
            appModel.setSetting("reserveChannel", reserveOn ? "off" : "on")
            openMoreMenu()
        },
        "margin-before": function(action) { openMarginMenu(true) },
        "margin-after": function(action) { openMarginMenu(false) },
        "series-list": function(action) { openSeriesMenu() },
        "recommend": function(action) {
            iptv.recommendEnabled = !iptv.recommendEnabled
            openMoreMenu()
        },
        "history-clear": function(action) {
            menu.open(qsTr("Kijkgeschiedenis wissen?"), [
                { label: qsTr("Ja, wissen"), action: "history-clear-yes" },
                { label: qsTr("Annuleren"), action: "grp:" + settingsGroup }
            ], root.menuFocus(), qsTr("Mirasono onthoudt alleen op deze pc welke zenders en programma's je kijkt, voor de rij Aanbevolen op tv."))
        },
        "history-clear-yes": function(action) {
            iptv.clearHistory()
            root.showToast(qsTr("Kijkgeschiedenis gewist"))
        },
        "tile-open": function(action) { root.launch(root.editModel, root.editRow) },
        "move-menu": function(action) {
            menu.open(qsTr("Verplaatsen"), root.moveEntries(root.editModel, root.arrangeRow).concat([{ label: qsTr("Terug"), action: "" }]),
                      root.menuFocus(), root.editModel.nameAt(root.editRow))
        },
        "tip-open": function(action) { root.launch(recommended, root.editRow) },
        "tip-begin": function(action) {
            const it = recommended.itemAt(root.editRow)
            root.watchChannel(it.url, root.menuFocus(), it)
        },
        "tip-record": function(action) {
            const it = recommended.itemAt(root.editRow)
            recorder.toggleSchedule(it.channel, it.url, it.title, it.startSecs, it.stopSecs)
            root.showToast((recorder.isScheduled(it.url, it.startSecs) ? qsTr("● Wordt opgenomen: ") : qsTr("Opname geannuleerd: ")) + it.title)
        },
        "tip-watchlist": function(action) {
            const it = recommended.itemAt(root.editRow)
            root.toggleWatchProgramme(it.title, it.channel, it.url, it.logo)
        },
        "watch-open": function(action) { root.launch(watchlist, root.editRow) },
        "watch-begin": function(action) {
            const it = watchlist.itemAt(root.editRow)
            root.watchChannel(it.url, root.menuFocus(), it)
        },
        "watch-record": function(action) {
            const it = watchlist.itemAt(root.editRow)
            recorder.toggleSchedule(it.channel, it.url, it.title, it.startSecs, it.stopSecs)
            root.showToast((recorder.isScheduled(it.url, it.startSecs) ? qsTr("● Wordt opgenomen: ") : qsTr("Opname geannuleerd: ")) + it.title)
        },
        "watch-remove": function(action) {
            const name = watchlist.nameAt(root.editRow)
            watchlist.remove(root.editRow)
            root.showToast(root.watchText(false, name))
        },
        "intro-skip": function(action) {
            menu.open(qsTr("Intro overslaan bij series"), [
                { id: "button", label: qsTr("Knop laten zien (OK of A slaat over)") },
                { id: "auto", label: qsTr("Automatisch overslaan") },
                { id: "off", label: qsTr("Uit") }
            ].map(m => ({ label: (m.id === introSkip.mode ? "✓  " : "") + m.label, action: "intro-m:" + m.id })),
            root.menuFocus(), qsTr("Voor series in Films & Series. Mirasono vergelijkt het geluid van de afleveringen in de map; de eerste keer duurt dat even."))
        },
        "cec-start": function(action) {
            cec.start()
        },
        "update-check": function(action) {
            updater.check(true)
            root.showToast(qsTr("Zoeken naar een nieuwe versie…"))
        },
        "update-install": function(action) {
            updater.install()
        },
        "rollback": function(action) {
            // 4.23: lijst met eerdere versies ophalen, daarna het keuzemenu (zie onOlderVersionsChanged)
            root.showToast(qsTr("Eerdere versies ophalen…"), 4000)
            updater.loadOlderVersions()
        },
        "update-later": function(action) {
            updater.dismiss()
        },
        "radio-add": function(action) {
            root.openRadioSearch()
        },
        "radio-remove": function(action) {
            const name = radio.nameAt(root.editRow)
            if (radioPlayer.row === root.editRow) radioPlayer.stopPlayback()
            radio.remove(root.editRow)
            root.offerUndo(radio, name)
        },
        "quit": function(action) {
            Qt.quit()
        },
        "resume-play": function(action) {
            root.launch(resume, root.editRow)
        },
        "radio-play": function(action) {
            root.launch(radio, root.editRow)
        },
        "resume-remove": function(action) {
            resume.remove(root.editRow)
        },
        "icon": function(action) {
            imageDialog.purpose = "icon"
            imageDialog.title = qsTr("Pictogram kiezen voor ") + root.editModel.nameAt(root.editRow)
            imageDialog.open()
        },
        "icon-reset": function(action) {
            root.editModel.clearCustomIcon(root.editRow)
        },
        "font-scale": function(action) {
            appModel.fontScale = appModel.fontScale > 1 ? 1.0 : 1.25
            openMoreMenu()
        },
        "welcome": function(action) {
            welcomeOverlay.open(root.menuFocus())
        },
        "toggle-hero": function(action) {
            appModel.showHero = !appModel.showHero
            openMoreMenu()
        },
        "hide": function(action) {
            const model = root.editModel, name = model.nameAt(root.editRow)
            model.hide(root.editRow)
            root.offerUndo(model, name)
        },
        "add": function(action) {
            addOverlay.open(root.menuFocus())
        },
        "background": function(action) {
            imageDialog.purpose = "background"
            imageDialog.title = qsTr("Achtergrond kiezen")
            imageDialog.open()
        },
        "background-reset": function(action) {
            appModel.clearBackground()
        },
        "unhide": function(action) {
            radio.restoreHidden()
            appModel.restoreHidden()
            for (const m of root.webModels) {
                m.restoreHidden()
            }
            root.showToast(qsTr("Alle tegels staan weer op de startpagina"))
        }
        ,
        // --- 4.24 ---
        "live-preview": function(action) {
            appModel.setSetting("livePreview", !appModel.setting("livePreview", true))
            openMoreMenu()
        },
        "match-rate": function(action) {
            const on = !displayMode.enabled()
            systemTools.setGlobalSetting("matchRate", on)
            if (!on) displayMode.restore()
            root.showToast(on ? qsTr("Het scherm past zich voortaan aan de video aan (bv. 50 Hz bij Nederlandse tv)") : qsTr("Beeldfrequentie blijft zoals in Windows ingesteld"), 5000)
            openMoreMenu()
        },
        "recording-play": function(action) {
            root.launch(recordings, root.editRow)
        },
        "recording-watched": function(action) {
            recordings.setWatched(root.editRow, !recordings.watchedAt(root.editRow))
        },
        "recording-remove": function(action) {
            const name = recordings.nameAt(root.editRow)
            menu.open(qsTr("Opname wissen?"), [
                { label: qsTr("Wissen"), action: "recording-remove-yes" },
                { label: qsTr("Annuleren"), action: "" }
            ], root.menuFocus(), name)
        },
        "recording-remove-yes": function(action) {
            const name = recordings.nameAt(root.editRow)
            root.showToast(recordings.remove(root.editRow) ? qsTr("%1 gewist").arg(name) : qsTr("Wissen lukte niet (wordt de opname nog gemaakt?)"), 4000)
        },
        "wake-menu": function(action) {
            openWakeMenu()
        },
        "wake-toggle": function(action) {
            appModel.setSetting("wakeEnabled", !wakeRadio.enabled)
            Qt.callLater(() => { wakeRadio.plan(); openWakeMenu() })
        },
        "wake-time": function(action) {
            const hours = []
            for (let h = 4; h <= 12; ++h) hours.push({ label: (Math.floor(wakeRadio.minutes / 60) === h ? "✓  " : "      ") + String(h).padStart(2, "0") + qsTr(" uur"), action: "wake-hour:" + h })
            hours.push({ label: qsTr("Terug"), action: "wake-menu" })
            menu.open(qsTr("Wekradio: uur"), hours, root.menuFocus())
        },
        "wake-days": function(action) {
            const order = ["weekdays", "all", "weekend"]
            appModel.setSetting("wakeDays", order[(order.indexOf(wakeRadio.days) + 1) % order.length])
            Qt.callLater(() => { wakeRadio.plan(); openWakeMenu() })
        },
        "wake-station": function(action) {
            const list = []
            for (let r = 0; r < radio.count; ++r) {
                if (!radio.isStation(r)) continue
                const n = radio.nameAt(r)
                list.push({ label: (n === wakeRadio.stationName() ? "✓  " : "      ") + n, action: "wake-station-set:" + n })
            }
            list.push({ label: qsTr("Terug"), action: "wake-menu" })
            menu.open(qsTr("Wekradio: zender"), list, root.menuFocus())
        },
        "wake-test": function(action) {
            wakeRadio.fire()
        }
    })
    function openWakeMenu() {
        menu.open(qsTr("Wekradio"), [
            { label: qsTr("Wekradio: ") + onOff(wakeRadio.enabled), action: "wake-toggle" },
            { label: qsTr("Tijd: ") + wakeRadio.timeText(wakeRadio.minutes), action: "wake-time" },
            { label: qsTr("Dagen: ") + wakeRadio.daysText(wakeRadio.days), action: "wake-days" },
            { label: qsTr("Zender: ") + (wakeRadio.stationName() || "—"), action: "wake-station" },
            { label: qsTr("Nu proberen"), action: "wake-test" },
            { label: qsTr("Terug"), action: "grp:" + settingsGroup }
        ], root.menuFocus(), wakeRadio.enabled
            ? qsTr("Volgende keer: %1. Laat Mirasono aan staan; de pc mag in slaapstand (Windows: Energiebeheer → Wektimers toestaan).").arg(wakeRadio.nextText())
            : qsTr("Mirasono zet op de gekozen tijd de radio aan, eerst zacht en daarna harder."))
    }
    readonly property var menuPrefixActions: [
        ["parental-time-set:", function(action) {
            const minutes = parseInt(action.substring(18))
            if (parental.setOpenMinutes(minutes, openTimePin)) root.showToast(qsTr("Na de pincode blijft alles %1 open").arg(openTimeLabel(minutes)), 4000)
            openTimePin = ""
            openParentalMenu()
        }],
        ["backup-safe-file:", function(action) { askRestore(action.substring(17)) }],
        ["night-v:", function(action) {
            systemTools.setGlobalSetting("nightVolume", parseInt(action.substring(8)))
            root.updateNight()
            openMoreMenu()
        }],
        ["live-set:", function(action) {
            const name = action.slice(9)
            webVideo.setLive(name, !webVideo.liveOn(name))
            openLiveMenu(webVideo.liveServices().findIndex(s => s.name === name))
        }],
        ["backup-auto-ask:", function(action) {
            const f = action.substring(16)
            menu.open(qsTr("Back-up terugzetten?"), [
                { label: qsTr("Terugzetten en opnieuw starten"), action: "backup-auto-yes:" + f },
                { label: qsTr("Annuleren"), action: "backup-auto-list" }
            ], root.menuFocus(), qsTr("De huidige instellingen worden vervangen door ") + autoBackupDate(f) + ".")
        }],
        ["backup-auto-yes:", function(action) {
            if (!systemTools.restoreAutoBackup(action.substring(16))) root.showToast(qsTr("Dit bestand is geen geldige back-up"), 5000)
        }],
        ["direct-set:", function(action) {
            const name = action.slice(11)
            toggleDirect(name)
            openDirectMenu(webVideo.directServices().findIndex(s => s.name === name))
        }],
        ["direct-tile:", function(action) { toggleDirect(action.slice(12)) }],
        ["speed-set:", function(action) {
            const [, kind, speed] = action.split(":")
            if (kind === "podcast") playback.podcastSpeed = Number(speed); else playback.recordingSpeed = Number(speed)
            root.showToast((kind === "podcast" ? qsTr("Podcasts spelen voortaan op %1") : qsTr("Opnames spelen voortaan op %1")).arg(playback.speedText(Number(speed))), 4000)
        }],
        ["podcast-remove:", function(action) {
            const row = parseInt(action.substring(15))
            const name = podcasts.nameAt(row)
            podcastScreen.close()
            podcasts.remove(row)
            root.showToast(qsTr("%1 verwijderd").arg(name))
        }],
        ["wake-hour:", function(action) {
            const h = parseInt(action.substring(10))
            menu.open(qsTr("Wekradio: minuten"), [0, 15, 30, 45].map(m => ({
                label: String(h).padStart(2, "0") + ":" + String(m).padStart(2, "0"), action: "wake-set:" + (h * 60 + m) }))
                .concat([{ label: qsTr("Terug"), action: "wake-time" }]), root.menuFocus())
        }],
        ["wake-set:", function(action) {
            appModel.setSetting("wakeTime", parseInt(action.substring(9)))
            if (!wakeRadio.enabled) appModel.setSetting("wakeEnabled", true)
            Qt.callLater(() => { wakeRadio.plan(); openWakeMenu() })
        }],
        ["wake-station-set:", function(action) {
            appModel.setSetting("wakeStation", action.substring(17))
            Qt.callLater(() => { wakeRadio.plan(); openWakeMenu() })
        }],
        ["skin-set:", function(action) {
            const was = root.skinName, next = action.substring(9)
            const layout = root.layoutName
            root.currentSection = null       // de rijen worden opnieuw gemaakt
            root.skinName = next
            appModel.setSetting("skin", next)
            // De thema's zijn gemaakt voor tabbladen; terug naar Standaard geeft je oude indeling terug
            if (was === "standaard") {
                appModel.setSetting("layoutBefore", layout)
                root.layoutName = "tabs"
            } else if (next === "standaard") {
                root.layoutName = appModel.setting("layoutBefore", layout)
            } else {
                root.layoutName = layout
            }
            appModel.setSetting("layout", root.layoutName)
            root.tab = 0
            page.contentY = 0
            Qt.callLater(() => root.focusSection(0, 0, false))
            root.showToast(qsTr("Thema: ") + root.skinLabel())
        }],
        ["profile-switch:", function(action) {
            const id = action.substring(15)
            if (profiles.kids && parental.enabled) {
                withPin(qsTr("Ander profiel kiezen"), () => profiles.switchTo(id))
            } else {
                profiles.switchTo(id)
            }
        }],
        ["profile-remove:", function(action) {
            const pid = action.substring(15)
            const pname = profiles.nameOf(pid)
            profiles.remove(pid)
            root.showToast(qsTr("Profiel %1 verwijderd").arg(pname))
        }],
        ["language-set:", function(action) {
            systemTools.setGlobalSetting("language", action.substring(13))
            console.info("Language set", action.substring(13))
            systemTools.restart()
        }],
        ["audio-set:", function(action) {
            const ok = systemTools.setAudioOutput(action.substring(10))
            root.showToast(ok ? qsTr("🔊 Geluid via ") + systemTools.audioOutputName() : qsTr("Wisselen lukte niet; kies het in Windows-instellingen → Geluid"), 4000)
        }],
        ["kids-limit-", function(action) {
            parental.setKidsMinutes(parseInt(action.substring(11)))
            kidsTimer.check()
            root.showToast(qsTr("Kijktijd: ") + kidsLimitLabel())
        }],
        ["backup-restore:", function(action) {
            const f = action.substring(15)
            menu.open(qsTr("Back-up terugzetten?"), [
                { label: qsTr("Terugzetten en opnieuw starten"), action: "backup-restore-yes:" + f },
                { label: qsTr("Annuleren"), action: "" }
            ], root.menuFocus(), qsTr("De huidige instellingen worden vervangen door ") + f + ".")
        }],
        ["backup-restore-yes:", function(action) {
            if (!systemTools.restoreBackup(action.substring(19))) root.showToast(qsTr("Dit bestand is geen geldige back-up"), 5000)
        }],
        ["music-folder-remove:", function(action) { music.removeFolder(action.substring(20)) }],
        ["living-set:", function(action) {
            root.setLiving(action.substring(11))
            openLivingMenu()
        }],
        ["grp:", function(action) {
            openSettings(action.substring(4))
        }],
        ["esc-set:", function(action) {
            const mode = action.substring(8)
            systemTools.setGlobalSetting("escMode", mode)
            homeBridge.setEscMode(mode)
            root.showToast(qsTr("Esc: ") + escModeLabel())
            openMoreMenu()
        }],
        ["uri:", function(action) {
            appModel.openUri(action.substring(4))
        }],
        ["margin-b:", function(action) {
            recorder.marginBefore = parseInt(action.substring(9))
            openMoreMenu()
        }],
        ["live-buf:", function(action) {
            const seconds = parseInt(action.substring(9))
            playback.liveBuffer = seconds > 0
            if (seconds > 0) playback.liveBufferSeconds = seconds
            openMoreMenu()
        }],
        ["info-s:", function(action) {
            appModel.setSetting("infoSeconds", parseInt(action.substring(7)))
            openMoreMenu()
        }],
        ["intro-m:", function(action) {
            introSkip.mode = action.substring(8)
            openMoreMenu()
        }],
        ["margin-a:", function(action) {
            recorder.marginAfter = parseInt(action.substring(9))
            openMoreMenu()
        }],
        ["series-ask:", function(action) {
            const r = iptv.seriesRules[parseInt(action.substring(11))]
            if (!r) return
            menu.open(r.title, [
                { label: qsTr("Niet meer opnemen"), action: "series-stop:" + action.substring(11) },
                { label: qsTr("Terug"), action: "series-list" }
            ], root.menuFocus(), r.channel)
        }],
        ["series-stop:", function(action) {
            const r = iptv.seriesRules[parseInt(action.substring(12))]
            if (r) iptv.toggleSeries(r.channel, r.url, r.title)
            openSeriesMenu()
        }],
        ["cleanup-days-", function(action) {
            recorder.keepDays = parseInt(action.substring(13))
            openCleanupMenu()
        }],
        ["cleanup-space-", function(action) {
            recorder.minFreeGb = parseInt(action.substring(14))
            openCleanupMenu()
        }],
        ["rollback-ask:", function(action) {
            const v = action.substring(13)
            menu.open(qsTr("Terug naar Mirasono %1?").arg(v), [
                { label: qsTr("Ja, versie %1 installeren").arg(v), action: "rollback-go:" + v },
                { label: qsTr("Annuleren"), action: "" }
            ], root.menuFocus(), qsTr("Je hebt nu %1. Windows vraagt om toestemming; daarna start Mirasono opnieuw. Je instellingen blijven bewaard. Automatisch bijwerken wacht tot er een versie ná %2 is; met \"Zoeken naar een nieuwe versie\" haal je de nieuwste meteen terug.").arg(updater.current).arg(updater.latest !== "" ? updater.latest : updater.current))
        }],
        ["rollback-go:", function(action) {
            const v = action.substring(12)
            if (!updater.installVersion(v)) root.showToast(qsTr("Terugzetten lukte niet. Probeer het later nog eens."), 5000)
        }],
        ["sleep-", function(action) {
            sleepTimer.set(parseInt(action.substring(6)))
        }],
        ["move-", function(action) {
            const dir = action.substring(5)
            const section = root.sectionFor(root.editModel)
            const grid = section ? section.grid : quickRow
            placesPicker.open(root.editModel.nameAt(root.editRow) + ": " + root.moveLabels[dir].toLowerCase(),
                              dir === "up" || dir === "down" ? "rijen" : "plaatsen",
                              root.moveLimit(root.editModel, root.editRow, dir), grid)
            placesPicker.model = root.editModel
            placesPicker.row = root.editRow
            placesPicker.direction = dir
        }]
    ]
    function handleMenuAction(action) {
        const fn = menuActions[action]
        if (fn) {
            fn(action)
            return
        }
        for (const entry of menuPrefixActions) {
            if (action.startsWith(entry[0])) {
                entry[1](action)
                return
            }
        }
        if (action !== "") console.info("Menu action unknown", action)
    }
}
