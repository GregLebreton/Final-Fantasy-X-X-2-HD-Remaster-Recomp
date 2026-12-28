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
import java.util.Locale;
import java.util.function.Consumer;

/** The PS2 characters by vyacharin (Nexus Mods), a card each on a grid that lights up as they are added. The app
 *  has none of the mods and does not fetch them: a card leads to the author's page, and the zip the player
 *  downloaded there is added (Mods.add). The faces on the cards come from the player's own game (GameArt). */
final class Ps2Mods extends View {
    static final String AUTHOR = "vyacharin", PAGE = "https://www.nexusmods.com/finalfantasyxx2hdremaster/mods/";

    /** slot: the portrait (GameArt); page: the mod's number on Nexus Mods; tried: how it went on the Thor. */
    private static final class Who {
        final String name, size, tried; final int slot, page;
        Who(String name, int slot, int page, String size, String tried) { this.name = name; this.slot = slot; this.page = page; this.size = size; this.tried = tried; }
    }
    private static final Who[] ALL = {
        new Who("Tidus", 0, 227, "18.3 MB", "Checked in the field, in battle and in one cutscene."), new Who("Yuna", 1, 228, "23.4 MB", "Checked in battle, not in cutscenes."), new Who("Auron", 2, 232, "15.7 MB", "Checked in battle, not in cutscenes."), new Who("Wakka", 4, 229, "11.5 MB", "Checked in the field and in battle, not in cutscenes."),
        new Who("Lulu", 5, 233, "12.5 MB", "Checked in the field and in battle, not in cutscenes."), new Who("Rikku", 6, 230, "13.2 MB", "Checked in battle, not in cutscenes."), new Who("Seymour", 7, 231, "20.5 MB", ""),
    };
    private static final int[][] AT = { { 70, 170 }, { 522, 170 }, { 974, 170 }, { 1426, 170 }, { 296, 580 }, { 748, 580 }, { 1200, 580 } },
            LINK = { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 0, 4 }, { 1, 4 }, { 1, 5 }, { 2, 5 }, { 2, 6 }, { 3, 6 }, { 4, 5 }, { 5, 6 } };
    private static final float CW = 424, CH = 362;

    static final String CREDITS = "#The PS2 character mods\n"
            + "Restore PS2 Tidus, Yuna, Auron, Wakka, Lulu, Rikku and Seymour \"but Fully Refined\"\nMade by vyacharin, on Nexus Mods\n\n"
            + "#With thanks, as the author names them\n"
            + "ffgriever: External File Loader\nThe Fahrenheit team: research into the game's code\n"
            + "Impulserina: the pioneer of bringing the PS2 look back to the Remaster\nTsuda Kageyu: MinHook\n"
            + "Square Enix: the original models and textures\n\n"
            + "Faces are simpler here than with the same mods on PC.\n\n"
            + "None of these mods are in this app. You download them from the author's pages, and the app only reads them. The authors did not make this app. "
            + "If you like a mod, endorse it on its page.\n";

    private static final int GOLD = Color.rgb(233, 199, 124), TEXT = Color.rgb(228, 233, 244), EDGE = Color.rgb(127, 147, 187);
    private static int sel;

    private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Typeface serif = Typeface.create(Typeface.SERIF, Typeface.NORMAL), sans = Typeface.create(Typeface.SANS_SERIF, Typeface.BOLD);
    private final SharedPreferences prefs;
    private final Consumer<String> open;
    private final Runnable zip, leave;
    private List<Mods.Mod> mods;
    Info info;
    private boolean credits;

    /** open: shows a page in the browser; zip: asks for a downloaded file; leave: Back. */
    Ps2Mods(Context c, SharedPreferences prefs, List<Mods.Mod> mods, Consumer<String> open, Runnable zip, Runnable leave) {
        super(c);
        this.prefs = prefs; this.mods = mods; this.open = open; this.zip = zip; this.leave = leave;
        setFocusable(true);
        setFocusableInTouchMode(true);
        setDefaultFocusHighlightEnabled(false);
    }

    /** Goes to the character a message is about. */
    static void point(String said) { for (int i = 0; i < ALL.length; i++) if (said.contains("Restore PS2 " + ALL[i].name)) sel = i; }

    void show(List<Mods.Mod> l) { mods = l; refresh(); }
    void refresh() { invalidate(); if (info != null) info.invalidate(); }

    private static boolean of(Who w, Mods.Mod m) {
        String n = w.name.toLowerCase(Locale.ROOT);
        return m.usable() && m.game != OptionsMenu.X2 && (m.rigs.contains(n) || m.id.toLowerCase(Locale.ROOT).contains("restore ps2 " + n));
    }
    /** Whether a mod has its switch here, so that the list in Options leaves it out. */
    static boolean shows(Mods.Mod m) { if (!m.loose) for (Who w : ALL) if (of(w, m)) return true; return false; }
    /** For the row that opens this. */
    static String count(SharedPreferences p, List<Mods.Mod> l) {
        int n = 0;
        for (Who w : ALL) for (Mods.Mod m : l) if (of(w, m) && Mods.on(p, m)) { n++; break; }
        return n == 0 ? "Open" : n + " of " + ALL.length + " on";
    }

    /** A character's mods: most often one, two when an older one lies in the picked folder. */
    private List<Mods.Mod> of(Who w) {
        List<Mods.Mod> out = new ArrayList<>();
        for (Mods.Mod m : mods) if (of(w, m)) out.add(m);
        return out;
    }
    private boolean has(Who w) { return !of(w).isEmpty(); }
    private boolean on(Who w) { for (Mods.Mod m : of(w)) if (Mods.on(prefs, m)) return true; return false; }
    private void set(Who w, boolean on) {
        SharedPreferences.Editor e = prefs.edit();
        for (Mods.Mod m : of(w)) e.putBoolean(Mods.KEY + m.id, on);
        e.apply();
        refresh();
    }

    private void act() { Who w = ALL[sel]; if (has(w)) set(w, !on(w)); else open.accept(PAGE + w.page); }
    private void pick(int i) { sel = i; Mods.said = ""; refresh(); }
    void back() { if (credits) { credits = false; refresh(); } else leave.run(); }

    @Override public boolean onKeyDown(int k, KeyEvent e) {
        int dx = k == KeyEvent.KEYCODE_DPAD_LEFT ? -1 : k == KeyEvent.KEYCODE_DPAD_RIGHT ? 1 : 0, dy = k == KeyEvent.KEYCODE_DPAD_UP ? -1 : k == KeyEvent.KEYCODE_DPAD_DOWN ? 1 : 0;
        if (dx != 0 || dy != 0) {
            if (credits) return true;
            if (dx != 0) pick((sel + dx + ALL.length) % ALL.length);
            else if (dy > 0 && sel < 4) pick(Math.min(4 + sel, 6));
            else if (dy < 0 && sel > 3) pick(sel - 4);
            return true;
        }
        return ours(k) || super.onKeyDown(k, e);
    }
    private static boolean ours(int k) {
        return k == KeyEvent.KEYCODE_BUTTON_A || k == KeyEvent.KEYCODE_DPAD_CENTER || k == KeyEvent.KEYCODE_ENTER
                || k == KeyEvent.KEYCODE_BUTTON_B || k == KeyEvent.KEYCODE_BUTTON_X || k == KeyEvent.KEYCODE_BUTTON_Y;
    }
    @Override public boolean onKeyUp(int k, KeyEvent e) {
        if (!ours(k)) return super.onKeyUp(k, e);
        if (k == KeyEvent.KEYCODE_BUTTON_B || credits) back();
        else if (k == KeyEvent.KEYCODE_BUTTON_X) zip.run();
        else if (k == KeyEvent.KEYCODE_BUTTON_Y) { credits = true; refresh(); }
        else act();
        return true;
    }

    private static final class Spot { final RectF r; final Runnable go; Spot(RectF r, Runnable go) { this.r = r; this.go = go; } }
    private final List<Spot> spots = new ArrayList<>();
    private float k = 1, offX, offY;
    private static boolean tap(List<Spot> l, float x, float y) {
        for (int i = l.size() - 1; i >= 0; i--) if (l.get(i).r.contains(x, y)) { l.get(i).go.run(); return true; }
        return false;
    }
    @Override public boolean onTouchEvent(MotionEvent e) {
        if (e.getActionMasked() == MotionEvent.ACTION_UP) { tap(spots, (e.getX() - offX) / k, (e.getY() - offY) / k); requestFocus(); }
        return true;
    }

    // ---------------------------------------------------------------- drawing

    private static float say(Canvas c, Paint p, Typeface f, String s, float x, float y, float size, int col, Paint.Align al) {
        p.setTypeface(f); p.setTextSize(size); p.setColor(col); p.setTextAlign(al);
        c.drawText(s, x, y, p);
        return p.measureText(s);
    }
    private static void box(Canvas c, Paint p, float l, float t, float w, float h, int a, int z, int edge) {
        p.setShader(new LinearGradient(0, t, 0, t + h, a, z, Shader.TileMode.CLAMP));
        p.setColor(Color.WHITE);
        c.drawRoundRect(l, t, l + w, t + h, 12, 12, p);
        p.setShader(null);
        p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(3.5f); p.setColor(edge);
        c.drawRoundRect(l + 2, t + 2, l + w - 2, t + h - 2, 11, 11, p);
        p.setStyle(Paint.Style.FILL);
    }
    private static void glow(Canvas c, Paint p, float l, float t, float w, float h) {
        p.setStyle(Paint.Style.STROKE);
        for (int j = 4; j > 0; j--) { p.setStrokeWidth(4 + j * 8); p.setColor(Color.argb(22, 233, 199, 124)); c.drawRoundRect(l, t, l + w, t + h, 14, 14, p); }
        p.setStyle(Paint.Style.FILL);
    }
    private static final int[] CHOSEN = { Color.argb(242, 91, 76, 41), Color.argb(242, 30, 37, 71) }, LIT = { Color.argb(240, 34, 52, 108), Color.argb(240, 16, 26, 60) },
            UNLIT = { Color.argb(236, 14, 22, 50), Color.argb(236, 9, 14, 34) };

    /** The face from the player's game, dim while the mod is not there. */
    private static void face(Canvas c, Paint p, View v, int slot, float x, float y, float w, boolean lit) {
        p.setColor(Color.BLACK);
        c.drawRect(x, y, x + w, y + w * 78 / 120, p);
        GameArt art = GameArt.get(v.getContext());
        if (art == null) v.postInvalidateDelayed(200); else art.portrait(c, slot, x, y, w * 78 / 120, lit ? 255 : 120);
    }

    @Override protected void onDraw(Canvas c) {
        float w = getWidth(), h = getHeight();
        if (w == 0 || h == 0) return;
        k = Math.min(w / 1920f, h / 1080f);
        offX = (w - 1920 * k) / 2; offY = (h - 1080 * k) / 2;
        spots.clear();
        c.drawColor(Color.argb(110, 4, 6, 18));
        c.save();
        c.translate(offX, offY);
        c.scale(k, k);
        say(c, p, serif, "PS2 characters", 70, 98, 62, Color.WHITE, Paint.Align.LEFT);
        float by = say(c, p, serif, AUTHOR, 1850, 92, 42, GOLD, Paint.Align.RIGHT);
        say(c, p, serif, "Mods by ", 1850 - by, 92, 42, TEXT, Paint.Align.RIGHT);
        for (int j = 0; j < 2; j++) for (int[] l : LINK) {
            boolean lit = has(ALL[l[0]]) && has(ALL[l[1]]);
            p.setStrokeWidth(j == 0 ? 18 : 4);
            p.setColor(j == 0 ? Color.argb(lit ? 230 : 150, 53, 86, 141) : lit ? Color.rgb(205, 228, 255) : Color.rgb(110, 144, 196));
            c.drawLine(AT[l[0]][0] + CW / 2, AT[l[0]][1] + CH / 2, AT[l[1]][0] + CW / 2, AT[l[1]][1] + CH / 2, p);
        }
        for (int i = 0; i < ALL.length; i++) {
            Who o = ALL[i];
            float x = AT[i][0], y = AT[i][1];
            boolean at = i == sel, has = has(o), on = has && on(o);
            int[] fill = at ? CHOSEN : has ? LIT : UNLIT;
            if (at) glow(c, p, x, y, CW, CH);
            box(c, p, x, y, CW, CH, fill[0] | 0xFF000000, fill[1] | 0xFF000000, at ? GOLD : has ? Color.rgb(159, 208, 255) : EDGE);
            face(c, p, this, o.slot, x + 22, y + 20, 380, on);
            say(c, p, serif, o.name, x + 26, y + 326, 50, at ? GOLD : Color.WHITE, Paint.Align.LEFT);
            String s = on ? "On" : has ? "Off" : "Get";
            p.setTypeface(sans); p.setTextSize(32);
            float pw = p.measureText(s) + 44;
            p.setColor(on ? Color.rgb(47, 107, 58) : Color.rgb(58, 65, 89));
            c.drawRoundRect(x + CW - 24 - pw, y + 284, x + CW - 24, y + 336, 26, 26, p);
            say(c, p, sans, s, x + CW - 24 - pw / 2, y + 321, 32, Color.WHITE, Paint.Align.CENTER);
            final int to = i;
            spots.add(new Spot(new RectF(x, y, x + CW, y + CH), () -> { if (to != sel) pick(to); else act(); }));
        }
        Who n = ALL[sel];
        String line = !Mods.adding.isEmpty() ? Mods.adding : !Mods.said.isEmpty() ? Mods.said : info != null ? "" : (n.tried.isEmpty() ? "Not tried on the Thor yet." : n.tried) + "  " + n.size;
        if (!line.isEmpty()) say(c, p, serif, line, 960, 992, Math.min(36, 36 * 1780 / Math.max(1, measure(line, 36))), GOLD, Paint.Align.CENTER);
        String[][] keys = { { "A", has(n) ? on(n) ? "Turn off" : "Turn on" : "Open its page" }, { "X", "Add a zip" }, { "Y", "Credits" }, { "B", "Back" } };
        Runnable[] go = { this::act, zip, () -> { credits = true; refresh(); }, this::back };
        float wide = -58;
        for (String[] q : keys) wide += 56 + measure(q[1], 34) + 58;
        float x = 960 - wide / 2;
        for (int i = 0; i < keys.length; i++) {
            float s = x;
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(2); p.setColor(Color.rgb(170, 182, 208));
            c.drawCircle(x + 22, 1042, 22, p);
            p.setStyle(Paint.Style.FILL);
            say(c, p, sans, keys[i][0], x + 22, 1053, 29, Color.WHITE, Paint.Align.CENTER);
            x += 56 + say(c, p, serif, keys[i][1], x + 56, 1054, 34, TEXT, Paint.Align.LEFT) + 58;
            spots.add(new Spot(new RectF(s - 20, 1006, x - 30, 1080), go[i]));
        }
        if (credits) {
            spots.clear();
            box(c, p, 190, 70, 1540, 940, Color.rgb(16, 22, 46), Color.rgb(10, 14, 32), GOLD);
            float y = 160;
            for (String s : CREDITS.trim().split("\n")) {
                if (s.startsWith("#")) { say(c, p, serif, s.substring(1), 250, y, 48, GOLD, Paint.Align.LEFT); y += 62; continue; }
                y = wrap(c, p, serif, s, 250, y, 1420, 35, 48, TEXT);
            }
            spots.add(new Spot(new RectF(0, 0, 1920, 1080), this::back));
        }
        c.restore();
    }
    private float measure(String s, float size) { p.setTypeface(serif); p.setTextSize(size); return p.measureText(s); }

    private static float wrap(Canvas c, Paint p, Typeface f, String s, float x, float y, float w, float size, float line, int col) {
        p.setTypeface(f); p.setTextSize(size); p.setColor(col); p.setTextAlign(Paint.Align.LEFT);
        StringBuilder l = new StringBuilder();
        for (String word : s.split(" ")) {
            if (l.length() > 0 && p.measureText(l + " " + word) > w) { c.drawText(l.toString(), x, y, p); y += line; l.setLength(0); }
            if (l.length() > 0) l.append(' ');
            l.append(word);
        }
        c.drawText(l.toString(), x, y, p);
        return y + line;
    }

    /** The bottom screen: the chosen character, how it went on the Thor, who made it, and two large buttons. */
    static final class Info extends View {
        private final Ps2Mods m;
        private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final List<Spot> spots = new ArrayList<>();
        private float k = 1, offX, offY;
        Info(Context c, Ps2Mods m) { super(c); this.m = m; }

        @Override protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight();
            if (w == 0 || h == 0) return;
            k = Math.min(w / 1240f, h / 1080f);
            offX = (w - 1240 * k) / 2; offY = (h - 1080 * k) / 2;
            spots.clear();
            c.drawColor(Color.argb(150, 4, 6, 18));
            c.save();
            c.translate(offX, offY);
            c.scale(k, k);
            Who o = ALL[sel];
            boolean has = m.has(o), on = has && m.on(o);
            face(c, p, this, o.slot, 50, 50, 480, on);
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(4); p.setColor(GOLD);
            c.drawRoundRect(44, 44, 536, 368, 10, 10, p);
            p.setStyle(Paint.Style.FILL);
            say(c, p, m.serif, o.name, 580, 150, 96, Color.WHITE, Paint.Align.LEFT);
            say(c, p, m.serif, "PS2 head, face and hair", 580, 236, 44, TEXT, Paint.Align.LEFT);
            say(c, p, m.serif, o.size, 580, 302, 44, TEXT, Paint.Align.LEFT);
            boolean off = !m.prefs.getBoolean(StartActivity.MODS, true);
            say(c, p, m.serif, has && off ? "All mods are off" : o.tried.isEmpty() ? "Not tried on the Thor yet" : "Works on the Thor", 60, 456, 54, GOLD, Paint.Align.LEFT);
            String s = !Mods.adding.isEmpty() ? Mods.adding : has && off ? "Turn on All mods in Options > Mods." : !has ? "Download it from its page, then add the zip."
                    : o.tried.isEmpty() ? "If a game won't start with it, turn it off." : o.tried;
            wrap(c, p, m.serif, s, 60, 526, 1120, 42, 50, TEXT);
            p.setShader(new LinearGradient(60, 0, 1180, 0, GOLD, GOLD & 0xFFFFFF, Shader.TileMode.CLAMP));
            p.setColor(Color.WHITE);
            c.drawRect(60, 588, 1180, 591, p);
            p.setShader(null);
            float x = 60 + say(c, p, m.serif, "Made by ", 60, 644, 42, TEXT, Paint.Align.LEFT);
            say(c, p, m.serif, AUTHOR, x, 644, 42, GOLD, Paint.Align.LEFT);
            say(c, p, m.serif, "Thanks to ffgriever, the Fahrenheit team and Impulserina", 60, 698, 36, TEXT, Paint.Align.LEFT);
            say(c, p, m.serif, "Original models: Square Enix", 60, 748, 36, TEXT, Paint.Align.LEFT);
            button(c, 60, has ? "On" : "Open its page", has ? on : true, () -> { if (has) m.set(o, true); else m.act(); });
            button(c, 640, has ? "Off" : "Add the zip", has && !on, () -> { if (has) m.set(o, false); else m.zip.run(); });
            if (has) say(c, p, m.serif, "Counts the next time a game starts.", 620, 1058, 32, TEXT, Paint.Align.CENTER);
            c.restore();
        }
        private void button(Canvas c, float x, String s, boolean on, Runnable go) {
            if (on) glow(c, p, x, 800, 540, 200);
            box(c, p, x, 800, 540, 200, on ? CHOSEN[0] : LIT[0], on ? CHOSEN[1] : LIT[1], on ? GOLD : EDGE);
            say(c, p, m.serif, s, x + 270, 920, 58, Color.WHITE, Paint.Align.CENTER);
            spots.add(new Spot(new RectF(x - 20, 780, x + 560, 1030), go));
        }
        @Override public boolean onTouchEvent(MotionEvent e) {
            if (e.getActionMasked() == MotionEvent.ACTION_UP && !m.credits) tap(spots, (e.getX() - offX) / k, (e.getY() - offY) / k);
            return true;
        }
    }
}
