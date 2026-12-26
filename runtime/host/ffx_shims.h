/* ffx_shims.h - helpers shared by the host's own shims. */
#ifndef FFX_SHIMS_H
#define FFX_SHIMS_H
#include <stdint.h>
#include "win32hle.h"
recomp_func_t ffx_find_shim(const char *name);                          /* win32hle's (or ours) by name */
uint32_t ffx_call_shim(recomp_func_t fn, int n, const uint32_t *args);  /* run it with a frame of its own */
#endif
