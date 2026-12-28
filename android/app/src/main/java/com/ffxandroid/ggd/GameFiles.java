package com.ffxandroid.ggd;

import java.io.BufferedReader;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/** Which release (Steam or GOG) the files in the game folder are, and whether they are complete
 *  and original: the same checks as tools/release.py, from the same list (the releases.txt asset,
 *  hashes and sizes only). Plain Java, so tools/GameFilesTest.java can run it on a PC. */
final class GameFiles {
    /** A line of the list: a file's size and SHA-256, and for an archive its header's. */
    private static final class Want {
        final long size; final String sha, header; final int blank;
        Want(long size, String sha, int blank, String header) { this.size = size; this.sha = sha; this.blank = blank; this.header = header; }
    }

    private static final class Release {
        final String name, store, revision;
        final Map<String, Want> exes = new HashMap<>();
        Release(String store, String build, String revision) { this.store = store; this.name = store + " build " + build; this.revision = revision; }
    }

    static final class Result {
        /** Can be started. An archive changed by mods still can: note then says so. */
        final boolean ok;
        /** "Steam" or "GOG", when known. */
        final String store;
        /** What is wrong, for the start screen; empty when nothing is. */
        final String note;
        Result(boolean ok, String store, String note) { this.ok = ok; this.store = store; this.note = note; }
    }

    private static final String[] LIBS = { "msvcr110.dll", "msvcp110.dll", "fmodex.dll", "fmod_event.dll", "iggy_w32.dll" };
    private static final int BLOCK = 65536, SAMPLES = 64;

    private final Map<String, Release> releases = new LinkedHashMap<>();
    private final Map<String, Want> files = new LinkedHashMap<>();   /* of the revision this app is built from */
    private String built = "", id = "";

    GameFiles(InputStream list) throws IOException {
        MessageDigest all = sha();
        try (BufferedReader r = new BufferedReader(new InputStreamReader(list, StandardCharsets.UTF_8))) {
            for (String l; (l = r.readLine()) != null; ) {
                all.update(l.getBytes(StandardCharsets.UTF_8));
                String[] f = l.split("\t", -1);
                switch (f[0]) {
                    case "built": built = f[1]; break;
                    case "release": releases.put(f[1], new Release(f[2], f[3], f[4])); break;
                    case "exe": releases.get(f[1]).exes.put(f[2], new Want(Long.parseLong(f[3]), f[4], Integer.parseInt(f[5]), "")); break;
                    case "file":
                        if (f[1].equals(built)) files.put(f[2], new Want(Long.parseLong(f[3]), f[4], Integer.parseInt(f[5]), f[6]));
                        break;
                    default: break;
                }
            }
        }
        id = hex(all.digest()).substring(0, 16);
    }

    private static MessageDigest sha() {
        try { return MessageDigest.getInstance("SHA-256"); } catch (NoSuchAlgorithmException e) { throw new IllegalStateException(e); }
    }

    private static String hex(byte[] b) {
        StringBuilder s = new StringBuilder();
        for (byte x : b) s.append(Character.forDigit((x >> 4) & 15, 16)).append(Character.forDigit(x & 15, 16));
        return s.toString();
    }

    private static boolean blank(byte[] b, int from, int to) {
        for (int i = from; i < to; i++) if (b[i] != 0) return false;
        return true;
    }

    /** Changes whenever the files do, without reading them (a few file times and sizes): a copy
     *  that passed is not hashed again while it stays the same. */
    String stamp(File dir, String exe, String data, String magic) {
        StringBuilder s = new StringBuilder(id);
        List<String> names = new ArrayList<>(List.of(LIBS));
        names.add(exe);
        names.add(data);
        for (String n : names) {
            File f = new File(dir, n);
            s.append(' ').append(BigFile.length(f)).append(':').append(BigFile.modified(f));
        }
        File m = new File(dir, magic);
        String[] in = m.list();
        return s.append(' ').append(in == null ? 0 : in.length).append(':').append(m.lastModified()).toString();
    }

    /** The whole check: some hundred MB to read, so off the screen's thread. */
    Result check(File dir, String exe, String data, String magic) {
        List<String> missing = new ArrayList<>(), incomplete = new ArrayList<>(), changed = new ArrayList<>();
        List<String> need = new ArrayList<>(List.of(LIBS));
        need.add(data);
        for (String n : files.keySet()) if (n.startsWith(magic + "/")) need.add(n);
        if (!new File(dir, exe).isFile()) missing.add(exe);
        if (BigFile.picked(new File(dir, data)) && !BigFile.there(new File(dir, data)) && new File(dir, exe).isFile())
            return new Result(false, "", "plays from a folder that is not there now. Connect the SD card or drive and tap the game, or choose the folder again if it was moved.");
        for (String n : need) if (!BigFile.there(new File(dir, n))) missing.add(n);
        if (!missing.isEmpty()) return new Result(false, "", "is missing " + names(missing, magic));

        String store = "";
        try {
            byte[] b = read(new File(dir, exe));
            String h = hex(sha().digest(b));
            Release is = null;
            boolean cut = false;
            for (Release r : releases.values()) {
                Want w = r.exes.get(exe);
                if (w == null) continue;
                if (w.sha.equals(h)) is = r;
                cut |= b.length == w.size && blanks(b) > w.blank;
            }
            if (is != null && !is.revision.equals(built))
                return new Result(false, is.store, "is " + is.name + ", but this app was made from another version of the game. Build the app again from this copy.");
            if (is == null && (cut || cutShort(b))) incomplete.add(exe);
            else if (is == null) {
                StringBuilder s = new StringBuilder("has an " + exe + " that has been changed or is a version this app does not support. Supported: ");
                String sep = "";
                for (Release r : releases.values()) if (r.revision.equals(built)) { s.append(sep).append(r.name); sep = ", "; }
                return new Result(false, "", s.append('.').toString());
            } else store = is.store;

            boolean mods = false;
            for (String n : need) {
                Want w = files.get(n);
                File f = new File(dir, n);
                if (w == null) continue;
                if (!w.header.isEmpty()) {
                    long size = BigFile.length(f);
                    if (size < w.size || sampleBlanks(f) > w.blank) incomplete.add(n);
                    else if (size != w.size || !w.header.equals(header(f))) mods = true;
                    continue;
                }
                byte[] d = read(f);
                if (w.sha.equals(hex(sha().digest(d)))) continue;
                (d.length < w.size || blanks(d) > w.blank ? incomplete : changed).add(n);
            }
            if (!incomplete.isEmpty()) return new Result(false, store, "has files that were not copied completely: " + names(incomplete, magic));
            if (!changed.isEmpty()) return new Result(false, store, "has files changed from the original: " + names(changed, magic));
            return new Result(true, store, mods ? "has a changed " + data + " (mods?). It can be played, but problems may come from the change." : "");
        } catch (IOException e) {
            return new Result(false, store, "could not be read: " + e.getMessage());
        }
    }

    /** At most four names; the spell files counted, not named. */
    private static String names(List<String> l, String magic) {
        List<String> out = new ArrayList<>();
        int spells = 0, more = 0;
        for (String n : l) {
            if (n.startsWith(magic + "/")) spells++;
            else if (out.size() < 4) out.add(n);
            else more++;
        }
        if (more > 0) out.add(more + " more");
        if (spells > 0) out.add(spells + (spells == 1 ? " file" : " files") + " in " + magic);
        return String.join(", ", out);
    }

    private static byte[] read(File f) throws IOException {
        try (RandomAccessFile r = new RandomAccessFile(f, "r")) {
            byte[] b = new byte[(int) Math.min(r.length(), 64 << 20)];   /* the exes and DLLs are 12 MB at most */
            r.readFully(b);
            return b;
        }
    }

    private static int le(byte[] b, int at, int n) {
        int v = 0;
        for (int i = 0; i < n; i++) v |= (b[at + i] & 255) << (8 * i);
        return v;
    }

    /** An exe that ends before its own section table says it does, whatever version it is. */
    private static boolean cutShort(byte[] b) {
        if (b.length < 0x40) return true;
        if (b[0] != 'M' || b[1] != 'Z') return false;
        int pe = le(b, 0x3C, 4);
        if (pe < 0x40 || pe > b.length - 24) return pe >= 0x40 && pe < 0x1000;
        int table = pe + 24 + le(b, pe + 20, 2);
        for (int i = 0, n = le(b, pe + 6, 2); i < n; i++) {
            int s = table + 40 * i;
            if (s + 40 > b.length || (long) le(b, s + 16, 4) + le(b, s + 20, 4) > b.length) return true;
        }
        return false;
    }

    private static int blanks(byte[] b) {
        int n = 0;
        for (int i = 0; i < b.length; i += BLOCK) if (blank(b, i, Math.min(b.length, i + BLOCK))) n++;
        return n;
    }

    private static int sampleBlanks(File f) throws IOException {
        int n = 0;
        byte[] b = new byte[BLOCK];
        try (BigFile r = new BigFile(f)) {
            long size = r.length();
            if (size < BLOCK) return SAMPLES;
            for (int i = 0; i < SAMPLES; i++) {
                r.seek((size - BLOCK) * i / (SAMPLES - 1));
                r.readFully(b);
                if (blank(b, 0, BLOCK)) n++;
            }
        }
        return n;
    }

    /** SHA-256 of an archive's header, which lists every file inside with an MD5 each. */
    private static String header(File f) throws IOException {
        try (BigFile r = new BigFile(f)) {
            byte[] h = new byte[8];
            r.readFully(h);
            if (h[0] != 'S' || h[1] != 'R' || h[2] != 'Y' || h[3] != 'K') return "";
            long n = (h[4] & 255L) | (h[5] & 255L) << 8 | (h[6] & 255L) << 16 | (h[7] & 255L) << 24;
            MessageDigest d = sha();
            byte[] b = new byte[1 << 20];
            r.seek(0);
            for (long left = Math.min(Math.max(n, 8), Math.min(r.length(), 1 << 28)); left > 0; ) {
                int k = r.read(b, 0, (int) Math.min(b.length, left));
                if (k <= 0) break;
                d.update(b, 0, k);
                left -= k;
            }
            return hex(d.digest());
        }
    }
}
