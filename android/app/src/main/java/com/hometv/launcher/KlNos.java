package com.hometv.launcher;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.List;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * Kijkluister: één pagina NOS Teletekst (teletekst-data.nos.nl/json), overgezet uit nosteletext.cpp van de
 * Windows-versie: 25 rijen van 40 tekens met kleuren en blokjes, de paginanummers die je kunt kiezen, de buren en de
 * vier kleurknoppen. Gewone Java, getest in KlNosTest.
 */
final class KlNos {
    static final int ROWS = 25, COLUMNS = 40;
    static final String BASE = "https://teletekst-data.nos.nl/json/";
    private static final String[] COLOURS = {"black", "red", "green", "yellow", "blue", "magenta", "cyan", "white"};
    private static final Pattern PAGE = Pattern.compile("[1-8]\\d\\d(-\\d{1,2})?");
    private static final Pattern CLASS = Pattern.compile("\\bclass\\s*=\\s*[\"']([^\"']*)[\"']", Pattern.CASE_INSENSITIVE);
    private static final Pattern HREF = Pattern.compile(
            "\\bhref\\s*=\\s*[\"'][^\"']*?([1-8]\\d\\d(?:-\\d{1,2})?)[\"']", Pattern.CASE_INSENSITIVE);
    private static final Pattern NUMBER = Pattern.compile("(?<![\\d.,:/-])[1-8]\\d\\d(?![\\d.,:%-])");

    static final class Link {
        final String page;
        final int row, column, length;

        Link(String page, int row, int column, int length) {
            this.page = page;
            this.row = row;
            this.column = column;
            this.length = length;
        }
    }

    /** Per vakje: het teken, of 0 met de zes blokjes in {@link #mosaic} (-1: gewoon teken). */
    final char[] text = new char[ROWS * COLUMNS];
    final byte[] mosaic = new byte[ROWS * COLUMNS];
    final byte[] fg = new byte[ROWS * COLUMNS];
    final byte[] bg = new byte[ROWS * COLUMNS];
    final List<Link> links = new ArrayList<>();
    /** Rood, groen, geel en blauw: titel en pagina ("" als er geen is). */
    final List<String[]> colours = new ArrayList<>();
    String next = "", prev = "", nextSub = "", prevSub = "";

    static boolean validPage(String page) {
        return page != null && PAGE.matcher(page).matches();
    }

    private static final class Style {
        byte fg = 7, bg = 0;
        boolean link;
    }

    private int row, column, linkRow = -1, linkColumn;
    private String linkTarget = "";

    /** De pagina, of null als het antwoord er geen bevat. */
    static KlNos parse(String json) {
        try {
            JSONObject o = new JSONObject(json);
            String content = o.optString("content", "");
            if (content.trim().isEmpty()) return null;
            KlNos p = new KlNos();
            p.next = target(o, "nextPage");
            p.prev = target(o, "prevPage");
            p.nextSub = target(o, "nextSubPage");
            p.prevSub = target(o, "prevSubPage");
            JSONArray fast = o.optJSONArray("fastTextLinks");
            for (int i = 0; fast != null && i < fast.length() && p.colours.size() < 4; i++) {
                JSONObject f = fast.optJSONObject(i);
                if (f == null) continue;
                p.colours.add(new String[]{f.optString("title", "").trim(), target(f, "page")});
            }
            p.read(content);
            return p;
        } catch (JSONException e) {
            return null;
        }
    }

    private static String target(JSONObject o, String key) {
        String v = o.optString(key, "");
        return validPage(v) ? v : "";
    }

    private void endLink() {
        // De kopregel noemt alleen het nummer van de pagina zelf.
        if (!linkTarget.isEmpty() && linkRow == row && row > 0 && row < ROWS && column > linkColumn) {
            links.add(new Link(linkTarget, linkRow, linkColumn, Math.min(column, COLUMNS) - linkColumn));
        }
        linkTarget = "";
    }

    private void put(char c, Style s) {
        if (row < ROWS && column < COLUMNS) {
            int at = row * COLUMNS + column;
            fg[at] = s.fg;
            bg[at] = s.bg;
            if (c >= 0xF000 && c <= 0xF0FF) {
                // Bit 5 (0x20) hoort bij het teken, bit 6 is het zesde blokje.
                int bits = c & 0x7F;
                mosaic[at] = (byte) ((bits & 0x1F) | ((bits & 0x40) >> 1));
            } else {
                text[at] = Character.isISOControl(c) || Character.isSurrogate(c) ? ' ' : c;
            }
        }
        column++;
    }

    private void newLine() {
        endLink();
        row++;
        column = 0;
    }

    private void read(String s) {
        java.util.Arrays.fill(mosaic, (byte) -1);
        java.util.Arrays.fill(text, ' ');
        java.util.Arrays.fill(fg, (byte) 7);
        List<Style> stack = new ArrayList<>();
        stack.add(new Style());
        for (int i = 0; i < s.length() && row < ROWS; i++) {
            char c = s.charAt(i);
            Style top = stack.get(stack.size() - 1);
            if (c == '\r') continue;
            if (c == '\n') {
                newLine();
            } else if (c == '<') {
                int end = s.indexOf('>', i);
                if (end < 0) break;
                String tag = s.substring(i + 1, end).trim();
                i = end;
                if (tag.startsWith("/")) {
                    if (stack.size() > 1) {
                        if (top.link) endLink();
                        stack.remove(stack.size() - 1);
                    }
                    continue;
                }
                String name = tag.split("\\s+", 2)[0].toLowerCase(java.util.Locale.ROOT);
                if (name.equals("br") || name.equals("br/")) {
                    newLine();
                    continue;
                }
                if (tag.endsWith("/") || tag.startsWith("!")) continue;
                Style style = new Style();
                style.fg = top.fg;
                style.bg = top.bg;
                style.link = name.equals("a");
                Matcher cls = CLASS.matcher(tag);
                if (cls.find()) {
                    for (String k : cls.group(1).toLowerCase(java.util.Locale.ROOT).split("\\s+")) {
                        boolean back = k.startsWith("bg-");
                        String colour = back ? k.substring(3) : k;
                        for (byte n = 0; n < COLOURS.length; n++) {
                            if (!COLOURS[n].equals(colour)) continue;
                            if (back) style.bg = n;
                            else style.fg = n;
                        }
                    }
                }
                if (style.link) {
                    endLink();
                    Matcher href = HREF.matcher(tag);
                    linkTarget = href.find() ? href.group(1) : "";
                    linkRow = row;
                    linkColumn = column;
                }
                if (stack.size() < 64) stack.add(style);
            } else if (c == '&') {
                int end = s.indexOf(';', i);
                char d = end > i && end - i <= 10 ? entity(s.substring(i + 1, end)) : 0;
                if (d == 0) {
                    put(c, top);
                } else {
                    i = end;
                    if (d != '\n' && d != '\r') put(d, top);
                }
            } else {
                put(c, top);
            }
        }
        if (!links.isEmpty()) return;
        // Geen koppelingen in de tekst: losse getallen van drie cijfers zijn paginanummers.
        for (int r = 1; r < ROWS; r++) {
            Matcher m = NUMBER.matcher(line(r));
            while (m.find()) links.add(new Link(m.group(), r, m.start(), 3));
        }
    }

    String line(int r) {
        StringBuilder b = new StringBuilder(COLUMNS);
        for (int k = 0; k < COLUMNS; k++) b.append(mosaic[r * COLUMNS + k] >= 0 ? ' ' : text[r * COLUMNS + k]);
        return b.toString();
    }

    private static char entity(String n) {
        if (n.startsWith("#")) {
            try {
                boolean hex = n.length() > 1 && Character.toLowerCase(n.charAt(1)) == 'x';
                int code = Integer.parseInt(n.substring(hex ? 2 : 1), hex ? 16 : 10);
                return code > 0 && code < 0x10000 && !Character.isSurrogate((char) code) ? (char) code : 0;
            } catch (NumberFormatException e) {
                return 0;
            }
        }
        switch (n) {
            case "amp": return '&';
            case "lt": return '<';
            case "gt": return '>';
            case "quot": return '"';
            case "apos": return '\'';
            case "nbsp": return ' ';
            case "euro": return '€';
            case "pound": return '£';
            case "deg": return '°';
            case "eacute": return 'é';
            case "euml": return 'ë';
            case "egrave": return 'è';
            case "iuml": return 'ï';
            case "ouml": return 'ö';
            case "uuml": return 'ü';
            case "auml": return 'ä';
            case "ccedil": return 'ç';
            default: return 0;
        }
    }
}
