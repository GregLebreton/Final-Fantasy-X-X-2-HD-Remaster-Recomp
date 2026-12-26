/* ffx_continue.c - Continue from the start screen (FFX_CONTINUE=<save slot, 0 for ffx_000>).
 *
 * The PC version's save files go through its own memory-card layer in FFX.exe: 0x6F0070 reads one
 * whole save, f(index into the slot list at 0xCE7318, 12 bytes an entry, the file number first;
 * the list starts one entry later when its first number is negative). Hooked here (tools/lift.py
 * HOOKS), it reads the start screen's chosen save, whichever slot the load list asked for.
 *
 * Getting there: once the title is up and settled (the scene word 0xCCB990 is the title's, 0x17,
 * and the menu mode 0xCCB994 is 0), the title's own Load Game is done for it: 0x821750, the
 * game's open-menu call, with the Load menu's id 0x40100000 (it sets the mode to 1, and the PC
 * layer then opens its load list: state 0xCE72E8 goes 0xB, 0xC). Confirm (XInput B, as the list
 * takes it) is then pressed on the list (0xC) and on its prompt (0xD); the read above follows
 * (0xE) with the chosen save. Anything unexpected, or 60 s without getting there, and it stands
 * aside: the player carries on by hand.
 *
 * FFX-2 has the same layer at other addresses (the _2 ones). Its credits and title are one room:
 * confirm is tapped there, which skips the credits and then takes the title's Load (where the
 * pointer starts when there are saves), until the load list opens. A d-pad press of the player's
 * may have moved that pointer: then the rest is theirs.
 *
 * FFX_CONTINUE_TRACE=1 logs the save layer's state words and the pad as they change, and writes
 * a snapshot of the game's data (snap_NN.bin, at most 24) on each new d-pad, A or B press, for
 * finding the title and load menus' state. Off unless asked: it costs nothing then. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "win32hle.h"
#include "ffx_addr.h"

void (*HOOK_READ_SAVE)(void (*lifted)(void));
void (*HOOK_READ_SAVE_2)(void (*lifted)(void));

static int g_x2;
static uint32_t g_list = SLOT_LIST, g_state = LOAD_STATE;
uint16_t ffx_pad_buttons(void);   /* ffx_xinput.c */

static int g_slot = -1, g_trace;

#define LOAD_MENU  0x40100000u
#define XI_B       0x2000u

static volatile uint16_t g_inject;   /* buttons held for the player while it runs */

/* ffx_xinput.c: added to the pad the game reads */
uint16_t ffx_continue_buttons(void) { return g_inject; }

static double now_s(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

static void h_read(void (*lifted)(void)) {
    uint32_t idx = MEM32(g_esp + 4);
    uint32_t e = g_list + (idx + ((int32_t)MEM32(g_list) < 0 ? 1u : 0u)) * 12u;
    uint32_t was = MEM32(e);
    fprintf(stderr, "[continue] the game reads save list entry %u (file %d)%s\n", idx, (int32_t)was,
            g_slot >= 0 ? "; the start screen's save instead" : "");
    if (g_slot < 0) { lifted(); return; }   /* -1 none asked, -2 done */
    MEM32(e) = (uint32_t)g_slot;
    lifted();
    MEM32(e) = was;
    g_slot = -2;   /* once: a later load is the player's own (-2: done, the driver stands aside too) */
}

static void drive(void) {
    static int step;   /* 0 wait for the title, 1 list opening, 2 confirm the list, 3 confirm the prompt, 4 done,
                        * 5 left to the player (the read still swapped) */
    static double t0, since, pressed;
    static uint32_t last_state = 0xFFFFFFFFu;
    double t = now_s();
    if (step == 4) return;
    if (t0 == 0) t0 = t;
    uint32_t st = MEM32(g_state);
    if (st != last_state) last_state = st, since = t;
    if (g_inject && t - pressed > 0.15) g_inject = 0;   /* a tap: held 0.15 s */
    if (g_slot == -2) { step = 4, g_inject = 0; fprintf(stderr, "[continue] %.2fs the chosen save is read\n", t - t0); return; }
    if (g_slot < 0) { step = 4; return; }   /* not asked for */
    if (t - t0 > 60.0 && step != 5) {
        fprintf(stderr, "[continue] stood aside (step %d, load state %X)\n", step, st);
        step = 4, g_inject = 0;
        return;
    }
    switch (step) {
    case 0: {
        static double title;
        if (g_x2) {
            if (st == 0xBu || st == 0xCu) { step = 1; break; }
            if (ffx_pad_buttons() & 0xFu) {
                fprintf(stderr, "[continue] the player moves the pointer: by hand from here\n");
                step = 5, g_inject = 0;
                break;
            }
            if (MEM32(TITLE_ROOM_2) != 0x161u || st != 0) { title = 0; break; }
            if (title == 0) title = t;
            if (t - title > 1.5 && !g_inject && t - pressed > 2.5) {
                g_inject = XI_B, pressed = t;
                fprintf(stderr, "[continue] %.2fs confirm on the title\n", t - t0);
            }
            break;
        }
        if (MEM32(SCENE) == 0x17u && MEM32(MENU_MODE) == 0) {
            if (title == 0) title = t;
            if (t - title > 1.5 && !g_inject) {
                /* Opening the load list from here (OPEN_MENU with LOAD_MENU) loads the save, but
                 * the title's own script never learns of it and stays on its menu: its Load has to
                 * be chosen on the menu itself. With saves there, the title's two-item menu starts
                 * on Load (traced on the Thor twice, 2026-12-17), so confirm is pressed as it is. */
                g_inject = XI_B, pressed = t;
                fprintf(stderr, "[continue] %.2fs the title's Load\n", t - t0);
                step = 1;
            }
        } else title = 0;
        break;
    }
    case 1:   /* the load list should open; if it does not, the player carries on */
        if (st == 0xCu && t - since > 0.6) step = 2;
        else if (t - pressed > 4.0 && st != 0xBu && st != 0xCu) {
            fprintf(stderr, "[continue] no load list after the title's Load (state %X): by hand from here\n", st);
            step = 5;   /* only h_read's swap stays */
        }
        break;
    case 5: break;
    case 2:
        if (st == 0xCu && !g_inject && t - pressed > 0.6) g_inject = XI_B, pressed = t;
        if (st == 0xDu) step = 3;
        break;
    case 3:
        if (st == 0xDu && t - since > 0.4 && !g_inject && t - pressed > 0.6) g_inject = XI_B, pressed = t;
        if (st == 0xCu) step = 2;   /* back on the list: confirm again */
        break;
    }
}

static void trace(void) {
    static const uint32_t words[] = { CONTINUE_TRACE_WORDS };
    static uint32_t last[sizeof words / sizeof words[0]];
    static int first = 1;
    static double t0;
    if (first) t0 = now_s();
    for (size_t i = 0; i < sizeof words / sizeof words[0]; i++) {
        uint32_t v = MEM32(words[i]);
        if (first || v != last[i]) fprintf(stderr, "[continue] %.2fs %08X = %08X\n", now_s() - t0, words[i], v), last[i] = v;
    }
    first = 0;
    static uint16_t held;
    uint16_t b = ffx_pad_buttons();
    if (b != held) {
        uint16_t pressed = b & (uint16_t)~held;
        held = b;
        fprintf(stderr, "[continue] %.2fs pad %04X\n", now_s() - t0, b);
        static int snaps;
        if ((pressed & 0x300Fu) && snaps < 10) {   /* d-pad, A, B */
            char name[32];
            snprintf(name, sizeof name, "snap_%02d.bin", snaps);
            FILE *f = fopen(name, "wb");
            if (f) {
                fwrite(hle_ptr(DATA_LO), 1, DATA_HI - DATA_LO, f);
                fclose(f);
                fprintf(stderr, "[continue] %.2fs %s after pad %04X\n", now_s() - t0, name, pressed);
                snaps++;
            }
        }
    }
}

/* every present */
void ffx_continue_poll(void) {
    static int state;   /* 0 unknown, 1 off, 2 on */
    if (state == 0) {
        g_x2 = ffx_is_ffx2();
        if (!ffx_is_ffx() && !g_x2) { state = 1; return; }
        if (g_x2) g_list = SLOT_LIST_2, g_state = LOAD_STATE_2;
        const char *e = getenv("FFX_CONTINUE");
        g_slot = e && *e ? atoi(e) : -1;
        g_trace = !g_x2 && getenv("FFX_CONTINUE_TRACE") != NULL;
        if (g_x2) HOOK_READ_SAVE_2 = h_read;
        else HOOK_READ_SAVE = h_read;
        state = 2;
        if (g_slot >= 0) fprintf(stderr, "[continue] save %s_%03d\n", g_x2 ? "ffx2" : "ffx", g_slot);
    }
    if (state != 2) return;
    if (g_trace) trace();
    drive();
}
