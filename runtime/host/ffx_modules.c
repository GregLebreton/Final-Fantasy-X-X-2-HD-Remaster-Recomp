/* ffx_modules.c - the game's own DLLs, lifted, as modules of one program.
 *
 * win32hle runs one lifted image and answers its imports with shims; a DLL file the
 * guest loads is mapped for its resources only. FFX.exe needs real code from five DLLs
 * of its own folder (the VC++ 2012 runtime, FMOD Ex and FMOD Event, RAD's Iggy), so
 * tools/lift.py lifts each from a copy rebased to the address in the table below, and
 * this file:
 *   - maps each DLL (the user's own file, relocated as it is read) at that address,
 *   - binds every image's imports: a lifted DLL's exports by name or ordinal (forwarders
 *     followed), anything else to win32hle's shims (a self-naming stub when none),
 *   - runs each DLL's DllMain(PROCESS_ATTACH) before the exe's entry, dependencies first,
 *   - answers an indirect call into a DLL from that DLL's dispatch table,
 *   - and serves LoadLibrary/GetModuleHandle/GetProcAddress for these modules.
 * A DLL whose lift is not linked in (its dispatch table is a weak symbol) is not loaded:
 * its imports bind to shims and stubs as before.
 *
 * The magic DLLs (magicFiles/<game>/magic_NNNN.dll, a spell or effect each) are loaded and
 * freed in battle, two at most at a time. tools/lift_magic.py lifts each at a base of its own
 * above 0x80000000; here LoadLibrary maps one there (and runs its DllMain), FreeLibrary runs
 * DllMain(DETACH) and gives the range back. They stay out of win32hle's module list (32
 * entries): nothing asks for their resources or file names.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "win32hle.h"
#include "pe_loader.h"
#include "pe_format.h"
#include "ffx_modules.h"

#define DLL_TABLE(id) \
    extern const recomp_dispatch_entry_t dll_##id##_dispatch_table[] __attribute__((weak)); \
    extern const uint32_t dll_##id##_dispatch_count __attribute__((weak));
DLL_TABLE(msvcr110)
DLL_TABLE(msvcp110)
DLL_TABLE(fmodex)
DLL_TABLE(fmod_event)
DLL_TABLE(iggy_w32)

typedef struct {
    const char *file;                       /* lower case, as imports name it */
    uint32_t base;                          /* tools/lift.py's DLLS: keep the two the same */
    const recomp_dispatch_entry_t *table;
    const uint32_t *count;
    pe_image img;
    int state;                              /* 0 not loaded, 1 mapped (binding), 2 ready, -1 failed */
    const char *dir;                        /* a magic DLL: its folder under the game's */
    int refs;                               /* a magic DLL: LoadLibrary calls not yet freed */
} ffx_mod;

#define MOD(f, b, id) { f, b, dll_##id##_dispatch_table, &dll_##id##_dispatch_count, { 0 }, 0, NULL, 0 }
static ffx_mod g_mods[] = {
    MOD("msvcr110.dll",   0x02800000u, msvcr110),
    MOD("msvcp110.dll",   0x02900000u, msvcp110),
    MOD("fmodex.dll",     0x02A00000u, fmodex),
    MOD("fmod_event.dll", 0x02C00000u, fmod_event),
    MOD("iggy_w32.dll",   0x02D00000u, iggy_w32),
};
#define NMODS (int)(sizeof g_mods / sizeof g_mods[0])

extern const ffx_magic_entry ffx_magic_table[] __attribute__((weak));   /* gen/magic_<game>/magic_table.c */
extern const int ffx_magic_count __attribute__((weak));
extern const char ffx_magic_dir[] __attribute__((weak));
static ffx_mod *g_magic;                    /* one per magic DLL, by base (the table's order) */
static int g_nmagic;
#define MAGIC_LO 0x80000000u

static char g_game_dir[1024];
extern volatile uint32_t hle_lookup_gen;   /* host_lite.c recomp_lookup's cache */
static uint32_t g_init_order[16];           /* DllMain VAs and bases, dependencies first */
static uint32_t g_init_base[16];
static int g_ninit;
static pe_image g_exe;
static int g_exe_up;                        /* the exe is in memory: the bottom screen, on its own thread, may read it */

/* ---------------------------------------------------------------- names */
static void lower_base(const char *path, char *out, size_t n) {
    const char *b = path + strlen(path);
    while (b > path && b[-1] != '\\' && b[-1] != '/' && b[-1] != ':') b--;
    size_t k = 0;
    for (; b[k] && k + 1 < n; k++) out[k] = (char)(b[k] >= 'A' && b[k] <= 'Z' ? b[k] + 32 : b[k]);
    out[k] = 0;
    if (!strchr(out, '.') && k + 4 < n) strcat(out, ".dll");
}
static ffx_mod *mod_by_name(const char *name) {
    char b[80];
    lower_base(name, b, sizeof b);
    for (int i = 0; i < NMODS; i++) if (!strcmp(g_mods[i].file, b)) return &g_mods[i];
    if (!strncmp(b, "magic_", 6))
        for (int i = 0; i < g_nmagic; i++) if (!strcmp(g_magic[i].file, b)) return &g_magic[i];
    return NULL;
}
/* the magic DLL whose range holds va (whether or not it is loaded) */
static ffx_mod *magic_at(uint32_t va) {
    int lo = 0, hi = g_nmagic;
    while (lo < hi) {
        int mid = lo + (hi - lo) / 2;
        const ffx_magic_entry *e = &ffx_magic_table[mid];
        if (va < e->base) hi = mid;
        else if (va >= e->base + e->span) lo = mid + 1;
        else return &g_magic[mid];
    }
    return NULL;
}
static ffx_mod *mod_by_base(uint32_t base) {
    for (int i = 0; i < NMODS; i++) if (g_mods[i].state > 0 && g_mods[i].img.base == base) return &g_mods[i];
    ffx_mod *m = base >= MAGIC_LO ? magic_at(base) : NULL;
    return m && m->state > 0 && m->img.base == base ? m : NULL;
}

/* ---------------------------------------------------------------- lookups */
static recomp_func_t lookup_more(uint32_t va) {
    for (int i = 0; i <= NMODS; i++) {
        ffx_mod *m = i < NMODS ? &g_mods[i] : va >= MAGIC_LO ? magic_at(va) : NULL;
        if (!m || m->state <= 0 || va < m->img.base || va >= m->img.base + m->img.span) continue;
        uint32_t lo = 0, hi = *m->count;
        while (lo < hi) {
            uint32_t mid = lo + (hi - lo) / 2, a = m->table[mid].address;
            if (a == va) return m->table[mid].func;
            if (a < va) lo = mid + 1; else hi = mid;
        }
        return NULL;
    }
    return NULL;
}

static uint32_t resolve_in(ffx_mod *m, const char *name, uint32_t ordinal, int depth);

/* A forwarder ("KERNEL32.HeapAlloc", "NTDLL.RtlUnwind", "MSVCR110.#12"): the lifted
 * module if it is one, else the shim by its bare name. */
static uint32_t resolve_forward(const char *fwd, int depth) {
    char dll[80];
    const char *dot = strchr(fwd, '.');
    if (!dot || dot - fwd > 60) return 0;
    snprintf(dll, sizeof dll, "%.*s.dll", (int)(dot - fwd), fwd);
    ffx_mod *m = mod_by_name(dll);
    if (m && m->table) return resolve_in(m, dot[1] == '#' ? NULL : dot + 1, dot[1] == '#' ? (uint32_t)atoi(dot + 2) : 0, depth + 1);
    return hle_resolve_or_stub(strdup(dot + 1));
}

/* An export of a mapped module, by name (ordinal 0) or by ordinal. */
static uint32_t resolve_in(ffx_mod *m, const char *name, uint32_t ordinal, int depth) {
    if (depth > 4 || m->state <= 0) return 0;
    uint32_t base = m->img.base;
    pe_dos_header *dos = (pe_dos_header *)hle_ptr(base);
    pe_nt_headers32 *nt = (pe_nt_headers32 *)hle_ptr(base + dos->e_lfanew);
    pe_data_dir d = nt->OptionalHeader.DataDirectory[0];
    if (!d.VirtualAddress) return 0;
    const uint32_t *ed = (const uint32_t *)hle_ptr(base + d.VirtualAddress);
    uint32_t ord_base = ed[4], nfunc = ed[5], nname = ed[6];
    const uint32_t *funcs = (const uint32_t *)hle_ptr(base + ed[7]);
    const uint32_t *names = (const uint32_t *)hle_ptr(base + ed[8]);
    const uint16_t *ords = (const uint16_t *)hle_ptr(base + ed[9]);
    uint32_t idx = 0xFFFFFFFFu;
    if (name) {
        uint32_t lo = 0, hi = nname;                         /* the name table is sorted */
        while (lo < hi) {
            uint32_t mid = lo + (hi - lo) / 2;
            int c = strcmp((const char *)hle_ptr(base + names[mid]), name);
            if (!c) { idx = ords[mid]; break; }
            if (c < 0) lo = mid + 1; else hi = mid;
        }
    } else if (ordinal >= ord_base) {
        idx = ordinal - ord_base;
    }
    if (idx >= nfunc || !funcs[idx]) return 0;
    uint32_t rva = funcs[idx];
    if (rva >= d.VirtualAddress && rva < d.VirtualAddress + d.Size)
        return resolve_forward((const char *)hle_ptr(base + rva), depth);
    return base + rva;
}

/* ---------------------------------------------------------------- loading */
static int load(ffx_mod *m);

/* Bind one image's IAT: lifted modules first (loading them), shims for the rest. */
static int bind(const pe_image *img, const char *who) {
    if (!img->import_rva) return 0;
    int unresolved = 0, lifted = 0, shims = 0;
    pe_import_descriptor *d = (pe_import_descriptor *)hle_ptr(img->base + img->import_rva);
    for (; d->Name; d++) {
        const char *dll = (const char *)hle_ptr(img->base + d->Name);
        ffx_mod *m = mod_by_name(dll);
        if (m && (!m->table || load(m) != 0)) m = NULL;
        uint32_t *ilt = (uint32_t *)hle_ptr(img->base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        uint32_t *iat = (uint32_t *)hle_ptr(img->base + d->FirstThunk);
        for (; *ilt; ilt++, iat++) {
            uint32_t va = 0;
            int by_ord = (*ilt & PE_ORDINAL_FLAG) != 0;
            const char *name = by_ord ? NULL : (const char *)hle_ptr(img->base + *ilt + 2);
            if (m) {
                va = resolve_in(m, name, by_ord ? (*ilt & 0xFFFFu) : 0, 0);
                if (va) lifted++;
                else fprintf(stderr, "[mod] %s: %s has no export %s%s%u\n", who, m->file,
                             name ? name : "#", name ? "" : "", name ? 0 : *ilt & 0xFFFFu);
            }
            if (!va) {
                char nm[128];
                if (by_ord) {
                    char b[80];
                    lower_base(dll, b, sizeof b);
                    snprintf(nm, sizeof nm, "%s#%u", b, *ilt & 0xFFFFu);
                }
                va = hle_resolve_or_stub(strdup(by_ord ? nm : name));
                if (va) shims++;
            }
            if (!va) unresolved++;
            *iat = va;
        }
    }
    fprintf(stderr, "[mod] %s: %d imports from lifted DLLs, %d from shims, %d unresolved\n", who, lifted, shims, unresolved);
    return unresolved;
}

static int load(ffx_mod *m) {
    if (m->state == 2 || m->state == 1) return 0;            /* 1: a cycle, bound when it unwinds */
    if (m->state < 0) return -1;
    char path[1200];
    if (m->dir) snprintf(path, sizeof path, "%s/%s/%s", g_game_dir, m->dir, m->file);
    else snprintf(path, sizeof path, "%s/%s", g_game_dir, m->file);
    if (recomp_pe_map_base(path, m->base, &m->img) != 0) { m->state = -1; return -1; }
    m->state = 1;
    if (!m->dir) {
        char guest[1200];
        hle_guest_path(path, guest, sizeof guest);
        hle_module_add(guest, m->img.base, m->img.resource_rva, m->img.resource_size, 0);
    }
    bind(&m->img, m->file);
    m->state = 2;
    hle_lookup_gen++;
    if (m->dir) return 0;                                    /* a magic DLL: LoadLibrary runs its DllMain */
    if (g_ninit < 16) g_init_base[g_ninit] = m->img.base, g_init_order[g_ninit++] = m->img.entry;
    fprintf(stderr, "[mod] %s at 0x%08X, %u lifted functions\n", m->file, m->img.base, *m->count);
    return 0;
}

/* ---------------------------------------------------------------- shims */
static void (*orig_LoadLibraryA)(void), (*orig_GetProcAddress)(void), (*orig_GetModuleHandleA)(void), (*orig_FreeLibrary)(void);

static recomp_func_t shim_of(const win32hle_shim *t, const char *name) {
    for (; t->name; t++) if (!strcmp(t->name, name)) return t->fn;
    return NULL;
}

static void call_dllmain(ffx_mod *m) {
    uint32_t a[3] = { m->img.base, 1, 0 };
    uint32_t ok = hle_call_guest(m->img.entry, 3, a);
    fprintf(stderr, "[mod] %s DllMain(PROCESS_ATTACH) -> %u\n", m->file, ok);
}

static void m_LoadLibraryA(void) {
    const char *name = ASTR(0);
    ffx_mod *m = name ? mod_by_name(name) : NULL;
    if (m && m->table) {
        int was = m->state;
        if (load(m) == 0) {
            if (was != 2) call_dllmain(m);
            m->refs++;
            RET(m->img.base, 1);
        }
    }
    orig_LoadLibraryA();
}
/* A magic DLL: DllMain(DETACH), then its range given back, so it maps afresh next time (as a
 * DLL loaded again does: its data as in the file). Others: as before. */
static void m_FreeLibrary(void) {                             /* (hModule) */
    ffx_mod *m = mod_by_base(A32(0));
    if (m && m->dir && m->state == 2) {
        if (--m->refs > 0) RET(1, 1);                        /* loaded again since: still in use */
        uint32_t a[3] = { m->img.base, 0, 0 };
        hle_call_guest(m->img.entry, 3, a);
        hle_vm_release(m->img.base, m->img.span);
        memset(&m->img, 0, sizeof m->img);
        m->state = 0, hle_lookup_gen++;
        RET(1, 1);
    }
    if (m) RET(1, 1);                                        /* the five stay for the whole run */
    orig_FreeLibrary();
}
static void m_LoadLibraryExA(void) {                          /* (name, hFile, flags) */
    uint32_t name = A32(0);
    /* as LoadLibraryA(name): drop the two extra args */
    uint32_t ret = MEM32(g_esp);
    MEM32(g_esp + 12) = name;
    MEM32(g_esp + 8) = ret;
    g_esp += 8;
    m_LoadLibraryA();
}
static void m_GetModuleHandleA(void) {
    const char *name = ASTR(0);
    ffx_mod *m = name ? mod_by_name(name) : NULL;
    if (m && m->state == 2) RET(m->img.base, 1);
    orig_GetModuleHandleA();
}
static void m_GetProcAddress(void) {                          /* (hModule, name or ordinal) */
    ffx_mod *m = mod_by_base(A32(0));
    if (m) {
        uint32_t n = A32(1);
        uint32_t va = n < 0x10000u ? resolve_in(m, NULL, n, 0) : resolve_in(m, (const char *)hle_ptr(n), 0, 0);
        if (!va) fprintf(stderr, "[mod] GetProcAddress(%s, %s): no such export\n", m->file,
                         n < 0x10000u ? "#ordinal" : (const char *)hle_ptr(n));
        RET(va, 2);
    }
    orig_GetProcAddress();
}

/* (flags, name or address, &module): FROM_ADDRESS (4) finds the image holding it */
static void m_GetModuleHandleExW(void) {
    uint32_t flags = A32(0), name = A32(1), out = A32(2), h = 0;
    if (flags & 4) {
        for (int i = 0; i < NMODS && !h; i++)
            if (g_mods[i].state == 2 && name >= g_mods[i].img.base && name < g_mods[i].img.base + g_mods[i].img.span) h = g_mods[i].img.base;
        ffx_mod *mm = !h && name >= MAGIC_LO ? magic_at(name) : NULL;
        if (mm && mm->state == 2) h = mm->img.base;
        if (!h && name >= g_exe.base && name < g_exe.base + g_exe.span) h = g_exe.base;
    } else if (!name) {
        h = g_exe.base;
    } else {
        char a[260];
        size_t k = 0;
        for (; MEM16(name + 2 * k) && k + 1 < sizeof a; k++) a[k] = (char)MEM16(name + 2 * k);
        a[k] = 0;
        ffx_mod *m = mod_by_name(a);
        if (m && m->state == 2) h = m->img.base;
        else {
            uint32_t mark = hle_scratch_mark(), s = hle_scratch_copy(a, (uint32_t)k + 1);
            uint32_t args[1] = { s };
            g_esp -= 8, MEM32(g_esp) = RECOMP_RETADDR, MEM32(g_esp + 4) = args[0];
            orig_GetModuleHandleA();
            h = g_eax;
            hle_scratch_release(mark);
        }
    }
    if (out) MEM32(out) = h;
    if (!h) hle_set_last_error(126);
    RET(h != 0, 3);
}

static const win32hle_shim g_mod_shims[] = {
    { "GetModuleHandleExW", m_GetModuleHandleExW },
    { "LoadLibraryA",     m_LoadLibraryA },
    { "LoadLibraryExA",   m_LoadLibraryExA },
    { "GetModuleHandleA", m_GetModuleHandleA },
    { "GetProcAddress",   m_GetProcAddress },
    { "FreeLibrary",      m_FreeLibrary },
    { 0, 0 }
};

/* ---------------------------------------------------------------- boot */
void ffx_modules_register(void) {
    /* before recomp_host_init: the first shim registered under a name wins */
    orig_LoadLibraryA = shim_of(win32hle_module, "LoadLibraryA");
    orig_GetProcAddress = shim_of(win32hle_module, "GetProcAddress");
    orig_GetModuleHandleA = shim_of(win32hle_module, "GetModuleHandleA");
    orig_FreeLibrary = shim_of(win32hle_module, "FreeLibrary");
    win32hle_register(g_mod_shims);
    hle_lookup_more = lookup_more;
}

int ffx_modules_boot(const char *game_dir, const char *exe_path) {
    snprintf(g_game_dir, sizeof g_game_dir, "%s", game_dir);
    for (int i = 0; i < NMODS; i++)
        fprintf(stderr, "[mod] %-15s %s\n", g_mods[i].file, g_mods[i].table ? "lifted" : "not lifted (shims)");
    if (ffx_magic_table && !g_magic) {
        g_nmagic = ffx_magic_count;
        g_magic = calloc((size_t)g_nmagic, sizeof *g_magic);
        for (int i = 0; i < g_nmagic; i++) {
            const ffx_magic_entry *e = &ffx_magic_table[i];
            g_magic[i] = (ffx_mod){ e->file, e->base, e->table, e->count, { 0 }, 0, ffx_magic_dir, 0 };
        }
    }
    fprintf(stderr, "[mod] %d magic DLLs lifted%s\n", g_nmagic, g_nmagic ? "" : " (a battle's spells will not load)");
    if (recomp_pe_map(exe_path, &g_exe) != 0) return 1;
    char guest[1200];
    hle_guest_path(exe_path, guest, sizeof guest);
    hle_module_add(guest, g_exe.base, g_exe.resource_rva, g_exe.resource_size, 1);
    int unresolved = bind(&g_exe, "exe");
    __atomic_store_n(&g_exe_up, 1, __ATOMIC_RELEASE);
    fprintf(stderr, "[mod] exe mapped, entry 0x%08X, %d unresolved imports\n", g_exe.entry, unresolved);
    return 0;
}

uint32_t ffx_modules_run(void) {
    for (int i = 0; i < g_ninit; i++) {
        ffx_mod *m = mod_by_base(g_init_base[i]);
        if (m) call_dllmain(m);
    }
    /* FFX_MAGIC_TEST=1: every magic DLL loaded (mapped, bound, DllMain), its two exports
     * looked up, and freed again, as a battle does: a check of the lift without playing to one */
    if (getenv("FFX_MAGIC_TEST")) {
        int ok = 0;
        for (int i = 0; i < g_nmagic; i++) {
            ffx_mod *m = &g_magic[i];
            if (load(m) != 0) { fprintf(stderr, "[magic] %s: not loaded\n", m->file); continue; }
            uint32_t a[3] = { m->img.base, 1, 0 };
            uint32_t r = hle_call_guest(m->img.entry, 3, a);
            uint32_t init = resolve_in(m, "InitMagicPRX", 0, 0), tab = resolve_in(m, "GetEffectOverlayTable", 0, 0);
            int found = lookup_more(init) != NULL && lookup_more(tab) != NULL;
            a[1] = 0;
            hle_call_guest(m->img.entry, 3, a);
            hle_vm_release(m->img.base, m->img.span);
            memset(&m->img, 0, sizeof m->img);
            m->state = 0, hle_lookup_gen++;
            if (r && found) ok++;
            else fprintf(stderr, "[magic] %s: DllMain %u, exports %08X %08X %s\n", m->file, r, init, tab, found ? "lifted" : "NOT lifted");
        }
        fprintf(stderr, "[magic] test: %d of %d loaded, initialised and freed\n", ok, g_nmagic);
    }
    uint32_t args[1];
    return hle_call_guest(g_exe.entry, 0, args);
}

int ffx_modules_up(void) { return __atomic_load_n(&g_exe_up, __ATOMIC_ACQUIRE); }
uint32_t ffx_modules_entry(void) { return g_exe.entry; }
void ffx_modules_exe(uint32_t *base, uint32_t *span) { *base = g_exe.base, *span = g_exe.span; }

const win32hle_shim *ffx_mod_shim_table(void) { return g_mod_shims; }
