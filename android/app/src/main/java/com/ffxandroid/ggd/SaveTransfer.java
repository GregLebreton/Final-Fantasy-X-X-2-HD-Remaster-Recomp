package com.ffxandroid.ggd;

import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;

import java.io.BufferedOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Comparator;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/** Imports and exports only the save files used by StartArt. No game files are read or written. */
final class SaveTransfer {
    private static final int FFX_SIZE = 0x6900, X2_SIZE = 0xD600;
    private static final int MAX_DEPTH = 6, MAX_DOCUMENTS = 10000;

    private enum Game { FFX, X2 }

    private static final class Doc {
        final String id, name, mime;
        final long size;
        Doc(String id, String name, String mime, long size) { this.id = id; this.name = name; this.mime = mime; this.size = size; }
        boolean directory() { return Document.MIME_TYPE_DIR.equals(mime); }
    }

    private static final class Source {
        final String id, name;
        final Game game;
        Source(String id, String name, Game game) { this.id = id; this.name = name; this.game = game; }
    }

    private static final class Scan { int seen; }

    private SaveTransfer() {}

    /** Copies valid saves from a document tree, replacing same-named destinations after the user's confirmation. */
    static int importFromTree(Context context, Uri tree) throws IOException {
        Context c = context.getApplicationContext();
        Games.openSaves(c);
        List<Source> found = new ArrayList<>();
        scan(c, tree, DocumentsContract.getTreeDocumentId(tree), 0, new Scan(), found);
        if (found.isEmpty()) throw new IOException("No FFX or FFX-2 saves found in the selected folder.");

        Map<String, Source> unique = new LinkedHashMap<>();
        for (Source s : found) {
            String key = s.game + "/" + s.name;
            if (unique.put(key, s) != null)
                throw new IOException("Several files named " + s.name + " were found. Choose a more precise folder.");
        }

        int done = 0;
        for (Source s : unique.values()) {
            File dir = destination(c, s.game);
            dir.mkdirs();
            File target = new File(dir, s.name);
            File tmp = File.createTempFile("save-import-", ".tmp", dir);
            boolean moved = false;
            try {
                Uri document = DocumentsContract.buildDocumentUriUsingTree(tree, s.id);
                InputStream input = c.getContentResolver().openInputStream(document);
                if (input == null) throw new IOException("Cannot open " + s.name);
                try (InputStream in = input; FileOutputStream out = new FileOutputStream(tmp)) {
                    copy(in, out);
                }
                if (tmp.length() < minSize(s.game)) throw new IOException(s.name + " is too small to be a valid save.");
                android.system.Os.rename(tmp.getAbsolutePath(), target.getAbsolutePath());
                moved = true;
                done++;
            } catch (Exception e) {
                throw new IOException("Import failed for " + s.name + ": " + e.getMessage(), e);
            } finally {
                if (!moved) tmp.delete();
            }
        }
        return done;
    }

    /** Writes both games' saves to a ZIP chosen through SAF. The archive is completed before it is copied to the target. */
    static int exportToZip(Context context, Uri target) throws IOException {
        Context c = context.getApplicationContext();
        Games.openSaves(c);
        File tmp = File.createTempFile("ffx-saves-", ".zip", c.getCacheDir());
        try {
            int count = writeZip(c, tmp);
            try (InputStream in = new FileInputStream(tmp)) {
                OutputStream output = c.getContentResolver().openOutputStream(target, "w");
                if (output == null) throw new IOException("Cannot create the archive.");
                try (OutputStream out = output) { copy(in, out); }
            }
            return count;
        } finally {
            tmp.delete();
        }
    }

    private static int writeZip(Context c, File tmp) throws IOException {
        int count = 0;
        try (ZipOutputStream z = new ZipOutputStream(new BufferedOutputStream(new FileOutputStream(tmp)))) {
            count += writeGame(z, "FINAL FANTASY X", StartArt.saveFolder(c), Game.FFX);
            File x2 = new File(StartArt.saveFolder(c).getParentFile(), "FINAL FANTASY X-2");
            count += writeGame(z, "FINAL FANTASY X-2", x2, Game.X2);
        }
        if (count == 0) throw new IOException("No saves found to export.");
        return count;
    }

    private static int writeGame(ZipOutputStream z, String folder, File dir, Game game) throws IOException {
        File[] files = dir.listFiles();
        if (files == null) return 0;
        Arrays.sort(files, Comparator.comparing(File::getName));
        int count = 0;
        for (File f : files) {
            if (!f.isFile() || game(f.getName()) != game || f.length() < minSize(game)) continue;
            ZipEntry entry = new ZipEntry(folder + "/" + f.getName());
            entry.setTime(f.lastModified());
            z.putNextEntry(entry);
            try (InputStream in = new FileInputStream(f)) { copy(in, z); }
            z.closeEntry();
            count++;
        }
        return count;
    }

    private static void scan(Context c, Uri tree, String documentId, int depth, Scan scan, List<Source> out) throws IOException {
        if (depth > MAX_DEPTH) return;
        for (Doc d : documents(c, tree, documentId)) {
            if (++scan.seen > MAX_DOCUMENTS) throw new IOException("The selected folder contains too many files to scan.");
            if (d.directory()) {
                if (depth < MAX_DEPTH) scan(c, tree, d.id, depth + 1, scan, out);
            } else {
                Game game = game(d.name);
                if (game != null && (d.size < 0 || d.size >= minSize(game))) out.add(new Source(d.id, d.name, game));
            }
        }
    }

    private static List<Doc> documents(Context c, Uri tree, String documentId) throws IOException {
        Uri uri = DocumentsContract.buildChildDocumentsUriUsingTree(tree, documentId);
        List<Doc> out = new ArrayList<>();
        try (Cursor q = c.getContentResolver().query(uri,
                new String[] { Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE, Document.COLUMN_SIZE },
                null, null, null)) {
            if (q == null) throw new IOException("Cannot read the selected folder.");
            while (q.moveToNext()) {
                String id = q.getString(0), name = q.getString(1), mime = q.getString(2);
                if (id == null || name == null) continue;
                out.add(new Doc(id, name, mime, q.isNull(3) ? -1 : q.getLong(3)));
            }
        } catch (RuntimeException e) {
            throw new IOException("Cannot read the selected folder: " + e.getMessage(), e);
        }
        return out;
    }

    private static File destination(Context c, Game game) {
        File ffx = StartArt.saveFolder(c);
        return game == Game.FFX ? ffx : new File(ffx.getParentFile(), "FINAL FANTASY X-2");
    }

    private static Game game(String name) {
        if (name.matches("ffx_\\d{3}")) return Game.FFX;
        if (name.matches("ffx2_\\d{3}")) return Game.X2;
        return null;
    }

    private static int minSize(Game game) { return game == Game.FFX ? FFX_SIZE : X2_SIZE; }

    private static void copy(InputStream in, OutputStream out) throws IOException {
        byte[] buffer = new byte[32768];
        for (int n; (n = in.read(buffer)) != -1;) if (n > 0) out.write(buffer, 0, n);
    }
}
