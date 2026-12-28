/* ffx_face.c - faces of modded characters that carry more bones than the game's own moves drive.
 *
 * Mods such as the PS2 faces put a field character on a bigger skeleton (its cutscene one, with face
 * bones). The game's field and battle moves know the smaller one only: the channels of all bones behind
 * it stay 0, and a blend between two moves writes those zeros to the bones, size included, so that the
 * face shrinks to a point. On the PC the mod's own DLL mends that; it can't run here. This does it in
 * our own way: before each game step, the channels no move drives get the skeleton's rest pose.
 *
 * What the face does comes from the mod's text file (modules/restoreps2/NAME.rig in the app's folder):
 *   character N             the model it is for
 *   cut_bones N             how many bones the bigger skeleton has
 *   face FIRST COUNT ...    where the face's bones are (the numbers behind that are not used here)
 *   patches E S P...        the face's picture animation E in state S shows pictures P, one a frame
 *   bones P (I 9 floats)... picture P as a pose: bone FIRST+I moved, turned (radians) and sized by so much
 * The game still runs the old face's picture animation (blinks, the mouth); its state picks the pose.
 *
 * On only with the mods (FFX_MODS=1), in FFX, and only for a character whose model has cut_bones bones.
 * Writes nothing but channels that no move uses. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "win32hle.h"
#include "ffx_addr.h"
#include "ffx_modules.h"

const char *ffx_mods_rigs(void);       /* ffx_files.c */

#ifndef _WIN32
#include <dirent.h>

#define MAX_RIG  16
#define MAX_POSE 64                    /* the PS2 Tidus has pictures up to 22, 29 bones in one and 16 animations */
#define MAX_MOVE 64
#define MAX_ANIM 64
#define EASE     (1 / 3.0f)            /* a pose is reached in so much a step */
#define TWO_PI   6.2831853f

typedef struct { int bone; float v[9]; } move_t;                /* v: place, turn, size */
typedef struct {
    int who, bones, first, count;
    struct { int entry, state, n, pic[8]; } anim[MAX_ANIM];
    int nanim, nmove[MAX_POSE];
    move_t move[MAX_POSE][MAX_MOVE];
    float w[MAX_POSE];                                          /* how far each pose is on now */
    int told;
} rig_t;
static rig_t *g_rig;
static int g_nrig;

static int ok(uint32_t va) { return va >= 0x10000u && va < 0x7FFF0000u; }
static float f32(uint32_t va) { float f; uint32_t v = MEM32(va); memcpy(&f, &v, 4); return f; }
static void put(uint32_t va, float f) { uint32_t v; memcpy(&v, &f, 4); MEM32(va) = v; }

static int number(char **p, float *f) {
    char *e;
    *f = strtof(*p, &e);
    if (e == *p || !isfinite(*f)) return 0;
    *p = e;
    return 1;
}
static int whole(char **p, int *i) { float f; if (!number(p, &f) || fabsf(f) > 65535) return 0; *i = (int)f; return 1; }

static int read_rig(const char *path, rig_t *r) {
    FILE *f = fopen(path, "r");
    static char line[16384];
    if (!f) return 0;
    memset(r, 0, sizeof *r);
    int good = 1, head = 0;
    while (good && fgets(line, sizeof line, f)) {
        char *p = line, key[24];
        int n = 0;
        if (*p == '#' || sscanf(p, "%23s%n", key, &n) != 1) continue;
        p += n;
        if (!strcmp(key, "restoreps2-rig")) { int v; good = whole(&p, &v) && v == 1; head = 1; }
        else if (!strcmp(key, "character")) good = whole(&p, &r->who);
        else if (!strcmp(key, "cut_bones")) good = whole(&p, &r->bones);
        else if (!strcmp(key, "face")) good = whole(&p, &r->first) && whole(&p, &r->count);
        else if (!strcmp(key, "patches")) {
            int k = r->nanim, v;
            good = k < MAX_ANIM && whole(&p, &r->anim[k].entry) && whole(&p, &r->anim[k].state) && r->anim[k].entry >= 0 && r->anim[k].entry < 32;
            while (good && r->anim[k].n < 8 && whole(&p, &v)) r->anim[k].pic[r->anim[k].n++] = v;
            r->nanim += good && r->anim[k].n;
        } else if (!strcmp(key, "bones")) {
            int pic, b;
            good = whole(&p, &pic) && pic >= 0 && pic < MAX_POSE;
            while (good && r->nmove[pic] < MAX_MOVE && whole(&p, &b)) {
                move_t *m = &r->move[pic][r->nmove[pic]];
                m->bone = b;
                for (int i = 0; i < 9; i++) good = good && number(&p, &m->v[i]);
                good = good && b >= 0 && b < r->count;
                r->nmove[pic] += good;
            }
            if (good && r->nmove[pic] == MAX_MOVE && whole(&p, &b)) good = 0;       /* more than fits: say so, not half a face */
        }
    }
    fclose(f);
    if (!good) fprintf(stderr, "[face] stopped at the line: %.60s\n", line);
    return good && head && r->who > 0 && r->bones > 0 && r->bones <= 1024 && r->first >= 0 && r->count >= 0 && r->first + r->count <= r->bones;
}

static void load_from(const char *dir) {
    char p[1400];
    DIR *d = opendir(dir);
    if (!d) return;
    if (!g_rig) g_rig = calloc(MAX_RIG, sizeof *g_rig);
    for (struct dirent *e; g_rig && g_nrig < MAX_RIG && (e = readdir(d));) {
        size_t n = strlen(e->d_name);
        if (n < 5 || strcmp(e->d_name + n - 4, ".rig")) continue;
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        rig_t *r = &g_rig[g_nrig];
        int good = read_rig(p, r);
        fprintf(stderr, "[face] %s: %s, character %d, %d bones, face %d-%d\n", e->d_name, good ? "read" : "not understood", r->who, r->bones,
                r->first, r->first + r->count - 1);
        for (int i = 0; good && i < g_nrig; i++) if (g_rig[i].who == r->who) good = 0;   /* the upper mod's counts */
        g_nrig += good;
    }
    closedir(d);
}

/* the folders of the mods that are on, a line each */
static void load(const char *d) {
    const char *e;
    char one[1100];
    for (; *d; d = *e ? e + 1 : e) {
        e = strchr(d, '\n');
        if (!e) e = d + strlen(d);
        if (e > d && snprintf(one, sizeof one, "%.*s", (int)(e - d), d) < (int)sizeof one) load_from(one);
    }
}

/* The pictures the old face shows now: the eyes' and the mouth's, -1 for none. */
static void pictures(const rig_t *r, uint32_t chr, int pic[2]) {
    uint32_t i = MEM32(chr + 0x700), a = TEX_ANIM + 0x30 * i;
    pic[0] = pic[1] = -1;
    if (!MEM32(chr + 0x6FC) || i >= 64 || !ok(MEM32(a)) || !ok(MEM32(a + 4)) || MEM8(a + 0xD) != 1) return;
    uint32_t work = MEM32(a + 4), own = MEM32(a + 8);
    const uint32_t state[4] = { 1, 2, 0x15, own };              /* the game's order; the last one counts */
    int eyes = -1;                                              /* the pictures of state 2, the blink, are the eyes' */
    for (int k = 0; k < r->nanim; k++) if (r->anim[k].state == 2) eyes = k;
    for (int s = 0; s < 4; s++) {
        if (state[s] >= 32 || MEM8(a + 0xF + state[s]) & 2 || (s < 3 && own == state[s])) continue;
        for (int k = 0; k < r->nanim; k++) {
            if (r->anim[k].state != (int)state[s]) continue;
            uint32_t f = MEM32(work + 0xC + 0x34 * (uint32_t)r->anim[k].entry);
            int p = r->anim[k].pic[f < (uint32_t)r->anim[k].n ? f : (uint32_t)r->anim[k].n - 1], mouth = 1;
            for (int j = 0; eyes >= 0 && j < r->anim[eyes].n; j++) if (r->anim[eyes].pic[j] == p) mouth = 0;
            pic[mouth] = p;
        }
    }
}

/* One channel: 0x2C bytes, nine a bone (turn, place, size). +0x1C the value to reach, +0x20 the value now,
 * +0x28 new. */
static void channel(uint32_t at, float v) { put(at + 0x1C, v), put(at + 0x20, v), MEM8(at + 0x28) = 1; }

static void one(rig_t *r, uint32_t chr) {
    uint32_t model = MEM32(chr + 0x1C0), blk = MEM32(chr + 0x1C4), chan = MEM32(chr + 0x748);
    if (!ok(model) || !ok(blk) || !ok(chan) || MEM16(model + 0xA) != r->bones || !ok(MEM32(model + 0x1C))) return;
    /* the bones the character's own moves drive: the list the model carries under its own number */
    uint32_t lists = MEM32(blk + 0x114), list = 0;
    int nl = (int16_t)MEM16(blk + 0x110);
    if ((int)(MEM32(chr + 0x72C) >> 16 & 0xFFFF) != r->who || !ok(lists)) return;   /* a cutscene's move drives them all */
    for (int i = 0; i < nl && i < 64; i++) { uint32_t l = MEM32(lists + 4 * i); if (ok(l) && MEM16(l) == r->who) list = l; }
    if (!list) return;
    static uint8_t driven[1024];
    int n = MEM16(list + 2);
    memset(driven, 0, sizeof driven);
    /* without the list in use, channel and bone have the same number */
    for (int i = 0; i < n && i < r->bones; i++) { uint32_t b = MEM32(chr + 0x758) ? MEM16(list + 8 + 2 * i) : (uint32_t)i; if (b < 1024) driven[b] = 1; }

    int pic[2];
    pictures(r, chr, pic);
    for (int p = 0; p < MAX_POSE; p++) {
        float to = p == pic[0] || p == pic[1], d = to - r->w[p];
        r->w[p] = fabsf(d) <= EASE ? to : r->w[p] + (d > 0 ? EASE : -EASE);
    }
    float size = f32(blk + 0x38) * 0.001f * 4096;
    if (!(fabsf(size) > 1e-6f)) return;
    uint32_t bones = MEM32(model + 0x1C);
    int set = 0;
    for (int b = 0; b < r->bones; b++) {
        if (driven[b]) continue;
        float v[9];                                             /* place, turn, size */
        uint32_t t = bones + 20 * (uint32_t)b, c = chan + 0x18C * (uint32_t)b;
        for (int i = 0; i < 3; i++) {
            v[3 + i] = (float)(int16_t)MEM16(t + 2 + 2 * i) / 100 * (TWO_PI / 360);
            v[i] = (float)(int16_t)MEM16(t + 8 + 2 * i) / 1000;
            v[6 + i] = (float)(int16_t)MEM16(t + 14 + 2 * i) / 4096;
        }
        for (int p = 0; p < MAX_POSE; p++)
            for (int k = 0; r->w[p] > 0 && k < r->nmove[p]; k++)
                if (r->first + r->move[p][k].bone == b) for (int i = 0; i < 9; i++) v[i] += r->move[p][k].v[i] * r->w[p];
        for (int i = 0; i < 3; i++) {
            channel(c + 0x2C * i, v[3 + i] / TWO_PI);
            channel(c + 0x2C * (3 + i), v[i] / size);
            channel(c + 0x2C * (6 + i), v[6 + i]);
        }
        set++;
    }
    int now = 1 + pic[0] + 1 + 32 * (pic[1] + 1);
    static int trace = -1;
    if (trace < 0) trace = getenv("FFX_FACE_TRACE") != NULL;
    if (!r->told || (trace && r->told != now))
        fprintf(stderr, "[face] character %d: %d bones held, size %.4f, eyes %d, mouth %d\n", r->who, set, size, pic[0], pic[1]);
    r->told = now;
}

/* before each game step, on the game's thread (ffx_turbo.c) */
void ffx_face_step(void) {
    static int on = -1;
    if (on < 0) {
        const char *e = getenv("FFX_MODS");
        on = e && *e == '1' && ffx_is_ffx();
        if (on) {
            const char *dirs = ffx_mods_rigs();
            if (!dirs) { on = -1; return; }                 /* the archive has not been opened yet */
            load(dirs), on = g_nrig > 0;
        }
    }
    if (!on) return;
    uint32_t n = MEM32(CHR_COUNT), at = MEM32(CHR_ARRAY);
    if (!ok(at) || n > 512) return;
    for (uint32_t i = 0; i < n; i++, at += 0x880) {
        if (!MEM8(at + 2)) continue;
        for (int k = 0; k < g_nrig; k++) if (MEM16(at) == g_rig[k].who) one(&g_rig[k], at);
    }
}
#else
void ffx_face_step(void) {}
#endif
