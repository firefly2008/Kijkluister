package com.hometv.launcher;

import android.Manifest;
import android.content.ContentUris;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.provider.MediaStore;
import android.view.ViewGroup;
import android.widget.FrameLayout;

import java.text.DateFormat;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Date;
import java.util.List;
import java.util.TreeSet;

/** Kijkluister: eigen video's op de tv, een usb-stick of -schijf, per map. */
final class KlVideosPage extends KlBrowser {
    private static final class Video {
        Uri uri;
        String name, folder, key;
        long ms, bytes, added;
    }

    private List<Video> all = Collections.emptyList();
    private List<String> folders = Collections.emptyList();
    private List<Video> list = Collections.emptyList();
    private boolean asked;
    private int scan;

    KlVideosPage(MainActivity activity) {
        super(activity, activity.getString(R.string.kl_videos), StubPage.frame(activity), false, 101);
        android.widget.TextView head = Ui.line(activity, Ui.T_H1, Ui.TEXT_1, Ui.display(Ui.REGULAR));
        head.setText(R.string.kl_videos);
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
                ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.leftMargin = Ui.px(Ui.SAFE_X);
        lp.topMargin = Ui.px(84);
        page.addView(head, lp);
        // Terug van de vraag om toestemming, of van de speler: opnieuw kijken wat er staat.
        page.addView(new android.view.View(activity) {
            @Override
            public void onWindowFocusChanged(boolean has) {
                super.onWindowFocusChanged(has);
                if (has) load();
            }
        }, new FrameLayout.LayoutParams(1, 1));
        start(0);
    }

    private static String permission() {
        return Build.VERSION.SDK_INT >= 33 ? Manifest.permission.READ_MEDIA_VIDEO : Manifest.permission.READ_EXTERNAL_STORAGE;
    }

    private boolean allowed() {
        return activity.checkSelfPermission(permission()) == PackageManager.PERMISSION_GRANTED;
    }

    @Override
    void onShow() {
        if (!allowed() && !asked) {
            asked = true;
            activity.requestPermissions(new String[]{permission()}, 71);
        }
        load();
    }

    private void load() {
        if (!allowed()) {
            reload();
            return;
        }
        int mine = ++scan;
        android.content.ContentResolver resolver = activity.getContentResolver();
        String other = activity.getString(R.string.kl_group_other);
        new Thread(() -> {
            List<Video> found = query(resolver, other);
            activity.runOnUiThread(() -> {
                if (mine != scan) return;
                all = found;
                TreeSet<String> names = new TreeSet<>(String.CASE_INSENSITIVE_ORDER);
                for (Video v : found) names.add(v.folder);
                folders = new ArrayList<>(names);
                reload();
                if (shell.top() == this && shell.focused() == groupsView && itemsView.count() > 0) shell.focus(itemsView);
            });
        }, "kl-videos").start();
    }

    private static List<Video> query(android.content.ContentResolver resolver, String other) {
        List<Video> out = new ArrayList<>();
        Uri from = Build.VERSION.SDK_INT >= 29 ? MediaStore.Video.Media.getContentUri(MediaStore.VOLUME_EXTERNAL)
                : MediaStore.Video.Media.EXTERNAL_CONTENT_URI;
        String[] what = {MediaStore.Video.Media._ID, MediaStore.Video.Media.DISPLAY_NAME, "bucket_display_name",
                "duration", MediaStore.Video.Media.SIZE, MediaStore.Video.Media.DATE_ADDED};
        try (Cursor c = resolver.query(from, what, null, null, MediaStore.Video.Media.DISPLAY_NAME + " COLLATE NOCASE")) {
            while (c != null && c.moveToNext()) {
                Video v = new Video();
                v.uri = ContentUris.withAppendedId(from, c.getLong(0));
                String name = String.valueOf(c.getString(1));
                int dot = name.lastIndexOf('.');
                v.name = dot > 0 ? name.substring(0, dot) : name;
                v.folder = c.isNull(2) ? other : c.getString(2);
                v.ms = c.getLong(3);
                v.bytes = c.getLong(4);
                v.added = c.getLong(5) * 1000L;
                // Een id verandert als een stick opnieuw wordt gelezen; naam en grootte niet.
                v.key = name + "|" + v.bytes;
                out.add(v);
            }
        } catch (RuntimeException e) {
            return out;
        }
        return out;
    }

    @Override
    int guide() {
        return R.string.kl_guide_videos;
    }

    @Override
    List<String> groupNames() {
        List<String> out = new ArrayList<>();
        out.add(activity.getString(R.string.kl_group_all_videos));
        out.addAll(folders);
        return out;
    }

    @Override
    KlListView.Source items(int group) {
        List<Video> now = new ArrayList<>();
        for (Video v : all) if (group == 0 || group - 1 < folders.size() && v.folder.equals(folders.get(group - 1))) now.add(v);
        list = now;
        KlStore store = KlStore.get(activity);
        return new KlListView.Source() {
            @Override
            public int count() {
                return now.size();
            }

            @Override
            public void bind(int i, KlListView.Row row) {
                Video v = now.get(i);
                row.title = v.name;
                row.sub = v.folder;
                row.right = v.ms > 0 ? KlPlayerActivity.span(v.ms) : null;
                long at = store.resume(v.key);
                if (at > 0 && v.ms > 0) row.progress = Math.min(1f, at / (float) v.ms);
            }
        };
    }

    @Override
    CharSequence emptyText(int group) {
        return activity.getString(allowed() ? R.string.kl_empty_videos : R.string.kl_videos_permission);
    }

    @Override
    void open(int item) {
        Video v = list.get(item);
        activity.startActivity(KlPlayerActivity.video(activity, v.uri, v.name, v.key));
    }

    /** OK ingedrukt houden: de volgende keer weer vanaf het begin. */
    @Override
    void favourite(int item) {
        KlStore.get(activity).setResume(list.get(item).key, 0);
        itemsView.invalidate();
        fillDetails();
        shell.toast(activity.getString(R.string.kl_video_from_start));
    }

    @Override
    void details(int item) {
        Video v = list.get(item);
        long at = KlStore.get(activity).resume(v.key);
        put(eyebrow, v.folder);
        put(title, v.name);
        put(sub, (v.ms > 0 ? KlPlayerActivity.span(v.ms) + " · " : "")
                + android.text.format.Formatter.formatShortFileSize(activity, v.bytes) + " · "
                + DateFormat.getDateInstance(DateFormat.MEDIUM).format(new Date(v.added)));
        put(body, at > 0 ? activity.getString(R.string.kl_video_resume, KlPlayerActivity.span(at)) : "");
    }
}
