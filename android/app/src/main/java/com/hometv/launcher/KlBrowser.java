package com.hometv.launcher;

import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.util.List;

/**
 * Kijkluister: de pagina-indeling van Live tv, Radio en Eigen video's: links de groepen, midden de lijst, rechts wat
 * je over de keuze moet weten, met bij Live tv de gids van die zender. Links en rechts wisselen van kolom, op en neer
 * lopen in de kolom, en op vanaf de bovenste rij gaat naar de menubalk.
 */
abstract class KlBrowser extends Screen implements KlKeys {
    private static final int TOP = 176, FOOT = 96;
    private static final int GROUPS_W = 330, ITEMS_W = 760, GAP = 28;
    private static final int DIGIT_MS = 1600;

    final MainActivity activity;
    final Shell shell;
    final FrameLayout page;
    final KlListView groupsView, itemsView, moreView;
    final TextView eyebrow, title, sub, body, empty;
    private final View details;
    private final boolean top;
    private List<String> groupNames;
    private int group = -1;
    private String digits = "";
    private final Runnable jump = this::jumpNow;
    private final Runnable showDetails = this::fillDetails;

    KlBrowser(MainActivity activity, String label, FrameLayout page, boolean top, float rowH) {
        super(label, page, Layer.PAGE);
        this.activity = activity;
        this.shell = activity.shell();
        this.page = page;
        this.top = top;
        groupsView = new KlListView(activity, 64, "kl-groups", false, v -> toItems());
        itemsView = new KlListView(activity, rowH, "kl-items", true, v -> {
            if (itemsView().count() > 0) open(itemsView().selected());
        });
        moreView = new KlListView(activity, 62, "kl-more", false, v -> {
            if (itemsView().count() > 0) open(itemsView().selected());
        });
        float x = Ui.SAFE_X;
        add(groupsView, x, GROUPS_W);
        x += GROUPS_W + GAP;
        add(itemsView, x, ITEMS_W);
        x += ITEMS_W + GAP + 8;
        float w = Ui.STAGE_W - Ui.SAFE_X - x;

        LinearLayout d = PaneParts.column(activity);
        eyebrow = PaneParts.eyebrow(activity, "");
        title = Ui.text(activity, 40, Ui.TEXT_1, Ui.display(Ui.REGULAR));
        title.setMaxLines(2);
        title.setEllipsize(android.text.TextUtils.TruncateAt.END);
        sub = Ui.text(activity, Ui.T_BODY, Ui.TEXT_2, Ui.REGULAR);
        sub.setMaxLines(2);
        body = Ui.text(activity, Ui.T_SMALL, Ui.TEXT_2, Ui.REGULAR);
        body.setLineSpacing(0f, 1.35f);
        body.setMaxLines(6);
        body.setEllipsize(android.text.TextUtils.TruncateAt.END);
        d.addView(eyebrow);
        d.addView(title, PaneParts.wide(10));
        d.addView(sub, PaneParts.wide(10));
        d.addView(body, PaneParts.wide(14));
        LinearLayout.LayoutParams more = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f);
        more.topMargin = Ui.px(22);
        d.addView(moreView, more);
        details = d;
        add(d, x, w);

        empty = Ui.text(activity, Ui.T_H3, Ui.TEXT_2, Ui.REGULAR);
        empty.setLineSpacing(0f, 1.4f);
        empty.setVisibility(View.GONE);
        FrameLayout.LayoutParams e = new FrameLayout.LayoutParams(Ui.px(ITEMS_W - 40), ViewGroup.LayoutParams.WRAP_CONTENT);
        e.leftMargin = Ui.px(Ui.SAFE_X + GROUPS_W + GAP + 18);
        e.topMargin = Ui.px(TOP + 24);
        page.addView(empty, e);
        page.addView(Kit.guide(activity, activity.getString(guide()), ""));

        itemsView.setOnSelect(() -> {
            // Even wachten: bij vasthouden van omlaag hoeft het paneel niet elke rij te volgen.
            page.removeCallbacks(showDetails);
            page.postDelayed(showDetails, 90);
        });
        groupsView.setOnSelect(() -> showGroup(groupsView.selected()));
        moreView.setOnSelect(() -> moreSelected(moreView.selected()));
    }

    /** Voor de luisteraars in de constructor, die een nog niet toegekend veld niet mogen noemen. */
    private KlListView itemsView() {
        return itemsView;
    }

    private void add(View v, float left, float width) {
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(Ui.px(width), Ui.px(Ui.STAGE_H - TOP - FOOT));
        lp.leftMargin = Ui.px(left);
        lp.topMargin = Ui.px(TOP);
        page.addView(v, lp);
    }

    // ---- Wat een pagina invult ---------------------------------------------------------------------------------------

    abstract int guide();

    abstract List<String> groupNames();

    /** De rijen van een groep. */
    abstract KlListView.Source items(int group);

    abstract void open(int item);

    abstract void favourite(int item);

    /** Vult eyebrow, title, sub, body en eventueel {@link #moreView}. */
    abstract void details(int item);

    abstract CharSequence emptyText(int group);

    void moreSelected(int index) {
    }

    /** De rij van een ingetoetst nummer in de huidige lijst, of -1. */
    int rowOf(int number) {
        return -1;
    }

    // ---- Tonen -------------------------------------------------------------------------------------------------------

    int group() {
        return group;
    }

    void start(int firstGroup) {
        groupNames = groupNames();
        groupsView.setSource(groupSource);
        groupsView.select(firstGroup, false);
        if (group != firstGroup) showGroup(firstGroup);
    }

    /** De gegevens zijn veranderd: alles opnieuw, met behoud van de plek. */
    void reload() {
        String was = group >= 0 && groupNames != null && group < groupNames.size() ? groupNames.get(group) : null;
        groupNames = groupNames();
        int at = Math.max(0, groupNames.indexOf(was));
        groupsView.refresh();
        if (at != groupsView.selected()) groupsView.select(at, false);
        int row = itemsView.selected();
        group = at;
        itemsView.setSource(items(at));
        itemsView.select(row, false);
        filled();
    }

    private final KlListView.Source groupSource = new KlListView.Source() {
        @Override
        public int count() {
            return groupNames == null ? 0 : groupNames.size();
        }

        @Override
        public void bind(int i, KlListView.Row row) {
            row.title = groupNames.get(i);
            row.active = i == group;
        }
    };

    void showGroup(int g) {
        group = g;
        itemsView.setSource(items(g));
        filled();
    }

    private void filled() {
        boolean none = itemsView.count() == 0;
        empty.setText(none ? emptyText(group) : "");
        empty.setVisibility(none ? View.VISIBLE : View.GONE);
        details.setVisibility(none ? View.INVISIBLE : View.VISIBLE);
        itemsView.setVisibility(none ? View.INVISIBLE : View.VISIBLE);
        page.removeCallbacks(showDetails);
        fillDetails();
        if (none && shell.top() == this && shell.focused() == itemsView) shell.focus(groupsView);
    }

    void fillDetails() {
        int i = itemsView.selected();
        if (i < itemsView.count()) details(i);
    }

    /** Zet een rij van het paneel, of verbergt hem als hij leeg is. */
    static void put(TextView v, CharSequence s) {
        v.setText(s);
        v.setVisibility(s == null || s.length() == 0 ? View.GONE : View.VISIBLE);
    }

    private void toItems() {
        if (itemsView.count() > 0) shell.focus(itemsView);
    }

    // ---- Toetsen -----------------------------------------------------------------------------------------------------

    @Override
    View defaultFocus() {
        return itemsView.count() > 0 ? itemsView : groupsView;
    }

    @Override
    boolean onKey(Key key, View focused) {
        if (!(focused instanceof KlListView)) {
            // Uit de menubalk omlaag: naar de lijst.
            if (key == Key.DOWN) {
                shell.focus(defaultFocus());
                return true;
            }
            return false;
        }
        KlListView list = (KlListView) focused;
        switch (key) {
            case UP:
                return list.move(-1) || !top;
            case DOWN:
                list.move(1);
                return true;
            case LEFT:
                if (list == moreView) shell.focus(itemsView);
                else if (list == itemsView) shell.focus(groupsView);
                return true;
            case RIGHT:
                if (list == groupsView) toItems();
                else if (list == itemsView && moreView.count() > 0) shell.focus(moreView);
                return true;
            default:
                return false;
        }
    }

    @Override
    boolean onLongOk(View focused) {
        if (focused != itemsView || itemsView.count() == 0) return false;
        favourite(itemsView.selected());
        return true;
    }

    @Override
    public boolean onRemoteKey(int code) {
        switch (code) {
            case KeyEvent.KEYCODE_CHANNEL_UP:
            case KeyEvent.KEYCODE_PAGE_UP:
                itemsView.move(-itemsView.page());
                return true;
            case KeyEvent.KEYCODE_CHANNEL_DOWN:
            case KeyEvent.KEYCODE_PAGE_DOWN:
                itemsView.move(itemsView.page());
                return true;
            default:
                int d = digit(code);
                if (d < 0 || rowOf(-1) == -1) return false;
                if (digits.length() < 5) digits += d;
                shell.toast(digits);
                page.removeCallbacks(jump);
                page.postDelayed(jump, DIGIT_MS);
                return true;
        }
    }

    private void jumpNow() {
        int number = digits.isEmpty() ? 0 : Integer.parseInt(digits);
        digits = "";
        int row = rowOf(number);
        if (row < 0) {
            shell.toast(activity.getString(R.string.kl_no_channel, number));
            return;
        }
        itemsView.select(row, false);
        if (shell.top() == this) shell.focus(itemsView);
    }

    static int digit(int code) {
        if (code >= KeyEvent.KEYCODE_0 && code <= KeyEvent.KEYCODE_9) return code - KeyEvent.KEYCODE_0;
        if (code >= KeyEvent.KEYCODE_NUMPAD_0 && code <= KeyEvent.KEYCODE_NUMPAD_9) return code - KeyEvent.KEYCODE_NUMPAD_0;
        return -1;
    }

    @Override
    void onLeave() {
        page.removeCallbacks(jump);
        digits = "";
    }
}
