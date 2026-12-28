package com.ffxandroid.ggd;

import android.content.Context;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import android.system.ErrnoException;
import android.system.Os;
import android.system.OsConstants;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileNotFoundException;
import java.io.IOException;

/** The archives the player plays from the folder they picked, without a copy in the app: on the
 *  internal storage, an SD card or a USB drive. Kept as a document each, by the archive's name. */
final class Picked implements BigFile.Place {
    private static final String PREFS = "picked";
    private final Context c;
    private final SharedPreferences kept;

    private Picked(Context c) { this.c = c; kept = c.getSharedPreferences(PREFS, Context.MODE_PRIVATE); }

    /** Before anything asks for a game file (Games.folder). */
    static void init(Context c) { if (BigFile.place == null) BigFile.place = new Picked(c.getApplicationContext()); }

    static void keep(Context c, String archive, Uri doc) {
        c.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putString(archive, doc.toString()).commit();
    }
    static void forget(Context c, String archive) { c.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().remove(archive).commit(); }

    /** The archives played from a picked folder. */
    static java.util.List<Uri> all(Context c) {
        java.util.List<Uri> out = new java.util.ArrayList<>();
        for (Object s : c.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getAll().values()) if (s instanceof String) out.add(Uri.parse((String) s));
        return out;
    }

    private Uri doc(File f) {
        String s = kept.getString(f.getName(), null);
        return s == null ? null : Uri.parse(s);
    }

    @Override public boolean has(File f) { return kept.contains(f.getName()); }

    private long ask(File f, String column) {
        try (Cursor q = c.getContentResolver().query(doc(f), new String[] { column }, null, null, null)) {
            if (q != null && q.moveToFirst()) return q.isNull(0) ? 0 : q.getLong(0);
        } catch (Exception e) {   /* the drive is away, the folder renamed or the permission gone */
            android.util.Log.i("ffx", f.getName() + " is not there: " + e);
        }
        return -1;
    }

    @Override public long length(File f) { return ask(f, DocumentsContract.Document.COLUMN_SIZE); }
    @Override public long modified(File f) { return ask(f, DocumentsContract.Document.COLUMN_LAST_MODIFIED); }

    /** An open file of its own each time, one that can be read at any place. */
    static ParcelFileDescriptor open(Context c, Uri doc) throws IOException {
        ParcelFileDescriptor p;
        try { p = c.getContentResolver().openFileDescriptor(doc, "r"); }
        catch (SecurityException | IllegalArgumentException | IllegalStateException e) { throw new IOException("the folder can no longer be read", e); }
        if (p == null) throw new FileNotFoundException("the file could not be opened");
        try {
            Os.lseek(p.getFileDescriptor(), 0, OsConstants.SEEK_SET);
        } catch (ErrnoException e) {   /* a stream: cloud storage and some file apps */
            p.close();
            throw new IOException("this storage gives the file only as a stream; the game can't play from it", e);
        }
        return p;
    }

    /** Whether a document can be played from; throws why not. */
    static void test(Context c, Uri doc) throws IOException { open(c, doc).close(); }

    @Override public FileInputStream open(File f) throws IOException { return new ParcelFileDescriptor.AutoCloseInputStream(open(c, doc(f))); }

    /** For the running game (ffx_files.c), which closes it; -1 when it is not there. */
    int descriptor(String archive) {
        try { return open(c, doc(new File(archive))).detachFd(); }
        catch (Exception e) { android.util.Log.w("ffx", archive + " not opened: " + e); return -1; }
    }
}
