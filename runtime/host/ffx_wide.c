/* ffx_wide.c - the Unicode (W) Win32 calls, on top of win32hle's ANSI (A) ones.
 *
 * win32hle answers the A calls; FFX, its VC++ 2012 runtime and FMOD also use the W ones.
 * Each W call listed here converts its string arguments to UTF-8 in per-thread guest
 * scratch, runs the A shim with them in the same stack slots (the two take the same
 * arguments, so the A shim pops the right count), and converts an output buffer back to
 * UTF-16. An integer resource ID (MAKEINTRESOURCE, below 0x10000) is passed through.
 * A W call whose A shim does not exist is left alone (it stays an unanswered stub).
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "win32hle.h"

const win32hle_shim *ffx_mod_shim_table(void);   /* ffx_modules.c: its overrides of the A calls */

void ffx_CreateFileA(void);

typedef struct {
    const char *w, *a;
    uint8_t in;            /* bit i: arg i is an input LPCWSTR */
    int8_t buf, size;      /* an output buffer of `size` WCHARs (-1: none); the A call returns its length */
} wide_call;

static const wide_call k_calls[] = {
    { "GetModuleHandleW",      "GetModuleHandleA",      1 << 0, -1, -1 },
    { "LoadLibraryW",          "LoadLibraryA",          1 << 0, -1, -1 },
    { "LoadLibraryExW",        "LoadLibraryExA",        1 << 0, -1, -1 },
    { "CreateFileW",           "CreateFileA",           1 << 0, -1, -1 },
    { "DeleteFileW",           "DeleteFileA",           1 << 0, -1, -1 },
    { "CreateDirectoryW",      "CreateDirectoryA",      1 << 0, -1, -1 },
    { "RemoveDirectoryW",      "RemoveDirectoryA",      1 << 0, -1, -1 },
    { "GetFileAttributesW",    "GetFileAttributesA",    1 << 0, -1, -1 },
    { "SetFileAttributesW",    "SetFileAttributesA",    1 << 0, -1, -1 },
    { "SetCurrentDirectoryW",  "SetCurrentDirectoryA",  1 << 0, -1, -1 },
    { "CopyFileW",             "CopyFileA",             3,      -1, -1 },
    { "SetEnvironmentVariableW", "SetEnvironmentVariableA", 3,  -1, -1 },
    { "OutputDebugStringW",    "OutputDebugStringA",    1 << 0, -1, -1 },
    { "CreateEventW",          "CreateEventA",          1 << 3, -1, -1 },
    { "CreateMutexW",          "CreateMutexA",          1 << 2, -1, -1 },
    { "CreateSemaphoreW",      "CreateSemaphoreA",      1 << 3, -1, -1 },
    { "FindResourceW",         "FindResourceA",         6,      -1, -1 },
    { "MessageBoxW",           "MessageBoxA",           6,      -1, -1 },
    { "GetModuleFileNameW",    "GetModuleFileNameA",    0,       1,  2 },
    { "GetCurrentDirectoryW",  "GetCurrentDirectoryA",  0,       1,  0 },
    { "GetTempPathW",          "GetTempPathA",          0,       1,  0 },
    { "GetEnvironmentVariableW", "GetEnvironmentVariableA", 1 << 0, 1, 2 },
    { "GetFullPathNameW",      "GetFullPathNameA",      1 << 0,  2,  1 },
    { "GetDiskFreeSpaceExW",   "GetDiskFreeSpaceExA",   1 << 0, -1, -1 },
    { "GetDriveTypeW",         "GetDriveTypeA",         1 << 0, -1, -1 },
    /* the window is ANSI: its messages are the A ones */
    { "PeekMessageW",          "PeekMessageA",          0,      -1, -1 },
    { "DispatchMessageW",      "DispatchMessageA",      0,      -1, -1 },
    { "SendMessageW",          "SendMessageA",          0,      -1, -1 },
};
#define NCALLS (int)(sizeof k_calls / sizeof k_calls[0])

static recomp_func_t g_a_fn[NCALLS];

/* UTF-16 (guest) to UTF-8 in scratch; its VA */
static uint32_t w_to_u8(uint32_t wva) {
    const uint16_t *w = (const uint16_t *)hle_ptr(wva);
    uint32_t n = 0;
    while (w[n]) n++;
    uint32_t out = hle_scratch(n * 3 + 1);
    uint8_t *o = (uint8_t *)hle_ptr(out);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t c = w[i];
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < n && w[i + 1] >= 0xDC00 && w[i + 1] < 0xE000)
            c = 0x10000 + ((c - 0xD800) << 10) + (w[++i] - 0xDC00);
        if (c < 0x80) *o++ = (uint8_t)c;
        else if (c < 0x800) *o++ = (uint8_t)(0xC0 | c >> 6), *o++ = (uint8_t)(0x80 | (c & 63));
        else if (c < 0x10000) *o++ = (uint8_t)(0xE0 | c >> 12), *o++ = (uint8_t)(0x80 | ((c >> 6) & 63)), *o++ = (uint8_t)(0x80 | (c & 63));
        else *o++ = '?';                                   /* outside the BMP: not in a path FFX uses */
    }
    *o = 0;
    return out;
}

/* UTF-8 (guest) to UTF-16 (guest), at most cap WCHARs with the NUL; the length written */
static uint32_t u8_to_w(uint32_t u8, uint32_t wva, uint32_t cap) {
    const uint8_t *s = (const uint8_t *)hle_ptr(u8);
    uint16_t *w = (uint16_t *)hle_ptr(wva);
    uint32_t n = 0;
    while (*s && n + 1 < cap) {
        uint32_t c = *s++;
        if (c >= 0xE0 && s[0] && s[1]) c = ((c & 15) << 12) | ((s[0] & 63) << 6) | (s[1] & 63), s += 2;
        else if (c >= 0xC0 && s[0]) c = ((c & 31) << 6) | (s[0] & 63), s += 1;
        w[n++] = (uint16_t)c;
    }
    if (cap) w[n] = 0;
    return n;
}

static void wide_entry(void) {
    const char *name = g_cur_import ? g_cur_import : "";
    int k = 0;
    while (k < NCALLS && strcmp(k_calls[k].w, name)) k++;
    if (k == NCALLS || !g_a_fn[k]) hle_fatal("[wide] %s: no A call to run", name);
    const wide_call *c = &k_calls[k];
    uint32_t mark = hle_scratch_mark();
    for (int i = 0; i < 8; i++)
        if ((c->in >> i) & 1) {
            uint32_t v = A32(i);
            if (v >= 0x10000u) MEM32(g_esp + 4 + 4 * i) = w_to_u8(v);
        }
    uint32_t wbuf = 0, cap = 0, abuf = 0;
    if (c->buf >= 0) {
        wbuf = A32(c->buf), cap = A32(c->size);
        abuf = hle_scratch(cap * 3 + 4);
        MEM32(g_esp + 4 + 4 * c->buf) = abuf;
        /* the A call sees the same size, in bytes */
    }
    g_a_fn[k]();
    if (c->buf >= 0 && wbuf && g_eax && g_eax < cap) g_eax = u8_to_w(abuf, wbuf, cap);
    hle_scratch_release(mark);
}

recomp_func_t ffx_find_shim(const char *a) {
    const win32hle_shim *tables[] = { ffx_mod_shim_table(), win32hle_module, win32hle_kernel32, win32hle_kernel32_ext,
                                      win32hle_kernel32_crt, win32hle_user32, win32hle_advapi32, win32hle_gdi32 };
    for (size_t t = 0; t < sizeof tables / sizeof *tables; t++)
        for (const win32hle_shim *s = tables[t]; s && s->name; s++)
            if (!strcmp(s->name, a)) return s->fn;
    return NULL;
}

/* Run a shim from another shim, with its own stack frame (it pops it): its eax. */
uint32_t ffx_call_shim(recomp_func_t fn, int n, const uint32_t *args) {
    g_esp -= 4u * (uint32_t)(n + 1);
    MEM32(g_esp) = RECOMP_RETADDR;
    for (int i = 0; i < n; i++) MEM32(g_esp + 4 + 4 * (uint32_t)i) = args[i];
    fn();
    return g_eax;
}

/* WIN32_FIND_DATAA (318 bytes) to WIN32_FIND_DATAW (592): the 44-byte head is the same */
static void find_a_to_w(uint32_t a, uint32_t w) {
    memcpy(hle_ptr(w), hle_ptr(a), 44);
    u8_to_w(a + 44, w + 44, 260);
    u8_to_w(a + 304, w + 564, 14);
}
static void w_FindFirstFileExW(void) {                  /* (name, level, data, op, filter, flags) */
    static recomp_func_t a_fn;
    if (!a_fn) a_fn = ffx_find_shim("FindFirstFileA");
    uint32_t mark = hle_scratch_mark();
    uint32_t name = w_to_u8(A32(0)), data = A32(2), tmp = hle_scratch(320);
    uint32_t args[2] = { name, tmp };
    uint32_t h = ffx_call_shim(a_fn, 2, args);
    if (h != 0xFFFFFFFFu) find_a_to_w(tmp, data);
    hle_scratch_release(mark);
    RET(h, 6);
}
static void w_FindNextFileW(void) {                     /* (h, data) */
    static recomp_func_t a_fn;
    if (!a_fn) a_fn = ffx_find_shim("FindNextFileA");
    uint32_t mark = hle_scratch_mark(), data = A32(1), tmp = hle_scratch(320);
    uint32_t args[2] = { A32(0), tmp };
    uint32_t ok = ffx_call_shim(a_fn, 2, args);
    if (ok) find_a_to_w(tmp, data);
    hle_scratch_release(mark);
    RET(ok, 2);
}
static void w_MoveFileExW(void) {                       /* (from, to, flags): as MoveFileA */
    static recomp_func_t a_fn;
    if (!a_fn) a_fn = ffx_find_shim("MoveFileA");
    uint32_t mark = hle_scratch_mark();
    uint32_t args[2] = { w_to_u8(A32(0)), A32(1) ? w_to_u8(A32(1)) : 0 };
    uint32_t ok = args[1] ? ffx_call_shim(a_fn, 2, args) : 0;
    hle_scratch_release(mark);
    RET(ok, 3);
}
/* (name, level, &WIN32_FILE_ATTRIBUTE_DATA): attributes, three FILETIMEs, size */
static void w_GetFileAttributesExW(void) {
    static recomp_func_t attr_fn, ff_fn, close_fn;
    if (!attr_fn) attr_fn = ffx_find_shim("GetFileAttributesA"), ff_fn = ffx_find_shim("FindFirstFileA"), close_fn = ffx_find_shim("FindClose");
    uint32_t mark = hle_scratch_mark();
    uint32_t name = w_to_u8(A32(0)), out = A32(2), tmp = hle_scratch(320);
    uint32_t a1[1] = { name };
    uint32_t at = ffx_call_shim(attr_fn, 1, a1);
    uint32_t ok = 0;
    if (at != 0xFFFFFFFFu) {
        memset(hle_ptr(out), 0, 36);
        MEM32(out) = at;
        uint32_t a2[2] = { name, tmp };
        uint32_t h = ffx_call_shim(ff_fn, 2, a2);       /* times and size, from the directory entry */
        if (h != 0xFFFFFFFFu) {
            memcpy(hle_ptr(out + 4), hle_ptr(tmp + 4), 32);
            if (close_fn) { uint32_t a3[1] = { h }; ffx_call_shim(close_fn, 1, a3); }
        }
        ok = 1;
    }
    hle_scratch_release(mark);
    RET(ok, 3);
}
static void w_GetFileAttributesExA(void) {             /* the same, for an ANSI name: widen it first */
    uint32_t mark = hle_scratch_mark();
    const char *a = ASTR(0);
    uint32_t n = (uint32_t)strlen(a), w = hle_scratch(2 * n + 2);
    for (uint32_t i = 0; i <= n; i++) MEM16(w + 2 * i) = (uint8_t)a[i];
    uint32_t args[3] = { w, A32(1), A32(2) };
    uint32_t ok = ffx_call_shim(w_GetFileAttributesExW, 3, args);
    hle_scratch_release(mark);
    RET(ok, 3);
}

static const win32hle_shim g_wide_own[] = {
    { "FindFirstFileExW",      w_FindFirstFileExW },
    { "FindNextFileW",         w_FindNextFileW },
    { "MoveFileExW",           w_MoveFileExW },
    { "GetFileAttributesExW",  w_GetFileAttributesExW },
    { "GetFileAttributesExA",  w_GetFileAttributesExA },
    { 0, 0 }
};

static win32hle_shim g_wide[NCALLS + 1];

void ffx_wide_register(void) {
    int n = 0;
    for (int k = 0; k < NCALLS; k++) {
        g_a_fn[k] = strcmp(k_calls[k].a, "CreateFileA") ? ffx_find_shim(k_calls[k].a) : ffx_CreateFileA;   /* ffx_files.c */
        if (!g_a_fn[k]) { fprintf(stderr, "[wide] %s: win32hle has no %s\n", k_calls[k].w, k_calls[k].a); continue; }
        g_wide[n].name = k_calls[k].w, g_wide[n].fn = wide_entry, n++;
    }
    g_wide[n].name = 0, g_wide[n].fn = 0;
    win32hle_register(g_wide);
    win32hle_register(g_wide_own);
}
