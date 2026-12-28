package com.hometv.launcher;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.Reader;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * Kijkluister: leest een M3U-zenderlijst (#EXTINF met tvg-id, tvg-logo, tvg-chno en group-title, #EXTGRP en
 * #EXTVLCOPT). Films en series uit zo'n lijst (…/movie/…, …/series/…) worden overgeslagen: dit is de zenderlijst.
 * Gewone Java, getest in KlM3uTest.
 */
final class KlM3u {
    /** Meer zenders dan dit leest de tv niet in: genoeg voor elke aanbieder, en het geheugen blijft veilig. */
    static final int MAX_CHANNELS = 20000;
    private static final int MAX_LINE = 8192;
    private static final Pattern ATTRIBUTE = Pattern.compile("([A-Za-z0-9_-]+)=\"([^\"]*)\"");

    /** De gids die de lijst zelf noemt (url-tvg of x-tvg-url), of leeg. */
    String guideUrl = "";
    final List<KlChannel> channels = new ArrayList<>();
    /** Of dit op een M3U leek; een inlogpagina of foutmelding niet. */
    boolean valid;

    static KlM3u parse(Reader in, String defaultGroup) throws IOException {
        KlM3u out = new KlM3u();
        BufferedReader r = in instanceof BufferedReader ? (BufferedReader) in : new BufferedReader(in);
        String name = null, logo = "", group = "", epg = "", agent = "", referrer = "";
        int number = 0;
        String line;
        while ((line = r.readLine()) != null && out.channels.size() < MAX_CHANNELS) {
            line = line.trim();
            if (line.startsWith("\uFEFF")) line = line.substring(1);
            if (line.isEmpty() || line.length() > MAX_LINE) continue;
            if (line.startsWith("#EXTM3U")) {
                out.valid = true;
                String guide = attribute(line, "url-tvg");
                if (guide.isEmpty()) guide = attribute(line, "x-tvg-url");
                int comma = guide.indexOf(',');
                out.guideUrl = (comma > 0 ? guide.substring(0, comma) : guide).trim();
            } else if (line.startsWith("#EXTINF")) {
                out.valid = true;
                logo = attribute(line, "tvg-logo");
                group = attribute(line, "group-title");
                epg = attribute(line, "tvg-id");
                number = number(attribute(line, "tvg-chno"));
                agent = attribute(line, "http-user-agent");
                referrer = attribute(line, "http-referrer");
                name = title(line);
                if (name.isEmpty()) name = attribute(line, "tvg-name");
            } else if (line.startsWith("#EXTGRP:")) {
                if (group.isEmpty()) group = line.substring(8).trim();
            } else if (line.startsWith("#EXTVLCOPT:")) {
                String opt = line.substring(11);
                if (opt.startsWith("http-user-agent=")) agent = opt.substring(16).trim();
                else if (opt.startsWith("http-referrer=")) referrer = opt.substring(14).trim();
            } else if (!line.startsWith("#")) {
                if (name != null && isStream(line)) {
                    // "groep;andere groep": de eerste telt.
                    int semi = group.indexOf(';');
                    String g = (semi > 0 ? group.substring(0, semi) : group).trim();
                    out.channels.add(new KlChannel(name.isEmpty() ? line : name, logo, g.isEmpty() ? defaultGroup : g,
                            line, epg, agent, referrer, number));
                }
                name = null;
                logo = group = epg = agent = referrer = "";
                number = 0;
            }
        }
        return out;
    }

    /** Een zender, geen film of aflevering uit de videotheek van de aanbieder. */
    static boolean isStream(String url) {
        String u = url.toLowerCase(Locale.ROOT);
        if (!u.startsWith("http://") && !u.startsWith("https://")) return false;
        return !u.contains("/movie/") && !u.contains("/series/");
    }

    /** De naam achter de komma die niet binnen aanhalingstekens staat. */
    private static String title(String line) {
        boolean quoted = false;
        for (int i = 0; i < line.length(); i++) {
            char c = line.charAt(i);
            if (c == '"') quoted = !quoted;
            else if (c == ',' && !quoted) return line.substring(i + 1).trim();
        }
        return "";
    }

    private static String attribute(String line, String key) {
        Matcher m = ATTRIBUTE.matcher(line);
        while (m.find()) if (m.group(1).equalsIgnoreCase(key)) return m.group(2).trim();
        return "";
    }

    private static int number(String s) {
        try {
            int n = Integer.parseInt(s);
            return n > 0 && n < 100000 ? n : 0;
        } catch (NumberFormatException e) {
            return 0;
        }
    }
}
