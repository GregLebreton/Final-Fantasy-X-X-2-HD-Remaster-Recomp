/* ffx_mods.c - mods that replace the game's files, from data/mods in the app's folder, laid out as on PC
 * (data/mods/ffx_data/..., ffx-2_data/..., ffx_ps2/...). Mods that change the game's program can't run here.
 *
 * The game knows its files only by the archive's list: a header with an MD5 of each name, an entry each
 * (first block, size, place), the names and the stored size of every 64 KiB block; the header's MD5 ends
 * the archive. Here that list is made anew in memory: a modded file's entry points past the archive's end,
 * where the mod's file is shown as it is, and new names are added. Nothing on disk is written, and every
 * other byte of the archive stays at its place (movies are read straight from it). A longer list covers
 * the first data behind it; the files there are shown at the end too. Works alike for both games.
 * The game takes the number of blocks from the list's last entry (BigFileHandle_initialize) and sets aside that
 * much memory: the last entry has to own the last block, so a file of nothing (END) comes after all others.
 *
 * The PS2 files (ffx_ps2) have their sizes in tables of their own as well (sizetbl.bin, one a language: 3 bytes
 * a file, in 8 byte units), by which the game reads them. A bigger file would be read in part and crash it, so
 * the tables are shown with the mod's sizes. A table knows its files by number only; the entry is found by the
 * size the file had, and only when a single one has it. For characters and some others FFX asks another table,
 * sizetbl.vita.bin (4 bytes a file, in bytes; CDfileSize_CD_EX); there -1 makes it measure the file itself, so
 * every entry of that size becomes -1. */
#if !defined _WIN32 || defined FFX_MODS_PC      /* FFX_MODS_PC: tested by itself on a PC */
#include <dirent.h>
#include <dlfcn.h>
#include <pthread.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "ffx_mods.h"

void ffx_md5(const void *p, uint32_t n, uint8_t out[16]);      /* ffx_crypt.c */

typedef struct { uint64_t at, len; uint8_t *mem; char *path; int fd, busy; unsigned used; } extent;
struct ffx_mods {
    uint64_t head, base_end, size;                             /* the list's length; the archive's data end; the whole */
    extent *x; int n, cap;
    int files, added;
};

#define U32(p) (*(uint32_t *)(p))
#define U64(p) (*(uint64_t *)(p))
typedef struct { char *path, *name; uint64_t size; uint8_t *mem; int from; } modfile;    /* mem: a size table made here; from: which mod's */
#define END "~end of data/mods"                                /* sorts behind every name of the game */
typedef struct { modfile *f; int n, cap, from; } modlist;

static int all_read(int fd, void *b, size_t n, uint64_t at) {
    for (size_t got = 0; got < n;) {
        ssize_t r = pread(fd, (char *)b + got, n - got, (off_t)(at + got));
        if (r <= 0) return 0;
        got += (size_t)r;
    }
    return 1;
}

static void walk(modlist *l, const char *dir, const char *rel, int deep) {
    DIR *d = deep < 24 ? opendir(dir) : NULL;
    if (!d) return;
    for (struct dirent *e; (e = readdir(d)) && l->n < 20000;) {
        if (e->d_name[0] == '.') continue;
        char p[1200], r[600];
        struct stat st;
        if (snprintf(p, sizeof p, "%s/%s", dir, e->d_name) >= (int)sizeof p
            || snprintf(r, sizeof r, "%s%s%s", rel, *rel ? "/" : "", e->d_name) >= (int)sizeof r || stat(p, &st)) continue;
        if (S_ISDIR(st.st_mode)) { walk(l, p, r, deep + 1); continue; }
        if (!S_ISREG(st.st_mode) || !st.st_size || st.st_size > 0x7FFFFFFF) continue;
        if (l->n == l->cap) l->f = realloc(l->f, sizeof *l->f * (size_t)(l->cap = l->cap ? l->cap * 2 : 64));
        for (char *c = r; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32;
        l->f[l->n++] = (modfile){ strdup(p), strdup(r), (uint64_t)st.st_size, NULL, l->from };
    }
    closedir(d);
}

/* A file of a mod in the picked folder: size, tab, address, tab, name */
static void doc(modlist *l, const char *s, size_t n) {
    const char *a = memchr(s, '\t', n), *b = a ? memchr(a + 1, '\t', n - (size_t)(a + 1 - s)) : NULL;
    long long size = strtoll(s, NULL, 10);
    if (!b || size <= 0 || size > 0x7FFFFFFF || l->n >= 20000) return;
    if (l->n == l->cap) l->f = realloc(l->f, sizeof *l->f * (size_t)(l->cap = l->cap ? l->cap * 2 : 64));
    char *name = strndup(b + 1, n - (size_t)(b + 1 - s));
    for (char *c = name; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32;
    l->f[l->n++] = (modfile){ strndup(a + 1, (size_t)(b - a - 1)), name, (uint64_t)size, NULL, l->from };
}

/* by name; the same file in two mods: the upper mod's first */
static int by_name(const void *a, const void *b) {
    const modfile *x = a, *y = b;
    int d = strcmp(x->name, y->name);
    return d ? d : x->from - y->from;
}
/* Only the upper mod's of each file stays. */
static void once(modlist *l) {
    int n = 0, twice = 0;
    qsort(l->f, (size_t)l->n, sizeof *l->f, by_name);
    for (int i = 0; i < l->n; i++) {
        if (n && !strcmp(l->f[n - 1].name, l->f[i].name)) { free(l->f[i].path), free(l->f[i].name), twice++; continue; }
        l->f[n++] = l->f[i];
    }
    l->n = n;
    if (twice) fprintf(stderr, "[mods] %d files are in more than one mod: the upper mod's are used\n", twice);
}
/* which game's archive a file that neither has belongs to */
static int of_ffx2(const char *n) { return !strncmp(n, "ffx-2_data/", 11) || !strncmp(n, "ffx_ps2/ffx2/", 13); }
static int of_ffx(const char *n) { return !strncmp(n, "ffx_data/", 9) || !strncmp(n, "ffx_ps2/ffx/", 12); }

/* A file of the archive, unpacked. The system's own zlib, so that nothing has to be linked anew. */
static uint8_t *unpack(int fd, const uint8_t *e, const uint16_t *bt, uint64_t nb) {
    static int (*un)(uint8_t *, unsigned long *, const uint8_t *, unsigned long);
    if (!un) { void *z = dlopen("libz.so", RTLD_NOW); if (z) *(void **)&un = dlsym(z, "uncompress"); }
    uint64_t left = U64(e + 8), at = U64(e + 16);
    uint8_t *out = un && left < 0x1000000 ? malloc(left + 1) : NULL, *o = out, in[65536];
    for (uint64_t b = U32(e); out && left; b++) {
        uint32_t want = left < 65536 ? (uint32_t)left : 65536, k = b >= nb ? 0 : bt[b] ? bt[b] : 65536;
        unsigned long got = want;
        int ok = k && all_read(fd, in, k, at);
        if (ok && k < want) ok = un(o, &got, in, k) == 0 && got == want;
        else if (ok) memcpy(o, in, want);
        if (!ok) { free(out); return NULL; }
        at += k, o += want, left -= want;
    }
    return out;
}

static int ends(const char *s, const char *e) { size_t a = strlen(s), b = strlen(e); return a >= b && !strcmp(s + a - b, e); }

/* The size tables with the sizes of the mods' PS2 files, as further files for the list. */
static void size_tables(modlist *l, int fd, const uint8_t *o, uint64_t n, const uint16_t *bt, uint64_t nb) {
    const uint8_t *ent = o + 16 + 16 * n, *nt = ent + 32 * n;
    uint64_t ns = U32(nt);
    int mods = l->n, any = 0;
    uint32_t (*sz)[2] = calloc((size_t)mods, sizeof *sz);
    uint8_t md[16];
    for (int i = 0; sz && i < mods; i++) {
        if (strncmp(l->f[i].name, "ffx_ps2/", 8)) continue;
        ffx_md5(l->f[i].name, (uint32_t)strlen(l->f[i].name), md);
        for (uint64_t e = 0; e < n; e++) if (!memcmp(o + 16 + 16 * e, md, 16)) {
            uint64_t was = (U64(ent + 32 * e + 8) + 15) & ~15ull, now = (l->f[i].size + 15) & ~15ull;
            if (was != now && was && now >> 27 == 0) sz[i][0] = (uint32_t)(was >> 3), sz[i][1] = (uint32_t)(now >> 3), any = 1;
            break;
        }
    }
    for (uint64_t e = 0; any && e < n; e++) {
        uint64_t no = U64(ent + 32 * e + 24), len = U64(ent + 32 * e + 8);
        const char *name = (const char *)nt + 4 + no;
        if (no + 4 >= ns || !memchr(name, 0, ns - 4 - no) || strncmp(name, "ffx_ps2/", 8) || (!ends(name, "/sizetbl.bin") && !ends(name, "/sizetbl.vita.bin"))) continue;
        int own = 0, done = 0, vita = ends(name, ".vita.bin");
        for (int i = 0; i < mods; i++) own |= !strcmp(l->f[i].name, name);
        uint8_t *t = own ? NULL : unpack(fd, ent + 32 * e, bt, nb), *w = t ? malloc(len) : NULL;
        if (!w) { if (!own) fprintf(stderr, "[mods] %s could not be read\n", name); free(t); continue; }
        memcpy(w, t, len);
        for (int i = 0; i < mods; i++) {
            if (!sz[i][1]) continue;
            uint64_t at = 0;
            int hits = 0;
            for (uint64_t b = 0; vita && b + 4 <= len; b += 4)
                if (U32(t + b) != 0xFFFFFFFFu && (((uint64_t)U32(t + b) + 15) & ~15ull) >> 3 == sz[i][0]) U32(w + b) = 0xFFFFFFFFu, done++;
            if (vita) continue;
            for (uint64_t b = 0; b + 3 <= len; b += 3)
                if ((t[b] | (uint32_t)t[b + 1] << 8 | (uint32_t)t[b + 2] << 16) == sz[i][0]) at = b, hits++;
            if (hits == 1) w[at] = (uint8_t)sz[i][1], w[at + 1] = (uint8_t)(sz[i][1] >> 8), w[at + 2] = (uint8_t)(sz[i][1] >> 16), done++;
            else fprintf(stderr, "[mods] %s: %d entries like %s, size not changed\n", name, hits, l->f[i].name);
        }
        free(t);
        if (!done) { free(w); continue; }
        if (l->n == l->cap) l->f = realloc(l->f, sizeof *l->f * (size_t)(l->cap *= 2));
        l->f[l->n++] = (modfile){ strdup(""), strdup(name), len, w };
    }
    free(sz);
}

static extent *add(ffx_mods *m, uint64_t len) {
    if (m->n == m->cap) m->x = realloc(m->x, sizeof *m->x * (size_t)(m->cap = m->cap ? m->cap * 2 : 64));
    m->size = (m->size + 15) & ~15ull;
    m->x[m->n] = (extent){ .at = m->size, .len = len, .fd = -1 };
    m->size += len;
    return &m->x[m->n++];
}

/* dirs: the mods, the upper one first: a folder's path a line; or a line "content:" and one for each file (Mods.tell) */
ffx_mods *ffx_mods_open(int fd, const char *archive, const char *dirs) {
    modlist l = { 0 };
    for (const char *d = dirs, *e; *d; d = *e ? e + 1 : e) {
        char one[1100];
        e = strchr(d, '\n');
        if (!e) e = d + strlen(d);
        if (*d == '\t') { doc(&l, d + 1, (size_t)(e - d - 1)); continue; }
        l.from++;
        if (*d == '/' || !strncmp(d + 1, ":/", 2)) if (snprintf(one, sizeof one, "%.*s", (int)(e - d), d) < (int)sizeof one) walk(&l, one, "", 0);
    }
    if (!l.n) return NULL;
    once(&l);
    int two = !strcasecmp(archive, "FFX2_Data.vbf");
    uint8_t h[16], *o = NULL, *w = NULL;
    struct stat st;
    ffx_mods *m = NULL;
    if (fstat(fd, &st) || !all_read(fd, h, 16, 0) || memcmp(h, "SRYK", 4)) goto done;
    uint64_t hl = U32(h + 4), n = U64(h + 8), size = (uint64_t)st.st_size;
    if (hl > 0x8000000 || n > 2000000 || 16 + 48 * n + 4 > hl || !(o = malloc(hl)) || !all_read(fd, o, hl, 0)) goto done;
    uint8_t *ent = o + 16 + 16 * n, *nt = ent + 32 * n;
    uint64_t ns = U32(nt), nb = (hl - 16 - 48 * n - ns) / 2;
    if (ns < 4 || 16 + 48 * n + ns > hl) goto done;

    size_tables(&l, fd, o, n, (uint16_t *)(nt + ns), nb);
    if (l.n == l.cap) l.f = realloc(l.f, sizeof *l.f * (size_t)(l.cap *= 2));
    l.f[l.n++] = (modfile){ strdup(""), strdup(END), 16, calloc(1, 16) };
    qsort(l.f, (size_t)l.n, sizeof *l.f, by_name);

    /* which files are in it: by the MD5 of the name */
    int *where = malloc(sizeof(int) * (size_t)l.n);
    uint8_t (*md)[16] = malloc(16 * (size_t)l.n);
    int fresh = 0, used = 0, tables = 0;
    uint64_t names = 0, blocks = 0;
    for (int i = 0; i < l.n; i++) ffx_md5(l.f[i].name, (uint32_t)strlen(l.f[i].name), md[i]), where[i] = -1;
    for (uint64_t e = 0; e < n; e++)
        for (int i = 0; i < l.n; i++) if (!memcmp(o + 16 + 16 * e, md[i], 16)) where[i] = (int)e;
    for (int i = 0; i < l.n; i++) {
        int same = i && !strcmp(l.f[i].name, l.f[i - 1].name);   /* twice, in other letters: the first counts */
        if (same) where[i] = -2;
        else if (where[i] < 0) where[i] = l.f[i].mem || (two ? of_ffx2(l.f[i].name) : of_ffx(l.f[i].name)) ? (int)n + fresh++ : -2;
        if (where[i] == -2) continue;
        used += !l.f[i].mem, tables += !!l.f[i].mem, blocks += (l.f[i].size + 0xFFFF) >> 16;
        if (where[i] >= (int)n) names += strlen(l.f[i].name) + 1;
    }
    if (!used) { free(where), free(md); goto done; }

    uint64_t n2 = n + (uint64_t)fresh, hl2 = 16 + 48 * n2 + ns + names + 2 * (nb + blocks);
    if (!(w = calloc(1, hl2)) || !(m = calloc(1, sizeof *m))) { free(where), free(md); goto done; }
    memcpy(w, h, 16), U32(w + 4) = (uint32_t)hl2, U64(w + 8) = n2;
    memcpy(w + 16, o + 16, 16 * n);
    uint8_t *ent2 = w + 16 + 16 * n2, *nt2 = ent2 + 32 * n2, *bt2 = nt2 + ns + names;
    memcpy(ent2, ent, 32 * n);
    memcpy(nt2, nt, ns), U32(nt2) = (uint32_t)(ns + names);
    memcpy(bt2, nt + ns, 2 * nb);
    m->head = hl2, m->base_end = size - 16, m->size = size - 16;

    uint16_t *bt = (uint16_t *)(nt + ns);
    int moved = 0;
    for (uint64_t e = 0; e < n; e++) {                         /* files the longer list covers */
        uint8_t *p = ent2 + 32 * e;
        uint64_t len = 0, at = U64(p + 16), left = U64(p + 8);
        if (!left || at >= hl2) continue;
        for (uint32_t b = U32(p); left && b < nb; b++) len += bt[b] ? bt[b] : 65536, left -= left < 65536 ? left : 65536;
        uint8_t *mem = at + len <= size ? malloc(len) : NULL;
        if (!mem || !all_read(fd, mem, len, at)) { fprintf(stderr, "[mods] the archive could not be read\n"); free(mem); ffx_mods_close(m), m = NULL; free(where), free(md); goto done; }
        extent *x = add(m, len);
        x->mem = mem, U64(p + 16) = x->at, moved++;
    }
    uint64_t noff = ns - 4, bi = nb;
    for (int i = 0; i < l.n; i++) {
        if (where[i] == -2) continue;
        uint8_t *p = ent2 + 32 * (uint64_t)where[i];
        if (where[i] >= (int)n) {
            size_t len = strlen(l.f[i].name) + 1;
            memcpy(w + 16 + 16 * (uint64_t)where[i], md[i], 16);
            memcpy(nt2 + 4 + noff, l.f[i].name, len);
            U32(p + 4) = U32(ent2 + 4), U64(p + 24) = noff, noff += len;
        }
        extent *x = add(m, l.f[i].size);
        if (l.f[i].mem) x->mem = l.f[i].mem, l.f[i].mem = NULL;
        else x->path = strdup(l.f[i].path);
        U32(p) = (uint32_t)bi, U64(p + 8) = l.f[i].size, U64(p + 16) = x->at;
        for (uint64_t left = l.f[i].size; left; bi++) {        /* whole blocks as they are: 0; the last by its size */
            uint64_t k = left < 65536 ? left : 65536;
            uint16_t v = (uint16_t)k;
            memcpy(bt2 + 2 * bi, &v, 2), left -= k;
        }
    }
    extent *t = add(m, 16);
    t->mem = malloc(16);
    ffx_md5(w, (uint32_t)hl2, t->mem);
    if (m->n == m->cap) m->x = realloc(m->x, sizeof *m->x * (size_t)++m->cap);
    memmove(m->x + 1, m->x, sizeof *m->x * (size_t)m->n++);    /* the list itself comes first */
    m->x[0] = (extent){ .len = hl2, .mem = w, .fd = -1 };
    m->files = used, m->added = --fresh, w = NULL;
    fprintf(stderr, "[mods] %s: %d files from mods, %d of them new; list %llu -> %llu bytes, %d files moved, %d size tables changed\n", archive, used, fresh,
            (unsigned long long)hl, (unsigned long long)hl2, moved, tables - 1);
    free(where), free(md);
done:
    for (int i = 0; i < l.n; i++) free(l.f[i].path), free(l.f[i].name), free(l.f[i].mem);
    free(l.f), free(o), free(w);
    return m;
}

void ffx_mods_close(ffx_mods *m) {
    if (!m) return;
    for (int i = 0; i < m->n; i++) { free(m->x[i].mem), free(m->x[i].path); if (m->x[i].fd >= 0) close(m->x[i].fd); }
    free(m->x), free(m);
}

uint64_t ffx_mods_size(const ffx_mods *m) { return m->size; }
int ffx_mods_files(const ffx_mods *m) { return m->files; }

/* What is at `at`: bytes to take from the archive itself (positive), or from here (negative); 0 at the end. */
int64_t ffx_mods_span(const ffx_mods *m, uint64_t at) {
    if (at >= m->size) return 0;
    if (at >= m->head && at < m->base_end) return (int64_t)(m->base_end - at);
    return at < m->head ? -(int64_t)(m->head - at) : -(int64_t)(m->size - at);
}

/* A file in the picked folder takes a while to open, so the last ones stay open. Several threads may read. */
int (*ffx_mods_open_doc)(const char *uri);
static pthread_mutex_t g_docs = PTHREAD_MUTEX_INITIALIZER;
static int doc_read(ffx_mods *m, extent *x, void *buf, uint64_t n, uint64_t in) {
    static unsigned clock;
    static int open_now;
    pthread_mutex_lock(&g_docs);
    if (x->fd < 0 && ffx_mods_open_doc && (x->fd = ffx_mods_open_doc(x->path)) >= 0 && ++open_now > 48) {
        extent *old = NULL;
        for (int i = 0; i < m->n; i++)
            if (&m->x[i] != x && m->x[i].fd >= 0 && !m->x[i].busy && (!old || m->x[i].used < old->used)) old = &m->x[i];
        if (old) close(old->fd), old->fd = -1, open_now--;
    }
    int fd = x->fd;
    x->used = ++clock, x->busy++;
    pthread_mutex_unlock(&g_docs);
    int ok = fd >= 0 && all_read(fd, buf, n, in);
    pthread_mutex_lock(&g_docs);
    if (!--x->busy && !ok && x->fd >= 0) close(x->fd), x->fd = -1, open_now--;    /* opened anew the next time */
    pthread_mutex_unlock(&g_docs);
    return ok;
}

/* Reads up to n bytes that are not the archive's own; -1 when a mod's file can't be read. */
int64_t ffx_mods_read(ffx_mods *m, uint64_t at, void *buf, uint64_t n) {
    int lo = 0, hi = m->n;                                     /* the last extent that starts at or before `at` */
    while (hi - lo > 1) { int k = (lo + hi) / 2; if (m->x[k].at <= at) lo = k; else hi = k; }
    extent *x = &m->x[lo];
    uint64_t in = at - x->at;
    if (in >= x->len) {                                        /* the few bytes between two of them */
        uint64_t next = lo + 1 < m->n ? m->x[lo + 1].at : m->size, k = next - at < n ? next - at : n;
        memset(buf, 0, k);
        return (int64_t)k;
    }
    if (n > x->len - in) n = x->len - in;
    if (x->mem) { memcpy(buf, x->mem + in, n); return (int64_t)n; }
    if (!strncmp(x->path, "content:", 8)) {
        if (doc_read(m, x, buf, n, in)) return (int64_t)n;
        fprintf(stderr, "[mods] can't read a file in the picked folder\n");
        return -1;
    }
    int fd = x->fd >= 0 ? x->fd : open(x->path, O_RDONLY | O_CLOEXEC), ok = fd >= 0 && all_read(fd, buf, n, in);
    if (!ok) fprintf(stderr, "[mods] can't read %s\n", x->path);
    if (fd >= 0 && x->fd < 0) close(fd);
    return ok ? (int64_t)n : -1;
}
#endif
