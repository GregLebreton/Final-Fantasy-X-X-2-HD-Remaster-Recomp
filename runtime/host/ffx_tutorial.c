/* Tutorial skip (FFX_SKIP_TUTORIALS=1, the start screen's option).
 *
 * FFX's event and battle scripts (ATEL) reach the engine through "call targets": a 16-bit id,
 * library in the top 4 bits, function in the low 12. The interpreter (0x8777A0 in FFX.exe) looks
 * the id up in a table of per-library arrays at 0x1328558, 16 bytes an entry, the function the
 * plain calls at +0 (results at +4, +8, +0xC), as f(worker, ?, value stack). Ids as Karifean's FFXDataParser names them.
 * Skipped, with the option on:
 *  - the tutorial menus (SgEvent.showModularMenu with Tutorial_SphereGrid, _Customize,
 *    _AeonAbilities, _AeonAttributes);
 *  - instructions boxes in the field: the script plays a chime (InstructionsChime) and then
 *    fills, shows and waits on a box; those calls are skipped for that script thread until its
 *    wait, or until it offers a choice (a save sphere's menu stays).
 * Battle tutorial boxes (Battle.displayBattleString) are not told apart yet: they stay.
 * Everything else goes to the game's own function, unchanged.
 *
 * FFX_TUTORIAL_TRACE=1 logs each hooked call with its raw arguments (for finding new cases). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "win32hle.h"
#include "ffx_addr.h"

enum { H_MENU, H_SFX, H_SFX2, H_FIELD_STR, H_SHOW, H_WAIT, H_WAIT2, H_CHOICE, H_N };
static const uint16_t g_ids[H_N] = {
    0x401D,   /* SgEvent.showModularMenu(menu) */
    0x00DF,   /* Common.playSfx(sfx) */
    0x00FD,   /* Common.playSfxWithParams(sfx, ...) */
    0x0064,   /* Common.displayFieldString(window, string) */
    0x006A,   /* Common.showMessage(window, ?) */
    0x007C,   /* Common.waitForText(window) */
    0x0084,   /* Common.waitForText(window, ?) */
    0x013B,   /* Common.displayFieldChoice(window, string, ...) */
};
static const uint8_t g_nargs[H_N] = { 1, 1, 3, 2, 2, 1, 2, 7 };   /* as the parser declares them */
/* each id has four slots: +0 a plain call (opcode D8, through 0x8777A0), +4 and +0xC calls
 * whose int result the script keeps, +8 a float result (0x8777F0) */
#define NSLOT 4
static uint32_t g_orig[H_N][NSLOT];
static int g_slot;   /* the slot of the call being handled */
static int g_on, g_trace;

#define SFX_INSTRUCTIONS 0x8000004Au        /* the chime before an instructions box */
#define MENU_TUTORIAL_LO 0x40800001u        /* Tutorial_SphereGrid .. Tutorial_AeonAttributes */
#define MENU_TUTORIAL_HI 0x4080000Fu

static uint32_t entry_of(uint16_t id) {
    uint32_t lib = MEM32(CT_TABLES + 4u * (id >> 12));
    return lib ? lib + 16u * (id & 0xFFFu) : 0;
}

/* the game's own function, with the stack as the script interpreter left it (a tail call) */
static void forward(int h) {
    uint32_t va = g_orig[h][g_slot];
    recomp_func_t f = recomp_lookup(va);
    if (!f) hle_fatal("tutorial: no lifted function at 0x%08X", va);
    f();
}

/* f(worker, ?, stack): the call's arguments are on the script's value stack (as 0x86DF00 pops
 * them): a count at +0, the values at +4, a type byte each at +0x54 (1: int); the last
 * argument on top. Read without popping: the game's function still takes them. */
static uint32_t arg(int h, int i) {
    uint32_t st = A32(2);
    if (!st) return 0;
    int32_t idx = (int32_t)MEM32(st) - g_nargs[h] + i;   /* pushed in order: the last argument on top */
    return idx >= 0 && idx < 20 ? MEM32(st + 4u + 4u * (uint32_t)idx) : 0;
}

/* a skipped call: its arguments off the stack, as the game's function would have taken them */
static void skip(int h) {
    uint32_t st = A32(2);
    if (st) { int32_t n = (int32_t)MEM32(st) - g_nargs[h]; MEM32(st) = (uint32_t)(n < 0 ? 0 : n); }
}

static void trace(int h, const char *what) {
    if (!g_trace) return;
    fprintf(stderr, "[tutorial] %04X+%X worker %08X args %08X %08X %s\n", g_ids[h], 4 * g_slot, A32(0), arg(h, 0), arg(h, 1), what);
}

/* the slot that takes the arguments: +0 where there is one (+4 then polls until done, +0xC
 * gives the result), else +0xC alone */
static int entry_slot(int h) { return g_slot == 0 || (g_slot == 3 && !g_orig[h][0]); }

/* small sets of workers (script threads) */
#define MAX_W 16
typedef struct { uint32_t w[MAX_W]; } wset;
static int in_set(const wset *s, uint32_t w) { for (int i = 0; i < MAX_W; i++) if (s->w[i] == w) return 1; return 0; }
static void set_in(wset *s, uint32_t w, int on) {
    for (int i = 0; i < MAX_W; i++) if (s->w[i] == w) { if (!on) s->w[i] = 0; return; }
    if (on) for (int i = 0; i < MAX_W; i++) if (!s->w[i]) { s->w[i] = w; return; }
}
static wset g_skipping;      /* between an instructions chime and the end of its box */
static wset g_done[H_N];     /* a skipped waiting call: its +4 poll says done, its +0xC gives 0 */

/* a call that is skipped: arguments taken, and its poll and result answered for it */
static void skipped(int h, const char *what) {
    trace(h, what);
    skip(h);
    if (g_orig[h][0] && g_slot == 0) set_in(&g_done[h], A32(0), 1);
    RET(0, 0);
}
static void ret_val(uint32_t v) { RET(v, 0); }

/* the poll and result slots of a call skipped at +0 */
static int answer_followup(int h) {
    if (g_slot == 0 || !g_orig[h][0] || !in_set(&g_done[h], A32(0))) return 0;
    if (g_slot == 1) { ret_val(1); return 1; }                    /* done */
    if (g_slot == 3) { set_in(&g_done[h], A32(0), 0); ret_val(0); return 1; }
    return 0;
}

static void s_menu(void) {
    if (g_on && g_slot == 0) {
        uint32_t m = arg(H_MENU, 0);
        if (m >= MENU_TUTORIAL_LO && m <= MENU_TUTORIAL_HI) {
            trace(H_MENU, "tutorial menu: skipped");
            skip(H_MENU);
            MEM32(MENU_PENDING) = 1;   /* as 0xA78210 leaves it when it skips a menu itself: its +4 poll then reports it closed */
            RET(0, 0);
            return;
        }
    }
    trace(H_MENU, ""); forward(H_MENU);
}
static void sfx(int h) {
    if (g_on && entry_slot(h) && arg(h, 0) == SFX_INSTRUCTIONS) {
        set_in(&g_skipping, A32(0), 1);
        skipped(h, "instructions chime: its box is skipped");
        return;
    }
    trace(h, ""); forward(h);
}
static void s_sfx(void)  { sfx(H_SFX); }
static void s_sfx2(void) { sfx(H_SFX2); }
/* an instructions box: not filled, not shown */
static void text(int h) {
    if (g_on && answer_followup(h)) return;
    if (g_on && entry_slot(h) && in_set(&g_skipping, A32(0))) { skipped(h, "skipped"); return; }
    trace(h, ""); forward(h);
}
static void s_field_str(void) { text(H_FIELD_STR); }
static void s_show(void)      { text(H_SHOW); }
/* ... and not waited for: the box is over */
static void wait_text(int h) {
    if (g_on && answer_followup(h)) return;
    if (g_on && entry_slot(h) && in_set(&g_skipping, A32(0))) {
        set_in(&g_skipping, A32(0), 0);
        skipped(h, "skipped: box done");
        return;
    }
    trace(h, ""); forward(h);
}
static void s_wait(void)  { wait_text(H_WAIT); }
static void s_wait2(void) { wait_text(H_WAIT2); }
/* a choice after the chime (a save sphere's menu): the player's, never skipped */
static void s_choice(void) { if (entry_slot(H_CHOICE)) set_in(&g_skipping, A32(0), 0); trace(H_CHOICE, ""); forward(H_CHOICE); }

static void (*const g_handler[H_N])(void) = { s_menu, s_sfx, s_sfx2, s_field_str, s_show, s_wait, s_wait2, s_choice };
#define SHIM(h, k) static void sh_##h##_##k(void) { g_slot = k; g_handler[h](); }
#define SHIMS(h) SHIM(h, 0) SHIM(h, 1) SHIM(h, 2) SHIM(h, 3)
SHIMS(0) SHIMS(1) SHIMS(2) SHIMS(3) SHIMS(4) SHIMS(5) SHIMS(6) SHIMS(7)
#define ROW(h) { "ffx_tutorial::" #h "_0", sh_##h##_0 }, { "ffx_tutorial::" #h "_1", sh_##h##_1 }, \
               { "ffx_tutorial::" #h "_2", sh_##h##_2 }, { "ffx_tutorial::" #h "_3", sh_##h##_3 },
static const win32hle_shim g_shims[] = { ROW(0) ROW(1) ROW(2) ROW(3) ROW(4) ROW(5) ROW(6) ROW(7) { 0, 0 } };

/* every frame until the tables are there (the game fills them at start), then once */
void ffx_tutorial_poll(void) {
    static int state;   /* 0 unknown, 1 off, 2 hooked */
    if (state) return;
    if (!g_on && !g_trace) {
        if (!ffx_is_ffx()) { state = 1; fprintf(stderr, "[tutorial] not FFX.exe: off\n"); return; }   /* FFX-2 */
        const char *e = getenv("FFX_SKIP_TUTORIALS"), *t = getenv("FFX_TUTORIAL_TRACE");
        g_on = e && *e == '1', g_trace = t && *t == '1';
        if (!g_on && !g_trace) { state = 1; return; }
    }
    uint32_t ent[H_N];
    static unsigned polls;
    polls++;
    for (int h = 0; h < H_N; h++)
        if (!(ent[h] = entry_of(g_ids[h])) || !(MEM32(ent[h]) | MEM32(ent[h] + 4) | MEM32(ent[h] + 8) | MEM32(ent[h] + 12))) {
            if (g_trace && polls % 600 == 1)
                fprintf(stderr, "[tutorial] waiting: %04X table %08X entry %08X\n", g_ids[h], MEM32(CT_TABLES + 4u * (g_ids[h] >> 12)), ent[h]);
            return;
        }
    win32hle_register(g_shims);
    for (int h = 0; h < H_N; h++)
        for (int k = 0; k < NSLOT; k++)
            if ((g_orig[h][k] = MEM32(ent[h] + 4u * k)))
                MEM32(ent[h] + 4u * k) = hle_resolve(g_shims[NSLOT * h + k].name);
    if (g_trace)
        for (int h = 0; h < H_N; h++)
            fprintf(stderr, "[tutorial] %04X slots %08X %08X %08X %08X\n", g_ids[h], g_orig[h][0], g_orig[h][1], g_orig[h][2], g_orig[h][3]);
    state = 2;
    fprintf(stderr, "[tutorial] hooked: skip %s, trace %s\n", g_on ? "on" : "off", g_trace ? "on" : "off");
}
