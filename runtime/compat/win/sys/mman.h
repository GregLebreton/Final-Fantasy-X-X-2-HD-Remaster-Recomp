/* sys/mman.h for the Windows test host: just what win32hle's guest_mem.c asks of mmap.
 * The guest's 4 GB is one MEM_RESERVE; a MAP_FIXED mapping inside it is fresh zero
 * pages (decommit, then commit if accessible); munmap decommits. */
#ifndef FFX_SYS_MMAN_H
#define FFX_SYS_MMAN_H
#include <stddef.h>
#include <sys/types.h>
#define PROT_NONE  0
#define PROT_READ  1
#define PROT_WRITE 2
#define PROT_EXEC  4
#define MAP_SHARED    0x01
#define MAP_PRIVATE   0x02
#define MAP_FIXED     0x10
#define MAP_ANONYMOUS 0x20
#define MAP_ANON      MAP_ANONYMOUS
#define MAP_NORESERVE 0x4000
#define MAP_FIXED_NOREPLACE 0x100000
#define MAP_FAILED ((void *)-1)
#define MADV_DONTNEED 4
void *mmap(void *addr, size_t len, int prot, int flags, int fd, off_t off);
int munmap(void *addr, size_t len);
int mprotect(void *addr, size_t len, int prot);
int madvise(void *addr, size_t len, int advice);
#endif
