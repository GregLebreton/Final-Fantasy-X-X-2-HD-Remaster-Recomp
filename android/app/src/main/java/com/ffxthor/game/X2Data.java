package com.ffxthor.game;

import android.content.Context;
import android.graphics.Bitmap;
import android.util.Log;

import java.io.File;
import java.io.RandomAccessFile;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;

/**
 * FFX-2's words, numbers and portraits for the bottom screen, read at run time from the user's
 * own install (data/FFX2_Data.vbf): the kernel tables (battle/kernel/*.bin) and a face for each
 * girl in each dressphere. Nothing of the game's is kept in the app.
 */
final class X2Data {
    private static final String VBF = "data/FFX2_Data.vbf", TEXT = "ffx_ps2/ffx2/master/new_uspc/battle/kernel/",
            FACE = "ffx-2_data/gamedata/ps3data/menu/face_data/d3d11/%sface_%03d.dds.phyre";
    private static final String[] WHO = { "yuna", "rikku", "paine", "m" };   /* m: the creatures */
    static final int GRIDS = 64;

    /** A kernel table: u32 last, entry size, total, data at 0x10; strings after the entries. */
    private static final class Table {
        final byte[] b;
        final int last, size, data, strings;
        Table(byte[] b) {
            this.b = b;
            last = i32(b, 0x10); size = i32(b, 0x14); data = i32(b, 0x1C); strings = data + i32(b, 0x18);
            if (last < 0 || size < 2 || data + (long) (last + 1) * size > b.length) throw new IllegalStateException("kernel table");
        }
        int at(int i) { return i < 0 || i > last ? -1 : data + i * size; }
        String text(int i, int off) { int e = at(i); return e < 0 ? "" : words(b, strings + u16(b, e + off)); }
    }

    /** A garment grid as it is laid out. A point is a place for a dressphere (type 0) or a gate
     *  (1 red, 2 green, 3 yellow, 4 blue) between two of them. */
    static final class Grid {
        int[] type, x, y;
        int[][] near;    /* by point: those it is joined to */
        int[] gate = new int[8], does = new int[8];   /* which gates (below), and the ability they give */
        int n;           /* of gate and does */
        /* the neighbour each way: 0 left, then clockwise; what the change menu's cursor goes by */
        int[][] ends, ways;
        private static final int[] WAY = { -1, 2, 4, 3, 6, -1, 5, -1, 0, 1, -1, -1, 7 }, TRY = { 0, -1, 1 };
        private static final int[] PRESS = { 1, 2, 4, 8, 3, 6, 9, 12 };

        /** The change menu's cursor, as the game moves it: from the place she is on, with these
         *  directions held (1 up, 2 right, 4 down, 8 left). use: the places with a dressphere, by bit. */
        private int moved(int from, int held, int use) {
            for (int t : TRY) {
                int k = ways[from][WAY[held] + t & 7];
                if (k < 0) continue;
                if (type[k] != 0) k = ends[k][0] == from ? ends[k][1] : ends[k][0];
                if (k >= 0 && (use >> k & 1) != 0) return k;
            }
            return from;
        }

        /** What to press to put it on a place next to hers; 0 when nothing does. */
        int press(int from, int to, int use) {
            for (int p : PRESS) if (moved(from, p, use) == to) return p;
            return 0;
        }

        /** From a place, one step: { the place, the gate on the way or -1 }, each. */
        List<int[]> steps(int from) {
            List<int[]> l = new ArrayList<>();
            if (from < 0 || from >= type.length || type[from] != 0) return l;
            for (int k : near[from]) {
                if (type[k] == 0) l.add(new int[] { k, -1 });
                else for (int o : near[k]) if (o != from) l.add(new int[] { o, k });
            }
            return l;
        }
        private boolean colour(int passed, int c) {
            for (int i = 0; i < type.length; i++) if (type[i] == c && (passed >> i & 1) != 0) return true;
            return false;
        }
        private boolean all(int passed, boolean gates) {
            for (int i = 0; i < type.length; i++) if (type[i] != 0 == gates && (passed >> i & 1) == 0) return false;
            return true;
        }
        /** Whether bonus k is on, with these points passed (the game's own rule). */
        boolean on(int k, int passed) {
            switch (gate[k]) {
                case 0: return true;                       /* as long as the grid is worn */
                case 5: return colour(passed, 1) && colour(passed, 2);
                case 6: return colour(passed, 3) && colour(passed, 4);
                case 7: return colour(passed, 1) && colour(passed, 2) && colour(passed, 3);
                case 100: return all(passed, true);
                case 101: return all(passed, false);
                case 102: return all(passed, true) && all(passed, false);
                default: return colour(passed, gate[k]);
            }
        }
    }
    private final Grid[] grids = new Grid[GRIDS];
    Grid layout(int g) { return g < 0 || g >= GRIDS ? null : grids[g]; }

    /** The layouts: 64 packed blocks (their size first, 16 to a line), the list of points in each:
     *  type, number, x, y, the points and the lines it is joined to; -1 for none. */
    private void layouts(byte[] b) {
        int o = 0x4A60;
        for (int g = 0; g < GRIDS; g++, o += i32(b, o) + 15 & ~15) {
            int q = o + 0x120 + i32(b, o + 0x134), n = i32(b, q), e = plate.at(g);
            if (i32(b, o + 4) != 0x60 || n < 2 || n > 16) throw new IllegalStateException("garment grid " + g);
            Grid d = new Grid();
            d.type = new int[n]; d.x = new int[n]; d.y = new int[n]; d.near = new int[n][]; d.ends = new int[n][2]; d.ways = new int[n][8];
            for (int i = 0; i < n; i++) {
                int p = q + 4 + 32 * i, c = 0;
                d.type[i] = u16(b, p); d.x[i] = u16(b, p + 4); d.y[i] = u16(b, p + 6);
                int[] near = new int[8];
                for (int k = 0; k < 8; k++) d.ways[i][k] = b[p + 24 + k] < n ? b[p + 24 + k] : -1;
                for (int k = 0; k < 2; k++) d.ends[i][k] = b[p + 8 + k] < n ? b[p + 8 + k] : -1;
                for (int k = 0; k < 8; k++) if (b[p + 8 + k] >= 0 && b[p + 8 + k] < n) near[c++] = b[p + 8 + k];
                d.near[i] = java.util.Arrays.copyOf(near, c);
            }
            for (int k = 0; k < 8; k++) {
                int c = u16(plate.b, e + 40 + 4 * k), id = u16(plate.b, e + 42 + 4 * k);
                boolean there = c == 0 || c > 4 && c <= 102;
                for (int t : d.type) there |= t == c;
                if (id == 0 || c == 255 || !there) continue;
                d.gate[d.n] = c;
                d.does[d.n++] = id;
            }
            grids[g] = d;
        }
    }
    /** What a grid adds while it is worn, in the stats' order from HP; 0 for none. */
    int adds(int g, int k) { int e = plate.at(g); return e < 0 ? 0 : plate.b[e + 27 + k]; }

    private Table job, plate, item, accessory, monster, growth, command, auto, caught;

    /** The game's text: its marks for an ability's level and the trainers' animals are codes. */
    private static String words(byte[] b, int o) {
        StringBuilder s = new StringBuilder();
        for (int from = o; ; o++) {
            int c = o < b.length ? b[o] & 0xff : 0;
            if (c != 0 && (c < 7 || c >= 0x30)) continue;
            byte[] part = new byte[Math.max(0, o - from) + 1];
            System.arraycopy(b, from, part, 0, part.length - 1);
            s.append(MenuData.text(part, 0));
            if (c == 0 || o + 1 >= b.length) return s.toString().trim();
            int a = b[++o] & 0xff;
            if (c == 0x0B && (a == 0x89 || a == 0x8A)) s.append(a == 0x89 ? "Lv. 2" : "Lv. 3");
            if (c == 0x0B && a == 0x33) s.append("R1");
            if (c == 0x13 && a >= 0x39 && a <= 0x3B) s.append(a == 0x39 ? "Kogoro" : a == 0x3A ? "Ghiki" : "Flurry");
            from = o + 1;
        }
    }

    /** A dressphere's abilities, 16: { id, the AP it takes, what must be learned first (0: known
     *  from the start, 1: nothing) }. */
    int[] ability(int j, int k) {
        int e = job.at(j);
        if (e < 0) return new int[3];
        int id = u16(job.b, e + 62 + 4 * k), a = id >> 12 == 3 ? command.at(id & 0xFFF) : auto.at(id & 0xFFF);
        return new int[] { id, a < 0 ? 0 : id >> 12 == 3 ? u16(command.b, a + 134) : u16(auto.b, a + 174), u16(job.b, e + 60 + 4 * k) };
    }
    String ability(int id) { return (id >> 12 == 3 ? command : auto).text(id & 0xFFF, 0); }
    String abilityDoes(int id) { return (id >> 12 == 3 ? command : auto).text(id & 0xFFF, 4); }

    String job(int j) { return job.text(j, 0); }
    /** What a dressphere gives at a level, before accessories: HP, MP, then the game's eight numbers
     *  in its own order (Strength, Defense, Magic, Magic Def., Agility, Accuracy, Evasion, Luck). */
    int[] stats(int j, int l) {
        int[] r = new int[10];
        int e = job.at(j);
        if (e < 0) return r;
        byte[] b = job.b;
        r[0] = Math.min(9999, Math.max(1, l * n(b, e + 14) - l * l * 10 / some(b, e + 15) + n(b, e + 16)));
        r[1] = Math.min(999, Math.max(0, l * n(b, e + 17) / 10 - l * l / some(b, e + 18) + n(b, e + 19)));
        for (int k = 0; k < 8; k++) {
            int o = e + 20 + 5 * (k == 5 ? 6 : k == 6 ? 5 : k);
            r[2 + k] = Math.min(255, Math.max(0, l * n(b, o) / 10 + l / some(b, o + 1) + n(b, o + 2) - l * l / 16 / some(b, o + 3) / some(b, o + 4)));
        }
        return r;
    }
    private static int n(byte[] b, int o) { return b[o] & 0xff; }
    private static int some(byte[] b, int o) { return Math.max(1, b[o] & 0xff); }

    String jobDoes(int j) { return job.text(j, 4); }
    String grid(int g) { return plate.text(g, 0); }
    String gridDoes(int g) { return plate.text(g, 4); }
    /** An item (0x20xx) or accessory (0x90xx), or null. */
    String thing(int id) {
        String s = id >> 12 == 2 ? item.text(id & 0xFFF, 0) : id >> 12 == 9 ? accessory.text(id & 0xFFF, 0) : "";
        return s.isEmpty() ? null : s;
    }

    /** The elements a monster absorbs, ignores, resists and is weak to (bits: fire ice thunder water holy). */
    void elements(int id, int[] out) {
        int e = monster.at(id & 0xFFF);
        for (int k = 0; k < 4; k++) out[k] = e < 0 ? 0 : monster.b[e + 28 + k] & 31;
    }
    boolean known(int id) { return monster.at(id & 0xFFF) >= 0; }
    /** What it drops and what can be stolen: common item, how many, rare item, how many. */
    int[] loot(int id, boolean steal) {
        int e = monster.at(id & 0xFFF);
        int[] r = new int[4];
        for (int k = 0; e >= 0 && k < 4; k++) r[k] = u16(monster.b, e + (steal ? 180 : 172) + 2 * k);
        return r;
    }
    int exp(int id) { int e = monster.at(id & 0xFFF); return e < 0 ? 0 : i32(monster.b, e + 156); }
    int gil(int id) { int e = monster.at(id & 0xFFF); return e < 0 ? 0 : i32(monster.b, e + 160); }
    int ap(int id) { int e = monster.at(id & 0xFFF); return e < 0 ? 0 : u16(monster.b, e + 168); }

    /** The EXP that takes this one from a level to the next (the game's own formula). */
    private long need(int who, int level) {
        int e = growth.at(who);
        return e < 0 ? 0 : (long) level * level * ((level + 1) * (growth.b[e + 5] & 0xff) + (growth.b[e + 6] & 0xff)) / 10;
    }
    /** { level, EXP still to go to the next (0 at 99) }. */
    long[] level(int who, long exp) {
        int n = 1;
        while (n < 99) {
            long to = need(who, n);
            if (to <= 0 || exp < to) return new long[] { n, Math.max(0, to - exp) };
            n++;
        }
        return new long[] { 99, 0 };
    }
    /** How far along this level is, 0 to 1. */
    float along(int who, long exp) {
        int n = (int) level(who, exp)[0];
        if (n >= 99) return 1;
        long from = n > 1 ? need(who, n - 1) : 0, to = need(who, n);
        return to > from ? Math.max(0, Math.min(1, (exp - from) / (float) (to - from))) : 0;
    }

    // ---------------------------------------------------------------- portraits

    private final HashMap<Integer, Bitmap> faces = new HashMap<>();
    private final HashSet<Integer> asked = new HashSet<>();
    private File vbf;

    /** A caught creature's portrait number, from its monster number (0x10xx); 0 if it has none. */
    int creature(int id) { int e = caught.at(id & 0xFFF); return e < 0 ? 0 : u16(caught.b, e + 0x64); }

    /** The picture of a job: the trainers, mascots, festivalists and the special
     *  dresspheres are a job for each girl and one number among her pictures. */
    private static int picture(int job) {
        if (job == 24 || job == 25) return 12;
        if (job == 26 || job == 27) return 14;
        if (job >= 15 && job <= 23) return 15;
        if (job == 28) return 16;
        if (job >= 29 && job <= 31) return 17;
        return job >= 1 && job <= 14 ? job : 18;
    }

    /** A girl (0 Yuna, 1 Rikku, 2 Paine) in a dressphere, or a creature by its portrait's number;
     *  null while it loads. */
    Bitmap face(int who, int job, int creature) {
        if (creature <= 0 && (who < 0 || who > 2)) return null;
        final int key = creature > 0 ? 3 * 256 + (creature & 0xff) : who * 256 + picture(job);
        synchronized (faces) {
            Bitmap b = faces.get(key);
            if (b != null || !asked.add(key)) return b;
        }
        Thread t = new Thread(() -> {
            try (RandomAccessFile f = new RandomAccessFile(vbf, "r")) {
                byte[] d = new GameFont.Archive(f).read(String.format(java.util.Locale.US, FACE, WHO[key / 256], key % 256));
                if (d.length < 65536) return;
                Bitmap b = trim(GameFont.dxt5(d, d.length - 65536, 256, 256));
                synchronized (faces) { faces.put(key, b); }
            } catch (Throwable e) { Log.w("ffx", "portrait " + key + " not loaded", e); }
        }, "ffx-face");
        t.setPriority(Thread.MIN_PRIORITY);
        t.start();
        return null;
    }

    private static final String MENU = "ffx-2_data/gamedata/ps3data/menu/";
    /** The last few grids' plates (a megabyte each). */
    private final java.util.LinkedHashMap<Integer, Bitmap> panels = new java.util.LinkedHashMap<Integer, Bitmap>(8, 0.75f, true) {
        @Override protected boolean removeEldestEntry(java.util.Map.Entry<Integer, Bitmap> e) { return size() > 4; }
    };
    private int panelAsked = -1;
    private volatile Bitmap rune;
    private boolean runeAsked;

    /** The carved plate the game shows a garment grid on; null while it loads. */
    Bitmap panel(int g) {
        synchronized (panels) {
            Bitmap b = panels.get(g);
            if (b != null || panelAsked == g) return b;
            panelAsked = g;
        }
        Thread t = new Thread(() -> {
            try (RandomAccessFile f = new RandomAccessFile(vbf, "r")) {
                byte[] d = new GameFont.Archive(f).read(String.format(java.util.Locale.US, MENU + "menu_dressup/d3d11/r%02d.dds.phyre", g == 0 ? 0 : g + 4));
                Bitmap full = StartArt.X2Art.dxt1(d, 512, 1024), b = Bitmap.createBitmap(512, 512, Bitmap.Config.ARGB_8888);
                android.graphics.Paint p = new android.graphics.Paint(android.graphics.Paint.FILTER_BITMAP_FLAG);
                float k = 1.35f;   /* the game lights it; as stored it is dark */
                p.setColorFilter(new android.graphics.ColorMatrixColorFilter(new float[] { k, 0, 0, 0, 0, 0, k, 0, 0, 0, 0, 0, k, 0, 0, 0, 0, 0, 1, 0 }));
                new android.graphics.Canvas(b).drawBitmap(full, null, new android.graphics.Rect(0, 0, 512, 512), p);
                full.recycle();
                synchronized (panels) { panels.put(g, b); if (panelAsked == g) panelAsked = -1; }
            } catch (Throwable e) { Log.w("ffx", "plate of garment grid " + g + " not loaded", e); }
        }, "ffx-plate");
        t.setPriority(Thread.MIN_PRIORITY);
        t.start();
        return null;
    }

    /** The rune ring around a dressphere; null while it loads. */
    Bitmap rune() {
        if (rune != null || runeAsked) return rune;
        runeAsked = true;
        Thread t = new Thread(() -> {
            try (RandomAccessFile f = new RandomAccessFile(vbf, "r")) {
                byte[] d = new GameFont.Archive(f).read(MENU + "menu_plate/tex/d3d11/12032_19_0_0_256_256.dds.phyre");
                rune = Bitmap.createBitmap(GameFont.dxt5(d, d.length - 1024 * 1024, 1024, 1024), 6, 870, 146, 146);
            } catch (Throwable e) { Log.w("ffx", "rune ring not loaded", e); }
        }, "ffx-rune");
        t.setPriority(Thread.MIN_PRIORITY);
        t.start();
        return null;
    }

    /** The game's own small picture of a place, by its room (the one a save made there has). */
    Bitmap place(int room) {
        final int key = 4096 + room;
        synchronized (faces) {
            Bitmap b = faces.get(key);
            if (b != null || !asked.add(key)) return b;
        }
        Thread t = new Thread(() -> {
            try (RandomAccessFile f = new RandomAccessFile(vbf, "r")) {
                byte[] d = new GameFont.Archive(f).read("ffx-2_data/gamedata/ps3data/savedataicons/" + room + "_0.png");
                Bitmap b = android.graphics.BitmapFactory.decodeByteArray(d, 0, d.length);
                if (b != null) synchronized (faces) { faces.put(key, b); }
            } catch (Throwable e) { Log.w("ffx", "picture of room " + room + " not loaded", e); }
        }, "ffx-place");
        t.setPriority(Thread.MIN_PRIORITY);
        t.start();
        return null;
    }

    /** Without the empty space around the head. */
    private static Bitmap trim(Bitmap b) {
        int w = b.getWidth(), h = b.getHeight(), x0 = w, y0 = h, x1 = 0, y1 = 0;
        int[] px = new int[w * h];
        b.getPixels(px, 0, w, 0, 0, w, h);
        for (int i = 0; i < px.length; i++) {
            if (px[i] >>> 24 < 40) continue;
            x0 = Math.min(x0, i % w); x1 = Math.max(x1, i % w + 1);
            y0 = Math.min(y0, i / w); y1 = Math.max(y1, i / w + 1);
        }
        return x1 - x0 < 16 || y1 - y0 < 16 ? b : Bitmap.createBitmap(b, x0, y0, x1 - x0, y1 - y0);
    }

    /** The fight's own pictures: the dressphere icons, the sweep behind whose turn it is, the three
     *  girls' emblem. Null while they load. */
    volatile Bitmap icons, sweep, emblem;

    private void pictures(GameFont.Archive a) {
        try {
            byte[] d = a.read("ffx-2_data/gamedata/ps3data/menu/d3d11/b_menu1.dds.phyre");
            Bitmap b = GameFont.dxt5(d, d.length - 1024 * 1024, 1024, 1024);
            icons = Bitmap.createBitmap(b, 0, 544, 720, 240);
            sweep = Bitmap.createBitmap(b, 0, 268, 526, 67);
            emblem = Bitmap.createBitmap(b, 778, 316, 240, 254);
        } catch (Throwable e) { Log.w("ffx", "FFX-2's battle pictures not loaded", e); }
    }

    // ---------------------------------------------------------------- loading

    private static volatile X2Data loaded;
    private static boolean started;

    /** The tables once they have loaded, or null (still loading, or the files are not there). */
    static X2Data get(Context c) {
        synchronized (X2Data.class) {
            if (!started) {
                started = true;
                File vbf = new File(Games.folder(c), VBF);
                Thread t = new Thread(() -> {
                    try { loaded = load(vbf); }
                    catch (Throwable e) { Log.w("ffx", "FFX-2 tables not loaded from " + vbf, e); }
                }, "ffx-x2");
                t.setPriority(Thread.MIN_PRIORITY);
                t.start();
            }
        }
        return loaded;
    }

    private static X2Data load(File vbf) throws Exception {
        X2Data d = new X2Data();
        d.vbf = vbf;
        try (RandomAccessFile f = new RandomAccessFile(vbf, "r")) {
            GameFont.Archive a = new GameFont.Archive(f);
            d.job = new Table(a.read(TEXT + "job.bin"));
            d.plate = new Table(a.read(TEXT + "plate.bin"));
            d.item = new Table(a.read(TEXT + "item.bin"));
            d.accessory = new Table(a.read(TEXT + "accessory.bin"));
            d.monster = new Table(a.read(TEXT + "monster.bin"));
            d.command = new Table(a.read(TEXT + "command.bin"));
            d.auto = new Table(a.read(TEXT + "a_ability.bin"));
            d.growth = new Table(a.read(TEXT + "ply_rom.bin"));
            d.caught = new Table(a.read("ffx_ps2/ffx2/master/jppc/battle/kernel/mon_get.bin"));   /* no text in it: one for all languages */
            try { d.layouts(a.read("ffx_ps2/ffx2/master/jppc/menu/tmp.bin")); }
            catch (Throwable e) { Log.w("ffx", "garment grids not loaded", e); }
            d.pictures(a);
        }
        return d;
    }

    private static int u16(byte[] b, int o) { return (b[o] & 0xff) | (b[o + 1] & 0xff) << 8; }
    private static int i32(byte[] b, int o) { return u16(b, o) | u16(b, o + 2) << 16; }
}
