package com.ffxandroid.ggd;

import android.content.SharedPreferences;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.PorterDuff;
import android.graphics.PorterDuffColorFilter;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.List;

/**
 * The Dressphere Companion, FFX-2's Dresses page: what each girl is learning now, all her
 * dresspheres, one dressphere's abilities as the tree the game keeps them in, a queue of what to
 * learn next, and two dresspheres side by side.
 */
final class X2Dress {
    private static final int TEXT = X2Screens.TEXT, SOFT = X2Screens.SOFT, DIM = X2Screens.DIM, FAINT = X2Screens.FAINT,
            GOLD = X2Screens.GOLD, GAIN = X2Screens.GAIN;
    private static final int LIVE = 0, WARDROBE = 1, TREE = 2, ABILITY = 3, COMPARE = 4;
    private static final String[] GIRLS = X2Screens.GIRLS;

    private final X2Screens s;
    private final BattlePanel.PanelView v;
    private X2Data data;
    private JSONObject f;
    private int view = LIVE, girl, row, other, chosen;
    private boolean fromPerson, fromLive;

    X2Dress(X2Screens s, BattlePanel.PanelView v) { this.s = s; this.v = v; }

    /** A garment grid may be drawn before anything of a dressphere is. */
    void tables(X2Data d) { data = d; }

    void home() { view = LIVE; fromPerson = false; s.first(); }

    /** One dressphere of hers, from her page (and back to it). */
    void open(int who, int row, boolean person) {
        girl = who;
        this.row = row;
        fromPerson = person;
        fromLive = !person;
        view = TREE;
        look();
    }

    private void look() {
        try { BattlePanel.nativeX2Look(girl, X2Screens.job(row, girl)); } catch (UnsatisfiedLinkError e) { /* the game is not up */ }
    }

    /** A swipe: true when it was used here. */
    boolean swipe(int by) {
        if (view == TREE) { step(by); return true; }
        if (view == COMPARE) { other = next(other, by); return true; }
        return view != WARDROBE;
    }

    private void step(int by) { row = next(row, by); look(); }

    /** The next dressphere she has, this way round. */
    private int next(int from, int by) {
        for (int k = 1; k <= X2Screens.ROWS; k++) {
            int r = Math.floorMod(from + by * k, X2Screens.ROWS);
            if (has(girl, r) && !(view == COMPARE && r == row)) return r;
        }
        return from;
    }

    // ---------------------------------------------------------------- what the game says

    private boolean has(int who, int r) {
        JSONArray own = f == null ? null : f.optJSONArray("ds");
        return own != null && own.optInt(r == 16 ? 15 + 3 * who : X2Screens.job(r, 0)) > 0;
    }
    /** Whether she has her special dressphere. */
    boolean special(int who) { return has(who, 16); }
    private int count(int who, int r) {
        JSONArray ms = f == null ? null : f.optJSONArray("ms"), m = ms == null ? null : ms.optJSONArray(who);
        return m == null ? 0 : m.optInt(r);
    }
    /** k: 0 what she wears, 1 her EXP, 2 all the AP in that dressphere. */
    private long wears(JSONObject f, int who, int k) {
        JSONArray w = f == null ? null : f.optJSONArray("w"), g = w == null ? null : w.optJSONArray(who);
        return g == null ? 0 : g.optLong(k);
    }
    private int learning(JSONObject f, int who, int job, int k) {
        JSONArray l = f == null ? null : f.optJSONArray("lr"), g = l == null ? null : l.optJSONArray(who);
        return g == null || job > 29 ? 0 : g.optInt(2 * job + k);
    }
    private static int rowOf(int job, int who) {
        for (int r = 0; r < X2Screens.ROWS; r++) if (X2Screens.job(r, who) == job) return r;
        return -1;
    }
    /** AP put in, or -1 while the game has not said (the dressphere looked at only). */
    private int have(int k) {
        JSONArray ap = f != null && f.optInt("apw", -1) == girl && f.optInt("apj") == X2Screens.job(row, girl) ? f.optJSONArray("ap") : null;
        return ap == null ? -1 : ap.optInt(k);
    }
    private int index(int job, int id) {
        for (int k = 0; k < 16; k++) if (data.ability(job, k)[0] == id) return k;
        return -1;
    }
    private boolean done(int job, int k) { return have(k) >= data.ability(job, k)[1]; }
    /** What must be learned before this one: its place among the 16, -1 when nothing is left. */
    private int needs(int job, int k) {
        int first = data.ability(job, k)[2], at = first > 1 ? index(job, first) : -1;
        return at < 0 || have(at) < 0 || done(job, at) ? -1 : at;
    }

    // ---------------------------------------------------------------- news: AP gained, abilities learned, the queue

    private final int[] gain = new int[3];
    private JSONObject last;

    /** Each time the game's numbers were read, out of a fight. */
    void news(JSONObject now, X2Data d) {
        data = d;
        JSONObject was = last;
        f = last = now;
        long dt = was == null ? -1 : now.optLong("t") - was.optLong("t");
        if (dt < 0 || dt > 1800) { gain[0] = gain[1] = gain[2] = 0; return; }   /* another save */
        for (int g = 0; g < 3; g++) {
            int job = (int) wears(now, g, 0), r = rowOf(job, g);
            if (r < 0) continue;
            if (job != wears(was, g, 0)) { gain[g] = 0; continue; }
            long more = wears(now, g, 2) - wears(was, g, 2);
            if (more < 0 || more > 500) { gain[g] = 0; continue; }
            if (more == 0) continue;
            gain[g] = (int) more;
            JSONArray ms = was.optJSONArray("ms"), m = ms == null ? null : ms.optJSONArray(g);
            int before = m == null ? 0 : m.optInt(r), n = count(g, r);
            if (n <= before || n - before > 3) continue;
            int id = learning(was, g, job, 0);
            v.earned.add(n >= 16 ? new String[] { data.job(job), GIRLS[g] + " knows all 16 of its abilities", "Dressphere mastered" }
                    : new String[] { id == 0 ? data.job(job) : data.ability(id), GIRLS[g] + ", " + data.job(job) + ": " + n + " of 16", "Ability learned" });
            follow(g, job);
        }
    }

    private SharedPreferences prefs() { return v.getContext().getSharedPreferences("dresses", android.content.Context.MODE_PRIVATE); }
    private final java.util.HashMap<Integer, List<Integer>> queues = new java.util.HashMap<>();

    /** What she wants to learn next in a dressphere, in order (ability numbers). */
    private List<Integer> queue(int who, int job) {
        int key = who * 100 + job;
        List<Integer> q = queues.get(key);
        if (q == null) {
            q = new ArrayList<>();
            for (String t : prefs().getString("q" + key, "").split(",")) if (!t.isEmpty()) q.add(Integer.parseInt(t));
            queues.put(key, q);
        }
        return q;
    }
    private void keep(int who, int job) {
        StringBuilder b = new StringBuilder();
        for (int id : queue(who, job)) b.append(b.length() > 0 ? "," : "").append(id);
        prefs().edit().putString("q" + (who * 100 + job), b.toString()).apply();
    }

    /** An ability was learned: on to the first of the queue the game takes. */
    private void follow(int who, int job) {
        List<Integer> q = queue(who, job);
        if (q.isEmpty()) return;
        while (!q.isEmpty()) {
            int id = q.remove(0);
            if (learn(who, job, id)) break;   /* the others are learned already */
        }
        keep(who, job);
    }

    private static boolean learn(int who, int job, int id) {
        try { return BattlePanel.nativeX2Learn(who, job, id) == 1; } catch (UnsatisfiedLinkError e) { return false; }
    }

    // ---------------------------------------------------------------- drawing

    void draw(Canvas c, float iw, float ph) {
        if (data == null || f == null) { v.window(c, v.pad, v.pad, iw, ph, null); return; }
        if (view == WARDROBE) wardrobe(c, iw, ph);
        else if (view == TREE) tree(c, iw, ph);
        else if (view == ABILITY) ability(c, iw, ph);
        else if (view == COMPARE) compare(c, iw, ph);
        else live(c, iw, ph);
    }

    void face(Canvas c, int who, int job, float x, float y, float w, float h, boolean shadow) {
        Bitmap b = data.face(who, job, 0);
        if (b == null) return;
        if (shadow) { v.fill.setColorFilter(new PorterDuffColorFilter(Color.rgb(14, 14, 12), PorterDuff.Mode.SRC_IN)); }
        float k = Math.min(w / b.getWidth(), h / b.getHeight()), fw = b.getWidth() * k, fh = b.getHeight() * k;
        s.picture(c, b, x + (w - fw) / 2, y + h - fh, fw, fh);
        v.fill.setColorFilter(null);
    }

    private void middle(Canvas c, String t, float cx, float y, float size, float max, int col) {
        v.small.setTextAlign(Paint.Align.CENTER);
        v.fitText(c, t, cx, y, size, max, col);
        v.small.setTextAlign(Paint.Align.LEFT);
    }

    private void back(Canvas c, Runnable to) { s.button(c, "< Back", v.pad + 1.2f * v.u, v.pad + 1.2f * v.u, 14 * v.u, 6.4f * v.u, false, to); }

    float wrap(Canvas c, String t, float x, float y, float size, float w, int col, int most) {
        int from = 0, line = 0;
        while (from < t.length() && line < most) {
            v.small.setTextSize(size);
            int fits = v.small.breakText(t, from, t.length(), true, w, null), to = from + Math.max(1, fits);
            if (to < t.length()) { int sp = t.lastIndexOf(' ', to); if (sp > from) to = sp; }
            v.smallText(c, t.substring(from, to), x, y + line++ * size * 1.3f, size, col);
            from = to;
            while (from < t.length() && t.charAt(from) == ' ') from++;
        }
        return y + line * size * 1.3f;
    }

    /** All three girls: what each is learning, and how far the last fight took her. */
    private void live(Canvas c, float iw, float ph) {
        float u = v.u, pad = v.pad, gap = 1.4f * u, ch = (ph - 2 * gap) / 3, y = pad;
        for (int g = 0; g < 3; g++, y += ch + gap) {
            final int who = g, job = (int) wears(f, g, 0), r = rowOf(job, g);
            v.window(c, pad, y, iw, ch, null);
            float fs = 25 * u, tx = pad + fs + 3 * u, right = pad + iw - 2 * u, tw = right - tx;
            if (r < 0) {
                v.fitText(c, GIRLS[g], tx, y + 6 * u, 4.6f * u, tw, FAINT);
                v.smallText(c, "Not with you yet", tx, y + 12.5f * u, 3.6f * u, FAINT);
                continue;
            }
            face(c, g, job, pad + u, y + 0.6f * u, fs, ch - u, false);
            spot(pad, y, fs + 2 * u, ch, () -> { girl = who; view = WARDROBE; s.first(); });
            spot(tx, y, iw + pad - tx, ch, () -> { open(who, r, false); });
            v.fitText(c, GIRLS[g], tx, y + 5.6f * u, 4.4f * u, 14 * u, TEXT);
            v.fitText(c, data.job(job), tx + 16 * u, y + 5.6f * u, 4f * u, 24 * u, GOLD);
            float bw = 21 * u;
            s.button(c, "Wardrobe >", right - bw, y + 1.2f * u, bw, 6.2f * u, false, () -> { girl = who; view = WARDROBE; s.first(); });
            int n = count(g, r), id = learning(f, g, job, 0), k = id == 0 ? -1 : index(job, id);
            for (int i = 0; i < 16; i++) {
                v.fill.setColor(i < n ? GOLD : Color.argb(150, 0, 0, 0));
                c.drawCircle(tx + (0.9f + i * 2.25f) * u, y + 9.6f * u, 0.82f * u, v.fill);
            }
            v.right(c, n + " of 16 learned", right, y + 10.8f * u, 3.1f * u, SOFT);
            float base = y + 16.4f * u;
            if (n >= 16 || k < 0) {
                v.fitText(c, n >= 16 ? "Mastered" : "Learning as you fight", tx, base + 2 * u, 4.4f * u, tw, n >= 16 ? GOLD : SOFT);
                if (n >= 16) v.fitText(c, "Every ability of this dressphere is hers.", tx, base + 7 * u, 3.2f * u, tw, SOFT);
                continue;
            }
            int need = data.ability(job, k)[1], have = Math.min(need, learning(f, g, job, 1)), left = need - have;
            v.fitText(c, data.ability(id), tx, base, 4.2f * u, tw - 26 * u, TEXT);
            v.right(c, left == 0 ? "Learned" : have + " / " + need + " AP", right, base, 3.8f * u, left == 0 ? GOLD : TEXT);
            v.bar(c, tx, base + 1.8f * u, tw, 1.7f * u, (float) have / need, 0, GAIN, 0);
            List<Integer> q = queue(g, job);
            String after = q.isEmpty() ? null : "Then " + data.ability(q.get(0));
            String fights = left == 0 ? "Touch to choose the next" : gain[g] > 0 ? "about " + (left + gain[g] - 1) / gain[g] + " more like it" : left + " AP to go";
            v.fitText(c, gain[g] > 0 ? "+" + gain[g] + " AP last fight" : after != null ? after : "Touch for its abilities", tx, base + 7.6f * u, 3.1f * u, tw * 0.52f, gain[g] > 0 ? GAIN : SOFT);
            v.right(c, fights, right, base + 7.6f * u, 3.1f * u, SOFT);
        }
    }

    private void spot(float x, float y, float w, float h, Runnable act) { s.spot(x, y, w, h, act); }

    private void girls(Canvas c, float x, float y, float bw, float h) {
        for (int g = 0; g < 3; g++) {
            final int who = g;
            s.button(c, GIRLS[g], x + g * bw, y, bw - u(1), h, g == girl, () -> {
                girl = who;
                if (!has(who, row)) row = next(row, 1);
                look();
            });
        }
    }
    private float u(float n) { return n * v.u; }

    /** Every dressphere, as she looks in it, with a ring that fills as she learns it. */
    private void wardrobe(Canvas c, float iw, float ph) {
        float u = v.u, pad = v.pad, right = pad + iw - pad;
        v.window(c, pad, pad, iw, ph, null);
        back(c, () -> { view = LIVE; s.first(); });
        girls(c, pad + 17 * u, pad + 1.2f * u, 16 * u, 6.4f * u);
        int found = 0, mastered = 0;
        for (int r = 0; r < X2Screens.ROWS; r++) if (has(girl, r)) { found++; if (count(girl, r) >= 16) mastered++; }
        v.right(c, mastered + " of " + found + " mastered", right, pad + 5.6f * u, 3.3f * u, mastered == found && found > 0 ? GOLD : SOFT);
        int per = 9, pages = (X2Screens.ROWS + per - 1) / per, at = s.sheet(pages), worn = (int) wears(f, girl, 0);
        float top = pad + 9 * u, cw = (iw - 2 * pad) / 3, ch = (ph - 17 * u) / 3;
        for (int i = at * per; i < X2Screens.ROWS && i < (at + 1) * per; i++) {
            final int r = i, job = X2Screens.job(i, girl);
            float x = 2 * pad + (i - at * per) % 3 * cw, y = top + (i - at * per) / 3 * ch, rad = 8.2f * u, cx = x + 9.4f * u, cy = y + ch / 2, tx = x + 19.4f * u, tw = cw - 20 * u;
            boolean mine = has(girl, r);
            int n = count(girl, r);
            if (job == worn) {
                v.highlight(c, x, y + 0.5f * u, cw - u, ch - u, Color.argb(120, 150, 143, 100));
                s.outline(c, x, y + 0.5f * u, cw - u, ch - u, GOLD);
            }
            v.fill.setColor(Color.argb(90, 0, 0, 0));
            c.drawCircle(cx, cy, rad, v.fill);
            face(c, girl, job, cx - 6.6f * u, cy - 7 * u, 13.2f * u, 13.6f * u, !mine);
            s.edge.setStyle(Paint.Style.STROKE);
            s.edge.setStrokeWidth(0.95f * u);
            s.edge.setColor(Color.argb(170, 0, 0, 0));
            c.drawCircle(cx, cy, rad, s.edge);
            if (mine && n > 0) {
                s.edge.setColor(n >= 16 ? GOLD : GAIN);
                c.drawArc(cx - rad, cy - rad, cx + rad, cy + rad, -90, 360f * Math.min(16, n) / 16, false, s.edge);
            }
            String name = data.job(job);
            int sp = name.indexOf(' ');
            float ny = cy - (sp > 0 ? 2.6f : 0.8f) * u;
            v.fitText(c, sp > 0 ? name.substring(0, sp) : name, tx, ny, 3.4f * u, tw, !mine ? FAINT : n >= 16 ? GOLD : TEXT);
            if (sp > 0) v.fitText(c, name.substring(sp + 1), tx, ny + 4 * u, 3.4f * u, tw, !mine ? FAINT : n >= 16 ? GOLD : TEXT);
            v.fitText(c, !mine ? "Not found" : n >= 16 ? "Mastered" : n + " / 16", tx, ny + (sp > 0 ? 8.4f : 4.6f) * u, 3.1f * u, tw, !mine ? FAINT : n >= 16 ? GOLD : SOFT);
            if (job == worn) v.fitText(c, "Wearing", tx, ny + (sp > 0 ? 12.4f : 8.6f) * u, 2.9f * u, tw, DIM);
            if (mine) spot(x, y, cw, ch, () -> { open(girl, r, false); fromLive = false; });
        }
        s.turn(c, at, pages, right - 34 * u, pad + ph - 7.2f * u, 34 * u, 6 * u);
        v.smallText(c, "Touch one for its abilities", 2 * pad, pad + ph - 3 * u, 3.1f * u, DIM);
    }

    /** The 16 in the order of the tree: { place among the 16, how deep, the line it hangs from }.
     *  Eight to a column, and where it can be done no branch is split between the two. */
    private List<int[]> order(int job) {
        List<Integer> roots = new ArrayList<>(), sizes = new ArrayList<>();
        for (int k = 0; k < 16; k++) {
            int first = data.ability(job, k)[2];
            if (first > 1 && index(job, first) >= 0) continue;
            List<int[]> one = new ArrayList<>();
            hang(one, job, k, 0, -1);
            roots.add(k);
            sizes.add(one.size());
        }
        int left = half(sizes);
        List<int[]> l = new ArrayList<>();
        for (int side = 1; side >= 0; side--)
            for (int i = 0; i < roots.size(); i++) if ((left >> i & 1) == side) hang(l, job, roots.get(i), 0, -1);
        return l;
    }
    /** Which branches make up the first eight (a bit each), the earliest ones that can; 0 if none do. */
    static int half(List<Integer> sizes) {
        int n = sizes.size(), best = 0;
        for (int m = 1; m < 1 << n; m++) {
            int sum = 0;
            for (int i = 0; i < n; i++) if ((m >> i & 1) != 0) sum += sizes.get(i);
            if (sum == 8 && (best == 0 || Integer.numberOfTrailingZeros(m ^ best) < 32 && (m >> Integer.numberOfTrailingZeros(m ^ best) & 1) != 0)) best = m;
        }
        return best;
    }
    private void hang(List<int[]> l, int job, int k, int deep, int from) {
        if (l.size() >= 16) return;
        int me = l.size(), id = data.ability(job, k)[0];
        l.add(new int[] { k, deep, from });
        for (int j = 0; j < 16; j++) if (j != k && data.ability(job, j)[2] == id) hang(l, job, j, deep + 1, me);
    }

    private List<int[]> treeOrder;
    private int treeJob = -1;

    private void tree(Canvas c, float iw, float ph) {
        float u = v.u, pad = v.pad, right = pad + iw - pad;
        final int job = X2Screens.job(row, girl);
        v.window(c, pad, pad, iw, ph, null);
        back(c, () -> {
            if (fromPerson) { fromPerson = false; view = LIVE; s.backToPerson(); }
            else { view = fromLive ? LIVE : WARDROBE; s.first(); }
        });
        face(c, girl, job, pad + 16 * u, pad + 0.4f * u, 13 * u, 12.6f * u, false);
        float hx = pad + 30.5f * u, bw = 13.4f * u;
        v.fitText(c, data.job(job), hx, pad + 5.4f * u, 4.4f * u, right - 3 * bw - hx - u, GOLD);
        girls(c, right - 3 * bw, pad + 1.2f * u, bw, 6.4f * u);
        v.fitText(c, data.jobDoes(job), hx, pad + 11.6f * u, 3.4f * u, right - hx - 17 * u, SOFT);
        s.button(c, "Compare", right - 16 * u, pad + 8.4f * u, 15 * u, 5 * u, false, () -> {
            int w = rowOf((int) wears(f, girl, 0), girl);
            view = COMPARE;
            other = w >= 0 && w != row ? w : next(row, 1);
        });
        int now = learning(f, girl, job, 0), n = 0;
        List<Integer> q = queue(girl, job);
        float top = pad + 14.6f * u, rh = (ph - 15.4f * u) / 8, cw = (iw - 2 * pad - 2 * u) / 2;
        if (treeJob != job) { treeOrder = order(job); treeJob = job; }
        for (int[] e : treeOrder) {
            final int k = e[0];
            int[] a = data.ability(job, k);
            float x0 = 2 * pad + n / 8 * (cw + 2 * u), x = x0 + e[1] * 3.4f * u, y = top + n % 8 * rh, r = x0 + cw;
            int have = Math.max(0, have(k));
            boolean known = have(k) >= 0, done = known && have >= a[1], shut = known && !done && needs(job, k) >= 0, me = a[0] == now && !done && known;
            if (me) {
                v.highlight(c, x - 0.6f * u, y + 0.2f * u, r - x + 0.9f * u, rh - 0.6f * u, Color.argb(56, 140, 226, 184));
                s.outline(c, x - 0.6f * u, y + 0.2f * u, r - x + 0.9f * u, rh - 0.6f * u, GAIN);
            }
            if (e[1] > 0) {   /* from the one it needs; from the top when that is in the other column */
                float px = x - 1.9f * u, py = e[2] / 8 == n / 8 ? top + e[2] % 8 * rh + rh * 0.62f : top, my = y + rh * 0.4f;
                s.edge.setStyle(Paint.Style.STROKE);
                s.edge.setStrokeWidth(0.3f * u);
                s.edge.setColor(Color.rgb(163, 156, 112));
                c.drawLine(px, py, px, my, s.edge);
                c.drawLine(px, my, x + 0.1f * u, my, s.edge);
            }
            float cx = x + 1.5f * u, cy = y + rh * 0.4f;
            v.fill.setColor(done ? GOLD : Color.argb(130, 0, 0, 0));
            c.drawCircle(cx, cy, 1.35f * u, v.fill);
            s.edge.setStyle(Paint.Style.STROKE);
            s.edge.setStrokeWidth(0.3f * u);
            s.edge.setColor(done ? GOLD : me ? GAIN : shut ? FAINT : SOFT);
            c.drawCircle(cx, cy, 1.35f * u, s.edge);
            int turn = q.indexOf(a[0]);
            if (turn >= 0 && !done) middle(c, Integer.toString(turn + 1), cx, cy + 0.95f * u, 2.6f * u, 3 * u, GOLD);
            int col = done ? GOLD : shut ? FAINT : TEXT;
            float tx = x + 4 * u, base = cy + 1.25f * u, rw = done ? 5.4f * u : 12.5f * u;
            v.fitText(c, data.ability(a[0]), tx, base, 3.4f * u, r - rw - tx, col);
            if (done) s.check(c, r - 4.6f * u, base - 3.1f * u, 3.8f * u, GOLD);
            else if (known) v.right(c, have + " / " + a[1], r, base, 3f * u, col);
            if (known && !done) v.bar(c, tx, base + 1.3f * u, r - tx, 0.9f * u, a[1] == 0 ? 0 : have / (float) a[1], 0, GAIN, 0);
            spot(x0, y, cw, rh, () -> { chosen = k; view = ABILITY; });
            n++;
        }
    }

    /** One ability: what it does, what it takes, what it opens, and when to learn it. */
    private void ability(Canvas c, float iw, float ph) {
        float u = v.u, pad = v.pad, ix = pad + 3 * u, right = pad + iw - 3 * u, tw = right - ix;
        final int job = X2Screens.job(row, girl), k = chosen;
        final int[] a = data.ability(job, k);
        v.window(c, pad, pad, iw, ph, null);
        back(c, () -> view = TREE);
        v.fitText(c, GIRLS[girl] + ", " + data.job(job), pad + 18 * u, pad + 5.8f * u, 3.8f * u, tw - 18 * u, GOLD);
        v.fitText(c, data.ability(a[0]), ix, pad + 17 * u, 6.4f * u, tw, TEXT);
        wrap(c, data.abilityDoes(a[0]), ix, pad + 24 * u, 3.9f * u, tw, SOFT, 2);
        int have = Math.max(0, have(k));
        boolean known = have(k) >= 0, done = known && have >= a[1];
        boolean now = learning(f, girl, job, 0) == a[0];
        final int first = known ? needs(job, k) : -1;
        float y = pad + 36 * u;
        v.smallText(c, "Cost", ix, y, 3.4f * u, DIM);
        v.smallText(c, a[1] + " AP", ix + 15 * u, y, 3.9f * u, TEXT);
        v.right(c, !known ? "" : done ? "Learned" : have == 0 ? "Not started" : a[1] - have + " AP to go", right, y, 3.9f * u, done ? GOLD : TEXT);
        v.bar(c, ix, y + 2 * u, tw, 1.8f * u, a[1] == 0 ? 0 : have / (float) a[1], 0, done ? GOLD : GAIN, 0);
        y += 10.4f * u;
        v.smallText(c, "Needs", ix, y, 3.4f * u, DIM);
        int need = a[2] > 1 ? index(job, a[2]) : -1;
        v.fitText(c, need < 0 ? "Nothing first" : data.ability(a[2]) + (first < 0 ? ", learned" : ", not learned yet"), ix + 15 * u, y, 3.9f * u, tw - 15 * u, need < 0 ? SOFT : first < 0 ? GOLD : X2Screens.LOW);
        y += 6.6f * u;
        StringBuilder opens = new StringBuilder();
        for (int j = 0; j < 16; j++) if (data.ability(job, j)[2] == a[0]) opens.append(opens.length() > 0 ? ", " : "").append(data.ability(data.ability(job, j)[0]));
        v.smallText(c, "Opens", ix, y, 3.4f * u, DIM);
        wrap(c, opens.length() == 0 ? "Nothing further" : opens.toString(), ix + 15 * u, y, 3.9f * u, tw - 15 * u, opens.length() == 0 ? SOFT : TEXT, 2);
        if (!known || done || job > 29) return;
        float bh = 9 * u, by = pad + ph - bh - 3 * u, half = (tw - 2 * u) / 2;
        final List<Integer> q = queue(girl, job);
        final int turn = q.indexOf(a[0]);
        if (now) v.smallText(c, "She is learning this now.", ix, by - 2.6f * u, 3.6f * u, GAIN);
        else if (first >= 0) v.fitText(c, "Queue it, and what it needs is queued before it.", ix, by - 2.6f * u, 3.4f * u, tw, SOFT);
        if (!now && first < 0) s.button(c, "Learn this now", ix, by, half, bh, true, () -> {
            if (learn(girl, job, a[0]) && q.remove((Integer) a[0])) keep(girl, job);
        });
        if (!now || turn >= 0) s.button(c, turn >= 0 ? "Take out of the queue (" + (turn + 1) + ")" : "Learn later: queue it", first < 0 && !now ? ix + half + 2 * u : ix, by, first < 0 && !now ? half : tw, bh, false, () -> {
            if (turn >= 0) unqueue(q, job, a[0]);
            else enqueue(q, job, k, 0);
            keep(girl, job);
        });
    }

    private void enqueue(List<Integer> q, int job, int k, int deep) {
        int before = needs(job, k), id = data.ability(job, k)[0];
        if (before >= 0 && deep < 16) enqueue(q, job, before, deep + 1);
        if (!q.contains(id) && (deep == 0 || learning(f, girl, job, 0) != id)) q.add(id);
    }
    /** With those that need it. */
    private void unqueue(List<Integer> q, int job, int id) {
        if (!q.remove((Integer) id)) return;
        for (int j = 0; j < 16; j++) if (data.ability(job, j)[2] == id) unqueue(q, job, data.ability(job, j)[0]);
    }

    private static final String[] STATS = { "HP", "MP", "Strength", "Defense", "Magic", "Magic Def.", "Agility", "Accuracy", "Evasion", "Luck" };

    /** Two dresspheres at her level. */
    private void compare(Canvas c, float iw, float ph) {
        float u = v.u, pad = v.pad, right = pad + iw - pad, mid = pad + iw / 2;
        v.window(c, pad, pad, iw, ph, null);
        back(c, () -> view = TREE);
        int level = (int) data.level(girl, wears(f, girl, 1))[0], worn = (int) wears(f, girl, 0);
        v.fitText(c, GIRLS[girl] + " at level " + level, pad + 18 * u, pad + 5.6f * u, 3.8f * u, 40 * u, TEXT);
        v.right(c, "Before accessories", right, pad + 5.6f * u, 3f * u, DIM);
        int[] rows = { row, other };
        int[][] st = new int[2][];
        for (int i = 0; i < 2; i++) {
            final int side = i;
            int job = X2Screens.job(rows[i], girl), n = count(girl, rows[i]);
            float cx = i == 0 ? pad + iw * 0.25f : pad + iw * 0.75f;
            st[i] = data.stats(job, level);
            face(c, girl, job, cx - 9 * u, pad + 8.4f * u, 18 * u, 15.6f * u, false);
            middle(c, data.job(job), cx, pad + 28.2f * u, 4.1f * u, iw * 0.44f, GOLD);
            middle(c, (n >= 16 ? "Mastered" : n + " of 16 learned") + (job == worn ? ", wearing" : ""), cx, pad + 32.4f * u, 3f * u, iw * 0.44f, SOFT);
            s.button(c, "<", cx - 21 * u, pad + 12 * u, 9 * u, 9 * u, false, () -> pick(side, -1));
            s.button(c, ">", cx + 12 * u, pad + 12 * u, 9 * u, 9 * u, false, () -> pick(side, 1));
        }
        float top = pad + 38 * u, rh = (ph - 39.5f * u) / 10, half = iw / 2 - 2 * pad, name = 10.5f * u, num = 11 * u, bw = half - name - num;
        for (int k = 0; k < 10; k++) {
            float y = top + k * rh, by = y - 1.9f * u;
            int l = st[0][k], r = st[1][k], most = Math.max(1, Math.max(l, r));
            middle(c, STATS[k], mid, y, 3.2f * u, 2 * name - u, DIM);
            v.right(c, Integer.toString(l), mid - name, y, 3.6f * u, l > r ? GAIN : TEXT);
            v.smallText(c, Integer.toString(r), mid + name, y, 3.6f * u, r > l ? GAIN : TEXT);
            int good = Color.rgb(120, 200, 162), plain = Color.rgb(163, 156, 112);
            v.fill.setColor(l > r ? good : plain);
            float lw = bw * l / most, rw = bw * r / most, bh = 1.4f * u;
            c.drawRoundRect(mid - name - num - lw, by, mid - name - num, by + bh, bh / 2, bh / 2, v.fill);
            v.fill.setColor(r > l ? good : plain);
            c.drawRoundRect(mid + name + num, by, mid + name + num + rw, by + bh, bh / 2, bh / 2, v.fill);
        }
    }

    private void pick(int side, int by) {
        if (side == 1) { other = next(other, by); return; }
        int keep = row;
        row = other;                     /* so the one on the right is passed over */
        int r = next(keep, by);
        row = r;
        look();
    }
}
