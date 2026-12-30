# Architectuur van Kijkluister

Windows-app in Qt 6.8 (Qt Quick/QML + C++), SDL3 voor gamepads, Inno Setup voor de installer.

## Opbouw
- `src/main.cpp`: start de app, maakt alle modellen aan en geeft ze als context-eigenschap aan QML (`appModel`, `iptv`, `recorder`, `library`, `parental`, `apiKeys`, `streamRelay`, `homeBridge`, ...).
- `qml/Main.qml`: startpagina (klassiek en tabbladen-layout), zoeken, toasts en de bedrading.
- `qml/SettingsMenus.qml` (4.23): alle menu's (`openSettings`, `handleMenuAction`); aanroepen via `settingsMenus.…`. Sinds 4.24 is `handleMenuAction` een tabel: `menuActions` (exacte naam → functie) en `menuPrefixActions` (voorvoegsel zoals `skin-set:` → functie).
- `qml/HomeTabs.qml` (4.24): tabbladen-layout (tabbalk, groot vlak, klein live beeld op TV & Gids); in Main.qml `homeTabs`, met `root.tabList`/`root.liveButton` als alias.
- 4.24: `PodcastScreen` (afleveringen afspelen), `PhoneMedia` (foto/video van de telefoon), `WakeRadio` (wekradio, plant de wektimer).
- 4.25: `ZapBar` (zapbalk), terugkijken/888/sporen/menu in `IptvScreen` (`replayMode`, `startLive`, `openPlayerMenu`), dagen in `GuideGrid` en `EpgPanel`; `WeatherOverlay` (regen van Buienradar en weer voor een week); trailers via `MediaLibrary::findTrailer`.
- 4.31, menu's: `MenuOverlay` onthoudt het pad (`trail`) en de gekozen regel. Een actie die binnen 0,4 s weer een menu opent, komt een niveau dieper (of terug, als de titel al in het pad staat). Vanuit eigen code één stap terug: `menu.back()`, helemaal weg: `menu.close()`. Een menu bewaart zijn plek op titel, dus houd de titel van een menu vast.
- 4.31: `openSettings` vraagt zelf de pincode; open instellingen daarom altijd daarmee. Tegelmenu: `arrangeEntries`/`moveEntries` in Main.qml.
- 4.31: `LibraryScreen` toont met `combined` ook de titels van de tv-aanbieder (rijen `vod:<categorie>`); `VodScreen` ligt er dan onder voor één categorie of titel. Zonder eigen mappen, of in de klassieke stijl, is het `VodScreen` zoals voorheen.
- 4.31: `PlayerBar` (OK tijdens live tv) staat onder de infobalk van `IptvScreen`. Zelftest van dit alles: `menus`.
- `qml/SelfTests.qml`: de zelftests (`selfTest`).
- Waakhond (4.23, `main.cpp`): Kijkluister start zichzelf als tweede proces en start dat opnieuw na een crash (niet bij zelftests; `KIJKLUISTER_NO_WATCHDOG=1` zet hem uit). Meldingen in `watchdog.log`.
- Schermen: `IptvScreen` (live tv, speler, fout/retry), `GuideGrid`/`EpgPanel` (gids), `RecordPanel`, `LibraryScreen`/`LibrarySetup` (films en series), `RadioPlayer`, `FrameScreen` (schilderij), `KeysOverlay` (eigen sleutels), `MenuOverlay` (alle keuzemenu's).

## C++-modules (src/)
| Module | Taak |
|---|---|
| appmodel, radiomodel, resumemodel, usagemodel, nowtvmodel | tegels en rijen op de startpagina |
| iptvmodel | zenderlijsten (m3u, Xtream), gids (XMLTV), herinneringen, series |
| recorder, streamrelay | opnemen met ffmpeg; kijken via lokale doorgifte (VLC-User-Agent) |
| medialibrary, mpcplayer | films en series (TMDB/TVmaze), afspelen in MPC-HC |
| components | extra onderdelen ophalen (ffmpeg, libCEC) en gedeelde hulpjes `ffmpegPath()` / `freeUdpPort()` |
| apikeys, securestore | eigen sleutels; versleuteling met Windows DPAPI |
| parental, profiles | kinderslot (pincode, vergrendelde tegels, kijktijd) en profielen |
| homebridge, win32inputsystem, gamepadnavigator, cec | Home/Esc, toetsenbord en gamepad, tv-afstandsbediening |
| remoteserver | telefoon als afstandsbediening (http op het thuisnetwerk) |
| updater, systemtools, weather, artframe, photosearch | bijwerken, Windows-functies, weer, schilderij, foto's |
| timeshift (4.24) | live tv pauzeren: ffmpeg knipt de zender in stukjes van 2 s, een webserver op 127.0.0.1 geeft ze als live HLS vanaf de gekozen plek |
| displaymode (4.24) | beeldfrequentie aanpassen aan de video (ChangeDisplaySettingsEx, tijdelijk) en de wektimer voor de wekradio |
| recordingsmodel, podcastmodel (4.24) | rijen Opnames en Mijn podcasts; podcasts zoeken via Apple Podcasts, RSS lezen, verder luisteren |
| iptvcatchup (4.25) | terugkijken: adres uit het archief van de aanbieder (M3U catchup-kenmerken, Xtream timeshift), oude programma's in de gids bewaren |
| iptvrecommend, recommendmodel (4.25) | kijkgeschiedenis (alleen op deze pc, versleuteld, per profiel) en de rij Aanbevolen op tv |
| teletext, streamprobe (4.25) | 888: ffmpeg geeft beeld door naar de speler en teletekst aan `TeletextDecoder`; streamprobe vraagt ffmpeg wat er in een zender zit |
| nosteletext (4.25) | NOS Teletekst: pagina als JSON ophalen (`teletekst-data.nos.nl/json/<pagina>`), HTML en blokjes lezen en tekenen (`TeletextPage`); scherm in `TeletextScreen.qml`, testpagina's uit `scripts/testteletekst.py` |
| playback (4.26) | afspeelvoorkeuren: gelijk volume, uiterlijk van ondertitels, snelheden; zet ze ook in `mpc-hc64.ini` (alleen de eigen regels) |
| loudness (4.26) | QML-type `LoudnessMeter`: meet het geluid (`QAudioBufferOutput`) en geeft de versterking voor `AudioOutput.volume` |
| adskip (4.26) | reclameblokken in opnames: ffmpeg `blackdetect` + `silencedetect`, uitkomst in `adbreaks.json`; knop in `IntroButton.qml` |
| subtitlefinder (4.26) | ontbrekende Nederlandse ondertitels bij OpenSubtitles.com, met de eigen sleutel van de gebruiker |
| ratings (4.26) | duim omhoog/omlaag per profiel (`ratings*.json`, versleuteld); weegt mee in iptvrecommend en recommendmodel; sinds 4.32 ook voor titels van de tv-aanbieder (`Vod::bestFor`) |
| streamsearch (4.27) | alle films en series zoeken (TMDB), diensten in Nederland (JustWatch via TMDB), prijzen en directe links (Movie of the Night, eigen sleutel, een week bewaard in `streaming.json`), Netflix-nummer uit Wikidata; scherm in `StreamScreen.qml`, test met `scripts/teststreaming.py` |
| vod (4.27.1) | films en series van een Xtream-account of een `get.php`-link: lijsten (12 uur bewaard, versleuteld), details, verder kijken; genres uit een vaste lijst, herkend in de tekst van de aanbieder of de naam van de categorie (4.32); schermen `VodScreen.qml` en `VodPlayer.qml` |
| streamproxy (4.27.1) | geeft een film door op 127.0.0.1 (eigen thread, onraadbaar adres): voor aanbieders die de speler van Qt weigeren en voor MPC-HC, zodat inloggegevens niet in zijn geschiedenis komen |
| downloads (4.27.1) | films en afleveringen downloaden, één tegelijk, in een eigen thread; wacht tijdens kijken en opnemen, hervat met Range, weigert versleutelde bestanden; lijst in `downloads.json` |
| iptvreserve (4.27.1) | dezelfde zender op een ander adres zoeken als er een uitvalt |
| streamoptions (4.27.1) | `#EXTVLCOPT`, `#KODIPROP`, `#EXTHTTP` en `adres\|kop=waarde`; alles wat ffmpeg start vraagt hier de koppen op |
| iptvmanage (4.27.1) | zenderbeheer: categorieën verbergen en sorteren, dode en uitgezette zenders, beeldkwaliteit, zelf een gids koppelen; schermen `CategoryPanel.qml`, `ChannelTestPanel.qml`, `GuidePicker.qml` |
| channeltest (4.27.1) | opent zenders kort met ffmpeg: één tegelijk per aanbieder, wacht tijdens kijken en opnemen, dood pas na twee keer mislukken en als de aanbieder verder wel antwoordt |
| iptvedit (4.27.1) | eigen naam, categorie, logo en volgorde, los van de lijst van de aanbieder bewaard; `ChannelEditor.qml`, `LogoPicker.qml` |
| tempo (4.26) | podcast op andere snelheid: ffmpeg `atempo` via een adres op 127.0.0.1 |
| devicestream (4.25) | zender als HLS voor telefoon of andere pc; `remoteserver` geeft pagina `/tv` (assets/web/tv.html, hls.js), `/api/…`, `/s/<sessie>/…` en opnames `/rec/…` door |
| watchlistmodel (4.25) | Kijklijst per profiel (versleuteld); zoekt met `IptvModel::airings` de beste uitzending van een bewaard programma |
| introskip (4.25) | intro van een serie vinden (hoofdstukken, anders geluid van twee afleveringen vergelijken met chromaprint) en overslaan; `mpcplayer` praat met MPC-HC via `/slave` en WM_COPYDATA, knop in `IntroButton.qml` |

## Gegevens
Alles in `%LOCALAPPDATA%\Mirasono` (tot 4.37 `Kijkluister`; de app verhuist die map zelf en laat een verborgen koppeling achter, `relocate.cpp`): `settings.ini` (gevoelige waarden als `_dpapi`, versleuteld voor dit Windows-account), `kijkluister.log`, `images\`, opnames in de gekozen map.
Taal: Nederlands is de bron (`qsTr`); Engels via `i18n/kijkluister_en.ts/.qm` en `i18n/tools/en_dict.py`.

## Release en test
1. Commit op `main`, daarna `git push origin main:refs/heads/release/X.Y.Z`; het versienummer komt uit de branchnaam.
2. `.github/workflows/windows-installer.yml` bouwt, draait de rooktest (elke `BIGSCREEN_SELFTEST`-modus start de app en zoekt een logregel uit `$checks`) en publiceert pas als alles groen is.
3. Testsleutels (alleen voor de rooktest): `BIGSCREEN_TEST_UNSPLASH`, `BIGSCREEN_TEST_TMDB` uit GitHub-geheimen. Het programma zelf bevat geen sleutels.
4. Releasenotes: `releasenotes.json` (nieuwste bovenaan, `notes` en `notes_en`).
5. Handtekening: de workflow ondertekent elke installer met geheim `UPDATE_SIGNING_KEY` (RSA-3072) tot `<installer>.sig`, verplicht op `release/*`. `kijkluister-update.ps1` en de updater in de app (vanaf 4.23.1) installeren niets zonder geldige `.sig`. Publieke sleutel: `installer/update-signing-public.pem` (staat ook in `updater.cpp` en `kijkluister-update.ps1`). Nieuwe sleutel = alle drie aanpassen; oude installaties moeten dan één keer met de hand bijgewerkt worden.

## Bekende ruwe randen (opruimlijst)
- `iptvmodel.cpp` (ca. 1450 regels) kan splitsen in bronnen, gids en herinneringen.
- Zelftestcode staat tussen de gewone code (`Main.qml`, `IptvScreen.qml`).
Dit gaat stap voor stap, met na elke stap alle rooktests.
