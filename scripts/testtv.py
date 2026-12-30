#!/usr/bin/env python3
"""Nagebootste tv-aanbieder voor de tests (4.25), alleen op 127.0.0.1.

    python testtv.py <ffmpeg> <werkmap> [poort]

/lijst.m3u   vier zenders met archief (catchup) en een gids
/gids.xml    programma's van gisteren tot morgen
/live/N.ts   beeld, geluid, twee audiotalen en teletekst 888, op ware snelheid
/live/N.ts?utc=...   idem uit het archief (staat als "archief" in aanvragen.log)
/player_api.php, /live/<g>/<w>/N.ts, /timeshift/...   dezelfde zenders als Xtream-account
/movie/..., /series/...   films en afleveringen van dat account, met spoelen; film 502 alleen met de User-Agent van VLC (4.27.1);
             501 breekt de eerste download halverwege af, 503 is een beveiligde mp4, 504 geeft een afspeellijst
/uitval.m3u  zenders die niet werken (404), blijven hangen of eigen koppen vragen (#EXTVLCOPT)
/films.m3u   filmzender en gewone zender, met een gids vol films en programma's die op films lijken (4.33)
/tweede.m3u  een tweede aanbieder met dezelfde zenders, die wel werken
/pixabay/    nagebootst antwoord van Pixabay (4.30)
/muziek.txt  de map met muziekbestanden voor Mijn muziek (4.30)
/hapert.m3u  een zender die elke 8 seconden 2,5 seconde stokt en het gemiste dan ineens nastuurt (4.30)
/europa.m3u  zenders uit drie landen; hun gidsen staan op /gidsen/<land>.xml.gz (tv-gidsen per land)
/beheer.m3u  zenderbeheer: versies van een zender, een dode en een geweigerde, Spaanse categorieën en een aanbieder die er uit ligt
"""
import datetime
import gzip
import http.server
import json
import os
import re
import struct
import subprocess
import sys
import time
import urllib.parse
import zlib

# Een effen oranje plaatje van 64 x 64
PNG = (b"\x89PNG\r\n\x1a\n" + b"".join(struct.pack(">I", len(d)) + k + d + struct.pack(">I", zlib.crc32(k + d)) for k, d in [
    (b"IHDR", struct.pack(">IIBBBBB", 64, 64, 8, 2, 0, 0, 0)), (b"IDAT", zlib.compress((b"\0" + b"\xff\xb7\x4d" * 64) * 64)), (b"IEND", b"")]))

HAMMING = [0x15, 0x02, 0x49, 0x5E, 0x64, 0x73, 0x38, 0x2F, 0xD0, 0xC7, 0x8C, 0x9B, 0xA1, 0xB6, 0xFD, 0xEA]
SECONDS = 120


def reverse(v):
    return int(f"{v:08b}"[::-1], 2)


def parity(c):
    return c | 0x80 if bin(c).count("1") % 2 == 0 else c


def hamming2418(d):
    b = [0] * 25
    for i, p in enumerate([3, 5, 6, 7, 9, 10, 11, 12, 13, 14, 15, 17, 18, 19, 20, 21, 22, 23]):
        b[p] = d >> i & 1
    for k in (1, 2, 4, 8, 16):
        b[k] = 1 ^ (sum(b[p] for p in range(1, 24) if p & k and p != k) & 1)
    b[24] = 1 ^ (sum(b[1:24]) & 1)
    v = sum(b[i + 1] << i for i in range(24))
    return bytes([v & 255, v >> 8 & 255, v >> 16])


def packet(row, body):
    raw = bytes([HAMMING[(row & 1) << 3], HAMMING[row >> 1]]) + body   # magazijn 8
    return b"\x03\x2c\xe7\xe4" + bytes(reverse(x) for x in raw)


def header(page):
    h = [page & 15, page >> 4 & 15, 0, 8, 0, 8, 0, 1]
    return packet(0, bytes(HAMMING[x] for x in h) + bytes(parity(0x20) for _ in range(32)))


def line(row, text, colour=None):
    b = (bytes([colour]) if colour else b"") + b"\x0d\x0b\x0b" + text + b"\x0a\x0a"
    return packet(row, bytes(parity(x) for x in b.ljust(40)))


def accents(triplets):
    t = [a | m << 6 | d << 11 for a, m, d in triplets] + [63 | 0x1F << 6 | 7 << 11] * 13
    return packet(26, bytes([HAMMING[0]]) + b"".join(hamming2418(x) for x in t[:13]))


def crc(d):
    c = 0xFFFFFFFF
    for x in d:
        c ^= x << 24
        for _ in range(8):
            c = (c << 1 ^ 0x04C11DB7 if c >> 31 else c << 1) & 0xFFFFFFFF
    return struct.pack(">I", c)


class Ts:
    def __init__(self):
        self.counters = {}

    def packets(self, pid, payload, pcr=None):
        out, first = b"", True
        while payload:
            c = self.counters.get(pid, 0)
            self.counters[pid] = (c + 1) & 15
            field = b""
            if first and pcr is not None:
                field = bytes([7, 0x10]) + struct.pack(">Q", (pcr << 15 | 0x7E00) & 0xFFFFFFFFFFFF)[2:]
            room = 184 - len(field)
            if len(payload) < room:
                pad = room - len(payload)
                if field:
                    field = bytes([field[0] + pad]) + field[1:] + b"\xff" * pad
                else:
                    field = bytes([pad - 1]) + (b"\0" + b"\xff" * (pad - 2) if pad > 1 else b"")
                room = len(payload)
            out += bytes([0x47, (0x40 if first else 0) | pid >> 8, pid & 255, (0x30 if field else 0x10) | c]) + field + payload[:room]
            payload, first = payload[room:], False
        return out

    def section(self, pid, table, body):
        s = bytes([table]) + struct.pack(">H", 0xB000 | len(body) + 9) + struct.pack(">H", 1) + b"\xc1\0\0" + body
        return self.packets(pid, b"\0" + s + crc(s))


def teletext(path):
    """Alleen teletekst: elke 8 seconden een ondertitel van 6 seconden."""
    ts, data = Ts(), b""
    descriptor = b"\x56\x05dut" + bytes([2 << 3, 0x88])
    for n in range(SECONDS * 5):
        t = n / 5
        units = []
        if n % 40 == 5:
            # Een café: de é komt als los pakket (X/26), zoals bij de Nederlandse omroepen
            units = [header(0x888), accents([(60, 4, 0), (3 + 7, 0x12, ord("e"))]), line(20, b"Een cafe in 888"),
                     line(22, b"Regel twee", 3), header(0x8FF)]
        elif n % 40 == 35:
            units = [header(0x888), header(0x8FF)]
        while len(units) % 4 != 3:
            units.append(b"\xff\x2c" + b"\xff" * 44)
        pts = int((t + 1) * 90000)
        stamp = bytes([0x21 | (pts >> 30 & 7) << 1, pts >> 22 & 255, 1 | (pts >> 15 & 127) << 1, pts >> 7 & 255, 1 | (pts & 127) << 1])
        pes = b"\x84\x80\x24" + stamp + b"\xff" * 31 + b"\x10" + b"".join(units)
        data += ts.section(0, 0, struct.pack(">HH", 1, 0xF000))
        data += ts.section(0x1000, 2, struct.pack(">HH", 0xE100, 0xF000) + b"\x06" + struct.pack(">HH", 0xE100, 0xF000 | len(descriptor)) + descriptor)
        data += ts.packets(0x100, b"\0\0\1\xbd" + struct.pack(">H", len(pes)) + pes, pts - 20000)
    with open(path, "wb") as f:
        f.write(data)


def make_channel(ffmpeg, folder):
    text, out = os.path.join(folder, "888.ts"), os.path.join(folder, "zender.ts")
    if not os.path.exists(out):
        teletext(text)
        subprocess.run([ffmpeg, "-v", "error", "-y", "-f", "lavfi", "-i", "testsrc2=size=640x360:rate=25", "-f", "lavfi", "-i", "sine=frequency=440",
                        "-f", "lavfi", "-i", "sine=frequency=880", "-i", text, "-map", "0", "-map", "1", "-map", "2", "-map", "3", "-t", str(SECONDS),
                        "-c:v", "libx264", "-preset", "ultrafast", "-pix_fmt", "yuv420p", "-g", "25", "-c:a", "aac", "-c:s", "copy",
                        "-metadata:s:a:0", "language=dut", "-metadata:s:a:1", "language=eng", "-metadata:s:s:0", "language=dut",
                        "-f", "mpegts", out], check=True)
    with open(out, "rb") as f:
        return f.read()


def make_film(ffmpeg, folder):
    out = os.path.join(folder, "film.mkv")
    if not os.path.exists(out):
        subs = os.path.join(folder, "film.srt")
        with open(subs, "w", encoding="utf-8") as f:
            f.write("1\n00:00:01,000 --> 00:01:20,000\nOndertitel uit de film\n")
        subprocess.run([ffmpeg, "-v", "error", "-y", "-f", "lavfi", "-i", "testsrc=size=640x360:rate=24", "-f", "lavfi", "-i", "sine=frequency=330",
                        "-f", "lavfi", "-i", "sine=frequency=660", "-i", subs, "-map", "0", "-map", "1", "-map", "2", "-map", "3", "-t", "90",
                        "-c:v", "libx264", "-preset", "ultrafast", "-pix_fmt", "yuv420p", "-g", "24", "-c:a", "aac", "-c:s", "srt",
                        "-metadata:s:a:0", "language=dut", "-metadata:s:a:1", "language=eng", "-metadata:s:s:0", "language=dut", out], check=True)
    with open(out, "rb") as f:
        return f.read()


MOVIES = [("501", "Testfilm Vuur (2021)", "11"), ("502", "Testfilm Water (2019)", "11"), ("503", "Grijze lucht - 1998", "12"), ("504", "Nachtfilm XXX", "13")]


# Aanbieder met gebruikersnaam "thema" (4.31): nieuwe en oude titels door elkaar, met breed beeld, voor de achtergrond van de startpagina
THEMA_FILMS = [("NL | Sintel [4K] ({y})", 1, "Fantasy, Avontuur", "Een jonge vrouw zoekt overal naar de babydraak die ze ooit verzorgde, en betaalt daar een hoge prijs voor."),
               ("NL | Sintel [HD] ({y})", 1, "Fantasy", ""), ("Oude film (1961)", 0, "Drama", "Pas toegevoegd, maar oud."), ("Nieuw XXX ({y})", 1, "", ""),
               ("EN - Tears of Steel ({y})", 2, "Sciencefiction, Actie", "Een groep strijders en wetenschappers komt samen in de Oude Kerk in Amsterdam om de wereld te redden van losgeslagen robots."),
               ("Zonder beeld ({y})", 0, "Drama", "Deze film heeft geen breed beeld.")]
THEMA_SERIES = [("Cosmos Laundromat ({y})", 3, "Animatie, Komedie", "Op een verlaten eiland ontmoet het schaap Franck een vreemde verkoper die hem elk leven belooft dat hij maar wil."),
                ("Big Buck Bunny", 4, "Animatie, Familie", "Een groot en goedaardig konijn neemt wraak op drie pestkoppen uit het bos.")]


def vod_thema(action, query, base):
    year = datetime.date.today().year
    show = "series" in action
    titles = THEMA_SERIES if show else THEMA_FILMS
    if action.endswith("categories"):
        return [{"category_id": "1", "category_name": "Nieuw"}]
    if action in ("get_vod_streams", "get_series"):
        return [{"name": name.format(y=year), "series_id" if show else "stream_id": 700 + n, "rating": "7.8", "last_modified" if show else "added": str(1800000000 - n),
                 "category_id": "1", "container_extension": "mkv", "stream_icon": "", "cover": ""} for n, (name, *_) in enumerate(titles)]
    found = re.search(r"(?:vod|series)_id=7(\d\d)", query)
    if not found:
        return None
    name, picture, genre, plot = titles[int(found[1])]
    return {"info": {"plot": plot, "genre": genre, "releasedate": f"{year}-02-01", "duration_secs": 5400, "backdrop_path": [f"{base}/beeld/{picture}.jpg"] if picture else []},
            "movie_data": {"container_extension": "mkv"}, "episodes": {}}


def make_pictures(ffmpeg, folder):
    for n, colours in enumerate([("0x3a1c71", "0xffaf7b"), ("0x0f2027", "0x2c9cb4"), ("0x134e5e", "0x71b280"), ("0x42275a", "0xe08e79")], 1):
        out = os.path.join(folder, f"beeld{n}.jpg")
        if not os.path.exists(out):
            subprocess.run([ffmpeg, "-v", "error", "-y", "-f", "lavfi", "-i", f"gradients=s=1280x720:c0={colours[0]}:c1={colours[1]}:x0=0:y0=0:x1=1280:y1=720", "-frames:v", "1", out], check=True)


def vod(action, query):
    if action == "get_vod_categories":
        return [{"category_id": "11", "category_name": "Actie"}, {"category_id": "12", "category_name": "Drama"}, {"category_id": "13", "category_name": "XXX"}]
    if action == "get_vod_streams":
        return [{"num": n, "name": name, "stream_id": int(i), "stream_icon": "", "rating": str(6 + n), "added": str(1700000000 + n), "category_id": c,
                 "container_extension": "mkv"} for n, (i, name, c) in enumerate(MOVIES)]
    if action == "get_vod_info":
        return {"info": {"plot": "Een film over een brand in de haven.", "cast": "An de Vries, Bo Jansen", "genre": "Actie", "releasedate": "2021-04-01",
                         "duration_secs": 90, "backdrop_path": []}, "movie_data": {"container_extension": "mkv"}}
    if action == "get_series_categories":
        return [{"category_id": "21", "category_name": "Krimi"}]
    if action == "get_series":
        return [{"num": 1, "name": "Testserie", "series_id": 301, "cover": "", "releaseDate": "2022-01-01", "rating": "8", "last_modified": "1700000000", "category_id": "21"}]
    if action == "get_series_info":
        return {"info": {"plot": "Een serie over een tv-aanbieder.", "genre": "Krimi"}, "episodes": {
            "1": [{"id": str(600 + n), "episode_num": n, "title": f"Deel {n}", "container_extension": "mkv", "info": {"plot": f"Aflevering {n}", "duration_secs": 90}} for n in (1, 2)],
            "2": [{"id": "611", "episode_num": 1, "title": "Terug", "container_extension": "mkv", "info": []}]}}
    return None


TITLES = ["Journaal", "Het Weer", "Natuur in Nederland", "Koken met Kim", "De Avondshow", "Sportnieuws", "Filmavond"]


def guide(base):
    start = datetime.datetime.now(datetime.timezone.utc).replace(minute=0, second=0, microsecond=0) - datetime.timedelta(hours=26)
    out = ['<?xml version="1.0" encoding="UTF-8"?>', "<tv>"]
    for c in range(1, 5):
        out.append(f'<channel id="t{c}"><display-name>Testzender {c}</display-name><icon src="{base}/logo{c}.png"/></channel>')
        for k in range(100):
            a = start + datetime.timedelta(minutes=30 * k)
            b = a + datetime.timedelta(minutes=30)
            out.append(f'<programme start="{a:%Y%m%d%H%M%S} +0000" stop="{b:%Y%m%d%H%M%S} +0000" channel="t{c}">'
                       f"<title>{TITLES[(k + c) % len(TITLES)]}</title><desc>Testprogramma</desc><category>Informatief</category></programme>")
    return "\n".join(out + ["</tv>"]).encode()


def film_guide():
    """Nu, straks en morgen; de scores staan in teststreaming.py."""
    now = datetime.datetime.now(datetime.timezone.utc).replace(second=0, microsecond=0)
    # zender, begin in minuten vanaf nu, duur, titel, beschrijving, categorie
    shows = [("f1", -30, 100, "Vuurproef", "", "Film"), ("f1", 70, 110, "De Laatste Vuurtoren Drama", "Een wachter en zijn licht.", ""),
             ("f1", 180, 20, "Kort Verhaal", "", "Korte film"), ("f1", 24 * 60, 120, "Onbekende Parel", "Avontuur in de bergen.", ""),
             ("f2", -10, 95, "Praten met Piet", "Gasten aan tafel.", ""), ("f2", 90, 130, "Vuurproef", "Een oude film.", ""),
             ("f2", 240, 60, "Journaal", "Nieuws", "Nieuws")]
    out = ['<?xml version="1.0" encoding="UTF-8"?>', "<tv>", '<channel id="f1"><display-name>Film Een</display-name></channel>',
           '<channel id="f2"><display-name>Gewoon Twee</display-name></channel>']
    for channel, begin, length, title, text, category in shows:
        a = now + datetime.timedelta(minutes=begin)
        b = a + datetime.timedelta(minutes=length)
        out.append(f'<programme start="{a:%Y%m%d%H%M%S} +0000" stop="{b:%Y%m%d%H%M%S} +0000" channel="{channel}"><title>{title}</title><desc>{text}</desc>'
                   + (f"<category>{category}</category>" if category else "") + "</programme>")
    return "\n".join(out + ["</tv>"]).encode()


class Handler(http.server.BaseHTTPRequestHandler):
    data = b""
    film = b""
    music = ""
    broken = False
    log = ""

    def log_message(self, *args):
        pass

    def reply(self, body, kind):
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def note(self, text):
        with open(Handler.log, "a", encoding="utf-8") as f:
            f.write(f"{time.strftime('%H:%M:%S')} {text}\n")

    def send_film(self):
        begin, end = 0, len(Handler.film) - 1
        part = re.match(r"bytes=(\d+)-(\d*)", self.headers.get("Range", ""))
        if part:
            begin, end = int(part[1]), min(end, int(part[2]) if part[2] else end)
        if begin > end:
            self.send_response(416)
            self.send_header("Content-Range", f"bytes */{len(Handler.film)}")
            self.end_headers()
            return
        self.send_response(206 if part else 200)
        self.send_header("Content-Type", "video/x-matroska")
        self.send_header("Accept-Ranges", "bytes")
        self.send_header("Content-Length", str(end - begin + 1))
        if part:
            self.send_header("Content-Range", f"bytes {begin}-{end}/{len(Handler.film)}")
        self.end_headers()
        try:
            self.wfile.write(Handler.film[begin:end + 1])
        except OSError:
            pass

    def do_GET(self):
        base = f"http://127.0.0.1:{self.server.server_port}"
        path, _, query = self.path.partition("?")
        if path == "/lijst.m3u":
            rows = [f'#EXTM3U url-tvg="{base}/gids.xml"']
            for c in range(1, 5):
                rows += [f'#EXTINF:-1 tvg-id="t{c}" group-title="Test" catchup="append" catchup-days="2" catchup-source="?utc={{utc}}&lutc={{lutc}}",Testzender {c}',
                         f"{base}/live/{c}.ts"]
            self.reply("\n".join(rows).encode(), "audio/x-mpegurl")
        elif path == "/get.php":
            # M3U-link van een Xtream-paneel: het archief staat dan niet in de lijst zelf
            rows = [f'#EXTM3U url-tvg="{base}/gids.xml"']
            for c in range(1, 5):
                rows += [f'#EXTINF:-1 tvg-id="t{c}" group-title="Test",Testzender {c}', f"{base}/live/u/w/{c}.ts"]
            self.reply("\n".join(rows).encode(), "audio/x-mpegurl")
        elif path == "/gids.xml" or path == "/xmltv.php":
            self.reply(guide(base), "application/xml")
        elif path == "/player_api.php":
            action = re.search(r"action=(\w+)", query)
            action = action.group(1) if action else ""
            if action == "get_live_categories":
                body = [{"category_id": "1", "category_name": "Test"}]
            elif action == "get_live_streams":
                body = [{"num": c, "name": f"Testzender {c}", "stream_id": c, "stream_icon": "", "epg_channel_id": f"t{c}", "category_id": "1",
                         "tv_archive": 1, "tv_archive_duration": 3} for c in range(1, 5)]
            elif "username=thema&" in query and vod_thema(action, query, base) is not None:
                self.note("thema " + action)
                body = vod_thema(action, query, base)
            elif vod(action, query) is not None:
                body = vod(action, query)
            elif action:
                body = {"epg_listings": []}
            else:
                body = {"user_info": {"auth": 1, "status": "Active"}, "server_info": {"timezone": "Europe/London"}}
            self.reply(json.dumps(body).encode(), "application/json")
        elif re.match(r"^/beeld/[1-4]\.jpg$", path):
            with open(os.path.join(os.path.dirname(Handler.log), "beeld" + path[7] + ".jpg"), "rb") as f:
                self.reply(f.read(), "image/jpeg")
        elif path == "/uitval.m3u":
            self.reply("\n".join(["#EXTM3U",
                                  '#EXTINF:-1 group-title="Uitval",Uitvalzender', f"{base}/dood/1.ts",
                                  '#EXTINF:-1 group-title="Uitval",Hapert TV', f"{base}/stil/2.ts",
                                  '#EXTINF:-1 group-title="Uitval",Koppen TV', "#EXTVLCOPT:http-user-agent=Testspeler/1.0",
                                  "#EXTVLCOPT:http-referrer=http://voorbeeld.test/", f"{base}/koppen/3.ts"]).encode(), "audio/x-mpegurl")
        elif path == "/pixabay/":
            asked = urllib.parse.parse_qs(query)
            self.note("pixabay " + query)
            if asked.get("key") != ["test+sleutel"]:
                self.send_error(400)
            elif asked.get("q") == ["golven & zee"] and asked.get("safesearch") == ["true"]:
                size = lambda n, s: {"url": f"{base}/movie/u/w/{n}.mkv", "width": 1920, "height": 1080, "size": s, "thumbnail": f"{base}/logo.png"}
                self.reply(json.dumps({"total": 2, "totalHits": 2, "hits": [
                    {"id": 77, "tags": "golven, zee, strand, zon", "duration": 20, "user": "Noor", "videos": {"large": {"url": "", "size": 0}, "medium": size(502, 900000000), "small": size(501, 5000)}},
                    {"id": 78, "tags": "vreemd", "duration": 5, "user": "X", "videos": {"medium": {"url": "http://elders.test/a.mp4", "size": 5}}}]}).encode(), "application/json")
            else:
                self.reply(b'{"total":0,"totalHits":0,"hits":[]}', "application/json")
        elif path == "/muziek.txt":
            self.reply(os.path.abspath(Handler.music).replace("\\", "/").encode("utf-8"), "text/plain; charset=utf-8")
        elif path == "/hapert.m3u":
            self.reply("\n".join(["#EXTM3U", '#EXTINF:-1 group-title="Hapert",Stokkende zender', f"{base}/hapert/1.ts",
                                  '#EXTINF:-1 group-title="Hapert",Zonder naam', f"{base}/hapert/2",
                                  '#EXTINF:-1 group-title="Hapert",Lang stil', f"{base}/hapert/3"]).encode(), "audio/x-mpegurl")
        elif path == "/europa.m3u":
            rows = ["#EXTM3U"]
            for n, name in enumerate(["SE: SVT1 HD", "SE: TV4 HD", "|SE| Kanal 5", "PL: TV4 HD", "PL: TVP Łódź", "PL - TV Eén", "GR: ERT1", "Alleen Zweeds", "Overal"]):
                rows += [f'#EXTINF:-1 group-title="Europa",{name}', f"{base}/live/{n % 4 + 1}.ts?eu{n}"]
            self.reply("\n".join(rows).encode(), "audio/x-mpegurl")
        elif re.match(r"^/gidsen/\w\w\.xml\.gz$", path):
            land = path[8:10]
            self.note("gids " + land)
            names = {"se": ["SVT 1", "[TV4X] TV4", "Kanal 5 HD", "Alleen Zweeds", "Overal"], "pl": ["TV 4", "TVP Lodz", "Overal"], "gr": ["ΕΡΤ1 HD"]}.get(land, [])
            start = datetime.datetime.now(datetime.timezone.utc) - datetime.timedelta(minutes=20)
            when = lambda h: (start + datetime.timedelta(hours=h)).strftime("%Y%m%d%H%M%S +0000")
            xml = "<tv>" + "".join(f'<channel id="z{i}.{land}"><display-name>{n}</display-name></channel>' for i, n in enumerate(names))
            xml += "".join(f'<programme start="{when(h)}" stop="{when(h + 1)}" channel="z{i}.{land}"><title>{land} {n} {h}</title></programme>'
                           for i, n in enumerate(names) for h in range(4)) + "</tv>"
            self.reply(gzip.compress(xml.encode()), "application/gzip")
        elif path == "/beheer.m3u":
            rows = [f'#EXTM3U url-tvg="{base}/gids.xml"']
            for group, name, address in [("NL | BEHEER", "NL: Alfa SD", f"{base}/live/1.ts?a"), ("NL | BEHEER", "NL: Dood TV", f"{base}/dood/9.ts"),
                                         ("NL | BEHEER", "NL: Alfa 4K", f"{base}/live/1.ts?b"), ("NL | BEHEER", "NL: Geweigerd", f"{base}/weiger/8.ts"),
                                         ("NL | BEHEER", "NL: Bravo", f"{base}/live/2.ts?c"), ("ES | LALIGA VIP", "ES: Liga 1", f"{base}/live/3.ts?d"),
                                         ("ES | CINE", "ES: Cine 1", f"{base}/live/4.ts?e"), ("ES | CINE", "ES: Cine 2", f"{base}/dood/10.ts"),
                                         ("UIT", "Uit 1", "http://127.0.0.2:9/1.ts"), ("UIT", "Uit 2", "http://127.0.0.2:9/2.ts"),
                                         ("UIT", "Uit 3", "http://127.0.0.2:9/3.ts"), ("VOLWASSEN XXX", "Nachtzender", f"{base}/live/4.ts?f")]:
                rows += [f'#EXTINF:-1 group-title="{group}",{name}', address]
            self.reply("\n".join(rows).encode(), "audio/x-mpegurl")
        elif path.startswith("/weiger/"):
            self.note("geweigerd " + path)
            self.send_error(403)
        elif re.match(r"^/logo\d\.png$", path):
            self.reply(PNG, "image/png")
        elif path == "/films.m3u":
            self.reply("\n".join([f'#EXTM3U url-tvg="{base}/films.xml"', '#EXTINF:-1 tvg-id="f1" group-title="Films",Film Een', f"{base}/live/1.ts?film",
                                  '#EXTINF:-1 tvg-id="f2" group-title="Films",Gewoon Twee', f"{base}/live/2.ts?film"]).encode(), "audio/x-mpegurl")
        elif path == "/films.xml":
            self.reply(film_guide(), "application/xml")
        elif path == "/tweede.m3u":
            self.reply("\n".join(["#EXTM3U",
                                  '#EXTINF:-1 group-title="Tweede",Uitvalzender HD', f"{base}/live/1.ts?tweede",
                                  '#EXTINF:-1 group-title="Tweede",NL: Hapert TV', f"{base}/live/2.ts?tweede"]).encode(), "audio/x-mpegurl")
        elif re.match(r"^/(movie|series)/u/w/\d+\.mkv$", path):
            agent = self.headers.get("User-Agent", "")
            allowed = "/502." not in path or agent.startswith("VLC/")
            self.note(("film " if allowed else "geweigerd ") + path + " " + self.headers.get("Range", "") + " " + agent)
            if agent.startswith("VLC/") and "/501." in path and not Handler.broken and not self.headers.get("Range"):
                Handler.broken = True
                self.send_response(200)
                self.send_header("Content-Length", str(len(Handler.film)))
                self.end_headers()
                self.wfile.write(Handler.film[:len(Handler.film) // 2])
                self.close_connection = True
            elif agent.startswith("VLC/") and "/503." in path:
                self.reply(b"\0\0\0\x18ftypisom" + b"\0" * 12 + b"moov" + b"\0" * 40 + b"encv" + b"\0" * 20 + b"schm\0\0\0\0cenc" + b"\0" * 5000, "video/mp4")
            elif agent.startswith("VLC/") and "/504." in path:
                self.reply(b"#EXTM3U\n#EXTINF:10,\ndeel1.ts\n", "application/vnd.apple.mpegurl")
            elif allowed:
                self.send_film()
            else:
                self.send_error(403)
        elif path == "/koppen/3.ts" and (self.headers.get("User-Agent") != "Testspeler/1.0" or self.headers.get("Referer") != "http://voorbeeld.test/"):
            self.note("koppen fout " + str(self.headers.get("User-Agent")))
            self.send_error(403)
        elif re.match(r"^/(live|timeshift|stil|koppen|hapert)/.*\.ts$|^/hapert/[23]$", path):
            archive = "utc=" in query or path.startswith("/timeshift/")
            self.note(("archief " if archive else "live ") + self.path)
            self.send_response(200)
            self.send_header("Content-Type", "video/mp2t")
            self.end_headers()
            rate, sent, begin = len(Handler.data) / SECONDS, 0, time.time()
            try:
                while sent < len(Handler.data):
                    if path.startswith("/stil/") and time.time() - begin > 4:
                        time.sleep(1)       # verbinding blijft open, maar er komt niets meer
                        if time.time() - begin > 60:
                            break
                        continue
                    # Drie seconden voorsprong, daarna op ware snelheid
                    ahead = time.time() - begin + 3
                    if path == "/hapert/3":     # een keer 8,5 seconde stil, daarna het gemiste ineens
                        run = time.time() - begin
                        ahead = 0.4 + (14 if 14 < run < 22.5 else run)
                    elif path.startswith("/hapert/"):
                        run = time.time() - begin
                        ahead = 0.4 + (run // 8 * 8 + 5.5 if run % 8 > 5.5 else run)
                    allowed = int(ahead * rate) // 188 * 188
                    if allowed > sent:
                        self.wfile.write(Handler.data[sent:allowed])
                        sent = min(allowed, len(Handler.data))
                    time.sleep(0.1)
            except OSError:
                pass
            self.note("gesloten " + self.path)
        else:
            self.send_error(404)


def make_music(ffmpeg, folder):
    """Muziek voor de test van 4.30: elk soort bestand met gegevens erin, en een zonder (dan tellen de mappen)."""
    root = os.path.join(folder, "muziek")
    cover = os.path.join(folder, "hoes.jpg")
    run = lambda *a: subprocess.run([ffmpeg, "-v", "error", "-y", *a], check=True)
    run("-f", "lavfi", "-i", "color=c=orange:s=300x300", "-frames:v", "1", cover)
    tone = ["-f", "lavfi", "-i", "sine=frequency=330"]
    tags = lambda n, title: ["-metadata", "title=" + title, "-metadata", "artist=De Proefband", "-metadata", "album=Eerste plaat", "-metadata", "album_artist=De Proefband",
                             "-metadata", "date=1987", "-metadata", f"track={n}/5"]
    os.makedirs(os.path.join(root, "Losse", "Oefenalbum"), exist_ok=True)
    os.makedirs(os.path.join(root, "plaat"), exist_ok=True)
    run(*tone, "-i", cover, "-map", "0", "-map", "1", "-t", "6", "-c:v", "mjpeg", "-disposition:v", "attached_pic", *tags(1, "Één met een hoes"), os.path.join(root, "plaat", "z.mp3"))
    for n, (name, title) in enumerate([("y.flac", "Twee"), ("x.m4a", "Drie"), ("w.opus", "Vier"), ("v.wma", "Vijf")], 2):
        run(*tone, "-t", "6", *tags(n, title), os.path.join(root, "plaat", name))
    run(*tone, "-t", "6", os.path.join(root, "Losse", "Oefenalbum", "03 - Zonder_gegevens.wav"))
    with open(os.path.join(root, "plaat", "kapot.mp3"), "wb") as f:
        f.write(b"ID3\x03\0\0\x7f\x7f\x7f\x7fTIT2" + b"\xff" * 300)
    return root


def main():
    ffmpeg, folder = sys.argv[1], sys.argv[2]
    port = int(sys.argv[3]) if len(sys.argv) > 3 else 18090
    os.makedirs(folder, exist_ok=True)
    Handler.data = make_channel(ffmpeg, folder)
    Handler.film = make_film(ffmpeg, folder)
    Handler.music = make_music(ffmpeg, folder)
    make_pictures(ffmpeg, folder)
    Handler.log = os.path.join(folder, "aanvragen.log")
    open(Handler.log, "w").close()
    server = http.server.ThreadingHTTPServer(("127.0.0.1", port), Handler)
    server.daemon_threads = True
    print("testtv klaar op poort", port, flush=True)
    server.serve_forever()


if __name__ == "__main__":
    main()
