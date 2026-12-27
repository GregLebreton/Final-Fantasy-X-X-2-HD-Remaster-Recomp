/* ffx_map.c - FFX's mini-map for the Thor's bottom screen (BattlePanel's Map page).
 *
 * The game draws its field mini-map from a small mesh of the area's paths and from the field
 * script's markers. This reads both, once a frame on the game's thread and only while the page is
 * shown, into copies the panel takes; it calls nothing of the game and writes nothing to it.
 *   mesh:    [YN_MAP_SYSTEM] -> +4 the guide -> +0 the map's own model, else +8 (made from the
 *            walk mesh). Model +0x14 -> the mesh, +0x90/+0xA8 its smallest x and largest z,
 *            +0xC0 the matrix that makes the field's own units of it.
 *            Mesh: +8 vertices (3 x i16), +0x12 their count, packets from +0x20: +1 type, +2 count,
 *            0x10 bytes, then the triangles, of type 0 0x14 bytes each with three u16 at +0xC.
 *   markers: the script's tag table in the event ([ctrl +0x48], its header at +0x2C, table at +0x18):
 *            u32 count, then u32 flags, u16 worker each. A worker may set its own flags at +0xBC.
 *   chests:  the area's script, read once an area: where it hands out a treasure (call 0x15B, its number just
 *            before) it then sets the bit in the save that says so. Whoever's script that is stands where the
 *            chest or person is; model 0x5002 and its like are chests. No list of them is kept anywhere here.
 * Source: ffx-rust's names and notes for rcbgGuideUpdateEx and AtelGetGuideMapActorInfo
 *, checked against the game's code and on the Thor. */
#include <math.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "win32hle.h"
#include "ffx_addr.h"
#include "ffx_modules.h"

void ffx_hud_text(uint32_t va, char *out, size_t cap);      /* ffx_hud.c */

#define MAX_TRI  8000
#define MAX_MARK 48
#define HEAD     10
#define MARK     8
#define STEP     15      /* the mesh is looked at every so many frames: an area's never changes */

static atomic_int g_want, g_lock;      /* frames left to read for; 1 while a copy is made */
static float g_live[HEAD + MARK * MAX_MARK], g_tri[6 * MAX_TRI];
static int g_ntri, g_serial;
static uint8_t g_fog[512];

#define MAX_PLACE 32
#define PLACE    10                    /* x, z, 1 chest 2 person, 1 there, got, of, up to four treasures' numbers */
typedef struct { uint16_t who, model, n, id[4], mask[4]; uint32_t at[4]; } place_t;
static place_t s_place[MAX_PLACE];     /* the game's thread's own */
static int s_nplace;
static float g_chest[PLACE * MAX_PLACE];
static int g_nchest;
static char g_name[64];

static int ok(uint32_t va) { return va >= 0x10000u && va < 0x7FFF0000u; }
static float f32(uint32_t va) { float f; uint32_t v = MEM32(va); memcpy(&f, &v, 4); return isfinite(f) ? f : 0; }

/* the i-th worker of the field script (its lookup by number): five kinds in one block, each of its size */
static uint32_t worker(uint32_t i) {
    uint32_t base = MEM32(ATEL_CTRL + 0x1C), n = MEM16(ATEL_CTRL + 0x10);
    uint32_t c = MEM16(ATEL_CTRL + 0x14), b = MEM16(ATEL_CTRL + 0x16), d = MEM16(ATEL_CTRL + 0x18);
    int a = (int)MEM16(ATEL_CTRL + 0x0C) - (int)(b + c + d);
    if (!ok(base) || i >= n || a < 0) return 0;
    if (i < (uint32_t)a) return base + i * 0xB58;
    base += a * 0xB58, i -= a;
    if (i < b) return base + i * 0x558;
    base += b * 0x558, i -= b;
    if (i < c) return base + i * 0x5B8;
    base += c * 0x5B8, i -= c;
    if (i < d) return base + i * 0x2E8;
    return base + d * 0x2E8 + (i - d) * 0x30;
}

static int marker(uint32_t event, uint32_t tab, uint32_t i, float *o) {
    uint32_t who = MEM16(event + tab + i * 8 + 8), flags = MEM32(event + tab + i * 8 + 4), w = worker(who);
    if (!ok(w) || !(MEM16(w + 0x36) >> 11 & 1) || !ok(MEM32(w))) return 0;
    if (MEM32(w + 0xBC) & 0x80000000u) flags = MEM32(w + 0xBC) & 0x7FFFFFFFu;
    if ((MEM8(ATEL_CTRL + 2) & 0x80) && who == MEM16(ATEL_CTRL + 0x0A)) flags |= 0x800;
    if (!flags) return 0;
    int kind = MEM8(MEM32(w));
    if (kind == 4) return 0;
    uint32_t p = w + (kind == 5 || kind == 6 ? 0x284 : 0x558);
    float x = f32(p), z = f32(p + 8), x1 = x, z1 = z;
    if (kind == 2 || kind == 5) x1 = f32(p + 0x30), z1 = f32(p + 0x38);
    o[0] = (float)flags;               /* under 2^24: exact */
    o[1] = (x + x1) / 2, o[2] = (z + z1) / 2;
    o[3] = kind == 2 || kind == 3 || kind == 5 || kind == 6 ? 0 : f32(p + 0x34);
    o[4] = x, o[5] = z, o[6] = x1, o[7] = z1;
    return 1;
}

/* the mesh's triangles in the field's units into t (6 floats each); their count */
static int mesh(uint32_t model, float *t) {
    uint32_t m = MEM32(model + 0x14);
    if (!ok(m)) return 0;
    uint32_t v = m + MEM32(m + 8), nv = MEM16(m + 0x12), q = m + 0x20;
    int n = 0, packets = (int16_t)MEM16(m + 0x10);
    float k[16];
    for (int i = 0; i < 16; i++) k[i] = f32(model + 0xC0 + 4 * i);
    if (!nv || MEM32(m + 8) > 0x200000) return 0;
    while (packets-- > 0 && MEM16(q) != 0xFFFF) {
        int c = (int16_t)MEM16(q + 2);
        if (MEM8(q + 1) != 0 || c < 0) break;      /* only plain triangles are known here */
        for (int i = 0; i < c && n < MAX_TRI; i++) {
            uint32_t e = q + 0x10 + i * 0x14 + 0xC;
            int good = 1;
            for (int j = 0; j < 3; j++) {
                uint32_t id = MEM16(e + 2 * j);
                if (id >= nv) { good = 0; break; }
                float x = (int16_t)MEM16(v + 6 * id), y = (int16_t)MEM16(v + 6 * id + 2), z = (int16_t)MEM16(v + 6 * id + 4);
                t[6 * n + 2 * j] = x * k[0] + y * k[4] + z * k[8] + k[12];
                t[6 * n + 2 * j + 1] = x * k[2] + y * k[6] + z * k[10] + k[14];
            }
            n += good;
        }
        q += 0x10 + c * 0x14;
    }
    return n;
}

/* one step of the field script at c: its number, and the 16 bits after it from 0x80 on */
static uint32_t op(uint32_t c, uint32_t *v) {
    uint32_t o = MEM8(c);
    *v = o >= 0x80 ? (uint32_t)MEM8(c + 1) | (uint32_t)MEM8(c + 2) << 8 : 0;
    return o;
}
#define LEN(o) ((o) >= 0x80 ? 3u : 1u)

/* whose script the step at offset a is: the last entry point at or before it */
static int owner(uint32_t ev, uint32_t n, uint32_t a) {
    uint32_t best = 0;
    int who = -1;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t h = MEM32(ev + 0x38 + 4 * i);
        if (!h || h > 0x400000) continue;
        uint32_t ne = MEM16(ev + h + 8), eo = MEM32(ev + h + 32);
        if (eo > 0x400000) continue;
        for (uint32_t k = 0; k < ne; k++) {
            uint32_t e = MEM32(ev + eo + 4 * k);
            if (e <= a && (who < 0 || e >= best)) best = e, who = (int)i;
        }
    }
    return who;
}

static void treasures(uint32_t ev) {
    uint32_t size = MEM32(ev), code = MEM32(ev + 0x30), n = MEM16(ev + 0x34), h0 = MEM32(ev + 0x38);
    s_nplace = 0;
    if (!size || size > 0x200000 || code > 0x400000 || !n || n > 256 || !h0 || h0 > 0x400000) return;
    uint32_t nv = MEM16(ev + h0 + 2), vo = MEM32(ev + h0 + 20);
    if (vo > 0x400000) return;
    code += ev;
    uint32_t o1 = 0, v1 = 0, o, v;             /* the step before */
    for (uint32_t a = 0; a < size && s_nplace < MAX_PLACE; a += LEN(o), o1 = o, v1 = v) {
        o = op(code + a, &v);
        if (o != 0xD8 || v != 0x15B || o1 != 0xAE || v1 == 421) continue;   /* 421: its bit is set in saves that were never there */
        /* its bit: "variable | number" put back into the same variable, within the next steps */
        uint32_t so[48], sv[48], m = 0;
        for (uint32_t b = a + 3; m < 48 && b < size; m++) so[m] = op(code + b, &sv[m]), b += LEN(so[m]);
        for (uint32_t j = 0; j + 3 < m; j++) {
            if (so[j] == 0xD8 && sv[j] == 0x15B) break;
            if ((so[j] != 0xA2 && so[j] != 0x9F) || so[j + 1] != 0xAE || so[j + 2] != 0x03
                    || (so[j + 3] != 0xA3 && so[j + 3] != 0xA0) || sv[j] != sv[j + 3] || sv[j] >= nv) continue;
            uint32_t var = MEM32(ev + vo + 8 * sv[j]), k = 0;
            if (so[j] == 0xA2) {
                uint32_t p = j ? j - 1 : 0;
                if (so[p] == 0x2B && p) p--;
                if (!j || so[p] != 0xAE) break;
                k = sv[p];
            }
            uint32_t at = (var & 0xFFFFFF) + k;
            int who = owner(ev, n, a);
            if (var >> 24 > 1 || at > 0x4000 || !sv[j + 1] || sv[j + 1] > 0xFF || who < 0) break;
            place_t *pl = NULL;
            for (int i = 0; i < s_nplace; i++) if (s_place[i].who == who) pl = &s_place[i];
            if (!pl) pl = &s_place[s_nplace++], memset(pl, 0, sizeof *pl), pl->who = (uint16_t)who;
            int known = 0;
            for (int i = 0; i < pl->n; i++) known |= pl->at[i] == at && pl->mask[i] == sv[j + 1];
            if (!known && pl->n < 4) pl->id[pl->n] = (uint16_t)v1, pl->at[pl->n] = at, pl->mask[pl->n++] = (uint16_t)sv[j + 1];
            break;
        }
    }
    if (!s_nplace) return;
    o1 = v1 = 0;                                 /* their models: call 1 with the number before it */
    for (uint32_t a = 0; a < size; a += LEN(o), o1 = o, v1 = v) {
        o = op(code + a, &v);
        if ((o != 0xB5 && o != 0xD8) || v != 1 || o1 != 0xAE) continue;
        int who = owner(ev, n, a);
        for (int i = 0; i < s_nplace; i++) if (s_place[i].who == who && !s_place[i].model) s_place[i].model = (uint16_t)v1;
    }
}

/* the area's treasures as they are now */
static int chests(float *o) {
    int n = 0;
    for (int i = 0; i < s_nplace; i++) {
        place_t *p = &s_place[i];
        uint32_t w = worker(p->who);
        if (!p->model || !ok(w) || !ok(MEM32(w))) continue;
        int kind = MEM8(MEM32(w));
        if (kind >= 2 && kind <= 6) continue;    /* not one that stands somewhere */
        float x = f32(w + 0x558), z = f32(w + 0x560);
        if (x == 0 && z == 0) continue;
        float *q = o + PLACE * n++;
        q[0] = x, q[1] = z, q[2] = p->model >> 12 == 5 ? 1 : 2, q[3] = MEM16(w + 0x36) >> 11 & 1, q[4] = 0, q[5] = p->n;
        for (int k = 0; k < 4; k++) q[6 + k] = -1;
        for (int k = 0; k < p->n; k++) q[4] += (MEM8(SAVE_DATA + 0x1EC + p->at[k]) & p->mask[k]) != 0, q[6 + k] = p->id[k];
    }
    return n;
}

/* the area's name as the save screen gives it (AtelGetSaveDic, AtelGetSaveDicName) */
static void place(char *out, size_t cap) {
    uint32_t id = MEM16(SAVE_DATA + (MEM8(SAVE_DATA + 0xD6) ? 0xD4 : 0x0E)), dic = MEM32(MACRO_DIC);
    out[0] = 0;
    if (!ok(dic)) return;
    uint32_t t = MEM32(dic + 0x2C);
    if (!ok(t) || id >= (uint32_t)MEM16(t) >> 2) return;
    ffx_hud_text(t + MEM16(t + 4 * id), out, cap);
}

void ffx_map_poll(void) {
    static unsigned frame;
    static uint32_t seen[4];
    static float tri[6 * MAX_TRI], c[PLACE * MAX_PLACE];
    static uint32_t read_for[3];
    int want = atomic_load(&g_want);
    if (want <= 0 || !ffx_modules_up() || !ffx_is_ffx()) return;
    atomic_fetch_sub(&g_want, 1);

    float o[HEAD + MARK * MAX_MARK] = { 0 };
    int n = 0, nt = -1, nc = 0;
    uint32_t sys = MEM32(YN_MAP_SYSTEM), guide = ok(sys) ? MEM32(sys + 4) : 0, model = 0;
    uint32_t map = ok(sys) ? MEM32(sys) : 0, scene = ok(map) ? MEM32(map + 8) : 0;
    uint32_t event = (MEM8(ATEL_CTRL) & 1) ? MEM32(ATEL_CTRL + 0x48) : 0;
    if (ok(guide) && !MEM8(BATTLE_MAIN)) model = ok(MEM32(guide)) ? MEM32(guide) : MEM32(guide + 8);
    if (ok(model) && ok(event)) {
        uint32_t head = MEM32(event + 0x2C);
        o[0] = 1;
        /* how high the game's view stands over the map: by the map's size, but never above a limit,
         * which nearly every map reaches */
        float size = (float)MEM32(GUIDE_SIZE) / 256, most = f32(guide + 0x6C);
        o[2] = size > 0.05f && size < 8 ? f32(guide + 0x60) * 4 / size : most;
        if (most > 1 && o[2] > most) o[2] = most;
        o[5] = MEM32(GUIDE_ON) ? (float)(MEM32(GUIDE_FLAGS) & 0xFFFF) : -1;
        o[7] = f32(model + 0x90) * 10, o[8] = f32(model + 0xA8) * 10;
        if (head && head < 0x1000000) {
            uint32_t ang = MEM32(event + head + 0x3C), tab = MEM32(event + head + 0x18);
            int shown = ok(scene) ? (int16_t)MEM16(scene + 0x1A) : 0;
            o[1] = ang && shown >= 0 && shown < 16 ? f32(event + ang + 0x44 + 4 * shown) : f32(event + head + 0x14);
            uint32_t c = tab && tab < 0x1000000 ? MEM32(event + tab) : 0;
            for (uint32_t i = 0; i < c && c < 256 && n < MAX_MARK; i++) n += marker(event, tab, i, o + HEAD + MARK * n);
        }
        uint32_t it[3] = { event, MEM32(SCENE), MEM32(event) ^ MEM32(event + 0x30) };
        if (memcmp(it, read_for, sizeof it)) treasures(event), memcpy(read_for, it, sizeof it);
        nc = chests(c);
        uint32_t m = MEM32(model + 0x14);
        uint32_t now[4] = { model, m, MEM32(SCENE), ok(m) ? MEM32(m + 0x10) ^ MEM32(m + 0x2C) : 0 };
        if (memcmp(now, seen, sizeof now) || !g_ntri) {
            if (frame % STEP == 0 || memcmp(now, seen, sizeof now)) nt = mesh(model, tri);
            memcpy(seen, now, sizeof seen);
        }
    }
    frame++;
    int free_ = 0;
    if (!atomic_compare_exchange_strong(&g_lock, &free_, 1)) { if (nt >= 0) seen[0] = 0; return; }   /* the panel is copying: the next frame's */
    if (nt >= 0) memcpy(g_tri, tri, (size_t)nt * 24), g_ntri = nt, g_serial++;
    uint32_t fog = o[0] ? MEM32(guide + 0x70) : 0;
    o[3] = (float)g_serial, o[4] = (float)n, o[6] = ok(fog);
    if (ok(fog)) memcpy(g_fog, hle_ptr(fog), sizeof g_fog);
    if (frame % STEP == 1) place(g_name, sizeof g_name);
    memcpy(g_live, o, sizeof g_live);
    memcpy(g_chest, c, sizeof(float) * PLACE * nc), g_nchest = nc;
    atomic_store(&g_lock, 0);
    static int trace = -1;
    if (trace < 0) trace = getenv("FFX_MAP_TRACE") != NULL;
    if (trace && frame % 60 == 1) {
        fprintf(stderr, "[map] %s: ok %g angle %g view %g flags %g fog %g, %d triangles\n", g_name, o[0], o[1], o[2], o[5], o[6], g_ntri);
        for (int i = 0; i < n; i++) {
            float *m = o + HEAD + MARK * i;
            fprintf(stderr, "[map]   %06x at %.1f %.1f, turned %.2f, line %.0f %.0f %.0f %.0f\n", (unsigned)m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7]);
        }
        for (int i = 0; i < nc; i++) {
            float *q = c + PLACE * i;
            fprintf(stderr, "[map]   %s at %.1f %.1f, there %g, got %g of %g: %g %g %g %g\n", q[2] == 1 ? "chest" : "person", q[0], q[1], q[3], q[4], q[5], q[6], q[7], q[8], q[9]);
        }
    }
}

/* The panel's side: asks for the next second's frames and takes the latest copy. */
static void lock(void) { int f = 0; while (!atomic_compare_exchange_weak(&g_lock, &f, 1)) f = 0; }

int ffx_map_live(float *out, int cap, uint8_t *fog, char *name, size_t ncap) {
    atomic_store(&g_want, 60);
    lock();
    int n = HEAD + MARK * (int)g_live[4];
    if (n > cap) n = cap;
    memcpy(out, g_live, (size_t)n * 4);
    memcpy(fog, g_fog, sizeof g_fog);
    snprintf(name, ncap, "%s", g_name);
    atomic_store(&g_lock, 0);
    return n;
}

int ffx_map_mesh(float *out, int cap) {
    lock();
    int n = g_ntri * 6 < cap ? g_ntri * 6 : cap;
    memcpy(out, g_tri, (size_t)n * 4);
    atomic_store(&g_lock, 0);
    return n;
}

/* the area's treasures, PLACE numbers each (chests() above); how many */
int ffx_map_chests(float *out, int cap) {
    lock();
    int n = g_nchest * PLACE <= cap ? g_nchest : cap / PLACE;
    memcpy(out, g_chest, (size_t)n * PLACE * 4);
    atomic_store(&g_lock, 0);
    return n;
}
