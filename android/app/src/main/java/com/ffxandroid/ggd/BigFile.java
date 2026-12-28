package com.ffxandroid.ggd;

import java.io.Closeable;
import java.io.EOFException;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.channels.FileChannel;

/** A game's archive, read at any place in it: in the game folder, or in the folder the player picked
 *  (Picked), where it has no path of its own. Plain Java, as GameFiles is. */
final class BigFile implements Closeable {
    /** Where an archive is when it is not in the game folder; asked by the path it would have there. */
    interface Place {
        /** This file is to be read from a picked folder. */
        boolean has(File f);
        /** Its size, or -1: not there now. */
        long length(File f);
        long modified(File f);
        FileInputStream open(File f) throws IOException;
    }
    static volatile Place place;

    private static Place of(File f) { Place p = place; return p != null && p.has(f) ? p : null; }

    static boolean picked(File f) { return of(f) != null; }
    static boolean there(File f) { Place p = of(f); return p != null ? p.length(f) >= 0 : f.isFile(); }
    static long length(File f) { Place p = of(f); return p != null ? Math.max(0, p.length(f)) : f.length(); }
    static long modified(File f) { Place p = of(f); return p != null ? p.modified(f) : f.lastModified(); }

    private final FileInputStream in;
    private final FileChannel ch;

    BigFile(File f) throws IOException {
        Place p = of(f);
        in = p != null ? p.open(f) : new FileInputStream(f);
        ch = in.getChannel();
    }

    long length() throws IOException { return ch.size(); }
    void seek(long at) throws IOException { ch.position(at); }
    int read(byte[] b, int off, int n) throws IOException { return ch.read(ByteBuffer.wrap(b, off, n)); }
    void readFully(byte[] b) throws IOException {
        ByteBuffer to = ByteBuffer.wrap(b);
        while (to.hasRemaining()) if (ch.read(to) < 0) throw new EOFException();
    }
    @Override public void close() throws IOException { in.close(); }
}
