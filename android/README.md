# kijkluister-andro

Kijkluister voor Android TV en Google TV: een startscherm (launcher) met Nederlandse tv, radio en teletekst. Staat los van
de Windows-versie in de rest van deze repo.

Gebouwd op [hometv-launcher](https://github.com/rebeccamcfadden/hometv-launcher) (MIT, commit 391339d9; zie
`LICENSE-HOMETV-MIT.txt`). De eigen onderdelen beginnen met `Kl` en vallen net als de rest van Kijkluister onder
GPL-2.0-or-later.

## Wat zit erin

- **Live tv**: 17 regionale zenders, gratis Nederlandse zenders (iptv-org) en je eigen IPTV-lijst (M3U of Xtream-inlog).
  Met tv-gids, favorieten, kanaalnummers en zappen.
- **Radio**: 44 Nederlandse zenders, speelt door terwijl je bladert.
- **NOS Teletekst**, ook met cijfer- en kleurtoetsen.
- **Eigen video's** van de tv, een usb-stick of -schijf; gaat verder waar je was.
- **Films, Series en Zoeken** met Nederlandse diensten (NPO Start, NLZIET, Videoland, Pathé Thuis…). Hiervoor is een eigen
  gratis TMDB-sleutel nodig, die je met je telefoon invoert.
- Alles van hometv-launcher: apps op Home, ingangen, weer, thema's, schermbeveiliging en je telefoon als afstandsbediening.

## Installeren

Android 8 of nieuwer. Zet op de tv *Onbekende apps installeren* aan voor de app waarmee je de APK opent (bijvoorbeeld
Downloader of Send files to TV), of gebruik adb:

```
adb connect <ip van de tv>
adb install -r kijkluister-andro.apk
```

Kies daarna bij **Kijkluister-instellingen › Standaard startscherm** of Kijkluister je startscherm wordt.

## Eigen IPTV-lijst

**Kijkluister-instellingen › Live tv**, scan de QR-code met je telefoon en vul het adres of de inlog van je aanbieder in. De
gegevens blijven op de tv.

## Afstandsbediening tijdens live tv

| Toets | Doet |
|---|---|
| Omhoog, omlaag, CH+, CH− | Volgende en vorige zender |
| Cijfers | Kanaalnummer |
| OK | Infobalk |
| Links | Zenderlijst |
| Rechts, Menu of OK ingedrukt | Audio en ondertitels |

## Bouwen

Android SDK 34 en Java 17:

```
./gradlew testReleaseUnitTest assembleRelease
```

De APK staat in `app/build/outputs/apk/release/`. Hij is ondertekend met de testsleutel uit de repo: goed genoeg om zelf te
installeren, niet voor een winkel. `tv.properties.example` laat zien wat je vooraf kunt instellen.
