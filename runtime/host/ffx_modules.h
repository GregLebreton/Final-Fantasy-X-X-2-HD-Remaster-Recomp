/* ffx_modules.h - the game's own DLLs, lifted (ffx_modules.c). */
#ifndef FFX_MODULES_H
#define FFX_MODULES_H
#include <stdint.h>
void ffx_modules_register(void);                                  /* before recomp_host_init */
int ffx_modules_boot(const char *game_dir, const char *exe_path);  /* map + bind everything */
uint32_t ffx_modules_run(void);                                   /* DllMains, then the exe's entry */
uint32_t ffx_modules_entry(void);
int ffx_modules_up(void);                              /* the exe is mapped: guest memory may be read */
void ffx_modules_exe(uint32_t *base, uint32_t *span);   /* the exe's mapped image */

/* The magic DLLs (tools/lift_magic.py writes the table, gen/magic_<game>/magic_table.c): each
 * lifted at a base of its own, mapped while the game has it loaded. Weak: a build without
 * them still links, and a battle's LoadLibrary of one then fails as before. */
#include "recomp_types.h"
typedef struct {
    const char *file;                       /* lower case: magic_0123.dll */
    uint32_t base, span;
    const recomp_dispatch_entry_t *table;
    const uint32_t *count;
} ffx_magic_entry;
#endif
