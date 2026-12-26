/* ffx_perf.c - asking Android for the CPU speed the game needs (a no-op elsewhere).
 *
 * The game's threads take turns on one machine lock, so each looks half idle to Android's CPU
 * governor and the cores stay well below full speed: on the Thor the prime core ran between
 * 1.8 and 3.2 GHz, about 2.3 on average, while the game fell to 8 frames a second. A
 * performance hint session (Android 13, the NDK's APerformanceHint) names the game's main and
 * render threads, the work time it wants a frame to have and, each frame, the time it had; a frame
 * over the target is the system's cue to raise the clocks, one under it to lower them.
 * The time reported is the work: how long the game's threads held the machine lock between them
 * (hle_held_ns). The time from one Present to the next, reported at first, has the wait for the
 * next frame in it: at the game's steady 30 a second it is always the 33.3 ms target and says
 * nothing about the work. On the Thor the change made no difference to clocks or heat (2026-12-22,
 * docs/performance.md). The target is 25 ms of a 33.3 ms frame, which leaves room for a heavier one.
 * Every 300 frames the log gets the work a frame had. FFX_PERFHINT=frame reports the old way.
 * Loaded with dlsym, as the app also runs on Android 11 and 12, which have no such session.
 * FFX_PERFHINT=0 turns it off.
 *
 * All the game's threads are also kept off the slowest cores (the Thor: CPUs 0-2, 2.0 GHz, against
 * 2.8 and 3.2). They take turns on one lock, so one on a slow core holds up all the others: with
 * only the main and render threads kept off, the game's worker threads and FMOD's ran on CPUs 0-2
 * and one field scene ran at 23 frames a second; with those on the fast cores too, 30 (2026-12-22,
 * tried both ways twice, the prime core held at 1.8 GHz by heat). A new thread starts on its
 * creator's cores, so this is set on the game's first thread before any guest code runs.
 * Android puts an app's threads there whenever it is not the app in front, and on
 * the Thor a touch on the bottom screen (the battle panel) or its dual-screen assistant makes that
 * screen's app the one in front: the game fell to 7 frames a second, its threads on CPUs 0-2.
 * FFX_PIN=0 leaves them to the scheduler.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef __ANDROID__
#include <dlfcn.h>
#include <sched.h>
#include <unistd.h>

typedef void *(*get_manager_fn)(void);
typedef void *(*create_session_fn)(void *manager, const int32_t *tids, size_t n, int64_t target_ns);
typedef int (*report_fn)(void *session, int64_t actual_ns);

static int32_t g_game_tid;
static void *g_session;
static report_fn g_report;
static int64_t g_last_ns, g_last_held;
static int g_whole_frame;               /* FFX_PERFHINT=frame */
#define WORK_TARGET_NS 25000000
uint64_t hle_held_ns(void);             /* pcrecomp's host_lite.c */

static int64_t now_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec; }

/* The cores faster than the slowest cluster, by each core's top clock; 0 if all are alike. */
static int fast_cores(cpu_set_t *set) {
    long top[64];
    long lo = 0, hi = 0;
    int n = 0;
    for (; n < 64; n++) {
        char path[96];
        snprintf(path, sizeof path, "/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq", n);
        FILE *f = fopen(path, "r");
        if (!f) break;
        if (fscanf(f, "%ld", &top[n]) != 1) top[n] = 0;
        fclose(f);
        if (top[n] && (!lo || top[n] < lo)) lo = top[n];
        if (top[n] > hi) hi = top[n];
    }
    if (!lo || hi == lo) return 0;
    CPU_ZERO(set);
    int k = 0;
    for (int i = 0; i < n; i++) if (top[i] > lo) { CPU_SET(i, set); k++; }
    return k;
}

static void pin(const int32_t *tids, size_t n) {
    const char *off = getenv("FFX_PIN");
    if (off && *off == '0') return;
    cpu_set_t set;
    int k = fast_cores(&set);
    if (!k) return;
    int ok = 0;
    for (size_t i = 0; i < n; i++) ok += sched_setaffinity(tids[i], sizeof set, &set) == 0;
    fprintf(stderr, "[perf] the game's threads %s the %d fast cores\n", ok == (int)n ? "keep to" : "could not be kept to", k);
}

/* On the game's first thread, before it runs any guest code: every thread it starts, and every
   one those start, inherits its cores. */
void ffx_perf_game_thread(void) {
    g_game_tid = (int32_t)gettid();
    pin(&g_game_tid, 1);
}

static void start(void) {
    const char *off = getenv("FFX_PERFHINT");
    if (off && *off == '0') return;
    g_whole_frame = off && !strcmp(off, "frame");
    void *lib = dlopen("libandroid.so", RTLD_NOW);
    if (!lib) return;
    get_manager_fn get = (get_manager_fn)dlsym(lib, "APerformanceHint_getManager");
    create_session_fn create = (create_session_fn)dlsym(lib, "APerformanceHint_createSession");
    g_report = (report_fn)dlsym(lib, "APerformanceHint_reportActualWorkDuration");
    if (!get || !create || !g_report) { fprintf(stderr, "[perf] no performance hints on this Android\n"); return; }
    void *m = get();
    int32_t tids[2] = { (int32_t)gettid(), g_game_tid };
    size_t n = g_game_tid && g_game_tid != tids[0] ? 2 : 1;
    g_session = m ? create(m, tids, n, g_whole_frame ? 33333333 : WORK_TARGET_NS) : NULL;
    fprintf(stderr, "[perf] performance hint session %s (%zu threads, %s)\n", g_session ? "on" : "refused", n,
            g_whole_frame ? "33.3 ms from frame to frame" : "25 ms of work a frame");
}

/* Each frame, from Present: the time since the last one. */
void ffx_perf_frame(void) {
    static int tried;
    if (!tried) tried = 1, start();
    int64_t t = now_ns(), held = (int64_t)hle_held_ns();
    if (g_last_ns) {
        static int64_t sum_work, sum_all, most;
        static int n;
        int64_t work = held - g_last_held, all = t - g_last_ns;
        if (work < 1) work = 1;
        if (g_session) g_report(g_session, g_whole_frame ? all : work);
        sum_work += work, sum_all += all;
        if (work > most) most = work;
        if (++n == 300) {
            fprintf(stderr, "[perf] work %.1f ms of each %.1f ms frame, at most %.1f\n", sum_work / 3e8, sum_all / 3e8, most / 1e6);
            n = 0, sum_work = sum_all = most = 0;
        }
    }
    g_last_ns = t, g_last_held = held;
}
#else
void ffx_perf_game_thread(void) {}
void ffx_perf_frame(void) {}
#endif

/* FFX_SAMPLE=1: a host thread reads g_cur_func (the lifted function last entered, recomp_types.h
 * RECOMP_ENTER) every millisecond and, every 10 s, prints the twelve it saw most: which guest code
 * the game spends its time in, on a host with no profiler (the Windows test host). */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "recomp_types.h"   /* g_cur_func */
#define SAMPLE_SLOTS 8192
static struct { uint32_t va, n; } g_samp[SAMPLE_SLOTS];
static void *sample_thread(void *arg) {
    (void)arg;
    struct timespec d = { 0, 1000000 };
    for (int tick = 1;; tick++) {
        nanosleep(&d, NULL);
        uint32_t va = g_cur_func, h = (va * 2654435761u) >> 19;
        for (uint32_t k = 0; k < SAMPLE_SLOTS; k++) {
            uint32_t i = (h + k) & (SAMPLE_SLOTS - 1);
            if (g_samp[i].va == va) { g_samp[i].n++; break; }
            if (!g_samp[i].va) { g_samp[i].va = va, g_samp[i].n = 1; break; }
        }
        if (tick % 10000) continue;
        fprintf(stderr, "[sample] top of %d ms:", 10000);
        for (int r = 0; r < 12; r++) {
            int best = -1;
            for (int i = 0; i < SAMPLE_SLOTS; i++) if (g_samp[i].n && (best < 0 || g_samp[i].n > g_samp[best].n)) best = i;
            if (best < 0) break;
            fprintf(stderr, " %08X:%u", g_samp[best].va, g_samp[best].n);
            g_samp[best].n = 0;
        }
        fprintf(stderr, "\n");
        memset(g_samp, 0, sizeof g_samp);
    }
    return NULL;
}
void ffx_sample_start(void) {
    if (!getenv("FFX_SAMPLE")) return;
    pthread_t t;
    pthread_create(&t, NULL, sample_thread, NULL);
}
