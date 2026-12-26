package com.ffxthor.game;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.PorterDuff;
import android.graphics.PorterDuffColorFilter;
import android.graphics.Rect;
import android.graphics.RectF;
import android.util.Log;

import java.io.File;
import java.io.RandomAccessFile;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.zip.Inflater;

/**
 * FFX's menu font, read from the player's own game files when the panel opens (nothing of the
 * game's is in the app): two DXT5 sheets, menu_us/base_ftc font_0_0 and font_0_1, and the advance
 * of each glyph from uspc/menu/base.ftc, both in data/FFX_Data.vbf.
 *
 * The sheets are 512 x 1024, stored bottom-up; a glyph's cell is 56 x 79 (9 a row), its baseline
 * 64 down. Glyph i (the game's text code 0x30 + i) is on sheet i % 2, cell i / 2. The sheets'
 * colour holds the menu's soft top-to-bottom shading; text is that, tinted.
 */
final class GameFont {
    private static final String VBF = "data/FFX_Data.vbf",
            SHEET = "ffx_data/gamedata/ps3data/menu_us/base_ftc/d3d11/font_0_%d.dds.phyre",
            WIDTHS = "ffx_ps2/ffx/master/uspc/menu/base.ftc";
    private static final int SW = 512, SH = 1024, CW = 56, CH = 79, BASE = 64, CAP = 48;

    private static volatile GameFont loaded;
    private static boolean started;

    private final Bitmap[] sheets;
    private final byte[] advance;
    private final Paint paint = new Paint(Paint.FILTER_BITMAP_FLAG | Paint.ANTI_ALIAS_FLAG);
    private final Rect src = new Rect();
    private final RectF dst = new RectF();

    private GameFont(Bitmap[] sheets, byte[] advance) { this.sheets = sheets; this.advance = advance; }

    /** The font once it has loaded, or null (still loading, or the files are not there). */
    static GameFont get(Context c) {
        synchronized (GameFont.class) {
            if (!started) {
                started = true;
                File vbf = new File(Games.folder(c), VBF);
                Thread t = new Thread(() -> {
                    try { loaded = load(vbf); }
                    catch (Throwable e) { Log.w("ffx", "menu font not loaded from " + vbf, e); }
                }, "ffx-font");
                t.setPriority(Thread.MIN_PRIORITY);
                t.start();
            }
        }
        return loaded;
    }

    // ------------------------------------------------------------------ text

    /** The glyph for a character, or -1 (not in the game's font: drawn with the fallback). */
    private static int glyph(char ch) {
        if (ch >= '0' && ch <= '9') return ch - '0';
        if (ch >= ' ' && ch <= '/') return 10 + ch - ' ';
        if (ch >= ':' && ch <= '?') return 26 + ch - ':';
        if (ch >= 'A' && ch <= 'Z') return 32 + ch - 'A';
        if (ch >= '[' && ch <= '`') return 58 + ch - '[';
        if (ch >= 'a' && ch <= 'z') return 64 + ch - 'a';
        if (ch == '{') return 90;
        if (ch == '}') return 92;
        if (ch == '\u00D7') return 182;
        if (ch == '\u00BD') return 180;
        return -1;
    }

    private float scale(float size) { return size * 0.711f / CAP; }   /* cap height as a Roboto of this size */

    /** For screens with much small text: the letters a little apart and in one flat colour,
     *  without the game's shading, which darkens the lower half of small letters. */
    boolean clear;
    private float track(float size) { return clear ? size * 0.06f : 0; }

    /** The width of s at this size; characters not in the font measured with the fallback. */
    float measure(String s, float size, Paint fallback) {
        float k = scale(size), w = s.length() * track(size);
        for (int i = 0; i < s.length(); i++) {
            int g = glyph(s.charAt(i));
            if (g >= 0 && g < advance.length) w += (advance[g] & 0xff) * k;
            else { fallback.setTextSize(size); w += fallback.measureText(s, i, i + 1); }
        }
        return w;
    }

    /** Draws s with its baseline at y, aligned as given; a soft dark shadow under it if asked. */
    void draw(Canvas c, String s, float x, float y, float size, int color, Paint.Align align, boolean shadow, Paint fallback) {
        float w = measure(s, size, fallback);
        if (align == Paint.Align.RIGHT) x -= w;
        else if (align == Paint.Align.CENTER) x -= w / 2;
        if (shadow) {
            float o = Math.max(1f, size * 0.07f);
            run(c, s, x + o * 0.5f, y + o, size, Color.argb(Color.alpha(color) * 3 / 4, 0, 0, 10), PorterDuff.Mode.SRC_IN, fallback);
        }
        run(c, s, x, y, size, color, clear ? PorterDuff.Mode.SRC_IN : PorterDuff.Mode.MULTIPLY, fallback);
    }

    private void run(Canvas c, String s, float x, float y, float size, int color, PorterDuff.Mode mode, Paint fallback) {
        float k = scale(size), gap = track(size);
        paint.setColorFilter(new PorterDuffColorFilter(mode == PorterDuff.Mode.MULTIPLY ? (color | 0xff000000) : color, mode));
        paint.setAlpha(mode == PorterDuff.Mode.MULTIPLY ? Color.alpha(color) : 255);
        Paint.Align fa = fallback.getTextAlign();
        fallback.setTextAlign(Paint.Align.LEFT);
        for (int i = 0; i < s.length(); i++) {
            char ch = s.charAt(i);
            int g = glyph(ch);
            if (g < 0 || g >= advance.length) {
                fallback.setTextSize(size);
                int keep = fallback.getColor();
                fallback.setColor(color);
                c.drawText(s, i, i + 1, x, y, fallback);
                fallback.setColor(keep);
                x += fallback.measureText(s, i, i + 1) + gap;
                continue;
            }
            if (ch != ' ') {
                int cell = g / 2, col = cell % 9, row = cell / 9;
                src.set(col * CW, row * CH, col * CW + CW - 2, row * CH + CH - 1);   /* not the next cell's edge */
                dst.set(x, y - BASE * k, x + CW * k, y + (CH - BASE) * k);
                c.drawBitmap(sheets[g % 2], src, dst, paint);
            }
            x += (advance[g] & 0xff) * k + gap;
        }
        fallback.setTextAlign(fa);
    }

    // ------------------------------------------------------------------ loading

    private static GameFont load(File vbf) throws Exception {
        try (RandomAccessFile f = new RandomAccessFile(vbf, "r")) {
            Archive a = new Archive(f);
            byte[] ftc = a.read(WIDTHS);
            if (ftc.length < 0x40 || ftc[0] != 'F' || ftc[1] != 'T' || ftc[2] != 'C' || ftc[3] != 'X') throw new IllegalStateException("base.ftc");
            int n = (ftc[0x10] & 0xff) | (ftc[0x11] & 0xff) << 8;
            byte[] adv = new byte[Math.min(n, ftc.length - 0x40)];
            System.arraycopy(ftc, 0x40, adv, 0, adv.length);
            Bitmap[] sheets = new Bitmap[2];
            for (int s = 0; s < 2; s++) {
                byte[] p = a.read(String.format(SHEET, s));
                int size = SW * SH;   /* DXT5: a byte a pixel; the image is the file's end */
                if (p.length < size) throw new IllegalStateException("font sheet " + s);
                sheets[s] = dxt5(p, p.length - size, SW, SH);
            }
            return new GameFont(sheets, adv);
        }
    }

    /** DXT5 to a bitmap, turned the right way up (the game's textures are stored bottom-up). */
    static Bitmap dxt5(byte[] d, int off, int SW, int SH) { return dxt5(d, off, SW, SH, true); }

    /** DXT5 to a bitmap; flip: stored bottom-up, as the game's textures are. */
    static Bitmap dxt5(byte[] d, int off, int SW, int SH, boolean flip) {
        int[] px = new int[SW * SH];
        int[] alpha = new int[8], col = new int[4];
        int bw = SW / 4;
        for (int b = 0; b < bw * (SH / 4); b++) {
            int o = off + b * 16, bx = (b % bw) * 4, by = (b / bw) * 4;
            int a0 = d[o] & 0xff, a1 = d[o + 1] & 0xff;
            alpha[0] = a0; alpha[1] = a1;
            if (a0 > a1) for (int i = 0; i < 6; i++) alpha[2 + i] = ((6 - i) * a0 + (i + 1) * a1) / 7;
            else { for (int i = 0; i < 4; i++) alpha[2 + i] = ((4 - i) * a0 + (i + 1) * a1) / 5; alpha[6] = 0; alpha[7] = 255; }
            long abits = 0;
            for (int i = 0; i < 6; i++) abits |= (long) (d[o + 2 + i] & 0xff) << (8 * i);
            int c0 = (d[o + 8] & 0xff) | (d[o + 9] & 0xff) << 8, c1 = (d[o + 10] & 0xff) | (d[o + 11] & 0xff) << 8;
            int r0 = (c0 >> 11) * 255 / 31, g0 = ((c0 >> 5) & 63) * 255 / 63, b0 = (c0 & 31) * 255 / 31;
            int r1 = (c1 >> 11) * 255 / 31, g1 = ((c1 >> 5) & 63) * 255 / 63, b1 = (c1 & 31) * 255 / 31;
            col[0] = Color.rgb(r0, g0, b0); col[1] = Color.rgb(r1, g1, b1);
            col[2] = Color.rgb((2 * r0 + r1) / 3, (2 * g0 + g1) / 3, (2 * b0 + b1) / 3);
            col[3] = Color.rgb((r0 + 2 * r1) / 3, (g0 + 2 * g1) / 3, (b0 + 2 * b1) / 3);
            int cbits = (d[o + 12] & 0xff) | (d[o + 13] & 0xff) << 8 | (d[o + 14] & 0xff) << 16 | (d[o + 15] & 0xff) << 24;
            for (int p = 0; p < 16; p++) {
                int x = bx + (p & 3), y = flip ? SH - 1 - (by + (p >> 2)) : by + (p >> 2);
                int a = alpha[(int) (abits >> (3 * p)) & 7];
                px[y * SW + x] = (a << 24) | (col[(cbits >>> (2 * p)) & 3] & 0xffffff);
            }
        }
        return Bitmap.createBitmap(px, SW, SH, Bitmap.Config.ARGB_8888);
    }

    /** 32-bit BGRA to a bitmap, turned the right way up. */
    static Bitmap bgra(byte[] d, int off, int w, int h) {
        int[] px = new int[w * h];
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                int o = off + ((h - 1 - y) * w + x) * 4;
                px[y * w + x] = (d[o + 3] & 0xff) << 24 | (d[o + 2] & 0xff) << 16 | (d[o + 1] & 0xff) << 8 | (d[o] & 0xff);
            }
        return Bitmap.createBitmap(px, w, h, Bitmap.Config.ARGB_8888);
    }

    /** The game's SRYK archive: 'SRYK', header length, file count, an MD5 a file, a 32-byte
     *  entry a file (first block, -, size, data offset, name offset), the names, then a u16 a
     *  64 KiB block (its stored size; 0 = 65536; stored smaller = zlib). */
    static final class Archive {
        private final RandomAccessFile f;
        private final ByteBuffer head;
        private final int n, entries, names, blocks, headLen;

        Archive(RandomAccessFile f) throws Exception {
            this.f = f;
            byte[] h16 = new byte[16];
            f.readFully(h16);
            ByteBuffer h = ByteBuffer.wrap(h16).order(ByteOrder.LITTLE_ENDIAN);
            if (h.getInt(0) != 0x4B595253) throw new IllegalStateException("not an SRYK archive");
            headLen = h.getInt(4);
            n = (int) h.getLong(8);
            byte[] all = new byte[headLen];
            f.seek(0);
            f.readFully(all);
            head = ByteBuffer.wrap(all).order(ByteOrder.LITTLE_ENDIAN);
            entries = 16 + 16 * n;
            names = entries + 32 * n + 4;
            blocks = entries + 32 * n + head.getInt(entries + 32 * n);
        }

        byte[] read(String name) throws Exception {
            byte[] want = name.getBytes(StandardCharsets.US_ASCII);
            for (int i = 0; i < n; i++) {
                int e = entries + 32 * i, at = names + (int) head.getLong(e + 24);
                boolean same = at + want.length < blocks && head.get(at + want.length) == 0;
                for (int k = 0; same && k < want.length; k++) same = head.get(at + k) == want[k];
                if (!same) continue;
                int block = head.getInt(e);
                int size = (int) head.getLong(e + 8);
                long off = head.getLong(e + 16);
                byte[] out = new byte[size];
                f.seek(off);
                int got = 0;
                Inflater inf = new Inflater();
                try {
                    while (got < size) {
                        int part = Math.min(65536, size - got);
                        int stored = head.getShort(blocks + 2 * block) & 0xffff;
                        if (stored == 0) stored = 65536;
                        byte[] raw = new byte[stored];
                        f.readFully(raw);
                        if (stored < part) {
                            inf.reset();
                            inf.setInput(raw);
                            int k = 0;
                            while (k < part && !inf.finished()) k += inf.inflate(out, got + k, part - k);
                        } else System.arraycopy(raw, 0, out, got, part);
                        got += part;
                        block++;
                    }
                } finally { inf.end(); }
                return out;
            }
            throw new IllegalStateException("not in the archive: " + name);
        }
    }
}
