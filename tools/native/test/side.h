#pragma once
#include <stdint.h>
typedef struct { void (*f)(void); uint32_t id, pad; } side_fn;
typedef struct { void (*call)(uint32_t), (*note)(uint32_t), (*stop)(int); int (*look)(uint32_t, int); } host_t;
typedef struct { const side_fn *table; uint32_t count, *rf; double *st; int64_t *sti; double **stp; int64_t **stip; uint32_t *xmm; uint64_t *mm; uint32_t *mxcsr; uint16_t *cw; uint32_t *fs, *gs, *back; } side_t;
