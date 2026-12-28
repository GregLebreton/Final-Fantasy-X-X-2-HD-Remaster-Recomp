package com.ffxandroid.ggd;

import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.os.SystemClock;
import java.util.Locale;

/** FFX-2's story tracker: what is done and what is left, read from the game's own story points.
 *  Hints says little on purpose; the full guide names the tasks. */
final class X2Story {
    private static final int TEXT = Color.rgb(248, 249, 252), SOFT = Color.rgb(222, 226, 236), GOLD = Color.rgb(255, 226, 122), DONE = Color.rgb(140, 226, 184),
            LOST = Color.rgb(255, 154, 128), QUIET = Color.rgb(214, 224, 226), PINK = Color.rgb(248, 176, 208), BAR = Color.rgb(238, 160, 60);
    private static final String[] PAGES = { "Places", "Choices", "Missed", "Endings" };
    /** Ticked by hand: the game's record of these is not known. */
    private static final String[] BY_HAND = { "Chapter 3, Farplane: keep pressing confirm",
            "After the last boss: press confirm again", "Say yes when asked to see him" };

    private final X2Screens s;
    private final BattlePanel.PanelView v;
    private final SharedPreferences prefs;
    private boolean full;
    private int page, place = -1, looked;   /* looked: the chapter turned to, 0 the one being played */

    private final int[] ids;
    private final byte[] got;
    private final int[][][] at = new int[5][X2Points.PLACES.length][];   /* where in ids each place's points are */
    private int chapter, all, left;
    private long readAt;

    X2Story(X2Screens s, BattlePanel.PanelView v) {
        this.s = s;
        this.v = v;
        prefs = v.getContext().getSharedPreferences("story", Context.MODE_PRIVATE);
        full = prefs.getBoolean("full", false);
        int n = 0;
        for (int[][] c : X2Points.BY) for (int[] p : c) n += p.length;
        ids = new int[n];
        got = new byte[n];
        n = 0;
        for (int c = 0; c < 5; c++) for (int p = 0; p < at[c].length; p++) {
            int[] from = X2Points.BY[c][p];
            at[c][p] = new int[from.length];
            for (int k = 0; k < from.length; k++) { at[c][p][k] = n; ids[n++] = from[k]; }
        }
    }

    void opened() { page = 0; place = -1; looked = 0; }

    private void read() {
        long now = SystemClock.uptimeMillis();
        if (readAt != 0 && now - readAt < 900) return;
        readAt = now;
        int r;
        try { r = BattlePanel.nativeStory(ids, got); } catch (UnsatisfiedLinkError e) { r = 0; }
        chapter = r == 0 ? 0 : Math.max(1, Math.min(5, r & 15));
        all = r >> 4 & 0xFFF;
        left = r >>> 16;
    }

    private int earned(int c, int p) { int n = 0; for (int k : at[c - 1][p]) n += got[k]; return n; }
    private int count(int c, int p) { return at[c - 1][p].length; }
    private int earned(X2Points.Task t) {
        int n = 0;
        for (int id : t.ids) for (int k : at[0][t.place]) if (ids[k] == id) n += got[k];
        return n;
    }
    private static String percent(int points) { return points / 5 + "." + points % 5 * 2 + "%"; }

    // ---------------------------------------------------------------- drawing

    /* big, clear text and few things to a page: names 5, sentences 4.2, the smallest 3.6 (u) */
    private float end, turnY;   /* where a page's own part stops, and its page turner */

    void draw(Canvas c, float w, float h) {
        read();
        float u = v.u;
        if (chapter == 0) { v.smallText(c, "The story shows here once a game is loaded", 4 * u, 12 * u, 4.2f * u, TEXT); return; }
        int ch = looked == 0 ? chapter : looked;
        head(c, w, ch);
        float top = 17 * u, th = 7.6f * u, ty = h - th - 0.6f * u, tw = (w - 6 * u) / 4;
        if (!full) { end = turnY = ty; hints(c, w, top, ch); return; }
        turnY = ty - 7.4f * u;
        end = turnY - 0.8f * u;
        if (page == 0 && place >= 0) one(c, w, top, ch);
        else if (page == 0) places(c, w, top, ch);
        else if (page == 1) choices(c, w, top);
        else if (page == 2) missed(c, w, top);
        else endings(c, w, top);
        for (int i = 0; i < 4; i++) {
            final int to = i;
            key(c, PAGES[i], 3 * u + i * tw + 0.5f * u, ty, tw - u, th, i == page, () -> { page = to; place = -1; s.first(); });
        }
    }

    private void turn(Canvas c, float w, int now, int pages) { s.turn(c, now, pages, w - 41 * v.u, turnY, 37 * v.u, 6.4f * v.u); }

    /** The chapter, how much of the story is done, and which of the two guides. */
    private void head(Canvas c, float w, int ch) {
        float u = v.u, y = 0.8f * u, bh = 14.6f * u;
        s.across(c, 0, y, w, bh, Color.argb(190, 56, 116, 82));
        s.rules(c, 0, y, w);
        s.rules(c, 0, y + bh, w);
        final int to = ch % 5 + 1;   /* touching it turns to the next one, round to the one being played */
        if (full) key(c, "Chapter " + ch + "  >", 3 * u, y + 1.3f * u, 29 * u, 7.2f * u, looked != 0, () -> { looked = to == chapter ? 0 : to; place = -1; s.first(); });
        else v.smallText(c, "Chapter " + ch, 4 * u, y + 6.8f * u, 5 * u, GOLD);
        key(c, "Hints", 37 * u, y + 1.3f * u, 19 * u, 7.2f * u, !full, () -> mode(false));
        key(c, "Full guide", 58 * u, y + 1.3f * u, 26 * u, 7.2f * u, full, () -> mode(true));
        int points = Math.min(500, all - left);
        v.right(c, percent(points), w - 4 * u, y + 7 * u, 5.8f * u, GOLD);
        s.slanted(c, 4 * u, y + 10.2f * u, w - 8 * u, 2.8f * u, points / 500f, 0, BAR, true);
    }

    private void mode(boolean to) {
        full = to;
        prefs.edit().putBoolean("full", to).apply();
        opened();
        s.first();
    }

    private void key(Canvas c, String what, float x, float y, float w, float h, boolean on, Runnable act) {
        v.fill.setColor(on ? Color.rgb(140, 44, 96) : Color.argb(110, 0, 0, 0));
        c.drawRect(x, y, x + w, y + h, v.fill);
        s.outline(c, x, y, w, h, on ? GOLD : Color.rgb(150, 158, 182));
        v.small.setTextAlign(Paint.Align.CENTER);
        v.smallText(c, what, x + w / 2, y + h / 2 + 1.4f * v.u, 4 * v.u, TEXT);
        v.small.setTextAlign(Paint.Align.LEFT);
        s.spot(x, y, w, h, act);
    }

    private void strip(Canvas c, float y, float w, float h) {
        s.across(c, 0, y, w, h, Color.argb(208, 74, 28, 122));
        s.rules(c, 0, y, w);
        s.rules(c, 0, y + h, w);
    }

    private void picture(Canvas c, int p, float x, float y, float h) {
        Bitmap b = s.placePicture(X2Points.PICTURES[p]);
        float w = h * 320 / 176f;
        if (b != null) s.picture(c, b, x, y, w, h);
        s.outline(c, x, y, w, h, Color.rgb(230, 207, 106));
    }

    /** The places with something in this chapter: those with things left first. */
    private int[] list(int ch) {
        int n = 0;
        int[] r = new int[X2Points.PLACES.length];
        for (int pass = 0; pass < 2; pass++)
            for (int p = 0; p < r.length; p++) if (count(ch, p) > 0 && (earned(ch, p) == count(ch, p)) == (pass == 1)) r[n++] = p;
        return java.util.Arrays.copyOf(r, n);
    }

    /** Text over several lines; the baseline after the last. */
    private float wrap(Canvas c, String t, float x, float y, float size, float w, int col, int most) {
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

    private void ribbon(Canvas c, float y, float w, String t, String right, int col) {
        float u = v.u;
        v.fill.setColor(Color.rgb(124, 36, 84));
        c.drawRect(0, y, w, y + 7.4f * u, v.fill);
        s.rules(c, 0, y + 7.4f * u, w);
        v.fitText(c, t, 4 * u, y + 5.1f * u, 4.2f * u, w - (right == null ? 8 : 34) * u, TEXT);
        if (right != null) v.right(c, right, w - 4 * u, y + 5.1f * u, 4.2f * u, col);
    }

    private void hints(Canvas c, float w, float top, int ch) {
        float u = v.u, rh = (end - u - top) / 3;
        int[] l = list(ch);
        int pages = Math.max(1, (l.length + 2) / 3), now = s.sheet(pages);
        for (int k = now * 3; k < l.length && k < now * 3 + 3; k++) {
            int p = l[k], n = earned(ch, p), of = count(ch, p);
            float y = top + (k - now * 3) * rh, sh = rh - 1.6f * u, ph = sh - 3.4f * u, tx = 3 * u + ph * 320 / 176f + 3 * u;
            strip(c, y, w, sh);
            picture(c, p, 3 * u, y + 1.7f * u, ph);
            boolean done = n == of;
            v.fitText(c, X2Points.PLACES[p], tx, y + 7 * u, 5.2f * u, w - 27 * u - tx, TEXT);
            v.right(c, done ? "Done" : n > 0 ? "Unfinished" : "New", w - 4 * u, y + 6.8f * u, 4 * u, done ? DONE : GOLD);
            String t = done ? "Nothing more here in this chapter." : ch == 1 && n == 0 ? X2Points.HINTS[p] : n > 0 ? "You left something unfinished here." : "Something is waiting here.";
            wrap(c, t, tx, y + 13 * u, 4.2f * u, w - 4 * u - tx, TEXT, 2);
        }
        v.fitText(c, ch == 1 ? "Mind how you answer people." : ch == 2 ? "Big choice ahead. Save first." : "Finish places before moving on.", 4 * u, turnY + 5 * u, 4 * u, w - 49 * u, PINK);
        turn(c, w, now, pages);
    }

    private void places(Canvas c, float w, float top, int ch) {
        float u = v.u, rh = (end - top) / 4;
        int[] l = list(ch);
        int pages = Math.max(1, (l.length + 3) / 4), now = s.sheet(pages);
        for (int k = now * 4; k < l.length && k < now * 4 + 4; k++) {
            final int p = l[k];
            int n = earned(ch, p), of = count(ch, p);
            float y = top + (k - now * 4) * rh, sh = rh - 1.3f * u, ph = sh - 2.4f * u, tx = 3 * u + ph * 320 / 176f + 3 * u;
            strip(c, y, w, sh);
            picture(c, p, 3 * u, y + 1.2f * u, ph);
            v.fitText(c, X2Points.PLACES[p], tx, y + 6 * u, 4.8f * u, w - 33 * u - tx, TEXT);
            v.right(c, n == of ? "Done" : n + " of " + of, w - 4 * u, y + 5.9f * u, 4.2f * u, n == of ? DONE : GOLD);
            s.slanted(c, tx, y + sh - 4.4f * u, w - 4 * u - tx, 2.5f * u, n / (float) of, 0, n == of ? DONE : PINK, true);
            s.spot(0, y, w, sh, () -> { place = p; s.first(); });
        }
        v.smallText(c, "Touch a place for its tasks", 4 * u, turnY + 4.8f * u, 3.8f * u, SOFT);
        turn(c, w, now, pages);
    }

    private void tick(Canvas c, float x, float y, float size, boolean on, int col) {
        v.fill.setColor(on ? DONE : Color.argb(100, 0, 0, 0));
        c.drawRect(x, y, x + size, y + size, v.fill);
        s.outline(c, x, y, size, size, on ? DONE : col);
        if (on) s.check(c, x, y, size, Color.rgb(16, 36, 28));
    }

    /** One place: its tasks in chapter 1, else how many scenes are left. */
    private void one(Canvas c, float w, float top, int ch) {
        float u = v.u, x = 4 * u;
        int n = earned(ch, place), of = count(ch, place);
        strip(c, top, w, 12.4f * u);
        picture(c, place, 3 * u, top + 1.2f * u, 10 * u);
        v.fitText(c, X2Points.PLACES[place], 24 * u, top + 5.8f * u, 4.8f * u, w - 52 * u, TEXT);
        v.right(c, n + " of " + of, w - x, top + 5.7f * u, 4.2f * u, n == of ? DONE : GOLD);
        s.slanted(c, 24 * u, top + 8 * u, w - x - 24 * u, 2.6f * u, n / (float) Math.max(1, of), 0, n == of ? DONE : PINK, true);
        final int was = place;
        key(c, "<  Back", 4 * u, turnY, 25 * u, 6.4f * u, false, () -> { place = -1; s.first(); });
        float y = top + 14.6f * u;
        if (ch != 1) {
            wrap(c, of == 0 ? "Nothing here in this chapter." : n == of ? "Everything here is done." : (of - n) + (of - n == 1 ? " scene" : " scenes") + " left, worth " + percent(of - n), x, y + 4 * u, 4.6f * u, w - 2 * x, TEXT, 2);
            wrap(c, "Only Chapter 1 has its tasks written so far.", x, y + 12 * u, 3.9f * u, w - 2 * x, SOFT, 2);
            return;
        }
        int m = 0;
        for (X2Points.Task t : X2Points.CHAPTER1) if (t.place == was) m++;
        int per = 3, pages = Math.max(1, (m + per - 1) / per), now = s.sheet(pages), k = -now * per;
        float rh = (end - y) / per;
        for (X2Points.Task t : X2Points.CHAPTER1) {
            if (t.place != was) continue;
            float ry = y + k * rh;
            if (k < 0 || k++ >= per) { if (k < 0) k++; continue; }
            int e = earned(t);
            boolean done = e == t.ids.length, lost = !done && chapter > 1;
            String how = done ? "" : lost ? "Left behind in Chapter 1" : t.kind == 2 ? "Choice: " + t.how : t.how;
            tick(c, x, ry + 0.4f * u, 5 * u, done, lost || t.kind == 2 ? LOST : TEXT);
            v.fitText(c, t.what, x + 7.6f * u, ry + 4.5f * u, 4.5f * u, w - 2 * x - 26 * u, done ? QUIET : TEXT);
            v.right(c, done || e == 0 ? "+" + percent(t.ids.length) : e + " of " + t.ids.length, w - x, ry + 4.5f * u, 4 * u, done ? DONE : GOLD);
            if (!how.isEmpty()) v.fitText(c, how, x + 7.6f * u, ry + 9.4f * u, 3.7f * u, w - 2 * x - 8 * u, lost || t.kind == 2 ? LOST : SOFT);
        }
        turn(c, w, now, pages);
    }

    private void choices(Canvas c, float w, float top) {
        float u = v.u, x = 4 * u, y = top, cw = (w - 3 * x) / 2;
        int now = s.sheet(2);
        turn(c, w, now, 2);
        if (now == 1) {
            ribbon(c, y, w, "Chapter 1: mind your answer", null, GOLD);
            y += 11 * u;
            for (X2Points.Task t : X2Points.CHAPTER1) {
                if (t.kind != 2) continue;
                boolean done = earned(t) == t.ids.length;
                tick(c, x, y, 5 * u, done, chapter > 1 ? LOST : TEXT);
                v.fitText(c, t.what, x + 7.6f * u, y + 4.1f * u, 4.6f * u, w - 2 * x - 26 * u, done ? QUIET : TEXT);
                v.right(c, "+" + percent(t.ids.length), w - x, y + 4.1f * u, 4 * u, done ? DONE : GOLD);
                y = wrap(c, t.how, x + 7.6f * u, y + 9.8f * u, 4 * u, w - 2 * x - 8 * u, SOFT, 2) + 3 * u;
            }
            return;
        }
        ribbon(c, y, w, "Chapter 2: who gets the sphere?", "Save first", GOLD);
        y += 9.4f * u;
        String[] who = { "Youth League", "New Yevon" }, one = { "Keeps 100% possible", "Stops short of 100%" }, two = { "Closes some New Yevon scenes", "Closes some League scenes" };
        int[] pic = { 5, 12 };
        float bh = end - y, ph = Math.min(cw * 0.5f, bh - 28.5f * u);
        for (int i = 0; i < 2; i++) {
            float bx = x + i * (cw + x), pw = ph * 320 / 176f;
            v.fill.setColor(Color.argb(208, 74, 28, 122));
            c.drawRect(bx, y, bx + cw, y + bh, v.fill);
            s.outline(c, bx, y, cw, bh, Color.rgb(230, 207, 106));
            picture(c, pic[i], bx + (cw - pw) / 2, y + 1.6f * u, ph);
            float ty = y + ph + 8 * u;
            v.smallText(c, who[i], bx + 2.4f * u, ty, 4.9f * u, GOLD);
            v.fitText(c, one[i], bx + 2.4f * u, ty + 6 * u, 4.2f * u, cw - 4.8f * u, i == 0 ? DONE : LOST);
            wrap(c, two[i], bx + 2.4f * u, ty + 11.4f * u, 3.8f * u, cw - 4.8f * u, TEXT, 2);
        }
    }

    /** The points of chapters already over that were not earned. */
    private int behind() {
        int n = 0;
        for (int ch = 1; ch < chapter; ch++) for (int p = 0; p < at[0].length; p++) n += count(ch, p) - earned(ch, p);
        return n;
    }

    /** What earlier chapters still hold, then what is easy to miss in chapter 1; the pages run on. */
    private void missed(Canvas c, float w, float top) {
        float u = v.u, x = 4 * u, y = top + 9.4f * u;
        int lost = behind(), rows = 0, easy = 0, found = 0, of = 0, per = 3;
        for (int ch = 1; ch < chapter; ch++) for (int p = 0; p < at[0].length; p++) if (count(ch, p) > earned(ch, p)) rows++;
        for (X2Points.Task t : X2Points.CHAPTER1) if (t.kind > 0) { of++; if (earned(t) == t.ids.length) found++; else easy++; }
        int first = Math.max(1, (rows + per - 1) / per), pages = first + Math.max(1, (easy + per - 1) / per), now = s.sheet(pages);
        float rh = (end - y) / per;
        turn(c, w, now, pages);
        if (now < first) {
            ribbon(c, top, w, "Left behind in earlier chapters", lost == 0 ? "Nothing" : percent(lost), lost == 0 ? DONE : LOST);
            int k = -now * per;
            for (int ch = 1; ch < chapter; ch++) for (int p = 0; p < at[0].length; p++) {
                int n = count(ch, p) - earned(ch, p);
                if (n == 0) continue;
                int row = k++;
                if (row < 0 || row >= per) continue;
                float ry = y + row * rh, sh = rh - 1.3f * u, ph = sh - 2.4f * u, tx = 3 * u + ph * 320 / 176f + 3 * u;
                strip(c, ry, w, sh);
                picture(c, p, 3 * u, ry + 1.2f * u, ph);
                v.fitText(c, X2Points.PLACES[p], tx, ry + 5.6f * u, 4.6f * u, w - 24 * u - tx, TEXT);
                v.smallText(c, "Chapter " + ch + ", " + n + (n == 1 ? " scene" : " scenes"), tx, ry + 10.2f * u, 3.7f * u, SOFT);
                v.right(c, percent(n), w - x, ry + 5.7f * u, 4.6f * u, LOST);
            }
            if (rows == 0) v.smallText(c, chapter == 1 ? "Nothing can be behind you yet." : "You have not missed a thing.", x, y + 6 * u, 4.6f * u, DONE);
            else v.fitText(c, "New Game Plus keeps your percent", x, turnY + 4.8f * u, 3.8f * u, w - 49 * u, SOFT);
            return;
        }
        ribbon(c, top, w, "Easy to miss in Chapter 1", found + " of " + of + " found", found == of ? DONE : GOLD);
        if (easy == 0) v.smallText(c, "You found them all.", x, y + 6 * u, 4.6f * u, DONE);
        int k = -(now - first) * per;
        for (X2Points.Task t : X2Points.CHAPTER1) {
            if (t.kind == 0 || earned(t) == t.ids.length) continue;
            int row = k++;
            if (row < 0 || row >= per) continue;
            float ry = y + row * rh;
            tick(c, x, ry + 1.6f * u, 5 * u, false, chapter > 1 ? LOST : TEXT);
            v.fitText(c, t.what, x + 7.6f * u, ry + 5.2f * u, 4.5f * u, w - 2 * x - 8 * u, TEXT);
            v.smallText(c, X2Points.PLACES[t.place], x + 7.6f * u, ry + 9.8f * u, 3.7f * u, GOLD);
        }
    }

    /** Two pages: the normal and the good ending, then the perfect one and what this run can still reach. */
    private void endings(Canvas c, float w, float top) {
        float u = v.u, x = 4 * u, y = top;
        int hand = 0, points = Math.min(500, all - left), now = s.sheet(2);
        for (int i = 0; i < 3; i++) if (prefs.getBoolean("end" + i, false)) hand++;
        turn(c, w, now, 2);
        if (now == 0) {
            strip(c, y, w, 9.6f * u);
            v.smallText(c, "Normal ending", x, y + 6.5f * u, 5 * u, TEXT);
            v.right(c, "Finish the story", w - x, y + 6.4f * u, 4.2f * u, SOFT);
            y += 11.6f * u;
            strip(c, y, w, end - y);
            v.smallText(c, "Good ending", x, y + 6.8f * u, 5 * u, TEXT);
            v.right(c, hand == 3 ? "Ready" : (3 - hand) + " to go", w - x, y + 6.7f * u, 4.2f * u, hand == 3 ? DONE : GOLD);
            float from = y + 9.6f * u, rh = (end - from) / 3;
            for (int i = 0; i < 3; i++) {
                final String k = "end" + i;
                final boolean on = prefs.getBoolean(k, false);
                float ry = from + i * rh, mid = ry + rh / 2;
                tick(c, x, mid - 2.7f * u, 5.4f * u, on, TEXT);
                v.fitText(c, BY_HAND[i], x + 8 * u, mid + 1.5f * u, 4.4f * u, w - 2 * x - 8 * u, on ? QUIET : TEXT);
                s.spot(u, ry, w - 2 * u, rh, () -> prefs.edit().putBoolean(k, !on).apply());
            }
            v.smallText(c, "Touch a step to tick it", x, turnY + 4.8f * u, 3.8f * u, SOFT);
            return;
        }
        boolean whole = points >= 500;
        strip(c, y, w, 27 * u);
        v.smallText(c, "Perfect ending", x, y + 6.8f * u, 5 * u, TEXT);
        v.right(c, whole && hand == 3 ? "Ready" : (whole ? 0 : 1) + (hand == 3 ? 0 : 1) + " to go", w - x, y + 6.7f * u, 4.2f * u, whole && hand == 3 ? DONE : GOLD);
        tick(c, x, y + 10 * u, 5.4f * u, hand == 3, TEXT);
        v.smallText(c, "The good ending", x + 8 * u, y + 14.2f * u, 4.4f * u, hand == 3 ? QUIET : TEXT);
        tick(c, x, y + 18.6f * u, 5.4f * u, whole, TEXT);
        v.smallText(c, "100% of the story", x + 8 * u, y + 22.8f * u, 4.4f * u, whole ? QUIET : TEXT);
        if (!whole) v.right(c, percent(500 - points) + " left", w - x, y + 22.7f * u, 4 * u, GOLD);
        y += 30 * u;
        int best = Math.min(500, all - behind());
        ribbon(c, y, w, "Best you can still reach", percent(best), best >= 500 ? DONE : LOST);
        wrap(c, "The story has more scenes than 100% needs, so a few can be missed.", x, y + 13.4f * u, 4 * u, w - 2 * x, SOFT, 2);
    }
}
