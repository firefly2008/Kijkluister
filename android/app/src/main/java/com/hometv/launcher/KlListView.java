package com.hometv.launcher;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.text.TextPaint;
import android.text.TextUtils;
import android.view.View;

/**
 * Kijkluister: een verticale lijst die zichzelf tekent. Voor de D-pad is hij één onderdeel: op en neer lopen er
 * binnenin ({@link #move}), zodat een lijst van duizenden zenders even vlot gaat als een van tien. Alleen de zichtbare
 * rijen worden opgevraagd.
 */
final class KlListView extends View {
    /** Wat een rij toont; per rij opnieuw gevuld. */
    static final class Row {
        String title, sub, right, logo;
        /** Letters in plaats van een logo, of null voor een rij zonder logovak. */
        String initials;
        /** 0 tot 1, of -1 voor geen balkje. */
        float progress;
        boolean heart, active;

        void clear() {
            title = sub = right = logo = initials = null;
            progress = -1f;
            heart = active = false;
        }
    }

    interface Source {
        int count();

        void bind(int index, Row row);
    }

    private static final int PAD = 18, GAP = 6;

    private final float rowH;
    private final TextPaint text = new TextPaint(Paint.ANTI_ALIAS_FLAG);
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint image = new Paint(Paint.FILTER_BITMAP_FLAG);
    private final RectF box = new RectF();
    private final Rect src = new Rect();
    private final Row row = new Row();
    private final Runnable redraw = this::invalidate;
    private final KlImages images;
    private Source source;
    private int selected;
    private float scroll;
    private ValueAnimator anim;
    private Runnable onSelect;

    /** @param rowH hoogte van een rij in ontwerp-px */
    KlListView(Context ctx, float rowH, String key, boolean isDefault, OnClickListener onOk) {
        super(ctx);
        this.rowH = Ui.px(rowH);
        images = KlImages.get(ctx);
        Focus.make(this, key, key, isDefault, onOk);
        setDefaultFocusHighlightEnabled(false);
    }

    void setSource(Source s) {
        source = s;
        selected = 0;
        scroll = 0;
        if (anim != null) anim.cancel();
        say();
        invalidate();
    }

    /** Dezelfde lijst, andere inhoud: de keuze blijft staan zolang dat kan. */
    void refresh() {
        selected = Math.max(0, Math.min(selected, count() - 1));
        settle(false);
        invalidate();
    }

    void setOnSelect(Runnable r) {
        onSelect = r;
    }

    int count() {
        return source == null ? 0 : source.count();
    }

    int selected() {
        return selected;
    }

    void select(int i, boolean animate) {
        int to = Math.max(0, Math.min(i, count() - 1));
        boolean moved = to != selected;
        selected = to;
        settle(animate);
        say();
        invalidate();
        if (moved && onSelect != null) onSelect.run();
    }

    /** @return false aan het begin of eind van de lijst */
    boolean move(int by) {
        int to = Math.max(0, Math.min(selected + by, count() - 1));
        if (count() == 0 || to == selected) return false;
        select(to, true);
        return true;
    }

    /** Zoveel rijen passen er in beeld. */
    int page() {
        return Math.max(1, (int) (getHeight() / rowH) - 1);
    }

    private void settle(boolean animate) {
        float max = Math.max(0, count() * rowH - getHeight());
        // De keuze blijft rond het midden, behalve aan de randen.
        float to = Math.max(0, Math.min(max, selected * rowH - (getHeight() - rowH) / 2f));
        if (anim != null) anim.cancel();
        if (!animate || Ui.ms(Ui.FAST_MS) == 0 || Math.abs(to - scroll) > getHeight()) {
            scroll = to;
            return;
        }
        if (to == scroll) return;
        anim = ValueAnimator.ofFloat(scroll, to);
        anim.setDuration(Ui.FAST_MS);
        anim.setInterpolator(Ui.EASE);
        anim.addUpdateListener(a -> {
            scroll = (Float) a.getAnimatedValue();
            invalidate();
        });
        anim.start();
    }

    private void say() {
        if (source == null || selected >= count()) {
            setContentDescription(null);
            return;
        }
        row.clear();
        source.bind(selected, row);
        setContentDescription(row.sub == null || row.sub.isEmpty() ? row.title : row.title + ", " + row.sub);
    }

    @Override
    protected void onSizeChanged(int w, int h, int ow, int oh) {
        settle(false);
    }

    @Override
    protected void onFocusChanged(boolean gain, int direction, Rect from) {
        super.onFocusChanged(gain, direction, from);
        invalidate();
    }

    @Override
    protected void onDetachedFromWindow() {
        super.onDetachedFromWindow();
        if (anim != null) anim.cancel();
    }

    @Override
    protected void onDraw(Canvas c) {
        int n = count();
        if (n == 0) return;
        c.save();
        c.clipRect(0, 0, getWidth(), getHeight());
        int first = Math.max(0, (int) (scroll / rowH));
        int last = Math.min(n - 1, (int) ((scroll + getHeight()) / rowH));
        for (int i = first; i <= last; i++) {
            row.clear();
            source.bind(i, row);
            draw(c, i * rowH - scroll, i == selected);
        }
        c.restore();
    }

    private void draw(Canvas c, float top, boolean chosen) {
        boolean focus = chosen && isFocused();
        float w = getWidth(), gap = Ui.px(GAP) / 2f, radius = Ui.px(Math.min(Ui.RADIUS_M, 24));
        box.set(0, top + gap, w, top + rowH - gap);
        if (focus || chosen) {
            fill.setColor(focus ? Ui.ACCENT : Ui.SELECTED);
            c.drawRoundRect(box, radius, radius, fill);
        }
        if (row.active && !focus) {
            fill.setColor(Ui.ACCENT);
            box.set(0, top + rowH * 0.28f, Ui.px(5), top + rowH * 0.72f);
            c.drawRoundRect(box, Ui.px(3), Ui.px(3), fill);
        }
        float x = Ui.px(PAD), mid = top + rowH / 2f, end = w - Ui.px(PAD);
        int strong = focus ? Ui.ON_ACCENT : Ui.TEXT_1;
        int soft = focus ? Ui.alpha(Ui.ON_ACCENT, 0xB8) : Ui.TEXT_2;

        if (row.initials != null) {
            float h = rowH - Ui.px(26), lw = h * 1.5f;
            box.set(x, mid - h / 2f, x + lw, mid + h / 2f);
            Bitmap b = images.bitmap(row.logo, Math.round(lw), redraw);
            // Een vast donker vak: de meeste zenderlogo's zijn voor een donkere of juist witte achtergrond gemaakt.
            fill.setColor(b == null ? Ui.PORTRAIT : 0xFF2A3340);
            c.drawRoundRect(box, Ui.px(8), Ui.px(8), fill);
            if (b != null) {
                float in = Ui.px(6), s = Math.min((lw - 2 * in) / b.getWidth(), (h - 2 * in) / b.getHeight());
                float bw = b.getWidth() * s, bh = b.getHeight() * s;
                src.set(0, 0, b.getWidth(), b.getHeight());
                box.set(x + (lw - bw) / 2f, mid - bh / 2f, x + (lw + bw) / 2f, mid + bh / 2f);
                c.drawBitmap(b, src, box, image);
            } else {
                paint(24, Ui.MEDIUM, 0xFFADB5C0);
                text.setTextAlign(Paint.Align.CENTER);
                c.drawText(row.initials, x + lw / 2f, mid + centre(), text);
                text.setTextAlign(Paint.Align.LEFT);
            }
            x += lw + Ui.px(18);
        }
        if (row.right != null && !row.right.isEmpty()) {
            paint(Ui.T_SMALL, Ui.REGULAR, soft);
            float rw = text.measureText(row.right);
            c.drawText(row.right, end - rw, mid + centre(), text);
            end -= rw + Ui.px(14);
        }
        if (row.heart) {
            paint(Ui.T_BODY, Ui.REGULAR, focus ? Ui.ON_ACCENT : Ui.STAR);
            float rw = text.measureText("♥");
            c.drawText("♥", end - rw, mid + centre(), text);
            end -= rw + Ui.px(12);
        }
        boolean two = row.sub != null && !row.sub.isEmpty();
        paint(Ui.T_BODY, chosen || row.active ? Ui.MEDIUM : Ui.REGULAR, strong);
        line(c, row.title, x, two ? mid - Ui.px(17) : mid, end);
        if (two) {
            paint(Ui.T_SMALL, Ui.REGULAR, soft);
            line(c, row.sub, x, mid + Ui.px(15), end);
        }
        if (row.progress >= 0f) {
            float y = mid + Ui.px(34);
            fill.setColor(focus ? Ui.alpha(Ui.ON_ACCENT, 0x40) : Ui.SURFACE_3);
            box.set(x, y, end, y + Ui.px(4));
            c.drawRoundRect(box, Ui.px(2), Ui.px(2), fill);
            fill.setColor(focus ? Ui.ON_ACCENT : Ui.ACCENT);
            box.set(x, y, x + (end - x) * row.progress, y + Ui.px(4));
            c.drawRoundRect(box, Ui.px(2), Ui.px(2), fill);
        }
    }

    private void paint(float size, android.graphics.Typeface face, int color) {
        text.setTextSize(Ui.px(size));
        text.setTypeface(face);
        text.setColor(color);
    }

    private float centre() {
        return -(text.ascent() + text.descent()) / 2f;
    }

    private void line(Canvas c, String s, float x, float mid, float end) {
        if (s == null || end <= x) return;
        CharSequence cut = TextUtils.ellipsize(s, text, end - x, TextUtils.TruncateAt.END);
        c.drawText(cut, 0, cut.length(), x, mid + centre(), text);
    }
}
