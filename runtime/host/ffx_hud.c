/* ffx_hud.c - the game's state for the Thor's bottom screen (the battle panel).
 *
 * ffx_hud_snapshot() writes the battle as one JSON line, read from the game's own tables:
 *   party records: [0x011334D4] -> 18 records of 0xF90 (Tidus .. Rikku, Seymour, the aeons)
 *   enemy records: [0x01134468] -> up to 8 records of 0xF90
 *   in a record (the offsets the game's script engine reads, sub_007B2DC0's property switch):
 *     +0x50 enemy name (FFX text), +0x594/+0x598 max HP/MP, +0x5D0/+0x5D4 HP/MP,
 *     +0x5BB overdrive mode, +0x5BC/+0x5BD overdrive gauge/max, +0x5C8 Doom count,
 *     +0x5DA..+0x5DD absorb/null/resist/weak (bits: fire ice thunder water holy),
 *     +0x606 statuses (bits: death zombie petrify poison, power/magic/armor/mental break,
 *       confuse berserk provoke threaten), +0x608..+0x614 turns left of sleep silence darkness
 *       shell protect reflect nultide nulblaze nulshock nulfrost regen haste slow,
 *     +0x616 statuses (bits: scan, distill power/mana/speed, -, distill ability, shield boost
 *       eject auto-life curse defend guard sentinel doom), +0xDC8 in the battle,
 *       +0x65C the turn counter (all count down together; at 0 it is that one's turn),
 *       +0x65D what it is set to after an ordinary action (the counter's step),
 *     +0x7AC the damage of the last hit taken, as the game shows it (more than the HP lost on an
 *       overkill; a copy at +0xD34), +0xDD2/+0xDD6/+0xDD7/+0xDD9 all 0 for a part the game hides
 *       (Kimahri's weapon in Besaid), 1 otherwise,
 *     +0x6BC bit 0: Sensor (party), +0xDEB times stolen from, +0xF88 -> the monster's loot: +0 gil, +2/+4 AP (overkill),
 *       +8/+9 drop chances, +0xA steal chance, +0xC..+0x12 drops (common, rare; item 1, 2),
 *       +0x14.. their amounts, +0x24/+0x26 steal common/rare, +0x28/+0x29 their amounts
 *   party names: 0x01132DDC, 0x14 bytes each, as the game shows them ("????" before met)
 *   items: [0x0112A940] -> item.bin (header, 0x60-byte entries: +0 name offset), for names
 * Debug: FFX_HUD_TRACE=1 prints the snapshot every 2 s (PC);
 * FFX_DUMP_FILE=<path>: whenever that file exists, it is deleted and the game's memory
 * is written beside it as mem_<n>.bin: on Windows every committed region of the game's 4 GB
 * (each as va, size, bytes), elsewhere the game's data section (0x00C0A000-0x025D7000);
 * to find the game's tables by searching dumps for known values. The dumps are game data: they
 * stay in build/ and are never shared. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "win32hle.h"
#include "ffx_addr.h"
#include "ffx_modules.h"
#ifdef _WIN32
#include <windows.h>
#endif

#define REC          0xF90u
#define PLY_REC      0x94u
#define NPARTY       18
#define NENEMY       8

static int g_on = -1;   /* -1 not yet checked, 0 not FFX.exe, 1 FFX */

static int aimed(uint32_t *marked);
static int is_ffx(void) {
    if (g_on < 0) {
        g_on = ffx_is_ffx();
    }
    return g_on;
}

/* an area's name for ffx_map.c */
static size_t ffx_text(uint32_t va, size_t max, char *out, size_t cap);
void ffx_hud_text(uint32_t va, char *out, size_t cap) { ffx_text(va, cap - 1, out, cap); }

/* A guest address the game has mapped (its heap is under 2 GB; never 0 or a small number). */
static int ok(uint32_t va) { return va >= 0x10000u && va < 0x7FFF0000u; }

/* FFX text to UTF-8 (ASCII here): letters, digits and punctuation; colour and other codes
 * dropped, a line break as a space. */
static size_t ffx_text(uint32_t va, size_t max, char *out, size_t cap) {
    static const char punct[] = " !\"#$%&'()*+,-./:;<=>?";   /* 0x3A .. 0x4F */
    size_t n = 0;
    for (size_t i = 0; i < max && n + 1 < cap; i++) {
        uint8_t c = MEM8(va + i);
        if (c == 0) break;
        char o = 0;
        if (c >= 0x30 && c <= 0x39) o = (char)('0' + c - 0x30);
        else if (c >= 0x3A && c <= 0x4F) o = punct[c - 0x3A];
        else if (c >= 0x50 && c <= 0x69) o = (char)('A' + c - 0x50);
        else if (c >= 0x70 && c <= 0x89) o = (char)('a' + c - 0x70);
        else if (c == 0x03) o = ' ';
        else if (c >= 0x07 && c < 0x30) { i++; continue; }   /* a code and its argument */
        if (o == '"' || o == '\\') { if (n + 2 >= cap) break; out[n++] = '\\'; }
        if (o) out[n++] = o;
    }
    out[n] = 0;
    return n;
}

/* The name of an item (command 0x2000 | index), or 0 when there is none. */
int ffx_hud_item_name(int id, char *out, size_t cap) {
    out[0] = 0;
    if (!is_ffx() || (id & 0xF000) != 0x2000) return 0;
    uint32_t f = MEM32(ITEM_BIN_PTR);
    if (!ok(f)) return 0;
    uint32_t first = MEM16(f + 8), last = MEM16(f + 0xA), esz = MEM16(f + 0xC), total = MEM16(f + 0xE), data = MEM32(f + 0x10);
    uint32_t i = (uint32_t)id & 0xFFF;
    if (i < first || i > last || esz < 2 || data > 0x100 || total > 0x10000) return 0;
    uint32_t off = MEM16(f + data + (i - first) * esz);
    return ffx_text(f + data + total + off, 64, out, cap) > 0;
}

/* An item's description and its icon on the item sheet (item.bin +8 the description's
 * offset, +0x14 0x200 | icon); 0 when there is none. */
static int item_info(int id, char *out, size_t cap, int *icon) {
    out[0] = 0; *icon = -1;
    if (!is_ffx() || (id & 0xF000) != 0x2000) return 0;
    uint32_t f = MEM32(ITEM_BIN_PTR);
    if (!ok(f)) return 0;
    uint32_t first = MEM16(f + 8), last = MEM16(f + 0xA), esz = MEM16(f + 0xC), total = MEM16(f + 0xE), data = MEM32(f + 0x10);
    uint32_t i = (uint32_t)id & 0xFFF;
    if (i < first || i > last || esz < 0x16 || data > 0x100 || total > 0x10000) return 0;
    uint32_t e = f + data + (i - first) * esz;
    *icon = (int)(MEM16(e + 0x14) & 0xFF);
    return ffx_text(f + data + total + MEM16(e + 8), 160, out, cap) > 0;
}

#define PUT(...) do { if (n < cap) n += (size_t)snprintf(buf + n, cap - n, __VA_ARGS__); } while (0)

static size_t actor(char *buf, size_t cap, uint32_t r, const char *name, int enemy, uint32_t slot) {
    size_t n = 0;
    char t[16];
    for (int k = 0; k < 13; k++) t[k] = (char)('0' + (MEM8(r + 0x608 + k) > 9 ? 9 : MEM8(r + 0x608 + k)));
    t[13] = 0;
    PUT("{\"i\":%u,\"n\":\"%s\",\"hp\":%u,\"mhp\":%u,\"mp\":%u,\"mmp\":%u,\"od\":%u,\"odm\":%u,"
        "\"s\":%u,\"t\":\"%s\",\"x\":%u,\"doom\":%u,\"el\":[%u,%u,%u,%u],\"ctb\":%u,\"cb\":%u,\"dm\":%u",
        slot, name, MEM32(r + 0x5D0), MEM32(r + 0x594), MEM32(r + 0x5D4), MEM32(r + 0x598),
        MEM8(r + 0x5BC), MEM8(r + 0x5BD), MEM16(r + 0x606), t, MEM16(r + 0x616), MEM8(r + 0x5C8),
        MEM8(r + 0x5DA) & 31, MEM8(r + 0x5DB) & 31, MEM8(r + 0x5DC) & 31, MEM8(r + 0x5DD) & 31,
        MEM8(r + 0x65C), MEM8(r + 0x65D), MEM32(r + 0x7AC));
    if (enemy) {
        uint32_t l = MEM32(r + 0xF88);
        if (ok(l))
            PUT(",\"gil\":%u,\"ap\":%u,\"apo\":%u,\"stc\":%u,\"st\":[%u,%u,%u,%u],\"stolen\":%u,"
                "\"drc\":[%u,%u],\"dr\":[%u,%u,%u,%u]",
                MEM16(l), MEM16(l + 2), MEM16(l + 4), MEM8(l + 0xA),
                MEM16(l + 0x24), MEM8(l + 0x28), MEM16(l + 0x26), MEM8(l + 0x29), MEM8(r + 0xDEB),
                MEM8(l + 8), MEM8(l + 9), MEM16(l + 0xC), MEM16(l + 0xE), MEM16(l + 0x10), MEM16(l + 0x12));
        /* how it takes status effects and bribes (docs/ffx-battle-options.md): 0-100 off the chance, 255 never */
        PUT(",\"rs\":[");
        for (uint32_t k = 0; k < 25; k++) PUT("%s%u", k ? "," : "", MEM8(r + 0x641 + k));
        PUT("],\"rx\":%u,\"nb\":%d,\"paid\":%u", MEM16(r + 0x65A), MEM16(r + 0x5B8) >> 10 & 1, MEM32(r + 0x704));
        if (ok(l)) PUT(",\"br\":[%u,%u]", MEM16(l + 0x2A), MEM8(l + 0x2C));
    }
    PUT("}");
    return n;
}

/* A weapon or armor of the bag as "key":{...}, or nothing. Names and abilities go out as the
 * game's ids: the panel reads their words from the user's own files. */
#define GEAR_REC 22u
#define NGEAR    200u
static size_t gear(char *buf, size_t cap, const char *key, uint32_t i) {
    size_t n = 0;
    if (i >= NGEAR) return 0;
    uint32_t g = GEAR + i * GEAR_REC;
    if (!MEM8(g + 2)) return 0;
    PUT(",\"%s\":{\"i\":%u,\"nm\":%u,\"o\":%u,\"t\":%u,\"eq\":%u,\"pw\":%u,\"cr\":%u,\"sl\":%u,\"ab\":[%u,%u,%u,%u]}", key, i,
        MEM16(g) & 0xFFF, MEM8(g + 4), MEM8(g + 5), MEM8(g + 6), MEM8(g + 9), MEM8(g + 10), MEM8(g + 11),
        MEM16(g + 14), MEM16(g + 16), MEM16(g + 18), MEM16(g + 20));
    return n;
}

/* the items in the bag, for what a recipe takes: "bag":[id,count,...] (ids without the 0x2000) */
static size_t bag(char *buf, size_t cap) {
    size_t n = 0;
    int first = 1;
    PUT(",\"bag\":[");
    for (uint32_t k = 0; k < 112; k++) {
        uint32_t id = MEM16(ITEM_IDS + k * 2), c = MEM8(ITEM_COUNTS + k);
        if ((id & 0xF000) != 0x2000 || !c) continue;
        PUT("%s%u,%u", first ? "" : ",", id & 0xFFF, c);
        first = 0;
    }
    PUT("]");
    return n;
}

static int on_screen(uint32_t flag) { return MEM8(flag) == 1 && MEM8(flag + 1) == 1; }

/* the Equip, Customize, Overdrive and Aeons screens, and what the Monster Arena and the
 * celestial weapons' pages show */
static size_t menus(char *buf, size_t cap) {
    size_t n = 0;
    char name[64];
    uint32_t row = MEM16(MENU_ROW), row2 = MEM16(MENU_ROW2), m = MEM8(MENU_MEMBER), who = m < 7 ? MEM8(MENU_PARTY + m) : 0xFF;
#define ADD(call) do { if (n < cap) n += call; } while (0)
    if (on_screen(EQUIP_OPEN) && who < 8) {
        uint32_t r = PLY_SAVE + who * PLY_REC, kind = MEM8(EQUIP_KIND) & 1, sel = 0xFFFF;
        uint32_t worn = MEM8(r + 0x2D + kind);
        int list = MEM8(MENU_ACTIVE) == 1;
        if (list && row < NGEAR) {
            uint32_t id = MEM16(MENU_LIST + row * 4);
            if ((id & 0xF000) == 0x5000) sel = id & 0xFFF;
        }
        ffx_text(NAMES + who * 0x14, 0x14, name, sizeof name);
        PUT(",\"eq\":{\"c\":%u,\"cn\":\"%s\",\"k\":%u,\"l\":%d", who, name, kind, list);
        if (worn != 0xFF) ADD(gear(buf + n, cap - n, "w", worn));
        if (list) ADD(gear(buf + n, cap - n, "g", sel));
        PUT("}");
    } else if (on_screen(CUSTOM_OPEN)) {
        /* its list: every weapon and armor of the seven, in the bag's order */
        uint32_t k = 0, sel = 0xFFFF;
        for (uint32_t i = 0; i < NGEAR; i++) {
            uint32_t g = GEAR + i * GEAR_REC;
            if (!MEM8(g + 2) || MEM8(g + 4) > 6) continue;
            if (k++ == row) { sel = i; break; }
        }
        PUT(",\"cu\":{\"r\":%d", MEM8(MENU_CHILD) == 1 && row2 < 200 ? (int)MEM8(MENU_LIST + row2 * 4 + 3) : -1);
        ADD(gear(buf + n, cap - n, "g", sel));
        ADD(bag(buf + n, cap - n));
        PUT("}");
    } else if (on_screen(ODRIVE_OPEN) && who < 8) {
        uint32_t r = PLY_SAVE + who * PLY_REC;
        ffx_text(NAMES + who * 0x14, 0x14, name, sizeof name);
        PUT(",\"od\":{\"c\":%u,\"cn\":\"%s\",\"m\":%u,\"o\":%u,\"om\":%u,\"k\":%u,\"ct\":[", who, name, MEM8(r + 0x38),
            MEM8(r + 0x39), MEM8(r + 0x3A), MEM32(r + 0x88));
        for (uint32_t i = 0; i < 17; i++) PUT("%s%u", i ? "," : "", MEM16(r + 0x60 + i * 2));
        PUT("]}");
    } else if (on_screen(AEONS_OPEN)) {
        uint32_t a = MEM8(MENU_AEON), id = a < 10 && a < MEM8(MENU_NAEONS) ? MEM8(MENU_AEONS + a) : 0xFF;
        if (id >= 8 && id < 18) {
            uint32_t r = PLY_SAVE + id * PLY_REC;
            ffx_text(NAMES + id * 0x14, 0x14, name, sizeof name);
            PUT(",\"ae\":{\"c\":%u,\"cn\":\"%s\",\"hp\":%u,\"mhp\":%u,\"mp\":%u,\"mmp\":%u,\"o\":%u,\"om\":%u,\"st\":[", id, name,
                MEM32(r + 0x1C), MEM32(r + 0x24), MEM32(r + 0x20), MEM32(r + 0x28), MEM8(r + 0x39), MEM8(r + 0x3A));
            for (uint32_t i = 0; i < 8; i++) PUT("%s%u", i ? "," : "", MEM8(r + 0x2F + i));
            PUT("],\"cm\":\"");
            for (uint32_t i = 0; i < 12; i++) PUT("%02x", MEM8(r + 0x3E + i));   /* a bit per command 0..95 */
            PUT("\"");
            ADD(bag(buf + n, cap - n));
            PUT("}");
        }
    } else {
        /* celestial weapons (row 0 of the name table): 0 none, 1 dormant (No AP), 2 with the crest,
         * 3 with the sigil as well (Break Damage Limit) */
        int cw[7] = { 0 };
        for (uint32_t i = 0; i < NGEAR; i++) {
            uint32_t g = GEAR + i * GEAR_REC, o = MEM8(g + 4);
            if (!MEM8(g + 2) || o > 6 || MEM8(g + 5) || MEM16(g) != 0x5000) continue;
            cw[o] = 2;
            for (uint32_t k = 0; k < 4; k++) {
                if (MEM16(g + 14 + k * 2) == 0x8014) cw[o] = 1;
                if (MEM16(g + 14 + k * 2) == 0x8019) cw[o] = 3;
            }
        }
        PUT(",\"x\":{\"cw\":[%d,%d,%d,%d,%d,%d,%d],\"key\":\"", cw[0], cw[1], cw[2], cw[3], cw[4], cw[5], cw[6]);
        for (uint32_t i = 0; i < 8; i++) PUT("%02x", MEM8(KEY_ITEMS + i));
        PUT("\",\"pr\":%u,\"cap\":\"", MEM32(SAVE_PRIMERS));
        for (uint32_t i = 0; i < 104; i++) PUT("%x", MEM8(CAPTURES + i) > 15 ? 15 : MEM8(CAPTURES + i));
        PUT("\"}");
    }
#undef ADD
    return n;
}

/* ---------------------------------------------------------------- FFX-2
 * A battle record (0x17E0 bytes, the party's three seats and the enemies alike): +4 a monster's
 * id (0x1000 | its row; under 0x1000 a girl), +0x358 name, +0x384/+0x388 max HP/MP, +0x3B4/+0x3B8
 * HP/MP, +0x434 statuses (bits, in menu_txt.bin's order from KO), +0x438 24 more as signed bytes
 * (shell protect reflect regen haste slow stop: time left; strength magic defense magic defense
 * accuracy evasion luck: levels up or down; doom ..), +0x9D8 the wait left until the next turn (0 or less: ready) of +0x9DC, +0x868 job,
 * +0x1784 1 while in the fight, +0x1788 0 for an enemy that is
 * only held in reserve (the Watchers) and not to be seen. */
#define X2_REC 0x17E0u

/* An entry of one of FFX-2's kernel tables (u32 last, entry size, total, data at 0x10), or 0. */
static uint32_t x2_row(uint32_t ptr, uint32_t i, uint32_t need) {
    uint32_t f = MEM32(ptr);
    if (!ok(f)) return 0;
    uint32_t last = MEM32(f + 0x10), size = MEM32(f + 0x14), data = MEM32(f + 0x1C);
    return i > last || last > 0xFFF || size < need || size > 0x400 || data > 0x100 ? 0 : f + data + i * size;
}

/* How many of a job's 16 abilities this girl has learned: the AP put in against the AP it takes. */
static int x2_learned(uint32_t who, uint32_t job) {
    uint32_t e = x2_row(X2_JOB_BIN, job, 124);
    int n = 0;
    if (!e) return 0;
    for (int k = 0; k < 16; k++) {
        uint32_t id = MEM16(e + 60 + 4 * k + 2), i = id & 0xFFF, cmd = id >> 12 == 3;
        if ((!cmd && id >> 12 != 8) || i >= (cmd ? 0x250u : 0x100u)) continue;
        uint32_t a = x2_row(cmd ? X2_COMMAND_BIN : X2_ABILITY_BIN, i, cmd ? 136 : 176);
        if (a && MEM16((cmd ? X2_AP_CMD : X2_AP_AUTO) + (who * 0x350 + i) * 2) >= MEM16(a + (cmd ? 134 : 174))) n++;
    }
    return n;
}

/* The AP a girl has put into an ability, and the AP it takes (0: no such ability). */
static uint32_t x2_ap(uint32_t who, uint32_t id, uint32_t *need) {
    uint32_t i = id & 0xFFF, cmd = id >> 12 == 3;
    *need = 0;
    if (who > 2 || (!cmd && id >> 12 != 8) || i >= (cmd ? 0x250u : 0x100u)) return 0;
    uint32_t a = x2_row(cmd ? X2_COMMAND_BIN : X2_ABILITY_BIN, i, cmd ? 136 : 176);
    if (a) *need = MEM16(a + (cmd ? 134 : 174));
    return MEM16((cmd ? X2_AP_CMD : X2_AP_AUTO) + (who * 0x350 + i) * 2);
}

/* All the AP a girl has put into a dressphere: what a fight gave is the difference. */
static uint32_t x2_total(uint32_t who, uint32_t job) {
    uint32_t e = x2_row(X2_JOB_BIN, job, 124), sum = 0, need;
    for (int k = 0; e && k < 16; k++) sum += x2_ap(who, MEM16(e + 60 + 4 * k + 2), &need);
    return sum;
}

/* The ability a girl's AP goes into in a dressphere, 0 where the game keeps none (it has room
 * for 30 dresspheres). */
static uint32_t x2_learning(uint32_t who, uint32_t job) {
    return who > 2 || !job || job > 29 ? 0 : MEM16(X2_LEARNING + (who * 30 + job) * 2);
}

/* Choose it, as the game's own menu does: only one of that dressphere's abilities, not learned
 * yet, and with what it needs learned. 1 when chosen. */
int ffx_hud_x2_learn(int who, int job, int id) {
    if (!ffx_is_ffx2() || who < 0 || who > 2 || job < 1 || job > 29) return 0;
    uint32_t e = x2_row(X2_JOB_BIN, (uint32_t)job, 124), need;
    if (!e || !x2_learning((uint32_t)who, (uint32_t)job)) return 0;
    for (int k = 0; k < 16; k++) {
        if (MEM16(e + 60 + 4 * k + 2) != id) continue;
        uint32_t first = MEM16(e + 60 + 4 * k);
        if (x2_ap((uint32_t)who, (uint32_t)id, &need) >= need) return 0;
        for (int j = 0; first > 1 && j < 16; j++)
            if (MEM16(e + 60 + 4 * j + 2) == first && x2_ap((uint32_t)who, first, &need) < need) return 0;
        MEM16(X2_LEARNING + ((uint32_t)who * 30 + (uint32_t)job) * 2) = (uint16_t)id;
        return 1;
    }
    return 0;
}

/* The garment grids: the dressphere on each point (16 to a grid, 64 grids), then the point each of
 * the three girls stands on in each grid. 1 when read. */
int ffx_hud_x2_grids(unsigned char *out, int n) {
    if (!ffx_is_ffx2() || n != 64 * 16 + 3 * 64) return 0;
    for (uint32_t g = 0; g < 64; g++)
        for (uint32_t k = 0; k < 16; k++) out[g * 16 + k] = MEM8(X2_PLACED + g * 0x20 + k);
    for (uint32_t k = 0; k < 3 * 64; k++) out[64 * 16 + k] = MEM8(X2_PLACED + 0x800 + k);
    return 1;
}

/* The number of a creature's portrait, 0 for a girl. */
static uint32_t x2_portrait(uint32_t who) {
    uint32_t c = MEM32(X2_CREATURES);
    return who < 15 || who > 22 || !ok(c) ? 0 : MEM16(c + (who - 15) * 0x8C + 0x64);
}

/* The girl and dressphere whose abilities the panel shows (ffx_jni.c, on the thread that reads
 * the snapshots): their AP goes into it. */
static int x2_who = -1, x2_job;
void ffx_hud_x2_look(int who, int job) {
    x2_who = who >= 0 && who < 3 && job > 0 && job < 64 ? who : -1;
    x2_job = job;
}

static long long now_ms(void) {
#ifdef _WIN32
    return (long long)GetTickCount64();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
#endif
}

/* An enemy's last hit: the game takes a beaten enemy out the frame its HP reaches 0, so it is
 * given for half a second longer, with the whole damage of the hit (+0x7C adds up all the damage
 * taken, overkill included: a hit is what it grew by). */
static struct { uint32_t mhp, hp, sum, dm; long long left; } x2_foe[8];

/* 1: in the fight (or just beaten), its hit in .dm */
static int x2_present(int i, uint32_t r) {
    uint32_t mhp = MEM32(r + 0x384), hp = MEM32(r + 0x3B4), sum = MEM32(r + 0x7C);
    int in = MEM8(r + 0x1784) == 1 && MEM8(r + 0x1788) && mhp;
    if (in) {
        if (x2_foe[i].mhp != mhp) { x2_foe[i].mhp = mhp; x2_foe[i].hp = hp; x2_foe[i].sum = sum; x2_foe[i].dm = 0; }
        x2_foe[i].left = 0;
    } else {
        if (!x2_foe[i].mhp || x2_foe[i].mhp != mhp || hp) { x2_foe[i].mhp = 0; return 0; }
        long long ms = now_ms();
        if (!x2_foe[i].left) x2_foe[i].left = ms;
        if (ms - x2_foe[i].left > 500) { x2_foe[i].mhp = 0; return 0; }
    }
    if (hp != x2_foe[i].hp) {
        x2_foe[i].dm = sum >= x2_foe[i].sum ? sum - x2_foe[i].sum : sum;
        x2_foe[i].hp = hp;
        x2_foe[i].sum = sum;
    }
    return 1;
}

/* The dressphere on at this moment: +0x868 is the fighter's own (Gunner, Thief, Warrior), +0x86A
 * the one worn, a spherechange or another garment grid included. */
static uint32_t x2_worn(uint32_t r) {
    uint32_t job = MEM16(r + 0x86A);
    return ((job >> 12) == 5 ? job : MEM16(r + 0x868)) & 0xFF;
}

static size_t x2_fighters(char *buf, size_t cap, uint32_t base, int count, int party) {
    size_t n = 0;
    int first = 1;
    for (int s = 0; s < count; s++) {
        int i = party ? MEM8(X2_SEATS + s) : s;   /* the party in the game's own order */
        if (party && i > 2) continue;
        uint32_t r = base + (uint32_t)i * X2_REC;
        uint32_t mhp = MEM32(r + 0x384);
        int32_t left = (int32_t)MEM32(r + 0x9D8);   /* full or not: how full is ffx_hud_pulse's */
        if (party ? MEM8(r + 0x1784) != 1 || !mhp : !x2_present(i, r)) continue;
        char name[64];
        ffx_text(r + 0x358, 0x28, name, sizeof name);
        uint32_t who = party ? MEM8(X2_SITS + i) : 0xFF;
        PUT("%s{\"i\":%d,\"w\":%u,\"fc\":%u,\"n\":\"%s\",\"id\":%u,\"hp\":%u,\"mhp\":%u,\"mp\":%u,\"mmp\":%u,\"od\":%u,\"odm\":100,\"job\":%u,\"s\":%u,\"v\":[",
            first ? "" : ",", i, who, x2_portrait(who), name, MEM16(r + 4), MEM32(r + 0x3B4), mhp, MEM32(r + 0x3B8), MEM32(r + 0x388),
            left <= 0 ? 100u : 0u, x2_worn(r), MEM32(r + 0x434));
        for (int k = 0; k < 18; k++) PUT("%s%d", k ? "," : "", (int8_t)MEM8(r + 0x438 + k));
        PUT("],\"dm\":%u", party ? 0u : x2_foe[i].dm);
        uint32_t grid = party && who < 3 ? MEM16(X2_PLY + who * 0x80 + 0x38) & 0xFFu : 0xFF;
        if (grid < 64) PUT(",\"gr\":%u,\"at\":%u,\"vs\":%u", grid, MEM8(X2_PLACED + 0x800 + who * 64 + grid), MEM32(X2_PASSED + (who * 64 + grid) * 4));
        PUT("}");
        first = 0;
        if (n >= cap) break;
    }
    return n;
}

/* {"g":"ffx2","b":0|1,"p":[..],"e":[..]} in a fight; else "f": the party, gil, time, the grids
 * and dresspheres owned, and for each girl how much of every dressphere she has learned (the
 * special, trainer, mascot and festivalist dresspheres are a job of their own for each). */
static size_t x2_snapshot(char *buf, size_t cap) {
    size_t n = 0;
    uint32_t pp = MEM32(X2_PARTY_PTR), ep = MEM32(X2_ENEMY_PTR);
    int battle = 0;
    if (ok(pp) && ok(ep))
        for (uint32_t i = 0; i < 8; i++) battle |= (MEM8(ep + i * X2_REC + 0x1784) == 1 && MEM32(ep + i * X2_REC + 0x384)) || x2_present((int)i, ep + i * X2_REC);
    if (!battle) memset(x2_foe, 0, sizeof x2_foe);
    PUT("{\"g\":\"ffx2\",\"b\":%d", battle);
    if (battle) {
        PUT(",\"u\":%u", MEM8(X2_TURN));
        PUT(",\"p\":[");
        if (n < cap) n += x2_fighters(buf + n, cap - n, pp, 3, 1);
        PUT("],\"e\":[");
        if (n < cap) n += x2_fighters(buf + n, cap - n, ep, 8, 0);
        PUT("]}");
        return n;
    }
    PUT(",\"f\":{\"t\":%u,\"gil\":%u,\"p\":[", MEM32(X2_TIME), MEM32(X2_GIL));
    for (int s = 0, first = 1; s < 3; s++) {
        uint32_t seat = MEM8(X2_SEATS + s), id = seat < 3 ? MEM8(X2_SITS + seat) : 0xFF;
        if (id > 22) continue;
        uint32_t r = X2_PLY + id * 0x80;
        char name[64];
        if (!MEM32(r + 0x24)) continue;
        ffx_text(X2_NAMES + id * 0x28, 0x26, name, sizeof name);
        PUT("%s{\"i\":%u,\"w\":%u,\"fc\":%u,\"n\":\"%s\",\"xp\":%u,\"hp\":%u,\"mp\":%u,\"mhp\":%u,\"mmp\":%u,\"job\":%u,\"gr\":%d,\"ac\":[%u,%u],\"st\":[",
            first ? "" : ",", id, id, x2_portrait(id), name, MEM32(r + 0x14), MEM32(r + 0x1C), MEM32(r + 0x20), MEM32(r + 0x24), MEM32(r + 0x28),
            MEM16(r + 0x36) & 0xFF, id < 3 ? MEM16(r + 0x38) & 0xFF : -1, MEM16(r + 0x3A), MEM16(r + 0x3C));
        for (int k = 0; k < 8; k++) PUT("%s%u", k ? "," : "", MEM8(r + 0x2D + k));
        PUT("]}");
        first = 0;
    }
    PUT("],\"gg\":[%u,%u],\"ds\":[", MEM32(X2_GRIDS), MEM32(X2_GRIDS + 4));
    for (int j = 0; j < 30; j++) PUT("%s%u", j ? "," : "", MEM8(X2_SPHERES + j));
    PUT("],\"ms\":[");
    for (uint32_t who = 0; who < 3; who++) {
        PUT("%s[", who ? "," : "");
        for (uint32_t j = 0; j < 17; j++) {
            static const uint8_t own[4][3] = { { 12, 24, 25 }, { 14, 26, 27 }, { 29, 30, 31 }, { 15, 18, 21 } };
            uint32_t job = j == 11 ? own[0][who] : j == 13 ? own[1][who] : j == 14 ? 28 : j == 15 ? own[2][who] : j == 16 ? own[3][who] : j + 1;
            PUT("%s%d", j ? "," : "", x2_learned(who, job));
        }
        PUT("]");
    }
    /* what each girl wears, her EXP, all the AP in that dressphere and her garment grid; and for every dressphere the
     * ability she is learning and the AP in it */
    PUT("],\"w\":[");
    for (uint32_t who = 0; who < 3; who++) {
        uint32_t r = X2_PLY + who * 0x80, job = MEM32(r + 0x24) ? MEM16(r + 0x36) & 0xFFu : 0;
        PUT("%s[%u,%u,%u,%u]", who ? "," : "", job, MEM32(r + 0x14), job ? x2_total(who, job) : 0, job ? MEM16(r + 0x38) & 0xFFu : 0xFFu);
    }
    PUT("],\"lr\":[");
    for (uint32_t who = 0; who < 3; who++) {
        PUT("%s[", who ? "," : "");
        for (uint32_t job = 0; job < 30; job++) {
            uint32_t id = x2_learning(who, job), need, have = x2_ap(who, id, &need);
            PUT("%s%u,%u", job ? "," : "", id, have);
        }
        PUT("]");
    }
    /* which screen of the main menu is up: 1.. as listed here, 0 none of them */
    static const uint32_t at[6] = { X2_AT_ITEMS, X2_AT_EQUIP, X2_AT_GRIDS, X2_AT_ABILITY, X2_AT_ACCESS, X2_AT_SPHERES };
    int up = 0;
    for (int k = 0; k < 6; k++) if (MEM8(at[k]) == 1 && MEM8(at[k] + 1) == 1) up = k + 1;
    PUT("],\"sc\":%d", up);
    uint32_t e = x2_who >= 0 ? x2_row(X2_JOB_BIN, (uint32_t)x2_job, 124) : 0;
    if (e) {
        PUT(",\"apw\":%d,\"apj\":%d,\"ap\":[", x2_who, x2_job);
        for (int k = 0; k < 16; k++) {
            uint32_t id = MEM16(e + 60 + 4 * k + 2), i = id & 0xFFF, cmd = id >> 12 == 3;
            int have = (cmd || id >> 12 == 8) && i < (cmd ? 0x250u : 0x100u);
            PUT("%s%u", k ? "," : "", have ? MEM16((cmd ? X2_AP_CMD : X2_AP_AUTO) + ((uint32_t)x2_who * 0x350 + i) * 2) : 0);
        }
        PUT("]");
    }
    PUT("}}");
    return n;
}

/* FFX-2's story: how each of these points stands (1 earned), and chapter | all << 4 | left << 16;
 * 0 while no game is loaded. sub_0072D730 counts what is left the same way. */
int ffx_hud_x2_story(const int *id, unsigned char *got, int n) {
    if (!ffx_is_ffx2()) return 0;
    static uint8_t *test;   /* FFX_STORY_FILE: a save file whose story is shown in place of the game's, to try the pages */
    static int tried;
    if (!tried) {
        tried = 1;
        const char *path = getenv("FFX_STORY_FILE");
        FILE *f = path && *path ? fopen(path, "rb") : NULL;
        if (f) {
            test = malloc(0x622C);
            if (test && fread(test, 1, 0x622C, f) != 0x622C) { free(test); test = NULL; }
            fclose(f);
        }
    }
    if (test) {
        uint32_t all = *(uint16_t *)(test + 0x178), left = 0;
        for (uint32_t i = 0; i < 0x4000; i++) left += (uint32_t)__builtin_popcount(test[0x222C + i]);
        for (int i = 0; i < n; i++) got[i] = id[i] >= 0 && id[i] < 0x20000 && !(test[0x222C + (id[i] >> 3)] >> (id[i] & 7) & 1);
        return (int)((test[0x118C] & 15) | all << 4 | left << 16);
    }
    uint32_t all = MEM32(X2_POINTS_ALL), left = 0;
    if (!all || all > 0xFFF) return 0;
    for (uint32_t i = 0; i < 0x4000; i += 4) left += (uint32_t)__builtin_popcount(MEM32(X2_POINTS + i));
    if (left > all) return 0;
    for (int i = 0; i < n; i++)
        got[i] = id[i] >= 0 && id[i] < 0x20000 && !(MEM8(X2_POINTS + ((uint32_t)id[i] >> 3)) >> (id[i] & 7) & 1);
    return (int)((MEM8(X2_CHAPTER) & 15) | all << 4 | left << 16);
}

/* Between snapshots, on every frame the panel draws: a number that changes when anyone's HP, MP,
 * overdrive, statuses or presence does, or the turn list (0 outside a fight), and in FFX-2 each
 * fighter's ATB gauge in 1/10000: the girls by slot (3), then the enemies (8), -1 for nobody. With
 * 100000 more when choosing, 200000 when charging a command (the gauge is then the charge's), 300000
 * when it is given and waits or runs. */
int ffx_hud_pulse(int *gauge) {
    for (int i = 0; i < 11; i++) gauge[i] = -1;
    if (!ffx_modules_up()) return 0;
    uint32_t h = 2166136261u;
#define MIX(v) (h = (h ^ (uint32_t)(v)) * 16777619u)
    if (is_ffx()) {
        uint32_t base[2] = { MEM32(PARTY_PTR), MEM32(ENEMY_PTR) }, count[2] = { NPARTY, NENEMY };
        if (!MEM8(BATTLE_MAIN) || !ok(base[0]) || !ok(base[1])) return 0;
        for (int side = 0; side < 2; side++)
            for (uint32_t i = 0; i < count[side]; i++) {
                uint32_t r = base[side] + i * REC;
                MIX(MEM8(r + 0xDC8));
                if (!MEM8(r + 0xDC8)) continue;
                MIX(MEM32(r + 0x5D0)); MIX(MEM32(r + 0x5D4)); MIX(MEM8(r + 0x5BC));
                MIX(MEM16(r + 0x606)); MIX(MEM16(r + 0x616));
            }
        for (uint32_t k = 0; k < 32 && MEM8(TURN_LIST + k * 4) != 0xFF; k++) MIX(MEM32(TURN_LIST + k * 4));
        uint32_t marked;
        MIX(aimed(&marked)); MIX(marked);
    } else if (ffx_is_ffx2()) {
        uint32_t base[2] = { MEM32(X2_PARTY_PTR), MEM32(X2_ENEMY_PTR) };
        if (!ok(base[0]) || !ok(base[1])) return 0;
        MIX(MEM8(X2_TURN));
        for (int i = 0; i < 11; i++) {
            uint32_t r = i < 3 ? base[0] + (uint32_t)i * X2_REC : base[1] + (uint32_t)(i - 3) * X2_REC;
            int in = MEM8(r + 0x1784) == 1 && MEM32(r + 0x384);
            MIX(in);
            if (!in) continue;
            MIX(MEM32(r + 0x3B4)); MIX(MEM32(r + 0x3B8)); MIX(MEM16(r + 0x86A)); MIX(MEM32(r + 0x434));
            int32_t left = (int32_t)MEM32(r + 0x9D8), full = (int32_t)MEM32(r + 0x9DC);
            /* phase +0xE68: 0..3 waiting, 4 choosing, 9 its command given; the command's own charge is
             * +0xF40 left of +0xF44 (above 0 only while it runs) */
            int32_t cast = (int32_t)MEM32(r + 0xF40), casts = (int32_t)MEM32(r + 0xF44);
            int phase = MEM8(r + 0xE68), state = phase == 9 ? cast > 0 && cast <= casts ? 2 : 3 : phase == 4 ? 1 : 0;
            MIX(left <= 0); MIX(state);
            gauge[i] = state * 100000 + (state == 2 ? (int)(10000 - (int64_t)cast * 10000 / casts)
                                         : left <= 0 ? 10000 : left < full ? (int)(10000 - (int64_t)left * 10000 / full) : 0);
        }
    } else return 0;
#undef MIX
    return h ? (int)h : 1;
}

/* The enemy slot the game's target cursor is on, -1 when no enemy is being chosen; *marked gets a
 * bit for each enemy marked (all of them for a move that hits everyone). */
static int aimed(uint32_t *marked) {
    uint32_t depth = MEM16(BTL_WIN_DEPTH), who = MEM16(TARGET_CHR);
    *marked = MEM32(TARGET_MASK) >> 20 & 0xFF;
    if (!MEM32(BTL_WIN_OPEN) || depth > 7 || MEM8(BTL_WINDOWS + depth * 0xF0 + 2) != 1) return -1;
    return who >= 20 && who < 28 && (*marked >> (who - 20) & 1) ? (int)who - 20 : -1;
}

/* The battle as one JSON line: {"g":"ffx","b":0|1,"p":[party in the battle; "i": its slot,
 * 0 Tidus .. 7 Seymour],"sen":0|1 (someone
 * there has Sensor),"e":[enemies]}. */
size_t ffx_hud_snapshot(char *buf, size_t cap) {
    size_t n = 0;
    if (!ffx_modules_up()) return 0;     /* the panel draws before the game is loaded */
    if (!is_ffx()) {
        if (ffx_is_ffx2()) return x2_snapshot(buf, cap);
        PUT("{\"g\":\"other\"}");
        return n;
    }
    uint32_t pp = MEM32(PARTY_PTR), ep = MEM32(ENEMY_PTR);
    int battle = MEM8(BATTLE_MAIN) != 0 && ok(pp) && ok(ep);
    PUT("{\"g\":\"ffx\",\"b\":%d", battle);
    if (battle) {
        char name[64];
        PUT(",\"p\":[");
        int first = 1, sensor = 0;
        for (uint32_t i = 0; i < NPARTY; i++) {
            uint32_t r = pp + i * REC;
            if (!MEM8(r + 0xDC8) || !MEM32(r + 0x594)) continue;
            sensor |= MEM16(r + 0x6BC) & 1;
            ffx_text(NAMES + i * 0x14, 0x14, name, sizeof name);
            if (!first) PUT(",");
            first = 0;
            n += actor(buf + n, n < cap ? cap - n : 0, r, name, 0, i);
            if (n >= cap) break;
        }
        PUT("],\"sen\":%d,\"e\":[", sensor);
        first = 1;
        /* the game takes a defeated enemy out the frame its HP reaches 0, so the killing blow's
         * HP 0 and the game's damage number (+0x7AC, overkill included) would never be read: one
         * that was in is still given for half a second after it leaves */
        static uint8_t was[NENEMY];
        static long long left_at[NENEMY];
        long long ms = now_ms();
        static long long last_ms;
        if (ms - last_ms > 2000) memset(was, 0, sizeof was);   /* a new battle: nothing carried over */
        last_ms = ms;
        for (uint32_t i = 0; i < NENEMY; i++) {
            uint32_t r = ep + i * REC;
            if (!MEM8(r + 0xDC8) || !MEM32(r + 0x594)) {
                if (!was[i]) continue;
                if (!left_at[i]) left_at[i] = ms;
                if (ms - left_at[i] > 500 || !MEM32(r + 0x594)) { was[i] = 0; left_at[i] = 0; continue; }
            } else {
                /* parts the game neither shows nor lets you target (Kimahri's weapon in Besaid):
                 * these four flags are 1 for every enemy seen so far and 0 for those */
                if (!MEM8(r + 0xDD2) && !MEM8(r + 0xDD6) && !MEM8(r + 0xDD7) && !MEM8(r + 0xDD9)) continue;
                was[i] = 1;
                left_at[i] = 0;
            }
            ffx_text(r + 0x50, 0x20, name, sizeof name);
            if (!first) PUT(",");
            first = 0;
            n += actor(buf + n, n < cap ? cap - n : 0, r, name, 1, i);
            if (n >= cap) break;
        }
        PUT("]");
        /* the game's own turn list (what its CTB window shows, the highlighted command's
         * preview included: built by 0x79A200 from the action at 0x0112BDF0 when 0x0112C9E6 is
         * set): 32 entries of u8 who (0-17 party slot, 20+ enemy slot + 20, 0xFF the end), u8,
         * u16 ticks from now */
        PUT(",\"q\":[");
        for (uint32_t k = 0; k < 32; k++) {
            uint32_t e = TURN_LIST + k * 4, who = MEM8(e);
            if (who == 0xFF) break;
            PUT("%s[%u,%u]", k ? "," : "", who, MEM16(e + 2));
        }
        uint32_t marked;
        int aim = aimed(&marked);
        PUT("],\"qp\":%u,\"am\":%d,\"amk\":%u", MEM8(TURN_PREVIEW), aim, marked);
    } else {
        /* outside a battle, from the save data: the party (3 in front, then the reserve),
         * gil and play time in seconds */
        char name[64];
        PUT(",\"f\":{\"gil\":%u,\"t\":%u,\"p\":[", MEM32(SAVE_GIL), MEM32(SAVE_TIME));
        int first = 1;
        for (uint32_t k = 0; k < 8; k++) {
            uint32_t id = MEM8(SAVE_PARTY + k);
            if (id >= 8) continue;                     /* the 7 and Seymour, no aeons */
            uint32_t r = PLY_SAVE + id * PLY_REC;
            if (!MEM32(r + 0x24)) continue;
            ffx_text(NAMES + id * 0x14, 0x14, name, sizeof name);
            PUT("%s{\"i\":%u,\"n\":\"%s\",\"k\":%u,\"hp\":%u,\"mhp\":%u,\"mp\":%u,\"mmp\":%u}", first ? "" : ",",
                id, name, k, MEM32(r + 0x1C), MEM32(r + 0x24), MEM32(r + 0x20), MEM32(r + 0x28));
            first = 0;
        }
        PUT("]}");
        PUT(",\"m\":%u", MEM8(MENU_OPEN));
        uint32_t slot = MEM8(ITEMS_ROW) * 2u + MEM8(ITEMS_COL);
        if (MEM8(ITEMS_OPEN) == 1 && MEM8(ITEMS_OPEN + 1) == 1 && slot < 112) {
            /* the Items screen: the item under the cursor, what it does, how many */
            uint32_t id = MEM16(ITEM_IDS + slot * 2), c = MEM8(ITEM_COUNTS + slot);
            char in[64], d[200];
            int icon;
            if (id == 0xFF || !c || !ffx_hud_item_name((int)id, in, sizeof in)) PUT(",\"it\":{\"id\":-1}");
            else {
                item_info((int)id, d, sizeof d, &icon);
                PUT(",\"it\":{\"id\":%u,\"n\":\"%s\",\"c\":%u,\"d\":\"%s\",\"ic\":%d}", id, in, c, d, icon);
            }
        }
        uint32_t who = MEM8(GRID_WHO), node = MEM32(GRID_CURSOR);
        if (MEM8(GRID_OPEN) == 1 && MEM8(GRID_OPEN + 1) == 1 && who < 8 && node < 1024) {
            /* the grid: whose, the node under the cursor (its content and who has activated it),
             * where each one stands, that character's stats, and the spheres in the bag. The stats
             * are the present ones (+0x24, +0x28, +0x2F..0x36); +0x04..0x13 holds the starting ones */
            uint32_t r = PLY_SAVE + who * PLY_REC;
            ffx_text(NAMES + who * 0x14, 0x14, name, sizeof name);
            PUT(",\"sg\":{\"c\":%u,\"cn\":\"%s\",\"node\":%u,\"ct\":%u,\"act\":%u,\"here\":%u,\"slv\":%u,"
                "\"mhp\":%u,\"mmp\":%u,\"st\":[%u,%u,%u,%u,%u,%u,%u,%u],\"sp\":[",
                who, name, node, MEM8(GRID_NODES + node * 2), MEM8(GRID_NODES + node * 2 + 1),
                MEM16(GRID_POS + who * 2) == node, MEM8(r + 0x3B), MEM32(r + 0x24), MEM32(r + 0x28),
                MEM8(r + 0x2F), MEM8(r + 0x30), MEM8(r + 0x31), MEM8(r + 0x32),
                MEM8(r + 0x33), MEM8(r + 0x34), MEM8(r + 0x35), MEM8(r + 0x36));
            int f1 = 1;
            for (int k = 0; k < 112; k++) {
                uint32_t id = MEM16(ITEM_IDS + k * 2), c = MEM8(ITEM_COUNTS + k);
                char in[64];
                if (id == 0xFF || !c || !ffx_hud_item_name((int)id, in, sizeof in) || !strstr(in, "Sphere")) continue;
                PUT("%s{\"id\":%u,\"n\":\"%s\",\"c\":%u}", f1 ? "" : ",", id, in, c);
                f1 = 0;
            }
            PUT("]}");
        }
        if (n < cap) n += menus(buf + n, cap - n);
    }
    PUT("}");
    if (n >= cap && cap) { buf[0] = 0; return 0; }   /* never half a line */
    return n;
}

/* the memory, beside the request file as <base>_<n>.bin; in a battle the 8 party and 8 enemy
 * records follow (each region: u32 va, u32 size, the bytes) */
static void dump_write(const char *req, const char *base, int n) {
    char name[1024];
    snprintf(name, sizeof name, "%s", req);
    char *sl = strrchr(name, '/'), *bs = strrchr(name, '\\');
    if (bs > sl) sl = bs;
    snprintf(sl ? sl + 1 : name, sizeof name - (sl ? (size_t)(sl + 1 - name) : 0), "%s_%d.bin", base, n);
    FILE *o = fopen(name, "wb");
    if (!o) return;
#ifdef _WIN32
    uint8_t *mem0 = (uint8_t *)hle_ptr(0x10000) - 0x10000;
    for (uint64_t va = 0x10000; va < 0x100000000ull;) {
        MEMORY_BASIC_INFORMATION mi;
        if (!VirtualQuery(mem0 + va, &mi, sizeof mi)) break;
        uint64_t end = (uint64_t)((uint8_t *)mi.BaseAddress - mem0) + mi.RegionSize;
        if (mi.State == MEM_COMMIT && !(mi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) {
            uint32_t hdr[2] = { (uint32_t)va, (uint32_t)(end - va) };
            fwrite(hdr, 4, 2, o);
            fwrite(mem0 + va, 1, (size_t)(end - va), o);
        }
        va = end;
    }
#else
    uint32_t hdr[2] = { DATA_LO, DATA_HI - DATA_LO };
    fwrite(hdr, 4, 2, o);
    fwrite(hle_ptr(DATA_LO), 1, DATA_HI - DATA_LO, o);
    if (MEM8(BATTLE_MAIN)) {
        uint32_t pp = MEM32(PARTY_PTR), ep = MEM32(ENEMY_PTR);
        if (ok(pp) && ok(ep)) {
            uint32_t h[2] = { pp, 8 * REC };
            fwrite(h, 4, 2, o), fwrite(hle_ptr(pp), 1, 8 * REC, o);
            h[0] = ep, fwrite(h, 4, 2, o), fwrite(hle_ptr(ep), 1, 8 * REC, o);
        }
    }
    /* the mini-map: the field's system, map, scene and guide, then each model and its mesh */
    uint32_t sys = MEM32(YN_MAP_SYSTEM);
    if (ok(sys)) {
        uint32_t map = MEM32(sys), guide = MEM32(sys + 4), scene = ok(map) ? MEM32(map + 8) : 0;
        uint32_t at[24] = { sys, map, scene, guide }, k = 4;
        if (ok(guide)) at[k++] = MEM32(guide), at[k++] = MEM32(guide + 8);
        for (uint32_t i = 0; ok(scene) && i < 16; i++) at[k++] = i < MEM16(scene + 0x18) ? MEM32(scene + 0x1C + 4 * i) : 0;
        for (uint32_t i = 0; i < k; i++) {
            if (!ok(at[i])) continue;
            uint32_t h[2] = { at[i], 0x200 };
            fwrite(h, 4, 2, o), fwrite(hle_ptr(at[i]), 1, h[1], o);
            if (i < 4 || !ok(MEM32(at[i] + 0x14))) continue;
            h[0] = MEM32(at[i] + 0x14), h[1] = 0x20000;
            fwrite(h, 4, 2, o), fwrite(hle_ptr(h[0]), 1, h[1], o);
        }
    }
#endif
    fclose(o);
    fprintf(stderr, "[hud] %s\n", name);   /* game data: keep it in build/ */
}

static void dump_poll(void) {
    static const char *req = (const char *)-1;
    static int n;
    static unsigned frame;
    if (req == (const char *)-1) req = getenv("FFX_DUMP_FILE");
    if (!req || ++frame % 30) return;   /* twice a second: a file check each frame costs frames */
    FILE *f = fopen(req, "rb");
    if (!f) return;
    fclose(f);
    remove(req);
    dump_write(req, "mem", n++);
}

/* FFX_DMG_DUMP=1 (with FFX_DUMP_FILE): in a battle, the frame an enemy's HP drops, the memory is
 * written as dmg_<n>.bin (at most 24), to find where the game keeps the damage it shows: an
 * ordinary hit's damage is the HP lost, an overkill's is more. The log says which enemy and how
 * much. */
static void dmg_poll(void) {
    static int on = -1, n;
    static uint32_t last[8];
    if (on < 0) on = getenv("FFX_DMG_DUMP") && getenv("FFX_DUMP_FILE");
    if (!on || n >= 24 || !is_ffx()) return;
    if (!MEM8(BATTLE_MAIN)) { memset(last, 0, sizeof last); return; }
    uint32_t ep = MEM32(ENEMY_PTR);
    if (!ok(ep)) return;
    for (int i = 0; i < 8; i++) {
        uint32_t hp = MEM32(ep + i * REC + 0x5D0);
        if (last[i] && hp < last[i]) {
            fprintf(stderr, "[hud] dmg_%d: e%d hp %u -> %u (lost %u)\n", n, i, last[i], hp, last[i] - hp);
            dump_write(getenv("FFX_DUMP_FILE"), "dmg", n++);
        }
        last[i] = hp;
    }
}

/* FFX_CTB_FILE=path: while in a battle, every 10th frame appends a sample to that file, to find
 * the turn counters: u32 frame, u32 party table, u32 enemy table, then the 8 party and 8 enemy
 * records (0xF90 each) and the battle globals 0x0112A000..0x01135000. Game data: kept on the
 * device or in build/, never shared. */
#define CTB_LO BATTLE_LO
#define CTB_HI BATTLE_HI
static void ctb_poll(unsigned frame) {
    static const char *path = (const char *)-1;
    static FILE *o;
    if (path == (const char *)-1) path = getenv("FFX_CTB_FILE");
    if (!path || !is_ffx() || !MEM8(BATTLE_MAIN) || frame % 10) return;
    uint32_t pp = MEM32(PARTY_PTR), ep = MEM32(ENEMY_PTR);
    if (!ok(pp) || !ok(ep)) return;
    if (!o && !(o = fopen(path, "ab"))) { path = NULL; return; }
    uint32_t hdr[3] = { frame, pp, ep };
    fwrite(hdr, 4, 3, o);
    fwrite(hle_ptr(pp), 1, 8 * REC, o);
    fwrite(hle_ptr(ep), 1, 8 * REC, o);
    fwrite(hle_ptr(CTB_LO), 1, CTB_HI - CTB_LO, o);
    fflush(o);
}

void ffx_hud_poll(void) {
    dump_poll();
    dmg_poll();
    static unsigned ctb_frame;
    ctb_poll(ctb_frame++);
    static int trace = -1;
    static unsigned frame;
    if (trace < 0) trace = getenv("FFX_HUD_TRACE") != NULL;
    /* every change of anyone's HP, the frame it happens: "[hud] hp f=frame p0=520 e1=130 ..." */
    if (trace && is_ffx() && MEM8(BATTLE_MAIN)) {
        static uint32_t last[8 + 8];
        uint32_t pp = MEM32(PARTY_PTR), ep = MEM32(ENEMY_PTR), now[16];
        if (ok(pp) && ok(ep)) {
            for (int i = 0; i < 8; i++) now[i] = MEM32(pp + i * REC + 0x5D0), now[8 + i] = MEM32(ep + i * REC + 0x5D0);
            if (memcmp(now, last, sizeof now)) {
                char line[512];
                int n = snprintf(line, sizeof line, "[hud] hp f=%u", frame);
                for (int i = 0; i < 16 && n < (int)sizeof line - 24; i++)
                    if (now[i] != last[i]) n += snprintf(line + n, sizeof line - n, " %c%d=%u(dc8=%u)", i < 8 ? 'p' : 'e', i & 7, now[i],
                                                         MEM8((i < 8 ? pp + i * REC : ep + (i - 8) * REC) + 0xDC8));
                fprintf(stderr, "%s\n", line);
                memcpy(last, now, sizeof last);
            }
        }
    }
    if (trace && !(++frame % 60)) {
        char buf[8192];
        if (ffx_hud_snapshot(buf, sizeof buf)) fprintf(stderr, "[hud] %s\n", buf);
        static int named;
        if (!named) {
            char a[64], b[64];
            if (ffx_hud_item_name(0x2000, a, sizeof a) && ffx_hud_item_name(0x2023, b, sizeof b)) {
                named = 1;
                fprintf(stderr, "[hud] items: 0x2000 %s, 0x2023 %s\n", a, b);
            }
        }
    }
}
