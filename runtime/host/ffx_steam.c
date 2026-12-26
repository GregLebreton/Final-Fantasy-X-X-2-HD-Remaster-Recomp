/* ffx_steam.c - the 9 steam_api.dll imports, answered by the host.
 *
 * GOG's steam_api.dll is a stand-in over Galaxy.dll (GOG's client library). Neither is
 * lifted: on the Thor there is no client to talk to. The game sees Steam start
 * (SteamAPI_Init true, no restart asked for), gets interface objects whose methods
 * answer "nothing" (no overlay), and its callbacks never fire. Achievements are kept here:
 * see "achievements" below.
 *
 * An interface object is a guest object with a vtable of shims, one per slot. The slots
 * the game calls are listed below with their stack argument counts (thiscall: the
 * method pops them); a slot not listed stops the run naming the interface and slot, so
 * its signature can be looked up in the Steamworks headers and added.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "win32hle.h"
#include "ffx_addr.h"

#define SLOTS 64

typedef struct { const char *iface; int slot; int argc; uint32_t ret; } slot_info;
/* Known slots: (interface, vtable index, stack args, return value). Filled in as the game
 * reaches them. */
static const slot_info k_slots[] = {
    /* ISteamUtils (005-007 order) */
    { "ISteamUtils", 0, 0, 0 },          /* GetSecondsSinceAppActive */
    { "ISteamUtils", 1, 0, 0 },          /* GetSecondsSinceComputerActive */
    { "ISteamUtils", 2, 0, 1 },          /* GetConnectedUniverse: public */
    { "ISteamUtils", 3, 0, 0 },          /* GetServerRealTime */
    { "ISteamUtils", 8, 0, 255 },        /* GetCurrentBatteryPower: on AC */
    { "ISteamUtils", 9, 0, 359870 },     /* GetAppID: FFX/X-2 HD Remaster */
    { "ISteamUtils", 10, 1, 0 },         /* SetOverlayNotificationPosition(pos) */
    { "ISteamUtils", 11, 3, 0 },         /* IsAPICallCompleted(call64, &failed): no */
    { "ISteamUtils", 12, 2, 0 },         /* GetAPICallFailureReason(call64) */
    { "ISteamUtils", 13, 6, 0 },         /* GetAPICallResult(call64, buf, n, cb, &failed): no */
    { "ISteamUtils", 14, 0, 0 },         /* RunFrame */
    { "ISteamUtils", 15, 0, 0 },         /* GetIPCCallCount */
    { "ISteamUtils", 16, 1, 0 },         /* SetWarningMessageHook(fn) */
    { "ISteamUtils", 17, 0, 0 },         /* IsOverlayEnabled: no */
    { "ISteamUtils", 18, 0, 0 },         /* BOverlayNeedsPresent: no */
    /* ISteamUser (016/017 order) */
    { "ISteamUser", 0, 0, 1 },           /* GetHSteamUser */
    { "ISteamUser", 1, 0, 1 },           /* BLoggedOn: yes */
    /* ISteamUserStats (011 order) */
    { "ISteamUserStats", 0, 0, 0 },      /* RequestCurrentStats: not sent (no stats callback comes) */
    { "ISteamUserStats", 1, 2, 0 },      /* GetStat(name, &v) (both overloads): no */
    { "ISteamUserStats", 2, 2, 0 },
    { "ISteamUserStats", 3, 2, 0 },      /* SetStat(name, v) (both): no */
    { "ISteamUserStats", 4, 2, 0 },
    { "ISteamUserStats", 5, 4, 0 },      /* UpdateAvgRateStat(name, float, double) */
    { "ISteamUserStats", 6, 2, 0 },      /* GetAchievement(name, &got): one not in the list */
    { "ISteamUserStats", 7, 1, 0 },      /* SetAchievement(name): slot_call answers */
    { "ISteamUserStats", 8, 1, 0 },      /* ClearAchievement(name) */
    { "ISteamUserStats", 9, 3, 0 },      /* GetAchievementAndUnlockTime(name, &got, &t) */
    { "ISteamUserStats", 10, 0, 0 },     /* StoreStats: slot_call answers */
    { "ISteamUserStats", 11, 1, 0 },     /* GetAchievementIcon(name) */
    { "ISteamUserStats", 13, 3, 0 },     /* IndicateAchievementProgress(name, cur, max) */
    { 0, 0, 0, 0 }
};

static const char *const k_ifaces[] = { "ISteamUser", "ISteamUserStats", "ISteamUtils" };
#define NIFACES 3
static uint32_t g_obj[NIFACES];
static char g_names[NIFACES][SLOTS][40];
static win32hle_shim g_slot_shims[NIFACES * SLOTS + 1];

/* ------------------------------------------------------------------ achievements
 *
 * The game decides when one is earned, marks it in its own table and calls SetAchievement with
 * its Steam name; it asks for no answer first. Its marks last only until it closes (on PC, Steam
 * gives them back at the next start), and "earn all the others" looks at them. So each one is
 * written to achievements_FFX.txt / achievements_FFX-2.txt in the game folder ("NAME time" a
 * line), and the marks are set from it when the game asks for its stats (RequestCurrentStats,
 * once, as it starts). The app shows each new one (ffx_ach_new) and lists them all. */
const char *ffx_dir(void);   /* ffx_main.c */
static int g_new[80];
static int g_new_n;          /* written by the game's thread, read by the app's */

static uint32_t ach_table(int *n) {
    if (ffx_is_ffx()) { *n = FFX_ACH_N; return FFX_ACH; }
    if (ffx_is_ffx2()) { *n = X2_ACH_N; return X2_ACH; }
    *n = 0;
    return 0;
}
static void guest_str(uint32_t va, char *out, size_t cap) {
    size_t i = 0;
    for (; va && i + 1 < cap && MEM8(va + i); i++) out[i] = (char)MEM8(va + i);
    out[i] = 0;
}
static int ach_find(const char *name) {
    int n;
    uint32_t t = ach_table(&n);
    for (int i = 0; i < n; i++) {
        char id[64];
        guest_str(MEM32(t + 0x190u * i + 4), id, sizeof id);
        if (!strcmp(id, name)) return i;
    }
    return -1;
}
static void ach_path(char *out, size_t cap) {
    snprintf(out, cap, "%s/achievements_%s.txt", ffx_dir(), ffx_is_ffx2() ? "FFX-2" : "FFX");
}
static uint8_t g_kept[80];   /* the ones in the file */

/* The file into g_kept, and the game's own marks. */
static void ach_load(void) {
    char path[1200], line[128];
    int n, had = 0;
    uint32_t t = ach_table(&n);
    if (!t) return;
    ach_path(path, sizeof path);
    FILE *f = fopen(path, "r");
    if (f) {
        while (fgets(line, sizeof line, f)) {
            line[strcspn(line, " \r\n")] = 0;
            int i = *line ? ach_find(line) : -1;
            if (i >= 0 && !g_kept[i]) g_kept[i] = 1, MEM8(t + 0x190u * i + 0x188) = 1, had++;
        }
        fclose(f);
    }
    fprintf(stderr, "[achievements] %d of %d earned before\n", had, n);
}

static void ach_earned(const char *name) {
    int i = ach_find(name);
    if (i < 0) { fprintf(stderr, "[achievements] not in the game's list: %s\n", name); return; }
    if (g_kept[i]) return;
    g_kept[i] = 1;
    char path[1200];
    ach_path(path, sizeof path);
    FILE *f = fopen(path, "a");
    int ok = f && fprintf(f, "%s %lld\n", name, (long long)time(NULL)) > 0;
    if (f && fclose(f)) ok = 0;
    fprintf(stderr, "[achievements] earned %s%s\n", name, ok ? "" : " (could not be written down)");
    int k = __atomic_load_n(&g_new_n, __ATOMIC_RELAXED);
    if (k < 80) g_new[k] = i, __atomic_store_n(&g_new_n, k + 1, __ATOMIC_RELEASE);
}

/* The Steam name of the k-th one earned since the game started; 0 if there are not that many. */
int ffx_ach_new(int k, char *out, size_t cap) {
    int n;
    if (k < 0 || k >= __atomic_load_n(&g_new_n, __ATOMIC_ACQUIRE)) return 0;
    guest_str(MEM32(ach_table(&n) + 0x190u * g_new[k] + 4), out, cap);
    return 1;
}

static void slot_call(void) {
    /* g_cur_import is this shim's own name: "steam.<iface>.<slot>" */
    const char *n = g_cur_import ? g_cur_import : "?";
    const char *dot = strrchr(n, '.');
    int slot = dot ? atoi(dot + 1) : -1;
    if (!strncmp(n + 6, "ISteamUserStats.", 16)) {
        char name[64];
        int i;
        switch (slot) {
        case 0: ach_load(); break;
        case 6:   /* GetAchievement(name, &got) */
            guest_str(MEM32(g_esp + 4), name, sizeof name);
            if ((i = ach_find(name)) < 0) break;
            if (MEM32(g_esp + 8)) MEM8(MEM32(g_esp + 8)) = g_kept[i];
            RET(1, 2);
        case 7:   /* SetAchievement(name) */
            guest_str(MEM32(g_esp + 4), name, sizeof name);
            ach_earned(name);
            RET(1, 1);
        case 10: RET(1, 0);   /* StoreStats: written already */
        }
    }
    for (const slot_info *s = k_slots; s->iface; s++)
        if (s->slot == slot && !strncmp(n + 6, s->iface, strlen(s->iface)) && n[6 + strlen(s->iface)] == '.')
            RET(s->ret, s->argc);
    hle_fatal("[steam] %s: not answered yet (ecx %08X, args %08X %08X %08X %08X)", n, g_ecx,
              MEM32(g_esp + 4), MEM32(g_esp + 8), MEM32(g_esp + 12), MEM32(g_esp + 16));
}

static uint32_t iface(int i) {
    if (g_obj[i]) return g_obj[i];
    uint8_t *o = (uint8_t *)hle_heap_alloc(8 + 4 * SLOTS, 1);
    uint32_t va = hle_va(o), vt = va + 8;
    MEM32(va) = vt;
    for (int s = 0; s < SLOTS; s++) MEM32(vt + 4 * s) = hle_resolve(g_names[i][s]);
    return g_obj[i] = va;
}

/* steam_api.dll's exports are cdecl (S_CALLTYPE): the caller pops the arguments, so none
 * are popped here (popping them too shifts the caller's stack, and its saved registers
 * come back wrong). */
static void s_SteamAPI_Init(void)                  { RET(1, 0); }
static void s_SteamAPI_RestartAppIfNecessary(void) { RET(0, 0); }   /* (appid): no */
static void s_SteamAPI_Shutdown(void)              { RET(0, 0); }
static void s_SteamAPI_RunCallbacks(void)          { RET(0, 0); }
static void s_SteamAPI_RegisterCallback(void)      { RET(0, 0); }   /* (CCallbackBase *, id) */
static void s_SteamAPI_UnregisterCallback(void)    { RET(0, 0); }   /* (CCallbackBase *) */
static void s_SteamUser(void)                      { RET(iface(0), 0); }
static void s_SteamUserStats(void)                 { RET(iface(1), 0); }
static void s_SteamUtils(void)                     { RET(iface(2), 0); }

static const win32hle_shim g_steam[] = {
    { "SteamAPI_Init",                  s_SteamAPI_Init },
    { "SteamAPI_RestartAppIfNecessary", s_SteamAPI_RestartAppIfNecessary },
    { "SteamAPI_Shutdown",              s_SteamAPI_Shutdown },
    { "SteamAPI_RunCallbacks",          s_SteamAPI_RunCallbacks },
    { "SteamAPI_RegisterCallback",      s_SteamAPI_RegisterCallback },
    { "SteamAPI_UnregisterCallback",    s_SteamAPI_UnregisterCallback },
    { "SteamUser",                      s_SteamUser },
    { "SteamUserStats",                 s_SteamUserStats },
    { "SteamUtils",                     s_SteamUtils },
    { 0, 0 }
};

void ffx_steam_register(void) {
    int k = 0;
    for (int i = 0; i < NIFACES; i++)
        for (int s = 0; s < SLOTS; s++) {
            snprintf(g_names[i][s], sizeof g_names[i][s], "steam.%s.%d", k_ifaces[i], s);
            g_slot_shims[k].name = g_names[i][s], g_slot_shims[k].fn = slot_call, k++;
        }
    g_slot_shims[k].name = 0, g_slot_shims[k].fn = 0;
    win32hle_register(g_slot_shims);
    win32hle_register(g_steam);
}
