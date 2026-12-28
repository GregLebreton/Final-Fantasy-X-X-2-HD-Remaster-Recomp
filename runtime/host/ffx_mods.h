/* ffx_mods.h - the game's archive with the files of data/mods in it (ffx_mods.c). */
#ifndef FFX_MODS_H
#define FFX_MODS_H
#include <stdint.h>
typedef struct ffx_mods ffx_mods;
ffx_mods *ffx_mods_open(int fd, const char *archive, const char *dirs);   /* Mods.tell's lines; NULL: no mods for it */
extern int (*ffx_mods_open_doc)(const char *uri);          /* opens a file that has no path (ffx_files.c) */
void ffx_mods_close(ffx_mods *m);
uint64_t ffx_mods_size(const ffx_mods *m);
int ffx_mods_files(const ffx_mods *m);
int64_t ffx_mods_span(const ffx_mods *m, uint64_t at);
int64_t ffx_mods_read(ffx_mods *m, uint64_t at, void *buf, uint64_t n);
#endif
