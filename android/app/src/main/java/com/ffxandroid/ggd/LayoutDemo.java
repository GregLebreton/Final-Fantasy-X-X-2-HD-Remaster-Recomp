package com.ffxandroid.ggd;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PorterDuff;
import android.graphics.PorterDuffXfermode;
import android.graphics.RadialGradient;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.util.Log;
import java.io.File;
import java.util.Locale;

/** The Layout row's moving picture on the bottom screen: both screens, in a battle and then walking, and what goes
 *  where. The top screen is the battle picture of the game's own tutorial, read from the player's files with its big
 *  numbers covered (nothing of the game's is in the app). The small bottom screen is the real panel
 *  (BattlePanel.PanelView) fed with made-up numbers for the same fight. */
final class LayoutDemo {
    static final String[] NAME = { "Clean top", "Enemy focus", "Custom" };
    private static final String[] SAYS = { "Nothing but the game on top. The rest moves down.",
            "HP and turn order stay on top. The bottom is all enemy.", "Your own mix of the settings below." };
    private static final int[] COLOR = { Color.rgb(240, 200, 113), Color.rgb(126, 230, 245), Color.rgb(150, 180, 255) };
    private static final int FIGHT = 7000, WALK = 6000, HUD = 1, MAP = 2;

    /** Made-up play for the panel; its map is nobody's. */
    static final class Play {
        final boolean spot;
        boolean walk;
        long began;
        Play(boolean spot) { this.spot = spot; }

        String snap(long now) {
            long t = now - began;
            int hit = !walk && t > 4200 ? 224 : 0;
            String party = who(0, "Tidus", 0, 384, 520, 12, 12, 100) + "," + who(4, "Wakka", 1, 523, 618, 10, 10, 20) + "," + who(1, "Yuna", 2, 475, 475, 84, 84, 15);
            if (walk) return "{\"g\":\"ffx\",\"b\":0,\"f\":{\"gil\":3329,\"t\":" + now / 1000 + ",\"p\":[" + party + "]},\"x\":{}}";
            return "{\"g\":\"ffx\",\"b\":1,\"p\":[" + party + "],\"sen\":1,\"e\":["
                    + foe(0, "Water Flan", 315 - hit, 315, "[8,0,0,4]", 1, 2, 3, 4, 12) + "," + foe(1, "Dingo", 125, 125, "[0,0,0,0]", 6, 6, 7, 3, 2)
                    + "],\"q\":[[0,0],[20,3],[21,5],[1,8],[4,9],[0,12],[20,14],[1,16],[21,19],[4,22],[0,24],[20,27]],\"qp\":0,\"am\":0,\"amk\":1}";
        }
        private static String who(int i, String n, int k, int hp, int mhp, int mp, int mmp, int od) {
            return String.format(Locale.US, "{\"i\":%d,\"n\":\"%s\",\"k\":%d,\"hp\":%d,\"mhp\":%d,\"mp\":%d,\"mmp\":%d,\"od\":%d,\"odm\":100,\"cb\":9}", i, n, k, hp, mhp, mp, mmp, od);
        }
        private static String foe(int i, String n, int hp, int mhp, String el, int s1, int s2, int d1, int d2, int ap) {
            return String.format(Locale.US, "{\"i\":%d,\"n\":\"%s\",\"hp\":%d,\"mhp\":%d,\"x\":0,\"el\":%s,\"cb\":9,\"gil\":48,\"ap\":%d,\"apo\":%d,\"st\":[%d,1,%d,1],\"dr\":[%d,%d,0,0]}",
                    i, n, hp, mhp, el, ap, ap * 3 / 2, s1, s2, d1, d2);
        }
        static final String[] ITEMS = { null, "Fish Scale", "Dragon Scale", "Mana Sphere", "Ability Sphere", "Soft", "Potion", "Speed Sphere" };

        /** Paths as centre lines; mesh() gives them their width. */
        private static final float[][] LINES = { { 0, -200, 0, -60, 50, 10, 40, 110, -20, 180, -10, 320 }, { 50, 10, 130, 30, 170, 100, 150, 190, 60, 230, -16, 240 },
                { 0, -60, -80, -40, -130, 20, -120, 90, -170, 130 } };
        static float[] mesh() {
            int n = 0;
            for (float[] l : LINES) n += (l.length / 2 - 1) * 12 + l.length / 2 * 48;
            float[] o = new float[n];
            int k = 0;
            float w = 17;
            for (float[] l : LINES) {
                for (int i = 0; i + 3 < l.length; i += 2) {
                    float dx = l[i + 2] - l[i], dz = l[i + 3] - l[i + 1], d = (float) Math.hypot(dx, dz), nx = -dz / d * w, nz = dx / d * w;
                    float[] q = { l[i] + nx, l[i + 1] + nz, l[i] - nx, l[i + 1] - nz, l[i + 2] + nx, l[i + 3] + nz,
                            l[i + 2] + nx, l[i + 3] + nz, l[i] - nx, l[i + 1] - nz, l[i + 2] - nx, l[i + 3] - nz };
                    for (float f : q) o[k++] = f;
                }
                for (int i = 0; i + 1 < l.length; i += 2)
                    for (int a = 0; a < 8; a++) {
                        o[k++] = l[i]; o[k++] = l[i + 1];
                        for (int b = a; b < a + 2; b++) { o[k++] = l[i] + w * (float) Math.cos(b * Math.PI / 4); o[k++] = l[i + 1] + w * (float) Math.sin(b * Math.PI / 4); }
                    }
            }
            return o;
        }
        String map(float[] live, long now) {
            java.util.Arrays.fill(live, 0);
            float t = Math.min(1, Math.max(0, (now - began) / (float) WALK));
            live[0] = 1; live[2] = 110; live[3] = 1; live[4] = 2;
            live[10] = 0x800; live[12] = -190 + 125 * t; live[13] = (float) Math.PI / 2;
            live[18] = 0x2000; live[19] = -10; live[20] = 300;
            return "Forest path";
        }
    }

    private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG), g = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path path = new Path();
    private final Context context;
    private final Typeface serif = Typeface.create(Typeface.SERIF, Typeface.NORMAL), title = Typeface.create(Typeface.SERIF, Typeface.BOLD_ITALIC),
            bold = Typeface.create(Typeface.SANS_SERIF, Typeface.BOLD);
    private final Play[] plays = { new Play(false), new Play(true) };
    private final BattlePanel.PanelView[] panels = new BattlePanel.PanelView[2];
    private final Bitmap[] small = new Bitmap[2];
    private final boolean[] smallDone = new boolean[2];
    private GameArt art;
    private int shown = -1;
    private long since;

    LayoutDemo(Context c) { context = c; }

    /* the two screens' insides on the 1240 x 1080 page */
    private static final float TX = 39, TY = 209, TK = 0.722f, BX = 784, BY = 339, BW = 402, BH = 350;
    /* on the top screen, 1000 x 562 */
    private static final RectF HP = new RectF(630, 452, 975, 545), TURN = new RectF(850, 96, 925, 318), MINI = new RectF(50, 56, 270, 214), FOE = new RectF(516, 250, 622, 334);

    /** The whole page but its frame. on: the choice; choices: how many cards; the rest what the settings are now. at: where the cards are. */
    void draw(Canvas c, float k, int on, int choices, boolean spot, boolean hudDown, boolean mapDown, int page, RectF[] at, long now) {
        if (art == null) art = GameArt.get(context);
        pictures(context);
        if (on != shown) { shown = on; since = now; }
        long t = (now - since) % (FIGHT + WALK);
        if (BattlePanel.calm) t = 4000;   /* Reduced animations: how it ends up */
        boolean walk = t >= FIGHT;
        if (walk) t -= FIGHT;
        int col = COLOR[on];
        shade(new RadialGradient(480, 420, 900, mix(Color.rgb(14, 20, 48), col, 0.07f), Color.rgb(5, 8, 20), Shader.TileMode.CLAMP));
        c.drawRect(-200, -200, 1440, 1280, p);
        p.setShader(null);
        Bitmap back = backs[on == 1 ? 1 : 0];
        if (back != null) {
            p.setColor(Color.WHITE);
            c.drawBitmap(back, null, new RectF(-30, -40, 1270, 1206), p);
            shade(new LinearGradient(0, 0, 0, 1080, new int[] { Color.argb(215, 5, 9, 24), Color.argb(150, 5, 9, 24), Color.argb(170, 5, 9, 24), Color.argb(242, 5, 9, 24) },
                    new float[] { 0, 0.3f, 0.62f, 0.92f }, Shader.TileMode.CLAMP));
            c.drawRect(-200, -200, 1440, 1280, p);
            p.setShader(null);
        }
        for (int i = 0; i < 22 && !BattlePanel.calm; i++) {
            float a = ((now / 9000f) + i * 0.137f) % 1, x = (i * 197) % 1240 + 14 * (float) Math.sin(now / 900.0 + i), y = 1000 - 760 * a;
            glow(c, x, y, 9, col, (int) (150 * Math.sin(Math.PI * a)));
        }
        p.setShadowLayer(26, 0, 0, col);
        say(c, title, NAME[on], 48, 106, 80, Color.WHITE, Paint.Align.LEFT);
        p.clearShadowLayer();
        say(c, serif, SAYS[on], 52, 164, 34, Color.rgb(214, 224, 245), Paint.Align.LEFT);
        say(c, serif, walk ? "Walking around" : "In battle", 1192, 100, 32, col, Paint.Align.RIGHT);

        frame(c, TX - 9, TY - 9, TX + 1000 * TK + 9, TY + 562 * TK + 9, col);
        frame(c, BX - 9, BY - 9, BX + BW + 9, BY + BH + 9, col);
        float fly = ease((t - 1700) / 1300f);
        boolean moves = walk ? mapDown : hudDown;
        c.save();
        path.rewind();
        path.addRoundRect(TX, TY, TX + 1000 * TK, TY + 562 * TK, 10, 10, Path.Direction.CW);
        c.clipPath(path);
        c.translate(TX, TY);
        c.scale(TK, TK);
        scene(c, walk, now, t, moves && t > 1700 ? 0 : walk ? MAP : HUD);
        c.restore();
        panel(c, k, spot ? 1 : 0, walk, page, now, t);

        if (walk) {
            RectF from = onPage(MINI), to = new RectF(BX + 8, BY + 8, BX + BW - 8, BY + BH - 52);
            if (!moves) { if (t > 500) { ring(c, from, col, now); tag(c, "The map stays", from.left + 12, from.bottom + 44, col, t - 500); } }
            else if (t < 1700) { if (t > 500) ring(c, from, col, now); }
            else if (fly < 1) flying(c, from, to, fly, col, MAP, now);
            else { ring(c, to, col, now); tag(c, "The map, now down here", BX + 40, BY - 40, col, t - 3000); }
        } else {
            RectF h0 = onPage(HP), t0 = onPage(TURN), h1 = new RectF(BX + 5, BY + 5, BX + 336, BY + 137), t1 = new RectF(BX + 340, BY + 5, BX + BW - 4, BY + BH - 5);
            if (spot) {
                if (t > 500) { ring(c, onPage(FOE), col, now); tag(c, "Your target", onPage(FOE).left - 20, onPage(FOE).top - 32, col, t - 500); }
                if (t > 1500) { ring(c, new RectF(BX + 146, BY + 38, BX + BW - 8, BY + 122), col, now); tag(c, "Its weakness", BX + 170, BY - 40, col, t - 1500); }
            } else if (!moves) {
                if (t > 500) { ring(c, h0, col, now); ring(c, t0, col, now); tag(c, "Stays on top", h0.left + 20, h0.top - 32, col, t - 500); }
            } else if (t < 1700) { if (t > 500) { ring(c, h0, col, now); ring(c, t0, col, now); } }
            else if (fly < 1) { flying(c, h0, h1, fly, col, HUD, now); flying(c, t0, t1, fly, col, -HUD, now); }
            else { ring(c, h1, col, now); ring(c, t1, col, now); tag(c, "HP and turn order, now here", BX - 6, BY - 40, col, t - 3000); }
        }

        float gap = 22, w = (1160 - gap * (choices - 1)) / choices;
        for (int i = 0; i < choices; i++) card(c, i, 40 + i * (w + gap), w, i == on, i == 2 ? spot : i == 1, i == 2 ? hudDown : i == 0, at[i], now);
        say(c, serif, "Takes effect the next time a game starts.", 620, 1068, 26, Color.rgb(170, 182, 208), Paint.Align.CENTER);
    }

    private void card(Canvas c, int i, float l, float w, boolean on, boolean spot, boolean hudDown, RectF at, long now) {
        float t = on ? 786 : 798, b = t + 226;
        at.set(l - 11, t - 20, l + w + 11, 1080);
        if (on) { p.setColor(Color.BLACK); p.setShadowLayer(34, 0, 0, COLOR[i]); c.drawRoundRect(l, t, l + w, b, 14, 14, p); p.clearShadowLayer(); }
        c.save();
        path.rewind();
        path.addRoundRect(l, t, l + w, b, 14, 14, Path.Direction.CW);
        c.clipPath(path);
        float s = Math.max(w / 1000, 226 / 562f);
        c.save();
        c.translate(l, t - Math.max(0, (562 * s - 226) * 0.62f));
        c.scale(s, s);
        scene(c, false, now, 0, hudDown && !spot ? 0 : HUD);
        c.restore();
        if (!on) c.drawColor(Color.argb(120, 5, 9, 24));
        Bitmap m = small(spot ? 1 : 0);
        float mh = 124, mw = mh * m.getWidth() / m.getHeight(), mx = l + w - mw - 16, my = t + 14;
        p.setColor(Color.rgb(16, 19, 27));
        c.drawRoundRect(mx - 5, my - 5, mx + mw + 5, my + mh + 5, 8, 8, p);
        p.setAlpha(on ? 255 : 150);
        c.drawBitmap(m, null, new RectF(mx, my, mx + mw, my + mh), p);
        p.setAlpha(255);
        p.setColor(Color.argb(222, 7, 12, 30));
        c.drawRect(l, b - 62, l + w, b, p);
        say(c, serif, NAME[i], l + 24, b - 18, 40, on ? Color.WHITE : Color.rgb(196, 206, 226), Paint.Align.LEFT);
        if (i == 0) say(c, serif, "default", l + w - 22, b - 20, 28, Color.rgb(227, 207, 157), Paint.Align.RIGHT);
        c.restore();
        g.setStyle(Paint.Style.STROKE);
        g.setStrokeWidth(on ? 5 : 3);
        g.setColor(on ? COLOR[i] : Color.rgb(72, 83, 110));
        c.drawRoundRect(l, t, l + w, b, 14, 14, g);
    }

    /** The panel at its size on the screen: its text stays sharp. */
    private void panel(Canvas c, float k, int i, boolean walk, int page, long now, long t) {
        BattlePanel.PanelView v = panels[i];
        if (v == null) v = panels[i] = new BattlePanel.PanelView(context, plays[i]);
        plays[i].walk = walk;
        plays[i].began = now - t;
        v.demoPage(page);
        int w = Math.max(1, Math.round(BW * k)), h = Math.max(1, Math.round(BH * k));
        if (v.getWidth() != w || v.getHeight() != h) v.layout(0, 0, w, h);
        c.save();
        c.translate(BX, BY);
        c.scale(1 / k, 1 / k);
        c.clipRect(0, 0, w, h);
        v.draw(c);
        c.restore();
    }

    /** The cards' small panel, drawn once the portraits are there. */
    private Bitmap small(int i) {
        if (small[i] == null || !smallDone[i] && art != null) {
            smallDone[i] = art != null;
            Play play = new Play(i == 1);
            play.began = android.os.SystemClock.uptimeMillis();
            BattlePanel.PanelView v = new BattlePanel.PanelView(context, play);
            v.layout(0, 0, 402, 350);
            Bitmap b = Bitmap.createBitmap(402, 350, Bitmap.Config.ARGB_8888);
            v.demoAtOnce();
            v.draw(new Canvas(b));
            small[i] = b;
        }
        return small[i];
    }

    // ---------------------------------------------------------------- the pieces around the screens

    private static RectF onPage(RectF r) { return new RectF(TX + r.left * TK, TY + r.top * TK, TX + r.right * TK, TY + r.bottom * TK); }
    private static float ease(float x) { x = Math.max(0, Math.min(1, x)); return x * x * (3 - 2 * x); }
    private static int mix(int a, int b, float t) {
        return Color.rgb((int) (Color.red(a) + (Color.red(b) - Color.red(a)) * t), (int) (Color.green(a) + (Color.green(b) - Color.green(a)) * t),
                (int) (Color.blue(a) + (Color.blue(b) - Color.blue(a)) * t));
    }
    private static int alpha(int col, int a) { return Color.argb(Math.max(0, Math.min(255, a)), Color.red(col), Color.green(col), Color.blue(col)); }

    private float say(Canvas c, Typeface f, String s, float x, float y, float size, int col, Paint.Align al) {
        p.setTypeface(f); p.setTextSize(size); p.setColor(col); p.setTextAlign(al);
        c.drawText(s, x, y, p);
        return p.measureText(s);
    }

    /** A gradient at full strength: a shader is drawn at the paint's alpha. */
    private void shade(Shader s) { p.setColor(Color.BLACK); p.setShader(s); }

    private void glow(Canvas c, float x, float y, float r, int col, int a) {
        shade(new RadialGradient(x, y, r, alpha(col, a), alpha(col, 0), Shader.TileMode.CLAMP));
        c.drawCircle(x, y, r, p);
        p.setShader(null);
    }

    private void frame(Canvas c, float l, float t, float r, float b, int col) {
        p.setColor(Color.rgb(20, 23, 31));
        p.setShadowLayer(40, 0, 6, alpha(col, 130));
        c.drawRoundRect(l, t, r, b, 18, 18, p);
        p.clearShadowLayer();
        g.setStyle(Paint.Style.STROKE); g.setStrokeWidth(2); g.setColor(Color.rgb(96, 106, 130));
        c.drawRoundRect(l, t, r, b, 18, 18, g);
    }

    private void ring(Canvas c, RectF r, int col, long now) {
        float a = BattlePanel.calm ? 0.6f : 0.6f + 0.4f * (float) Math.sin(now / 260.0);
        g.setStyle(Paint.Style.STROKE);
        g.setStrokeWidth(4.5f); g.setColor(col);
        g.setShadowLayer(12 + 16 * a, 0, 0, col);
        c.drawRoundRect(r, 9, 9, g);
        g.clearShadowLayer();
    }

    private void tag(Canvas c, String s, float x, float y, int col, long age) {
        int a = BattlePanel.calm ? 255 : (int) Math.max(0, Math.min(255, age));
        p.setTypeface(bold); p.setTextSize(27);
        float w = p.measureText(s) + 40;
        x = Math.min(x, 1200 - w);
        p.setColor(Color.argb(a * 235 / 255, 7, 12, 30));
        c.drawRoundRect(x, y - 24, x + w, y + 24, 24, 24, p);
        g.setStyle(Paint.Style.STROKE); g.setStrokeWidth(2.5f); g.setColor(alpha(col, a));
        c.drawRoundRect(x, y - 24, x + w, y + 24, 24, 24, g);
        say(c, bold, s, x + 20, y + 10, 27, Color.argb(a, 240, 245, 255), Paint.Align.LEFT);
    }

    /** One piece on its way down, fading as it lands. */
    private void flying(Canvas c, RectF a, RectF b, float f, int col, int what, long now) {
        float cx = a.centerX() + (b.centerX() - a.centerX()) * f, cy = a.centerY() + (b.centerY() - a.centerY()) * f - 46 * (float) Math.sin(Math.PI * f);
        float s = 1 + f * 0.25f, w = a.width() * s, h = a.height() * s;
        int al = f < 0.75f ? 255 : (int) (255 * (1 - f) / 0.25f);
        RectF r = new RectF(cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2);
        int save = c.saveLayerAlpha(r.left - 50, r.top - 50, r.right + 50, r.bottom + 50, al);
        p.setColor(Color.rgb(12, 18, 44)); p.setShadowLayer(34, 0, 0, col);
        c.drawRoundRect(r, 9, 9, p);
        p.clearShadowLayer();
        RectF src = what == MAP ? MINI : what == HUD ? HP : TURN;
        c.translate(r.left, r.top);
        c.scale(w / src.width(), h / src.height());
        c.translate(-src.left, -src.top);
        if (what == MAP) mini(c, now); else if (what == HUD) hp(c); else turns(c);
        c.restoreToCount(save);
    }

    // ---------------------------------------------------------------- the top screen, 1000 x 562

    /* The tutorial's battle picture without its numbers and windows (907 x 737, squeezed), and the help pages' two paintings. */
    private static volatile Bitmap plate;
    private static final Bitmap[] backs = new Bitmap[2];
    private static boolean asked;

    private static void pictures(Context c) {
        if (asked) return;
        asked = true;
        File vbf = new File(Games.folder(c), "data/FFX_Data.vbf");
        Thread t = new Thread(() -> {
            String help = "ffx_data/gamedata/ps3data/help_us/";
            try (BigFile f = new BigFile(vbf)) {
                GameFont.Archive a = new GameFont.Archive(f);
                byte[] d = a.read(help + "helpgra/d3d11/help6.dds.phyre");
                plate = clean(GameFont.dxt5(d, d.length - 1024 * 1024, 1024, 1024));
                for (int i = 0; i < 2; i++) {
                    d = a.read(help + "kabe/d3d11/" + i * 2 + ".dds.phyre");
                    Bitmap b = GameFont.bgra(d, d.length - 434 * 416 * 4, 434, 416);
                    b.setHasAlpha(false);
                    b = Bitmap.createScaledBitmap(Bitmap.createScaledBitmap(b, 217, 208, true), 108, 104, true);   /* soft: it is behind text */
                    backs[i] = Bitmap.createScaledBitmap(Bitmap.createScaledBitmap(b, 217, 208, true), 434, 416, true);
                }
            } catch (Throwable e) { Log.w("ffx", "layout pictures not loaded from " + vbf, e); }
        }, "ffx-layout");
        t.setPriority(Thread.MIN_PRIORITY);
        t.start();
    }

    /** Pieces of the picture's own sky, trees and sand laid over what has to go: from x, y, w, h to x, y, soft edge. */
    private static final int[][] COVER = {
        { 66, 160, 250, 104, 66, 60, 14 }, { 410, 158, 136, 126, 298, 36, 14 }, { 410, 158, 142, 112, 412, 54, 18 }, { 410, 240, 120, 44, 310, 34, 10 },
        { 640, 128, 142, 264, 774, 132, 18 },
        { 500, 694, 400, 56, 500, 646, 10 }, { 330, 694, 400, 56, 500, 606, 10 }, { 480, 694, 430, 56, 512, 570, 10 },
        { 300, 690, 250, 62, 60, 654, 8 }, { 320, 690, 250, 60, 60, 612, 8 }, { 420, 694, 80, 56, 520, 625, 10 } };

    private static Bitmap clean(Bitmap src) {
        Bitmap out = Bitmap.createBitmap(907, 737, Bitmap.Config.ARGB_8888);
        Canvas c = new Canvas(out);
        c.translate(-12, -16);
        c.drawBitmap(src, 0, 0, null);
        Paint q = new Paint(Paint.FILTER_BITMAP_FLAG);
        for (int[] m : COVER) {
            RectF to = new RectF(m[4], m[5], m[4] + m[2], m[5] + m[3]);
            int save = c.saveLayer(to, null);
            c.drawBitmap(src, new Rect(m[0], m[1], m[0] + m[2], m[1] + m[3]), to, null);
            q.setXfermode(new PorterDuffXfermode(PorterDuff.Mode.DST_IN));
            int[] in = { 0, Color.BLACK, Color.BLACK, 0 };
            float fx = m[6] / (float) m[2], fy = m[6] / (float) m[3];
            q.setShader(new LinearGradient(to.left, 0, to.right, 0, in, new float[] { 0, fx, 1 - fx, 1 }, Shader.TileMode.CLAMP));
            c.drawRect(to, q);
            q.setShader(new LinearGradient(0, to.top, 0, to.bottom, in, new float[] { 0, fy, 1 - fy, 1 }, Shader.TileMode.CLAMP));
            c.drawRect(to, q);
            c.restoreToCount(save);
        }
        out.setHasAlpha(false);
        return out;
    }

    private void scene(Canvas c, boolean walk, long now, long t, int with) {
        Bitmap b = plate;
        if (b == null) {   /* still loading, or no such picture in these files */
            shade(new LinearGradient(0, 0, 0, 562, Color.rgb(60, 92, 140), Color.rgb(58, 52, 46), Shader.TileMode.CLAMP));
            c.drawRect(0, 0, 1000, 562, p);
            p.setShader(null);
        } else {
            p.setColor(Color.WHITE);
            int x = walk ? 350 + (int) (120 * (BattlePanel.calm ? 0.4f : t / (float) WALK)) : 0;   /* walking: the same coast from closer, passing by */
            c.drawBitmap(b, walk ? new Rect(x, 8, x + 395, 329) : new Rect(0, 0, 907, 737), new RectF(0, 0, 1000, 562), p);
        }
        if (walk) { if (with == MAP) mini(c, now); return; }
        if (t > 4200 && t < 4900) {
            float a = (t - 4200) / 700f;
            glow(c, 568, 294, 70 + 30 * a, Color.WHITE, (int) (230 * (1 - a)));
            p.setShadowLayer(5, 0, 2, Color.BLACK);
            say(c, bold, "224", 568, 246 - 26 * a, 46, Color.WHITE, Paint.Align.CENTER);
            p.clearShadowLayer();
        }
        String[] cmd = { "Attack", "Special", "White Magic", "Item" };
        for (int k = 0; k < 4; k++) {
            float y = 343 + k * 33;
            shade(new LinearGradient(74, 0, 318, 0, k == 0 ? Color.rgb(91, 85, 184) : Color.rgb(46, 47, 108), k == 0 ? Color.rgb(138, 90, 176) : Color.rgb(74, 58, 120), Shader.TileMode.CLAMP));
            c.drawRect(74, y, 318, y + 31, p);
            p.setShader(null);
            say(c, bold, cmd[k], 196, y + 23, 20, Color.WHITE, Paint.Align.CENTER);
        }
        float push = BattlePanel.calm ? 0 : 3 * (float) Math.sin(now / 200.0);
        p.setColor(Color.rgb(255, 211, 90));
        path.rewind(); path.moveTo(48 + push, 348); path.lineTo(68 + push, 358); path.lineTo(48 + push, 368); path.close();
        c.drawPath(path, p);
        if (with == HUD) { hp(c); turns(c); }
    }

    private void hp(Canvas c) {
        String[][] w = { { "Tidus", "384", "12" }, { "Wakka", "523", "10" }, { "Yuna", "475", "84" } };
        for (int i = 0; i < 3; i++) {
            float y = HP.top + 4 + i * 30;
            shade(new LinearGradient(HP.left, 0, HP.right, 0, Color.argb(i == 0 ? 245 : 225, 34, 38, 100), Color.argb(i == 0 ? 225 : 200, 84, 58, 136), Shader.TileMode.CLAMP));
            c.drawRect(HP.left + 4, y, HP.right - 4, y + 27, p);
            p.setShader(null);
            say(c, bold, w[i][0], HP.left + 14, y + 20, 21, Color.WHITE, Paint.Align.LEFT);
            say(c, bold, "HP", HP.left + 128, y + 20, 17, Color.rgb(132, 224, 160), Paint.Align.LEFT);
            say(c, bold, w[i][1], HP.left + 214, y + 20, 21, Color.WHITE, Paint.Align.RIGHT);
            say(c, bold, "MP", HP.left + 236, y + 20, 17, Color.rgb(190, 176, 255), Paint.Align.LEFT);
            say(c, bold, w[i][2], HP.right - 18, y + 20, 21, Color.WHITE, Paint.Align.RIGHT);
            p.setColor(Color.rgb(236, 172, 60));
            c.drawRect(HP.left + 14, y + 24, HP.left + 14 + new int[] { 317, 64, 48 }[i], y + 27, p);
        }
    }

    private void turns(Canvas c) {
        p.setColor(Color.argb(170, 28, 30, 56));
        c.drawRoundRect(TURN, 5, 5, p);
        int[] who = { 0, -1, -2, 1, 4, 0 };
        for (int i = 0; i < 6; i++) {
            float y = TURN.top + 5 + i * 36, l = TURN.left + 9, h = 33;
            if (who[i] < 0) {
                p.setColor(Color.rgb(132, 26, 32));
                c.drawRect(l, y, l + 56, y + h, p);
                say(c, bold, who[i] == -1 ? "A" : "B", l + 28, y + 26, 27, Color.rgb(250, 210, 90), Paint.Align.CENTER);
            } else if (art == null || art.portrait(c, who[i], l + 2, y, h, 255) == 0) {
                p.setColor(Color.rgb(60, 78, 150));
                c.drawRect(l, y, l + 56, y + h, p);
            }
        }
    }

    private void mini(Canvas c, long now) {
        p.setColor(Color.argb(120, 84, 112, 206));
        c.drawRect(MINI, p);
        c.save();
        c.clipRect(MINI);
        c.translate(MINI.centerX(), MINI.centerY() + 20);
        c.scale(0.5f, -0.5f);
        g.setStyle(Paint.Style.STROKE); g.setStrokeWidth(34); g.setStrokeJoin(Paint.Join.ROUND); g.setColor(Color.argb(215, 34, 52, 128));
        for (float[] l : Play.LINES) {
            path.rewind();
            path.moveTo(l[0], l[1]);
            for (int i = 2; i + 1 < l.length; i += 2) path.lineTo(l[i], l[i + 1]);
            c.drawPath(path, g);
        }
        p.setColor(Color.rgb(250, 226, 90));
        path.rewind(); path.moveTo(0, -36); path.lineTo(16, -76); path.lineTo(-16, -76); path.close();
        c.drawPath(path, p);
        c.restore();
    }
}
