package com.hometv.launcher;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.os.Handler;
import android.os.Looper;
import android.util.LruCache;

import java.io.File;
import java.io.IOException;
import java.math.BigInteger;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.LinkedBlockingDeque;
import java.util.concurrent.ThreadPoolExecutor;
import java.util.concurrent.TimeUnit;

/** Kijkluister: zenderlogo's, verkleind in het geheugen en op schijf bewaard. Het laatst gevraagde logo gaat voor. */
final class KlImages {
    private static final int MEMORY = 10 * 1024 * 1024, MAX_FILE = 3 * 1024 * 1024;
    private static final long MAX_DISK = 60L * 1024 * 1024;
    private static KlImages instance;

    static synchronized KlImages get(Context ctx) {
        if (instance == null) instance = new KlImages(ctx.getApplicationContext());
        return instance;
    }

    private final File dir;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final LruCache<String, Bitmap> memory = new LruCache<String, Bitmap>(MEMORY) {
        @Override
        protected int sizeOf(String key, Bitmap b) {
            return b.getByteCount();
        }
    };
    private final Set<String> failed = new HashSet<>();
    private final Map<String, List<Runnable>> waiting = new HashMap<>();
    private final ThreadPoolExecutor pool = new ThreadPoolExecutor(3, 3, 20, TimeUnit.SECONDS,
            new LinkedBlockingDeque<Runnable>() {
                @Override
                public boolean offer(Runnable r) {
                    return offerFirst(r);
                }
            }, r -> {
                Thread t = new Thread(r, "kl-logo");
                t.setPriority(Thread.MIN_PRIORITY);
                return t;
            });

    private KlImages(Context app) {
        pool.allowCoreThreadTimeOut(true);
        dir = new File(app.getCacheDir(), "kl-logos");
        dir.mkdirs();
        pool.execute(this::prune);
    }

    /** Het logo als het er al is; anders null, en {@code ready} (op de hoofddraad) zodra het er is. */
    Bitmap bitmap(String url, int px, Runnable ready) {
        if (url == null || !url.startsWith("http")) return null;
        Bitmap b = memory.get(url);
        if (b != null || failed.contains(url)) return b;
        List<Runnable> list = waiting.get(url);
        if (list != null) {
            if (!list.contains(ready)) list.add(ready);
            return null;
        }
        list = new ArrayList<>(1);
        list.add(ready);
        waiting.put(url, list);
        pool.execute(() -> {
            Bitmap loaded = load(url, px);
            main.post(() -> {
                if (loaded == null) failed.add(url);
                else memory.put(url, loaded);
                List<Runnable> all = waiting.remove(url);
                if (loaded != null && all != null) for (Runnable r : all) r.run();
            });
        });
        return null;
    }

    /** Opnieuw proberen wat eerder mislukte (na een verse lijst). */
    void retryFailed() {
        failed.clear();
    }

    private Bitmap load(String url, int px) {
        File f = new File(dir, hash(url));
        try {
            if (!f.exists()) KlHttp.file(url, f, MAX_FILE);
            BitmapFactory.Options o = new BitmapFactory.Options();
            o.inJustDecodeBounds = true;
            BitmapFactory.decodeFile(f.getPath(), o);
            if (o.outWidth <= 0) {
                // Geen plaatje (een foutpagina): bewaar niets.
                f.delete();
                return null;
            }
            int sample = 1;
            while (Math.max(o.outWidth, o.outHeight) / (sample * 2) >= px) sample *= 2;
            o.inJustDecodeBounds = false;
            o.inSampleSize = sample;
            Bitmap b = BitmapFactory.decodeFile(f.getPath(), o);
            if (b == null) return null;
            float s = px / (float) Math.max(b.getWidth(), b.getHeight());
            if (s >= 1f) return b;
            return Bitmap.createScaledBitmap(b, Math.max(1, Math.round(b.getWidth() * s)),
                    Math.max(1, Math.round(b.getHeight() * s)), true);
        } catch (IOException | RuntimeException | OutOfMemoryError e) {
            return null;
        }
    }

    /** Te vol: de oudste helft weg. */
    private void prune() {
        File[] files = dir.listFiles();
        if (files == null) return;
        long total = 0;
        for (File f : files) total += f.length();
        if (total < MAX_DISK) return;
        java.util.Arrays.sort(files, (a, b) -> Long.compare(a.lastModified(), b.lastModified()));
        for (int i = 0; i < files.length / 2; i++) files[i].delete();
    }

    static String hash(String s) {
        try {
            byte[] d = MessageDigest.getInstance("SHA-256").digest(s.getBytes(StandardCharsets.UTF_8));
            return new BigInteger(1, d).toString(36).substring(0, 24);
        } catch (NoSuchAlgorithmException e) {
            throw new IllegalStateException(e);
        }
    }
}
