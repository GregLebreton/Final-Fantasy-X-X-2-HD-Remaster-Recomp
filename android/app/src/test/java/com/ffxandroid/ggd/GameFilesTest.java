package com.ffxandroid.ggd;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Arrays;
import java.util.List;
import java.util.stream.Collectors;
import java.util.stream.Stream;

/** The app's file check on real copies and on broken ones made of links to them (never written to).
 *  tools/app_files_test.sh runs it on the PC. Arguments: releases.txt, a scratch folder on the
 *  copies' drive, the Steam folder, the GOG folder. */
public class GameFilesTest {
    private static final String EXE = "FFX.exe", DATA = "data/FFX_Data.vbf", MAGIC = "magicFiles/FFX";
    private static GameFiles files;
    private static Path at;
    private static int failed;

    private static void link(Path from, Path to) throws IOException {
        Files.createDirectories(to.getParent());
        Files.createLink(to, from);
    }

    private static void expect(String what, boolean ok, String store, String... words) {
        GameFiles.Result r = files.check(at.toFile(), EXE, DATA, MAGIC);
        boolean good = r.ok == ok && r.store.equals(store) && (words.length > 0 || r.note.isEmpty());
        for (String w : words) good &= r.note.contains(w);
        System.out.println((good ? "ok      " : "FAILED  ") + what + ": " + (r.ok ? "good" : "refused") + " [" + r.store + "] " + r.note);
        if (!good) failed++;
    }

    /** Puts new contents in place of a link, checks, then puts the link back. */
    private static void with(Path real, String name, byte[] now, String what, boolean ok, String store, String... words) throws IOException {
        Path p = at.resolve(name);
        Files.delete(p);
        if (now != null) Files.write(p, now);
        expect(what, ok, store, words);
        Files.deleteIfExists(p);
        Files.createLink(p, real.resolve(name));
    }

    public static void main(String[] a) throws IOException {
        files = new GameFiles(new FileInputStream(a[0]));
        for (String name : List.of("Steam", "GOG")) {
            Path real = Path.of(a[name.equals("Steam") ? 2 : 3]);
            at = Path.of(a[1], name);
            link(real.resolve(EXE), at.resolve(EXE));
            link(real.resolve(DATA), at.resolve(DATA));
            for (String l : List.of("msvcr110.dll", "msvcp110.dll", "fmodex.dll", "fmod_event.dll", "iggy_w32.dll")) link(real.resolve(l), at.resolve(l));
            List<Path> spells;
            try (Stream<Path> s = Files.list(real.resolve(MAGIC))) { spells = s.collect(Collectors.toList()); }
            for (Path p : spells) link(p, at.resolve(MAGIC).resolve(p.getFileName().toString()));

            long t = System.nanoTime();
            expect("the real files", true, name);
            System.out.println("        " + (System.nanoTime() - t) / 1000000 + " ms");
            String stamp = files.stamp(at.toFile(), EXE, DATA, MAGIC);
            byte[] exe = Files.readAllBytes(real.resolve(EXE)), lib = Files.readAllBytes(real.resolve("fmodex.dll"));
            String spell = MAGIC + "/" + spells.get(3).getFileName();
            with(real, "iggy_w32.dll", null, "a library missing", false, "", "is missing iggy_w32.dll");
            with(real, spell, null, "a spell file missing", false, "", "is missing 1 file in " + MAGIC);
            with(real, EXE, null, "the exe missing", false, "", "is missing FFX.exe");
            with(real, EXE, new byte[exe.length], "a blank exe", false, "", "not copied completely", EXE);
            byte[] c = exe.clone();
            Arrays.fill(c, c.length / 2, c.length, (byte) 0);
            with(real, EXE, c, "a half-written exe", false, "", "not copied completely", EXE);
            with(real, EXE, Arrays.copyOf(exe, 5000000), "a cut-short exe", false, "", "not copied completely", EXE);
            c = exe.clone();
            c[0x5000] ^= 1;
            with(real, EXE, c, "a changed exe", false, "", "changed or is a version", "Steam build", "GOG build");
            c = lib.clone();
            c[c.length - 1] ^= 1;
            with(real, "fmodex.dll", c, "a changed library", false, name, "changed from the original", "fmodex.dll");
            with(real, "fmodex.dll", Arrays.copyOf(lib, lib.length / 2), "a cut-short library", false, name, "not copied completely", "fmodex.dll");
            with(real, spell, new byte[(int) Files.size(real.resolve(spell))], "a blank spell file", false, name, "not copied completely", "1 file in " + MAGIC);
            byte[] head = new byte[1 << 20];
            try (FileInputStream in = new FileInputStream(real.resolve(DATA).toFile())) { in.readNBytes(head, 0, head.length); }
            with(real, DATA, head, "a cut-short archive", false, name, "not copied completely", DATA);
            if (stamp.equals(files.stamp(new File(at.toFile(), "nothing"), EXE, DATA, MAGIC))) { System.out.println("FAILED  the stamp does not change"); failed++; }
            expect("the real files again", true, name);
        }
        System.out.println(failed == 0 ? "all passed" : failed + " failed");
        System.exit(failed == 0 ? 0 : 1);
    }
}
