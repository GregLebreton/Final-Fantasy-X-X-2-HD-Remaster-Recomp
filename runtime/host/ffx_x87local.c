/* ffx_x87local.c - the game's hottest float routines with the x87 stack in host registers.
 *
 * Lifted x87 code keeps its stack in a global ring: every push, pop and arithmetic step is a
 * store the compiler must assume any guest memory access may alias, so nothing stays in a
 * register. pcrecomp's RECOMP_X87_LOCAL keeps a function's own pushes in C locals instead; the
 * game is built without it since one Thor battle crash with it on (2026-12-13). This file builds
 * copies of the routines where the game spends its time with it on (tools/x87local.py picks them
 * and writes gen/ffx/x87local.inc, which is game-derived and stays out of the repository).
 * RECOMP_X87_LOCAL hands a function's values back to the ring at every call and return, so the
 * rest of the game sees the stack exactly as from the game's own code.
 *
 * FFX_X87LOCAL=0 runs the game's code. FFX_X87LOCAL=verify checks each call: it runs a copy of
 * the routine and everything it calls with every guest memory access logged (each 16-byte block
 * on first touch, with what it held), keeps what that copy left, puts every touched block, the
 * registers and the x87 stack back, runs the game's own code, and compares the registers, the x87
 * stack and every touched byte. The game's result stands; the first differences are logged.
 */
#define RECOMP_GENERATED_CODE
#ifndef RECOMP_X87_LOCAL
#define RECOMP_X87_LOCAL
#endif
#include "recomp_types.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t va;
    void (*fast)(void);                 /* the copy that runs */
    void (*logged)(void);               /* the same with each access logged, for verify */
    void (**hook)(void (*)(void));
} x87l_fn;

static int g_x87l_mode = -1;            /* 0 the game's code, 1 the copies, 2 both, compared */
static int g_x87l_busy;                 /* a check is running: calls inside it are not checked again */
static void x87l_call(x87l_fn *f, void (*lifted)(void));

/* ---- the access log (verify only) ---------------------------------------------------------- */

#define LOG_MAX 131072                  /* blocks a check may touch (2 MB of them) */
#define LOG_HASH (LOG_MAX * 2)
static uint32_t lg_key[LOG_HASH];       /* block number + 1, valid where lg_gen matches */
static uint32_t lg_gen[LOG_HASH], lg_now = 1;
static uint32_t lg_block[LOG_MAX];
static uint8_t lg_old[LOG_MAX][16], lg_new[LOG_MAX][16];
static int lg_n, lg_full;

#ifdef RECOMP_MEM_BASE
#define X87_HOST(va) ((uintptr_t)(uint32_t)(va) + (uintptr_t)(RECOMP_MEM_BASE))
#else
#define X87_HOST(va) ((uintptr_t)(uint32_t)(va) + g_mem_base)
#endif

static void lg_note(uint32_t b) {
    uint32_t h = (b * 2654435761u) & (LOG_HASH - 1);
    while (lg_gen[h] == lg_now) {
        if (lg_key[h] == b + 1) return;
        h = (h + 1) & (LOG_HASH - 1);
    }
    if (lg_n >= LOG_MAX) { lg_full = 1; return; }
    lg_gen[h] = lg_now, lg_key[h] = b + 1;
    lg_block[lg_n] = b;
    memcpy(lg_old[lg_n++], (void *)X87_HOST(b << 4), 16);
}
/* any access is at most 16 bytes: its first and last byte's blocks cover it */
static inline uintptr_t x87v_touch(uint32_t va) {
    lg_note(va >> 4);
    if (((va + 15) >> 4) != (va >> 4)) lg_note((va + 15) >> 4);
    return X87_HOST(va);
}

#if defined(__has_include) && __has_include("../../gen/ffx/x87local.inc")
#include "../../gen/ffx/x87local.inc"       /* its logged copies' ADDR is x87v_touch */
#define X87L_COUNT ((int)(sizeof x87l_fns / sizeof x87l_fns[0]))
#else
static x87l_fn x87l_fns[1];
static void (*const x87l_hooks[1])(void (*)(void));
#define X87L_COUNT 0
#endif

/* ---- the check -------------------------------------------------------------------------------- */

typedef struct {
    uint32_t r[8];                      /* eax ecx edx ebx esp ebp esi edi */
    uint32_t fk, fa, fb, fcf, cur;      /* the flags a call hands over, the current function */
    double *stp;
    double st[8];
    int64_t sti[8];
} x87l_regs;

static void grab(x87l_regs *s) {
    s->r[0] = g_eax, s->r[1] = g_ecx, s->r[2] = g_edx, s->r[3] = g_ebx, s->r[4] = g_esp, s->r[5] = g_ebp, s->r[6] = g_esi, s->r[7] = g_edi;
    s->fk = g_flag_k, s->fa = g_flag_a, s->fb = g_flag_b, s->fcf = g_flag_cf, s->cur = g_cur_func;
    s->stp = g_stp;
    memcpy(s->st, g_stp, sizeof s->st);
    memcpy(s->sti, g_sti64p, sizeof s->sti);
}
static void put(const x87l_regs *s) {
    g_eax = s->r[0], g_ecx = s->r[1], g_edx = s->r[2], g_ebx = s->r[3], g_esp = s->r[4], g_ebp = s->r[5], g_esi = s->r[6], g_edi = s->r[7];
    g_flag_k = s->fk, g_flag_a = s->fa, g_flag_b = s->fb, g_flag_cf = s->fcf, g_cur_func = s->cur;
    g_sti64p += s->stp - g_stp, g_stp = s->stp;
    memcpy(g_stp, s->st, sizeof s->st);
    memcpy(g_sti64p, s->sti, sizeof s->sti);
}
static int same_regs(const x87l_regs *a, const x87l_regs *b) {
    if (memcmp(a->r, b->r, sizeof a->r) || a->stp != b->stp) return 0;
    for (int i = 0; i < 8; i++)          /* by their bits: a NaN equals itself */
        if (memcmp(&a->st[i], &b->st[i], 8) || a->sti[i] != b->sti[i]) return 0;
    return 1;
}

static void verify(x87l_fn *f, void (*lifted)(void)) {
    static x87l_regs s0, ours, game;
    static unsigned n, diffs, toobig;
    g_x87l_busy = 1;
    /* no other guest thread may run inside a check: a loop's back-edges hand the machine over now
       and then (recomp_yield_hook), and the other thread's work could change what the two runs
       read, or be undone with the touched blocks. All guest threads share one lock, so without
       the hand-over nothing else runs; it is put back after (two runs of one call: microseconds). */
    void (*yield)(void) = recomp_yield_hook;
    recomp_yield_hook = NULL;
    grab(&s0);
    if (++lg_now == 0) memset(lg_gen, 0, sizeof lg_gen), lg_now = 1;
    lg_n = 0, lg_full = 0;
    f->logged();                         /* ours, logged */
    if (lg_full) {                       /* too much to put back: keep what it did (it is what runs) */
        if (toobig++ < 5) fprintf(stderr, "[x87local] sub_%08X touched more than %d blocks: not checked\n", f->va, LOG_MAX);
        recomp_yield_hook = yield;
        g_x87l_busy = 0;
        return;
    }
    grab(&ours);
    for (int i = 0; i < lg_n; i++) {     /* keep what it left, put back what was there */
        void *p = (void *)X87_HOST(lg_block[i] << 4);
        memcpy(lg_new[i], p, 16);
        memcpy(p, lg_old[i], 16);
    }
    put(&s0);
    lifted();                            /* the game's */
    grab(&game);
    int bad = !same_regs(&ours, &game), at = -1;
    /* below the stack pointer once it has returned is dead (Win32 has no red zone): the callees'
       old frames, which differ where the game's run used a native routine (ffx_fastmath.c) that
       keeps no frame. A block straddling it is compared from the stack pointer up. */
    uint32_t sp = game.r[4];
    for (int i = 0; i < lg_n && at < 0; i++) {
        uint32_t lo = lg_block[i] << 4, from = 0;
        if (lo < sp && sp - lo < 0x100000u) {
            if (sp - lo >= 16) continue;
            from = sp - lo;
        }
        if (memcmp(lg_new[i] + from, (uint8_t *)X87_HOST(lo) + from, 16 - from)) at = i, bad = 1;
    }
    if (bad && diffs++ < 20) {
        fprintf(stderr, "[x87local] sub_%08X differs: eax %08X/%08X esp %08X/%08X x87 top %g/%g", f->va, ours.r[0], game.r[0],
                ours.r[4], game.r[4], ours.st[0], game.st[0]);
        static const char *const rn[8] = { "eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi" };
        for (int i = 0; i < 8; i++)
            if (ours.r[i] != game.r[i]) fprintf(stderr, ", %s %08X/%08X", rn[i], ours.r[i], game.r[i]);
        if (ours.stp != game.stp) fprintf(stderr, ", x87 depth %d/%d", (int)(ours.stp - g_stbuf), (int)(game.stp - g_stbuf));
        for (int i = 0; i < 8; i++)
            if (memcmp(&ours.st[i], &game.st[i], 8) || ours.sti[i] != game.sti[i])
                fprintf(stderr, ", st%d %.17g/%.17g", i, ours.st[i], game.st[i]);
        if (at >= 0) fprintf(stderr, ", memory at %08X", lg_block[at] << 4);
        fprintf(stderr, " (%d blocks touched)\n", lg_n);
    }
    if (!(++n % 1000000)) fprintf(stderr, "[x87local] verified %u calls, %u differed, %u too big\n", n, diffs, toobig);
    recomp_yield_hook = yield;
    g_x87l_busy = 0;
}

static void x87l_call(x87l_fn *f, void (*lifted)(void)) {
    if (g_x87l_mode == 1) f->fast();
    else if (g_x87l_mode == 2 && !g_x87l_busy) verify(f, lifted);
    else lifted();
}

/* every present (dxgi.c): set up once FFX.exe is in memory */
void ffx_x87local_poll(void) {
    if (g_x87l_mode >= 0) return;
    extern int ffx_is_ffx(void);   /* ffx_release.c */
    if (!X87L_COUNT || !ffx_is_ffx()) { g_x87l_mode = 0; return; }
    const char *e = getenv("FFX_X87LOCAL");
    g_x87l_mode = !e || !*e ? 1 : *e == '0' ? 0 : !strcmp(e, "verify") ? 2 : 1;
    if (!g_x87l_mode) return;
    for (int i = 0; i < X87L_COUNT; i++) *x87l_fns[i].hook = x87l_hooks[i];
    fprintf(stderr, "[x87local] %d float routines with the x87 stack in registers%s\n", X87L_COUNT,
            g_x87l_mode == 2 ? ", checked against the game's code" : "");
}
