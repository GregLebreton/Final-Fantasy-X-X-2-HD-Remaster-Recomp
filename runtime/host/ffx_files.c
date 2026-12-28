/* ffx_files.c - a game's archive (data/FFX_Data.vbf, data/FFX2_Data.vbf) read from the folder the
 * player picked: an SD card, a USB drive or the internal storage, without a copy in the app.
 *
 * Such a file has no path an app may open; Android's storage access gives an open descriptor
 * (GameActivity.openArchive). Each CreateFile gets one of its own, as each keeps its position.
 * Only with FFX_FOLDER=1 (the app sets it when this game plays from a picked folder); otherwise
 * every call goes to win32hle as before.
 *
 * Reads give the machine up (hle_block_begin), so that a slow card holds up only the thread that
 * reads. A read that fails is not the end of the file: the thread waits, asks for the file again
 * and goes on where it was once the drive is back, and the app shows a message meanwhile.
 *
 * The same calls show the archive with the files of data/mods in it (ffx_mods.c), in the app's own copy too.
 * FFX_FOLDER_LOG=1 writes how the reading goes to the log every 30 seconds. */
#ifdef __ANDROID__
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include "win32hle.h"
#include "ffx_shims.h"
#include "ffx_mods.h"

const char *ffx_dir(void);                                  /* ffx_main.c */
int hle_file_fd(uint32_t h);                               /* kernel32_ext.c */
const char *ffx_game_exe(void);                            /* ffx_main.c */

#include <jni.h>
JNIEnv *SDL_AndroidGetJNIEnv(void);
void *SDL_AndroidGetActivity(void);

/* GameActivity.openArchive(name): a descriptor that is ours to close, or -1 */
static int app_open(const char *name) {
    JNIEnv *e = SDL_AndroidGetJNIEnv();
    jobject act = e ? (jobject)SDL_AndroidGetActivity() : NULL;
    if (!act) return -1;
    jclass c = (*e)->GetObjectClass(e, act);
    jmethodID m = (*e)->GetMethodID(e, c, "openArchive", "(Ljava/lang/String;)I");
    jstring s = m ? (*e)->NewStringUTF(e, name) : NULL;
    int fd = s ? (int)(*e)->CallIntMethod(e, act, m, s) : -1;
    if ((*e)->ExceptionCheck(e)) (*e)->ExceptionClear(e), fd = -1;
    if (s) (*e)->DeleteLocalRef(e, s);
    (*e)->DeleteLocalRef(e, c);
    (*e)->DeleteLocalRef(e, act);
    return fd;
}
/* GameActivity.archiveLost(gone): shows the message, or takes it away */
static void app_lost(int gone) {
    JNIEnv *e = SDL_AndroidGetJNIEnv();
    jobject act = e ? (jobject)SDL_AndroidGetActivity() : NULL;
    if (!act) return;
    jclass c = (*e)->GetObjectClass(e, act);
    jmethodID m = (*e)->GetMethodID(e, c, "archiveLost", "(Z)V");
    if (m) (*e)->CallVoidMethod(e, act, m, gone ? JNI_TRUE : JNI_FALSE);
    if ((*e)->ExceptionCheck(e)) (*e)->ExceptionClear(e);
    (*e)->DeleteLocalRef(e, c);
    (*e)->DeleteLocalRef(e, act);
}

#define MAXH 64
static struct { uint32_t h; char name[24]; } g_open[MAXH];   /* the archive's handles (under the machine lock) */

static int on(void) {
    static int v = -1;
    if (v < 0) { const char *e = getenv("FFX_FOLDER"); v = e && *e == '1'; }
    return v;
}

/* GameActivity.openMod(uri): the same for a mod's file in the picked folder */
static int app_open_mod(const char *uri) {
    JNIEnv *e = SDL_AndroidGetJNIEnv();
    jobject act = e ? (jobject)SDL_AndroidGetActivity() : NULL;
    if (!act) return -1;
    jclass c = (*e)->GetObjectClass(e, act);
    jmethodID m = (*e)->GetMethodID(e, c, "openMod", "(Ljava/lang/String;)I");
    jstring s = m ? (*e)->NewStringUTF(e, uri) : NULL;
    int fd = s ? (int)(*e)->CallIntMethod(e, act, m, s) : -1;
    if ((*e)->ExceptionCheck(e)) (*e)->ExceptionClear(e), fd = -1;
    if (s) (*e)->DeleteLocalRef(e, s);
    (*e)->DeleteLocalRef(e, c);
    (*e)->DeleteLocalRef(e, act);
    return fd;
}
/* GameActivity.modList(): the mods that are on (Mods.tell); "" without any */
static char *app_mods(void) {
    JNIEnv *e = SDL_AndroidGetJNIEnv();
    jobject act = e ? (jobject)SDL_AndroidGetActivity() : NULL;
    char *out = NULL;
    if (!act) return strdup("");
    jclass c = (*e)->GetObjectClass(e, act);
    jmethodID m = (*e)->GetMethodID(e, c, "modList", "()Ljava/lang/String;");
    jstring s = m ? (jstring)(*e)->CallObjectMethod(e, act, m) : NULL;
    if ((*e)->ExceptionCheck(e)) (*e)->ExceptionClear(e), s = NULL, fprintf(stderr, "[mods] the list could not be made\n");
    const char *u = s ? (*e)->GetStringUTFChars(e, s, NULL) : NULL;
    if (u) out = strdup(u), (*e)->ReleaseStringUTFChars(e, s, u);
    if (s) (*e)->DeleteLocalRef(e, s);
    (*e)->DeleteLocalRef(e, c);
    (*e)->DeleteLocalRef(e, act);
    return out ? out : strdup("");
}

/* FFX_MODS=1: files from the mods that are on. One list for each archive, made when it is first opened */
static int mods_on(void) {
    static int v = -1;
    if (v < 0) { const char *e = getenv("FFX_MODS"); v = e && *e == '1'; }
    return v;
}
static struct { char name[24]; ffx_mods *m; int made; } g_mods[2];
static ffx_mods *mods_of(const char *name) {
    for (int i = 0; i < 2; i++) if (g_mods[i].made && !strcmp(g_mods[i].name, name)) return g_mods[i].m;
    return NULL;
}
static char *g_list, *volatile g_rigs;                      /* the mods' lines; the folders with bone files, for ffx_face.c */
const char *ffx_mods_rigs(void) { return g_rigs; }          /* NULL: not known yet */
static void mods_list(void) {
    if (g_list) return;
    char *all = app_mods(), *rigs = calloc(1, strlen(all) + 1), *r = rigs, *w = all;
    for (char *d = all, *e; *d; d = e) {
        e = strchr(d, '\n'), e = e ? e + 1 : d + strlen(d);
        size_t n = (size_t)(e - d);
        if (!strncmp(d, "rig:", 4)) memcpy(r, d + 4, n - 4), r += n - 4;
        else memmove(w, d, n), w += n;
    }
    *w = 0;
    ffx_mods_open_doc = app_open_mod;
    g_list = all, g_rigs = rigs;
}
static void mods_make(const char *name, int fd) {
    for (int i = 0; i < 2 && mods_on(); i++) {
        if (g_mods[i].made && !strcmp(g_mods[i].name, name)) return;
        if (g_mods[i].made) continue;
        mods_list();
        g_mods[i].m = ffx_mods_open(fd, name, g_list), g_mods[i].made = 1;
        snprintf(g_mods[i].name, sizeof g_mods[i].name, "%s", name);
        return;
    }
}

static const char *archive_of(const char *path) {
    const char *b = path;
    for (const char *p = path; *p; p++) if (*p == '/' || *p == '\\') b = p + 1;
    return !strcasecmp(b, "FFX_Data.vbf") ? "FFX_Data.vbf" : !strcasecmp(b, "FFX2_Data.vbf") ? "FFX2_Data.vbf" : NULL;
}
static int slot_of(uint32_t h) {
    for (int i = 0; i < MAXH; i++) if (g_open[i].h == h) return h ? i : -1;
    return -1;
}

static double now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

/* how the reading goes, for testers' reports */
static pthread_mutex_t g_stat = PTHREAD_MUTEX_INITIALIZER;
static void tally(size_t n, double ms) {
    static int want = -1;
    static double since, slowest, busy;
    static unsigned reads, over20, over100;
    static uint64_t bytes;
    if (want < 0) { const char *e = getenv("FFX_FOLDER_LOG"); want = e && *e == '1'; }
    if (!want) return;
    double t = now_ms();
    pthread_mutex_lock(&g_stat);
    if (!since) since = t;
    reads++, bytes += n, busy += ms;
    if (ms > slowest) slowest = ms;
    if (ms > 20) over20++;
    if (ms > 100) over100++;
    if (t - since > 30000) {
        fprintf(stderr, "[folder] %.0f s: %u reads, %.1f MB, %.1f MB/s while reading, slowest %.0f ms, over 20 ms: %u, over 100 ms: %u\n",
                (t - since) / 1e3, reads, bytes / 1e6, busy > 0 ? bytes / 1e3 / busy : 0, slowest, over20, over100);
        since = t, reads = over20 = over100 = 0, bytes = 0, slowest = busy = 0;
    }
    pthread_mutex_unlock(&g_stat);
}

/* The file again, at the same place in the same descriptor: 1 when it is back. */
static int again(int fd, const char *name, off_t at) {
    int nfd = app_open(name);
    if (nfd < 0) return 0;
    char probe;
    int ok = pread(nfd, &probe, 1, at) >= 0 && lseek(nfd, at, SEEK_SET) == at && dup3(nfd, fd, O_CLOEXEC) == fd;
    close(nfd);
    return ok;
}

static recomp_func_t base(const char *name) {
    recomp_func_t f = ffx_find_shim(name);
    if (!f) hle_fatal("[folder] win32hle has no %s", name);
    return f;
}

/* (name, access, share, sa, disp, flags, template) */
void ffx_CreateFileA(void) {
    static recomp_func_t f;
    if (!f) f = base("CreateFileA");
    if (!on() && !mods_on()) { f(); return; }
    const char *path = A32(0) ? (const char *)hle_ptr(A32(0)) : NULL, *name = path ? archive_of(path) : NULL;
    if (!name || (A32(1) & 0x40000000u) || A32(4) != 3) {
        f();
        int was = slot_of(g_eax);                           /* a closed handle's number, now another file's */
        if (was >= 0) g_open[was].h = 0;
        return;
    }
    if (!on()) {                                            /* the app's own copy: only watched for its mods */
        f();
        int own = g_eax == 0xFFFFFFFFu ? -1 : hle_file_fd(g_eax);
        if (own >= 0) mods_make(name, own);
        int k = slot_of(g_eax);
        for (int i = 0; k < 0 && i < MAXH; i++) if (!g_open[i].h || hle_file_fd(g_open[i].h) < 0) k = i;
        if (own >= 0 && k < 0) hle_fatal("[mods] too many handles on %s", name);
        if (own >= 0) g_open[k].h = g_eax, snprintf(g_open[k].name, sizeof g_open[k].name, "%s", name);
        return;
    }
    hle_block_begin();
    int fd = app_open(name);
    hle_block_end();
    if (fd < 0) {
        fprintf(stderr, "[folder] %s could not be opened\n", name);
        hle_set_last_error(2);                              /* ERROR_FILE_NOT_FOUND */
        RET(0xFFFFFFFFu, 7);
    }
    /* a file object of win32hle's: made on the exe, which is always there, then given our descriptor */
    uint32_t mark = hle_scratch_mark(), nm = hle_scratch(80);
    snprintf((char *)hle_ptr(nm), 80, "C:\\%s", ffx_game_exe());
    uint32_t a[7] = { nm, 0x80000000u, 1, 0, 3, 0, 0 };
    uint32_t h = ffx_call_shim(f, 7, a);
    hle_scratch_release(mark);
    int own = h == 0xFFFFFFFFu ? -1 : hle_file_fd(h);
    int k = slot_of(h);                                     /* a closed handle's number, used again */
    for (int i = 0; k < 0 && i < MAXH; i++) if (!g_open[i].h || hle_file_fd(g_open[i].h) < 0) k = i;
    if (own < 0 || k < 0 || dup3(fd, own, O_CLOEXEC) != own) hle_fatal("[folder] no file object for %s", name);
    close(fd);
    mods_make(name, own);
    g_open[k].h = h;
    snprintf(g_open[k].name, sizeof g_open[k].name, "%s", name);
    hle_set_last_error(0);
    RET(h, 7);
}

/* (h, buf, n, &read, overlapped); 0: not one of ours */
int ffx_folder_read(void) {
    int k = on() || mods_on() ? slot_of(A32(0)) : -1;
    if (k < 0) return 0;
    int fd = hle_file_fd(A32(0));
    if (fd < 0) { g_open[k].h = 0; return 0; }
    char name[24];
    strcpy(name, g_open[k].name);
    ffx_mods *mods = mods_of(name);
    if (!on() && !mods) return 0;
    uint8_t *buf = (uint8_t *)hle_ptr(A32(1));
    uint32_t n = A32(2), pread_va = A32(3), got = 0;
    static int fail_at = -1;                                /* tests: reads fail for 10 s, this long after the start */
    static double t0;
    if (fail_at < 0) { const char *e = getenv("FFX_FOLDER_FAIL"); fail_at = e ? atoi(e) : 0, t0 = now_ms(); }
    hle_block_begin();
    double t = now_ms();
    int lost = 0, bad = 0;
    while (got < n) {
        uint32_t want = n - got;
        if (mods) {                                         /* the list, a mod's file, or as much as is the archive's own */
            off_t at = lseek(fd, 0, SEEK_CUR);
            int64_t span = at < 0 ? 0 : ffx_mods_span(mods, (uint64_t)at);
            if (!span) break;
            uint64_t most = (uint64_t)(span < 0 ? -span : span);
            if (most < want) want = (uint32_t)most;
            if (span < 0) {
                int64_t r = ffx_mods_read(mods, (uint64_t)at, buf + got, want);
                if (r <= 0) {                               /* its drive is away, or the file was taken out */
                    if (++bad > 6) break;
                    if (on() && !lost++) app_lost(1);
                    do usleep(500000); while (on() && !again(fd, name, at));
                    continue;
                }
                bad = 0;
                got += (uint32_t)r, lseek(fd, at + r, SEEK_SET);
                continue;
            }
        }
        double s = (now_ms() - t0) / 1e3;
        int fake = fail_at && s > fail_at && s < fail_at + 10;
        ssize_t r = fake ? (errno = EIO, -1) : read(fd, buf + got, want);
        if (r > 0) { got += (uint32_t)r; continue; }
        if (r == 0) break;
        if (errno == EINTR) continue;
        if (!on()) break;                                   /* the app's own storage does not come and go */
        off_t at = lseek(fd, 0, SEEK_CUR);
        if (!lost++) {
            fprintf(stderr, "[folder] %s cannot be read at %lld: %s; waiting for it\n", name, (long long)at, strerror(errno));
            app_lost(1);
        }
        while (usleep(500000), s = (now_ms() - t0) / 1e3, (fail_at && s > fail_at && s < fail_at + 10) || !again(fd, name, at)) { }
    }
    if (lost) { fprintf(stderr, "[folder] %s is back\n", name); app_lost(0); }
    else tally(got, now_ms() - t);
    hle_block_end();
    if (pread_va) MEM32(pread_va) = got;
    return 1;
}

/* the archive's end and size with the mods in it: (h, dist, &distHigh, method), (h, &high) */
static ffx_mods *mods_h(uint32_t h) { int k = slot_of(h); return k < 0 || hle_file_fd(h) < 0 ? NULL : mods_of(g_open[k].name); }
void ffx_SetFilePointer(void) {                             /* ffx_kernel32.c's Ex calls use these too */
    static recomp_func_t f;
    if (!f) f = base("SetFilePointer");
    ffx_mods *m = A32(3) == 2 ? mods_h(A32(0)) : NULL;
    if (!m) { f(); return; }
    uint32_t *hi = A32(2) ? (uint32_t *)hle_ptr(A32(2)) : NULL;
    int64_t to = (hi ? (int64_t)((uint64_t)*hi << 32 | A32(1)) : (int64_t)(int32_t)A32(1)) + (int64_t)ffx_mods_size(m);
    if (to < 0 || lseek(hle_file_fd(A32(0)), (off_t)to, SEEK_SET) < 0) { hle_set_last_error(131); RET(0xFFFFFFFFu, 4); }
    if (hi) *hi = (uint32_t)((uint64_t)to >> 32);
    hle_set_last_error(0);
    RET((uint32_t)to, 4);
}
void ffx_GetFileSize(void) {
    static recomp_func_t f;
    if (!f) f = base("GetFileSize");
    ffx_mods *m = mods_h(A32(0));
    if (!m) { f(); return; }
    if (A32(1)) MEM32(A32(1)) = (uint32_t)(ffx_mods_size(m) >> 32);
    hle_set_last_error(0);
    RET((uint32_t)ffx_mods_size(m), 2);
}

static const win32hle_shim g_files[] = { { "CreateFileA", ffx_CreateFileA }, { 0, 0 } };
static const win32hle_shim g_modfiles[] = { { "SetFilePointer", ffx_SetFilePointer }, { "GetFileSize", ffx_GetFileSize }, { 0, 0 } };
void ffx_files_register(void) {
    if (!on() && !mods_on()) return;
    win32hle_register(g_files);
    if (mods_on()) win32hle_register(g_modfiles);
    if (on()) fprintf(stderr, "[folder] the archive is read from the picked folder\n");
}
#else   /* a PC: the game folder is an ordinary one */
#include "win32hle.h"
#include "ffx_shims.h"
void ffx_CreateFileA(void) { static recomp_func_t f; if (!f) f = ffx_find_shim("CreateFileA"); f(); }
int ffx_folder_read(void) { return 0; }
void ffx_SetFilePointer(void) { static recomp_func_t f; if (!f) f = ffx_find_shim("SetFilePointer"); f(); }
void ffx_GetFileSize(void) { static recomp_func_t f; if (!f) f = ffx_find_shim("GetFileSize"); f(); }
void ffx_files_register(void) { }
#endif
