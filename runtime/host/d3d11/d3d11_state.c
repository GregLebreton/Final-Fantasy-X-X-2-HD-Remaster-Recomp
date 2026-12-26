/* d3d11_state.c - sampler, blend, depth-stencil and rasterizer states; shaders; input
 * layouts; queries. See docs/d3d11.md. As in D3D11, a state made twice with the same
 * description is the same object. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL2/SDL.h>
#include "d3d11_int.h"

/* ---------------------------------------------------------------- states */
static const char *const k_state_iface[ST_KINDS] = { "ID3D11SamplerState", "ID3D11BlendState",
                                                     "ID3D11DepthStencilState", "ID3D11RasterizerState" };
static const uint32_t k_state_size[ST_KINDS] = { 52, 264, 52, 40 };
static uint32_t g_vt_state[ST_KINDS];
static ffx_state **g_states[ST_KINDS];
static int g_nstates[ST_KINDS];

static void st_GetDesc(void) { ffx_state *s = FFX_OBJ(ffx_state, A32(0)); memcpy(APTR(1), s->desc, s->size); RET(0, 2); }
static const win32hle_shim k_state_impl[] = {
    FFX_IUNKNOWN, FFX_PRIVDATA,
    { "GetDevice", ffx_child_GetDevice },
    { "GetDesc",   st_GetDesc },
    { 0, 0 }
};
static void state_destroy(ffx_obj *o) {
    ffx_state *s = (ffx_state *)o;
    for (int i = 0; i < g_nstates[s->kind]; i++)
        if (g_states[s->kind][i] == s) { g_states[s->kind][i] = g_states[s->kind][--g_nstates[s->kind]]; break; }
}

static uint32_t make_state(uint32_t kind, uint32_t desc, uint32_t out) {
    static const ffx_com_method *const slots[ST_KINDS] = { k_ID3D11SamplerState, k_ID3D11BlendState,
                                                           k_ID3D11DepthStencilState, k_ID3D11RasterizerState };
    static const unsigned char *const iids[ST_KINDS][3] = {
        { IID_ID3D11SamplerState_b, IID_ID3D11DeviceChild_b, 0 }, { IID_ID3D11BlendState_b, IID_ID3D11DeviceChild_b, 0 },
        { IID_ID3D11DepthStencilState_b, IID_ID3D11DeviceChild_b, 0 }, { IID_ID3D11RasterizerState_b, IID_ID3D11DeviceChild_b, 0 } };
    if (!g_vt_state[kind]) g_vt_state[kind] = ffx_vtable(k_state_iface[kind], slots[kind], k_state_impl);
    if (!desc) return E_INVALIDARG;
    if (!out) return S_FALSE_D3D;
    uint8_t d[264] = { 0 };
    memcpy(d, hle_ptr(desc), k_state_size[kind]);
    for (int i = 0; i < g_nstates[kind]; i++)
        if (!memcmp(g_states[kind][i]->desc, d, k_state_size[kind])) {
            ffx_obj_addref(&g_states[kind][i]->obj);
            MEM32(out) = ffx_obj_guest(&g_states[kind][i]->obj, 0);
            return S_OK;
        }
    ffx_state *s = (ffx_state *)ffx_obj_new(k_state_iface[kind] + 6, sizeof *s);
    s->kind = kind, s->size = k_state_size[kind];
    memcpy(s->desc, d, sizeof d);
    s->obj.destroy = state_destroy;
    ffx_obj_face(&s->obj, g_vt_state[kind], iids[kind]);
    g_states[kind] = (ffx_state **)realloc(g_states[kind], (size_t)(g_nstates[kind] + 1) * sizeof(ffx_state *));
    g_states[kind][g_nstates[kind]++] = s;
    MEM32(out) = ffx_obj_guest(&s->obj, 0);
    return S_OK;
}
void dv_CreateSamplerState(void)      { RET(make_state(ST_SAMPLER, A32(1), A32(2)), 3); }
void dv_CreateBlendState(void)        { RET(make_state(ST_BLEND, A32(1), A32(2)), 3); }
void dv_CreateDepthStencilState(void) { RET(make_state(ST_DEPTH, A32(1), A32(2)), 3); }
void dv_CreateRasterizerState(void)   { RET(make_state(ST_RASTER, A32(1), A32(2)), 3); }

/* ---------------------------------------------------------------- shaders */
static uint32_t g_vt_shader[SH_STAGES];
static int g_nshaders;
static const win32hle_shim k_shader_impl[] = {
    FFX_IUNKNOWN, FFX_PRIVDATA,
    { "GetDevice", ffx_child_GetDevice },
    { 0, 0 }
};
static void shader_destroy(ffx_obj *o) { ffx_shader_destroyed((ffx_shader *)o); free(((ffx_shader *)o)->code); }

static uint64_t fnv(const uint8_t *p, uint32_t n) {
    uint64_t h = 0xCBF29CE484222325ull;
    for (uint32_t i = 0; i < n; i++) h = (h ^ p[i]) * 0x100000001B3ull;
    return h;
}

static uint32_t make_shader(uint32_t stage, uint32_t code, uint32_t len, uint32_t out) {
    static const char *const iface[SH_STAGES] = { "ID3D11VertexShader", "ID3D11PixelShader", "ID3D11GeometryShader",
                                                  "ID3D11HullShader", "ID3D11DomainShader", "ID3D11ComputeShader" };
    static const ffx_com_method *const slots[SH_STAGES] = { k_ID3D11VertexShader, k_ID3D11PixelShader, k_ID3D11GeometryShader,
                                                            k_ID3D11HullShader, k_ID3D11DomainShader, k_ID3D11ComputeShader };
    static const unsigned char *const iids[SH_STAGES][3] = {
        { IID_ID3D11VertexShader_b, IID_ID3D11DeviceChild_b, 0 }, { IID_ID3D11PixelShader_b, IID_ID3D11DeviceChild_b, 0 },
        { IID_ID3D11GeometryShader_b, IID_ID3D11DeviceChild_b, 0 }, { IID_ID3D11HullShader_b, IID_ID3D11DeviceChild_b, 0 },
        { IID_ID3D11DomainShader_b, IID_ID3D11DeviceChild_b, 0 }, { IID_ID3D11ComputeShader_b, IID_ID3D11DeviceChild_b, 0 } };
    if (!g_vt_shader[stage]) g_vt_shader[stage] = ffx_vtable(iface[stage], slots[stage], k_shader_impl);
    if (!code || len < 32 || memcmp(hle_ptr(code), "DXBC", 4)) return E_INVALIDARG;
    if (!out) return S_FALSE_D3D;
    ffx_shader *s = (ffx_shader *)ffx_obj_new(iface[stage] + 6, sizeof *s);
    s->stage = stage, s->len = len;
    s->code = (uint8_t *)malloc(len);
    memcpy(s->code, hle_ptr(code), len);
    s->hash = fnv(s->code, len);
    s->obj.destroy = shader_destroy;
    ffx_obj_face(&s->obj, g_vt_shader[stage], iids[stage]);
    /* FFX_SHADER_DUMP=dir: each shader's DXBC, for checking the translator (game data: never committed) */
    const char *dump = getenv("FFX_SHADER_DUMP");
    if (dump) {
        char path[1024];
        snprintf(path, sizeof path, "%s/%s_%016llx.dxbc", dump, stage == SH_VS ? "vs" : stage == SH_PS ? "ps" : "xs",
                 (unsigned long long)s->hash);
        FILE *f = fopen(path, "wb");
        if (f) { fwrite(s->code, 1, len, f); fclose(f); }
    }
    g_nshaders++;
    MEM32(out) = ffx_obj_guest(&s->obj, 0);
    return S_OK;
}
/* (this, code, len, class linkage, &shader) */
void dv_CreateVertexShader(void)   { RET(make_shader(SH_VS, A32(1), A32(2), A32(4)), 5); }
void dv_CreatePixelShader(void)    { RET(make_shader(SH_PS, A32(1), A32(2), A32(4)), 5); }
void dv_CreateGeometryShader(void) { RET(make_shader(SH_GS, A32(1), A32(2), A32(4)), 5); }

/* ---------------------------------------------------------------- input layouts */
static uint32_t g_vt_layout;
static const win32hle_shim k_layout_impl[] = {
    FFX_IUNKNOWN, FFX_PRIVDATA,
    { "GetDevice", ffx_child_GetDevice },
    { 0, 0 }
};
void dv_CreateInputLayout(void) {                          /* (this, elems, n, code, len, &layout) */
    if (!g_vt_layout) g_vt_layout = ffx_vtable("ID3D11InputLayout", k_ID3D11InputLayout, k_layout_impl);
    uint32_t e = A32(1), n = A32(2);
    if (n > 32) RET(E_INVALIDARG, 6);
    if (!A32(5)) RET(S_FALSE_D3D, 6);
    ffx_layout *l = (ffx_layout *)ffx_obj_new("InputLayout", sizeof *l);
    l->n = n;
    uint32_t auto_off[16] = { 0 };
    for (uint32_t i = 0; i < n; i++, e += 28) {
        snprintf(l->e[i].sem, sizeof l->e[i].sem, "%s", MEM32(e) ? (const char *)hle_ptr(MEM32(e)) : "");
        l->e[i].idx = MEM32(e + 4), l->e[i].fmt = MEM32(e + 8), l->e[i].slot = MEM32(e + 12) & 15;
        l->e[i].off = MEM32(e + 16), l->e[i].cls = MEM32(e + 20), l->e[i].step = MEM32(e + 24);
        if (l->e[i].off == 0xFFFFFFFFu) l->e[i].off = auto_off[l->e[i].slot];   /* D3D11_APPEND_ALIGNED_ELEMENT */
        const ffx_format *f = ffx_format_of(l->e[i].fmt);
        auto_off[l->e[i].slot] = l->e[i].off + (f ? f->bytes : 4);
    }
    ffx_obj_face(&l->obj, g_vt_layout, (const unsigned char *const[]){ IID_ID3D11InputLayout_b, IID_ID3D11DeviceChild_b, 0 });
    MEM32(A32(5)) = ffx_obj_guest(&l->obj, 0);
    RET(S_OK, 6);
}

/* ---------------------------------------------------------------- queries */
static uint32_t g_vt_query;
static uint32_t query_size(uint32_t type) {
    switch (type) {
    case 0: return 4;           /* EVENT: BOOL */
    case 1: return 8;           /* OCCLUSION: UINT64 */
    case 2: return 8;           /* TIMESTAMP */
    case 3: return 16;          /* TIMESTAMP_DISJOINT: frequency, disjoint */
    case 4: return 88;          /* PIPELINE_STATISTICS */
    case 5: return 4;           /* OCCLUSION_PREDICATE: BOOL */
    default: return 16;
    }
}
static void qy_GetDataSize(void) { RET(query_size(FFX_OBJ(ffx_query, A32(0))->type), 1); }
static void qy_GetDesc(void) { ffx_query *q = FFX_OBJ(ffx_query, A32(0)); MEM32(A32(1)) = q->type, MEM32(A32(1) + 4) = q->misc; RET(0, 2); }
static const win32hle_shim k_query_impl[] = {
    FFX_IUNKNOWN, FFX_PRIVDATA,
    { "GetDevice",   ffx_child_GetDevice },
    { "GetDataSize", qy_GetDataSize },
    { "GetDesc",     qy_GetDesc },
    { 0, 0 }
};
void dv_CreateQuery(void) {                                /* (this, &desc, &query) */
    if (!g_vt_query) g_vt_query = ffx_vtable("ID3D11Query", k_ID3D11Query, k_query_impl);
    if (!A32(2)) RET(S_FALSE_D3D, 3);
    ffx_query *q = (ffx_query *)ffx_obj_new("Query", sizeof *q);
    q->type = MEM32(A32(1)), q->misc = MEM32(A32(1) + 4);
    ffx_obj_face(&q->obj, g_vt_query, (const unsigned char *const[]){ IID_ID3D11Query_b, IID_ID3D11Asynchronous_b, IID_ID3D11DeviceChild_b, 0 });
    MEM32(A32(2)) = ffx_obj_guest(&q->obj, 0);
    RET(S_OK, 3);
}
/* The answers a finished GPU would give: events done, everything visible, time from the host clock. */
void ffx_query_getdata(uint32_t qv, uint32_t data, uint32_t size) {
    ffx_query *q = FFX_OBJ(ffx_query, qv);
    if (!q || !data) return;
    uint8_t out[88] = { 0 };
    uint64_t v;
    switch (q->type) {
    case 0: case 5: out[0] = 1; break;
    case 1: v = 1000000; memcpy(out, &v, 8); break;
    case 2: v = SDL_GetPerformanceCounter(); memcpy(out, &v, 8); break;
    case 3: v = SDL_GetPerformanceFrequency(); memcpy(out, &v, 8); break;
    }
    memcpy(hle_ptr(data), out, size < sizeof out ? size : sizeof out);
}
