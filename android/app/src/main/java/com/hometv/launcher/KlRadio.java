package com.hometv.launcher;

import android.content.Context;
import android.view.KeyEvent;

import androidx.annotation.OptIn;
import androidx.media3.common.AudioAttributes;
import androidx.media3.common.C;
import androidx.media3.common.MediaItem;
import androidx.media3.common.MediaMetadata;
import androidx.media3.common.PlaybackException;
import androidx.media3.common.Player;
import androidx.media3.common.util.UnstableApi;
import androidx.media3.datasource.DefaultDataSource;
import androidx.media3.datasource.DefaultHttpDataSource;
import androidx.media3.exoplayer.ExoPlayer;
import androidx.media3.exoplayer.source.DefaultMediaSourceFactory;

import java.util.ArrayList;
import java.util.List;

/**
 * Kijkluister: de radio. Speelt door terwijl je door de launcher bladert, en stopt zodra een app of de speler het beeld
 * overneemt. Doet het eerste adres van een zender het niet, dan komt het reserve-adres aan de beurt. Hoofddraad.
 */
@OptIn(markerClass = UnstableApi.class)
final class KlRadio {
    private static KlRadio instance;

    static KlRadio get(Context ctx) {
        if (instance == null) instance = new KlRadio(ctx.getApplicationContext());
        return instance;
    }

    private final Context app;
    private final List<Runnable> listeners = new ArrayList<>();
    private ExoPlayer player;
    private KlDutch.Station station;
    private int stream;
    private boolean failed;
    private String nowPlaying = "";

    private KlRadio(Context app) {
        this.app = app;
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

    KlDutch.Station station() {
        return station;
    }

    /** Wat de zender zelf over het nummer zegt, of leeg. */
    String nowPlaying() {
        return nowPlaying;
    }

    boolean playing() {
        return player != null && player.getPlayWhenReady() && !failed;
    }

    boolean buffering() {
        return playing() && player.getPlaybackState() == Player.STATE_BUFFERING;
    }

    boolean failed() {
        return failed;
    }

    void play(KlDutch.Station s) {
        station = s;
        stream = 0;
        nowPlaying = "";
        if (player == null) {
            DefaultHttpDataSource.Factory http = new DefaultHttpDataSource.Factory().setUserAgent(KlHttp.AGENT)
                    .setAllowCrossProtocolRedirects(true);
            player = new ExoPlayer.Builder(app)
                    .setMediaSourceFactory(new DefaultMediaSourceFactory(new DefaultDataSource.Factory(app, http)))
                    .setAudioAttributes(new AudioAttributes.Builder().setUsage(C.USAGE_MEDIA)
                            .setContentType(C.AUDIO_CONTENT_TYPE_MUSIC).build(), true)
                    .build();
            player.addListener(new Player.Listener() {
                @Override
                public void onPlayerError(PlaybackException e) {
                    if (station != null && ++stream < station.streams.length) {
                        load();
                        return;
                    }
                    failed = true;
                    changed();
                }

                @Override
                public void onMediaMetadataChanged(MediaMetadata m) {
                    CharSequence t = m.title;
                    nowPlaying = t == null || station != null && t.toString().trim().equalsIgnoreCase(station.name) ? ""
                            : t.toString().trim();
                    changed();
                }

                @Override
                public void onPlaybackStateChanged(int state) {
                    changed();
                }

                @Override
                public void onPlayWhenReadyChanged(boolean on, int reason) {
                    changed();
                }
            });
        }
        load();
        changed();
    }

    private void load() {
        failed = false;
        player.setMediaItem(MediaItem.fromUri(station.streams[stream]));
        player.prepare();
        player.setPlayWhenReady(true);
    }

    /** Dezelfde zender nog eens kiezen: pauze of verder. */
    void toggle() {
        if (player == null || station == null) return;
        if (playing()) player.pause();
        // Verder gaat live verder, niet met wat er nog in de buffer zat.
        else play(station);
    }

    void stop() {
        if (player != null) player.release();
        player = null;
        station = null;
        nowPlaying = "";
        failed = false;
        changed();
    }

    boolean onMediaKey(int code) {
        if (station == null) return false;
        switch (code) {
            case KeyEvent.KEYCODE_MEDIA_PLAY_PAUSE:
            case KeyEvent.KEYCODE_HEADSETHOOK:
                toggle();
                return true;
            case KeyEvent.KEYCODE_MEDIA_PLAY:
                if (!playing()) toggle();
                return true;
            case KeyEvent.KEYCODE_MEDIA_PAUSE:
                if (playing()) toggle();
                return true;
            case KeyEvent.KEYCODE_MEDIA_STOP:
                stop();
                return true;
            default:
                return false;
        }
    }
}
