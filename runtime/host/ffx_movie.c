/* ffx_movie.c - the movies' VP8 video decoded natively.
 *
 * The games' movies are WebM: VP8 video and Vorbis sound, which FFX.exe and FFX-2.exe decode
 * with their own copies of libvpx 1.4.0 and libvorbis. Lifted, libvpx's SIMD-tuned decoder
 * ran a 1080p movie at 8 frames a second on the Thor (one thread, 85% of the game's time), and
 * the movie's sound, which waits on the same player, went silent. So libvpx's VP8 interface
 * (vpx_codec_iface_t, found by its name string in the exe) is pointed at host functions that
 * decode with a native libvpx (third_party/libvpx, built by tools/build_vpx.sh): the game's own
 * player, its WebM parsing, timing, subtitles and sound are untouched; only the frames come
 * from here, in the guest vpx_image_t layout the exe's get_frame fills (FFX.exe 0x409AE0).
 *
 * libvpx 1.4.0, 32-bit:
 *   vpx_codec_ctx_t: name, iface, err, err_detail, init_flags, config, priv (+0x18)
 *   vpx_codec_iface_t: name, abi, caps, init, destroy, ctrl_maps, dec { peek_si, get_si,
 *     decode, get_frame, set_fb_fn }, ...                      (+0x0C init ... +0x24 get_frame)
 *   vpx_image_t: fmt, cs, w, h, bit_depth, d_w, d_h, x_chroma_shift, y_chroma_shift,
 *     planes[4] (+0x24), stride[4] (+0x34), bps, user_priv, img_data, img_data_owner,
 *     self_allocd, fb_priv                                     (0x5C bytes)
 * The iface's functions are cdecl. FFX_NATIVE_MOVIE=0 leaves the lifted decoder in place. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "win32hle.h"
#include "vpx/vpx_decoder.h"
#include "vpx/vp8dx.h"

#define PRIV_SIZE  0x400u                /* the exe's alg_priv is 0x1E0; get_si/ctrl read in it */
#define IMG_AT     0x200u                /* our vpx_image_t, inside the priv block */
#define MAX_DEC    8

typedef struct {
    uint32_t priv;                       /* the guest alg_priv this decoder stands for; 0: free */
    vpx_codec_ctx_t ctx;
    uint8_t *buf;                        /* guest memory, the frame the game reads */
    uint32_t buf_size;
    int frames;
} decoder;
static decoder g_dec[MAX_DEC];

static decoder *dec_of(uint32_t priv) {
    for (int i = 0; i < MAX_DEC; i++) if (g_dec[i].priv && g_dec[i].priv == priv) return &g_dec[i];
    return NULL;
}

/* init(ctx, mr_cfg): the priv block the exe's vpx_codec_* wrappers pass back to us */
static void m_init(void) {
    uint32_t ctx = A32(0);
    if (MEM32(ctx + 0x18)) RET(0, 0);
    decoder *d = NULL;
    for (int i = 0; i < MAX_DEC && !d; i++) if (!g_dec[i].priv) d = &g_dec[i];
    if (!d) { fprintf(stderr, "[movie] more than %d decoders\n", MAX_DEC); RET(1, 0); }   /* VPX_CODEC_ERROR */
    vpx_codec_dec_cfg_t cfg = { 4, 0, 0 };                    /* threads, w, h */
    if (vpx_codec_dec_init(&d->ctx, vpx_codec_vp8_dx(), &cfg, 0)) {
        fprintf(stderr, "[movie] native VP8 decoder: %s\n", vpx_codec_error(&d->ctx));
        RET(2, 0);                                            /* VPX_CODEC_MEM_ERROR */
    }
    uint8_t *p = (uint8_t *)hle_alloc(PRIV_SIZE);
    d->priv = hle_va(p), d->buf = NULL, d->buf_size = 0, d->frames = 0;
    MEM32(d->priv + 4) = MEM32(ctx + 0x10);                   /* priv->init_flags, as vp8_init */
    MEM32(ctx + 0x18) = d->priv;
    fprintf(stderr, "[movie] native VP8 decoder %d (libvpx %s)\n", (int)(d - g_dec), vpx_codec_version_str());
    RET(0, 0);
}

/* destroy(alg_priv) */
static void m_destroy(void) {
    decoder *d = dec_of(A32(0));
    if (d) {
        vpx_codec_destroy(&d->ctx);
        if (d->buf) hle_free(d->buf);
        hle_free(hle_ptr(d->priv));
        fprintf(stderr, "[movie] decoder %d done, %d frames\n", (int)(d - g_dec), d->frames);
        memset(d, 0, sizeof *d);
    }
    RET(0, 0);
}

/* decode(alg_priv, data, size, user_priv, deadline). The decoding runs with the machine given
 * up, so the game's other threads go on meanwhile: the input is this player's own buffer. */
static void m_decode(void) {
    decoder *d = dec_of(A32(0));
    if (!d) RET(8, 0);                                        /* VPX_CODEC_INVALID_PARAM */
    const uint8_t *data = A32(1) ? (const uint8_t *)hle_ptr(A32(1)) : NULL;
    uint32_t size = A32(2);
    hle_block_begin();
    vpx_codec_err_t e = vpx_codec_decode(&d->ctx, data, size, NULL, 0);
    hle_block_end();
    if (e) fprintf(stderr, "[movie] decode: %s\n", vpx_codec_error(&d->ctx));
    RET(e, 0);
}

/* get_frame(alg_priv, &iter): the frame just decoded, once (*iter set), in guest memory */
static void m_get_frame(void) {
    decoder *d = dec_of(A32(0));
    uint32_t iter = A32(1);
    if (!d || !iter || MEM32(iter)) RET(0, 0);
    vpx_codec_iter_t it = NULL;
    vpx_image_t *im = vpx_codec_get_frame(&d->ctx, &it);
    if (!im) RET(0, 0);
    uint32_t w = im->d_w, h = im->d_h, cw = (w + 1) >> 1, ch = (h + 1) >> 1;
    uint32_t ys = (w + 31) & ~31u, cs = (cw + 15) & ~15u;
    uint32_t need = ys * h + 2 * cs * ch;
    if (need > d->buf_size) {
        if (d->buf) hle_free(d->buf);
        d->buf = (uint8_t *)hle_alloc(need), d->buf_size = need;
    }
    uint8_t *y = d->buf, *u = y + ys * h, *v = u + cs * ch;
    for (uint32_t r = 0; r < h; r++) memcpy(y + r * ys, im->planes[0] + (size_t)r * im->stride[0], w);
    for (uint32_t r = 0; r < ch; r++) {
        memcpy(u + r * cs, im->planes[1] + (size_t)r * im->stride[1], cw);
        memcpy(v + r * cs, im->planes[2] + (size_t)r * im->stride[2], cw);
    }
    uint32_t g = d->priv + IMG_AT;
    memset(hle_ptr(g), 0, 0x5C);
    MEM32(g + 0x00) = 0x102;                                  /* VPX_IMG_FMT_I420 */
    MEM32(g + 0x08) = ys, MEM32(g + 0x0C) = (h + 15) & ~15u;  /* w, h */
    MEM32(g + 0x10) = 8;                                      /* bit_depth */
    MEM32(g + 0x14) = w, MEM32(g + 0x18) = h;                 /* d_w, d_h */
    MEM32(g + 0x1C) = 1, MEM32(g + 0x20) = 1;                 /* chroma shifts */
    MEM32(g + 0x24) = hle_va(y), MEM32(g + 0x28) = hle_va(u), MEM32(g + 0x2C) = hle_va(v);
    MEM32(g + 0x34) = ys, MEM32(g + 0x38) = cs, MEM32(g + 0x3C) = cs;
    MEM32(g + 0x44) = 12;                                     /* bps */
    MEM32(g + 0x4C) = hle_va(y);                              /* img_data */
    MEM32(iter) = g;
    d->frames++;
    RET(g, 0);
}

static void g_iface_set(uint32_t at);
static const win32hle_shim g_movie[] = {
    { "ffx_movie::vp8_init",      m_init },
    { "ffx_movie::vp8_destroy",   m_destroy },
    { "ffx_movie::vp8_decode",    m_decode },
    { "ffx_movie::vp8_get_frame", m_get_frame },
    { 0, 0 }
};

/* After the exe is mapped: its VP8 interface is the 32-bit word pointing at the decoder's name
 * string (in both games' .rdata); its init, destroy, decode and get_frame become ours. */
void ffx_movie_patch(uint32_t base, uint32_t span) {
    const char *e = getenv("FFX_NATIVE_MOVIE");
    if (e && *e == '0') return;
    static const char name[] = "WebM Project VP8 Decoder v";
    const uint8_t *img = (const uint8_t *)hle_ptr(base);
    uint32_t str = 0, iface = 0;
    for (uint32_t i = 0; i + sizeof name < span && !str; i++)
        if (img[i] == 'W' && !memcmp(img + i, name, sizeof name - 1)) str = base + i;
    for (uint32_t i = 0; str && i + 4 <= span && !iface; i += 4)
        if (MEM32(base + i) == str && MEM32(base + i + 4) == 5) iface = base + i;   /* abi 5: 1.4.0 */
    if (!iface) { fprintf(stderr, "[movie] no VP8 decoder interface found: movies stay lifted\n"); return; }
    win32hle_register(g_movie);
    MEM32(iface + 0x0C) = hle_resolve("ffx_movie::vp8_init");
    MEM32(iface + 0x10) = hle_resolve("ffx_movie::vp8_destroy");
    MEM32(iface + 0x20) = hle_resolve("ffx_movie::vp8_decode");
    MEM32(iface + 0x24) = hle_resolve("ffx_movie::vp8_get_frame");
    fprintf(stderr, "[movie] VP8 decoder interface at %08X: decoded natively (init %08X)\n", iface, MEM32(iface + 0x0C));
    g_iface_set(iface);
}

/* FFX_MOVIE_WATCH=1: every 300 presents, whether the interface still points at us (a debugging aid) */
static uint32_t g_iface;
void ffx_movie_watch(void) {
    static int on = -1, n;
    if (on < 0) on = getenv("FFX_MOVIE_WATCH") != NULL;
    if (!on || !g_iface || ++n % 300) return;
    fprintf(stderr, "[movie] watch: init %08X decode %08X get_frame %08X\n",
            MEM32(g_iface + 0x0C), MEM32(g_iface + 0x20), MEM32(g_iface + 0x24));
}
static void g_iface_set(uint32_t at) { g_iface = at; }
