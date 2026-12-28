package com.hometv.launcher;

import android.content.Context;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.TextView;

import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.security.SecureRandom;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Kijkluister: Instellingen › Live tv: je eigen IPTV-lijsten (toevoegen met de telefoon via de QR, weghalen met OK), de
 * gratis Nederlandse zenders aan of uit, en nu verversen.
 */
final class KlTvSection implements SettingsSection {
    static final String ID = "iptv";
    private static final String GROUP = "kl-tv";
    private static final int QR = 220;
    private static final ExecutorService control = Executors.newSingleThreadExecutor(r -> new Thread(r, "kl-tv-control"));

    private final Handler main = new Handler(Looper.getMainLooper());
    private final Runnable listener = this::changed;
    private Context ctx;
    private Host host;
    private KlStore store;
    private ViewGroup root;
    private LinearLayout column;
    private View first;
    /** Eén code per keer dat de instellingen open zijn. */
    private final String code = NoteInbox.newCode(new SecureRandom());
    private KlTvInbox inbox;
    private boolean taken;

    @Override
    public String id() {
        return ID;
    }

    @Override
    public int label() {
        return R.string.nav_live;
    }

    @Override
    public int icon() {
        return R.drawable.ic_ui_live_tv;
    }

    @Override
    public CharSequence value(Context c) {
        int n = KlStore.get(c).sources().size();
        return n == 0 ? c.getString(R.string.kl_tv_no_lists) : c.getResources().getQuantityString(R.plurals.kl_tv_lists, n, n);
    }

    @Override
    public View pane(Context c, Host h) {
        ctx = c;
        host = h;
        store = KlStore.get(c);
        column = PaneParts.column(c);
        ViewGroup pane = PaneParts.scroller(c, column);
        root = pane;
        pane.addOnAttachStateChangeListener(new View.OnAttachStateChangeListener() {
            @Override
            public void onViewAttachedToWindow(View v) {
                store.listen(listener);
                open();
            }

            @Override
            public void onViewDetachedFromWindow(View v) {
                store.unlisten(listener);
                close();
            }
        });
        store.ensure();
        render();
        return pane;
    }

    @Override
    public View firstFocus() {
        return first;
    }

    @Override
    public void onClose() {
        if (store != null) store.unlisten(listener);
        close();
    }

    private void changed() {
        if (host != null) host.valueChanged();
        if (root != null && root.isAttachedToWindow()) render();
    }

    // ---- De pagina voor de telefoon ----------------------------------------------------------------------------------

    private void open() {
        Context app = ctx.getApplicationContext();
        control.execute(() -> {
            if (inbox != null) inbox.stop();
            inbox = new KlTvInbox(code, page(app), this::add, System::currentTimeMillis);
            boolean failed = true;
            for (int i = 0; i < 3 && failed; i++) {
                try {
                    if (i > 0) Thread.sleep(300);
                    inbox.start(KlTvInbox.PORT);
                    failed = false;
                } catch (IOException | SecurityException e) {
                    failed = true;
                } catch (InterruptedException e) {
                    Thread.currentThread().interrupt();
                    break;
                }
            }
            if (failed) inbox = null;
            boolean now = failed;
            main.post(() -> {
                if (taken == now) return;
                taken = now;
                changed();
            });
        });
    }

    private void close() {
        control.execute(() -> {
            if (inbox != null) inbox.stop();
            inbox = null;
        });
    }

    private String add(JSONObject o) {
        String[] why = new String[1];
        KlSource s = KlSource.from(o, java.util.UUID.randomUUID().toString(), why);
        if (s == null) return why[0];
        return store.addSource(s) ? null : "full";
    }

    private static String page(Context app) {
        try (InputStream in = app.getResources().openRawResource(R.raw.kl_tv_setup)) {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buf = new byte[4096];
            for (int n; (n = in.read(buf)) > 0; ) out.write(buf, 0, n);
            return out.toString("UTF-8");
        } catch (IOException e) {
            return "";
        }
    }

    // ---- Het paneel --------------------------------------------------------------------------------------------------

    private void render() {
        View focused = host.shell().focused();
        boolean inPane = focused != null && Focus.isInside(root, focused);
        String key = Focus.key(focused);
        column.removeAllViews();
        column.addView(PaneParts.eyebrow(ctx, ctx.getString(R.string.nav_live)));
        column.addView(PaneParts.title(ctx, ctx.getString(R.string.kl_tv_title), 40), PaneParts.below(10));
        column.addView(PaneParts.sub(ctx, ctx.getString(R.string.kl_tv_sub)), PaneParts.below(8));

        LinearLayout split = PaneParts.across(ctx);
        split.setGravity(Gravity.TOP);
        LinearLayout rows = PaneParts.column(ctx);
        first = null;
        List<KlSource> sources = store.sources();
        for (KlSource s : sources) {
            String error = store.error(s);
            int n = store.count(s);
            String sub = error != null && n == 0 ? ctx.getString(R.string.kl_tv_list_failed)
                    : n == 0 ? ctx.getString(R.string.kl_loading)
                    : ctx.getResources().getQuantityString(R.plurals.kl_tv_channels, n, n);
            View row = SettingsKit.listRow(ctx, R.drawable.ic_ui_live_tv, s.name, sub, ctx.getString(R.string.kl_tv_remove),
                    GROUP, "kl-src-" + s.id, first == null, v -> askRemove(s));
            if (first == null) first = row;
            rows.addView(row, PaneParts.wide(rows.getChildCount() == 0 ? 0 : 10));
        }
        View free = SettingsKit.toggleRow(ctx, ctx.getString(R.string.kl_tv_free), ctx.getString(R.string.kl_tv_free_sub),
                store.freeOn(), GROUP, "kl-free", first == null, store::setFree);
        if (first == null) first = free;
        rows.addView(free, PaneParts.wide(rows.getChildCount() == 0 ? 0 : 10));
        View fresh = Kit.button(ctx, ctx.getString(store.loading() ? R.string.kl_loading : R.string.kl_tv_refresh),
                R.drawable.ic_ui_retry, Kit.NORMAL, false, GROUP, "kl-refresh", false, v -> {
                    if (!store.loading()) store.reload(true);
                });
        rows.addView(fresh, PaneParts.below(22));
        split.addView(rows, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        LinearLayout.LayoutParams qlp = new LinearLayout.LayoutParams(Ui.px(320), ViewGroup.LayoutParams.WRAP_CONTENT);
        qlp.leftMargin = Ui.px(36);
        split.addView(qr(), qlp);
        column.addView(split, PaneParts.wide(26));
        column.addView(PaneParts.note(ctx, ctx.getString(R.string.kl_tv_note), true), PaneParts.wide(24));

        if (inPane) {
            View target = Focus.byKey(column, key);
            host.shell().focus(target == null ? first : target);
        }
    }

    private void askRemove(KlSource s) {
        host.shell().push(PaneParts.confirm(ctx, host.shell(), ctx.getString(R.string.kl_tv_remove_title, s.name),
                ctx.getString(R.string.kl_tv_remove_body), ctx.getString(R.string.kl_tv_remove),
                ctx.getString(R.string.keys_cancel), () -> store.removeSource(s)));
    }

    private View qr() {
        LinearLayout box = PaneParts.column(ctx);
        box.setGravity(Gravity.CENTER_HORIZONTAL);
        String ip = Notes.localAddress(ctx);
        if (ip == null || taken) {
            box.addView(centred(ctx.getString(ip == null ? R.string.kl_tv_no_wifi : R.string.kl_tv_port_taken),
                    StateUi.amber(), Ui.REGULAR, Ui.T_SMALL), PaneParts.wide(0));
            return box;
        }
        String address = "http://" + ip + ":" + KlTvInbox.PORT + "/tv";
        ImageView v = new ImageView(ctx);
        v.setImageBitmap(AccountSection.qrBitmap(Qr.encode(address + "#" + NoteInbox.normalize(code)), Ui.px(QR)));
        v.setContentDescription(ctx.getString(R.string.kl_tv_qr));
        v.setBackground(Ui.round(0xFFFFFFFF, Ui.RADIUS_M));
        v.setClipToOutline(true);
        box.addView(v, new LinearLayout.LayoutParams(Ui.px(QR), Ui.px(QR)));
        box.addView(centred(ctx.getString(R.string.kl_tv_qr), Ui.TEXT_2, Ui.REGULAR, Ui.T_SMALL), PaneParts.wide(12));
        box.addView(centred(ctx.getString(R.string.kl_tv_laptop), Ui.TEXT_3, Ui.REGULAR, Ui.T_MIN), PaneParts.wide(16));
        box.addView(centred(address, Ui.TEXT_1, Ui.MEDIUM, Ui.T_MIN), PaneParts.wide(4));
        box.addView(centred(ctx.getString(R.string.kl_tv_code, code), Ui.TEXT_1, Ui.MEDIUM, Ui.T_BODY), PaneParts.wide(10));
        return box;
    }

    private TextView centred(CharSequence s, int color, android.graphics.Typeface face, float size) {
        TextView t = Ui.text(ctx, size, color, face);
        t.setText(s);
        t.setGravity(Gravity.CENTER_HORIZONTAL);
        t.setLineSpacing(0f, 1.25f);
        return t;
    }
}
