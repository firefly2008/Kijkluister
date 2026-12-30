"""Hulp voor de zelftests van 4.26: een opname met reclame, een podcast en een nagemaakte ondertiteldienst.

Gebruik: python scripts/test426.py <ffmpeg> <map>
Maakt in <map>:
  opnames/Testopname.mkv   programma tot 40 s, vier spotjes (10, 15, 10, 15 s), programma vanaf 90 s
  film/Testfilm.2020.1080p.mkv
  film/Engels.2021.mkv     Engels gesproken, met Engelse (standaard) en Nederlandse ondertitels (4.33)
  film/Nederlands.2021.mkv Nederlands gesproken, met dezelfde ondertitels
  aflevering.m4a           twee minuten hard geluid, voor de snelheid en het gelijke volume
en luistert daarna op 127.0.0.1:18091 (feed, aflevering en de dienst /api/v1 zoals OpenSubtitles.com).
"""
import http.server
import json
import os
import re
import subprocess
import sys
import urllib.parse

PORT = 18091
BASE = f"http://127.0.0.1:{PORT}"
SRT = "1\n00:00:01,000 --> 00:00:04,000\nHallo, één twee drie\n"
# Overgangen: zwart en stil, een vijfde seconde
CUTS = [40, 50, 65, 75, 90]


def run(ffmpeg, *args):
    subprocess.run([ffmpeg, "-v", "error", "-y", *args], check=True)


def make(ffmpeg, folder):
    for sub in ("opnames", "film"):
        os.makedirs(os.path.join(folder, sub), exist_ok=True)
    gap = "+".join(f"between(t,{c},{c + 0.2})" for c in CUTS)
    # Bij 20 s even stil zonder zwart en bij 30 s even zwart zonder stilte: dat is geen reclame
    run(ffmpeg, "-f", "lavfi", "-i", "testsrc2=size=640x360:rate=25", "-f", "lavfi", "-i", "sine=frequency=330:sample_rate=48000", "-t", "120",
        "-vf", f"drawbox=x=0:y=0:w=iw:h=ih:color=black:t=fill:enable='{gap}+between(t,30,30.2)'",
        "-af", f"volume=0:enable='{gap}+between(t,20,20.4)'",
        "-c:v", "libx264", "-preset", "ultrafast", "-g", "25", "-pix_fmt", "yuv420p", "-c:a", "aac", os.path.join(folder, "opnames", "Testopname.mkv"))
    run(ffmpeg, "-f", "lavfi", "-i", "testsrc2=size=320x180:rate=10", "-f", "lavfi", "-i", "sine=frequency=440", "-t", "20",
        "-c:v", "libx264", "-preset", "ultrafast", "-pix_fmt", "yuv420p", "-c:a", "aac", os.path.join(folder, "film", "Testfilm.2020.1080p.mkv"))
    texts = {}
    for code, line in (("eng", "English line"), ("dut", "Nederlandse regel")):
        texts[code] = os.path.join(folder, code + ".srt")
        with open(texts[code], "w", encoding="utf-8") as f:
            f.write(f"1\n00:00:00,500 --> 00:00:58,000\n{line}\n")
    for name, spoken in (("Engels.2021.mkv", "eng"), ("Nederlands.2021.mkv", "dut")):
        run(ffmpeg, "-f", "lavfi", "-i", "testsrc2=size=320x180:rate=10", "-f", "lavfi", "-i", "sine=frequency=440", "-i", texts["eng"], "-i", texts["dut"], "-t", "60",
            "-map", "0:v", "-map", "1:a", "-map", "2", "-map", "3", "-c:v", "libx264", "-preset", "ultrafast", "-pix_fmt", "yuv420p", "-c:a", "aac", "-c:s", "srt",
            "-metadata:s:a:0", "language=" + spoken, "-metadata:s:s:0", "language=eng", "-metadata:s:s:1", "language=dut", "-disposition:s:0", "default",
            os.path.join(folder, "film", name))
    run(ffmpeg, "-f", "lavfi", "-i", "sine=frequency=440:sample_rate=48000", "-t", "120", "-af", "volume=12dB",
        "-c:a", "aac", "-b:a", "128k", "-movflags", "+faststart", os.path.join(folder, "aflevering.m4a"))
    subtitle = os.path.join(folder, "film", "Testfilm.2020.1080p.nl.srt")
    if os.path.exists(subtitle):
        os.remove(subtitle)


class Handler(http.server.BaseHTTPRequestHandler):
    folder = ""

    def log_message(self, *args):
        pass

    def answer(self, status, body, kind="application/json", headers=()):
        if not isinstance(body, bytes):
            body = (body if isinstance(body, str) else json.dumps(body)).encode()
        self.send_response(status)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        for name, value in headers:
            self.send_header(name, value)
        self.end_headers()
        self.wfile.write(body)

    def allowed(self):
        """Zelfde eisen als de echte dienst: een sleutel en een eigen User-Agent."""
        return self.headers.get("Api-Key") == "testsleutel" and self.headers.get("User-Agent", "").startswith("Kijkluister v")

    def do_GET(self):
        url = urllib.parse.urlparse(self.path)
        query = dict(urllib.parse.parse_qsl(url.query))
        if url.path == "/api/v1/subtitles":
            if not self.allowed():
                return self.answer(403, {"message": "You cannot consume this service"})
            good = query.get("languages") == "nl" and query.get("query") == "testfilm" and query.get("year") == "2020" \
                and re.fullmatch("[0-9a-f]{16}", query.get("moviehash", ""))
            # 4.29: een film van de tv-aanbieder heeft geen bestand en dus geen kenmerk
            good = good or (query.get("languages") == "nl" and query.get("query") == "testfilm vuur" and query.get("year") == "2021" and "moviehash" not in query)
            entry = lambda number, release, match: {"attributes": {
                "language": "nl", "release": release, "download_count": 5, "moviehash_match": match, "files": [{"file_id": number}]}}
            return self.answer(200, {"data": [entry(1, "Iets.anders", False), entry(2, "Testfilm", True)] if good else []})
        if url.path == "/bestand.srt":
            # De sleutel hoort alleen naar de dienst zelf te gaan; hier is dat dezelfde pc
            return self.answer(200, SRT.encode("latin-1"), "text/plain")
        if url.path == "/podcast.xml":
            item = f'<item><title>Aflevering</title><pubDate>Mon, 21 Dec 2026 07:00:00 +0100</pubDate><enclosure url="{BASE}/aflevering.m4a" type="audio/mp4"/></item>'
            return self.answer(200, f'<?xml version="1.0" encoding="UTF-8"?><rss version="2.0"><channel><title>Snelheidstest</title>{item}</channel></rss>', "application/rss+xml")
        if url.path == "/aflevering.m4a":
            with open(os.path.join(self.folder, "aflevering.m4a"), "rb") as f:
                data = f.read()
            wanted = re.match(r"bytes=(\d+)-(\d*)", self.headers.get("Range", ""))
            if not wanted:
                return self.answer(200, data, "audio/mp4", [("Accept-Ranges", "bytes")])
            start, end = int(wanted[1]), min(int(wanted[2] or len(data) - 1), len(data) - 1)
            return self.answer(206, data[start:end + 1], "audio/mp4", [("Accept-Ranges", "bytes"), ("Content-Range", f"bytes {start}-{end}/{len(data)}")])
        return self.answer(404, {})

    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers.get("Content-Length", 0))) or "{}")
        if self.path == "/api/v1/download" and self.allowed() and body.get("file_id") == 2:
            return self.answer(200, {"link": f"{BASE}/bestand.srt", "file_name": "Testfilm.srt", "remaining": 4})
        return self.answer(406, {"message": "no"})


if __name__ == "__main__":
    Handler.folder = os.path.abspath(sys.argv[2])
    make(sys.argv[1], Handler.folder)
    server = http.server.ThreadingHTTPServer(("127.0.0.1", PORT), Handler)
    print("klaar", flush=True)
    server.serve_forever()
