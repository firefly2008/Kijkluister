package com.hometv.launcher;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;

import androidx.annotation.OptIn;
import androidx.media3.common.AudioAttributes;
import androidx.media3.common.C;
import androidx.media3.common.Format;
import androidx.media3.common.MediaItem;
import androidx.media3.common.MimeTypes;
import androidx.media3.common.PlaybackException;
import androidx.media3.common.Player;
import androidx.media3.common.TrackSelectionOverride;
import androidx.media3.common.Tracks;
import androidx.media3.common.util.UnstableApi;
import androidx.media3.datasource.DefaultDataSource;
import androidx.media3.datasource.DefaultHttpDataSource;
import androidx.media3.exoplayer.ExoPlayer;
import androidx.media3.exoplayer.source.DefaultMediaSourceFactory;
import androidx.media3.ui.PlayerView;

import java.text.DateFormat;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Date;
import java.util.List;
import java.util.Locale;

/**
 * Kijkluister: de speler voor live tv en eigen video's.
 *
 * <p>Live: op en neer (en zender op/neer) zappen, cijfers kiezen een kanaal, OK toont de infobalk, links de
 * zenderlijst en rechts (of Menu) audio en ondertitels. Eigen video: links en rechts spoelen, OK
 * pauzeert, omlaag kiest audio en ondertitels; een volgende keer gaat hij verder waar je was.
 */
@OptIn(markerClass = UnstableApi.class)
public final class KlPlayerActivity extends Activity {
    static final String EXTRA_VIDEO = "video", EXTRA_TITLE = "title", EXTRA_KEY = "key";

    private static final int BAR_MS = 5000, DIGIT_MS = 1600, RETRY_MS = 2500, MAX_RETRY = 4;
    private static final long BACK_MS = 10_000, AHEAD_MS = 30_000;

    private final Handler main = new Handler(Looper.getMainLooper());
    private KlStore store;
    private DateFormat clock;
    private ExoPlayer player;
    private DefaultHttpDataSource.Factory http;
    private PlayerView view;
    private FrameLayout root;

    private boolean live;
    private Uri video;
    private String videoTitle = "", videoKey = "";

    private List<KlChannel> queue = Collections.emptyList();
    private int at;
    /** De adressen en soorten die nog geprobeerd kunnen worden voor deze zender. */
    private List<MediaItem> tries = Collections.emptyList();
    private int tryAt, retries;
    private boolean broken;

    private View bar;
    private TextView barTop, barTitle, barSub, barRight, message, digitsView;
    private FrameLayout progress;
    private KlListView overlay;
    private View overlayBox;
    private TextView overlayTitle;
    private Runnable overlayOk;
    private String digits = "";
    private boolean okLong;

    private final Runnable hideBar = () -> bar.setVisibility(View.GONE);
    private final Runnable jump = this::jumpNow;
    private final Runnable retry = this::prepare;
    private final Runnable tick = new Runnable() {
        @Override
        public void run() {
            fillBar();
            main.postDelayed(this, 1000);
        }
    };

    static Intent video(Context ctx, Uri uri, String title, String key) {
        return new Intent(ctx, KlPlayerActivity.class).putExtra(EXTRA_VIDEO, uri.toString()).putExtra(EXTRA_TITLE, title)
                .putExtra(EXTRA_KEY, key);
    }

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        store = KlStore.get(this);
        clock = android.text.format.DateFormat.getTimeFormat(this);
        String v = getIntent().getStringExtra(EXTRA_VIDEO);
        live = v == null;
        if (live) {
            queue = store.queue;
            at = store.queueAt;
            // Na een herstart van de app is de lijst weg: terug naar de zenders.
            if (queue.isEmpty() || at >= queue.size()) {
                finish();
                return;
            }
        } else {
            video = Uri.parse(v);
            videoTitle = String.valueOf(getIntent().getStringExtra(EXTRA_TITLE));
            videoKey = String.valueOf(getIntent().getStringExtra(EXTRA_KEY));
        }
        Ui.init(this, Config.load(this).motion);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        build();
        setContentView(root);
        root.setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }

    // ---- Beeld -------------------------------------------------------------------------------------------------------

    private void build() {
        root = new FrameLayout(this);
        root.setBackgroundColor(0xFF000000);
        view = new PlayerView(this);
        view.setUseController(false);
        view.setShowBuffering(PlayerView.SHOW_BUFFERING_WHEN_PLAYING);
        view.setKeepContentOnPlayerReset(false);
        view.setFocusable(false);
        root.addView(view, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT));

        LinearLayout b = PaneParts.column(this);
        b.setPadding(Ui.px(40), Ui.px(26), Ui.px(40), Ui.px(30));
        b.setBackground(Ui.round(Ui.MENU_BG, Ui.RADIUS_XL));
        LinearLayout head = PaneParts.across(this);
        barTop = Ui.line(this, Ui.T_BODY, Ui.TEXT_2, Ui.MEDIUM);
        head.addView(barTop, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        barRight = Ui.line(this, Ui.T_BODY, Ui.TEXT_2, Ui.REGULAR);
        head.addView(barRight);
        b.addView(head, PaneParts.wide(0));
        barTitle = Ui.line(this, 38, Ui.TEXT_1, Ui.display(Ui.REGULAR));
        b.addView(barTitle, PaneParts.wide(12));
        progress = PaneParts.bar(this, Ui.ACCENT);
        LinearLayout.LayoutParams p = PaneParts.wide(18);
        p.height = Ui.px(6);
        b.addView(progress, p);
        barSub = Ui.line(this, Ui.T_SMALL, Ui.TEXT_2, Ui.REGULAR);
        b.addView(barSub, PaneParts.wide(16));
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT, Gravity.BOTTOM);
        lp.setMargins(Ui.px(Ui.SAFE_X), 0, Ui.px(Ui.SAFE_X), Ui.px(Ui.SAFE_Y));
        root.addView(b, lp);
        bar = b;
        bar.setVisibility(View.GONE);

        message = Ui.text(this, Ui.T_H2, Ui.TEXT_1, Ui.REGULAR);
        message.setGravity(Gravity.CENTER);
        message.setLineSpacing(0f, 1.4f);
        message.setPadding(Ui.px(48), Ui.px(36), Ui.px(48), Ui.px(36));
        message.setBackground(Ui.round(Ui.MENU_BG, Ui.RADIUS_XL));
        message.setVisibility(View.GONE);
        root.addView(message, new FrameLayout.LayoutParams(Ui.px(1000), ViewGroup.LayoutParams.WRAP_CONTENT, Gravity.CENTER));

        digitsView = Ui.line(this, 64, Ui.TEXT_1, Ui.MEDIUM);
        digitsView.setPadding(Ui.px(30), Ui.px(16), Ui.px(30), Ui.px(16));
        digitsView.setBackground(Ui.round(Ui.MENU_BG, Ui.RADIUS_L));
        digitsView.setVisibility(View.GONE);
        FrameLayout.LayoutParams dlp = new FrameLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
                ViewGroup.LayoutParams.WRAP_CONTENT, Gravity.TOP | Gravity.END);
        dlp.setMargins(0, Ui.px(Ui.SAFE_Y), Ui.px(Ui.SAFE_X), 0);
        root.addView(digitsView, dlp);
    }

    private void showBar() {
        fillBar();
        bar.setVisibility(View.VISIBLE);
        main.removeCallbacks(hideBar);
        // Een gepauzeerde video houdt zijn balk.
        if (live || player != null && player.getPlayWhenReady()) main.postDelayed(hideBar, BAR_MS);
    }

    private void fillBar() {
        if (live) {
            KlChannel c = queue.get(at);
            long t = System.currentTimeMillis();
            List<KlEpg.Show> shows = store.epg().from(c, t, 2);
            KlEpg.Show now = shows.isEmpty() || shows.get(0).start > t ? null : shows.get(0);
            KlEpg.Show next = now == null ? (shows.isEmpty() ? null : shows.get(0)) : shows.size() > 1 ? shows.get(1) : null;
            int n = store.number(c);
            barTop.setText((n > 0 ? n + "  " : "") + c.name + (store.favourite(c) ? "  ♥" : ""));
            barRight.setText(clock.format(new Date(t)));
            barTitle.setText(now == null ? c.name : now.title);
            progress.setVisibility(now == null ? View.INVISIBLE : View.VISIBLE);
            if (now != null) PaneParts.setBar(progress, now.progress(t));
            barSub.setText(next != null ? getString(R.string.kl_next, clock.format(new Date(next.start)), next.title)
                    : getString(R.string.kl_bar_live_help));
        } else if (player != null) {
            long d = player.getDuration(), p = player.getCurrentPosition();
            barTop.setText(getString(player.getPlayWhenReady() ? R.string.kl_video_playing : R.string.kl_video_paused));
            barRight.setText(clock.format(new Date()));
            barTitle.setText(videoTitle);
            boolean known = d != C.TIME_UNSET && d > 0;
            PaneParts.setBar(progress, known ? p / (float) d : 0f);
            barSub.setText(span(p) + (known ? " / " + span(d) : "") + "   ·   " + getString(R.string.kl_bar_video_help));
        }
    }

    static String span(long ms) {
        long s = Math.max(0, ms) / 1000;
        return s >= 3600 ? String.format(Locale.ROOT, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60)
                : String.format(Locale.ROOT, "%d:%02d", s / 60, s % 60);
    }

    private void say(CharSequence s) {
        message.setText(s);
        message.setVisibility(s == null ? View.GONE : View.VISIBLE);
    }

    // ---- Afspelen ----------------------------------------------------------------------------------------------------

    @Override
    protected void onStart() {
        super.onStart();
        if (root == null) return;
        KlRadio.get(this).stop();
        http = new DefaultHttpDataSource.Factory().setAllowCrossProtocolRedirects(true).setConnectTimeoutMs(10_000)
                .setReadTimeoutMs(15_000);
        player = new ExoPlayer.Builder(this)
                .setMediaSourceFactory(new DefaultMediaSourceFactory(new DefaultDataSource.Factory(this, http)))
                .setAudioAttributes(new AudioAttributes.Builder().setUsage(C.USAGE_MEDIA)
                        .setContentType(C.AUDIO_CONTENT_TYPE_MOVIE).build(), true)
                .setSeekBackIncrementMs(BACK_MS).setSeekForwardIncrementMs(AHEAD_MS)
                .build();
        player.addListener(listener);
        view.setPlayer(player);
        if (live) {
            tune(at);
        } else {
            player.setMediaItem(MediaItem.fromUri(video), Math.max(0, store.resume(videoKey) - 3000));
            player.prepare();
            player.play();
            showBar();
        }
        main.postDelayed(tick, 1000);
    }

    @Override
    protected void onStop() {
        super.onStop();
        main.removeCallbacksAndMessages(null);
        if (player == null) return;
        if (!live) keepPlace();
        view.setPlayer(null);
        player.release();
        player = null;
    }

    private void keepPlace() {
        long d = player.getDuration(), p = player.getCurrentPosition();
        // Aan het begin of zo goed als klaar: volgende keer weer vanaf het begin.
        boolean done = player.getPlaybackState() == Player.STATE_ENDED || d != C.TIME_UNSET && p > d - Math.max(30_000, d / 20);
        store.setResume(videoKey, done || p < 30_000 ? 0 : p);
    }

    private void tune(int index) {
        at = index;
        store.queueAt = at;
        KlChannel c = queue.get(at);
        store.setLast(c);
        http.setUserAgent(c.userAgent.isEmpty() ? KlHttp.AGENT : c.userAgent);
        http.setDefaultRequestProperties(c.referrer.isEmpty() ? Collections.emptyMap()
                : Collections.singletonMap("Referer", c.referrer));
        tries = tries(c.url);
        tryAt = 0;
        retries = 0;
        prepare();
        showBar();
    }

    /** Eerst zoals het adres eruitziet, dan de andere soort; bij Xtream ook het andere adres. */
    static List<MediaItem> tries(String url) {
        List<MediaItem> out = new ArrayList<>();
        MediaItem hls = new MediaItem.Builder().setUri(url).setMimeType(MimeTypes.APPLICATION_M3U8).build();
        MediaItem plain = MediaItem.fromUri(url);
        String u = url.toLowerCase(Locale.ROOT);
        if (u.contains("m3u8") || u.contains("m3u")) {
            out.add(hls);
        } else {
            out.add(plain);
            if (u.contains("/live/") && u.endsWith(".ts")) {
                out.add(new MediaItem.Builder().setUri(url.substring(0, url.length() - 3) + ".m3u8")
                        .setMimeType(MimeTypes.APPLICATION_M3U8).build());
            } else {
                out.add(hls);
            }
        }
        return out;
    }

    private void prepare() {
        main.removeCallbacks(retry);
        if (player == null) return;
        broken = false;
        say(null);
        if (live) player.setMediaItem(tries.get(tryAt));
        player.prepare();
        player.play();
    }

    private final Player.Listener listener = new Player.Listener() {
        @Override
        public void onPlayerError(PlaybackException e) {
            if (!live) {
                broken = true;
                say(getString(R.string.kl_video_broken, videoTitle));
                return;
            }
            if (e.errorCode == PlaybackException.ERROR_CODE_BEHIND_LIVE_WINDOW) {
                player.seekToDefaultPosition();
                player.prepare();
                return;
            }
            // De andere soort helpt alleen als de zender nog nooit gespeeld heeft; daarna is het een hapering.
            if (retries == 0 && tryAt + 1 < tries.size()) {
                tryAt++;
                prepare();
                return;
            }
            if (retries++ < MAX_RETRY) {
                main.postDelayed(retry, RETRY_MS);
                return;
            }
            broken = true;
            say(getString(R.string.kl_channel_broken, queue.get(at).name));
        }

        @Override
        public void onPlaybackStateChanged(int state) {
            if (state == Player.STATE_READY) {
                retries = 1;
                say(null);
            } else if (state == Player.STATE_ENDED) {
                if (!live) finish();
                // Een live zender houdt niet op: opnieuw verbinden.
                else if (retries++ < MAX_RETRY) main.postDelayed(retry, RETRY_MS);
            }
        }
    };

    private void zap(int by) {
        if (queue.size() < 2) return;
        tune(((at + by) % queue.size() + queue.size()) % queue.size());
    }

    private void jumpNow() {
        int number = digits.isEmpty() ? 0 : Integer.parseInt(digits);
        digits = "";
        digitsView.setVisibility(View.GONE);
        KlChannel c = store.byNumber(number);
        if (c == null) {
            say(getString(R.string.kl_no_channel, number));
            main.postDelayed(() -> {
                if (!broken) say(null);
            }, 1800);
            return;
        }
        int i = queue.indexOf(c);
        if (i < 0) {
            queue = store.channels();
            store.queue = queue;
            i = queue.indexOf(c);
        }
        if (i >= 0) tune(i);
    }

    // ---- Lijsten over het beeld --------------------------------------------------------------------------------------

    private void openOverlay(CharSequence title, KlListView.Source rows, int selected, boolean right, float rowH, Runnable ok) {
        closeOverlay();
        LinearLayout box = PaneParts.column(this);
        box.setBackground(Ui.round(Ui.MENU_BG, Ui.RADIUS_XL));
        box.setPadding(Ui.px(26), Ui.px(28), Ui.px(26), Ui.px(26));
        overlayTitle = Ui.line(this, Ui.T_H3, Ui.TEXT_1, Ui.MEDIUM);
        overlayTitle.setText(title);
        box.addView(overlayTitle, PaneParts.wide(0));
        overlay = new KlListView(this, rowH, "kl-overlay", true, null);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f);
        lp.topMargin = Ui.px(18);
        box.addView(overlay, lp);
        FrameLayout.LayoutParams blp = new FrameLayout.LayoutParams(Ui.px(700), ViewGroup.LayoutParams.MATCH_PARENT,
                right ? Gravity.END : Gravity.START);
        blp.setMargins(Ui.px(Ui.SAFE_Y), Ui.px(Ui.SAFE_Y), Ui.px(Ui.SAFE_Y), Ui.px(Ui.SAFE_Y));
        root.addView(box, blp);
        overlayBox = box;
        overlayOk = ok;
        overlay.setSource(rows);
        overlay.select(selected, false);
        overlay.requestFocus();
        bar.setVisibility(View.GONE);
    }

    private void closeOverlay() {
        if (overlayBox != null) root.removeView(overlayBox);
        overlayBox = null;
        overlay = null;
    }

    private void openChannels() {
        List<KlChannel> list = queue;
        openOverlay(getString(R.string.kl_channels), new KlListView.Source() {
            @Override
            public int count() {
                return list.size();
            }

            @Override
            public void bind(int i, KlListView.Row row) {
                KlChannel c = list.get(i);
                KlEpg.Show now = store.epg().now(c, System.currentTimeMillis());
                row.title = store.number(c) + "  " + c.name;
                row.sub = now == null ? null : now.title;
                row.logo = c.logo;
                row.initials = KlNames.initials(c.name);
                row.heart = store.favourite(c);
                row.active = i == at;
            }
        }, at, false, 92, () -> {
            int to = overlay.selected();
            closeOverlay();
            if (to != at || broken) tune(to);
        });
    }

    private static final class Track {
        String label;
        boolean on;
        Tracks.Group group;
        int index;
    }

    /** Audio en ondertitels samen in één lijst. */
    private void openTracks() {
        if (player == null) return;
        List<Track> all = new ArrayList<>();
        boolean text = false;
        for (Tracks.Group g : player.getCurrentTracks().getGroups()) {
            if (g.getType() != C.TRACK_TYPE_AUDIO && g.getType() != C.TRACK_TYPE_TEXT) continue;
            for (int i = 0; i < g.length; i++) {
                if (!g.isTrackSupported(i)) continue;
                Track t = new Track();
                t.group = g;
                t.index = i;
                t.on = g.isTrackSelected(i);
                boolean audio = g.getType() == C.TRACK_TYPE_AUDIO;
                t.label = getString(audio ? R.string.kl_audio : R.string.kl_subtitle, name(g.getTrackFormat(i), all.size() + 1));
                if (!audio) text |= t.on;
                all.add(t);
            }
        }
        Track off = new Track();
        off.label = getString(R.string.kl_subtitles_off);
        off.on = !text;
        all.add(off);
        openOverlay(getString(R.string.kl_tracks), new KlListView.Source() {
            @Override
            public int count() {
                return all.size();
            }

            @Override
            public void bind(int i, KlListView.Row row) {
                row.title = all.get(i).label;
                row.active = all.get(i).on;
                row.right = all.get(i).on ? "✓" : null;
            }
        }, 0, true, 68, () -> {
            Track t = all.get(overlay.selected());
            closeOverlay();
            if (player == null) return;
            androidx.media3.common.TrackSelectionParameters.Builder p = player.getTrackSelectionParameters().buildUpon();
            if (t.group == null) {
                p.setTrackTypeDisabled(C.TRACK_TYPE_TEXT, true);
            } else {
                p.setTrackTypeDisabled(t.group.getType(), false);
                p.setOverrideForType(new TrackSelectionOverride(t.group.getMediaTrackGroup(), t.index));
            }
            player.setTrackSelectionParameters(p.build());
        });
    }

    private static String name(Format f, int n) {
        if (f.label != null && !f.label.isEmpty()) return f.label;
        if (f.language != null && !f.language.equals(C.LANGUAGE_UNDETERMINED)) {
            String l = Locale.forLanguageTag(f.language).getDisplayLanguage();
            if (!l.isEmpty()) return Character.toUpperCase(l.charAt(0)) + l.substring(1);
        }
        return String.valueOf(n);
    }

    // ---- Toetsen -----------------------------------------------------------------------------------------------------

    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        int code = e.getKeyCode();
        boolean down = e.getAction() == KeyEvent.ACTION_DOWN;
        switch (code) {
            case KeyEvent.KEYCODE_VOLUME_UP:
            case KeyEvent.KEYCODE_VOLUME_DOWN:
            case KeyEvent.KEYCODE_VOLUME_MUTE:
                return super.dispatchKeyEvent(e);
            case KeyEvent.KEYCODE_BACK:
            case KeyEvent.KEYCODE_ESCAPE:
            case KeyEvent.KEYCODE_BUTTON_B:
                if (!down && !e.isCanceled()) back();
                return true;
            case KeyEvent.KEYCODE_DPAD_CENTER:
            case KeyEvent.KEYCODE_ENTER:
            case KeyEvent.KEYCODE_NUMPAD_ENTER:
            case KeyEvent.KEYCODE_BUTTON_A:
                // OK bij loslaten; ingedrukt houden opent audio en ondertitels.
                if (down) {
                    if (e.getRepeatCount() == 0) okLong = false;
                    else if (!okLong && overlay == null) {
                        okLong = true;
                        openTracks();
                    }
                } else if (!okLong) {
                    ok();
                }
                return true;
            default:
                if (down && key(code, e.getRepeatCount())) return true;
                return super.dispatchKeyEvent(e);
        }
    }

    private void back() {
        if (overlay != null) closeOverlay();
        else if (bar.getVisibility() == View.VISIBLE && !broken && (live || player != null && player.getPlayWhenReady()))
            bar.setVisibility(View.GONE);
        else finish();
    }

    private void ok() {
        if (overlay != null) {
            if (overlay.count() > 0) overlayOk.run();
            return;
        }
        if (broken) {
            retries = 0;
            tryAt = 0;
            prepare();
            return;
        }
        if (live) {
            if (digits.isEmpty()) {
                if (bar.getVisibility() == View.VISIBLE) bar.setVisibility(View.GONE);
                else showBar();
            } else {
                main.removeCallbacks(jump);
                jumpNow();
            }
            return;
        }
        pause(player != null && player.getPlayWhenReady());
    }

    private void pause(boolean on) {
        if (player == null) return;
        player.setPlayWhenReady(!on);
        showBar();
    }

    private void seek(long by) {
        if (player == null) return;
        long d = player.getDuration(), to = Math.max(0, player.getCurrentPosition() + by);
        player.seekTo(d == C.TIME_UNSET ? to : Math.min(to, Math.max(0, d - 1000)));
        showBar();
    }

    private boolean key(int code, int repeat) {
        if (overlay != null) {
            switch (code) {
                case KeyEvent.KEYCODE_DPAD_UP:
                    overlay.move(-1);
                    return true;
                case KeyEvent.KEYCODE_DPAD_DOWN:
                    overlay.move(1);
                    return true;
                case KeyEvent.KEYCODE_CHANNEL_UP:
                    overlay.move(-overlay.page());
                    return true;
                case KeyEvent.KEYCODE_CHANNEL_DOWN:
                    overlay.move(overlay.page());
                    return true;
                case KeyEvent.KEYCODE_DPAD_LEFT:
                case KeyEvent.KEYCODE_DPAD_RIGHT:
                case KeyEvent.KEYCODE_MENU:
                    if (repeat == 0) closeOverlay();
                    return true;
                default:
                    return false;
            }
        }
        switch (code) {
            case KeyEvent.KEYCODE_MENU:
            case KeyEvent.KEYCODE_CAPTIONS:
            case KeyEvent.KEYCODE_MEDIA_AUDIO_TRACK:
                openTracks();
                return true;
            case KeyEvent.KEYCODE_INFO:
                showBar();
                return true;
            case KeyEvent.KEYCODE_MEDIA_STOP:
                finish();
                return true;
            case KeyEvent.KEYCODE_MEDIA_PLAY_PAUSE:
                if (live) return true;
                pause(player != null && player.getPlayWhenReady());
                return true;
            case KeyEvent.KEYCODE_MEDIA_PAUSE:
                if (!live) pause(true);
                return true;
            case KeyEvent.KEYCODE_MEDIA_PLAY:
                if (!live) pause(false);
                return true;
            default:
                return live ? liveKey(code, repeat) : videoKey(code);
        }
    }

    private boolean liveKey(int code, int repeat) {
        switch (code) {
            case KeyEvent.KEYCODE_DPAD_UP:
            case KeyEvent.KEYCODE_CHANNEL_UP:
            case KeyEvent.KEYCODE_MEDIA_NEXT:
                if (repeat % 3 == 0) zap(1);
                return true;
            case KeyEvent.KEYCODE_DPAD_DOWN:
            case KeyEvent.KEYCODE_CHANNEL_DOWN:
            case KeyEvent.KEYCODE_MEDIA_PREVIOUS:
                if (repeat % 3 == 0) zap(-1);
                return true;
            case KeyEvent.KEYCODE_DPAD_LEFT:
                if (repeat == 0) openChannels();
                return true;
            case KeyEvent.KEYCODE_DPAD_RIGHT:
                if (repeat == 0) openTracks();
                return true;
            default:
                int d = KlBrowser.digit(code);
                if (d < 0) return false;
                if (digits.length() < 5) digits += d;
                digitsView.setText(digits);
                digitsView.setVisibility(View.VISIBLE);
                main.removeCallbacks(jump);
                main.postDelayed(jump, DIGIT_MS);
                return true;
        }
    }

    private boolean videoKey(int code) {
        switch (code) {
            case KeyEvent.KEYCODE_DPAD_LEFT:
            case KeyEvent.KEYCODE_MEDIA_REWIND:
                seek(-BACK_MS);
                return true;
            case KeyEvent.KEYCODE_DPAD_RIGHT:
            case KeyEvent.KEYCODE_MEDIA_FAST_FORWARD:
                seek(AHEAD_MS);
                return true;
            case KeyEvent.KEYCODE_DPAD_UP:
                showBar();
                return true;
            case KeyEvent.KEYCODE_DPAD_DOWN:
                openTracks();
                return true;
            default:
                return false;
        }
    }
}
