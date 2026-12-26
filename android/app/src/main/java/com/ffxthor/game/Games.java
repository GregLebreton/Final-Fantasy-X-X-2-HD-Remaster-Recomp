package com.ffxthor.game;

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
        File f = c.getExternalFilesDir(null);
        return f != null ? f : c.getFilesDir();
    }

    private Games() {}
}
