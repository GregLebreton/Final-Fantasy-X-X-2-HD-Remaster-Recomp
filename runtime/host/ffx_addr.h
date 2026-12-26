/* ffx_addr.h - the addresses of the code revision this library is built from, and which game runs.
 * The build passes FFX_ADDR_HEADER when gen/ is of another revision (tools/release.py). */
#ifndef FFX_ADDR_H
#define FFX_ADDR_H
#ifndef FFX_ADDR_HEADER
#define FFX_ADDR_HEADER "addr/2026-09-10.h"
#endif
#include FFX_ADDR_HEADER

/* The exe in the game folder is one the converted code was made from: its SHA-256 is that of a
 * release of FFX_REVISION (ffx_releases.h, from tools/releases). 0 if it is not, saying why. */
int ffx_release_check(const char *path, const char *exe);
/* FFX.exe is running (not FFX-2 or Will). Its addresses above hold: ffx_release_check passed. */
int ffx_is_ffx(void);
int ffx_is_ffx2(void);
/* ffx_crypt.c */
int ffx_sha256_file(const char *path, char hex[65]);
#endif
