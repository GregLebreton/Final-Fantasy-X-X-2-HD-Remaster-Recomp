/* posix_win.h - force-included (-include) when building pcrecomp's win32hle for the
 * Windows x86_64 test host with llvm-mingw. win32hle is written for POSIX hosts
 * (Android, Linux, macOS); this fills in the few calls MinGW lacks. The test host is
 * only for bring-up on the PC; the Thor build never sees this file. */
#ifndef FFX_POSIX_WIN_H
#define FFX_POSIX_WIN_H
#ifdef _WIN32
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <fcntl.h>
#include <io.h>
#include <direct.h>
#include <errno.h>
#include <unistd.h>
#include <sys/types.h>

/* every file is binary (main also sets _fmode) */
#ifndef O_CLOEXEC
#define O_CLOEXEC O_BINARY
#endif
#ifndef O_NOFOLLOW
#define O_NOFOLLOW 0
#endif
#define mkdir(p, ...) _mkdir(p)

static inline struct tm *ffx_localtime_r(const time_t *t, struct tm *out) { return localtime_s(out, t) ? NULL : out; }
static inline struct tm *ffx_gmtime_r(const time_t *t, struct tm *out) { return gmtime_s(out, t) ? NULL : out; }
#define localtime_r ffx_localtime_r
#define gmtime_r ffx_gmtime_r

/* realpath: the full path with forward slashes (the runtime joins paths with '/') */
static inline char *ffx_realpath(const char *p, char *out) {
    char *r = _fullpath(out, p, out ? 1024 : 0);
    if (!r) return NULL;
    for (char *c = r; *c; c++) if (*c == '\\') *c = '/';
    size_t n = strlen(r);
    if (n > 3 && r[n - 1] == '/') r[n - 1] = 0;
    if (_access(r, 0) != 0) { if (!out) free(r); errno = ENOENT; return NULL; }
    return r;
}
#define realpath ffx_realpath

static inline long ffx_readlink(const char *p, char *buf, size_t n) { (void)p; (void)buf; (void)n; errno = EINVAL; return -1; }
#define readlink ffx_readlink

/* the guest's pages are committed in the 4 KB pages Windows has */
static inline int ffx_getpagesize(void) { return 4096; }
#define getpagesize ffx_getpagesize

#ifndef _SC_NPROCESSORS_ONLN
#define _SC_NPROCESSORS_ONLN 84
#define _SC_PAGESIZE 30
long ffx_sysconf(int name);
#define sysconf ffx_sysconf
#endif

/* MinGW's dirent has no d_type; d_ino is always 0, which reads as DT_UNKNOWN (stat it) */
#define d_type d_ino
#ifndef DT_UNKNOWN
#define DT_UNKNOWN 0
#define DT_DIR 4
#define DT_REG 8
#endif

#endif /* _WIN32 */
#endif
