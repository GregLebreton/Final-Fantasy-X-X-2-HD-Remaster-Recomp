package com.ffxandroid.ggd;

import android.content.Context;
import android.util.Log;

import java.io.File;

/**
 * The words and recipes behind the menu screens, read at run time from the game's own tables in
 * the user's install (battle/kernel/*.bin): weapon and armor names, abilities and what they do,
 * what customizing or teaching an aeon takes, Overdrive modes, monster names. Nothing of the
 * game's is kept in the app.
 */
final class MenuData {
    private static final String VBF = "data/FFX_Data.vbf", DIR = "ffx_ps2/ffx/master/",
            TEXT = DIR + "new_uspc/battle/kernel/", DATA = DIR + "jppc/battle/kernel/";
    static final int MODES = 17;

    /** What an ability costs: for a weapon (1) or armor (2), or an aeon (0x7F). */
    static final class Recipe { int kind, what, item, count; }

    /** A kernel table: u16 first, last, entry size, total at 8; entries from 0x14; strings after. */
    private static final class Table {
        final byte[] b;
        final int first, last, size, strings;
        Table(byte[] b) {
            this.b = b;
            first = u16(b, 8); last = u16(b, 10); size = u16(b, 12);
            strings = 0x14 + u16(b, 14);
            if (size < 2 || last < first) throw new IllegalStateException("kernel table");
        }
        int at(int i) { return i < first || i > last ? -1 : 0x14 + (i - first) * size; }
        /** The text whose offset is the entry's u16 at this byte. */
        String text(int i, int off) {
            int e = at(i);
            return e < 0 || off + 2 > size ? "" : MenuData.text(b, strings + u16(b, e + off));
        }
    }

    private Table ability, gear, command, item, menu, treasure, find, key;

    private static final String[] OWNER = { "Tidus", "Yuna", "Auron", "Kimahri", "Wakka", "Lulu", "Rikku" };
    /** What a treasure of the game's table holds: gil, items, a key item, or whose weapon or armor. */
    String treasure(int id) {
        if (treasure == null || treasure.at(id) < 0) return "";
        int e = treasure.at(id), kind = treasure.b[e], count = treasure.b[e + 1] & 0xff, what = u16(treasure.b, e + 2);
        if (kind == 2) return (count > 1 ? count + " x " : "") + item(what);
        if (kind == 10) return key == null ? "A key item" : key.text(what & 0xFFF, 0);
        if (kind != 5) return String.format(java.util.Locale.US, "%,d gil", count * 100);
        int g = find == null ? -1 : find.at(what), who = g < 0 ? 9 : find.b[g + 1];
        String thing = g >= 0 && (find.b[g + 2] & 1) != 0 ? "Armor" : "A weapon";
        return who < 0 || who > 6 ? "Equipment" : thing + " for " + OWNER[who];
    }

    private final Table[] monster = new Table[3];
    Recipe[] custom, teach;

    String ability(int id) { return ability.text(id & 0xFFF, 0); }
    String abilityDoes(int id) {
        String s = ability.text(id & 0xFFF, 8);
        return s.isEmpty() && id == 0x807A ? "Catches the monsters it defeats." : s;   /* Capture: the game's table says nothing */
    }
    /** A weapon or armor's name for its owner (0 Tidus .. 6 Rikku). */
    String gear(int row, int owner) { return owner > 6 ? "" : gear.text(row, owner * 4); }
    String command(int id) { return command.text(id & 0xFFF, 0); }
    String item(int id) { return item.text(id & 0xFFF, 0); }
    String mode(int m) { return m < 0 || m >= MODES ? "" : menu.text(51 + m, 0); }
    String modeDoes(int m) { return m < 0 || m >= MODES ? "" : menu.text(51 + m, 8); }
    String monster(int id) {
        for (Table t : monster) if (t.at(id) >= 0) return t.text(id, 0);
        return "";
    }

    private static volatile MenuData loaded;
    private static boolean started;

    /** The tables once they have loaded, or null (still loading, or the files are not there). */
    static MenuData get(Context c) {
        synchronized (MenuData.class) {
            if (!started) {
                started = true;
                File vbf = new File(Games.folder(c), VBF);
                Thread t = new Thread(() -> {
                    try { loaded = load(vbf); }
                    catch (Throwable e) { Log.w("ffx", "menu tables not loaded from " + vbf, e); }
                }, "ffx-menus");
                t.setPriority(Thread.MIN_PRIORITY);
                t.start();
            }
        }
        return loaded;
    }

    private static MenuData load(File vbf) throws Exception {
        MenuData m = new MenuData();
        try (BigFile f = new BigFile(vbf)) {
            GameFont.Archive a = new GameFont.Archive(f);
            m.ability = new Table(a.read(TEXT + "a_ability.bin"));
            m.gear = new Table(a.read(TEXT + "w_name.bin"));
            m.command = new Table(a.read(TEXT + "command.bin"));
            m.item = new Table(a.read(TEXT + "item.bin"));
            m.menu = new Table(a.read(TEXT + "menu_txt.bin"));
            for (int i = 0; i < 3; i++) m.monster[i] = new Table(a.read(TEXT + "monster" + (i + 1) + ".bin"));
            m.custom = recipes(new Table(a.read(DATA + "kaizou.bin")));
            m.teach = recipes(new Table(a.read(DATA + "sum_grow.bin")));
            try {
                m.treasure = new Table(a.read(DATA + "takara.bin"));
                m.find = new Table(a.read(DATA + "buki_get.bin"));
                m.key = new Table(a.read(TEXT + "important.bin"));
            } catch (Exception e) { Log.w("ffx", "treasure tables not loaded", e); }
        }
        return m;
    }

    private static Recipe[] recipes(Table t) {
        Recipe[] out = new Recipe[t.last - t.first + 1];
        for (int i = 0; i < out.length; i++) {
            int e = t.at(t.first + i);
            Recipe r = new Recipe();
            r.kind = u16(t.b, e); r.what = u16(t.b, e + 2); r.item = u16(t.b, e + 4); r.count = u16(t.b, e + 6);
            out[i] = r;
        }
        return out;
    }

    private static int u16(byte[] b, int o) { return (b[o] & 0xff) | (b[o + 1] & 0xff) << 8; }

    /** The game's text encoding: names and one-line descriptions, without its colour codes. */
    static String text(byte[] b, int o) {
        final String punct = " !\"#$%&'()*+,-./:;<=>?";
        StringBuilder s = new StringBuilder();
        for (; o >= 0 && o < b.length && b[o] != 0; o++) {
            int c = b[o] & 0xff;
            if (c >= 0x30 && c <= 0x39) s.append((char) ('0' + c - 0x30));
            else if (c >= 0x3A && c <= 0x4F) s.append(punct.charAt(c - 0x3A));
            else if (c >= 0x50 && c <= 0x69) s.append((char) ('A' + c - 0x50));
            else if (c >= 0x70 && c <= 0x89) s.append((char) ('a' + c - 0x70));
            else if (c == 3) s.append(' ');
            else if (c == 0x9C) s.append('>');          /* the arrow of "Overdrive > AP" */
            else if (c >= 7 && c < 0x30) o++;           /* a code and its argument */
        }
        return s.toString();
    }
}
