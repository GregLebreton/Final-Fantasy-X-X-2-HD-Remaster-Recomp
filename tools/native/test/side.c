/* One side of difft: a compiled file's functions, with the game's globals, and stand-ins for everything they call. */
#define RECOMP_HOSTDATA
#include "recomp_types.h"
#include "side.h"
recomp_reg_file_t g_rf; uint16_t g_fpu_cw, g_seg_cs, g_seg_ds, g_seg_es, g_seg_fs, g_seg_gs, g_seg_ss; ptrdiff_t g_mem_base = 0x4000000000ll; uint32_t g_fs_base, g_gs_base; uint64_t g_mm[8]; xmm_t g_xmm[8]; uint32_t g_mxcsr;
double g_stbuf[X87_RING], *g_stp; int64_t g_sti64buf[X87_RING], *g_sti64p; uint32_t g_icall_trace[ICALL_TRACE_SIZE], g_icall_from[ICALL_TRACE_SIZE], g_icall_trace_idx, g_icall_count;
__attribute__((visibility("hidden"))) struct { uint32_t at, base; const void *t; } g_share;
static host_t *H;
void recomp_x87_recentre(void) { H->stop(3); }
void w_stub(uint32_t id) { H->call(id); }                    /* a call to something outside the file */
void recomp_syscall(int vector) { H->call(0xE0000000u | (uint32_t)vector); }
static void any(void) { H->call(1); }
static recomp_func_t look(uint32_t va, int k) { return H->look(va, k) ? any : 0; }
recomp_func_t recomp_lookup(uint32_t va) { return look(va, 0); }
recomp_func_t recomp_lookup_manual(uint32_t va) { return look(va, 1); }
recomp_func_t recomp_lookup_import(uint32_t va) { return look(va, 2); }
static int jump(uint32_t va) { H->note(va ^ 0x11111111); return va & 16; }
static void trap(uint32_t c, uint32_t va) { H->note(c * 31 + va); }
static void yield(void) { H->stop(2); }
extern const side_fn t_table[]; extern const uint32_t t_count;
__attribute__((visibility("default"))) void side(host_t *h, side_t *s) {
    H = h; recomp_eh_jump_hook = jump, recomp_trap_hook = trap, recomp_yield_hook = yield;
    s->table = t_table, s->count = t_count; s->rf = (uint32_t *)&g_rf, s->st = g_stbuf, s->sti = g_sti64buf, s->stp = &g_stp, s->stip = &g_sti64p, s->xmm = (uint32_t *)g_xmm, s->mm = g_mm, s->mxcsr = &g_mxcsr, s->cw = &g_fpu_cw;
    s->fs = &g_fs_base, s->gs = &g_gs_base, s->back = &g_backedges; g_seg_cs = 0x1B, g_seg_ds = g_seg_es = g_seg_ss = 0x23, g_seg_fs = 0x3B;
}
/* the clock stands still, and nothing is printed: a time limit may end a run inside it */
__attribute__((visibility("hidden"))) int clock_gettime(clockid_t c, struct timespec *t) { t->tv_sec = 1000, t->tv_nsec = 5; return 0; }
__attribute__((visibility("hidden"))) int fprintf(FILE *f, const char *s, ...) { return 0; }
