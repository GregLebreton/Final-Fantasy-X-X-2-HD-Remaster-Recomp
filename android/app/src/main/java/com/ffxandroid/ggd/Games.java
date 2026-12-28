package com.ffxandroid.ggd;

import android.content.Context;

import java.io.File;

/** The two games in the app: each is a lifted exe in its own library, run on the same game files. */
final class Games {
    static final class Game {
        final String title, exe, lib, data, magic;
        Game(String title, String exe, String lib, String data, String magic) { this.title = title; this.exe = exe; this.lib = lib; this.data = data; this.magic = magic; }

        /** Built into this APK (tools/build_android.py makes a library per compiled game). */
        boolean built(Context c) {
            if (BuildConfig.ON_DEVICE) return OnDevice.built(c, this);   /* made on this device */
            return new File(c.getApplicationInfo().nativeLibraryDir, "lib" + lib + ".so").isFile();
        }
    }

    static final Game FFX = new Game("FINAL FANTASY X", "FFX.exe", "ffx", "data/FFX_Data.vbf", "magicFiles/FFX");
    static final Game FFX2 = new Game("FINAL FANTASY X-2", "FFX-2.exe", "ffx2", "data/FFX2_Data.vbf", "magicFiles/FFX-2");
    static final Game[] ALL = { FFX, FFX2 };

    static Game byExe(String exe) {
        for (Game g : ALL) if (g.exe.equalsIgnoreCase(exe)) return g;
        return FFX;
    }

    /** The game folder: the app's external files folder (the Steam or GOG install's files copied there). */
    static File folder(Context c) {
        Picked.init(c);
        File f = c.getExternalFilesDir(null);
        return f != null ? f : c.getFilesDir();
    }

    /** The save folders, made before the first start, and open to file managers and a PC: the game makes its
     *  folders and saves writable by the app alone, and Android then refuses a save copied in. */
    static void openSaves(Context c) {
        File user = new File(folder(c), "User");
        for (String s : new String[] { "FINAL FANTASY X", "FINAL FANTASY X-2" })
            new File(user, "Documents/Square Enix/FINAL FANTASY X&X-2 HD Remaster/" + s).mkdirs();
        open(user, 0);
        File mods = new File(folder(c), "data/mods");          /* ffx_mods.c; the mods in it stay as they are */
        mods.mkdirs();
        openOne(mods.getParentFile());
        openOne(mods);
        File each = new File(folder(c), Mods.FOLDER);          /* a folder for each mod (Mods.java) */
        each.mkdirs();
        openOne(each);
    }

    private static void openOne(File f) {
        boolean dir = f.isDirectory();
        try {
            int now = android.system.Os.stat(f.getPath()).st_mode, want = now | (dir ? 0070 : 0060);   /* rwx, rw for the storage's group */
            if (want != now) android.system.Os.chmod(f.getPath(), want & 07777);
        } catch (android.system.ErrnoException e) { /* copied in by another app: it is that one's, and open already */ }
    }

    private static void open(File f, int depth) {
        openOne(f);
        File[] in = f.isDirectory() && depth < 8 ? f.listFiles() : null;
        if (in != null) for (File x : in) open(x, depth + 1);
    }

    private Games() {}
}
