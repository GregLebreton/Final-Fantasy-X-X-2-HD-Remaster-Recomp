/* ffx_change.c - FFX-2: a dressphere change asked for by touch, done through the game's own menu
 * (docs/spherechange.md). Off unless FFX_TOUCH_CHANGE=1.
 *
 * It only presses buttons, for the pad the game reads: Y goes on to the next girl who is ready, L1
 * opens the change menu, one direction puts its cursor on the dressphere (or R1 picks the special
 * one; in the special one the menu only offers the way back), confirm takes it. The game makes all its own checks (Curse, places in
 * reach, ATB) and carries the change out as the command it is. Nothing of the game's is written.
 *
 * Each press waits for the game to show it took the one before. When anything is not as it should
 * be - her turn is gone, another place under the cursor, the player pressing something, time up -
 * it lets go of everything, and the menu, if open, is the player's. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "win32hle.h"
#include "ffx_addr.h"

#define XI_UP 1u
#define XI_DOWN 2u
#define XI_LEFT 4u
#define XI_RIGHT 8u
#define XI_L1 0x100u
#define XI_R1 0x200u
#define XI_Y 0x8000u           /* the next girl's commands */
#define XI_CONFIRM 0x2000u     /* B, as ffx_continue.c */

enum { IDLE, ASKED, OPENING, LISTED, MOVING, MOVED, CONFIRMING, SWITCHING, SWITCHED, DONE, STOPPED };
enum { K_NORMAL, K_SPECIAL, K_BACK };         /* the game's own numbers, as in its request */
/* why it stopped (X2Grid.java says it in words) */
enum { W_NONE, W_TURN, W_PLAYER, W_REFUSED, W_PLACE, W_TIME, W_OTHER };

static int g_step, g_why;                     /* the game's side; read by the panel's */
static struct { int who, grid, from, to, job, dir, kind; } g_ask;
static int g_tries, g_turns, g_was;                    /* girls gone past, and the one whose menu was up */
static uint16_t g_hold;
static double g_since, g_asked;
static int g_reads;

int ffx_is_ffx2(void);

static int enabled(void) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("FFX_TOUCH_CHANGE"); on = e && *e == '1' && ffx_is_ffx2(); }
    return on;
}

static double now_s(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

static int choosing(int who) {                /* her turn to choose, whichever menu is up */
    uint32_t r = MEM32(X2_PARTY_PTR);
    return r && MEM16(X2_MENU_GIRL) == who && MEM8(r + 0x17E0u * (uint32_t)who + 0xE68u) == 4;
}

/* whether a girl could change now (X2Grid.java says it in words) */
enum { C_YES, C_OTHER, C_WAIT, C_BUSY, C_CURSE, C_DOWN, C_MENU, C_BARRED, C_NOBODY };
static int menu_girl(void);
static int can(int who) {
    uint32_t r = MEM32(X2_PARTY_PTR);
    if (!r) return C_NOBODY;
    r += 0x17E0u * (uint32_t)who;
    if (MEM8(X2_SITS + (uint32_t)who) != who || !MEM32(r + 0x384) || MEM8(r + 0x1784) != 1)
        return C_NOBODY;                                     /* a creature has her seat, or she is away */
    if (!MEM32(r + 0x3B4)) return C_DOWN;
    if (MEM32(r + 0x434) >> 8 & 1) return C_CURSE;           /* 0x625D20 */
    int phase = MEM8(r + 0xE68);
    if (phase != 4) return phase < 4 ? C_WAIT : C_BUSY;
    if (!MEM8(r + 0x69) || MEM8(r + 0x6A) || MEM8(X2_NO_CHANGE) || MEM32(X2_MENU_NOCHG)) return C_BARRED;   /* 0x61D690 */
    int up = menu_girl();
    return up == who ? C_YES : up >= 0 ? C_OTHER : C_MENU;
}

/* whose main command menu is up, with nothing opened from it; -1 for none */
static int menu_girl(void) {
    int who = (int16_t)MEM16(X2_MENU_GIRL);
    if (who < 0 || who > 8 || !choosing(who)) return -1;   /* 3..8: the parts of a special dressphere */
    if (MEM8(X2_MENU_HELP) != 1 || MEM8(X2_MENU_HELP + 1) != 1 || MEM8(X2_MENU_HELP + 4) != 0x1E) return -1;
    return MEM32(X2_CHG_UP) || MEM32(X2_MENU_NOCHG) ? -1 : who;
}

/* it has slid in: a button pressed before is lost. The first word goes up as the girl changes, the
 * second follows a frame later (recorded in a fight) */
static int settled(void) { return MEM8(X2_MENU_HELP + 2) == 0 && MEM32(X2_MENU_OPEN) == 3; }

/* a dressphere as the change menu numbers it: Trainer, Mascot and Festivalist are one for all three (0x5EA370) */
static int shared(int job) {
    return job == 0x18 || job == 0x19 ? 0xC : job == 0x1A || job == 0x1B ? 0xE : job == 0x1E || job == 0x1F ? 0x1D : job;
}

static uint16_t button(int dir) {             /* the pad's direction bits (1 up, 2 right, 4 down, 8 left) as XInput's */
    return (uint16_t)((dir & 1 ? XI_UP : 0) | (dir & 2 ? XI_RIGHT : 0) | (dir & 4 ? XI_DOWN : 0) | (dir & 8 ? XI_LEFT : 0));
}

static void go(int step, uint16_t hold) {
    g_hold = hold, g_since = now_s(), g_reads = 0;
    __atomic_store_n(&g_step, step, __ATOMIC_RELEASE);
}

static void stop(int why) {
    fprintf(stderr, "[change] stopped in step %d, reason %d (menu %u state %u cursor %d)\n", g_step, why,
            MEM32(X2_CHG_UP), MEM32(X2_CHG_STATE), (int16_t)MEM16(X2_CHG_CURSOR));
    g_why = why;
    go(STOPPED, 0);
}

/* the change menu is up, open, hers, and as expected */
static int listed(void) {
    return MEM32(X2_CHG_UP) == 1 && MEM32(X2_CHG_STATE) == 1 && (int)MEM32(X2_CHG_GIRL) == g_ask.who &&
           (int)MEM32(X2_CHG_GRID) == g_ask.grid && (int)MEM32(X2_CHG_PLACE) == g_ask.from &&
           !MEM8(X2_CHG_IN) == (g_ask.kind != K_BACK);
}

/* ffx_xinput.c, each time the game reads the pad: the buttons to add. busy: the player holds something */
uint16_t ffx_change_buttons(int busy) {
    int step = __atomic_load_n(&g_step, __ATOMIC_ACQUIRE);
    if (step == IDLE || step >= DONE) return 0;
    double t = now_s();
    int cursor = (int16_t)MEM16(X2_CHG_CURSOR);
    if (busy) { stop(W_PLAYER); return 0; }
    g_reads++;
    int rested = g_reads > 2 && t - g_since > 0.05;   /* long enough for the game to have seen the pad as it is */
    if (step == ASKED) {
        int up = menu_girl();
        if ((up >= 0 && !settled() && t - g_since < 1) || (g_tries && !rested)) return 0;
        if (up == g_ask.who) go(OPENING, XI_L1);
        else if (up >= 0 && can(g_ask.who) == C_OTHER) g_was = up, g_turns = 1, go(SWITCHING, XI_Y);
        else stop(W_TURN);
        return g_hold;
    }
    if (step == SWITCHING || step == SWITCHED) {   /* on to her, past at most one other */
        int up = menu_girl();
        if (t - g_since > 1.5 || t - g_asked > 4) stop(W_TIME);
        else if (step == SWITCHING) { if ((int16_t)MEM16(X2_MENU_GIRL) != g_was) go(SWITCHED, 0); }
        else if (!rested || up < 0 || !settled()) ;
        else if (up == g_ask.who) go(OPENING, XI_L1);
        else if (g_turns < 2 && can(g_ask.who) == C_OTHER) g_was = up, g_turns++, go(SWITCHING, XI_Y);
        else stop(W_TURN);
        return g_hold;
    }
    /* confirming, her phase moves on by itself */
    if (step != CONFIRMING && !choosing(g_ask.who)) { stop(W_TURN); return 0; }
    if (t - g_since > 1.5 || t - g_asked > 4) { stop(step == OPENING && !MEM32(X2_CHG_UP) ? W_REFUSED : W_TIME); return 0; }
    switch (step) {
    case OPENING:
        if (MEM32(X2_CHG_UP) == 1) go(LISTED, 0);
        else if (!g_tries && t - g_since > 0.6) g_tries = 1, go(ASKED, 0);   /* lost after all: once more */
        break;
    case LISTED:                              /* it slides in; then the cursor is on her own place */
        if (!MEM32(X2_CHG_UP)) stop(W_TURN);
        else if (MEM32(X2_CHG_STATE) == 1 && rested) {
            if (!listed() || cursor != g_ask.from || MEM8(X2_CHG_SPECIAL)) stop(W_PLACE);
            else if (g_ask.kind == K_BACK) go(CONFIRMING, XI_CONFIRM);
            else if (g_ask.kind == K_NORMAL) go(MOVING, button(g_ask.dir));
            else if (MEM8(X2_CHG_READY)) go(MOVING, XI_R1);
            else stop(W_REFUSED);             /* the game says she has not worn them all */
        }
        break;
    case MOVING:
        if (!listed()) stop(W_TURN);
        else if (g_ask.kind == K_SPECIAL ? MEM8(X2_CHG_SPECIAL) : cursor != g_ask.from) go(MOVED, 0);
        break;
    case MOVED:
        if (!listed()) stop(W_TURN);
        else if (cursor != g_ask.to || !MEM8(X2_CHG_SPECIAL) == (g_ask.kind == K_SPECIAL)) stop(W_PLACE);
        else if (rested && !(g_ask.kind == K_SPECIAL && MEM32(X2_CHG_TURNING))) go(CONFIRMING, XI_CONFIRM);
        break;
    case CONFIRMING: {
        uint32_t q = X2_CHG_ASKED + 0x20u * (uint32_t)g_ask.who;
        if (MEM32(X2_CHG_STATE) == 1 && MEM32(X2_CHG_UP) == 1) {
            if (cursor != g_ask.to) stop(W_PLACE);
        } else if (MEM32(X2_CHG_COMMAND) == (0x5000u | (uint32_t)g_ask.job) && (int)MEM32(q) == g_ask.kind &&
                   (g_ask.kind == K_BACK || ((int)MEM32(q + 4) == g_ask.job && (int)MEM32(q + 8) == g_ask.to))) {
            fprintf(stderr, "[change] girl %d to dressphere %d, kind %d, place %d to %d, %.2f s\n", g_ask.who, g_ask.job, g_ask.kind, g_ask.from, g_ask.to, t - g_asked);
            go(DONE, 0);
        } else stop(W_OTHER);
        break;
    }
    }
    return g_hold;
}

/* The panel asks. from/to: places on her grid, job: the dressphere there, dir: the direction bits that
 * take the cursor there (X2Data.Grid.press). kind 1: her special one, 2: back from it, both with from and
 * to the place she is on and no dir. 1 taken. */
int ffx_change_ask(int who, int grid, int from, int to, int job, int dir, int kind) {
    int step = __atomic_load_n(&g_step, __ATOMIC_ACQUIRE);
    if (!enabled() || (step != IDLE && step < DONE)) return 0;
    if (who < 0 || who > 2 || grid < 0 || grid > 63 || from < 0 || from > 15 || to < 0 || to > 15 ||
        job < 1 || job > 31 || kind < K_NORMAL || kind > K_BACK) return 0;
    if (kind == K_NORMAL ? from == to || dir < 1 || dir > 12 : from != to) return 0;
    int c = can(who);
    if (c != C_YES && c != C_OTHER) return 0;
    g_ask.who = who, g_ask.grid = grid, g_ask.from = from, g_ask.to = to, g_ask.job = shared(job), g_ask.dir = dir, g_ask.kind = kind;
    g_why = W_NONE, g_tries = 0, g_asked = now_s();
    go(ASKED, 0);
    return 1;
}

/* -1 off; else the step (0 idle, 1..8 working, 9 done, 10 stopped) | why << 4 | can() of each girl << 8, 12, 16 */
int ffx_change_state(void) {
    if (!enabled()) return -1;
    /* the pad unread (paused, or away): it must not press later */
    int step = __atomic_load_n(&g_step, __ATOMIC_ACQUIRE);
    if (step != IDLE && step < DONE && now_s() - g_asked > 5) { g_why = W_TIME; go(STOPPED, 0); step = STOPPED; }
    return step | g_why << 4 | can(0) << 8 | can(1) << 12 | can(2) << 16;
}
