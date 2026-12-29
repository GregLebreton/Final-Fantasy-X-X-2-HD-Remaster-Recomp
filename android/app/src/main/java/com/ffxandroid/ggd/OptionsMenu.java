package com.ffxandroid.ggd;

import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;

import java.util.ArrayList;
import java.util.List;
import java.util.function.IntConsumer;
import java.util.function.IntSupplier;
import java.util.function.Supplier;

/** The Options menu: categories on the left and compact rows on the top screen; what the chosen
 *  setting does, with its choices as large buttons, on the bottom one (Info). The pad and touch do
 *  the same things. A category without rows is not there. The settings keep the names and defaults
 *  they always had (StartActivity's keys), so nobody's choices change. */
final class OptionsMenu extends View {
    static final int BOTH = 0, X = 1, X2 = 2;
    private static final int GOLD = Color.rgb(216, 181, 106), TEXT = Color.rgb(222, 230, 242), DIM = Color.rgb(150, 162, 186),
            LINE = Color.rgb(108, 127, 160), BLUE = Color.rgb(124, 196, 242), PINK = Color.rgb(240, 140, 188), NIGHT = Color.rgb(12, 15, 30);
    private static final String[] TITLE = { "BOTH GAMES", "FINAL FANTASY X ONLY", "FINAL FANTASY X-2 ONLY" };

    /** One row: a setting with choices, or something to open or do. */
    static final class Row {
        final String name;
        final int game;
        String what = "", affects = "", best = "", note = "", when = "", button = "";
        String[] choices, under;          /* under: a small line below a choice's button */
        int def;
        int shown = 99;                   /* how many choices can be picked (Custom only shows itself) */
        IntSupplier get;
        IntConsumer set;
        Supplier<String> value, say;      /* the text at the right; what replaces note while it has something to say */
        Runnable act;
        boolean start, apart;             /* start: takes effect at the next game start; apart: a gap above it */
        LayoutDemo demo;                  /* a moving picture in place of the text (Info) */
        Supplier<boolean[]> seen;         /* for it: spotlight, battle info down, map down */
        IntSupplier first;                /* and the page outside battle */
        boolean keep;                     /* not touched by Restore defaults */
        boolean sub;                      /* a line under a preset: drawn a step in */
        boolean covered;                  /* set by its preset, which puts it back too */
        boolean preset;                   /* it sets others: put back after them */
        java.util.function.BooleanSupplier only;   /* there only while this says so */
        Row(String name, int game) { this.name = name; this.game = game; }
        Row says(String what, String affects, String best, String note) { this.what = what; this.affects = affects; this.best = best; this.note = note; return this; }
        Row picks(int def, IntSupplier get, IntConsumer set, String... c) { this.def = def; this.get = get; this.set = set; choices = c; return this; }
        Row starts() { start = true; when = "The next time a game starts."; return this; }
        Row does(String button, Supplier<String> value, Runnable act) { this.button = button; this.value = value; this.act = act; return this; }
        int can() { return Math.min(shown, choices.length); }
    }

    static final class Page {
        final String name;
        final List<Row> all = new ArrayList<>(), rows = new ArrayList<>();   /* every line, and those there now */
        Page(String name) { this.name = name; }
        Row add(Row r) { all.add(r); return r; }
        void lay() { rows.clear(); for (Row r : all) if (r.only == null || r.only.getAsBoolean()) rows.add(r); }
    }

    /** An on or off setting as the app has always kept it: a boolean, false unless chosen. */
    static Row flag(SharedPreferences p, String name, int game, String key, boolean trueFirst, String a, String b) {
        return flag(p, name, game, key, trueFirst, false, a, b);
    }

    /** The same for a setting that is `normal` until the player changes it. */
    static Row flag(SharedPreferences p, String name, int game, String key, boolean trueFirst, boolean normal, String a, String b) {
        return new Row(name, game).picks(trueFirst == normal ? 0 : 1, () -> p.getBoolean(key, normal) == trueFirst ? 0 : 1,
                i -> p.edit().putBoolean(key, (i == 0) == trueFirst).apply(), a, b);
    }

    final List<Page> pages = new ArrayList<>();
    /* where the player is, kept while the screen is built again */
    static int page, row;

    private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Typeface serif = Typeface.create(Typeface.SERIF, Typeface.NORMAL), title = Typeface.create(Typeface.SERIF, Typeface.BOLD_ITALIC),
            sans = Typeface.SANS_SERIF, bold = Typeface.create(Typeface.SANS_SERIF, Typeface.BOLD);
    private final Runnable leave;
    private final IntConsumer tint;
    private final UiFeedback feedback;
    Info info;                             /* the bottom screen's half, when there is one */
    boolean alone;                         /* no second screen: a short description under the rows */

    /** leave: Back from the menu. tint: turn the backdrop to a game's colours (0 FFX, 1 FFX-2).
     *  feedback: short vibrations and menu beeps. */
    OptionsMenu(Context c, Runnable leave, IntConsumer tint, UiFeedback feedback) {
        super(c);
        this.leave = leave;
        this.tint = tint;
        this.feedback = feedback;
        setFocusable(true);
        setFocusableInTouchMode(true);
        setDefaultFocusHighlightEnabled(false);
    }

    /** All rows added: the last place picked again. */
    void ready() {
        List<Row> every = new ArrayList<>();
        for (Page g : pages) { g.lay(); every.addAll(settings(g)); }
        for (Page g : pages) for (Row r : g.rows) if (r.name.startsWith("Restore all")) r.does("Restore everything", () -> "", () -> askRestore(r.name, every));
        page = Math.min(page, pages.size() - 1);
        row = Math.min(row, pages.get(page).rows.size() - 1);
        at = -1;
        tinted();
    }

    private static List<Row> settings(Page g) {
        List<Row> of = new ArrayList<>();
        for (Row r : g.all) if (r.choices != null && !r.keep) of.add(r);
        return of;
    }

    /** X: this page's settings back to how they came, after a question. */
    private void restorePage() {
        Page g = pages.get(page);
        List<Row> of = settings(g);
        if (quiet() && !of.isEmpty()) askRestore("Restore " + g.name + " defaults", of);
        refresh();
    }

    /** A setting changed: lines under a preset may come or go. The chosen line stays chosen. */
    private void laid() {
        Page g = pages.get(page);
        Row was = now();
        for (Page o : pages) o.lay();
        int i = g.rows.indexOf(was);
        if (i < 0) { row = Math.min(row, g.rows.size() - 1); at = -1; } else if (i != row) { row = i; at = -1; }
    }

    Row now() { return pages.get(page).rows.get(row); }

    /** No question or text over the rows. */
    boolean quiet() { return ask == null && sheet == null; }

    void refresh() { invalidate(); if (info != null) info.invalidate(); }

    // ---------------------------------------------------------------- what the player does

    private void tinted() { if (now().game != BOTH) tint.accept(now().game - 1); }

    private void go(int to) {
        int n = pages.size();
        page = (to + n) % n;
        row = 0;
        at = -1;
        turned = System.nanoTime();
        tinted();
        refresh();
    }

    private void pick(int to) {
        if (to == row) return;
        row = to;
        tinted();
        refresh();
    }

    void set(int i) {
        Row r = now();
        if (r.choices == null || i < 0 || i >= r.can()) return;
        if (i != r.get.getAsInt()) { r.set.accept(i); laid(); flash = System.nanoTime(); }
        refresh();
    }

    private void step(int d) {
        Row r = now();
        if (r.choices == null) return;
        int n = r.can(), i = r.get.getAsInt();
        set(i >= n ? (d > 0 ? 0 : n - 1) : (i + d + n) % n);   /* from Custom: to the first or the last */
        feedback.tick();
    }

    void act() {
        Row r = now();
        if (r.choices != null) step(1);
        else if (r.act != null) r.act.run();
        feedback.pick();
        refresh();
    }

    /** Back: out of a question or a text first, then out of the menu. */
    void back() {
        feedback.tick();
        if (ask != null) { ask = null; refresh(); }
        else if (sheet != null) { sheet = null; refresh(); }
        else leave.run();
    }

    /* a question over the menu: its lines, and what Yes does (null: there is only OK) */
    private String ask;
    private List<String[]> asked;
    private Runnable yes;
    private boolean no;                    /* the button chosen: Yes, or Cancel */

    private void askRestore(String name, List<Row> of) {
        asked = new ArrayList<>();
        List<Row> changed = new ArrayList<>();
        for (Row r : of) {
            int i = r.get.getAsInt();
            if (r.covered || i == r.def) continue;   /* its preset puts it back */
            if (r.preset) changed.add(r); else changed.add(0, r);   /* presets last: a line under one makes it Custom */
            asked.add(new String[] { r.name, r.choices[i], r.choices[r.def] });
        }
        ask = changed.isEmpty() ? name : name + "?";
        no = false;
        yes = changed.isEmpty() ? null : () -> {
            for (Row r : changed) r.set.accept(r.def);
            for (Row r : of) if (r.preset) r.set.accept(r.def);   /* a line under it may have made it Custom */
            laid();
        };
    }

    private void answer() {
        Runnable y = no ? null : yes;
        ask = null;
        if (y != null) y.run();
        refresh();
    }

    /* a text to read over the rows (Credits): heading lines start with a # */
    private List<String> sheet;            /* wrapped to the width; a line that starts with # is a heading */
    private float scrolled;
    void read(String text) {
        sheet = new ArrayList<>();
        for (String s : text.split("\n", -1)) {
            boolean head = s.startsWith("#");
            p.setTypeface(serif); p.setTextSize(head ? 44 : 30);
            for (s = head ? s.substring(1) : s.replace("\t", "    ").stripTrailing(); ; ) {
                int n = p.breakText(s, true, 1262, null), cut = n;
                if (n < s.length()) { int b = s.lastIndexOf(' ', n); if (b > n / 2) cut = b; }
                sheet.add((head ? "#" : "") + s.substring(0, cut));
                if (cut >= s.length()) break;
                s = s.substring(cut).trim();
            }
        }
        sheetH = sheet.size() * LINEH;
        scrolled = 0;
        refresh();
    }
    private static final float LINEH = 46;
    private void scroll(float by) { scrolled = Math.max(0, Math.min(scrolled + by, Math.max(0, sheetH - 880))); invalidate(); }
    private float sheetH;

    private long moved;

    @Override public boolean onKeyDown(int k, KeyEvent e) {
        boolean again = e.getRepeatCount() > 0;
        int dy = k == KeyEvent.KEYCODE_DPAD_UP ? -1 : k == KeyEvent.KEYCODE_DPAD_DOWN ? 1 : 0;
        int dx = k == KeyEvent.KEYCODE_DPAD_LEFT ? -1 : k == KeyEvent.KEYCODE_DPAD_RIGHT ? 1 : 0;
        int dp = k == KeyEvent.KEYCODE_BUTTON_L1 ? -1 : k == KeyEvent.KEYCODE_BUTTON_R1 ? 1 : 0;
        if (dy != 0) {
            if (sheet != null) { scroll(dy * (again ? 60 : 110)); return true; }
            if (ask != null) return true;
            long t = e.getEventTime();
            if (again && t - moved < 95) return true;          /* held: a steady pace */
            moved = t;
            int n = pages.get(page).rows.size(), to = row + dy;
            if (to < 0 || to >= n) { if (again) return true; to = (to + n) % n; }   /* held, it stops at the end; pressed, it goes round */
            pick(to);
            return true;
        }
        if (dx != 0) {
            if (again) return true;
            if (ask != null) { if (yes != null) { no = !no; invalidate(); } }
            else if (sheet == null) step(dx);
            return true;
        }
        if (dp != 0) {
            if (sheet != null) scroll(dp * 830);
            else if (!again && ask == null) go(page + dp);
            return true;
        }
        return k == KeyEvent.KEYCODE_BUTTON_A || k == KeyEvent.KEYCODE_DPAD_CENTER || k == KeyEvent.KEYCODE_ENTER
                || k == KeyEvent.KEYCODE_BUTTON_B || k == KeyEvent.KEYCODE_BUTTON_X || super.onKeyDown(k, e);
    }

    @Override public boolean onKeyUp(int k, KeyEvent e) {
        if (k == KeyEvent.KEYCODE_BUTTON_A || k == KeyEvent.KEYCODE_DPAD_CENTER || k == KeyEvent.KEYCODE_ENTER) {
            if (ask != null) answer(); else if (sheet != null) back(); else act();
            return true;
        }
        if (k == KeyEvent.KEYCODE_BUTTON_B) { back(); return true; }
        if (k == KeyEvent.KEYCODE_BUTTON_X) { restorePage(); return true; }
        return super.onKeyUp(k, e);
    }

    /* what can be touched, as drawn last (in the 1920 x 1080 the menu is drawn in) */
    private static final class Spot { RectF r; Runnable go; }
    private final List<Spot> spots = new ArrayList<>();
    private void spot(float l, float t, float r, float b, Runnable go) {
        if (inList) { t = Math.max(t - off, LISTTOP); b = Math.min(b - off, floor()); if (b <= t) return; }
        Spot s = new Spot(); s.r = new RectF(l, t, r, b); s.go = go; spots.add(s);
    }

    /* the rows scroll when a page has more than fit: after the chosen row, or by a finger */
    private static final float LISTTOP = 116;
    private float floor() { return alone ? 850 : 974; }   /* one screen: the chosen setting's text needs its place below */
    private float off, offTo, offMax;
    private int offRow = -1, offPage = -1;
    private boolean inList;                /* spots of the rows: placed as scrolled, and only where they show */
    private float downX, downY, lastY;
    private boolean dragged;

    @Override public boolean onTouchEvent(MotionEvent e) {
        float x = (e.getX() - offX) / k, y = (e.getY() - offY) / k;
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                downX = x; downY = lastY = y; dragged = false;
                return true;
            case MotionEvent.ACTION_MOVE:
                if (Math.hypot(x - downX, y - downY) > 28) dragged = true;
                if (dragged && sheet != null && ask == null) scroll(lastY - y);
                else if (dragged && ask == null && offMax > 0 && downX > LEFT) { off = offTo = Math.max(0, Math.min(offTo + lastY - y, offMax)); invalidate(); }
                lastY = y;
                return true;
            case MotionEvent.ACTION_UP:
                if (dragged) return true;
                for (int i = spots.size() - 1; i >= 0; i--) if (spots.get(i).r.contains(downX, downY)) { spots.get(i).go.run(); break; }
                requestFocus();
                return true;
            default: return true;
        }
    }

    // ---------------------------------------------------------------- drawing

    private float k = 1, offX, offY;
    private float at = -1;                 /* where the gold frame is drawn, on its way to the chosen row */
    private long drawn, turned, flash;

    private static float since(long t, float ms) { return Math.min(1f, (System.nanoTime() - t) / 1e6f / ms); }

    private static float say(Canvas c, Paint p, Typeface f, String s, float x, float y, float size, int col, Paint.Align al) {
        p.setTypeface(f); p.setTextSize(size); p.setColor(col); p.setTextAlign(al);
        c.drawText(s, x, y, p);
        return p.measureText(s);
    }

    private static void box(Canvas c, Paint p, float l, float t, float r, float b, float round, int a, int z, boolean across, int edge, float wide) {
        p.setShader(new LinearGradient(l, t, across ? r : l, across ? t : b, a, z, Shader.TileMode.CLAMP));
        p.setColor(Color.WHITE);
        c.drawRoundRect(l, t, r, b, round, round, p);
        p.setShader(null);
        if (wide <= 0) return;
        p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(wide); p.setColor(edge);
        c.drawRoundRect(l + wide / 2, t + wide / 2, r - wide / 2, b - wide / 2, round, round, p);
        p.setStyle(Paint.Style.FILL);
    }

    private static void ornament(Canvas c, Paint p, float l, float r, float y) {
        p.setShader(new LinearGradient(l, 0, r, 0, new int[] { Color.TRANSPARENT, Color.rgb(192, 192, 204), Color.TRANSPARENT }, null, Shader.TileMode.CLAMP));
        p.setColor(Color.WHITE);
        c.drawRect(l, y - 1, r, y + 1, p);
        p.setShader(null);
        p.setColor(Color.rgb(214, 214, 224));
        c.save(); c.rotate(45, (l + r) / 2, y);
        c.drawRect((l + r) / 2 - 6, y - 6, (l + r) / 2 + 6, y + 6, p);
        c.restore();
    }

    /** The mark of a setting that takes effect at the next game start: a round arrow. */
    private static void again(Canvas c, Paint p, float x, float y, float r, int col) {
        p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(r * 0.26f); p.setColor(col); p.setStrokeCap(Paint.Cap.ROUND);
        c.drawArc(x - r, y - r, x + r, y + r, -30, 290, false, p);
        p.setStyle(Paint.Style.FILL);
        android.graphics.Path a = new android.graphics.Path();
        float ex = x + r * 0.87f, ey = y - r * 0.5f;
        a.moveTo(ex + r * 0.45f, ey - r * 0.62f); a.lineTo(ex + r * 0.3f, ey + r * 0.42f); a.lineTo(ex - r * 0.6f, ey + r * 0.02f); a.close();
        c.drawPath(a, p);
        p.setStrokeCap(Paint.Cap.BUTT);
    }

    private static void arrow(Canvas c, Paint p, float x, float y, float s, boolean right, int col) {
        p.setColor(col);
        android.graphics.Path a = new android.graphics.Path();
        float d = right ? s : -s;
        a.moveTo(x + d, y); a.lineTo(x - d, y - s * 1.05f); a.lineTo(x - d, y + s * 1.05f); a.close();
        c.drawPath(a, p);
    }

    private void more(Canvas c, float x, float y, int d) {
        android.graphics.Path a = new android.graphics.Path();
        a.moveTo(x, y + d * 8); a.lineTo(x - 17, y - d * 8); a.lineTo(x + 17, y - d * 8); a.close();
        p.setColor(GOLD);
        c.drawPath(a, p);
    }

    static int color(int game) { return game == X ? BLUE : game == X2 ? PINK : DIM; }

    /** Lines of text no wider than w; returns the y below them. */
    private static float wrap(Canvas c, Paint p, Typeface f, String s, float x, float y, float w, float size, float line, int col) {
        p.setTypeface(f); p.setTextSize(size); p.setColor(col); p.setTextAlign(Paint.Align.LEFT);
        StringBuilder l = new StringBuilder();
        for (String word : s.split(" ")) {
            if (l.length() > 0 && p.measureText(l + " " + word) > w) { if (c != null) c.drawText(l.toString(), x, y, p); y += line; l.setLength(0); }
            if (l.length() > 0) l.append(' ');
            l.append(word);
        }
        if (c != null) c.drawText(l.toString(), x, y, p);
        return y + line;
    }

    private static final float LEFT = 500, ROWH = 78, PITCH = 88;

    @Override protected void onDraw(Canvas c) {
        float w = getWidth(), h = getHeight();
        if (w == 0 || h == 0) return;
        k = Math.min(w / 1920f, h / 1080f);
        offX = (w - 1920 * k) / 2; offY = (h - 1080 * k) / 2;
        spots.clear();
        /* the dark panel on the left, over the whole height */
        float edge = offX + LEFT * k;
        p.setShader(new LinearGradient(0, 0, edge, 0, new int[] { Color.argb(243, 22, 22, 24), Color.argb(236, 44, 44, 48), Color.argb(243, 26, 26, 28) }, null, Shader.TileMode.CLAMP));
        p.setColor(Color.WHITE);
        c.drawRect(0, 0, edge, h, p);
        p.setShader(null);
        p.setColor(Color.argb(165, 120, 120, 130));
        c.drawRect(edge, 0, edge + 3 * k, h, p);
        p.setColor(Color.argb(96, 4, 6, 18));   /* the moving backdrop a little darker behind the rows */
        c.drawRect(edge + 3 * k, 0, w, h, p);
        c.save();
        c.translate(offX, offY);
        c.scale(k, k);
        p.setLetterSpacing(0.2f);
        say(c, p, sans, "OPTIONS", LEFT / 2 + 4, 92, 46, GOLD, Paint.Align.CENTER);
        p.setLetterSpacing(0f);
        ornament(c, p, 36, LEFT - 36, 128);
        for (int i = 0; i < pages.size(); i++) {
            float t = 156 + i * 92;
            boolean on = i == page;
            if (on) {
                box(c, p, 36, t, LEFT - 36, t + 84, 6, Color.argb(84, 216, 181, 106), Color.argb(8, 216, 181, 106), true, 0, 0);
                p.setColor(GOLD);
                c.drawRect(36, t + 12, 42, t + 72, p);
            }
            say(c, p, serif, pages.get(i).name, 66, t + 56, 40, on ? Color.WHITE : TEXT, Paint.Align.LEFT);
            final int to = i;
            spot(0, t - 4, LEFT, t + 88, () -> { if (to != page) go(to); });
        }

        float in = since(turned, 140), l = 540, r = 1880;
        Page g = pages.get(page);
        p.setShadowLayer(16, 0, 0, Color.rgb(74, 120, 216));
        say(c, p, title, g.name, l, 102, 60, Color.WHITE, Paint.Align.LEFT);
        p.clearShadowLayer();

        float y = 122;
        int group = -1;
        float[] top = new float[g.rows.size()];
        for (int i = 0; i < top.length; i++) {
            Row o = g.rows.get(i);
            if (o.apart) y += 26;
            else if (o.game != group) { group = o.game; y += 58; }
            top[i] = y;
            y += PITCH;
        }
        if (at < 0) at = top[row];
        long t = System.nanoTime();
        offMax = Math.max(0, y - (PITCH - ROWH) - floor());
        boolean turnedTo = page != offPage;
        if (turnedTo || row != offRow) {
            offPage = page;
            offRow = row;
            if (turnedTo) offTo = 0;
            offTo = row == 0 ? 0 : Math.min(Math.max(offTo, top[row] + ROWH + 30 - floor()), top[row] - 190);
        }
        offTo = Math.max(0, Math.min(offTo, offMax));
        off = turnedTo ? offTo : off + (offTo - off) * (1 - (float) Math.exp(-Math.min(0.1f, (t - drawn) / 1e9f) * 22));
        if (Math.abs(offTo - off) < 0.6f) off = offTo; else postInvalidateOnAnimation();
        at += (top[row] - at) * (1 - (float) Math.exp(-Math.min(0.1f, (t - drawn) / 1e9f) * 28));
        drawn = t;
        if (Math.abs(top[row] - at) < 0.6f) at = top[row]; else postInvalidateOnAnimation();
        if (in < 1 || since(flash, 220) < 1) postInvalidateOnAnimation();

        c.save();
        if (offMax > 0) c.clipRect(LEFT + 3, LISTTOP, 1920, floor() + 6);
        c.translate((1 - in) * 26, -off);
        inList = true;
        group = -1;
        for (int i = 0; i < top.length; i++) {
            Row o = g.rows.get(i);
            if (!o.apart && o.game != group) {
                group = o.game;
                float e = l + say(c, p, serif, TITLE[group], l, top[i] - 16, 30, color(group), Paint.Align.LEFT) + 20;
                p.setShader(new LinearGradient(e, 0, r, 0, (color(group) & 0xFFFFFF) | 0x80000000, color(group) & 0xFFFFFF, Shader.TileMode.CLAMP));
                p.setColor(Color.WHITE);
                c.drawRect(e, top[i] - 27, r, top[i] - 25, p);
                p.setShader(null);
            }
            box(c, p, l, top[i], r, top[i] + ROWH, 5, Color.argb(214, 10, 13, 28), Color.argb(170, 16, 24, 48), true, Color.argb(107, 108, 127, 160), 2);
        }
        /* the gold frame, between two rows for a moment as it moves */
        float glow = 1 - since(flash, 220);
        for (int j = 3; j > 0; j--) {
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(3 + j * 6); p.setColor(Color.argb(24 + Math.round(glow * 40), 216, 181, 106));
            c.drawRoundRect(l, at, r, at + ROWH, 7, 7, p);
            p.setStyle(Paint.Style.FILL);
        }
        box(c, p, l, at, r, at + ROWH, 5, Color.argb(238, 74, 63, 37), Color.argb(222, 36, 42, 66), true, GOLD, 3.5f);

        for (int i = 0; i < top.length; i++) {
            Row o = g.rows.get(i);
            float base = top[i] + 53, x = l + (o.sub ? 84 : 28);
            boolean on = i == row;
            if (o.game != BOTH) { p.setColor(color(o.game)); c.drawRect(l, top[i], l + 8, top[i] + ROWH, p); }
            if (o.sub) { p.setColor(on ? GOLD : Color.rgb(95, 109, 136)); c.drawRect(l + 44, top[i] + 18, l + 47, top[i] + 41, p); c.drawRect(l + 44, top[i] + 38, l + 66, top[i] + 41, p); }
            x += say(c, p, serif, o.name, x, base, 38, on ? Color.WHITE : o.apart ? Color.rgb(201, 210, 226) : TEXT, Paint.Align.LEFT) + 18;
            if (o.game != BOTH) {
                String s = o.game == X ? "FFX" : "X-2";
                p.setTypeface(bold); p.setTextSize(23);
                float cw = p.measureText(s) + 24;
                p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(2); p.setColor(color(o.game));
                c.drawRoundRect(x, top[i] + 23, x + cw, top[i] + 56, 5, 5, p);
                p.setStyle(Paint.Style.FILL);
                say(c, p, bold, s, x + cw / 2, top[i] + 48, 23, color(o.game), Paint.Align.CENTER);
                x += cw + 18;
            }
            if (o.start) again(c, p, x + 13, top[i] + 40, 11, GOLD);
            final int to = i;
            spot(l, top[i] - 5, r, top[i] + ROWH + 5, () -> { if (to != row) pick(to); else if (now().choices == null) act(); });
            if (o.choices != null) {
                String v = o.choices[o.get.getAsInt()];
                int col = on ? GOLD : Color.rgb(95, 109, 136);
                arrow(c, p, r - 38, top[i] + 39, 11, true, col);
                float vw = say(c, p, serif, v, r - 78, base, 38, Color.WHITE, Paint.Align.RIGHT);
                float a = r - 78 - vw - 40;
                arrow(c, p, a, top[i] + 39, 11, false, col);
                spot(r - 84, top[i] - 5, r, top[i] + ROWH + 5, () -> { pick(to); step(1); });
                spot(a - 50, top[i] - 5, a + 32, top[i] + ROWH + 5, () -> { pick(to); step(-1); });
            } else if (o.value != null) say(c, p, serif, o.value.get(), r - 28, base, 36, o.act == null ? DIM : Color.WHITE, Paint.Align.RIGHT);
        }
        c.restore();
        inList = false;
        if (offMax > 0) {   /* more above, more below */
            if (off > 4) more(c, (l + r) / 2, LISTTOP - 14, -1);
            if (off < offMax - 4) more(c, (l + r) / 2, floor() + 22, 1);
        }
        if (alone) wrap(c, p, serif, now().what, l, Math.min(y, floor() + 10) + 50, r - l, 34, 42, TEXT);

        foot(c, l, r);
        if (sheet != null) drawSheet(c, l, r);
        if (ask != null) drawAsk(c);
        c.restore();
    }

    private float key(Canvas c, float x, String s, Runnable go) {
        p.setTypeface(sans); p.setTextSize(28);
        float w = Math.max(44, p.measureText(s) + 26);
        p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(2); p.setColor(Color.rgb(135, 147, 172));
        c.drawRoundRect(x, 1014, x + w, 1054, 20, 20, p);
        p.setStyle(Paint.Style.FILL);
        say(c, p, sans, s, x + w / 2, 1044, 28, Color.WHITE, Paint.Align.CENTER);
        if (go != null) spot(x - 14, 992, x + w + 14, 1080, go);
        return x + w + 10;
    }

    private void foot(Canvas c, float l, float r) {
        int col = Color.rgb(188, 198, 214);
        float x = l;
        p.setShader(new LinearGradient(0, 978, 0, 1020, Color.argb(0, 5, 8, 20), Color.argb(205, 5, 8, 20), Shader.TileMode.CLAMP));
        p.setColor(Color.WHITE);
        c.drawRect(LEFT + 3, 978, 1920 + offX / k, 1080 + offY / k, p);
        p.setShader(null);
        if (sheet == null && ask == null) {
            x = key(c, x, "L1", () -> go(page - 1));
            x = key(c, x, "R1", () -> go(page + 1));
            x += say(c, p, sans, "Category", x, 1044, 29, col, Paint.Align.LEFT) + 40;
            if (now().choices != null) {
                x = key(c, x, "\u25C4 \u25BA", () -> step(1));
                x += say(c, p, sans, "Change", x, 1044, 29, col, Paint.Align.LEFT) + 40;
            } else if (now().act != null) {
                x = key(c, x, "A", this::act);
                x += say(c, p, sans, "Select", x, 1044, 29, col, Paint.Align.LEFT) + 40;
            }
        }
        if (sheet != null) {
            x = key(c, x, "L1", () -> scroll(-830));
            x = key(c, x, "R1", () -> scroll(830));
            x += say(c, p, sans, "Page", x, 1044, 29, col, Paint.Align.LEFT) + 40;
        }
        float s = x;
        x = key(c, x, "B", this::back);
        x += say(c, p, sans, "Back", x, 1044, 29, col, Paint.Align.LEFT);
        spot(s - 10, 992, x + 20, 1080, this::back);
        if (sheet == null && ask == null && !settings(pages.get(page)).isEmpty()) {
            float q = x += 40;
            x = key(c, x, "X", this::restorePage);
            x += say(c, p, sans, "Page defaults", x, 1044, 29, col, Paint.Align.LEFT);
            spot(q - 10, 992, x + 20, 1080, this::restorePage);
        }
        if (sheet == null) for (Row o : pages.get(page).rows) if (o.start) {
            float w = say(c, p, sans, "Next game start", r, 1044, 29, GOLD, Paint.Align.RIGHT);
            again(c, p, r - w - 24, 1034, 11, GOLD);
            break;
        }
    }

    private void drawSheet(Canvas c, float l, float r) {
        spots.clear();
        box(c, p, l - 10, 40, r + 10, 980, 8, Color.argb(250, 12, 15, 30), Color.argb(250, 18, 24, 46), false, GOLD, 3);
        c.save();
        c.clipRect(l, 60, r, 960);
        for (int i = Math.max(0, (int) (scrolled / LINEH) - 1), n = Math.min(sheet.size(), i + 23); i < n; i++) {
            String s = sheet.get(i);
            float y = 112 + i * LINEH - scrolled;
            if (s.startsWith("#")) say(c, p, serif, s.substring(1), l + 34, y, 44, GOLD, Paint.Align.LEFT);
            else say(c, p, serif, s, l + 34, y, 30, TEXT, Paint.Align.LEFT);
        }
        c.restore();
        if (sheetH > 880) {   /* how far down */
            float len = Math.max(40, 860 * 880 / sheetH), a = 80 + (860 - len) * scrolled / (sheetH - 880);
            p.setColor(Color.argb(200, 216, 181, 106));
            c.drawRoundRect(r - 8, a, r - 2, a + len, 3, 3, p);
        }
        foot(c, l, r);
    }

    private void drawAsk(Canvas c) {
        spots.clear();
        p.setColor(Color.argb(190, 3, 5, 14));
        c.drawRect(-offX / k, -offY / k, 1920 + offX / k, 1080 + offY / k, p);
        int n = Math.max(1, asked.size());
        float line = 54, hh = 250 + n * line, l = 440, r = 1480, t = (1080 - hh) / 2;
        box(c, p, l, t, r, t + hh, 8, Color.argb(252, 12, 15, 30), Color.argb(252, 18, 24, 46), false, GOLD, 3);
        say(c, p, serif, ask, l + 50, t + 76, 48, GOLD, Paint.Align.LEFT);
        float y = t + 142;
        if (asked.isEmpty()) say(c, p, serif, "Everything is at its default already.", l + 50, y, 38, TEXT, Paint.Align.LEFT);
        for (String[] a : asked) {
            say(c, p, serif, a[0], l + 50, y, 38, TEXT, Paint.Align.LEFT);
            float w = say(c, p, serif, a[2], r - 50, y, 38, Color.WHITE, Paint.Align.RIGHT);
            arrow(c, p, r - 50 - w - 28, y - 12, 9, true, GOLD);
            say(c, p, serif, a[1], r - 50 - w - 56, y, 38, DIM, Paint.Align.RIGHT);
            y += line;
        }
        float b = t + hh - 116, m = (l + r) / 2;
        if (yes == null) { button(c, l + 50, b, r - 50, "OK", true); spot(l, b - 14, r, b + 100, this::answer); }
        else {
            button(c, l + 50, b, m - 12, "Restore", !no);
            button(c, m + 12, b, r - 50, "Cancel", no);
            spot(l, b - 14, m, b + 100, () -> { no = false; answer(); });
            spot(m, b - 14, r, b + 100, this::back);
        }
    }

    private void button(Canvas c, float l, float t, float r, String s, boolean on) {
        box(c, p, l, t, r, t + 82, 6, on ? Color.rgb(90, 76, 42) : Color.rgb(38, 42, 54), on ? Color.rgb(42, 36, 23) : Color.rgb(18, 20, 28), false, on ? GOLD : LINE, 3);
        say(c, p, serif, s, (l + r) / 2, t + 54, 38, on ? Color.WHITE : TEXT, Paint.Align.CENTER);
    }

    // ---------------------------------------------------------------- the bottom screen

    /** What the chosen row does, what it touches and what is a good choice, over its choices as buttons. */
    static final class Info extends View {
        private final OptionsMenu m;
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private float k = 1, offX, offY;
        private final RectF[] at = new RectF[8];
        private int buttons;

        Info(Context c, OptionsMenu m) { super(c); this.m = m; }

        @Override protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight();
            if (w == 0 || h == 0) return;
            k = Math.min(w / 1240f, h / 1080f);
            offX = (w - 1240 * k) / 2; offY = (h - 1080 * k) / 2;
            c.save();
            c.translate(offX, offY);
            c.scale(k, k);
            Row o = m.now();
            if (o.demo != null) {
                int on = o.get.getAsInt(), n = Math.max(o.can(), on + 1);
                for (int i = 0; i < n; i++) if (at[i] == null) at[i] = new RectF();
                boolean[] is = o.seen.get();
                o.demo.draw(c, k, on, n, is[0], is[1], is[2], o.first.getAsInt(), at, android.os.SystemClock.uptimeMillis());
                buttons = n;
                c.restore();
                postInvalidateDelayed(BattlePanel.calm ? 500 : 33);
                return;
            }
            box(c, p, 36, 36, 1204, 836, 8, Color.argb(212, 7, 11, 28), Color.argb(212, 7, 11, 28), false, Color.argb(115, 108, 127, 160), 2);
            float l = 84, r = 1156;
            say(c, p, m.bold, TITLE[o.game], l, 100, 28, color(o.game), Paint.Align.LEFT);
            p.setShadowLayer(14, 0, 0, Color.rgb(74, 120, 216));
            p.setTypeface(m.serif); p.setTextSize(74);
            say(c, p, m.serif, o.name, l, 180, Math.min(74, 74 * (r - l) / p.measureText(o.name)), Color.WHITE, Paint.Align.LEFT);
            p.clearShadowLayer();
            ornament(c, p, l, r, 220);
            float y = wrap(c, p, m.serif, o.what, l, 290, r - l, 45, 57, Color.rgb(230, 235, 245)) + 8;
            y = line(c, "Affects", o.affects, l, r, y);
            y = line(c, "Recommended", o.best, l, r, y);
            String say = o.say == null ? "" : o.say.get();
            y = line(c, "Note", say.isEmpty() ? o.note : say, l, r, y);
            if (o.start) again(c, p, l + 12, y - 13, 12, GOLD);
            line(c, o.start ? "     When" : "When", o.when, l, r, y);

            buttons = 0;
            if (o.choices != null) {
                int i = o.get.getAsInt(), n = Math.max(o.can(), i + 1);
                float gap = 20, bw = (1168 - gap * (n - 1)) / n;
                for (int j = 0; j < n; j++) key(c, j, 36 + j * (bw + gap), bw, o.choices[j], (o.under != null ? o.under[j] : ""), j == o.def, j == i);
            } else if (o.act != null) key(c, 0, 36, 1168, o.button, "", false, false);
            c.restore();
        }

        private float line(Canvas c, String head, String s, float l, float r, float y) {
            if (s.isEmpty()) return y;
            say(c, p, m.serif, head, l, y, 38, GOLD, Paint.Align.LEFT);
            return wrap(c, p, m.serif, s, l + 292, y, r - l - 292, 38, 48, Color.rgb(207, 215, 230)) + 12;
        }

        private void key(Canvas c, int j, float l, float w, String s, String under, boolean def, boolean on) {
            float t = 868, b = 1044;
            boolean held = j == down;
            box(c, p, l, t, l + w, b, 8, on ? Color.rgb(90, 76, 42) : held ? Color.rgb(62, 68, 88) : Color.rgb(38, 42, 54),
                    on ? Color.rgb(42, 36, 23) : held ? Color.rgb(36, 40, 54) : Color.rgb(18, 20, 28), false, on || held ? GOLD : LINE, 3.5f);
            int small = (under.isEmpty() ? 0 : 1) + (def ? 1 : 0);
            p.setTypeface(m.serif); p.setTextSize(44);
            float size = Math.min(44, 44 * (w - 28) / p.measureText(s)), y = (t + b) / 2 + 15 - small * 18;
            say(c, p, m.serif, s, l + w / 2, y, size, on ? Color.WHITE : TEXT, Paint.Align.CENTER);
            if (!under.isEmpty()) say(c, p, m.sans, under, l + w / 2, y += 40, 29, on ? Color.rgb(227, 207, 157) : DIM, Paint.Align.CENTER);
            if (def) say(c, p, m.sans, "default", l + w / 2, y + 38, 29, on ? Color.rgb(227, 207, 157) : DIM, Paint.Align.CENTER);
            at[j] = new RectF(l - 10, t - 20, l + w + 10, 1080);
            buttons = j + 1;
        }

        private int down = -1;
        private int hit(MotionEvent e) {
            float x = (e.getX() - offX) / k, y = (e.getY() - offY) / k;
            for (int i = 0; i < buttons; i++) if (at[i].contains(x, y)) return i;
            return -1;
        }

        @Override public boolean onTouchEvent(MotionEvent e) {
            if (m.ask != null || m.sheet != null) return true;   /* answered on the top screen */
            switch (e.getActionMasked()) {
                case MotionEvent.ACTION_DOWN: down = hit(e); invalidate(); break;
                case MotionEvent.ACTION_UP:
                    int i = hit(e), was = down;
                    down = -1;
                    if (i >= 0 && i == was) { if (m.now().choices != null) m.set(i); else m.act(); }
                    invalidate();
                    break;
                case MotionEvent.ACTION_CANCEL: down = -1; invalidate(); break;
                default: break;
            }
            return true;
        }
    }
}
