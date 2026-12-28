/* ffx_kernel32.c - kernel32 calls win32hle does not answer, that FFX, its VC++ 2012
 * runtime, FMOD or Iggy make. Where an older call does the same work it is used. Lifted
 * code runs one thread at a time (win32hle's machine lock), so the interlocked calls
 * need no atomics. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "win32hle.h"
#include "ffx_shims.h"

static recomp_func_t fn(const char *name) {
    recomp_func_t f = ffx_find_shim(name);
    if (!f) hle_fatal("[k32] win32hle has no %s", name);
    return f;
}

static void k_EncodePointer(void)  { RET(A32(0), 1); }
static void k_DecodePointer(void)  { RET(A32(0), 1); }
static void k_IsDebuggerPresent(void) { RET(0, 0); }
static void k_DebugBreak(void) { fprintf(stderr, "[k32] DebugBreak from guest\n"); RET(0, 0); }
static void k_DisableThreadLibraryCalls(void) { RET(1, 1); }
static void k_AreFileApisANSI(void) { RET(1, 0); }
static void k_GetConsoleCP(void) { RET(65001, 0); }
static void k_SwitchToThread(void) { hle_yield(); RET(1, 0); }
static void k_SetThreadAffinityMask(void) { RET(1, 2); }        /* the old mask: "all of one CPU" */
static void k_GetNumaHighestNodeNumber(void) { if (A32(0)) MEM32(A32(0)) = 0; RET(1, 1); }
static void k_GetProcessId(void) { RET(ffx_call_shim(fn("GetCurrentProcessId"), 0, NULL), 1); }
static void k_SetThreadExecutionState(void) { RET(0x80000000u, 1); }  /* ES_CONTINUOUS: the old state */
static void k_SetThreadUILanguage(void) { RET(A32(0), 1); }
static void k_HeapCompact(void) { RET(0x10000u, 2); }
static void k_HeapQueryInformation(void) { RET(0, 5); }

static void k_InitializeCriticalSectionAndSpinCount(void) {   /* (cs, spin) */
    uint32_t a[1] = { A32(0) };
    ffx_call_shim(fn("InitializeCriticalSection"), 1, a);
    RET(1, 2);
}
static void k_InitializeCriticalSectionEx(void) {            /* (cs, spin, flags) */
    uint32_t a[1] = { A32(0) };
    ffx_call_shim(fn("InitializeCriticalSection"), 1, a);
    RET(1, 3);
}

static void k_GetTickCount64(void) {
    uint64_t ms = hle_ticks_ns(hle_ticks()) / 1000000u;
    g_edx = (uint32_t)(ms >> 32);
    RET((uint32_t)ms, 0);
}

/* SLIST_HEADER: { next, depth:16, sequence:16 }; an entry's first word is its next */
static void k_InitializeSListHead(void) { uint32_t h = A32(0); MEM32(h) = 0, MEM32(h + 4) = 0; RET(0, 1); }
static void k_InterlockedPushEntrySList(void) {
    uint32_t h = A32(0), e = A32(1), old = MEM32(h);
    MEM32(e) = old, MEM32(h) = e;
    MEM16(h + 4) = (uint16_t)(MEM16(h + 4) + 1), MEM16(h + 6) = (uint16_t)(MEM16(h + 6) + 1);
    RET(old, 2);
}
static void k_InterlockedPopEntrySList(void) {
    uint32_t h = A32(0), e = MEM32(h);
    if (e) MEM32(h) = MEM32(e), MEM16(h + 4) = (uint16_t)(MEM16(h + 4) - 1), MEM16(h + 6) = (uint16_t)(MEM16(h + 6) + 1);
    RET(e, 1);
}
static void k_InterlockedFlushSList(void) {
    uint32_t h = A32(0), e = MEM32(h);
    MEM32(h) = 0, MEM16(h + 4) = 0;
    RET(e, 1);
}
static void k_QueryDepthSList(void) { RET(MEM16(A32(0) + 4), 1); }

static void k_GetCommandLineW(void) {
    static uint32_t w;
    if (!w) {
        const char *a = (const char *)hle_ptr(ffx_call_shim(fn("GetCommandLineA"), 0, NULL));
        uint32_t n = (uint32_t)strlen(a);
        uint16_t *p = (uint16_t *)hle_heap_alloc(2 * n + 2, 1);
        for (uint32_t i = 0; i < n; i++) p[i] = (uint8_t)a[i];
        w = hle_va(p);
    }
    RET(w, 0);
}
static void k_GetStartupInfoW(void) {                          /* STARTUPINFOW, 68 bytes */
    uint32_t si = A32(0);
    memset(hle_ptr(si), 0, 68);
    MEM32(si) = 68;
    RET(0, 1);
}
static void k_GetVersionExW(void) {                            /* OSVERSIONINFO(EX)W */
    uint32_t v = A32(0);
    if (!v) RET(0, 1);
    uint32_t size = MEM32(v);
    memset(hle_ptr(v + 4), 0, size > 4 && size <= 284 ? size - 4 : 272);
    MEM32(v + 4) = 6, MEM32(v + 8) = 1, MEM32(v + 12) = 7601, MEM32(v + 16) = 2;   /* Windows 7 SP1 */
    const char *sp = "Service Pack 1";
    for (int i = 0; sp[i]; i++) MEM16(v + 20 + 2 * i) = (uint8_t)sp[i];
    if (size >= 284) MEM16(v + 276) = 1, MEM16(v + 278) = 0, MEM8(v + 282) = 1;   /* SP 1.0, workstation */
    RET(1, 1);
}
static void k_GlobalMemoryStatusEx(void) {                     /* MEMORYSTATUSEX, 64 bytes */
    uint32_t m = A32(0);
    uint64_t gb = 1ull << 30;
    uint64_t v[7] = { 8 * gb, 6 * gb, 16 * gb, 12 * gb, 2 * gb, 2 * gb - (512ull << 20), 0 };
    MEM32(m + 4) = 25;
    memcpy(hle_ptr(m + 8), v, sizeof v);
    RET(1, 1);
}

void ffx_SetFilePointer(void);                                 /* ffx_files.c: the archive with its mods */
void ffx_GetFileSize(void);
static void k_SetFilePointerEx(void) {                         /* (h, dist lo, dist hi, &new, method) */
    uint32_t mark = hle_scratch_mark(), hi = hle_scratch(4);
    MEM32(hi) = A32(2);
    uint32_t pnew = A32(3);
    uint32_t a[4] = { A32(0), A32(1), hi, A32(4) };
    uint32_t lo = ffx_call_shim(ffx_SetFilePointer, 4, a);
    int ok = lo != 0xFFFFFFFFu || hle_get_last_error() == 0;
    if (ok && pnew) MEM32(pnew) = lo, MEM32(pnew + 4) = MEM32(hi);
    hle_scratch_release(mark);
    RET(ok, 5);
}
static void k_GetFileSizeEx(void) {                            /* (h, &size) */
    uint32_t mark = hle_scratch_mark(), hi = hle_scratch(4);
    uint32_t out = A32(1);
    uint32_t a[2] = { A32(0), hi };
    uint32_t lo = ffx_call_shim(ffx_GetFileSize, 2, a);
    int ok = lo != 0xFFFFFFFFu || hle_get_last_error() == 0;
    if (ok && out) MEM32(out) = lo, MEM32(out + 4) = MEM32(hi);
    hle_scratch_release(mark);
    RET(ok, 2);
}

/* The ANSI environment block, widened (made once: the block does not change). */
static void k_GetEnvironmentStringsW(void) {
    static uint32_t w;
    if (!w) {
        uint32_t a = ffx_call_shim(fn("GetEnvironmentStringsA"), 0, NULL);
        uint32_t n = 0;
        while (a && (MEM8(a + n) || MEM8(a + n + 1))) n++;
        n += 2;                                              /* the last string's NUL and the block's */
        uint16_t *p = (uint16_t *)hle_heap_alloc(2 * n + 4, 1);
        for (uint32_t i = 0; a && i < n; i++) p[i] = MEM8(a + i);
        w = hle_va(p);
    }
    RET(w, 0);
}

static void k_GetThreadTimes(void) {                   /* (h, &create, &exit, &kernel, &user) */
    for (int i = 1; i <= 4; i++) if (A32(i)) MEM32(A32(i)) = 0, MEM32(A32(i) + 4) = 0;
    RET(1, 5);
}

/* RaiseException(code, flags, n, args). 0x406D1388 is the VC++ way of naming a thread for a
 * debugger: the game raises it inside a handler of its own and, with no debugger, carries on.
 * win32hle has no guest exception handling, so it returns as the handler would. */
static void k_RaiseException(void) {
    if (A32(0) == 0x406D1388u) RET(0, 4);
    uint32_t a[4] = { A32(0), A32(1), A32(2), A32(3) };
    RET(ffx_call_shim(fn("RaiseException"), 4, a), 4);
}

/* ReadFile on standard input: FFX is a windowed program, which on Windows has no console, so a
 * read there ends at once with nothing. win32hle reads the host's stdin, which blocks (and,
 * holding the machine lock, stops every guest thread). */
int ffx_folder_read(void);
static void k_ReadFile(void) {                             /* (h, buf, n, &read, overlapped) */
    if (A32(0) == 0x11u) { if (A32(3)) MEM32(A32(3)) = 0; RET(1, 5); }
    if (ffx_folder_read()) RET(1, 5);                      /* ffx_files.c: an archive in a picked folder */
    uint32_t a[5] = { A32(0), A32(1), A32(2), A32(3), A32(4) };
    RET(ffx_call_shim(fn("ReadFile"), 5, a), 5);
}

/* OpenThread(access, inherit, tid): Iggy opens the thread it just made to set its priority,
 * then closes the handle. Priorities are not modelled, so the pseudo-handle of "this
 * thread" stands in: SetThreadPriority takes it and closing it does nothing. */
static void k_OpenThread(void) { RET(0xFFFFFFFEu, 3); }

/* SystemTimeToTzSpecificLocalTime(tz, &utc, &local) and its reverse: the host's own time zone
 * (tz is NULL for the current one, as FFX passes it). FFX converts a save's time with it when a
 * save is written over another: that save crashed the game on the Thor. SYSTEMTIME is eight
 * WORDs: year, month, weekday, day, hour, minute, second, ms. */
static int64_t st_to_unix(uint32_t st, int as_local) {
    const uint16_t *w = (const uint16_t *)hle_ptr(st);
    struct tm t;
    memset(&t, 0, sizeof t);
    t.tm_year = w[0] - 1900, t.tm_mon = w[1] - 1, t.tm_mday = w[3];
    t.tm_hour = w[4], t.tm_min = w[5], t.tm_sec = w[6];
    if (as_local) { t.tm_isdst = -1; return (int64_t)mktime(&t); }
#ifdef _WIN32
    return (int64_t)_mkgmtime(&t);
#else
    return (int64_t)timegm(&t);
#endif
}
static void unix_to_st(int64_t secs, int as_local, uint32_t st, uint16_t ms) {
    time_t s = (time_t)secs;
    struct tm t;
#ifdef _WIN32
    if (as_local) localtime_s(&t, &s); else gmtime_s(&t, &s);
#else
    if (as_local) localtime_r(&s, &t); else gmtime_r(&s, &t);
#endif
    uint16_t *w = (uint16_t *)hle_ptr(st);
    w[0] = (uint16_t)(t.tm_year + 1900), w[1] = (uint16_t)(t.tm_mon + 1), w[2] = (uint16_t)t.tm_wday;
    w[3] = (uint16_t)t.tm_mday, w[4] = (uint16_t)t.tm_hour, w[5] = (uint16_t)t.tm_min, w[6] = (uint16_t)t.tm_sec, w[7] = ms;
}
static void k_SystemTimeToTzSpecificLocalTime(void) {      /* (tz, &utc, &local) */
    if (!A32(1) || !A32(2)) RET(0, 3);
    unix_to_st(st_to_unix(A32(1), 0), 1, A32(2), MEM16(A32(1) + 14));
    RET(1, 3);
}
static void k_TzSpecificLocalTimeToSystemTime(void) {      /* (tz, &local, &utc) */
    if (!A32(1) || !A32(2)) RET(0, 3);
    unix_to_st(st_to_unix(A32(1), 1), 0, A32(2), MEM16(A32(1) + 14));
    RET(1, 3);
}

static const win32hle_shim g_k32[] = {
    { "SystemTimeToTzSpecificLocalTime", k_SystemTimeToTzSpecificLocalTime },
    { "TzSpecificLocalTimeToSystemTime", k_TzSpecificLocalTimeToSystemTime },
    { "RaiseException",              k_RaiseException },
    { "OpenThread",                  k_OpenThread },
    { "ReadFile",                    k_ReadFile },
    { "GetThreadTimes",              k_GetThreadTimes },
    { "GetEnvironmentStringsW",      k_GetEnvironmentStringsW },
    { "EncodePointer",               k_EncodePointer },
    { "DecodePointer",               k_DecodePointer },
    { "IsDebuggerPresent",           k_IsDebuggerPresent },
    { "DebugBreak",                  k_DebugBreak },
    { "DisableThreadLibraryCalls",   k_DisableThreadLibraryCalls },
    { "AreFileApisANSI",             k_AreFileApisANSI },
    { "GetConsoleCP",                k_GetConsoleCP },
    { "GetConsoleOutputCP",          k_GetConsoleCP },
    { "SwitchToThread",              k_SwitchToThread },
    { "SetThreadAffinityMask",       k_SetThreadAffinityMask },
    { "GetNumaHighestNodeNumber",    k_GetNumaHighestNodeNumber },
    { "GetProcessId",                k_GetProcessId },
    { "SetThreadExecutionState",     k_SetThreadExecutionState },
    { "SetThreadUILanguage",         k_SetThreadUILanguage },
    { "HeapCompact",                 k_HeapCompact },
    { "HeapQueryInformation",        k_HeapQueryInformation },
    { "InitializeCriticalSectionAndSpinCount", k_InitializeCriticalSectionAndSpinCount },
    { "InitializeCriticalSectionEx", k_InitializeCriticalSectionEx },
    { "GetTickCount64",              k_GetTickCount64 },
    { "InitializeSListHead",         k_InitializeSListHead },
    { "InterlockedPushEntrySList",   k_InterlockedPushEntrySList },
    { "InterlockedPopEntrySList",    k_InterlockedPopEntrySList },
    { "InterlockedFlushSList",       k_InterlockedFlushSList },
    { "QueryDepthSList",             k_QueryDepthSList },
    { "GetCommandLineW",             k_GetCommandLineW },
    { "GetStartupInfoW",             k_GetStartupInfoW },
    { "GetVersionExW",               k_GetVersionExW },
    { "GlobalMemoryStatusEx",        k_GlobalMemoryStatusEx },
    { "SetFilePointerEx",            k_SetFilePointerEx },
    { "GetFileSizeEx",               k_GetFileSizeEx },
    { 0, 0 }
};

void ffx_kernel32_register(void) { win32hle_register(g_k32); }

/* An x86 system call gate (int 2Eh) in lifted code. Neither game makes system calls: the one
 * in FFX-2.exe (0x0078301C) is in bytes the lifter took for code (data among the functions,
 * full of int1 and the like), which nothing runs. Reaching it means a jump into data. */
__attribute__((weak)) void recomp_syscall(int vector) {
    hle_fatal("[ffx] system call (int %02Xh) at func %06X: a jump into data", vector, g_cur_func);
}
