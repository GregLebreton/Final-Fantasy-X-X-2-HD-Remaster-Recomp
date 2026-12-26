/* ffx_fastmath.c - some of the game's hottest routines done natively.
 *
 * FFX.exe's vector routines were built without optimisation: each multiply and add goes through
 * the x87 stack and is stored to a float on the stack and loaded again. Lifted, every one of those
 * is a guest memory access and an x87 ring push or pop, and the two below were a quarter of the
 * game thread's time on the Thor (simpleperf, 2026-12: sub_004CA140 17%, sub_004C9EB0 8%).
 *
 * Both are thiscall, ecx a row-major 4x4 float matrix, and (out, in) on the stack, ret 8:
 *   0x004CA140  out = in * M, the 3x3 part (a direction)
 *   0x004C9EB0  out = in * M + M's last row (a point)
 * The game rounds each product and each sum to a float, in this order (read from its code by
 * build/perf/x87sym.py):
 *   out[j] = f( f(in2*M[8+j]) + f( f(in1*M[4+j]) + f(in0*M[j]) ) )      (+ M[12+j], rounded, for a point)
 * Done in float, one operation a statement and with contraction off, each step rounds exactly as
 * the game's did (a float product or sum computed in double and then rounded to float is the same
 * float: double has more than twice float's precision), so the results are the same bits.
 * The game's leftovers are kept too: eax is `out`, ecx out[0]'s bits, and the `in` argument slot
 * holds out[0] (the game reused it as scratch).
 *
 * And one integer loop of the render thread (about 2% of all samples):
 *   0x00598B50  thiscall f(unused, key), ret 8: 144 slots at this+0x1C, their keys at this+0x29C;
 *               every slot whose key is `key` is set to 0. al is 1 after.
 *
 * FFX_FASTMATH=0 runs the game's own code. FFX_FASTMATH=verify runs both and logs any difference.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "win32hle.h"
#include "ffx_addr.h"

#pragma STDC FP_CONTRACT OFF

void (*HOOK_DIR_MATRIX)(void (*lifted)(void));
void (*HOOK_POINT_MATRIX)(void (*lifted)(void));
void (*HOOK_CLEAR_SLOTS)(void (*lifted)(void));

static inline float rd(uint32_t va) { float f; memcpy(&f, hle_ptr(va), 4); return f; }
static inline void wr(uint32_t va, float f) { memcpy(hle_ptr(va), &f, 4); }

/* out[j] for a direction (point: + t) */
static inline float dot3(const float *in, const float *m, int j) {
    float a = in[0] * m[j];
    float b = in[1] * m[4 + j];
    float s = b + a;
    float c = in[2] * m[8 + j];
    return c + s;
}

static void native(int point) {
    uint32_t m = g_ecx, out = MEM32(g_esp + 4), inp = MEM32(g_esp + 8);
    float M[16], in[3], r[3];
    memcpy(M, hle_ptr(m), point ? 64 : 48);
    memcpy(in, hle_ptr(inp), 12);
    for (int j = 0; j < 3; j++) {
        float d = dot3(in, M, j);
        r[j] = point ? M[12 + j] + d : d;
    }
    memcpy(hle_ptr(out), r, 12);
    wr(g_esp + 8, r[0]);
    memcpy(&g_ecx, &r[0], 4);
    g_eax = out;
    g_esp += 12;
}

static int g_mode = -1;                 /* 0 the game's code, 1 native, 2 both, compared */
static unsigned g_diffs;

static void verify(void (*lifted)(void), int point) {
    uint32_t esp = g_esp, ecx = g_ecx, out = MEM32(esp + 4), inp = MEM32(esp + 8);
    uint8_t save_out[12], save_arg[4];
    memcpy(save_out, hle_ptr(out), 12);
    memcpy(save_arg, hle_ptr(esp + 8), 4);
    float in[3];
    memcpy(in, hle_ptr(inp), 12);
    lifted();
    uint32_t want[3], want_eax = g_eax, want_ecx = g_ecx, want_esp = g_esp, want_arg = MEM32(esp + 8);
    memcpy(want, hle_ptr(out), 12);
    /* again natively, from the same inputs (out may be in) */
    memcpy(hle_ptr(out), save_out, 12);
    memcpy(hle_ptr(esp + 8), save_arg, 4);
    if (inp != out) memcpy(hle_ptr(inp), in, 12);
    else memcpy(hle_ptr(out), in, 12);
    g_esp = esp, g_ecx = ecx;
    native(point);
    uint32_t got[3];
    memcpy(got, hle_ptr(out), 12);
    if (memcmp(got, want, 12) || g_eax != want_eax || g_ecx != want_ecx || g_esp != want_esp || MEM32(esp + 8) != want_arg) {
        if (g_diffs++ < 20)
            fprintf(stderr, "[fastmath] %s differs: game %08X %08X %08X eax %08X ecx %08X, native %08X %08X %08X eax %08X ecx %08X\n",
                    point ? "point" : "direction", want[0], want[1], want[2], want_eax, want_ecx, got[0], got[1], got[2], g_eax, g_ecx);
        memcpy(hle_ptr(out), want, 12);            /* the game's answer stands */
        MEM32(esp + 8) = want_arg, g_eax = want_eax, g_ecx = want_ecx, g_esp = want_esp;
    }
    static unsigned n;
    if (!(++n % 1000000)) fprintf(stderr, "[fastmath] verified %u calls, %u differed\n", n, g_diffs);
}

static void h_dir(void (*lifted)(void)) {
    if (g_mode == 1) native(0);
    else if (g_mode == 2) verify(lifted, 0);
    else lifted();
}
static void h_point(void (*lifted)(void)) {
    if (g_mode == 1) native(1);
    else if (g_mode == 2) verify(lifted, 1);
    else lifted();
}

/* ---- 0x00598B50: clear the slots holding `key` ---- */

#define SLOTS 144                       /* the game's loops of 128 and 16, back to back */
#define SLOT_AT 0x1C
#define SLOT_KEY_AT 0x29C

static void clear_slots(void) {
    uint32_t self = g_ecx, key = MEM32(g_esp + 8);
    uint32_t v[SLOTS], k[SLOTS];
    memcpy(v, hle_ptr(self + SLOT_AT), sizeof v);
    memcpy(k, hle_ptr(self + SLOT_KEY_AT), sizeof k);
    for (int i = 0; i < SLOTS; i++) v[i] = k[i] == key ? 0 : v[i];
    memcpy(hle_ptr(self + SLOT_AT), v, sizeof v);
    /* what the game's code leaves in the registers it may change */
    g_eax = ((self + SLOT_AT + sizeof v) & ~0xFFu) | 1;
    g_ecx = v[SLOTS - 1];
    g_edx = 0;
    g_esp += 12;
}

static void h_slots(void (*lifted)(void)) {
    if (g_mode == 1) { clear_slots(); return; }
    if (g_mode != 2) { lifted(); return; }
    /* both, the game's last so its result stands. The game's 144 back-edges could hand the machine
       to another guest thread in the middle: not during a check. */
    static unsigned n, diffs;
    void (*yield)(void) = recomp_yield_hook;
    recomp_yield_hook = NULL;
    uint32_t in[8] = { g_eax, g_ecx, g_edx, g_ebx, g_esp, g_ebp, g_esi, g_edi };
    uint32_t was[SLOTS], ours[SLOTS];
    void *slots = hle_ptr(g_ecx + SLOT_AT);
    memcpy(was, slots, sizeof was);
    clear_slots();
    uint32_t got[8] = { g_eax, g_ecx, g_edx, g_ebx, g_esp, g_ebp, g_esi, g_edi };
    memcpy(ours, slots, sizeof ours);
    memcpy(slots, was, sizeof was);
    g_eax = in[0], g_ecx = in[1], g_edx = in[2], g_ebx = in[3], g_esp = in[4], g_ebp = in[5], g_esi = in[6], g_edi = in[7];
    lifted();
    uint32_t want[8] = { g_eax, g_ecx, g_edx, g_ebx, g_esp, g_ebp, g_esi, g_edi };
    if ((memcmp(got, want, sizeof got) || memcmp(ours, slots, sizeof ours)) && diffs++ < 20)
        fprintf(stderr, "[fastmath] slots differ: game eax %08X ecx %08X edx %08X esp %08X, native eax %08X ecx %08X edx %08X esp %08X, slots %s\n",
                want[0], want[1], want[2], want[4], got[0], got[1], got[2], got[4], memcmp(ours, slots, sizeof ours) ? "differ" : "same");
    if (!(++n % 100000)) fprintf(stderr, "[fastmath] verified %u slot clears, %u differed\n", n, diffs);
    recomp_yield_hook = yield;
}

/* every present (dxgi.c): set up once FFX.exe is in memory */
void ffx_fastmath_poll(void) {
    if (g_mode >= 0) return;
    if (!ffx_is_ffx()) { g_mode = 0; return; }
    const char *e = getenv("FFX_FASTMATH");
    g_mode = !e || !*e ? 1 : *e == '0' ? 0 : !strcmp(e, "verify") ? 2 : 1;
    if (!g_mode) return;
    HOOK_DIR_MATRIX = h_dir;
    HOOK_POINT_MATRIX = h_point;
    HOOK_CLEAR_SLOTS = h_slots;
    fprintf(stderr, "[fastmath] the game's vector transforms and slot clear run natively%s\n", g_mode == 2 ? ", checked against its own code" : "");
}
