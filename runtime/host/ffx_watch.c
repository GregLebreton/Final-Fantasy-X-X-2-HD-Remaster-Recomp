/* ffx_watch.c - a hardware write watchpoint on one guest address, for finding who corrupts it
 * (PC only; FFX_WATCH=<guest VA in hex>). Every thread of the process gets DR0 on the host address
 * of that dword (rescanned each second, for threads made later); each write logs the new value,
 * the guest function running, the host code that wrote it (ffx-host.exe+offset, for addr2line)
 * and the guest registers. Off unless asked: it costs nothing then. */
#ifdef _WIN32
#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdlib.h>
#include "win32hle.h"
#include "host.h"

static uintptr_t g_watch;
static volatile LONG g_hits;

static LONG WINAPI on_step(EXCEPTION_POINTERS *ep) {
    if (ep->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP || !(ep->ContextRecord->Dr6 & 1)) return EXCEPTION_CONTINUE_SEARCH;
    ep->ContextRecord->Dr6 = 0;
    static uint32_t last;
    uint32_t now = *(volatile uint32_t *)g_watch;
    if (now != last && InterlockedIncrement(&g_hits) <= 4000) {
        last = now;
        HMODULE exe = GetModuleHandleA(NULL);
        fprintf(stderr, "[watch] %08llX = %08X by func %06X (ffx-host.exe+0x%llx) thread %lu eax %08X ecx %08X edx %08X esi %08X edi %08X esp %08X\n",
                (unsigned long long)(g_watch - (uintptr_t)g_mem_base), *(volatile uint32_t *)g_watch, g_cur_func,
                (unsigned long long)(ep->ContextRecord->Rip - (uintptr_t)exe), GetCurrentThreadId(),
                g_eax, g_ecx, g_edx, g_esi, g_edi, g_esp);
    }
    return EXCEPTION_CONTINUE_EXECUTION;
}

static void arm(DWORD tid) {
    if (tid == GetCurrentThreadId()) return;
    HANDLE h = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, tid);
    if (!h) return;
    if (SuspendThread(h) != (DWORD)-1) {
        CONTEXT c = { .ContextFlags = CONTEXT_DEBUG_REGISTERS };
        if (GetThreadContext(h, &c) && c.Dr0 != g_watch) {
            c.Dr0 = g_watch;
            c.Dr7 = (c.Dr7 & ~0xF0003ull) | 1 | (1ull << 16) | (3ull << 18);   /* local, on write, 4 bytes */
            SetThreadContext(h, &c);
        }
        ResumeThread(h);
    }
    CloseHandle(h);
}

static DWORD WINAPI armer(LPVOID p) {
    (void)p;
    for (;;) {
        HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        THREADENTRY32 te = { .dwSize = sizeof te };
        if (s != INVALID_HANDLE_VALUE) {
            for (BOOL ok = Thread32First(s, &te); ok; ok = Thread32Next(s, &te))
                if (te.th32OwnerProcessID == GetCurrentProcessId()) arm(te.th32ThreadID);
            CloseHandle(s);
        }
        Sleep(1000);
    }
    return 0;
}

void ffx_watch_start(void) {
    const char *e = getenv("FFX_WATCH");
    if (!e || !*e) return;
    uint32_t va = (uint32_t)strtoul(e, NULL, 16) & ~3u;
    g_watch = (uintptr_t)g_mem_base + va;
    AddVectoredExceptionHandler(1, on_step);
    CreateThread(NULL, 0, armer, NULL, 0, NULL);
    fprintf(stderr, "[watch] writes to guest %08X logged\n", va);
}
#else
void ffx_watch_start(void) {}
#endif
