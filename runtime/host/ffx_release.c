/* ffx_release.c - is the exe in the game folder the one this library was converted from?
 * The converted code and every address in addr/ belong to one code revision. With another version's
 * exe the game would run on the wrong data, so it is refused before anything of it is loaded. */
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "ffx_addr.h"

typedef struct { const char *exe, *revision, *name, *sha256; } ffx_release;
#include "ffx_releases.h"   /* static const ffx_release k_releases[] (tools/release.py tables) */

const char *ffx_game_exe(void);   /* ffx_main.c */
int ffx_is_ffx(void) { return !strcasecmp(ffx_game_exe(), "FFX.exe"); }
int ffx_is_ffx2(void) { return !strcasecmp(ffx_game_exe(), "FFX-2.exe"); }

int ffx_release_check(const char *path, const char *exe) {
    char hex[65];
    if (!ffx_sha256_file(path, hex)) { fprintf(stderr, "[release] cannot read %s\n", path); return 0; }
    for (size_t i = 0; i < sizeof k_releases / sizeof k_releases[0]; i++) {
        const ffx_release *r = &k_releases[i];
        if (strcmp(r->sha256, hex) || strcasecmp(r->exe, exe)) continue;
        if (!strcmp(r->revision, FFX_REVISION)) {
            fprintf(stderr, "[release] %s: %s, code revision %s\n", exe, r->name, r->revision);
            return 1;
        }
        fprintf(stderr, "[release] %s is %s, code revision %s: this build is made from revision %s\n", exe, r->name, r->revision, FFX_REVISION);
        return 0;
    }
    fprintf(stderr, "[release] %s is changed, incomplete or of an unsupported version (sha256 %s). Supported:\n", exe, hex);
    for (size_t i = 0; i < sizeof k_releases / sizeof k_releases[0]; i++)
        if (!strcasecmp(k_releases[i].exe, exe) && !strcmp(k_releases[i].revision, FFX_REVISION))
            fprintf(stderr, "[release]   %s\n", k_releases[i].name);
    return 0;
}
