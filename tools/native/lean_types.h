#ifndef W_H
#define W_H
#include "../recomp32/recomp_types.h"
/* a call or jump to a function that provably never reads the flags it is entered with (tools/native/flags.cpp) */
#define RECOMP_CALL_N(func) do { uint32_t _caller = g_cur_func; PUSH32(esp, RECOMP_RETADDR);  RECOMP_REGS_OUT(); func(); RECOMP_REGS_IN(); g_cur_func = _caller; } while (0)
#define RECOMP_ITAIL_N(target_va) do { uint32_t _va = (uint32_t)(target_va); RECOMP_ICALL_TRACE(_va); recomp_func_t _fn = RECOMP_RESOLVE_SITE(_va); \
    if (_fn) {  RECOMP_REGS_OUT(); RECOMP_TAIL_CALL(_fn); } else if (!RECOMP_EH_MISS(_va)) recomp_itail_miss(_va); } while (0)
/* registers handed over by need (tools/native/regs.cpp): m: 1 eax 2 ecx 4 edx 8 ebx 16 esi 32 edi 64 ebp */
#define RECOMP_OUT_M(m) (g_esp = l_esp, ((m) & 1 ? (void)(g_eax = l_eax) : (void)0), ((m) & 2 ? (void)(g_ecx = l_ecx) : (void)0), ((m) & 4 ? (void)(g_edx = l_edx) : (void)0), ((m) & 8 ? (void)(g_ebx = l_ebx) : (void)0), ((m) & 16 ? (void)(g_esi = l_esi) : (void)0), ((m) & 32 ? (void)(g_edi = l_edi) : (void)0), ((m) & 64 ? (void)(g_ebp = l_ebp) : (void)0))
#define RECOMP_IN_M(m) (l_esp = g_esp, ((m) & 1 ? (void)(l_eax = g_eax) : (void)0), ((m) & 2 ? (void)(l_ecx = g_ecx) : (void)0), ((m) & 4 ? (void)(l_edx = g_edx) : (void)0), ((m) & 8 ? (void)(l_ebx = g_ebx) : (void)0), ((m) & 16 ? (void)(l_esi = g_esi) : (void)0), ((m) & 32 ? (void)(l_edi = g_edi) : (void)0), ((m) & 64 ? (void)(l_ebp = g_ebp) : (void)0))
#define RECOMP_REGS_RET(m) (RECOMP_X87_FLUSH(), RECOMP_OUT_M(m))
#define RECOMP_CALL_M(func, o, i) do { uint32_t _caller = g_cur_func; PUSH32(esp, RECOMP_RETADDR); RECOMP_X87_FLUSH(); RECOMP_OUT_M(o); func(); RECOMP_IN_M(i); g_cur_func = _caller; } while (0)
#define RECOMP_ITAIL_M(target_va, o) do { uint32_t _va = (uint32_t)(target_va); RECOMP_ICALL_TRACE(_va); recomp_func_t _fn = RECOMP_RESOLVE_SITE(_va); \
    if (_fn) { RECOMP_X87_FLUSH(); RECOMP_OUT_M(o); RECOMP_TAIL_CALL(_fn); } else if (!RECOMP_EH_MISS(_va)) recomp_itail_miss(_va); } while (0)
#define RECOMP_CALL_MF(func, o, i) do { uint32_t _caller = g_cur_func; PUSH32(esp, RECOMP_RETADDR); RECOMP_FLAGS_OUT(); RECOMP_X87_FLUSH(); RECOMP_OUT_M(o); func(); RECOMP_IN_M(i); g_cur_func = _caller; } while (0)
#define RECOMP_ITAIL_MF(target_va, o) do { uint32_t _va = (uint32_t)(target_va); RECOMP_ICALL_TRACE(_va); recomp_func_t _fn = RECOMP_RESOLVE_SITE(_va); \
    if (_fn) { RECOMP_FLAGS_OUT(); RECOMP_X87_FLUSH(); RECOMP_OUT_M(o); RECOMP_TAIL_CALL(_fn); } else if (!RECOMP_EH_MISS(_va)) recomp_itail_miss(_va); } while (0)
#endif
