package com.hometv.launcher;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.IOException;
import java.util.ArrayDeque;
import java.util.Deque;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Kijkluister: NOS Teletekst. Op de pagina kiezen op en neer een paginanummer en OK opent het; links en rechts bladeren.
 * Rechts staan cijfers, bladeren en de vier kleurknoppen voor een afstandsbediening zonder die toetsen; met die toetsen
 * werkt het ook. Terug gaat naar de vorige pagina. Zolang je kijkt wordt de pagina elke minuut ververst.
 */
final class KlTeletextPage extends Screen implements KlKeys {
    private static final int TOP = 168, W = 1000, H = 850, REFRESH_MS = 60_000, DIGIT_MS = 2500;
    private static final int[] PALETTE = {0xFF000000, 0xFFFF3B30, 0xFF2EE65A, 0xFFFFE600, 0xFF2B6BFF, 0xFFFF4DFF, 0xFF27E7F5,
            0xFFFFFFFF};
    private static final int[] BUTTONS = {0xFFFF3B30, 0xFF2EE65A, 0xFFFFE600, 0xFF27E7F5};

    private final MainActivity activity;
    private final Shell shell;
    private final FrameLayout page;
    private final Sheet sheet;
    private final TextView number, status;
    private final TextView[] colourLabels = new TextView[4];
    private final View[] colourButtons = new View[4];
    private final ExecutorService loader = Executors.newSingleThreadExecutor(r -> new Thread(r, "kl-teletekst"));
    private final Deque<String> history = new ArrayDeque<>();
    private KlNos nos;
    private String current = "100", typed = "";
    private int asked;
    private boolean attached;

    private final Runnable refresh = () -> load(current, false);
    private final Runnable forget = () -> {
        typed = "";
        showNumber();
    };

    KlTeletextPage(MainActivity activity, NavBar.Host host) {
        super(activity.getString(R.string.nav_teletext), Pages.page(activity, host, Tab.TELETEXT), Layer.PAGE);
        this.activity = activity;
        shell = activity.shell();
        page = (FrameLayout) view;
        sheet = new Sheet(activity);
        Focus.make(sheet, "tt-sheet", "tt-sheet", true, v -> openLink());
        sheet.setDefaultFocusHighlightEnabled(false);
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(Ui.px(W), Ui.px(H));
        lp.leftMargin = Ui.px(Ui.SAFE_X);
        lp.topMargin = Ui.px(TOP);
        page.addView(sheet, lp);

        LinearLayout side = Kit.unclip(PaneParts.column(activity));
        side.addView(PaneParts.eyebrow(activity, activity.getString(R.string.kl_tt_eyebrow)));
        number = Ui.line(activity, 84, Ui.TEXT_1, Ui.display(Ui.REGULAR));
        side.addView(number, PaneParts.wide(6));
        status = Ui.text(activity, Ui.T_SMALL, Ui.TEXT_2, Ui.REGULAR);
        status.setMinLines(1);
        side.addView(status, PaneParts.wide(4));

        LinearLayout pads = row();
        LinearLayout keys = Kit.unclip(PaneParts.column(activity));
        String[][] pad = {{"1", "2", "3"}, {"4", "5", "6"}, {"7", "8", "9"}, {"0"}};
        for (int r = 0; r < pad.length; r++) {
            LinearLayout line = row();
            for (int i = 0; i < pad[r].length; i++) {
                int d = Integer.parseInt(pad[r][i]);
                View b = key(pad[r][i], v -> digit(d));
                line.addView(b, cell(82, i == 0 ? (r == 3 ? 94 : 0) : 12));
            }
            keys.addView(line, PaneParts.below(r == 0 ? 0 : 12));
        }
        pads.addView(keys);
        LinearLayout moves = Kit.unclip(PaneParts.column(activity));
        moves.addView(wide(R.string.kl_tt_prev, () -> go(nos == null ? "" : nos.prev)), cell(290, 0));
        moves.addView(wide(R.string.kl_tt_next, () -> go(nos == null ? "" : nos.next)), gap(290));
        moves.addView(wide(R.string.kl_tt_sub, this::nextSub), gap(290));
        moves.addView(wide(R.string.kl_tt_index, () -> go("100")), gap(290));
        LinearLayout.LayoutParams mlp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
                ViewGroup.LayoutParams.WRAP_CONTENT);
        mlp.leftMargin = Ui.px(34);
        pads.addView(moves, mlp);
        side.addView(pads, PaneParts.below(26));

        for (int i = 0; i < 4; i++) {
            int at = i;
            LinearLayout b = row();
            b.setGravity(Gravity.CENTER_VERTICAL);
            b.setPadding(Ui.px(20), 0, Ui.px(20), 0);
            b.setBackground(Ui.states(Ui.round(Ui.SURFACE, Ui.RADIUS_M), null, Ui.round(Ui.ACCENT, Ui.RADIUS_M)));
            View dot = new View(activity);
            dot.setBackground(Ui.oval(BUTTONS[i]));
            b.addView(dot, new LinearLayout.LayoutParams(Ui.px(22), Ui.px(22)));
            TextView t = Ui.line(activity, Ui.T_BODY, Ui.TEXT_1, Ui.REGULAR);
            t.setTextColor(Ui.colors(Ui.TEXT_1, Ui.TEXT_1, Ui.ON_ACCENT));
            t.setDuplicateParentStateEnabled(true);
            LinearLayout.LayoutParams tlp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
            tlp.leftMargin = Ui.px(16);
            b.addView(t, tlp);
            Focus.make(b, "tt-colours", "tt-colour-" + i, i == 0, v -> colour(at));
            colourLabels[i] = t;
            colourButtons[i] = b;
            side.addView(b, sized(ViewGroup.LayoutParams.MATCH_PARENT, 58, i == 0 ? 28 : 10));
        }
        FrameLayout.LayoutParams slp = new FrameLayout.LayoutParams(Ui.px(Ui.STAGE_W - 2 * Ui.SAFE_X - W - 60),
                Ui.px(H));
        slp.leftMargin = Ui.px(Ui.SAFE_X + W + 60);
        slp.topMargin = Ui.px(TOP);
        page.addView(side, slp);
        showNumber();

        page.addOnAttachStateChangeListener(new View.OnAttachStateChangeListener() {
            @Override
            public void onViewAttachedToWindow(View v) {
                attached = true;
                load(current, nos == null);
            }

            @Override
            public void onViewDetachedFromWindow(View v) {
                attached = false;
                page.removeCallbacks(refresh);
                page.removeCallbacks(forget);
            }
        });
    }

    // ---- Knoppen -----------------------------------------------------------------------------------------------------

    private LinearLayout row() {
        return Kit.unclip(PaneParts.across(activity));
    }

    private LinearLayout.LayoutParams sized(int width, float height, float top) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(width, Ui.px(height));
        lp.topMargin = Ui.px(top);
        return lp;
    }

    private LinearLayout.LayoutParams cell(float width, float left) {
        LinearLayout.LayoutParams lp = sized(Ui.px(width), 66, 0);
        lp.leftMargin = Ui.px(left);
        return lp;
    }

    private LinearLayout.LayoutParams gap(float width) {
        return sized(Ui.px(width), 66, 12);
    }

    private TextView key(String label, View.OnClickListener ok) {
        TextView t = Ui.line(activity, Ui.T_H3, Ui.TEXT_1, Ui.MEDIUM);
        t.setText(label);
        t.setGravity(Gravity.CENTER);
        t.setTextColor(Ui.colors(Ui.TEXT_1, Ui.TEXT_1, Ui.ON_ACCENT));
        t.setBackground(Ui.states(Ui.round(Ui.SURFACE_2, Ui.RADIUS_M), null, Ui.round(Ui.ACCENT, Ui.RADIUS_M)));
        return Focus.make(t, "tt-pad", "tt-" + label, label.equals("1"), ok);
    }

    private View wide(int label, Runnable ok) {
        TextView t = key(activity.getString(label), v -> ok.run());
        t.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, Ui.px(Ui.T_BODY));
        return t;
    }

    private void digit(int d) {
        if (typed.isEmpty() && (d < 1 || d > 8)) return;
        typed += d;
        page.removeCallbacks(forget);
        if (typed.length() == 3) {
            String to = typed;
            typed = "";
            go(to);
            return;
        }
        showNumber();
        page.postDelayed(forget, DIGIT_MS);
    }

    private void showNumber() {
        number.setText(typed.isEmpty() ? current.replace('-', '/') : (typed + "––").substring(0, 3));
    }

    private void nextSub() {
        if (nos == null) return;
        // Na de laatste subpagina weer de eerste.
        if (!nos.nextSub.isEmpty()) go(nos.nextSub);
        else if (!nos.prevSub.isEmpty()) go(current.substring(0, 3));
        else shell.toast(activity.getString(R.string.kl_tt_no_sub));
    }

    private void colour(int i) {
        if (nos != null && i < nos.colours.size()) go(nos.colours.get(i)[1]);
    }

    private void openLink() {
        if (nos != null && sheet.link >= 0 && sheet.link < nos.links.size()) go(nos.links.get(sheet.link).page);
    }

    // ---- Pagina's ----------------------------------------------------------------------------------------------------

    private void go(String to) {
        if (!KlNos.validPage(to) || to.equals(current) && nos != null) {
            showNumber();
            return;
        }
        history.push(current);
        if (history.size() > 50) history.removeLast();
        load(to, true);
    }

    private void load(String to, boolean say) {
        int mine = ++asked;
        page.removeCallbacks(refresh);
        if (say) status.setText(R.string.kl_loading);
        loader.execute(() -> {
            KlNos p = null;
            boolean missing = false;
            try {
                p = KlNos.parse(KlHttp.text(KlNos.BASE + to, 1 << 20));
                missing = p == null;
            } catch (IOException e) {
                missing = "http 404".equals(e.getMessage());
            }
            KlNos got = p;
            boolean none = missing;
            activity.runOnUiThread(() -> {
                if (mine != asked) return;
                if (got != null) {
                    boolean same = to.equals(current) && nos != null;
                    current = to;
                    nos = got;
                    sheet.show(got, same);
                    status.setText("");
                    colours();
                } else if (say) {
                    if (!history.isEmpty()) history.pop();
                    status.setText(activity.getString(none ? R.string.kl_tt_missing : R.string.kl_tt_offline,
                            to.replace('-', '/')));
                }
                showNumber();
                if (attached) page.postDelayed(refresh, REFRESH_MS);
            });
        });
    }

    private void colours() {
        for (int i = 0; i < 4; i++) {
            String[] c = i < nos.colours.size() ? nos.colours.get(i) : null;
            boolean on = c != null && !c[1].isEmpty();
            colourButtons[i].setVisibility(on ? View.VISIBLE : View.INVISIBLE);
            if (on) colourLabels[i].setText(c[0].isEmpty() ? c[1] : c[0] + "  " + c[1]);
        }
        if (shell.top() == this) shell.refocus();
    }

    // ---- Toetsen -----------------------------------------------------------------------------------------------------

    @Override
    View defaultFocus() {
        return sheet;
    }

    @Override
    boolean onKey(Key key, View focused) {
        if (key == Key.BACK && !history.isEmpty()) {
            String to = history.pop();
            load(to, true);
            return true;
        }
        if (focused != sheet) {
            if (key == Key.LEFT && Focus.isInside(page, focused)) {
                // Uit de linkerrand van het paneel terug naar de pagina: de gewone zoeker kiest anders de menubalk.
                if (shell.moveWithin((View) number.getParent(), SpatialNav.Dir.LEFT)) return true;
                shell.focus(sheet);
                return true;
            }
            return false;
        }
        switch (key) {
            case UP:
                return sheet.step(-1);
            case DOWN:
                sheet.step(1);
                return true;
            case LEFT:
                if (nos != null) go(nos.prev);
                return true;
            default:
                // Rechts: naar het paneel.
                return false;
        }
    }

    @Override
    void onLeave() {
        history.clear();
    }

    @Override
    public boolean onRemoteKey(int code) {
        switch (code) {
            case KeyEvent.KEYCODE_PROG_RED:
                colour(0);
                return true;
            case KeyEvent.KEYCODE_PROG_GREEN:
                colour(1);
                return true;
            case KeyEvent.KEYCODE_PROG_YELLOW:
                colour(2);
                return true;
            case KeyEvent.KEYCODE_PROG_BLUE:
                colour(3);
                return true;
            case KeyEvent.KEYCODE_CHANNEL_UP:
            case KeyEvent.KEYCODE_PAGE_UP:
                if (nos != null) go(nos.next);
                return true;
            case KeyEvent.KEYCODE_CHANNEL_DOWN:
            case KeyEvent.KEYCODE_PAGE_DOWN:
                if (nos != null) go(nos.prev);
                return true;
            default:
                int d = KlBrowser.digit(code);
                if (d < 0) return false;
                digit(d);
                return true;
        }
    }

    /** De pagina zelf: 25 rijen van 40 vakjes. */
    static final class Sheet extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint glyph = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final RectF box = new RectF();
        private KlNos nos;
        int link = -1;

        Sheet(Context ctx) {
            super(ctx);
            glyph.setTypeface(Typeface.create(Typeface.MONOSPACE, Typeface.BOLD));
            glyph.setTextAlign(Paint.Align.CENTER);
        }

        void show(KlNos p, boolean keep) {
            nos = p;
            link = p.links.isEmpty() ? -1 : keep ? Math.max(0, Math.min(link, p.links.size() - 1)) : 0;
            StringBuilder b = new StringBuilder();
            for (int r = 0; r < KlNos.ROWS; r++) b.append(p.line(r).trim()).append('\n');
            setContentDescription(b.toString().trim());
            invalidate();
        }

        /** @return false voorbij het eerste of laatste nummer */
        boolean step(int by) {
            if (nos == null || link + by < 0 || link + by >= nos.links.size()) return false;
            link += by;
            invalidate();
            return true;
        }

        @Override
        protected void onFocusChanged(boolean gain, int direction, android.graphics.Rect from) {
            super.onFocusChanged(gain, direction, from);
            invalidate();
        }

        @Override
        protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight(), pad = Ui.px(14);
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(0xFF000000);
            box.set(0, 0, w, h);
            c.drawRoundRect(box, Ui.px(12), Ui.px(12), paint);
            if (nos != null) {
                float cw = (w - 2 * pad) / KlNos.COLUMNS, ch = (h - 2 * pad) / KlNos.ROWS;
                glyph.setTextSize(ch * 0.84f);
                glyph.setTextScaleX(1f);
                float base = (ch - glyph.ascent() - glyph.descent()) / 2f;
                for (int r = 0; r < KlNos.ROWS; r++) {
                    for (int k = 0; k < KlNos.COLUMNS; k++) {
                        int i = r * KlNos.COLUMNS + k;
                        float x = pad + k * cw, y = pad + r * ch;
                        if (nos.bg[i] != 0) {
                            paint.setColor(PALETTE[nos.bg[i]]);
                            // Een haar groter, tegen naden tussen de vakjes.
                            c.drawRect(x, y, x + cw + 0.6f, y + ch + 0.6f, paint);
                        }
                        int m = nos.mosaic[i];
                        if (m > 0) {
                            paint.setColor(PALETTE[nos.fg[i]]);
                            for (int bit = 0; bit < 6; bit++) {
                                if ((m >> bit & 1) == 0) continue;
                                float bx = x + (bit & 1) * cw / 2f, by = y + (bit >> 1) * ch / 3f;
                                c.drawRect(bx, by, bx + cw / 2f + 0.6f, by + ch / 3f + 0.6f, paint);
                            }
                        } else if (m < 0 && nos.text[i] != ' ') {
                            glyph.setColor(PALETTE[nos.fg[i]]);
                            c.drawText(nos.text, i, 1, x + cw / 2f, y + base, glyph);
                        }
                    }
                }
                if (link >= 0 && link < nos.links.size() && isFocused()) {
                    KlNos.Link l = nos.links.get(link);
                    paint.setStyle(Paint.Style.STROKE);
                    paint.setStrokeWidth(Ui.px(4));
                    paint.setColor(0xFFFF7A00);
                    float x = pad + l.column * cw, y = pad + l.row * ch;
                    box.set(x - Ui.px(5), y - Ui.px(2), x + l.length * cw + Ui.px(5), y + ch + Ui.px(2));
                    c.drawRoundRect(box, Ui.px(7), Ui.px(7), paint);
                }
            }
            if (isFocused()) {
                paint.setStyle(Paint.Style.STROKE);
                paint.setStrokeWidth(Ui.px(3));
                paint.setColor(Ui.ACCENT);
                float in = Ui.px(2);
                box.set(in, in, w - in, h - in);
                c.drawRoundRect(box, Ui.px(12), Ui.px(12), paint);
            }
        }
    }
}
