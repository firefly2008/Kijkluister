#!/usr/bin/env python3
"""Nagemaakte teletekstpagina's voor de zelftest 'nosteletext', in dezelfde vorm als NOS ze geeft.

Gebruik: python scripts/testteletekst.py <map>; daarna BIGSCREEN_TEST_TELETEXT=file:///<map>
"""
import html
import json
import pathlib
import sys

WIDTH = 40


def span(text, cls):
    return f'<span class="{cls}">{html.escape(text)}</span>'


def line(text="", cls="white", background=""):
    return span(text.ljust(WIDTH)[:WIDTH], f"{cls} {background}".strip())


def item(text, page):
    """Regel met rechts een paginanummer als koppeling."""
    return span(text.ljust(WIDTH - 4)[:WIDTH - 4], "cyan") + f' <a class="yellow" href="#{page}">{page[:3]}</a>'


def blocks(pattern):
    """Blokjes: elk getal 0-63 is een teken van zes blokjes (bit 0 linksboven)."""
    cells = "".join(f"&#xF0{0x20 + (n & 0x1F) + ((n & 0x20) << 1):02X};" for n in pattern)
    return f'<span class="yellow bg-blue">{cells}</span>'


def page(rows, **links):
    keys = {"prevPage": "", "nextPage": "", "prevSubPage": "", "nextSubPage": ""}
    keys.update(links)
    rows = (rows + [line()] * 25)[:24] + [span("Nieuws    ", "red") + span("Sport     ", "green") + span("Weer      ", "yellow") + span("Index     ", "cyan")]
    fast = [{"title": t, "page": p} for t, p in (("Nieuws", "101"), ("Sport", "600"), ("Weer", "702-1"), ("Index", "100-1"))]
    return {**keys, "fastTextLinks": fast, "content": "\n".join(rows)}


def main():
    target = pathlib.Path(sys.argv[1])
    target.mkdir(parents=True, exist_ok=True)
    full = [63] * WIDTH
    steps = [(i % 64) for i in range(WIDTH)]
    pages = {
        "100": page([line(" TEST Teletekst 100   di 22 dec 12:34:56"), blocks(full), blocks(steps), line(),
                     line("Laatste nieuws", "white", "bg-red"), item("Café geopend & drukbezocht", "101-1"), item("Uitslagen van vandaag", "601"),
                     item("Weer: morgen 8° en zon", "702-1"), line(), line("In 2026 waren er 250 pagina's", "magenta"),
                     line("Zwart op wit", "black", "bg-white"), line("Groen", "green"), line("Blauw", "blue")], nextPage="101-1"),
        "101": page([' TEST Teletekst <a class="yellow" href="#101">101</a> 1/2', line(), line("Café geopend", "yellow"), line(), line("Eerste deel van het bericht.")],
                    prevPage="100-1", nextPage="102-1", nextSubPage="101-2"),
        "101-2": page([line(" TEST Teletekst 101 2/2"), line(), line("Tweede deel van het bericht.")],
                      prevPage="100-1", nextPage="102-1", prevSubPage="101-1"),
        "601": page([line(" TEST Teletekst 601"), line(), "Zonder koppelingen: zie 603 en 1000, 12.345"], prevPage="600-1"),
        "702-1": page([line(" TEST Teletekst 702"), line(), line("Het weer", "green")]),
    }
    pages["101-1"] = pages["101"]
    pages["100-1"] = pages["100"]
    for name, data in pages.items():
        (target / name).write_text(json.dumps(data), encoding="utf-8")


if __name__ == "__main__":
    main()
