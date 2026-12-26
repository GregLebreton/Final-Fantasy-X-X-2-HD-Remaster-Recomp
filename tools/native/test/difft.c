/* difft <a.so> <b.so> <runs> [function id]: every function of the file, from both builds, on the same made-up registers and memory:
 * (LIVE=1: of the float stack only what is on it, not the freed slots above)
 * the registers, flags, float stack, SSE, memory, and every call with what it handed over must come out the same. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <unistd.h>
#include "side.h"
#define BASE 0x4000000000ull
#define MAXP 1024
#define ARENA 0x20000000u
static side_t *S; static uint64_t seed, trace; static uint32_t calls, pages[MAXP]; static int np; static volatile int in; static sigjmp_buf jb;
static uint32_t log_[2][64]; static int side_i;
static uint64_t mix(uint64_t x) { x ^= x >> 32; x *= 0xd6e8feb86659fd93ull; x ^= x >> 32; x *= 0xd6e8feb86659fd93ull; return x ^ x >> 32; }
static uint32_t value1(uint64_t r) {                          /* numbers a game has: small ones, addresses, floats, anything */
    const uint32_t v = (uint32_t)(r >> 32);
    switch (r & 15) { case 0: case 1: return 0; case 2: case 3: return v & 7; case 4: return v & 255; case 5: return -(v & 15); case 6: return 0x80000000u >> (v & 31); case 7: { float f = (float)((int)(v & 0xFFFF) - 32768) / 64; memcpy(&r, &f, 4); return (uint32_t)r; } case 8: return v; default: return ARENA + (v & 0xFFFFC); }
}
static int nonan, live, cut, aligned;                                   /* NONAN=1: no made-up word is a NaN as a float or as a double's upper half */
static int big;                                                 /* BIG=1: half of all words are floats close to the largest there is; BIG=2: some of them infinite or 1 */
static uint32_t value(uint64_t r) { uint32_t v = value1(r); if (big && r >> 8 & 1) { v = (uint32_t)(r >> 32); if (big > 1 && !(r >> 9 & 3)) return (v & 0x80000000u) | (r >> 11 & 1 ? 0x7F800000u : 0x3F800000u); return (v & 0x80000000u) | 0x7E800000u + (v & 0x00FFFFFCu); } if (aligned) v &= ~3u; return nonan && (v & 0x7F800000) == 0x7F800000 ? v ^ 0x00800000 : v; }
static void fill(uint32_t *d, uint32_t page) { uint64_t r = mix(seed ^ page * 0x9E3779B97F4A7C15ull); for (int i = 0; i < 1024; i++) d[i] = value(r = r * 6364136223846793005ull + 1442695040888963407ull); }
static uint32_t first[8]; static double farg[4]; static int nanok, only_nan, nansame;                                             /* NANSAME=1: any float NaN equals any other (its sign and payload are nobody's promise) */
static uint64_t one(uint64_t q) { if (nansame) { if ((q & 0x7F800000u) == 0x7F800000u && q & 0x7FFFFFu) q = (q & ~0xFFFFFFFFull) | 0x7FC00000u; const uint32_t u = q >> 32; if ((u & 0x7F800000u) == 0x7F800000u && u & 0x7FFFFFu) q = (uint32_t)q | 0x7FC00000ull << 32; } return q; }
static uint64_t hash(const void *p, int n, uint64_t h) { const uint64_t *q = p; for (int i = 0; i < n / 8; i++) h = (h ^ one(q[i])) * 0x9E3779B97F4A7C15ull, h ^= h >> 29; return h; }
static void fault(int s, siginfo_t *i, void *c) {
    const uint64_t a = (uint64_t)i->si_addr - BASE;
    if (!in) { if (s == SIGPROF) return; puts("fault in the tester"); fflush(stdout); _exit(3); }
    if (s == SIGPROF) siglongjmp(jb, 5);
    if (s != SIGSEGV || a >> 32 || np >= MAXP) siglongjmp(jb, 1);
    const uint32_t pg = (uint32_t)(a >> 12); for (int k = np; k-- > 0;) if (pages[k] == pg) siglongjmp(jb, 1);
    void *p = (void *)(BASE + ((uint64_t)pg << 12)); mprotect(p, 4096, PROT_READ | PROT_WRITE); pages[np++] = pg; fill(p, pg);
}
static void note(uint32_t v) { trace = mix(trace ^ v); if (calls < 64) log_[side_i][calls] = v; if (++calls > 400) siglongjmp(jb, 4); }
static uint64_t cpu(void) { uint64_t h = hash(S->rf, 48, 1); h = hash(S->xmm, 128, h); h = hash(S->mm, 64, h); if (cut && live) return h; const long t = *S->stp - S->st; h = mix(h ^ t); if (t < 8 || t > 4080 || *S->stip - S->sti != t) return h; const int up = live ? 0 : 8; h = hash(*S->stp - up, 128, h); h = hash(*S->stip - up, 128, h); return mix(h ^ *S->cw ^ (uint64_t)*S->mxcsr << 16 ^ (*S->stip - S->sti)); }
static void call(uint32_t id) {
    trace = mix(trace ^ cpu()); note(id); uint64_t r = mix(trace ^ seed);
    S->rf[0] = value(r = mix(r + 1)), S->rf[1] = value(r = mix(r + 1)), S->rf[2] = value(r = mix(r + 1)); S->rf[4] += 4; S->rf[8] = r & 3, S->rf[9] = value(r = mix(r + 1)), S->rf[10] = value(r = mix(r + 1)), S->rf[11] = r & 1;
}
static void stop(int k) { siglongjmp(jb, k); }
static int look(uint32_t va, int k) { if (!k) note(va); return getenv("FOUND") != 0 || (mix(va + k) & 3); }
typedef struct { uint64_t cpu, mem, trace; uint32_t rf[13], calls; int how, np; } out_t;
static void limit(int ms) { struct itimerval t = {{0, 0}, {ms / 1000, ms % 1000 * 1000}}; setitimer(ITIMER_PROF, &t, 0); }
static void run(int which, side_t *s, void (*f)(void), out_t *o) {
    S = s, side_i = which, np = 0, calls = 0, trace = 5; uint64_t r = mix(seed + 77);
    for (int i = 0; i < 8; i++) s->rf[i] = value(r = mix(r + 1)); s->rf[4] = ARENA + 0x80000; s->rf[7] = (r >> 40 & 1) ? s->rf[4] + 64 : s->rf[7];
    s->rf[8] = (r >> 20) % 3, s->rf[9] = value(r = mix(r + 1)), s->rf[10] = value(r = mix(r + 1)), s->rf[11] = r & 1, s->rf[12] = 0;
    *s->stp = s->st + 2048, *s->stip = s->sti + 2048; for (int i = 1024; i < 3072; i++) s->st[i] = (double)(i * 7 % 113) - 40, s->sti[i] = i * 7 % 113 - 40;   /* 400 calls that hand back no float pop deep: nothing may be left of an earlier run */
    for (int i = 0; i < 40; i++) { r = mix(r + 1); double d = i % 5 == 4 ? (double)(int)(r >> 32) * 1e6 : (double)((int)(r >> 40 & 0xFFFF) - 32768) / 256; s->st[2028 + i] = d, s->sti[2028 + i] = (int64_t)d; }
    for (int i = 0; i < 32; i++) s->xmm[i] = value(r = mix(r + 1)); for (int i = 0; i < 8; i++) s->mm[i] = r = mix(r + 1);
    *s->cw = 0x027F | (r & 3) << 10, *s->mxcsr = 0x1F80, *s->fs = ARENA + 0x1000, *s->gs = ARENA + 0x2000, *s->back = 0x10000 - 300;
    if (getenv("SHOW") && !which) { memcpy(first, s->rf, 32); memcpy(farg, s->st + 2048, 32); }
    const int k = sigsetjmp(jb, 1); if (!k) { in = 1; limit(60); f(); } in = 0, limit(0); o->how = k, o->calls = calls, o->trace = trace, o->np = np; memcpy(o->rf, s->rf, 52); cut = k == 2; o->cpu = cpu(); cut = 0; o->mem = 0;
    static uint32_t was[1024]; for (int i = 0; i < np; i++) { uint8_t *p = (uint8_t *)(BASE + ((uint64_t)pages[i] << 12)); fill(was, pages[i]); if (memcmp(was, p, 4096)) o->mem += mix(hash(p, 4096, pages[i])); }
    if (nanok) {                                             /* NANOK=1: is every byte that differs part of a float that is a NaN in both? */
        static uint8_t kept[MAXP][4096]; static uint32_t kp[MAXP]; static int kn;
        if (!which) { kn = np; for (int i = 0; i < np; i++) kp[i] = pages[i], memcpy(kept[i], (void *)(BASE + ((uint64_t)pages[i] << 12)), 4096); }
        else { only_nan = kn == np; for (int i = 0; i < np && only_nan; i++) { int k = 0; while (k < kn && kp[k] != pages[i]) k++; if (k == kn) { only_nan = 0; break; }
            const uint8_t *q = (uint8_t *)(BASE + ((uint64_t)pages[i] << 12)), *a = kept[k];
            for (int b = 0; b < 4096; b++) if (a[b] != q[b]) { int hit = 0; for (int w = b - 3; w <= b && !hit; w++) { uint32_t x, y; if (w < 0 || w > 4092) continue; memcpy(&x, a + w, 4), memcpy(&y, q + w, 4); hit = (x & 0x7FFFFFFF) > 0x7F800000 && (y & 0x7FFFFFFF) > 0x7F800000; } if (!hit) { only_nan = 0; if (getenv("SHOW")) { printf("  ecx %X edx %X esp %X at %08X:", first[1], first[2], first[4], pages[i] << 12 | b); { uint32_t pg = first[4] >> 12; static uint32_t t[1024]; fill(t, pg); printf(" args %X %X %X %X\n   ", t[1], t[2], t[3], t[4]); } for (int w = b < 6 ? 0 : b - 6; w < b + 7 && w < 4096; w++) printf(" %02X/%02X", a[w], q[w]); puts(""); } break; } } } }
    }
    for (int i = 0; i < np; i++) { void *p = (void *)(BASE + ((uint64_t)pages[i] << 12)); mmap(p, 4096, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0); }
}
int main(int c, char **v) { big = getenv("BIG") ? atoi(getenv("BIG")) : 0, aligned = getenv("ALIGNED") != 0, nanok = getenv("NANOK") != 0, nansame = getenv("NANSAME") != 0, nonan = getenv("NONAN") != 0, live = getenv("LIVE") != 0;
    static char ss[1 << 16]; stack_t st = {ss, 0, sizeof ss}; sigaltstack(&st, 0); struct sigaction sa = {0}; sa.sa_sigaction = fault, sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER; int sg[] = {SIGSEGV, SIGBUS, SIGILL, SIGTRAP, SIGFPE, SIGPROF}; for (int i = 0; i < 6; i++) sigaction(sg[i], &sa, 0);
    if (mmap((void *)BASE, 1ull << 32, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0) == MAP_FAILED) return puts("no memory"), 2;
    uint64_t fpcr; __asm__("mrs %0, fpcr" : "=r"(fpcr)); fpcr |= 1 << 25; __asm__("msr fpcr, %0" : : "r"(fpcr));   /* which of two NaNs comes out is not fixed in C */
    host_t h = {call, note, stop, look}; side_t s[2]; for (int i = 0; i < 2; i++) { void *d = dlopen(v[1 + i], RTLD_NOW | RTLD_LOCAL); if (!d) return printf("%s\n", dlerror()), 2; ((void (*)(host_t *, side_t *))dlsym(d, "side"))(&h, &s[i]); }
    const int runs = atoi(v[3]); const uint32_t only = c > 4 ? strtoul(v[4], 0, 16) : 0; uint32_t bad = 0, missing = 0, n = 0; unsigned long tot = 0, whole = 0, how[6] = {0}, ncalls = 0, same_wild = 0, slow = 0, wild = 0, nans = 0;
    if (s[0].count != s[1].count) printf("different number of functions: %u %u\n", s[0].count, s[1].count);
    for (uint32_t i = 0, j = 0; i < s[0].count; i++) {       /* both tables are in order */
        const uint32_t id = s[0].table[i].id; while (j < s[1].count && s[1].table[j].id < id) j++;
        if (j == s[1].count || s[1].table[j].id != id) { missing++; continue; } if (only && id != only) continue; n++; int fin = 0;
        for (int k = 0; k < runs; k++) {
            out_t a, b; seed = mix(id * 1000003ull + k); run(0, &s[0], s[0].table[i].f, &a), run(1, &s[1], s[1].table[j].f, &b); tot++, ncalls += a.calls, how[a.how]++;
            const int same = a.how == b.how && a.trace == b.trace && a.calls == b.calls && (a.how == 4 || (a.cpu == b.cpu && a.mem == b.mem));   /* 4: cut off inside a lookup, where one form has handed its registers over already */ if (!a.how) fin = 1;
            if (a.how == 5 || b.how == 5) { slow++; printf("slow %08X run %d %d/%d calls %u/%u\n", id, k, a.how, b.how, a.calls, b.calls); fflush(stdout); break; }
            if (a.how == 1 && b.how == 1) { wild++, same_wild += same; continue; }                  /* ran off with made-up numbers: no order is promised at that point */
            if (!same && nanok && only_nan && a.how == b.how && a.trace == b.trace && a.calls == b.calls && a.cpu == b.cpu) { nans++; continue; }
            if (!same) { if (bad++ < 40 || only) { printf("DIFF %08X run %d: end %d/%d calls %u/%u%s%s%s", id, k, a.how, b.how, a.calls, b.calls, a.trace != b.trace ? " calls differ" : "", a.cpu != b.cpu ? " cpu" : "", a.mem != b.mem ? " memory" : "");
                static const char *N[] = {"eax", "ecx", "edx", "ebx", "esp", "esi", "edi", "ebp", "fk", "fa", "fb", "cf", "cur"}; for (int q = 0; q < 13; q++) if (a.rf[q] != b.rf[q]) printf(" %s %X/%X", N[q], a.rf[q], b.rf[q]); puts(""); } break; }
        }
        whole += fin;
    }
    printf("%u functions, %lu runs, %u differ, %u missing; %lu functions ran to their end; ends: %lu normal %lu wild (%lu of %lu the same) %lu loop %lu many calls %lu too long; %lu calls\n", n, tot, bad, missing, whole, how[0], how[1], same_wild, wild, how[2], how[4], slow, ncalls);
    if (nanok) printf("(%lu runs differ only in the bits of NaNs)\n", nans);
    return bad || missing;
}
