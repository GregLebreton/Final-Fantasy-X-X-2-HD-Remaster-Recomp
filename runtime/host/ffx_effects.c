/* ffx_effects.c - spell and field effects at 60 fps (FFX, only while ffx_extra.c draws extra frames).
 *
 * The effects' programs move and draw in one pass, once for each pass of the main loop (0x820AE0), also when the
 * pass is told to take no game step; the loop even runs their update half itself then. So on the extra
 * frames every effect took a second step: twice too fast, and Thunder (magic_0078) got to a point its data was not
 * ready for and read 0xCDCDCDCD.
 *
 * Here they run on game steps only. What they hand the renderer then is written down, in order: each geometry put on
 * the frame's list, the ends of its paths, the draw events (screen fades and the like). An extra frame hands over the
 * same again instead of running them. Leaving them out would make them flicker: a geometry is drawn only in a frame
 * that lists it, and its vertices are in one of two buffers that take turns, so they are copied from the last one.
 *
 * The method, the addresses and the layouts are from ffx-rust's fps-unlock mod (EffectReplay.cs, FrameHooks.cs;
 * https://github.com/yutamago/ffx-rust), written again in C for this runtime, under its MIT License:
 *
 *   Copyright (c) 2026 the ffx-rust contributors
 *
 *   Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
 *   documentation files (the "Software"), to deal in the Software without restriction, including without limitation
 *   the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and
 *   to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 *
 *   The above copyright notice and this permission notice shall be included in all copies or substantial portions of
 *   the Software.
 *
 *   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO
 *   THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 *   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF
 *   CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
 *   IN THE SOFTWARE. */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "win32hle.h"
#include "ffx_addr.h"

typedef void (*lifted_t)(void);
void (*HOOK_FX_LOOP)(lifted_t);
void (*HOOK_FX_PROCESS)(lifted_t);
void (*HOOK_FX_GS1)(lifted_t);
void (*HOOK_FX_FIELD)(lifted_t);
void (*HOOK_FX_PARTS)(lifted_t);
void (*HOOK_FX_OT)(lifted_t);
void (*HOOK_VFX_REGISTER)(lifted_t);
void (*HOOK_VFX_PATH)(lifted_t);
void (*HOOK_VFX_EVENT)(lifted_t);

enum { UPDATE, GS1, FIELD, AFTER, PARTS, OT, NSLOT };      /* the main loop's effect calls */
enum { REGISTER, PATH, EVENT };
typedef struct { uint8_t kind, type; uint32_t target, w[4]; } draw_t;
static struct { draw_t *d; uint32_t n, cap; } g_slot[NSLOT];
static int g_rec = -1, g_pass, g_have_live;                /* the call being written down; 0 not ours, 1 step, 2 extra */
static pthread_t g_game;
static uint32_t g_frame;                                   /* the main loop's ebp: tells its own calls from others' */
static uint32_t *g_live, g_nlive, g_livecap;
static unsigned g_again, g_gone, g_copied, g_full, g_passes;

static void add(draw_t d) {
    if (g_rec < 0 || !pthread_equal(pthread_self(), g_game)) return;
    if (g_slot[g_rec].n == g_slot[g_rec].cap) {
        uint32_t cap = g_slot[g_rec].cap ? 2 * g_slot[g_rec].cap : 256;
        draw_t *p = realloc(g_slot[g_rec].d, cap * sizeof *p);
        if (!p) return;
        g_slot[g_rec].d = p, g_slot[g_rec].cap = cap;
    }
    g_slot[g_rec].d[g_slot[g_rec].n++] = d;
}

/* ---- what the renderer is handed */
static void h_register(lifted_t lifted) {                  /* thiscall f(flags) */
    if (g_rec >= 0) add((draw_t){ REGISTER, MEM8(VFX_TYPE), g_ecx, { MEM32(g_esp + 4) } });
    lifted();
}
static void h_path(lifted_t lifted) {
    if (g_rec >= 0) add((draw_t){ .kind = PATH });
    lifted();
}
static void h_event(lifted_t lifted) {                     /* thiscall f(16 bytes) */
    uint32_t e = MEM32(g_esp + 4);
    if (g_rec >= 0 && e) add((draw_t){ EVENT, 0, g_ecx, { MEM32(e), MEM32(e + 4), MEM32(e + 8), MEM32(e + 12) } });
    lifted();
}

/* ---- handing it over again */
static int by_va(const void *a, const void *b) {
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y;
}

/* The geometries there are now: the render data table's std::map in order (node: +0 left, +4 parent, +8 right,
 * +0xD u8 the end marker, +0x18 the geometry). One destroyed since the step must not be touched. */
static void find_live(void) {
    g_nlive = 0;
    uint32_t table = MEM32(VFX_TABLE), head = table ? MEM32(table) : 0, node = head ? MEM32(head) : 0;
    for (int guard = 0; node && node != head && !MEM8(node + 0xD) && guard < 1 << 16; guard++) {
        uint32_t geo = MEM32(node + 0x18), right = MEM32(node + 8);
        if (geo) {
            if (g_nlive == g_livecap) {
                uint32_t cap = g_livecap ? 2 * g_livecap : 1024, *p = realloc(g_live, cap * sizeof *p);
                if (!p) break;
                g_live = p, g_livecap = cap;
            }
            g_live[g_nlive++] = geo;
        }
        if (!right) break;
        if (!MEM8(right + 0xD)) {
            node = right;
            for (uint32_t l = MEM32(node); l && !MEM8(l + 0xD); l = MEM32(node)) node = l;
        } else {
            uint32_t up = MEM32(node + 4);
            while (up && !MEM8(up + 0xD) && node == MEM32(up + 8)) node = up, up = MEM32(node + 4);
            node = up;
        }
    }
    qsort(g_live, g_nlive, sizeof *g_live, by_va);
    g_have_live = 1;
}

/* A geometry's vertices from the buffer of the frame before to this frame's. Its render data (+0x24) has +0x90
 * segments of 0x6C bytes at +0x94; for each buffer, 0x1C apart: +0x2C vertices, +0x30 indices, then five arrays. */
static void copy_vertices(uint32_t geo) {
    static const struct { uint8_t at, bytes, index; } A[5] = { { 0x34, 12, 0 }, { 0x3C, 16, 0 }, { 0x38, 12, 0 }, { 0x40, 8, 0 }, { 0x44, 2, 1 } };
    uint32_t rd = MEM32(geo + 0x24), man = MEM32(DYNGEO_BUFFERS), pool = man ? MEM32(man) : 0;
    if (!rd || !pool) return;
    uint32_t cur = MEM32(pool + 4), count = MEM32(pool + 8), nseg = MEM32(rd + 0x90), tab = MEM32(rd + 0x94);
    if (count < 2 || count > 8 || cur >= count || !tab || nseg > 4096) return;
    uint32_t c = 0x1C * cur, p = 0x1C * ((cur + count - 1) % count);
    for (uint32_t i = 0; i < nseg; i++) {
        uint32_t s = tab + 0x6C * i;
        if (MEM32(s + 0x34 + c) || !MEM32(s + 0x34 + p)) continue;
        uint32_t nv = MEM32(s + 0x2C + p), ni = MEM32(s + 0x30 + p), args[4] = { rd, i, nv, ni };
        if (!nv || nv > 1u << 20 || ni > 1u << 20) continue;
        if (!hle_call_guest(DYNGEO_GET, 4, args)) { g_full++; return; }   /* no room left: the game draws no more either */
        for (int k = 0; k < 5; k++) {
            uint32_t from = MEM32(s + A[k].at + p), to = MEM32(s + A[k].at + c), n = (A[k].index ? ni : nv) * A[k].bytes;
            if (from && to && n) memmove(hle_ptr(to), hle_ptr(from), n);
        }
        g_copied++;
    }
}

static void again(int slot) {
    if (!g_slot[slot].n || MEM32(VFX_SKIP)) return;
    if (!g_have_live) find_live();
    uint8_t type = MEM8(VFX_TYPE);
    uint32_t ecx = g_ecx;
    for (uint32_t i = 0; i < g_slot[slot].n; i++) {
        const draw_t *d = &g_slot[slot].d[i];
        if (d->kind == REGISTER) {
            if (!bsearch(&d->target, g_live, g_nlive, sizeof *g_live, by_va)) { g_gone++; continue; }
            copy_vertices(d->target);
            MEM8(VFX_TYPE) = d->type;
            g_ecx = d->target;
            hle_call_guest(VFX_REGISTER, 1, d->w);
            g_again++;
        } else if (d->kind == PATH) {
            hle_call_guest(VFX_PATH, 0, NULL);
        } else if (d->target && d->target == MEM32(PHYRE_SCENE)) {
            uint32_t sp = g_esp, e = (sp - 0x20) & ~15u;
            g_esp = e;
            memcpy(hle_ptr(e), d->w, 16);
            g_ecx = d->target;
            hle_call_guest(VFX_EVENT, 1, &e);
            g_esp = sp;
        }
    }
    g_ecx = ecx;
    MEM8(VFX_TYPE) = type;
}

/* ---- the main loop's effect calls */
static int ours(void) { return g_pass && g_rec < 0 && g_ebp == g_frame && pthread_equal(pthread_self(), g_game); }

static void effect(int slot, lifted_t lifted) {
    if (!ours()) { lifted(); return; }
    if (g_pass == 2) { again(slot); RET(0, 0); }
    g_slot[slot].n = 0;
    g_rec = slot;
    lifted();
    g_rec = -1;
}
static void h_process(lifted_t lifted) { effect(MEM32(g_esp + 4) ? AFTER : UPDATE, lifted); }
static void h_gs1(lifted_t lifted) { effect(GS1, lifted); }
static void h_field(lifted_t lifted) { effect(FIELD, lifted); }
static void h_parts(lifted_t lifted) { effect(PARTS, lifted); }
static void h_ot(lifted_t lifted) { effect(OT, lifted); }
static void h_loop(lifted_t lifted) {                      /* the start of the drawing half: counters, random numbers */
    if (ours()) {
        if (g_pass == 2) { RET(0, 0); }
        for (int i = GS1; i < NSLOT; i++) g_slot[i].n = 0;
    }
    lifted();
}

/* ffx_extra.c, around each pass of the main loop. pass: 0 the game's own pace, 1 a step, 2 an extra frame */
void ffx_effects_pre(int pass) {
    if (pass && !HOOK_FX_LOOP) {
        HOOK_FX_PROCESS = h_process, HOOK_FX_GS1 = h_gs1, HOOK_FX_FIELD = h_field, HOOK_FX_PARTS = h_parts, HOOK_FX_OT = h_ot;
        HOOK_VFX_REGISTER = h_register, HOOK_VFX_PATH = h_path, HOOK_VFX_EVENT = h_event, HOOK_FX_LOOP = h_loop;
        fprintf(stderr, "[effects] on: they step with the game, extra frames show them again\n");
    }
    if (pass != 2) for (int i = 0; i < NSLOT; i++) g_slot[i].n = 0;
    g_pass = pass, g_game = pthread_self(), g_frame = g_esp - 4, g_have_live = 0;   /* the loop's push ebp; mov ebp, esp */
}
void ffx_effects_post(void) {
    if (g_pass == 2 && ++g_passes == 300) {
        fprintf(stderr, "[effects] last 300 extra frames: %u drawn again, %u gone, %u vertex blocks copied, out of room %u times\n", g_again, g_gone, g_copied, g_full);
        g_again = g_gone = g_copied = g_full = g_passes = 0;
    }
    g_pass = 0;
}
