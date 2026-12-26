package com.ffxthor.game;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.util.Log;

import java.io.File;
import java.io.RandomAccessFile;

/**
 * Pieces of the game's own battle and menu art, read from the player's game files when the panel
 * opens (nothing of the game's is in the app), from data/FFX_Data.vbf:
 *  - menu/d3d11/battle.dds (DXT5, 1024 x 1024): the party's portraits, the gold enemy letters
 *    A to H, the gold pointer;
 *  - menu/d3d11/icon.dds (BGRA, 1024 x 512): the coloured orbs, used for the elements;
 *  - menu/d3d11/face_smn.dds (DXT5, 1024 x 512): the aeons' portraits, 200 x 200, five to a row.
 * Positions are in the sheets turned the right way up.
 */
final class GameArt {
    private static final String VBF = "data/FFX_Data.vbf",
            BATTLE = "ffx_data/gamedata/ps3data/menu/d3d11/battle.dds.phyre",
            ICON = "ffx_data/gamedata/ps3data/menu/d3d11/icon.dds.phyre";

    /** Portraits by party slot: 0 Tidus, Yuna, Auron, Kimahri, Wakka, Lulu, Rikku, 7 Seymour. */
    private static Rect portrait(int slot) {
        int x = 768 + (slot % 2) * 128, y = (slot / 2) * 96;
        return new Rect(x, y, x + 120, y + 78);
    }

    private static final Rect[] LETTER = {
            new Rect(770, 897, 815, 943), new Rect(831, 896, 869, 942), new Rect(892, 896, 934, 943), new Rect(954, 896, 996, 943),
            new Rect(775, 957, 810, 1003), new Rect(832, 956, 865, 1002), new Rect(892, 956, 935, 1003), new Rect(954, 956, 993, 1002) };
    private static final Rect POINTER = new Rect(706, 648, 762, 695);
    /** Orbs for fire, ice, thunder, water, holy: red, cyan, yellow, blue, white. */
    private static final Rect[] ORB = { new Rect(3, 155, 57, 209), new Rect(303, 155, 357, 209),
            new Rect(63, 155, 117, 209), new Rect(903, 84, 957, 138), new Rect(362, 155, 416, 209) };

    private static volatile GameArt loaded;
    private static boolean started;

    private final Bitmap battle, icon;
    private final Paint paint = new Paint(Paint.FILTER_BITMAP_FLAG | Paint.ANTI_ALIAS_FLAG);
    private final RectF dst = new RectF();

    private GameArt(Bitmap battle, Bitmap icon) { this.battle = battle; this.icon = icon; }

    /** The art once it has loaded, or null (still loading, or the files are not there). */
    static GameArt get(Context c) {
        synchronized (GameArt.class) {
            if (!started) {
                started = true;
                File vbf = new File(Games.folder(c), VBF);
                Thread t = new Thread(() -> {
                    try { loaded = load(vbf); }
                    catch (Throwable e) { Log.w("ffx", "battle art not loaded from " + vbf, e); }
                }, "ffx-art");
                t.setPriority(Thread.MIN_PRIORITY);
                t.start();
            }
        }
        return loaded;
    }

    private static GameArt load(File vbf) throws Exception {
        try (RandomAccessFile f = new RandomAccessFile(vbf, "r")) {
            GameFont.Archive a = new GameFont.Archive(f);
            byte[] b = a.read(BATTLE);
            Bitmap battle = GameFont.dxt5(b, b.length - 1024 * 1024, 1024, 1024);
            byte[] i = a.read(ICON);
            Bitmap icon = GameFont.bgra(i, i.length - 1024 * 512 * 4, 1024, 512);
            GameArt art = new GameArt(battle, icon);
            try {   /* the Sphere Grid's node faces and its plates */
                byte[] n = a.read(GRID_NODES);
                art.nodes = GameFont.dxt5(n, n.length - 512 * 512, 512, 512);
                byte[] u = a.read(GRID_UI);
                art.gridUi = GameFont.dxt5(u, u.length - 1024 * 1024, 1024, 1024);
            } catch (Throwable e) { Log.w("ffx", "sphere grid art not loaded", e); }
            try {
                byte[] m = a.read(SUMMONS);
                art.summons = GameFont.dxt5(m, m.length - 1024 * 512, 1024, 512);
            } catch (Throwable e) { Log.w("ffx", "aeon portraits not loaded", e); }
            return art;
        }
    }

    private static final String GRID_NODES = "ffx_data/gamedata/ps3data/menu/abmap/dat00/tex/d3d11/aio.dds.phyre",
            GRID_UI = "ffx_data/gamedata/ps3data/menu/abmap/dat00/tex/d3d11/12288_19.dds.phyre";
    private volatile Bitmap nodes, gridUi, summons;
    private static final String SUMMONS = "ffx_data/gamedata/ps3data/menu/d3d11/face_smn.dds.phyre";

    /** An aeon's portrait by party slot (8 Valefor, Ifrit, Ixion, Shiva, Bahamut, Anima, Yojimbo,
     *  Cindy, Sandy, 17 Mindy: the sheet's order): its square face cut to the party portraits' shape. */
    private static Rect summon(int slot) {
        int k = slot - 8, x = (k % 5) * 200, y = (k / 5) * 200 + 28;
        return new Rect(x, y, x + 200, y + 130);
    }

    /** The node faces, measured from the sheet: the abilities and locks are 74-pixel faces
     *  80 apart (U), the stats 58-pixel faces 64 apart (L). By the node table's icon kind:
     *  { lit, grey } for 0 the Lv. 3 lock, 1 empty, 2 Str, 3 Mag, 4 Def, 5 MDef, 6 Acc, 7 Eva,
     *  8 Luck, 9 Agi, 10 HP, 11 MP, 12 white magic, 13 black magic, 14 skill, 15 special,
     *  16 Lv. 4, 17 Lv. 2, 18 Lv. 1. */
    private static Rect U(int col, int row) {
        int x = new int[] { 2, 83, 163, 259, 339, 419 }[col], y = new int[] { 3, 84, 164 }[row];
        return new Rect(x - 2, y - 2, x + 76, y + 77);   /* with a margin: the rims fade out */
    }
    private static Rect L(int col, int row) {
        int x = new int[] { 3, 67, 130, 194, 259, 323, 387, 451 }[col], y = new int[] { 258, 323, 388, 452 }[row];
        return new Rect(x - 2, y - 2, x + 61, y + 62);
    }
    private static final Rect[][] NODE = {
        { U(3, 1), U(5, 1) }, { new Rect(421, 164, 461, 206), new Rect(421, 210, 461, 252) },
        { L(0, 0), L(0, 1) }, { L(1, 0), L(1, 1) }, { L(2, 0), L(2, 1) }, { L(3, 0), L(3, 1) },   /* Defense is the checkered face, as the grid shows */
        { L(5, 2), L(7, 2) }, { L(4, 3), L(6, 3) }, { L(4, 2), L(6, 2) }, { L(5, 3), L(7, 3) },
        { L(2, 2), L(2, 3) }, { L(3, 2), L(3, 3) },
        { U(0, 0), U(2, 0) }, { U(1, 0), U(0, 2) }, { U(0, 1), U(2, 1) }, { U(1, 1), U(1, 2) },
        { U(4, 1), U(4, 2) }, { U(4, 0), U(3, 2) }, { U(3, 0), U(5, 0) },
    };
    private static final Rect PLATE = new Rect(0, 190, 244, 244), SLV = new Rect(172, 4, 250, 44),
            BAND = new Rect(0, 258, 300, 346);

    boolean hasGrid() { return nodes != null && gridUi != null; }

    /** A sphere item's orb from the item sheet (17 icons a row, 60 apart), by the sphere's
     *  name. The game gives the five grid spheres one red orb; each takes its own colour here
     *  so they can be told apart: Power red, Mana blue, Speed green, Ability yellow, Fortune
     *  orange. The rest keep the game's: crimson for the special spheres, purple for the
     *  attribute spheres, cyan Clear, white for Return and the like, black for the keys. */
    boolean sphere(Canvas c, String name, float cx, float cy, float rad) {
        if (icon == null || name == null) return false;
        int i = name.startsWith("Power") ? 34 : name.startsWith("Mana") ? 32 : name.startsWith("Speed") ? 33
              : name.startsWith("Ability") ? 35 : name.startsWith("Fortune") ? 37 : name.startsWith("Clear") ? 39
              : name.contains("Key") ? 41
              : name.startsWith("Return") || name.startsWith("Friend") || name.startsWith("Teleport") || name.startsWith("Warp") ? 40
              : name.startsWith("Special") || name.startsWith("Skill") || name.startsWith("White") || name.startsWith("Black")
                || name.startsWith("Master") ? 36 : 38;
        int x = (i % 17) * 60 + 3, y = i / 17 == 1 ? 84 : 155;
        orbSrc.set(x, y, x + 54, y + 54);
        draw(c, icon, orbSrc, cx - rad, cy - rad, 2 * rad, 2 * rad, 255);
        return true;
    }
    private final Rect orbSrc = new Rect();

    /** An item's icon by the item table's icon number (the item sheet, 17 to a row, 60 x 64
     *  each), centred, this high; false if none. */
    boolean item(Canvas c, int index, float cx, float cy, float size) {
        if (icon == null || index < 0 || index >= 51) return false;
        int x = (index % 17) * 60 + 1, y = new int[] { 5, 76, 150 }[index / 17];
        orbSrc.set(x, y, x + 60, y + 64);
        float w = size * 60 / 64;
        draw(c, icon, orbSrc, cx - w / 2, cy - size / 2, w, size, 255);
        return true;
    }

    /** A Sphere Grid node's face, lit (activated) or grey, centred, of this size; false if none. */
    boolean node(Canvas c, int kind, boolean lit, float cx, float cy, float size, int alpha) {
        if (nodes == null || kind < 0 || kind >= NODE.length) return false;
        Rect src = NODE[kind][lit ? 0 : 1];
        if (kind == 1) size *= 0.6f;   /* the empty socket is a small sphere */
        draw(c, nodes, src, cx - size / 2, cy - size / 2, size, size, alpha);
        return true;
    }

    /** The gold name plate (its tab at the lower left), at this size; false if none. */
    boolean plate(Canvas c, float x, float y, float w, float h) {
        if (gridUi == null) return false;
        draw(c, gridUi, PLATE, x, y, w, h, 255);
        return true;
    }

    /** The gold "S.Lv", this high; its width, or 0. */
    float slv(Canvas c, float x, float y, float h) {
        if (gridUi == null) return 0;
        float w = h * SLV.width() / SLV.height();
        draw(c, gridUi, SLV, x, y, w, h, 255);
        return w;
    }

    /** The grid's carved purple band, as behind its descriptions. */
    void band(Canvas c, float x, float y, float w, float h, int alpha) {
        if (gridUi != null) draw(c, gridUi, BAND, x, y, w, h, alpha);
    }

    private void draw(Canvas c, Bitmap sheet, Rect src, float x, float y, float w, float h, int alpha) {
        dst.set(x, y, x + w, y + h);
        paint.setAlpha(alpha);
        c.drawBitmap(sheet, src, dst, paint);
    }

    /** A party member's or aeon's portrait (120 x 78 in the sheet) at this height; its width, or 0 if none. */
    float portrait(Canvas c, int slot, float x, float y, float h, int alpha) {
        Bitmap sm = summons;
        if (slot < 0 || slot > 17 || (slot > 7 && sm == null)) return 0;
        float w = h * 120f / 78f;
        if (slot > 7) draw(c, sm, summon(slot), x, y, w, h, alpha);
        else draw(c, battle, portrait(slot), x, y, w, h, alpha);
        return w;
    }

    /** The gold letter for enemy slot 0..7, fitted in a box of this height; false if none. */
    boolean letter(Canvas c, int slot, float cx, float cy, float h) {
        if (slot < 0 || slot >= LETTER.length) return false;
        Rect r = LETTER[slot];
        float w = h * r.width() / r.height();
        draw(c, battle, r, cx - w / 2, cy - h / 2, w, h, 255);
        return true;
    }

    /** The gold pointer, its tip at (x, cy). */
    void pointer(Canvas c, float tipX, float cy, float h) {
        float w = h * POINTER.width() / POINTER.height();
        draw(c, battle, POINTER, tipX - w, cy - h / 2, w, h, 255);
    }

    /** An element's orb, centred, of this radius. */
    void orb(Canvas c, int element, float cx, float cy, float rad, int alpha) {
        draw(c, icon, ORB[element], cx - rad, cy - rad, 2 * rad, 2 * rad, alpha);
    }
}
