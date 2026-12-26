/* dxbc_test.c - translate a folder of DXBC shaders (FFX_SHADER_DUMP's .dxbc files) to SPIR-V.
 *
 *   dxbc_test <in dir> <out dir>      writes <name>.spv for each shader that translates and
 *                                      prints the ones that do not, with the reason
 *
 * tools/dxbc_check.sh builds it, runs it and passes every .spv through spirv-val. The shaders
 * and their translations are game data: they stay under build/, never in the repository. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dxbc.h"

int ffx_msaa_max(void) { return 1; }      /* as in the app (d3d11_resource.c) */

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: dxbc_test <in dir> <out dir>\n"); return 2; }
    DIR *d = opendir(argv[1]);
    if (!d) { perror(argv[1]); return 2; }
    struct dirent *e;
    int ok = 0, bad = 0;
    while ((e = readdir(d))) {
        size_t n = strlen(e->d_name);
        if (n < 6 || strcmp(e->d_name + n - 5, ".dxbc")) continue;
        char path[2048];
        snprintf(path, sizeof path, "%s/%s", argv[1], e->d_name);
        FILE *f = fopen(path, "rb");
        if (!f) continue;
        fseek(f, 0, SEEK_END);
        long len = ftell(f);
        fseek(f, 0, SEEK_SET);
        uint8_t *buf = (uint8_t *)malloc((size_t)len);
        fread(buf, 1, (size_t)len, f);
        fclose(f);
        ffx_spirv s;
        char err[256];
        if (ffx_dxbc_to_spirv_cut(buf, (uint32_t)len, getenv("DXBC_CUT") ? (float)atof(getenv("DXBC_CUT")) : 0.f, &s, err, sizeof err)) {
            printf("FAIL %s: %s\n", e->d_name, err);
            bad++;
        } else {
            snprintf(path, sizeof path, "%s/%.*s.spv", argv[2], (int)(n - 5), e->d_name);
            f = fopen(path, "wb");
            if (f) { fwrite(s.code, 4, s.nwords, f); fclose(f); }
            ffx_spirv_free(&s);
            ok++;
        }
        free(buf);
    }
    closedir(d);
    printf("%d translated, %d failed, %u semantic locations\n", ok, bad, ffx_dxbc_locations());
    return bad ? 1 : 0;
}
