/* Turbo and intro skip for FFX, ported from wwwroot's "FFX Cutscene Skip & Turbo" (MIT,
 * https://github.com/wwwroot/FFX-Cutscene-Skip-Turbo; ACKNOWLEDGMENTS.md). Its findings, for the
 * Steam FFX.exe, hold for the GOG one at the same addresses (checked 2026-12-13):
 *  - 0x820AE0, the frame's time step f(float dt): Turbo multiplies dt, so the game runs that
 *    much faster without drawing more frames;
 *  - 0x81FD30 says whether a longer time step may run more than one game step in a frame. The
 *    game answers no at a list of story moments and rooms (Kilika's woods is one, seen on the Thor
 *    2026-12-24), where Turbo then did nothing. Its own speed booster passes the list by
 *    (0x6F7330), and so does Turbo;
 *  - 0x70ADD0, dialogue and voice advance (thiscall, ret 8): while Turbo is on, it returns 0 at
 *    once, which fast-forwards text boxes and voiced lines;
 *  - 0x660400 reads the opening-logos flag at 0xCCB9C2: cleared, the logos are skipped;
 *  - battle (0x112A8E0, 0x112A8E4) and movie (0x112A008; the player at 0xCDED3C, +0x6D0) state:
 *    Turbo stands aside in movies (no torn movies). In battles the frame's clock still runs fast
 *    (for grinding; FFX_TURBO_BATTLE=0, the start screen's "Turbo in battles: Off", stops that),
 *    but battle text is never fast-forwarded: the mod stood aside there for stuck turns.
 * The functions are wrapped by tools/lift.py (HOOKS); the wrappers call the hooks here.
 *
 * Holding R2 fast-forwards: 8x and the dialogue advance, Turbo on or off, outside battles and movies
 * (a scene plays out in full, so every story flag is still set, only quickly).
 *
 * Select (Back) + X toggles Turbo. Environment: FFX_TURBO_SPEED (default 8), FFX_SKIP_INTRO
 * (default 1; 0 keeps the logos). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "win32hle.h"
#include "ffx_addr.h"

void (*HOOK_FRAME_STEP)(void (*lifted)(void));
void (*HOOK_DIALOG_ADVANCE)(void (*lifted)(void));
void (*HOOK_MULTI_STEP)(void (*lifted)(void));

static int g_ffx;                 /* FFX.exe, checked */
static int g_skip_intro;
static float g_speed = 8.0f;
static volatile int g_turbo;      /* toggled by the pad */
volatile int ffx_turbo_shown;     /* Turbo on and in effect now (the Android badge reads it) */

static int in_battle(void) { return MEM8(BATTLE_MAIN) != 0 || MEM8(BATTLE_PHASE) != 0; }
static int in_movie(void) {
    if (MEM32(MOVIE_PLAY)) return 1;
    uint32_t v = MEM32(VIDEO_PLAYER);
    return v && MEM8(v + VIDEO_ACTIVE) != 0;
}
static int g_battle = 1;          /* FFX_TURBO_BATTLE (default 1): the clock runs fast in battles too */
static int active(void) { return g_turbo && !in_battle() && !in_movie(); }
uint8_t ffx_pad_rt(void);   /* ffx_xinput.c */
#define FF_SPEED 8.0f
/* R2 held: fast-forward, whatever Turbo is set to; never in battles or movies */
static int ff(void) { return ffx_pad_rt() > 128 && !in_battle() && !in_movie(); }
/* the frame's time step: in battles too when asked (grinding); never in movies */
static int clock_active(void) { return g_turbo && !in_movie() && (g_battle || !in_battle()); }

/* ffx_extra.c: the 60 fps measuring test, off unless FFX_EXTRA is set */
void ffx_extra_pre(int calm);
void ffx_extra_post(void);
void ffx_face_step(void);     /* ffx_face.c: faces of modded characters */

/* f(float dt), cdecl: the argument is the caller's slot, scaled in place */
static int g_trace;   /* FFX_TURBO_TRACE=1: the hooks' calls, now and then */
static unsigned g_ntime, g_ndialog;
static void h_time(void (*lifted)(void)) {
    if (g_trace && ++g_ntime % 150 == 1) {
        float d; memcpy(&d, hle_ptr(g_esp + 4), 4);
        fprintf(stderr, "[turbo] time #%u dt %f active %d battle %u/%u movie %u dialog calls %u\n", g_ntime, d, active(),
                MEM8(BATTLE_MAIN), MEM8(BATTLE_PHASE), MEM32(MOVIE_PLAY), g_ndialog);
    }
    int fast = ff();
    if (fast || clock_active()) {
        float dt;
        memcpy(&dt, hle_ptr(g_esp + 4), 4);
        dt *= fast ? (g_speed > FF_SPEED ? g_speed : FF_SPEED) : g_speed;
        memcpy(hle_ptr(g_esp + 4), &dt, 4);
    }
    ffx_face_step();
    ffx_extra_pre(!fast && !g_turbo && !in_movie());
    lifted();
    ffx_extra_post();
}

/* f(): 1 when several steps may run in a frame */
static void h_multi(void (*lifted)(void)) {
    if (clock_active() || ff()) { RET(1, 0); }
    lifted();
}

/* thiscall f(op, arg), ret 8: done at once while Turbo is on */
static void h_dialog(void (*lifted)(void)) {
    g_ndialog++;
    if (active() || ff()) { RET(0, 2); }
    lifted();
}

void ffx_turbo_toggle(void) {
    if (!g_ffx) return;
    g_turbo = !g_turbo;
    fprintf(stderr, "[turbo] %s (%.1fx)\n", g_turbo ? "on" : "off", g_speed);
}

/* Shared AP (FFX_SHARED_AP=1; the start screen's option, a cheat, off by default). The game adds up a fight's AP for
 * everyone and at its end takes it back from whoever did not act, or is KO'd. During a fight this marks
 * everyone who is in the party now as having acted (0x2310EC4) and as on the results (0x2310EA0): then the game's own
 * rules do the rest, so the KO'd still get none and weapon abilities such as Double AP count. The marks were found by
 * Kaldaien's UnX (MIT); the game clears them itself before each fight. */
#define AP_LISTED 0x02310EA0u     /* u8 by character: on the results, one more battle fought */
#define AP_EARNS  0x02310EC4u     /* u8 by character: acted */
#define PLY_STATE(i) (0x01132088u + (i) * 0x94u)   /* 0 never met, 0x10 not here now, else in the party */
static int g_shared_ap;
static void shared_ap(void) {
    if (!in_battle()) return;
    for (uint32_t i = 0; i < 7; i++) {        /* Tidus .. Rikku */
        uint32_t s = MEM8(PLY_STATE(i));
        if (s == 0 || s == 0x10) continue;
        if (!MEM8(AP_LISTED + i)) MEM8(AP_LISTED + i) = 2;
        if (!MEM8(AP_EARNS + i)) MEM8(AP_EARNS + i) = 1;
    }
}

/* every present */
void ffx_turbo_poll(void) {
    static int state;   /* 0 unknown, 1 off (not FFX.exe), 2 on */
    if (state == 0) {
        if (!ffx_is_ffx()) { state = 1; return; }
        const char *e = getenv("FFX_TURBO_SPEED"), *i = getenv("FFX_SKIP_INTRO");
        if (e && atof(e) >= 1.0) g_speed = (float)atof(e);
        g_skip_intro = !(i && *i == '0');
        g_trace = getenv("FFX_TURBO_TRACE") != NULL;
        const char *b = getenv("FFX_TURBO_BATTLE");
        g_battle = !(b && *b == '0');
        const char *ap = getenv("FFX_SHARED_AP");
        g_shared_ap = ap && *ap == '1';
        if (g_shared_ap) fprintf(stderr, "[ap] shared by the whole party\n");
        HOOK_FRAME_STEP = h_time;
        HOOK_DIALOG_ADVANCE = h_dialog;
        HOOK_MULTI_STEP = h_multi;
        g_ffx = 1;
        state = 2;
        fprintf(stderr, "[turbo] ready: Select+X, %.1fx; in battles %s; intro logos %s\n", g_speed, g_battle ? "too" : "not",
                g_skip_intro ? "skipped" : "kept");
    }
    if (state != 2) return;
    if (g_shared_ap) shared_ap();
    if (g_skip_intro && MEM8(OPENING_FLAG)) MEM8(OPENING_FLAG) = 0;
    ffx_turbo_shown = clock_active() || ff();
}
