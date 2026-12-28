package com.hometv.launcher;

import android.net.Uri;
import android.util.JsonReader;
import android.util.JsonToken;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/** Kijkluister: zenders van een aanbieder met een Xtream-inlog (server, gebruikersnaam en wachtwoord). */
final class KlXtream {
    private KlXtream() {}

    private static final long MAX = 60L * 1024 * 1024;

    static String api(KlSource s, String action) {
        return base(s.url) + "/player_api.php?username=" + Uri.encode(s.user) + "&password=" + Uri.encode(s.pass)
                + "&action=" + action;
    }

    static String guide(KlSource s) {
        return base(s.url) + "/xmltv.php?username=" + Uri.encode(s.user) + "&password=" + Uri.encode(s.pass);
    }

    static String base(String url) {
        String u = url.trim();
        while (u.endsWith("/")) u = u.substring(0, u.length() - 1);
        return u;
    }

    /** Haalt groepen en zenders op naar twee bestanden naast {@code cache}. */
    static void fetch(KlSource s, File cache) throws IOException {
        KlHttp.file(api(s, "get_live_categories"), new File(cache.getPath() + ".groups"), MAX);
        KlHttp.file(api(s, "get_live_streams"), cache, MAX);
    }

    static List<KlChannel> read(KlSource s, File cache, String otherGroup) throws IOException {
        Map<String, String> groups = new HashMap<>();
        rows(new File(cache.getPath() + ".groups"), row -> groups.put(row.get("category_id"), row.get("category_name")));
        List<KlChannel> out = new ArrayList<>();
        String live = base(s.url) + "/live/" + Uri.encode(s.user) + "/" + Uri.encode(s.pass) + "/";
        rows(cache, row -> {
            String id = row.get("stream_id"), name = row.get("name");
            if (id == null || name == null || out.size() >= KlM3u.MAX_CHANNELS) return;
            String group = groups.get(row.get("category_id"));
            int number = 0;
            try {
                number = Integer.parseInt(String.valueOf(row.get("num")));
            } catch (NumberFormatException ignored) {
                // Geen nummer.
            }
            out.add(new KlChannel(name.trim(), row.get("stream_icon"), group == null || group.isEmpty() ? otherGroup
                    : group.trim(), live + id + ".ts", row.get("epg_channel_id"), "", "", number));
        });
        if (out.isEmpty()) throw new IOException("geen zenders");
        return out;
    }

    private interface Row {
        void on(Map<String, String> row);
    }

    /** Een JSON-lijst van platte objecten, regel voor regel, zodat een grote lijst niet in het geheugen hoeft. */
    private static void rows(File f, Row to) throws IOException {
        try (JsonReader r = new JsonReader(new InputStreamReader(KlHttp.unzip(new FileInputStream(f)), "UTF-8"))) {
            r.setLenient(true);
            if (r.peek() != JsonToken.BEGIN_ARRAY) throw new IOException("inlog geweigerd");
            r.beginArray();
            while (r.hasNext()) {
                Map<String, String> row = new HashMap<>();
                r.beginObject();
                while (r.hasNext()) {
                    String key = r.nextName();
                    JsonToken t = r.peek();
                    if (t == JsonToken.STRING || t == JsonToken.NUMBER) row.put(key, r.nextString());
                    else r.skipValue();
                }
                r.endObject();
                to.on(row);
            }
            r.endArray();
        } catch (IllegalStateException e) {
            throw new IOException("onleesbaar antwoord", e);
        }
    }
}
