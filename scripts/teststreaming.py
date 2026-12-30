"""Hulp voor de zelftest "streaming" (4.27): nagemaakte antwoorden van TMDB, Movie of the Night en Wikidata.

Gebruik: python scripts/teststreaming.py
Luistert op 127.0.0.1:18092 (BIGSCREEN_TEST_STREAMING). De titels zijn verzonnen, de vorm van de antwoorden is echt.
"""
import http.server
import json
import struct
import urllib.parse
import zlib

PORT = 18092
FILM = {"id": 101, "media_type": "movie", "title": "De Laatste Vuurtoren", "release_date": "2024-03-07", "vote_average": 7.84, "vote_count": 900,
        "poster_path": "/blauw.png", "backdrop_path": "/blauw.png",
        "overview": "Een vuurtorenwachter ontdekt dat het licht al jaren naar iemand seint. Als er antwoord komt, moet hij kiezen: "
                    "het eiland verlaten, of blijven tot de laatste boot."}
SHOW = {"id": 202, "media_type": "tv", "name": "Vuur aan de Kade", "first_air_date": "2022-10-01", "vote_average": 8.1,
        "poster_path": "/rood.png", "backdrop_path": "/rood.png", "overview": ""}
NOWHERE = {"id": 303, "media_type": "movie", "title": "Vuurproef", "release_date": "1987-05-01", "vote_average": 6.2, "vote_count": 300, "poster_path": None, "overview": "Een oude film."}
PERSON = {"id": 404, "media_type": "person", "name": "Vera Vuur"}


def provider(number, name):
    return {"provider_id": number, "provider_name": name, "logo_path": "/geen.png"}


PROVIDERS = {
    101: {"link": "https://www.themoviedb.org/movie/101/watch?locale=NL",
          "flatrate": [provider(8, "Netflix"), provider(1796, "Netflix Standard with Ads")],
          "rent": [provider(71, "Pathé Thuis"), provider(10, "Amazon Video")], "buy": [provider(2, "Apple TV Store")]},
    202: {"link": "https://www.themoviedb.org/tv/202/watch?locale=NL", "flatrate": [provider(72, "Videoland"), provider(8, "Netflix")]},
}


def option(service, kind, link, amount=None):
    result = {"service": {"id": service.lower(), "name": service}, "type": kind, "link": link, "audios": [], "subtitles": [],
              "expiresSoon": False, "availableSince": 1700000000}
    if amount:
        result["price"] = {"amount": amount, "currency": "EUR", "formatted": f"{amount} EUR"}
    return result


EXACT = {"streamingOptions": {"nl": [
    option("Netflix", "subscription", "https://www.netflix.com/title/81000101/"),
    option("Prime Video", "rent", "https://www.primevideo.com/detail/TEST101", "4.99"),
    option("Prime Video", "rent", "https://www.primevideo.com/detail/TEST101", "3.99"),
    option("Apple TV", "buy", "https://tv.apple.com/nl/movie/test/umc.cmc.test101", "9.99")]}}


def picture(top, bottom, width=200, height=300):
    rows = b"".join(b"\0" + bytes(int(a + (b - a) * y / height) for a, b in zip(top, bottom)) * width for y in range(height))
    chunk = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b"")


class Handler(http.server.BaseHTTPRequestHandler):
    exact_calls = 0

    def log_message(self, *args):
        pass

    def answer(self, status, body, kind="application/json"):
        data = body if isinstance(body, bytes) else json.dumps(body).encode()
        self.send_response(status)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        url = urllib.parse.urlparse(self.path)
        query = dict(urllib.parse.parse_qsl(url.query))
        if url.path == "/klaar":
            return self.answer(200, {"exactCalls": Handler.exact_calls})
        if url.path.endswith("/blauw.png"):
            return self.answer(200, picture((30, 90, 150), (8, 20, 45)), "image/png")
        if url.path.endswith("/rood.png"):
            return self.answer(200, picture((170, 70, 40), (45, 12, 20)), "image/png")
        if url.path.startswith("/3/"):
            if query.get("api_key") != "testsleutel":
                return self.answer(401, {"status_code": 7})
            if url.path == "/3/search/multi":
                good = query.get("language") == "nl-NL" and query.get("include_adult") == "false" and query.get("query") == "vuur & vlam"
                return self.answer(200, {"results": [FILM, PERSON, SHOW, NOWHERE] if good else []})
            # 4.29: titel van een andere bron herkennen, en "Meer zoals dit"
            if url.path in ("/3/search/movie", "/3/search/tv"):
                kind = url.path.rsplit("/", 1)[1]
                wanted = query.get("query", "").lower()
                return self.answer(200, {"results": [{k: v for k, v in t.items() if k != "media_type"} for t in (FILM, SHOW, NOWHERE)
                                                     if t["media_type"] == kind and wanted == (t.get("title") or t.get("name")).lower()]})
            if url.path == "/3/movie/303/recommendations":
                return self.answer(200, {"results": [{k: v for k, v in FILM.items() if k != "media_type"}]})
            for title in (FILM, SHOW, NOWHERE):
                if url.path == f"/3/{title['media_type']}/{title['id']}":
                    full = {k: v for k, v in title.items() if k != "media_type"}
                    full["genres"] = [{"name": "Drama"}, {"name": "Mysterie"}]
                    full["runtime" if title["media_type"] == "movie" else "number_of_seasons"] = 112 if title["media_type"] == "movie" else 3
                    if query.get("language") == "en-US":
                        full["overview"] = "Three families run the harbour."
                    if "watch/providers" in query.get("append_to_response", ""):
                        full["watch/providers"] = {"results": {"NL": PROVIDERS[title["id"]], "SE": {"flatrate": [provider(1, "Zweedse Dienst")]}} if title["id"] in PROVIDERS else {}}
                        if "credits" in query.get("append_to_response", ""):
                            full["credits"] = {"cast": [{"name": "An de Vries", "character": "De wachter", "profile_path": "/blauw.png"},
                                                        {"name": "Bo Jansen", "character": "De schipper", "profile_path": None}]}
                        full["external_ids"] = {"wikidata_id": f"Q{title['id']}"}
                    return self.answer(200, full)
        if url.path.startswith("/v4/"):
            if self.headers.get("X-API-Key") != "testsleutel2":
                return self.answer(401, {"message": "Invalid API key"})
            if url.path == "/v4/countries/nl":
                return self.answer(200, {"countryCode": "nl"})
            Handler.exact_calls += 1
            if url.path == "/v4/shows/movie/101" and query.get("country") == "nl":
                return self.answer(200, EXACT)
        if url.path == "/w/api.php" and query.get("entity") == "Q202" and query.get("property") == "P1874":
            return self.answer(200, {"claims": {"P1874": [{"mainsnak": {"datavalue": {"value": "80000202", "type": "string"}}}]}})
        return self.answer(404, {"message": "not found"})


if __name__ == "__main__":
    server = http.server.ThreadingHTTPServer(("127.0.0.1", PORT), Handler)
    print("klaar", flush=True)
    server.serve_forever()
