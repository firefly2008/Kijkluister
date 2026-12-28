package com.hometv.launcher;

import android.view.View;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/** Kijkluister: Radio. OK speelt een zender en nog eens OK pauzeert hem; de radio blijft aan terwijl je verder bladert. */
final class KlRadioPage extends KlBrowser {
    private List<KlDutch.Station> list = new ArrayList<>();
    private final Runnable changed = this::radioChanged;

    KlRadioPage(MainActivity activity, NavBar.Host host) {
        super(activity, activity.getString(R.string.nav_radio), Pages.page(activity, host, Tab.RADIO), true, 101);
        start(KlStore.get(activity).radioFavourites().isEmpty() ? 1 : 0);
        page.addOnAttachStateChangeListener(new View.OnAttachStateChangeListener() {
            @Override
            public void onViewAttachedToWindow(View v) {
                KlRadio.get(activity).listen(changed);
                radioChanged();
            }

            @Override
            public void onViewDetachedFromWindow(View v) {
                KlRadio.get(activity).unlisten(changed);
            }
        });
    }

    private void radioChanged() {
        itemsView.invalidate();
        fillDetails();
        page.setKeepScreenOn(KlRadio.get(activity).playing());
    }

    @Override
    int guide() {
        return R.string.kl_guide_radio;
    }

    @Override
    List<String> groupNames() {
        return Arrays.asList(activity.getString(R.string.kl_group_favourites),
                activity.getString(R.string.kl_group_national), activity.getString(R.string.kl_group_regional));
    }

    @Override
    KlListView.Source items(int group) {
        List<KlDutch.Station> now = new ArrayList<>();
        for (KlDutch.Station s : KlDutch.RADIO) {
            boolean fav = KlStore.get(activity).radioFavourites().contains(s.name);
            if (group == 0 ? fav : (group == 2) == s.regional) now.add(s);
        }
        list = now;
        return new KlListView.Source() {
            @Override
            public int count() {
                return now.size();
            }

            @Override
            public void bind(int i, KlListView.Row row) {
                KlDutch.Station s = now.get(i);
                KlRadio radio = KlRadio.get(activity);
                row.title = s.name;
                row.sub = s.slogan;
                row.logo = s.logo();
                row.initials = KlNames.initials(s.name);
                row.heart = KlStore.get(activity).radioFavourites().contains(s.name);
                row.active = s == radio.station();
                if (row.active) row.right = state(radio);
            }
        };
    }

    private String state(KlRadio r) {
        return activity.getString(r.failed() ? R.string.kl_radio_failed : r.buffering() ? R.string.kl_radio_loading
                : r.playing() ? R.string.kl_radio_on : R.string.kl_radio_paused);
    }

    @Override
    CharSequence emptyText(int group) {
        return activity.getString(R.string.kl_empty_radio);
    }

    @Override
    void open(int item) {
        KlRadio r = KlRadio.get(activity);
        KlDutch.Station s = list.get(item);
        if (s == r.station() && !r.failed()) r.toggle();
        else r.play(s);
    }

    @Override
    void favourite(int item) {
        KlDutch.Station s = list.get(item);
        boolean on = KlStore.get(activity).toggleRadioFavourite(s.name);
        shell.toast(activity.getString(on ? R.string.kl_favourite_on : R.string.kl_favourite_off, s.name));
        reload();
    }

    @Override
    void details(int item) {
        KlRadio r = KlRadio.get(activity);
        KlDutch.Station s = r.station() != null ? r.station() : list.get(item);
        put(eyebrow, r.station() == null ? activity.getString(R.string.nav_radio) : state(r));
        put(title, s.name);
        put(sub, r.nowPlaying().isEmpty() || r.station() == null ? s.slogan : r.nowPlaying());
        put(body, activity.getString(r.failed() ? R.string.kl_radio_failed_help : R.string.kl_radio_help));
    }

    @Override
    public boolean onRemoteKey(int code) {
        return !(code == android.view.KeyEvent.KEYCODE_MEDIA_NEXT || code == android.view.KeyEvent.KEYCODE_MEDIA_PREVIOUS)
                ? super.onRemoteKey(code) : step(code == android.view.KeyEvent.KEYCODE_MEDIA_NEXT ? 1 : -1);
    }

    private boolean step(int by) {
        int at = list.indexOf(KlRadio.get(activity).station());
        if (at < 0 || list.isEmpty()) return false;
        int to = (at + by + list.size()) % list.size();
        itemsView.select(to, true);
        KlRadio.get(activity).play(list.get(to));
        return true;
    }
}
