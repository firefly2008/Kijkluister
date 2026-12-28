package com.hometv.launcher;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.Handler;
import android.os.Looper;

import org.json.JSONArray;
import org.json.JSONException;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.HashSet;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Kijkluister: de zenders, de gids en de favorieten. Zenderlijsten en gids staan op schijf en worden op de achtergrond
 * ververst, zodat Live tv meteen iets toont en ook zonder internet opent. Eigen bronnen (met wachtwoord) staan alleen
 * in de afgeschermde opslag van de app en gaan nergens anders heen dan naar de aanbieder zelf.
 *
 * <p>Alles hier op de hoofddraad, behalve het laden zelf op één achtergronddraad.
 */
final class KlStore {
    private static final String FREE_LIST = "https://iptv-org.github.io/iptv/countries/nl.m3u";
    /** Dezelfde lijst, als github.io niet antwoordt. */
    private static final String FREE_LIST_2 = "https://raw.githubusercontent.com/iptv-org/iptv/gh-pages/countries/nl.m3u";
    private static final String GUIDE = "https://raw.githubusercontent.com/firefly2008/kijkluister-epg/main/guide.xml.gz";
    private static final long LIST_AGE = 12 * 3600_000L, GUIDE_AGE = 8 * 3600_000L, MAX_LIST = 80L << 20, MAX_GUIDE = 80L << 20;
    private static final long GUIDE_BACK = 3 * 3600_000L, GUIDE_AHEAD = 36 * 3600_000L;
    private static final String SOURCES = "sources", FAVOURITES = "favourites", FREE = "free_channels", LAST = "last_channel",
            RADIO_FAVOURITES = "radio_favourites";

    private static KlStore instance;

    static synchronized KlStore get(Context ctx) {
        if (instance == null) instance = new KlStore(ctx.getApplicationContext());
        return instance;
    }

    private final Context app;
    private final SharedPreferences prefs;
    private final File dir;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final ExecutorService loader = Executors.newSingleThreadExecutor(r -> {
        Thread t = new Thread(r, "kl-store");
        t.setPriority(Thread.MIN_PRIORITY);
        return t;
    });
    private final List<Runnable> listeners = new ArrayList<>();

    private List<KlChannel> channels = Collections.emptyList();
    private List<String> groups = Collections.emptyList();
    private Map<String, Integer> numbers = Collections.emptyMap();
    private KlEpg epg = new KlEpg();
    private long epgAt;
    private boolean loading;
    private boolean started;
    /** Bron-id naar wat er misging; leeg als alles goed ging. */
    private Map<String, String> errors = Collections.emptyMap();
    private Map<String, Integer> counts = Collections.emptyMap();

    /** Waar de speler doorheen zapt: de lijst waaruit een zender gekozen is. */
    List<KlChannel> queue = Collections.emptyList();
    int queueAt;

    private KlStore(Context app) {
        this.app = app;
        prefs = app.getSharedPreferences("kijkluister", Context.MODE_PRIVATE);
        dir = new File(app.getFilesDir(), "kijkluister");
        dir.mkdirs();
    }

    // ---- Lezen -----------------------------------------------------------------------------------------------------

    List<KlChannel> channels() {
        return channels;
    }

    /** Groepen in volgorde: eigen bronnen, regionaal, vrije zenders. */
    List<String> groups() {
        return groups;
    }

    List<KlChannel> inGroup(String group) {
        List<KlChannel> out = new ArrayList<>();
        for (KlChannel c : channels) if (c.group.equals(group)) out.add(c);
        return out;
    }

    int number(KlChannel c) {
        Integer n = numbers.get(c.id());
        return n == null ? 0 : n;
    }

    KlChannel byNumber(int number) {
        for (KlChannel c : channels) if (number(c) == number) return c;
        return null;
    }

    KlEpg epg() {
        return epg;
    }

    boolean loading() {
        return loading;
    }

    String error(KlSource s) {
        return errors.get(s.id);
    }

    int count(KlSource s) {
        Integer n = counts.get(s.id);
        return n == null ? 0 : n;
    }

    void listen(Runnable l) {
        if (!listeners.contains(l)) listeners.add(l);
    }

    void unlisten(Runnable l) {
        listeners.remove(l);
    }

    private void changed() {
        for (Runnable l : new ArrayList<>(listeners)) l.run();
    }

    // ---- Favorieten ------------------------------------------------------------------------------------------------

    private Set<String> saved(String key) {
        Set<String> out = new LinkedHashSet<>();
        try {
            JSONArray a = new JSONArray(prefs.getString(key, "[]"));
            for (int i = 0; i < a.length(); i++) out.add(a.getString(i));
        } catch (JSONException e) {
            return out;
        }
        return out;
    }

    private Set<String> favourites, radioFavourites;

    private Set<String> favourites() {
        if (favourites == null) favourites = saved(FAVOURITES);
        return favourites;
    }

    Set<String> radioFavourites() {
        if (radioFavourites == null) radioFavourites = saved(RADIO_FAVOURITES);
        return radioFavourites;
    }

    boolean favourite(KlChannel c) {
        return favourites().contains(c.id());
    }

    /** @return of het nu een favoriet is */
    boolean toggleFavourite(KlChannel c) {
        return toggle(favourites(), FAVOURITES, c.id());
    }

    boolean toggleRadioFavourite(String name) {
        return toggle(radioFavourites(), RADIO_FAVOURITES, name);
    }

    private boolean toggle(Set<String> set, String key, String id) {
        boolean on = !set.remove(id);
        if (on) set.add(id);
        prefs.edit().putString(key, new JSONArray(set).toString()).apply();
        changed();
        return on;
    }

    /** In de volgorde waarin ze gekozen zijn. */
    List<KlChannel> favouriteChannels() {
        Map<String, KlChannel> byId = new HashMap<>();
        for (KlChannel c : channels) byId.putIfAbsent(c.id(), c);
        List<KlChannel> out = new ArrayList<>();
        for (String id : favourites()) if (byId.containsKey(id)) out.add(byId.get(id));
        return out;
    }

    String last() {
        return prefs.getString(LAST, "");
    }

    void setLast(KlChannel c) {
        prefs.edit().putString(LAST, c.id()).apply();
    }

    /** Waar een eigen video gebleven was, in ms. */
    long resume(String key) {
        return prefs.getLong("resume:" + key, 0);
    }

    void setResume(String key, long ms) {
        if (ms <= 0) prefs.edit().remove("resume:" + key).apply();
        else prefs.edit().putLong("resume:" + key, ms).apply();
    }

    // ---- Bronnen ---------------------------------------------------------------------------------------------------

    List<KlSource> sources() {
        return KlSource.list(prefs.getString(SOURCES, "[]"));
    }

    boolean freeOn() {
        return prefs.getBoolean(FREE, true);
    }

    void setFree(boolean on) {
        prefs.edit().putBoolean(FREE, on).apply();
        reload(false);
    }

    /** Vanaf elke draad. False als er geen plaats meer is. */
    synchronized boolean addSource(KlSource s) {
        List<KlSource> list = sources();
        if (list.size() >= KlSource.MAX) return false;
        list.add(s);
        boolean ok = prefs.edit().putString(SOURCES, KlSource.json(list)).commit();
        if (ok) main.post(() -> reload(false));
        return ok;
    }

    synchronized void removeSource(KlSource s) {
        List<KlSource> list = sources();
        list.removeIf(x -> x.id.equals(s.id));
        prefs.edit().putString(SOURCES, KlSource.json(list)).apply();
        File f = listFile(s.id);
        f.delete();
        new File(f.getPath() + ".groups").delete();
        reload(false);
    }

    // ---- Laden -----------------------------------------------------------------------------------------------------

    /** Eerste keer: laden. Later: verversen als lijst of gids oud is. */
    void ensure() {
        if (!started) reload(false);
        else if (!loading && System.currentTimeMillis() - epgAt > GUIDE_AGE) reload(false);
    }

    private volatile int generation;

    void reload(boolean fresh) {
        started = true;
        loading = true;
        int mine = ++generation;
        List<KlSource> sources = sources();
        boolean free = freeOn();
        KlImages.get(app).retryFailed();
        changed();
        loader.execute(() -> {
            // Eerst wat er op schijf staat, dan pas het net op.
            if (mine != generation) return;
            Loaded disk = load(sources, free, false, false);
            publish(mine, disk, false);
            Loaded net = load(sources, free, true, fresh);
            if (mine != generation) return;
            publish(mine, net, false);
            net.epg = guide(net, sources, fresh);
            publish(mine, net, true);
        });
    }

    private static final class Loaded {
        final List<KlChannel> channels = new ArrayList<>();
        final Map<String, String> errors = new HashMap<>();
        final Map<String, Integer> counts = new HashMap<>();
        final List<String> guides = new ArrayList<>();
        KlEpg epg;
    }

    private void publish(int mine, Loaded l, boolean last) {
        LinkedHashSet<String> names = new LinkedHashSet<>();
        for (KlChannel c : l.channels) names.add(c.group);
        Map<String, Integer> nums = KlNumbers.of(l.channels);
        List<String> groupList = new ArrayList<>(names);
        main.post(() -> {
            if (mine != generation) return;
            channels = Collections.unmodifiableList(l.channels);
            groups = groupList;
            numbers = nums;
            errors = l.errors;
            counts = l.counts;
            if (l.epg != null && (!l.epg.isEmpty() || epg.isEmpty())) epg = l.epg;
            if (last) {
                loading = false;
                epgAt = System.currentTimeMillis();
            }
            changed();
        });
    }

    private File listFile(String id) {
        return new File(dir, "list-" + KlImages.hash(id));
    }

    private Loaded load(List<KlSource> sources, boolean free, boolean network, boolean fresh) {
        Loaded out = new Loaded();
        String other = app.getString(R.string.kl_group_other);
        Set<String> seen = new HashSet<>();
        for (KlSource s : sources) {
            File f = listFile(s.id);
            try {
                if (network && (fresh || old(f, LIST_AGE))) {
                    if (s.type.equals(KlSource.XTREAM)) KlXtream.fetch(s, f);
                    else KlHttp.file(s.url, f, MAX_LIST);
                }
            } catch (IOException | RuntimeException e) {
                out.errors.put(s.id, String.valueOf(e.getMessage()));
            }
            if (!f.exists()) continue;
            try {
                List<KlChannel> list;
                if (s.type.equals(KlSource.XTREAM)) {
                    list = KlXtream.read(s, f, other);
                    out.guides.add(s.epg.isEmpty() ? KlXtream.guide(s) : s.epg);
                } else {
                    KlM3u m = m3u(f, other);
                    if (!m.valid || m.channels.isEmpty()) throw new IOException("geen zenders");
                    list = m.channels;
                    String guide = s.epg.isEmpty() ? m.guideUrl : s.epg;
                    if (!guide.isEmpty()) out.guides.add(guide);
                }
                out.counts.put(s.id, list.size());
                for (KlChannel c : list) if (seen.add(c.id())) out.channels.add(c);
            } catch (IOException | RuntimeException e) {
                out.errors.put(s.id, String.valueOf(e.getMessage()));
                f.delete();
            }
        }
        String regional = app.getString(R.string.kl_group_regional);
        for (String[] r : KlDutch.REGIONAL_TV) {
            if (seen.add(r[1])) out.channels.add(new KlChannel(r[0], r[2], regional, r[1], r[3]));
        }
        if (free) {
            File f = listFile("free-nl");
            if (network && (fresh || old(f, LIST_AGE))) {
                try {
                    KlHttp.file(FREE_LIST, f, MAX_LIST);
                } catch (IOException e) {
                    try {
                        KlHttp.file(FREE_LIST_2, f, MAX_LIST);
                    } catch (IOException ignored) {
                        // De vorige lijst blijft.
                    }
                }
            }
            String name = app.getString(R.string.kl_group_free);
            Set<String> have = new HashSet<>();
            for (KlChannel c : out.channels) if (c.group.equals(regional)) have.add(KlEpg.idKey(c.epgId));
            try {
                if (f.exists()) {
                    for (KlChannel c : m3u(f, name).channels) {
                        // Alles in één groep, zonder de regionale zenders die er al staan.
                        if (!c.epgId.isEmpty() && have.contains(KlEpg.idKey(c.epgId)) || !seen.add(c.id())) continue;
                        out.channels.add(new KlChannel(KlNames.clean(c.name), c.logo, name, c.url, c.epgId, c.userAgent,
                                c.referrer, 0));
                    }
                }
            } catch (IOException e) {
                f.delete();
            }
        }
        out.guides.add(GUIDE);
        return out;
    }

    private static KlM3u m3u(File f, String group) throws IOException {
        try (InputStreamReader in = new InputStreamReader(KlHttp.unzip(new FileInputStream(f)), "UTF-8")) {
            return KlM3u.parse(in, group);
        }
    }

    private static boolean old(File f, long age) {
        long d = System.currentTimeMillis() - f.lastModified();
        return !f.exists() || d > age || d < 0;
    }

    private KlEpg guide(Loaded l, List<KlSource> sources, boolean fresh) {
        KlEpg all = new KlEpg();
        long now = System.currentTimeMillis();
        for (String url : l.guides) {
            File f = new File(dir, "guide-" + KlImages.hash(url));
            try {
                if (fresh || old(f, GUIDE_AGE)) KlHttp.file(url, f, MAX_GUIDE);
            } catch (IOException | RuntimeException e) {
                // De vorige gids is vaak nog goed voor een dag.
            }
            if (!f.exists()) continue;
            try (InputStream in = new FileInputStream(f)) {
                all.addAll(KlEpg.parse(in, l.channels, now - GUIDE_BACK, now + GUIDE_AHEAD));
            } catch (IOException | RuntimeException e) {
                f.delete();
            }
        }
        return all;
    }
}
