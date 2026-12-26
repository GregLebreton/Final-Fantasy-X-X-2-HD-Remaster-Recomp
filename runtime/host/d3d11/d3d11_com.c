/* d3d11_com.c - guest COM objects for the D3D11/DXGI layer. See d3d11_com.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "d3d11_com.h"

#define FACE_MAGIC 0x43584646u      /* 'FFXC' */
#define FACE_SIZE  16u              /* vtable, magic, host address (64-bit) */

/* -------------------------------------------------------------- vtables */
static void unwritten(void) {
    hle_fatal("[d3d11] %s: not written yet (this %08X, args %08X %08X %08X %08X)",
              g_cur_import ? g_cur_import : "?", A32(0), A32(1), A32(2), A32(3), A32(4));
}

uint32_t ffx_vtable(const char *iface, const ffx_com_method *slots, const win32hle_shim *impl) {
    int n = 0;
    while (slots[n].name) n++;
    win32hle_shim *t = (win32hle_shim *)calloc((size_t)n + 1, sizeof *t);
    for (int i = 0; i < n; i++) {
        size_t len = strlen(iface) + strlen(slots[i].name) + 3;
        char *name = (char *)malloc(len);
        snprintf(name, len, "%s::%s", iface, slots[i].name);
        t[i].name = name;
        t[i].fn = unwritten;
        for (const win32hle_shim *m = impl; m && m->name; m++)
            if (!strcmp(m->name, slots[i].name)) { t[i].fn = m->fn; break; }
    }
    /* checks the impl table names real slots: a typo would leave a slot unwritten silently */
    for (const win32hle_shim *m = impl; m && m->name; m++) {
        int found = 0;
        for (int i = 0; i < n && !found; i++) found = !strcmp(m->name, slots[i].name);
        if (!found) hle_fatal("[d3d11] %s has no method %s", iface, m->name);
    }
    win32hle_register(t);
    uint32_t *vt = (uint32_t *)hle_heap_alloc(4u * (uint32_t)n + 4u, 1);
    for (int i = 0; i < n; i++) vt[i] = hle_resolve(t[i].name);
    return hle_va(vt);
}

/* -------------------------------------------------------------- objects */
int ffx_d3d_trace(void) { static int t = -1; if (t < 0) t = getenv("FFX_D3D_TRACE") != NULL; return t; }
int ffx_stat_live;                                    /* objects alive (FFX_STATS) */
void *ffx_obj_new(const char *type, size_t size) {
    ffx_stat_live++;
    ffx_obj *o = (ffx_obj *)calloc(1, size < sizeof(ffx_obj) ? sizeof(ffx_obj) : size);
    o->type = type;
    o->refs = 1;
    static uint32_t serial;
    o->serial = ++serial;
    return o;
}

uint32_t ffx_obj_face(ffx_obj *o, uint32_t vtable, const unsigned char *const *iids) {
    if (o->nface >= FFX_MAX_FACES) hle_fatal("[d3d11] %s: too many faces", o->type);
    int f = o->nface++;
    uint32_t g = hle_va(hle_heap_alloc(FACE_SIZE, 1));
    MEM32(g) = vtable, MEM32(g + 4) = FACE_MAGIC;
    uint64_t h = (uint64_t)(uintptr_t)o;
    MEM32(g + 8) = (uint32_t)h, MEM32(g + 12) = (uint32_t)(h >> 32);
    o->face[f].guest = g;
    if (ffx_d3d_trace()) fprintf(stderr, "[d3d11] new %s face %d at %08X\n", o->type, f, g);
    for (int i = 0; iids && iids[i] && i < FFX_MAX_IIDS; i++) o->face[f].iids[i] = iids[i];
    return g;
}

ffx_obj *ffx_obj_of(uint32_t g) {
    if (!g || MEM32(g + 4) != FACE_MAGIC) return NULL;
    return (ffx_obj *)(uintptr_t)((uint64_t)MEM32(g + 8) | (uint64_t)MEM32(g + 12) << 32);
}
uint32_t ffx_obj_guest(ffx_obj *o, int face) { return o && face < o->nface ? o->face[face].guest : 0; }

void ffx_obj_addref(ffx_obj *o) { o->refs++; }
uint32_t ffx_obj_release(ffx_obj *o) {
    if (!o->refs) { fprintf(stderr, "[d3d11] %s released past zero\n", o->type); return 0; }
    if (--o->refs) return o->refs;
    if (ffx_d3d_trace()) fprintf(stderr, "[d3d11] free %s at %08X\n", o->type, o->nface ? o->face[0].guest : 0);
    ffx_stat_live--;
    if (o->destroy) o->destroy(o);
    for (int f = 0; f < o->nface; f++) {
        MEM32(o->face[f].guest + 4) = 0;                 /* a stale face reads as no object */
        hle_heap_free(hle_ptr(o->face[f].guest));
    }
    free(o);
    return 0;
}

/* -------------------------------------------------------------- IIDs */
int ffx_iid_eq(uint32_t g, const unsigned char *iid) { return g && !memcmp(hle_ptr(g), iid, 16); }

const char *ffx_iid_name(uint32_t g) {
    static char buf[64];
    if (!g) return "NULL";
    const uint8_t *b = (const uint8_t *)hle_ptr(g);
    snprintf(buf, sizeof buf, "{%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X}",
             b[3], b[2], b[1], b[0], b[5], b[4], b[7], b[6], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    return buf;
}

/* -------------------------------------------------------------- IUnknown */
uint32_t ffx_obj_query(ffx_obj *o, uint32_t riid, uint32_t out) {
    if (!o || !out) return E_INVALIDARG;
    for (int f = 0; f < o->nface; f++) {
        int hit = f == 0 && ffx_iid_eq(riid, IID_IUnknown_b);
        for (int i = 0; !hit && i < FFX_MAX_IIDS && o->face[f].iids[i]; i++) hit = ffx_iid_eq(riid, o->face[f].iids[i]);
        if (hit) { MEM32(out) = o->face[f].guest; o->refs++; return S_OK; }
    }
    fprintf(stderr, "[d3d11] %s::QueryInterface(%s): no such interface\n", o->type, ffx_iid_name(riid));
    MEM32(out) = 0;
    return E_NOINTERFACE;
}
void ffx_QueryInterface(void) { RET(ffx_obj_query(ffx_obj_of(A32(0)), A32(1), A32(2)), 3); }   /* (this, riid, &out) */
void ffx_AddRef(void) { ffx_obj *o = ffx_obj_of(A32(0)); RET(o ? ++o->refs : 0, 1); }
void ffx_Release(void) { ffx_obj *o = ffx_obj_of(A32(0)); RET(o ? ffx_obj_release(o) : 0, 1); }
void ffx_SetPrivateData(void) { RET(S_OK, 4); }             /* (this, guid, size, data): names for debuggers */
void ffx_SetPrivateDataInterface(void) { RET(S_OK, 3); }
void ffx_GetPrivateData(void) { if (A32(2)) MEM32(A32(2)) = 0; RET(DXGI_ERROR_NOT_FOUND, 4); }
