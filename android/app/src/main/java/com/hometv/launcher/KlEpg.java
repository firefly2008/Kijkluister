package com.hometv.launcher;

import org.xml.sax.Attributes;
import org.xml.sax.InputSource;
import org.xml.sax.SAXException;
import org.xml.sax.helpers.DefaultHandler;

import java.io.BufferedInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.StringReader;
import java.text.Normalizer;
import java.util.ArrayList;
import java.util.Collection;
import java.util.Collections;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import java.util.TimeZone;
import java.util.zip.GZIPInputStream;

import javax.xml.parsers.ParserConfigurationException;
import javax.xml.parsers.SAXParserFactory;

/**
 * Kijkluister: de tv-gids uit een XMLTV-bestand (ook .gz). Bewaart alleen programma's van zenders die in de lijst
 * staan en alleen binnen het gevraagde tijdvak, zodat ook een grote gids op een tv met 1 GB past. Een zender past op
 * zijn tvg-id ("NPO1.nl", met of zonder "@HD") of anders op zijn naam. Gewone Java, getest in KlEpgTest.
 */
final class KlEpg {
    static final class Show {
        final long start, stop;
        final String title;
        final String text;

        Show(long start, long stop, String title, String text) {
            this.start = start;
            this.stop = stop;
            this.title = title;
            this.text = text;
        }

        /** Hoe ver het programma is, 0 tot 1. */
        float progress(long now) {
            return stop <= start ? 0f : Math.max(0f, Math.min(1f, (now - start) / (float) (stop - start)));
        }
    }

    private static final int MAX_TEXT = 600;

    /** Sleutel ({@link #idKey} of {@link #nameKey}) naar de programma's, op begintijd. */
    private final Map<String, List<Show>> shows = new HashMap<>();

    boolean isEmpty() {
        return shows.isEmpty();
    }

    /** De programma's van een zender, op begintijd; leeg als de gids hem niet kent. */
    List<Show> of(KlChannel c) {
        List<Show> list = c.epgId.isEmpty() ? null : shows.get(idKey(c.epgId));
        if (list == null) list = shows.get(nameKey(c.name));
        return list == null ? Collections.emptyList() : list;
    }

    /** Wat er op {@code now} bezig is, of null. */
    Show now(KlChannel c, long now) {
        for (Show s : of(c)) {
            if (s.start > now) return null;
            if (s.stop > now) return s;
        }
        return null;
    }

    /** Dit en de volgende programma's vanaf {@code now}. */
    List<Show> from(KlChannel c, long now, int max) {
        List<Show> out = new ArrayList<>();
        for (Show s : of(c)) {
            if (s.stop <= now) continue;
            out.add(s);
            if (out.size() == max) break;
        }
        return out;
    }

    /** Vult aan met een andere gids; wat er al staat gaat voor. */
    void addAll(KlEpg other) {
        for (Map.Entry<String, List<Show>> e : other.shows.entrySet()) shows.putIfAbsent(e.getKey(), e.getValue());
    }

    /** "NPO1.nl@HD" wordt "i:npo1.nl". */
    static String idKey(String id) {
        int at = id.indexOf('@');
        return "i:" + (at > 0 ? id.substring(0, at) : id).trim().toLowerCase(Locale.ROOT);
    }

    /** "NL: NPO 1 FHD (backup)" wordt "n:npo1": alleen letters en cijfers, zonder land en beeldkwaliteit. */
    static String nameKey(String name) {
        String s = Normalizer.normalize(name, Normalizer.Form.NFD).replaceAll("\\p{M}", "").toLowerCase(Locale.ROOT);
        s = s.replaceAll("[\\(\\[].*?[\\)\\]]", " ");
        s = s.replaceFirst("^\\s*(nl|be|ned|nederland)\\s*[|:\\-]\\s*", "");
        s = s.replaceAll("\\b(uhd|fhd|hd|sd|hevc|h265|4k|1080p|720p|raw)\\b", " ");
        return "n:" + s.replaceAll("[^a-z0-9+]", "");
    }

    static KlEpg parse(InputStream raw, Collection<KlChannel> channels, long from, long until) throws IOException {
        Set<String> wanted = new HashSet<>();
        for (KlChannel c : channels) {
            if (!c.epgId.isEmpty()) wanted.add(idKey(c.epgId));
            wanted.add(nameKey(c.name));
        }
        wanted.remove("n:");
        KlEpg out = new KlEpg();
        InputStream in = new BufferedInputStream(raw, 64 * 1024);
        in.mark(2);
        int a = in.read(), b = in.read();
        in.reset();
        if (a == 0x1f && b == 0x8b) in = new BufferedInputStream(new GZIPInputStream(in, 64 * 1024), 64 * 1024);
        try {
            SAXParserFactory.newInstance().newSAXParser().parse(in, new Reader(out, wanted, from, until));
        } catch (SAXException | ParserConfigurationException e) {
            // Een afgebroken gids: wat er al gelezen is, is bruikbaar.
            if (out.isEmpty()) throw new IOException("geen leesbare gids", e);
        }
        for (List<Show> list : out.shows.values()) list.sort((x, y) -> Long.compare(x.start, y.start));
        return out;
    }

    private static final class Reader extends DefaultHandler {
        private final KlEpg out;
        private final Set<String> wanted;
        private final long from, until;
        /** Zender-id in het bestand naar de sleutels waaronder zijn programma's komen. */
        private final Map<String, List<String>> keys = new HashMap<>();
        /** Dezelfde sleutel uit twee zenders (HD en SD): alleen de eerste met programma's telt. */
        private final Map<String, String> owner = new HashMap<>();
        private final StringBuilder text = new StringBuilder();
        private boolean reading;
        private String channel;
        private String showChannel;
        private long start, stop;
        private String title, sub, desc;

        Reader(KlEpg out, Set<String> wanted, long from, long until) {
            this.out = out;
            this.wanted = wanted;
            this.from = from;
            this.until = until;
        }

        /** Nooit een extern bestand ophalen omdat de gids daarom vraagt. */
        @Override
        public InputSource resolveEntity(String publicId, String systemId) {
            return new InputSource(new StringReader(""));
        }

        private void want(String id, String key) {
            if (!wanted.contains(key)) return;
            List<String> list = keys.computeIfAbsent(id, k -> new ArrayList<>(2));
            if (!list.contains(key)) list.add(key);
        }

        @Override
        public void startElement(String uri, String local, String qName, Attributes at) {
            switch (qName) {
                case "channel":
                    channel = at.getValue("id");
                    if (channel != null) want(channel, idKey(channel));
                    break;
                case "programme":
                    showChannel = null;
                    String id = at.getValue("channel");
                    if (id == null) break;
                    // Een gids zonder <channel>-regels: dan telt alleen het id.
                    if (!keys.containsKey(id)) want(id, idKey(id));
                    if (!keys.containsKey(id)) break;
                    start = time(at.getValue("start"));
                    stop = time(at.getValue("stop"));
                    if (start <= 0 || stop <= from || start >= until) break;
                    showChannel = id;
                    title = sub = desc = "";
                    break;
                case "display-name":
                    reading = channel != null;
                    text.setLength(0);
                    break;
                case "title":
                case "sub-title":
                case "desc":
                    reading = showChannel != null;
                    text.setLength(0);
                    break;
                default:
                    break;
            }
        }

        @Override
        public void characters(char[] ch, int s, int n) {
            if (reading && text.length() < MAX_TEXT) text.append(ch, s, Math.min(n, MAX_TEXT - text.length()));
        }

        @Override
        public void endElement(String uri, String local, String qName) {
            switch (qName) {
                case "channel":
                    channel = null;
                    break;
                case "display-name":
                    if (reading && channel != null) want(channel, nameKey(text.toString()));
                    reading = false;
                    break;
                case "title":
                    if (reading && title.isEmpty()) title = text.toString().trim();
                    reading = false;
                    break;
                case "sub-title":
                    if (reading && sub.isEmpty()) sub = text.toString().trim();
                    reading = false;
                    break;
                case "desc":
                    if (reading && desc.isEmpty()) desc = text.toString().trim();
                    reading = false;
                    break;
                case "programme":
                    if (showChannel != null && !title.isEmpty()) add();
                    showChannel = null;
                    break;
                default:
                    break;
            }
        }

        private void add() {
            Show show = new Show(start, stop, title, sub.isEmpty() ? desc : desc.isEmpty() ? sub : sub + ". " + desc);
            for (String key : keys.get(showChannel)) {
                String first = owner.putIfAbsent(key, showChannel);
                if (first != null && !first.equals(showChannel)) continue;
                out.shows.computeIfAbsent(key, k -> new ArrayList<>()).add(show);
            }
        }
    }

    /** "20261228203000 +0100" naar milliseconden; zonder zone is het UTC. 0 als het geen tijd is. */
    static long time(String s) {
        if (s == null) return 0;
        s = s.trim();
        if (s.length() < 12) return 0;
        try {
            int sec = s.length() >= 14 && Character.isDigit(s.charAt(12)) ? Integer.parseInt(s.substring(12, 14)) : 0;
            java.util.Calendar c = java.util.Calendar.getInstance(TimeZone.getTimeZone("UTC"), Locale.ROOT);
            c.clear();
            c.set(Integer.parseInt(s.substring(0, 4)), Integer.parseInt(s.substring(4, 6)) - 1,
                    Integer.parseInt(s.substring(6, 8)), Integer.parseInt(s.substring(8, 10)),
                    Integer.parseInt(s.substring(10, 12)), sec);
            long t = c.getTimeInMillis();
            int sign = Math.max(s.indexOf('+', 12), s.indexOf('-', 12));
            if (sign > 0 && s.length() >= sign + 5) {
                long off = (Integer.parseInt(s.substring(sign + 1, sign + 3)) * 60L
                        + Integer.parseInt(s.substring(sign + 3, sign + 5))) * 60000L;
                t -= s.charAt(sign) == '-' ? -off : off;
            }
            return t;
        } catch (NumberFormatException e) {
            return 0;
        }
    }
}
