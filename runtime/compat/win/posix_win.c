/* posix_win.c - the bodies behind runtime/compat/win's headers (Windows test host only). */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <errno.h>
#include <stdint.h>
#include "sys/mman.h"
#include "sys/statvfs.h"
#include "poll.h"

long ffx_sysconf(int name) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    if (name == 84) return (long)si.dwNumberOfProcessors;
    if (name == 30) return (long)si.dwPageSize;
    return -1;
}

static DWORD win_prot(int prot) {
    if (prot & PROT_EXEC) return (prot & PROT_WRITE) ? PAGE_EXECUTE_READWRITE : PAGE_EXECUTE_READ;
    if (prot & PROT_WRITE) return PAGE_READWRITE;
    if (prot & PROT_READ) return PAGE_READONLY;
    return PAGE_NOACCESS;
}

/* Is [addr, addr+len) inside one reservation of ours (a MAP_FIXED remap)? */
static int reserved(void *addr) {
    MEMORY_BASIC_INFORMATION mi;
    return VirtualQuery(addr, &mi, sizeof mi) && mi.State != MEM_FREE;
}

void *mmap(void *addr, size_t len, int prot, int flags, int fd, off_t off) {
    (void)fd; (void)off;
    if (!(flags & MAP_ANONYMOUS)) { errno = ENODEV; return MAP_FAILED; }
    if (addr && (flags & MAP_FIXED) && reserved(addr)) {
        /* fresh zero pages inside a reservation */
        VirtualFree(addr, len, MEM_DECOMMIT);
        if (prot == PROT_NONE) return addr;
        void *p = VirtualAlloc(addr, len, MEM_COMMIT, win_prot(prot));
        if (p != addr) { errno = ENOMEM; return MAP_FAILED; }
        return addr;
    }
    /* a new region: PROT_NONE is reserved only; anything else is committed */
    void *p = VirtualAlloc(addr, len, prot == PROT_NONE ? MEM_RESERVE : MEM_RESERVE | MEM_COMMIT, win_prot(prot));
    if (!p && addr && !(flags & (MAP_FIXED | MAP_FIXED_NOREPLACE)))
        p = VirtualAlloc(NULL, len, prot == PROT_NONE ? MEM_RESERVE : MEM_RESERVE | MEM_COMMIT, win_prot(prot));
    if (!p) { errno = ENOMEM; return MAP_FAILED; }
    return p;
}

int munmap(void *addr, size_t len) {
    MEMORY_BASIC_INFORMATION mi;
    if (!VirtualQuery(addr, &mi, sizeof mi)) return -1;
    /* a whole allocation of its own is released; part of the guest's block is decommitted */
    if (mi.AllocationBase == addr && mi.RegionSize >= len && mi.State != MEM_FREE) {
        MEMORY_BASIC_INFORMATION end;
        if (VirtualQuery((char *)addr + len, &end, sizeof end) && end.AllocationBase != addr)
            return VirtualFree(addr, 0, MEM_RELEASE) ? 0 : -1;
    }
    return VirtualFree(addr, len, MEM_DECOMMIT) ? 0 : -1;
}

int mprotect(void *addr, size_t len, int prot) {
    DWORD old;
    if (prot == PROT_NONE) return VirtualFree(addr, len, MEM_DECOMMIT) ? 0 : -1;
    /* commit what is not yet committed (VirtualAlloc of committed pages keeps their bytes) */
    if (!VirtualAlloc(addr, len, MEM_COMMIT, win_prot(prot))) return -1;
    return VirtualProtect(addr, len, win_prot(prot), &old) ? 0 : -1;
}

int madvise(void *addr, size_t len, int advice) {
    if (advice != MADV_DONTNEED) return 0;
    /* the pages read as zero afterwards, as on Linux */
    MEMORY_BASIC_INFORMATION mi;
    if (!VirtualQuery(addr, &mi, sizeof mi)) return -1;
    DWORD prot = mi.Protect ? mi.Protect : PAGE_READWRITE;
    VirtualFree(addr, len, MEM_DECOMMIT);
    return VirtualAlloc(addr, len, MEM_COMMIT, prot) ? 0 : -1;
}

int statvfs(const char *path, struct statvfs *out) {
    ULARGE_INTEGER avail, total, freeb;
    char root[4] = { path && path[0] && path[1] == ':' ? path[0] : 'C', ':', '\\', 0 };
    if (!GetDiskFreeSpaceExA(root, &avail, &total, &freeb)) { errno = EIO; return -1; }
    out->f_bsize = out->f_frsize = 4096;
    out->f_blocks = total.QuadPart / 4096, out->f_bfree = freeb.QuadPart / 4096, out->f_bavail = avail.QuadPart / 4096;
    return 0;
}

int poll(struct pollfd *fds, nfds_t n, int ms) {
    for (nfds_t i = 0; i < n; i++) fds[i].revents = 0;
    if (ms > 0) Sleep((DWORD)ms);
    return 0;
}
#endif
