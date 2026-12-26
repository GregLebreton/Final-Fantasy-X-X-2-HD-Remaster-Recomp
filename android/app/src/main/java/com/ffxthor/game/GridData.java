package com.ffxthor.game;

import android.content.Context;
import android.util.Log;

import java.io.File;
import java.io.RandomAccessFile;

/**
 * What each Sphere Grid node holds, read at run time from the game's own node table in the
 * user's install (battle/kernel/panel.bin): its name ("Strength +2", "Cheer", "Lv. 1 Lock"),
 * which stat it raises and by how much, and so which sphere activates it. Nothing of the
 * game's is kept in the app.
 */
final class GridData {
    private static final String VBF = "data/FFX_Data.vbf",
            TABLE = "ffx_ps2/ffx/master/new_uspc/battle/kernel/panel.bin";

    /** The stat bits of the table's mask, in the order the panel lists the stats. */
    static final int STR = 1, DEF = 2, MAG = 4, MDEF = 8, AGI = 16, LUCK = 32, EVA = 64, ACC = 128,
            HP = 256, MP = 512, ABILITY = 1024, LOCK = 32768;

    static final class Node {
        String name = "";
        int mask;      /* one of the bits above */
        int amount;    /* the "+N" of a stat node */
        int lock;      /* a lock's level, 1..4 */
        int ability;   /* an ability node's command id */
        int icon;      /* the game's icon kind: 1 empty, 2 Str .. 11 MP, 12 white magic .. 15 special, 16..18, 0 the locks */
    }

    private final Node[] nodes;

    private GridData(Node[] nodes) { this.nodes = nodes; }

    /** The node type for a content id, or null. */
    Node node(int content) { return content >= 0 && content < nodes.length ? nodes[content] : null; }

    /** The sphere that activates a node of this type, by the game's rules; null if none does. */
    static String sphere(Node n) {
        if (n == null) return null;
        if ((n.mask & (STR | DEF | HP)) != 0) return "Power Sphere";
        if ((n.mask & (MAG | MDEF | MP)) != 0) return "Mana Sphere";
        if ((n.mask & (AGI | EVA | ACC)) != 0) return "Speed Sphere";
        if ((n.mask & LUCK) != 0) return "Fortune Sphere";
        if ((n.mask & ABILITY) != 0) return "Ability Sphere";
        if ((n.mask & LOCK) != 0 && n.lock > 0) return "Lv. " + n.lock + " Key Sphere";
        return null;
    }

    private static volatile GridData loaded;
    private static boolean started;

    /** The table once it has loaded, or null (still loading, or the files are not there). */
    static GridData get(Context c) {
        synchronized (GridData.class) {
            if (!started) {
                started = true;
                File vbf = new File(Games.folder(c), VBF);
                Thread t = new Thread(() -> {
                    try { loaded = load(vbf); }
                    catch (Throwable e) { Log.w("ffx", "sphere grid table not loaded from " + vbf, e); }
                }, "ffx-grid");
                t.setPriority(Thread.MIN_PRIORITY);
                t.start();
            }
        }
        return loaded;
    }

    private static int u16(byte[] b, int o) { return (b[o] & 0xff) | (b[o + 1] & 0xff) << 8; }

    /** The kernel table: u16 first, last, entry size, total at 8; entries from 0x14; the
     *  strings after them. An entry: name offset, -, description offset, -, ..., the stat
     *  mask (word 8), the ability (9), the amount (10). */
    private static GridData load(File vbf) throws Exception {
        byte[] b;
        try (RandomAccessFile f = new RandomAccessFile(vbf, "r")) {
            b = new GameFont.Archive(f).read(TABLE);
        }
        int first = u16(b, 8), last = u16(b, 10), esz = u16(b, 12), total = u16(b, 14), data = 0x14;
        if (esz < 24 || last < first) throw new IllegalStateException("panel.bin");
        Node[] out = new Node[last - first + 1];
        int strings = data + total;
        for (int i = 0; i < out.length; i++) {
            int e = data + i * esz;
            Node n = new Node();
            n.name = text(b, strings + u16(b, e));
            n.mask = u16(b, e + 16);
            n.ability = u16(b, e + 18);
            n.amount = amountOf(n.name);
            n.icon = u16(b, e + 22);
            if ((n.mask & LOCK) != 0) n.lock = lockOf(n.name);
            out[i] = n;
        }
        return new GridData(out);
    }

    /** "HP +200" -> 200: the name says it as the game shows it. */
    private static int amountOf(String s) {
        int p = s.lastIndexOf('+');
        if (p < 0) return 0;
        try { return Integer.parseInt(s.substring(p + 1).trim()); } catch (NumberFormatException e) { return 0; }
    }

    /** "Lv. 3 Lock" -> 3 */
    private static int lockOf(String s) {
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (c >= '1' && c <= '4') return c - '0';
        }
        return 0;
    }

    /** The game's text encoding, as far as names need it. */
    static String text(byte[] b, int o) {
        final String punct = " !\"#$%&'()*+,-./:;<=>?";
        StringBuilder s = new StringBuilder();
        for (; o >= 0 && o < b.length && b[o] != 0; o++) {
            int c = b[o] & 0xff;
            if (c >= 0x30 && c <= 0x39) s.append((char) ('0' + c - 0x30));
            else if (c >= 0x3A && c <= 0x4F) s.append(punct.charAt(c - 0x3A));
            else if (c >= 0x50 && c <= 0x69) s.append((char) ('A' + c - 0x50));
            else if (c >= 0x70 && c <= 0x89) s.append((char) ('a' + c - 0x70));
            else if (c == 0x6A) s.append('[');
        }
        return s.toString();
    }
}
