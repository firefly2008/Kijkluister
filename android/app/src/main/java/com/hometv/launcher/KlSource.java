package com.hometv.launcher;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.net.URI;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/** Kijkluister: een eigen zenderbron: een M3U-adres, of een Xtream-inlog. Gewone Java, getest in KlSourceTest. */
final class KlSource {
    static final String M3U = "m3u", XTREAM = "xtream";
    static final int MAX = 10, MAX_TEXT = 2000;

    final String id, type, name, url, user, pass, epg;

    KlSource(String id, String type, String name, String url, String user, String pass, String epg) {
        this.id = id;
        this.type = type;
        this.name = name;
        this.url = url;
        this.user = user;
        this.pass = pass;
        this.epg = epg;
    }

    /** De bron uit wat de telefoon stuurt, of null met de reden in {@code why[0]} (bad_url, no_login, too_long). */
    static KlSource from(JSONObject o, String id, String[] why) {
        String type = XTREAM.equals(o.optString("type")) ? XTREAM : M3U;
        String url = o.optString("url", "").trim();
        String user = o.optString("user", "").trim(), pass = o.optString("pass", "").trim();
        String epg = o.optString("epg", "").trim(), name = o.optString("name", "").trim();
        if (url.length() + user.length() + pass.length() + epg.length() + name.length() > MAX_TEXT) {
            why[0] = "too_long";
            return null;
        }
        if (!url.isEmpty() && !url.contains("://")) url = "http://" + url;
        if (!epg.isEmpty() && !epg.contains("://")) epg = "http://" + epg;
        String host = host(url);
        if (host == null || !epg.isEmpty() && host(epg) == null) {
            why[0] = "bad_url";
            return null;
        }
        if (type.equals(XTREAM) && (user.isEmpty() || pass.isEmpty())) {
            why[0] = "no_login";
            return null;
        }
        return new KlSource(id, type, name.isEmpty() ? host : name, url, user, pass, epg);
    }

    /** De servernaam van een http(s)-adres, of null. */
    static String host(String url) {
        String u = url.toLowerCase(Locale.ROOT);
        if (!u.startsWith("http://") && !u.startsWith("https://")) return null;
        int from = u.indexOf("://") + 3, to = from;
        while (to < url.length() && "/?#".indexOf(url.charAt(to)) < 0) to++;
        try {
            // Alleen het voorste stuk: in de rest staan bij IPTV vaak tekens die URI niet lust.
            String host = new URI("http://" + url.substring(from, to)).getHost();
            return host == null || host.isEmpty() ? null : host;
        } catch (java.net.URISyntaxException e) {
            return null;
        }
    }

    JSONObject json() throws JSONException {
        return new JSONObject().put("id", id).put("type", type).put("name", name).put("url", url).put("user", user)
                .put("pass", pass).put("epg", epg);
    }

    static List<KlSource> list(String json) {
        List<KlSource> out = new ArrayList<>();
        try {
            JSONArray a = new JSONArray(json);
            for (int i = 0; i < a.length(); i++) {
                JSONObject o = a.getJSONObject(i);
                KlSource s = from(o, o.getString("id"), new String[1]);
                if (s != null) out.add(s);
            }
        } catch (JSONException e) {
            return out;
        }
        return out;
    }

    static String json(List<KlSource> list) {
        JSONArray a = new JSONArray();
        try {
            for (KlSource s : list) a.put(s.json());
        } catch (JSONException e) {
            throw new IllegalStateException(e);
        }
        return a.toString();
    }
}
