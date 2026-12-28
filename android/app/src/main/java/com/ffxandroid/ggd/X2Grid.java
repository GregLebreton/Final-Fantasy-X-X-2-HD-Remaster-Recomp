package com.ffxandroid.ggd;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RadialGradient;
import android.graphics.RectF;
import android.graphics.Shader;
import android.os.SystemClock;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.List;

/**
 * FFX-2's garment grids: one as it is laid out, with the dresspheres on it, its gates and what
 * they give. In a fight it follows her as she changes; in both, touching the next dressphere
 * walks a path to see what it would earn (nothing is changed in the game). Touching a bonus, or the
 * special dressphere's bar, tells of it and plans the fewest changes to it from where she is.
 */
final class X2Grid {
    private static final int TEXT = X2Screens.TEXT, SOFT = X2Screens.SOFT, DIM = X2Screens.DIM, FAINT = X2Screens.FAINT,
            GOLD = X2Screens.GOLD, GAIN = X2Screens.GAIN;
    /** The gates' colours, by the game's number for them. */
    private static final int[] GATE = { 0, Color.rgb(240, 96, 80), Color.rgb(104, 208, 116), Color.rgb(246, 214, 84), Color.rgb(104, 164, 250) };
    private static final String[] COLOUR = { "", "red", "green", "yellow", "blue" };
    private static final String[] STATS = { "HP", "MP", "Strength", "Defense", "Magic", "Magic Def.", "Agility", "Accuracy", "Evasion", "Luck" };

    private final X2Screens s;
    private final BattlePanel.PanelView v;
    private X2Data data;
    private final byte[] mem = new byte[64 * 16 + 3 * 64];
    private long readAt;
    private boolean read;

    private int girl;
    private int grid = -1;        /* the one looked at from the list, -1: what she wears */
    boolean list;
    private static final int SPECIAL = 99;
    private int bonus = -1;       /* chosen among the bonuses, or SPECIAL */
    /* the path tried by touch, and what it began from */
    private int at = -1, passed, fromAt = -2, fromPassed, fromGrid = -1, steps;
    private final Path shape = new Path();
    private final Paint ink = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG), glow = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF box = new RectF();
    private final Matrix fit = new Matrix();

    X2Grid(X2Screens s, BattlePanel.PanelView v) { this.s = s; this.v = v; }

    void home() { grid = -1; list = false; bonus = -1; fromAt = -2; }
    void open(int g) { grid = g; list = false; bonus = -1; fromAt = -2; }
    /** In a fight: hers. */
    void follow(int who) { girl = who; home(); }

    void swipe(int by) {
        for (int k = 1; k <= 3; k++) {
            int g = Math.floorMod(girl + by * k, 3);
            if (v.battle && fighter(g) == null) continue;
            girl = g;
            bonus = -1;
            return;
        }
    }

    private BattlePanel.Actor fighter(int who) {
        for (BattlePanel.Actor a : v.party) if (a.who == who && a.plate >= 0) return a;
        return null;
    }

    private void refresh() {
        long now = SystemClock.uptimeMillis();
        if (now - readAt < 400) return;
        readAt = now;
        try { read = BattlePanel.nativeX2Grids(mem) == 1; } catch (UnsatisfiedLinkError e) { read = false; }
    }

    /** The dressphere on a point, as it is for her; 0 for none. The three each girl has her own
     *  kind of are placed as one. */
    private int placed(int g, int k) {
        int j = read && k < 16 ? mem[g * 16 + k] & 0xff : 0;
        for (int r = 0; j > 0 && r < X2Screens.ROWS - 1; r++) if (X2Screens.job(r, 0) == j) return X2Screens.job(r, girl);
        return j < 30 ? j : 0;
    }

    /** Where she is on it, by what she wears; -1 when it is not there (a special dressphere). */
    private int stands(int g, int worn, X2Data.Grid d) {
        int k = mem[1024 + 64 * girl + g] & 0xff;
        if (k < d.type.length && d.type[k] == 0 && placed(g, k) == worn) return k;
        for (int i = 0; i < d.type.length; i++) if (d.type[i] == 0 && placed(g, i) == worn) return i;
        return -1;
    }

    // ---------------------------------------------------------------- drawing

    /** Out of a fight: f is the game's field snapshot. */
    void draw(Canvas c, X2Data data, JSONObject f, float iw, float ph) {
        this.data = data;
        refresh();
        float u = v.u, pad = v.pad;
        v.window(c, pad, pad, iw, ph, null);
        JSONArray w = f.optJSONArray("w"), mine = w == null ? null : w.optJSONArray(girl);
        int job = mine == null ? 0 : mine.optInt(0), worn = job == 0 ? -1 : mine.optInt(3, 255);
        s.button(c, "All grids", pad + 1.2f * u, pad + 1.2f * u, 19 * u, 7.2f * u, false, () -> { list = true; s.first(); });
        float bw = 19.4f * u, x = pad + iw - 0.3f * u - 3 * bw;
        for (int g = 0; g < 3; g++) {
            final int who = g;
            float bx = x + g * bw, by = pad + 1.2f * u;
            boolean lit = g == girl;
            v.highlight(c, bx, by, bw - 0.9f * u, 7.2f * u, lit ? X2Screens.LIT : Color.argb(110, 150, 143, 100));
            s.dress().face(c, g, 1, bx + 0.4f * u, by + 0.3f * u, 6.6f * u, 6.9f * u, false);
            v.fitText(c, X2Screens.GIRLS[g], bx + 7.6f * u, by + 4.8f * u, 3.5f * u, 10.4f * u, lit ? TEXT : SOFT);
            if (lit) s.outline(c, bx, by, bw - 0.9f * u, 7.2f * u, GOLD);
            s.spot(bx, by, bw - 0.9f * u, 7.2f * u, () -> { if (girl != who) { girl = who; bonus = -1; } });
        }
        int g = grid >= 0 ? grid : worn;
        X2Data.Grid d = data.layout(g);
        if (d == null) {
            v.fitText(c, X2Screens.GIRLS[girl] + (job == 0 ? " is not with you yet" : " has no garment grid on"), 2 * pad, pad + 18 * u, 4.4f * u, iw - 2 * pad, SOFT);
            return;
        }
        StringBuilder on = new StringBuilder();
        for (int k = 0; w != null && k < 3; k++) {
            JSONArray o = w.optJSONArray(k);
            if (o != null && o.optInt(0) != 0 && o.optInt(3, 255) == g) on.append(on.length() > 0 ? ", " : "Worn by ").append(X2Screens.GIRLS[k]);
        }
        float top = head(c, g, on.toString(), pad + 14.4f * u, iw);
        int start = g == worn ? stands(g, job, d) : -1;
        for (int i = 0; start < 0 && i < d.type.length; i++) if (d.type[i] == 0 && placed(g, i) > 0) start = i;
        for (int i = 0; start < 0 && i < d.type.length; i++) if (d.type[i] == 0) start = i;
        body(c, g, d, start, start < 0 ? 0 : 1 << start, top, pad + ph, iw, false);
    }

    /** In a fight: false when she has none on. */
    boolean fight(Canvas c, X2Data data, int w, int h, Runnable back) {
        this.data = data;
        refresh();
        BattlePanel.Actor a = fighter(girl);
        if (a == null) { swipe(1); a = fighter(girl); }
        X2Data.Grid d = a == null ? null : data.layout(a.plate);
        if (d == null) return false;
        float u = v.u, pad = v.pad, iw = w - 2 * pad, ph = h - 2 * pad;
        v.window(c, pad, pad, iw, ph, null);
        s.button(c, "< Fight", pad + 1.2f * u, pad + 1.2f * u, 17 * u, 9.6f * u, false, back);
        float bw = (iw - 22 * u) / 3, x = pad + 20 * u;
        for (int g = 0; g < 3; g++, x += bw) {   /* how the three are, so that nothing is missed here */
            final BattlePanel.Actor o = fighter(g);
            if (o == null) continue;
            final int who = g;
            float y = pad + 1.2f * u, in = 1.4f * u, tw = bw - u - 2 * in;
            v.step(o, 0.016f);
            v.highlight(c, x, y, bw - u, 9.6f * u, g == girl ? X2Screens.LIT : Color.argb(110, 150, 143, 100));
            v.fitText(c, o.name, x + in, y + 4 * u, 3.4f * u, tw * 0.55f, o.hp == 0 ? FAINT : TEXT);
            v.right(c, Integer.toString(o.hp), x + in + tw, y + 4 * u, 3.2f * u, o.hp * 4 < o.mhp ? X2Screens.LOW : TEXT);
            v.bar(c, x + in, y + 5.3f * u, tw, 1.2f * u, o.mhp > 0 ? (float) o.hp / o.mhp : 0, 0, X2Screens.HP, 0);
            s.atb(o.slot, x + in, y + 7.3f * u, tw, 1.4f * u, true);
            s.spot(x, y, bw - u, 9.6f * u, () -> { girl = who; bonus = -1; leaving = false; });
        }
        float top = head(c, a.plate, "", pad + 16.4f * u, iw);
        int here = stands(a.plate, a.job, d);
        body(c, a.plate, d, here, worn(a, here), top, pad + ph, iw, true);
        leaveWhenDone(back);
        return true;
    }

    /** Its name, what it does, and who has it on; the y under them. */
    private float head(Canvas c, int g, String on, float y, float iw) {
        float u = v.u, ix = 2 * v.pad, right = iw;
        v.small.setTextSize(3.4f * u);
        float ow = on.isEmpty() ? 0 : v.width(v.small, on) + 2 * u;
        v.fitText(c, data.grid(g), ix, y, 5f * u, right - ix - ow, GOLD);
        if (ow > 0) v.right(c, on, right, y, 3.4f * u, GAIN);
        v.fitText(c, data.gridDoes(g), ix, y + 4.9f * u, 3.5f * u, right - ix, TEXT);
        return y + 6.6f * u;
    }

    private boolean empty;   /* nothing placed on it yet: its bare shape is walked */

    private void body(Canvas c, int g, X2Data.Grid d, int start, int done, float top, float bottom, float iw, boolean fight) {
        float u = v.u, x = v.pad + 1.1f * u, w = 60.4f * u, end = bottom - 1.5f * u;
        if (start != fromAt || done != fromPassed || g != fromGrid) {   /* she moved, or another grid: the path begins again */
            fromAt = at = start;
            fromPassed = passed = done;
            fromGrid = g;
            steps = 0;
        }
        empty = true;
        for (int i = 0; i < d.type.length; i++) if (d.type[i] == 0 && placed(g, i) > 0) empty = false;
        boolean own = s.dress().special(girl);
        if (bonus == SPECIAL && !own || bonus >= d.n && bonus != SPECIAL) bonus = -1;
        List<int[]> next = d.steps(at), way = bonus < 0 || at < 0 ? null : route(g, d);
        float bar = own ? 5.4f * u : 0;
        diagram(c, g, d, next, way, x, top, w, end - top - (own ? bar + 0.7f * u : 0), fight || steps > 0);
        if (own) special(c, g, d, x, end - bar, w, bar, fight);
        float rx = x + w + 2 * u, right = v.pad + iw - 1.2f * u;
        if (bonus >= 0) about(c, g, d, way, rx, top, right, end);
        else { float y = nexts(c, g, d, next, rx, top, right, end, fight); bonuses(c, g, d, rx, top, right, y); }
    }

    /** What she can change to now and what each would newly give, at the foot; the y above it. */
    private float nexts(Canvas c, int g, X2Data.Grid d, List<int[]> next, float x, float top, float right, float end, boolean fight) {
        float u = v.u, rh = 5f * u;
        java.util.ArrayList<int[]> can = new java.util.ArrayList<>();
        for (int[] m : next) if (empty || placed(g, m[0]) > 0) { if (gains(d, m).isEmpty()) can.add(m); }
        int at0 = 0;
        for (int[] m : next) if ((empty || placed(g, m[0]) > 0) && !gains(d, m).isEmpty()) can.add(at0++, m);   /* the useful ones first */
        int rows = d.n + (adds(g).isEmpty() ? 0 : 1), most = Math.min(can.size(), 4);
        while (most > 1 && rows > 0 && (end - top - 5.5f * u - rh * most) / rows < 6.4f * u) most--;
        float y = end - rh * Math.max(1, most) - 4.6f * u, base = y + 3.6f * u;
        if (canTouch()) changeButton(c, NORMAL, x, y - 0.4f * u, 19 * u, 5.2f * u);
        else if (inSpecial()) changeButton(c, SPECIAL_OFF, x, y - 0.4f * u, 19 * u, 5.2f * u);
        else v.smallText(c, steps > 0 ? "After " + steps + (steps == 1 ? " change" : " changes") : "Next change", x, base, 3.5f * u, DIM);
        if (steps > 0) s.button(c, "Start again", right - 18 * u, y - 0.4f * u, 18 * u, 5.2f * u, false, this::again);
        else if (can.size() > most) v.right(c, "+" + (can.size() - most) + " more", right, base, 3.1f * u, SOFT);
        if (can.isEmpty()) {
            v.fitText(c, at >= 0 ? "Nothing to change to from here." : off(fight), x, base + rh, 3.3f * u, right - x, SOFT);
            return y;
        }
        for (int i = 0; i < most; i++) {
            final int[] m = can.get(i);
            float by = base + rh * (i + 1);
            List<String> gives = gains(d, m);
            boolean good = !gives.isEmpty();
            if (m[1] >= 0) gate(c, x + 2.4f * u, by - 1.2f * u, 1.7f * u, d.type[m[1]], (passed >> m[1] & 1) != 0);
            v.fitText(c, empty ? "Next place" : data.job(placed(g, m[0])), x + 5.6f * u, by, 3.5f * u, 17 * u, good ? TEXT : SOFT);
            if (good) {
                String t = gives.get(0) + (gives.size() > 1 ? " +" + (gives.size() - 1) : "");
                v.small.setTextSize(3.5f * u);
                v.right(c, t, right, by, 3.5f * u * Math.min(1, 21.5f * u / v.width(v.small, t)), GAIN);
            } else { ink.setStyle(Paint.Style.FILL); ink.setColor(Color.rgb(122, 116, 96)); c.drawRect(right - 2.4f * u, by - 1.4f * u, right - 0.4f * u, by - 1.1f * u, ink); }
            s.spot(x, by - 3.8f * u, right - x, rh, () -> walk(m));
        }
        return y;
    }

    /** Why no place on the grid is hers now. */
    private String off(boolean fight) {
        return fight && s.dress().special(girl) ? "She is in " + data.job(15 + 3 * girl) + "." : "What she wears is not on this grid.";
    }

    /* ---- changing for real (ffx_change.c), when it is turned on: only the first step of a path */
    private int[] first;
    private long askedAt = -10000;

    private static int changing() {
        try { return BattlePanel.nativeX2Changing(); } catch (UnsatisfiedLinkError e) { return -1; }
    }

    private boolean canTouch() { return v.battle && steps == 1 && first != null && !empty && fromAt >= 0 && changing() >= 0; }

    /* the game's kinds of change */
    private static final int NORMAL = 0, SPECIAL_ON = 1, SPECIAL_OFF = 2;

    private void change(int kind) {
        BattlePanel.Actor a = fighter(girl);
        X2Data.Grid d = a == null ? null : data.layout(a.plate);
        if (d == null || a.plate != fromGrid || changing() < 0) return;
        int from = fromAt, to, job, dir = 0;
        if (kind == NORMAL) {
            if (!canTouch()) return;
            int use = 0;
            for (int i = 0; i < d.type.length; i++) if (d.type[i] == 0 && placed(a.plate, i) > 0) use |= 1 << i;
            to = first[0];
            job = placed(a.plate, to);
            dir = d.press(from, to, use);
        } else {
            if (kind == SPECIAL_OFF) from = mem[1024 + 64 * girl + a.plate] & 0xff;   /* the place she left */
            if (from < 0 || from >= d.type.length) return;
            to = from;
            job = kind == SPECIAL_ON ? 15 + 3 * girl : placed(a.plate, from);
        }
        long now = SystemClock.uptimeMillis();
        if (BattlePanel.nativeX2Change(girl, a.plate, from, to, job, dir, kind) == 1) { askedAt = now; leaving = true; }
        else if ((changing() & 15) == 0 || (changing() & 15) > 8) refusedAt = now;
    }

    private boolean leaving;      /* back to the fight once it is done */
    private long refusedAt = -10000, doneAt;
    private static final int RED = Color.rgb(255, 138, 120);

    private static final String[] STOPPED = { "Stopped", "Turn was lost", "You took over", "Can't change now", "Stopped", "Stopped", "Stopped" };
    /** By why she cannot change (can() in ffx_change.c). */
    private static final String[] NOT = { "", "", "ATB filling", "Acting", "Cursed", "Knocked out", "Close the menu", "Not allowed here", "Not here" };
    private static final String[][] HELD = { { "Petrify", "Petrified" }, { "Stop", "Stopped" }, { "Sleep", "Asleep" }, { "Berserk", "Berserk" }, { "Confuse", "Confused" } };

    private String whyNot(int why) {
        BattlePanel.Actor a = fighter(girl);
        if (a != null && why != 4 && why != 5) for (String[] h : HELD) if (a.chips.containsKey(h[0])) return h[1];
        return NOT[Math.min(why, NOT.length - 1)];
    }

    /** The button that does it. It says in its own place how it goes, or why it cannot be; nothing moves. */
    private void changeButton(Canvas c, int kind, float x, float y, float w, float h) {
        final int who = girl;
        v.highlight(c, x, y, w, h, Color.argb(110, 150, 143, 100));
        v.live((lc, now) -> {
            int st = changing(), step = st & 15, why = st >> 8 + 4 * who & 15;
            long t = SystemClock.uptimeMillis();
            boolean busy = step > 0 && step < 9, told = step == 10 && t - askedAt < 4000, able = why < 2;
            String s1 = busy ? "Changing\u2026" : told ? STOPPED[Math.min(st >> 4 & 15, STOPPED.length - 1)] : !able ? whyNot(why)
                    : kind == SPECIAL_OFF ? "Change back" : "Change now";
            boolean flash = !busy && t - refusedAt < 500;   /* touched while it cannot be */
            if (flash) s.outline(lc, x, y, w, h, RED);
            else if (able && !busy && !told) s.outline(lc, x, y, w, h, kind == NORMAL ? GOLD : PINK);
            v.clearText(true);
            v.small.setTextSize(3.3f * v.u);
            float size = 3.3f * v.u * Math.min(1, (w - 1.6f * v.u) / v.width(v.small, s1));
            v.small.setTextAlign(Paint.Align.CENTER);
            v.smallText(lc, s1, x + w / 2, y + h / 2 + 1.2f * v.u, size, busy || able && !told ? TEXT : RED);
            v.small.setTextAlign(Paint.Align.LEFT);
            v.clearText(false);
        });
        s.spot(x, y, w, h, () -> change(kind));
    }

    /** Once a change asked for here is done, the fight again, unless something else was touched. */
    private void leaveWhenDone(Runnable back) {
        v.live((lc, now) -> {
            if (!leaving) return;
            int step = changing() & 15;
            long t = SystemClock.uptimeMillis();
            if (step == 10 || step == 0) leaving = false;
            else if (step != 9) doneAt = t;
            else if (t - doneAt > 500) { leaving = false; v.post(() -> { back.run(); v.dirty = true; v.invalidate(); }); }
        });
    }

    private void again() { at = fromAt; passed = fromPassed; steps = 0; }

    private void walk(int[] m) {
        if (steps == 0) first = m;
        leaving = false;
        passed |= 1 << m[0] | (m[1] >= 0 ? 1 << m[1] : 0);
        at = m[0];
        steps++;
    }

    /** The points passed in this fight. The game marks the one she stands on only as the change menu
     *  opens, before it looks at bonuses and the special dressphere: so it counts all along. */
    private static int worn(BattlePanel.Actor a, int here) { return a.passed | (here >= 0 ? 1 << here : 0); }

    /** For the fight screen's button: { dresspheres worn, on the grid (0: no special one to be had),
     *  whether she can change to the special one now, whether a change would turn a bonus on }. */
    int[] state(BattlePanel.Actor a, X2Data from) {
        int[] r = new int[4];
        X2Data.Grid d = from.layout(a.plate);
        refresh();
        if (d == null || !read || a.who < 0) return r;
        int was = girl;
        girl = a.who;   /* placed() and stands() speak of the girl looked at */
        int here = stands(a.plate, a.job, d), done = worn(a, here), all = 0, have = 0, bare = 0;
        for (int i = 0; i < d.type.length; i++) if (d.type[i] == 0) {
            all++;
            if ((done >> i & 1) != 0) have++;
            if (placed(a.plate, i) == 0) bare++;
        }
        boolean able = here >= 0 && a.hp > 0 && !a.chips.containsKey("Curse");   /* cursed, she cannot change */
        if (bare == 0 && here >= 0 && s.dress().special(girl)) { r[0] = have; r[1] = all; r[2] = able && have == all ? 1 : 0; }
        for (int[] m : d.steps(here)) {
            if (!able || placed(a.plate, m[0]) == 0) continue;
            int then = done | 1 << m[0] | (m[1] >= 0 ? 1 << m[1] : 0);
            for (int k = 0; k < d.n; k++) if (!d.on(k, done) && d.on(k, then)) r[3] = 1;
        }
        girl = was;
        return r;
    }

    // ---------------------------------------------------------------- the way to a bonus

    private static boolean worn(X2Data.Grid d, int passed) {
        for (int i = 0; i < d.type.length; i++) if (d.type[i] == 0 && (passed >> i & 1) == 0) return false;
        return true;
    }

    /** The fewest changes from a place, with these points passed, that turn a bonus on (or, for
     *  SPECIAL, wear every dressphere); empty when it is so already, null when there is no way.
     *  use: the points that hold a dressphere, by bit. */
    static List<int[]> route(X2Data.Grid d, int from, int passed, int goal, int use) {
        int n = d.type.length;
        java.util.HashMap<Integer, int[]> came = new java.util.HashMap<>();   /* state -> { the one before, place, gate } */
        java.util.ArrayDeque<Integer> open = new java.util.ArrayDeque<>();
        int first = passed << 4 | from;
        came.put(first, null);
        open.add(first);
        while (!open.isEmpty()) {
            int st = open.poll(), was = st >>> 4;
            if (goal == SPECIAL ? worn(d, was) : d.on(goal, was)) {
                java.util.LinkedList<int[]> l = new java.util.LinkedList<>();
                for (int[] b = came.get(st); b != null; b = came.get(b[0])) l.addFirst(new int[] { b[1], b[2] });
                return l;
            }
            for (int[] m : d.steps(st & 15)) {
                if ((use >> m[0] & 1) == 0) continue;
                int then = (was | 1 << m[0] | (m[1] >= 0 ? 1 << m[1] : 0)) << 4 | m[0];
                if (came.containsKey(then)) continue;
                came.put(then, new int[] { st, m[0], m[1] });
                open.add(then);
            }
        }
        return null;
    }

    private List<int[]> planned;
    private long plannedFor = -1;

    private List<int[]> route(int g, X2Data.Grid d) {
        int use = 0;
        for (int i = 0; i < d.type.length; i++) if (d.type[i] == 0 && (empty || placed(g, i) > 0)) use |= 1 << i;
        long key = ((((long) g << 7 | bonus) << 16 | use) << 4 | at) << 16 | passed;
        if (key != plannedFor) { planned = route(d, at, passed, bonus, use); plannedFor = key; }
        return planned;
    }

    /** The bonus chosen (or the special dressphere): what it does, what opens it, the way there. */
    private void about(Canvas c, int g, X2Data.Grid d, List<int[]> way, float x, float top, float right, float end) {
        float u = v.u, w = right - x, y = top;
        boolean sp = bonus == SPECIAL;
        String name = sp ? data.job(15 + 3 * girl) : data.ability(d.does[bonus]);
        if (sp) {
            v.highlight(c, x, y, w, 8 * u, Color.rgb(84, 44, 88));
            s.outline(c, x, y, w, 8 * u, PINK);
            v.fitText(c, name, x + 1.6f * u, y + 5.3f * u, 3.8f * u, w - 3 * u, TEXT);
        } else row(c, x, y, right, 8 * u, d.gate[bonus], name, d.on(bonus, passed));
        s.spot(x, y, w, 8 * u, () -> bonus = -1);
        y += 12.4f * u;
        String does = sp ? "Wear every dressphere on the grid in one fight, and she can change to it." : data.abilityDoes(d.does[bonus]);
        y = s.dress().wrap(c, does, x, y, 3.5f * u, w, TEXT, 4) + 1.4f * u;
        if (!sp) y = s.dress().wrap(c, "Opened by " + opener(d.gate[bonus]) + ".", x, y, 3.3f * u, w, SOFT, 2) + 1.4f * u;
        float foot = end - 6.4f * u, rh = 5f * u;
        String t = way == null ? "" : way.isEmpty() ? sp ? "She is ready." : "It is on now." : way.size() == 1 ? "1 change away" : way.size() + " changes away";
        int kind = inSpecial() ? SPECIAL_OFF : !sp || steps > 0 ? NORMAL : SPECIAL_ON;
        boolean touch = kind == SPECIAL_OFF || (kind == NORMAL ? canTouch() : v.battle && way != null && way.isEmpty() && fromAt >= 0 && changing() >= 0);
        if (touch) changeButton(c, kind, right - 19 * u, y - 3 * u, 19 * u, 5.2f * u);
        v.fitText(c, t, x, y + 0.6f * u, 3.8f * u, touch ? w - 20 * u : w, way != null && way.isEmpty() ? GAIN : GOLD);
        y += 0.6f * u;
        if (way == null) s.dress().wrap(c, at < 0 ? off(v.battle) : "No way there yet: put a dressphere on the empty places first.", x, y, 3.3f * u, w, SOFT, 3);
        for (int i = 0; way != null && i < way.size(); i++) {
            final int[] m = way.get(i);
            y += rh;
            if (y > foot - 0.6f * u || y + rh > foot - 0.6f * u && i < way.size() - 1) { v.smallText(c, "then " + (way.size() - i) + " more, on the grid", x + 5.6f * u, y, 3.2f * u, SOFT); break; }
            v.smallText(c, Integer.toString(i + 1), x + 0.6f * u, y, 3.5f * u, GOLD);
            if (m[1] >= 0) gate(c, x + 6.2f * u, y - 1.2f * u, 1.7f * u, d.type[m[1]], true);
            v.fitText(c, empty ? "Next place" : data.job(placed(g, m[0])), x + 9.4f * u, y, 3.6f * u, w - 9.4f * u, i == 0 ? TEXT : SOFT);
            if (i == 0) s.spot(x, y - 3.8f * u, w, rh, () -> walk(m));
        }
        s.button(c, "< Bonuses", x, foot, 20 * u, 6.2f * u, false, () -> bonus = -1);
        if (steps > 0) s.button(c, "Start again", right - 21 * u, foot, 21 * u, 6.2f * u, false, this::again);
    }

    /** She is in her special dressphere, and can be brought back by touch. */
    private boolean inSpecial() {
        BattlePanel.Actor a = v.battle ? fighter(girl) : null;
        return a != null && at < 0 && a.job == 15 + 3 * girl && changing() >= 0;
    }

    private static final int PINK = Color.rgb(255, 154, 224);

    /** How near she is to her special dressphere: a dot for each on the grid, lit once worn. The
     *  game wants every place worn, so one left empty keeps it shut. */
    private void special(Canvas c, int g, X2Data.Grid d, float x, float y, float w, float h, boolean fight) {
        float u = v.u, base = y + h / 2 + 1.2f * u;
        int all = 0, have = 0, bare = 0;
        for (int i = 0; i < d.type.length; i++) if (d.type[i] == 0) { all++; if ((passed >> i & 1) != 0) have++; if (placed(g, i) == 0) bare++; }
        boolean in = fight && at < 0, ready = !in && bare == 0 && have == all;
        v.highlight(c, x, y, w, h, ready || in ? Color.rgb(91, 47, 94) : Color.rgb(23, 21, 27));
        s.outline(c, x, y, w, h, ready || in ? PINK : Color.rgb(109, 90, 112));
        v.fitText(c, data.job(15 + 3 * girl), x + 1.6f * u, base, 3.5f * u, 24 * u, ready || in ? Color.rgb(255, 211, 241) : Color.rgb(205, 191, 207));
        String t = in ? "On now" : bare > 0 ? "Fill every place first" : ready ? "Ready!" : have == all - 1 ? "1 to go" : all - have + " to go";
        v.right(c, t, x + w - 1.4f * u, base, 3.4f * u, ready || in ? TEXT : Color.rgb(205, 191, 207));
        for (int k = 0; bare == 0 && !in && k < all; k++) {
            float cx = x + (28 + 3.1f * k) * u;
            ink.setColor(k < have ? PINK : Color.rgb(141, 122, 144));
            ink.setStyle(k < have ? Paint.Style.FILL : Paint.Style.STROKE);
            ink.setStrokeWidth(0.28f * u);
            c.drawCircle(cx, y + h / 2, 1.05f * u, ink);
        }
        if (ready) v.live((lc, now) -> { glow.setColor(PINK); breathe(now); glow.setStrokeWidth(0.5f * u); lc.drawRect(x, y, x + w, y + h, glow); });
        s.spot(x, y, w, h, () -> bonus = bonus == SPECIAL ? -1 : SPECIAL);
    }

    /** glow, set to come and go slowly. */
    private void breathe(long now) {
        glow.setStyle(Paint.Style.STROKE);
        glow.setAlpha((int) (150 + 105 * Math.sin(BattlePanel.still(now) % 2400 / 2400f * 2 * Math.PI)));
    }

    /** What a step would newly give. */
    private List<String> gains(X2Data.Grid d, int[] m) {
        int then = passed | 1 << m[0] | (m[1] >= 0 ? 1 << m[1] : 0);
        java.util.ArrayList<String> l = new java.util.ArrayList<>();
        for (int k = 0; k < d.n; k++) if (!d.on(k, passed) && d.on(k, then)) l.add(data.ability(d.does[k]));
        return l;
    }

    private static String opener(int code) {
        switch (code) {
            case 0: return "nothing, it works while the grid is worn";
            case 5: return "a red and a green gate";
            case 6: return "a yellow and a blue gate";
            case 7: return "a red, a green and a yellow gate";
            case 100: return "passing every gate";
            case 101: return "wearing every dressphere on it";
            case 102: return "every gate and every dressphere";
            default: return "a " + COLOUR[code] + " gate";
        }
    }

    // ---------------------------------------------------------------- the layout

    /** A gate as a cut stone in its colour, shining once passed. */
    private void gate(Canvas c, float x, float y, float r, int type, boolean open) {
        int col = GATE[type];
        ink.setStyle(Paint.Style.FILL);
        if (open) shine(c, x, y, 2.4f * r, type, 210);
        shape.rewind();
        shape.moveTo(x, y - r); shape.lineTo(x + r, y); shape.lineTo(x, y + r); shape.lineTo(x - r, y); shape.close();
        ink.setColor(open ? col : Color.rgb(21, 22, 26));
        c.drawPath(shape, ink);
        facet(c, x, y, 0, -0.8f * r, 0.8f * r, Color.argb(open ? 140 : 46, 255, 255, 255));
        facet(c, x, y, 0, 0.8f * r, -0.8f * r, 0x40000000);
        shape.rewind();
        shape.moveTo(x, y - r); shape.lineTo(x + r, y); shape.lineTo(x, y + r); shape.lineTo(x - r, y); shape.close();
        ink.setStyle(Paint.Style.STROKE);
        ink.setStrokeWidth(0.17f * r);
        ink.setColor(open ? Color.WHITE : col);
        c.drawPath(shape, ink);
    }

    /* unit wide glows in the gates' colours, and gold (5) */
    private final RadialGradient[] halo = new RadialGradient[6];
    private void shine(Canvas c, float x, float y, float r, int k, int alpha) {
        int col = (k == 5 ? Color.rgb(255, 216, 74) : GATE[k]) & 0xFFFFFF;
        if (halo[k] == null) halo[k] = new RadialGradient(0, 0, 1, new int[] { col | 0xFF000000, col | 0xB0000000, col }, new float[] { 0, 0.45f, 1 }, Shader.TileMode.CLAMP);
        fit.setScale(r, r);
        fit.postTranslate(x, y);
        halo[k].setLocalMatrix(fit);
        ink.setStyle(Paint.Style.FILL);
        ink.setColor(alpha << 24);
        ink.setShader(halo[k]);
        c.drawCircle(x, y, r, ink);
        ink.setShader(null);
    }

    private void facet(Canvas c, float x, float y, float dx, float up, float side, int col) {
        shape.rewind();
        shape.moveTo(x + dx, y + up); shape.lineTo(x + side, y); shape.lineTo(x, y); shape.close();
        ink.setColor(col);
        c.drawPath(shape, ink);
    }

    private float[][] laid;
    private int laidGrid;
    private float laidW, laidH;

    /** Where a grid's points go in a box of this size: { x, y, { the circles' radius } }. The game's own
     *  shape, filled out, with places that would cover each other or their names pushed apart. */
    static float[][] lay(int[] type, int[] gx, int[] gy, float w, float h) {
        float[][] q = null;
        float least = Float.MAX_VALUE;
        for (float r : new float[] { 6.4f, 5.9f, 5.4f, 4.9f, 4.4f, 4f, 3.6f, 3.3f }) {
            float[][] t = lay(type, gx, gy, w, h, r);
            float bend = bent(gx, gy, t), off = (t[2][1] >= 0.5f ? 3 * t[2][1] : 0) + (bend > 1.5f ? 2 * bend : 0);
            if (off < least - 0.01f) { least = off; q = t; }
            if (off == 0) break;
        }
        return q;
    }

    /** How far a layout strays from the game's shape: rows and columns bent, or sides swapped (9). */
    private static float bent(int[] gx, int[] gy, float[][] q) {
        float b = 0;
        for (int i = 0; i < gx.length; i++) for (int j = 0; j < gx.length; j++) {
            float x = q[0][j] - q[0][i], y = q[1][j] - q[1][i];
            if (gy[j] == gy[i]) b = Math.max(b, Math.abs(y));
            if (gx[j] == gx[i]) b = Math.max(b, Math.abs(x));
            if (gx[j] > gx[i] && x < -0.5f || gy[j] > gy[i] && y < -0.5f) b = Math.max(b, 9);
        }
        return b;
    }

    private static float[][] lay(int[] type, int[] gx, int[] gy, float w, float h, float r) {
        int n = type.length, x0 = 9999, x1 = 0, y0 = 9999, y1 = 0;
        for (int i = 0; i < n; i++) { x0 = Math.min(x0, gx[i]); x1 = Math.max(x1, gx[i]); y0 = Math.min(y0, gy[i]); y1 = Math.max(y1, gy[i]); }
        float wide = Math.max(12.2f, 2 * r + 2.2f), mx = Math.max(7, 1.3f * r), mt = 1.3f * r, mb = r + 4.4f, sx = (w - 2 * mx) / Math.max(1, x1 - x0), sy = (h - mt - mb) / Math.max(1, y1 - y0);
        sx = Math.min(sx, sy * 1.8f);
        sy = Math.min(sy, sx * 1.8f);
        float[][] o = new float[2][n], q = new float[2][n];
        for (int i = 0; i < n; i++) {
            q[0][i] = o[0][i] = (w - sx * (x1 - x0)) / 2 + (gx[i] - x0) * sx;
            q[1][i] = o[1][i] = mt + (h - mt - mb - sy * (y1 - y0)) / 2 + (gy[i] - y0) * sy;
        }
        float tight = 0;
        for (int turn = 0; turn <= 300; turn++) {
            tight = 0;
            for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) {
                boolean a = type[i] == 0, b = type[j] == 0;
                boolean under = a != b && type[o[1][j] >= o[1][i] ? i : j] == 0 && Math.abs(o[1][j] - o[1][i]) > 1;   /* a gate below a name */
                float ex = (a && b ? wide : a || b ? r + 2.9f : 5.2f) - Math.abs(q[0][j] - q[0][i]);
                float ey = (a && b ? 2 * r + 4 : a || b ? r + (under ? 6.4f : 2.9f) : 5.2f) - Math.abs(q[1][j] - q[1][i]);
                if (ex <= 0.05f || ey <= 0.05f) continue;
                tight = Math.max(tight, Math.min(ex, ey));
                if (turn == 300) continue;
                int k = ex <= ey && Math.abs(o[0][j] - o[0][i]) > 1 || Math.abs(o[1][j] - o[1][i]) <= 1 ? 0 : 1;
                float e = (k == 0 ? ex : ey) * (o[k][j] >= o[k][i] ? 0.3f : -0.3f);
                q[k][j] += e;
                q[k][i] -= e;
            }
            if (tight == 0) break;
            for (int i = 0; i < n; i++) {
                q[0][i] = Math.min(Math.max(q[0][i], mx), w - mx);
                q[1][i] = Math.min(Math.max(q[1][i], mt), h - mb);
            }
        }
        return new float[][] { q[0], q[1], { r, tight } };
    }

    private void diagram(Canvas c, int g, X2Data.Grid d, List<int[]> next, List<int[]> way, float x, float y, float w, float h, boolean dim) {
        float u = v.u;
        int n = d.type.length;
        if (laid == null || laidGrid != g || laidW != w || laidH != h) {
            laid = lay(d.type, d.x, d.y, w / u - 2, h / u - 3.2f);
            laidGrid = g; laidW = w; laidH = h;
        }
        float r = laid[2][0] * u;
        float[] px = new float[n], py = new float[n];
        for (int i = 0; i < n; i++) { px[i] = x + (laid[0][i] + 1) * u; py[i] = y + (laid[1][i] + 2.2f) * u; }
        /* the game's own carved plate for this grid */
        Bitmap stone = data.panel(g), rune = data.rune();
        if (stone != null) s.picture(c, stone, x, y, w, h);
        else { ink.setStyle(Paint.Style.FILL); ink.setColor(0x60000000); c.drawRect(x, y, x + w, y + h, ink); }
        c.save();
        c.clipRect(x, y, x + w, y + h);
        ink.setStyle(Paint.Style.STROKE);
        ink.setStrokeCap(Paint.Cap.ROUND);
        for (int k = 0; k < 4; k++) {   /* a soft shade under the lines, so that they stand off the carving */
            ink.setStrokeWidth((5.6f - 1.3f * k) * u);
            ink.setColor(0x26000000);
            for (int i = 0; i < n; i++) for (int j : d.near[i]) if (j > i) c.drawLine(px[i], py[i], px[j], py[j], ink);
        }
        int count = 0;
        final float[] flow = new float[4 * 32];
        final int[] tint = new int[32];
        for (int i = 0; i < n; i++) for (int j : d.near[i]) {
            if (j < i) continue;
            int gate = d.type[i] != 0 ? i : d.type[j] != 0 ? j : -1, col = gate < 0 ? PLAIN : GATE[d.type[gate]];
            boolean through = gate >= 0 && (passed >> gate & 1) != 0;
            if (through) {
                ink.setColor(col & 0xFFFFFF | 0x40000000);
                ink.setStrokeWidth(2.4f * u);
                c.drawLine(px[i], py[i], px[j], py[j], ink);
                if (count < 32) {   /* where light runs: between the two, not over them */
                    float dx = px[j] - px[i], dy = py[j] - py[i], len = (float) Math.hypot(dx, dy);
                    float name = r + 4.8f * u;   /* a line leaving downwards starts under the name */
                    float a = (d.type[i] == 0 ? dy > 0.35f * len ? Math.min(name * len / dy, 0.6f * len) : 1.1f * r : 2.6f * u) / len;
                    float b = (d.type[j] == 0 ? -dy > 0.35f * len ? Math.min(name * len / -dy, 0.6f * len) : 1.1f * r : 2.6f * u) / len;
                    if (a + b < 0.9f) {
                        flow[4 * count] = px[i] + a * dx; flow[4 * count + 1] = py[i] + a * dy;
                        flow[4 * count + 2] = px[j] - b * dx; flow[4 * count + 3] = py[j] - b * dy;
                        tint[count++] = col;
                    }
                }
            }
            ink.setColor(gate < 0 ? PLAIN : through ? col : col & 0xFFFFFF | 0xD0000000);
            ink.setStrokeWidth((through ? 1f : 0.6f) * u);
            c.drawLine(px[i], py[i], px[j], py[j], ink);
        }
        if (way != null) {   /* the way planned, in white over the lines */
            ink.setColor(0xE0FFFFFF);
            ink.setStrokeWidth(0.45f * u);
            int from = at;
            for (int[] m : way) {
                if (m[1] < 0) c.drawLine(px[from], py[from], px[m[0]], py[m[0]], ink);
                else { c.drawLine(px[from], py[from], px[m[1]], py[m[1]], ink); c.drawLine(px[m[1]], py[m[1]], px[m[0]], py[m[0]], ink); }
                from = m[0];
            }
        }
        ink.setStrokeCap(Paint.Cap.BUTT);
        for (int i = 0; i < n; i++) {
            if (d.type[i] != 0) continue;
            int job = placed(g, i);
            int[] go = null;
            for (int[] m : next) if (m[0] == i && (empty || job > 0)) go = m;
            boolean seen = !dim || (passed >> i & 1) != 0;
            ink.setStyle(Paint.Style.FILL);
            if (i == at) shine(c, px[i], py[i], 2.1f * r, 5, 190);
            ink.setColor(0xC80B0D12);
            c.drawCircle(px[i], py[i], 1.18f * r, ink);
            if (rune != null) {
                float q = 1.34f * r;
                box.set(px[i] - q, py[i] - q, px[i] + q, py[i] + q);
                ink.setColor(seen ? 0xFF000000 : 0x80000000);
                c.drawBitmap(rune, null, box, ink);
            }
            ink.setColor(Color.rgb(36, 37, 42));
            c.drawCircle(px[i], py[i], r, ink);
            if (job > 0) {
                c.save();
                shape.rewind();
                shape.addCircle(px[i], py[i], r, Path.Direction.CW);
                c.clipPath(shape);
                s.dress().face(c, girl, job, px[i] - r, py[i] - 0.94f * r, 2 * r, 1.94f * r, false);
                c.restore();
            }
            if (!seen) { ink.setColor(0x78141519); c.drawCircle(px[i], py[i], r, ink); }
            ink.setStyle(Paint.Style.STROKE);
            ink.setStrokeWidth(0.58f * u);
            ink.setColor(i == at ? GOLD : go != null ? GAIN : Color.rgb(141, 137, 118));
            c.drawCircle(px[i], py[i], r, ink);
            if (go != null) { final int[] m = go; s.spot(px[i] - r, py[i] - r, 2 * r, 2 * r + 3 * u, () -> walk(m)); }
        }
        v.small.setTextAlign(Paint.Align.CENTER);
        for (int i = 0; i < n; i++) {
            if (d.type[i] != 0) continue;
            int job = placed(g, i);
            float room = 17 * u, ly = py[i] + r + 2.2f * u;   /* as wide as the circles and names beside it leave */
            for (int j = 0; j < n; j++) {
                if (j == i) continue;
                float dx = Math.abs(px[j] - px[i]), o = d.type[j] == 0 ? r : 2.4f * u;
                if (d.type[j] == 0 && Math.abs(py[j] - py[i]) < 4 * u) room = Math.min(room, dx - 0.6f * u);
                if (Math.abs(ly - py[j]) < o + u) room = Math.min(room, 2 * (dx - o - 0.4f * u));
            }
            room = Math.max(room, 11.4f * u);
            boolean seen = !dim || (passed >> i & 1) != 0;
            String name = job > 0 ? data.job(job) : "Empty";
            v.small.setTextSize(3.2f * u);
            float half = Math.min(room, v.width(v.small, name)) / 2 + 0.9f * u;   /* on a dark band: the carving is bright in places */
            box.set(px[i] - half, py[i] + r + 0.75f * u, px[i] + half, py[i] + r + 4.55f * u);
            ink.setStyle(Paint.Style.FILL);
            ink.setColor(0x9C0B0C0F);
            c.drawRoundRect(box, 1.2f * u, 1.2f * u, ink);
            v.fitText(c, name, px[i], py[i] + r + 3.6f * u, 3.2f * u, room, i == at ? GOLD : job > 0 && seen ? TEXT : SOFT);
        }
        v.small.setTextAlign(Paint.Align.LEFT);
        for (int i = 0; i < n; i++) if (d.type[i] != 0) gate(c, px[i], py[i], 2.3f * u, d.type[i], (passed >> i & 1) != 0);
        if (way != null) {   /* the order, on each one's shoulder */
            v.small.setTextAlign(Paint.Align.CENTER);
            int marked = 0;
            for (int k = 0; k < way.size(); k++) {
                int i = way.get(k)[0];
                if ((marked >> i & 1) != 0) continue;
                marked |= 1 << i;
                float bx = px[i] + 0.78f * r, by = py[i] - 0.78f * r;
                ink.setStyle(Paint.Style.FILL);
                ink.setColor(GOLD);
                c.drawCircle(bx, by, 1.9f * u, ink);
                v.clearText(false);
                v.smallText(c, Integer.toString(k + 1), bx, by + 1.1f * u, 3.1f * u, Color.rgb(24, 22, 14));
                v.clearText(true);
            }
            v.small.setTextAlign(Paint.Align.LEFT);
        }
        c.restore();
        /* what moves is on the live layer: drawn with each redraw, the page itself stays recorded */
        final int runs = count, here = at;
        v.live((lc, now) -> {
            if (BattlePanel.calm) return;
            glow.setStyle(Paint.Style.STROKE);
            glow.setStrokeCap(Paint.Cap.ROUND);
            glow.setStrokeWidth(0.7f * u);
            float f = now % 1500 / 1500f;
            for (int k = 0; k < runs; k++) {
                float ax = flow[4 * k], ay = flow[4 * k + 1], dx = flow[4 * k + 2] - ax, dy = flow[4 * k + 3] - ay, e = Math.min(1, f + 0.16f);
                glow.setColor(Color.WHITE);
                glow.setAlpha((int) (235 * Math.min(1, Math.min(f, 1 - f) * 6)));
                lc.drawLine(ax + f * dx, ay + f * dy, ax + e * dx, ay + e * dy, glow);
            }
            glow.setStrokeCap(Paint.Cap.BUTT);
            if (here >= 0) {
                glow.setColor(Color.rgb(255, 232, 138));
                breathe(now);
                glow.setStrokeWidth(0.65f * u);
                lc.drawCircle(px[here], py[here], r + 0.45f * u, glow);
            }
        });
    }

    private static final int PLAIN = Color.rgb(216, 207, 168);

    /** What the grid adds while worn: "Defense, Magic Def. +20". */
    private String adds(int g) {
        StringBuilder b = new StringBuilder();
        int last = 0;
        for (int k = 0; k < 10; k++) {
            int a = data.adds(g, k);
            if (a == 0) continue;
            if (last != 0) b.append(a == last ? ", " : " +" + last + ", ");
            b.append(STATS[k]);
            last = a;
        }
        return last == 0 ? "" : b.append(" +").append(last).toString();
    }

    /** What it gives, in three groups: always, by its gates, and for all of it; lit when on. */
    private void bonuses(Canvas c, int g, X2Data.Grid d, float x, float y, float right, float bottom) {
        float u = v.u;
        String adds = adds(g);
        int rows = d.n + (adds.isEmpty() ? 0 : 1), breaks = 0, last = adds.isEmpty() ? -1 : 0;
        if (rows == 0) { v.fitText(c, "This one gives no bonuses.", x, y + 5 * u, 3.5f * u, right - x, TEXT); return; }
        for (int kind = 0; kind < 3; kind++) for (int k = 0; k < d.n; k++) if (kind(d.gate[k]) == kind && last != kind) { if (last >= 0) breaks++; last = kind; }
        float rh = Math.min(9.3f * u, (bottom - y - breaks * 1.8f * u - 0.6f * u) / rows), h = rh - 0.8f * u;
        last = -1;
        if (!adds.isEmpty()) { row(c, x, y, right, h, 0, adds, true); y += rh; last = 0; }
        for (int kind = 0; kind < 3; kind++) for (int k = 0; k < d.n; k++) {
            if (kind(d.gate[k]) != kind) continue;
            if (last >= 0 && last != kind) {
                ink.setStyle(Paint.Style.FILL);
                ink.setColor(Color.argb(180, 168, 156, 104));
                c.drawRect(x + u, y + 0.5f * u, right - u, y + 0.7f * u, ink);
                y += 1.8f * u;
            }
            last = kind;
            final int me = k;
            row(c, x, y, right, h, d.gate[k], data.ability(d.does[k]), d.on(k, passed));
            s.spot(x, y, right - x, h, () -> bonus = me);
            y += rh;
        }
    }

    private static int kind(int code) { return code == 0 ? 0 : code >= 100 ? 2 : 1; }

    /* unit wide, stretched to a row: a gate's colour fading out, and the whole grid's steel blue */
    private final LinearGradient[] wash = new LinearGradient[5];
    private LinearGradient wash(int k) {
        if (wash[k] == null) wash[k] = new LinearGradient(0, 0, 1, 0, (k == 0 ? 0x6D7FB8 : GATE[k] & 0xFFFFFF) | 0xA0000000, (k == 0 ? 0x6D7FB8 : GATE[k] & 0xFFFFFF) | 0x10000000, Shader.TileMode.CLAMP);
        return wash[k];
    }

    private void row(Canvas c, float x, float y, float right, float h, int code, String name, boolean on) {
        float u = v.u, cy = y + h / 2, size = Math.min(3.8f * u, 0.56f * h);
        int kind = kind(code);
        int[] of = kind != 1 ? new int[0] : code == 5 ? new int[] { 1, 2 } : code == 6 ? new int[] { 3, 4 } : code == 7 ? new int[] { 1, 2, 3 } : new int[] { code };
        int edge = kind == 0 ? Color.rgb(232, 216, 144) : kind == 2 ? Color.rgb(230, 240, 255) : GATE[of[0]];
        v.highlight(c, x, y, right - x, h, kind == 0 ? Color.rgb(74, 70, 50) : Color.rgb(17, 18, 21));
        if (kind != 0) {
            fit.setScale(right - x, 1);
            fit.postTranslate(x, 0);
            LinearGradient l = wash(kind == 2 ? 0 : of[0]);
            l.setLocalMatrix(fit);
            ink.setStyle(Paint.Style.FILL);
            ink.setColor(on ? 0xFF000000 : 0x70000000);
            ink.setShader(l);
            box.set(x, y, right, y + h);
            c.drawRoundRect(box, 0.6f * u, 0.6f * u, ink);
            ink.setShader(null);
        }
        box.set(x, y, right, y + h);
        ink.setStyle(Paint.Style.STROKE);
        ink.setStrokeWidth((on ? 0.36f : 0.18f) * u);
        ink.setColor(on ? edge : Color.rgb(107, 103, 80));
        c.drawRoundRect(box, 0.6f * u, 0.6f * u, ink);
        float gr = Math.min(2.5f * u, 0.33f * h) * (of.length > 1 ? 0.62f : 1);
        for (int i = 0; i < of.length; i++) gate(c, x + 4.8f * u + (i - (of.length - 1) / 2f) * 1.5f * gr, cy, gr, of[i], on);
        float tx = x + 9.4f * u, tag = Math.min(2.9f * u, 0.5f * h);
        if (kind != 1) {
            v.fitText(c, kind == 0 ? "Always" : "Full", x + 1.1f * u, cy + 0.36f * tag, tag, 10 * u, kind == 0 ? Color.rgb(255, 233, 160) : on ? TEXT : Color.rgb(195, 203, 224));
            v.small.setTextSize(tag);
            tx = x + 2.2f * u + v.width(v.small, kind == 0 ? "Always" : "Full");
            if (kind == 2) { star(c, tx + 1.3f * u, cy, 1.35f * u, on); tx += 3.6f * u; }
        }
        boolean tick = on && kind != 0;
        v.fitText(c, name, tx, cy + 0.36f * size, size, right - tx - (tick ? 5.2f : 1.2f) * u, on ? TEXT : Color.rgb(220, 216, 200));
        if (tick) s.check(c, right - 4.8f * u, cy - 2 * u, 4 * u, edge);
    }

    private void star(Canvas c, float x, float y, float r, boolean on) {
        shape.rewind();
        for (int i = 0; i < 10; i++) {
            double a = -Math.PI / 2 + i * Math.PI / 5;
            float q = i % 2 == 0 ? r : 0.42f * r, sx = x + q * (float) Math.cos(a), sy = y + q * (float) Math.sin(a);
            if (i == 0) shape.moveTo(sx, sy); else shape.lineTo(sx, sy);
        }
        shape.close();
        ink.setStyle(on ? Paint.Style.FILL_AND_STROKE : Paint.Style.STROKE);
        ink.setStrokeWidth(0.18f * v.u);
        ink.setColor(on ? Color.WHITE : Color.rgb(195, 203, 224));
        c.drawPath(shape, ink);
    }
}
