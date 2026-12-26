/* What direct.cpp's functions call: the helpers of recomp_types.h as clang compiles them, once. */
#define RECOMP_GENERATED_CODE
#include "recomp_types.h"
#include <math.h>
#include <string.h>
#undef eax
#define W __attribute__((always_inline, visibility("hidden")))
#define K __attribute__((used))
__attribute__((visibility("hidden"))) void w_tmpl(void) { g_backedges = 0; }
__attribute__((visibility("hidden"), minsize)) void w_tmpl_min(void) { g_backedges = 0; }
static W void w_trace(uint32_t _va) { RECOMP_ICALL_TRACE(_va); }
static W int w_backedge(void) { return ++g_backedges >= RECOMP_YIELD_EVERY && recomp_yield_hook; }
static W void w_yield(void) { g_backedges = 0; recomp_yield_hook(); }
static __attribute__((noinline, cold)) void w_icall_miss(uint32_t _va) { if (!(recomp_eh_jump_hook && recomp_eh_jump_hook(_va))) fprintf(stderr, "ICALL: unresolved VA 0x%08X from 0x%08X\n", _va, g_cur_func); }
static __attribute__((noinline, cold)) void w_itail_miss_n(uint32_t _va) { if (!(recomp_eh_jump_hook && recomp_eh_jump_hook(_va))) recomp_itail_miss(_va); }
static __attribute__((noinline, cold)) void w_itail_miss(uint32_t _va) { if (_va != RECOMP_RETADDR) w_itail_miss_n(_va); }
/* the lean form: everything is in g_rf already */
static uint32_t w_va;
static __attribute__((noinline)) void w_icall(uint32_t _va) {
    w_trace(_va); recomp_func_t f = recomp_resolve(_va);
    if (__builtin_expect(f != 0, 1)) { g_rf.r_esp -= 4; MEM32(g_rf.r_esp) = RECOMP_RETADDR; f(); return; }
    w_icall_miss(_va); g_rf.r_eax = 0;
}
static __attribute__((noinline)) void w_itail(void) { const uint32_t _va = w_va; w_trace(_va); recomp_func_t f = recomp_resolve(_va); if (__builtin_expect(f != 0, 1)) { __attribute__((musttail)) return f(); } w_itail_miss(_va); }
static __attribute__((noinline)) void w_itail_n(void) { const uint32_t _va = w_va; w_trace(_va); recomp_func_t f = recomp_resolve(_va); if (__builtin_expect(f != 0, 1)) { __attribute__((musttail)) return f(); } w_itail_miss_n(_va); }
#define M1(n) static W double w_##n(double x) { return n(x); }
#define M2(n) static W double w_##n(double x, double y) { return n(x, y); }
M1(fabs) M1(sqrt) M1(sin) M1(cos) M1(tan) M1(log) M2(atan2) M2(pow) M2(fmod)
static W int w_isinf(double x) { return isinf(x); }
static W int w_isnan(double x) { return isnan(x); }
static W int w_signbit(double x) { return signbit(x); }
static W void w_memset32(void *d, uint32_t v, uint32_t n) { MEMSET32(d, v, n); }
static W void w_memset16(void *d, uint16_t v, uint32_t n) { MEMSET16(d, v, n); }
static W int w_has_trap(void) { return recomp_trap_hook != 0; }
static W void w_trap(uint32_t c, uint32_t va) { recomp_trap_hook(c, va); }
typedef struct { uint32_t at, base; const void *t; } share_pass_t;
extern __attribute__((visibility("hidden"))) share_pass_t g_share;
static W float w_sqrtf(float x) { return sqrtf(x); }
void *const w_keep[] = { w_tmpl, w_tmpl_min, &w_va, w_icall, w_itail, w_itail_n, w_trace, w_backedge, w_yield, w_icall_miss, w_itail_miss, w_itail_miss_n, w_fabs, w_sqrt, w_sin, w_cos, w_tan, w_log, w_atan2, w_pow, w_fmod, w_sqrtf, w_isinf, w_isnan, w_signbit, w_memset32, w_memset16, w_has_trap, w_trap, fp_ld80, fp_st80, &g_gs_base, &g_share, &g_mxcsr, g_mm, &g_seg_cs, &g_seg_ds, &g_seg_es, &g_seg_fs, &g_seg_gs, &g_seg_ss,
    recomp_resolve, recomp_parity8, recomp_cond, recomp_cond_cf, recomp_flags_pack, recomp_flags_adc, recomp_flags_sbb, recomp_eflags, recomp_eflags_setcf, recomp_carry, recomp_rep_movs, fp_push_ring, fp_pop_ring, fp_st0_to_i64, fp_round_cw,
    sse_f32, sse_u32, sse_f64, sse_u64, sse_cvt_i32, sse_minf, sse_maxf, sse_mind, sse_maxd, sse_cmp_pred, &g_rf, &g_fpu_cw, &g_fs_base, g_xmm, &g_stp, &g_sti64p };
