package com.hometv.launcher;

import android.content.Intent;
import android.view.View;

import java.text.DateFormat;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Date;
import java.util.List;

/**
 * Kijkluister: Live tv. Favorieten, alle zenders en de groepen van je lijsten; per zender wat er nu is en rechts de
 * rest van de dag. OK kijkt, OK ingedrukt houden maakt er een favoriet van, cijfers springen naar een kanaalnummer.
 */
final class KlLivePage extends KlBrowser {
    private final KlStore store;
    private final DateFormat clock;
    private List<KlChannel> list = Collections.emptyList();
    private List<KlEpg.Show> shows = Collections.emptyList();
    private final Runnable changed;
    private final Runnable tick;

    KlLivePage(MainActivity activity, NavBar.Host host) {
        super(activity, activity.getString(R.string.nav_live), Pages.page(activity, host, Tab.LIVE), true, 101);
        store = KlStore.get(activity);
        clock = android.text.format.DateFormat.getTimeFormat(activity);
        changed = this::reload;
        tick = new Runnable() {
            @Override
            public void run() {
                store.ensure();
                itemsView.invalidate();
                page.postDelayed(this, 60_000);
            }
        };
        store.ensure();
        start(store.favouriteChannels().isEmpty() ? 1 : 0);
        page.addOnAttachStateChangeListener(new View.OnAttachStateChangeListener() {
            @Override
            public void onViewAttachedToWindow(View v) {
                store.listen(changed);
                reload();
                page.postDelayed(tick, 60_000);
            }

            @Override
            public void onViewDetachedFromWindow(View v) {
                store.unlisten(changed);
                page.removeCallbacks(tick);
            }
        });
    }

    @Override
    int guide() {
        return R.string.kl_guide_live;
    }

    @Override
    List<String> groupNames() {
        List<String> out = new ArrayList<>();
        out.add(activity.getString(R.string.kl_group_favourites));
        out.add(activity.getString(R.string.kl_group_all));
        out.addAll(KlStore.get(activity).groups());
        return out;
    }

    @Override
    KlListView.Source items(int group) {
        KlStore s = KlStore.get(activity);
        List<String> names = s.groups();
        List<KlChannel> now = group == 0 ? s.favouriteChannels()
                : group == 1 || group - 2 >= names.size() ? s.channels() : s.inGroup(names.get(group - 2));
        list = now;
        return new KlListView.Source() {
            @Override
            public int count() {
                return now.size();
            }

            @Override
            public void bind(int i, KlListView.Row row) {
                KlChannel c = now.get(i);
                long t = System.currentTimeMillis();
                KlEpg.Show show = s.epg().now(c, t);
                row.title = s.number(c) + "  " + c.name;
                row.logo = c.logo;
                row.initials = KlNames.initials(c.name);
                row.heart = s.favourite(c);
                if (show != null) {
                    row.sub = show.title;
                    row.progress = show.progress(t);
                    row.right = clock.format(new Date(show.stop));
                }
            }
        };
    }

    @Override
    CharSequence emptyText(int group) {
        if (group == 0) return activity.getString(R.string.kl_empty_favourites);
        return activity.getString(KlStore.get(activity).loading() ? R.string.kl_loading : R.string.kl_empty_channels);
    }

    @Override
    void open(int item) {
        if (item >= list.size()) return;
        store.queue = list;
        store.queueAt = item;
        activity.startActivity(new Intent(activity, KlPlayerActivity.class));
    }

    @Override
    void favourite(int item) {
        KlChannel c = list.get(item);
        boolean on = store.toggleFavourite(c);
        shell.toast(activity.getString(on ? R.string.kl_favourite_on : R.string.kl_favourite_off, c.name));
    }

    @Override
    int rowOf(int number) {
        if (number < 0) return -2;
        KlChannel c = store.byNumber(number);
        if (c == null) return -1;
        int at = list.indexOf(c);
        if (at >= 0) return at;
        groupsView.select(1, false);
        return list.indexOf(c);
    }

    @Override
    void details(int item) {
        KlChannel c = list.get(item);
        long t = System.currentTimeMillis();
        List<KlEpg.Show> next = KlStore.get(activity).epg().from(c, t, 40);
        shows = next;
        put(eyebrow, c.group);
        KlEpg.Show now = next.isEmpty() || next.get(0).start > t ? null : next.get(0);
        put(title, now == null ? c.name : now.title);
        put(sub, now == null ? "" : c.name + " · " + time(now));
        put(body, now != null ? now.text : next.isEmpty() ? activity.getString(R.string.kl_no_guide) : "");
        moreView.setSource(next.isEmpty() ? null : new KlListView.Source() {
            @Override
            public int count() {
                return next.size();
            }

            @Override
            public void bind(int i, KlListView.Row row) {
                KlEpg.Show s = next.get(i);
                row.title = clock.format(new Date(s.start)) + "  " + s.title;
                row.active = s.start <= t;
            }
        });
    }

    private String time(KlEpg.Show s) {
        return clock.format(new Date(s.start)) + " – " + clock.format(new Date(s.stop));
    }

    @Override
    void moreSelected(int index) {
        if (index >= shows.size() || itemsView.selected() >= list.size()) return;
        KlEpg.Show s = shows.get(index);
        put(title, s.title);
        put(sub, list.get(itemsView.selected()).name + " · " + time(s));
        put(body, s.text);
    }
}
