/* d3d11_context.c - ID3D11DeviceContext (the immediate context). See docs/d3d11.md. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "d3d11_int.h"

#define CTX() FFX_OBJ(ffx_context, A32(0))

static void cx_GetDevice(void) {                           /* (this, &device) */
    ffx_device *d = ffx_d3d11_device();
    if (A32(1)) { MEM32(A32(1)) = ffx_obj_guest(&d->obj, 0); d->obj.refs++; }
    RET(0, 2);
}

static void set_view(ffx_view **slot, uint32_t guest) {     /* the context holds what is bound */
    ffx_view *v = FFX_OBJ(ffx_view, guest);
    if (v) ffx_obj_addref(&v->obj);
    if (*slot) ffx_obj_release(&(*slot)->obj);
    *slot = v;
}

/* ---------------------------------------------------------------- output merger */
static void cx_OMSetRenderTargets(void) {                  /* (this, n, rtvs, dsv) */
    ffx_context *c = CTX();
    uint32_t n = A32(1), rtvs = A32(2);
    for (uint32_t i = 0; i < 8; i++) set_view(&c->rtv[i], i < n && rtvs ? MEM32(rtvs + 4 * i) : 0);
    c->nrtv = n;
    set_view(&c->dsv, A32(3));
    RET(0, 4);
}
static void cx_OMGetRenderTargets(void) {                  /* (this, n, rtvs out, &dsv) */
    ffx_context *c = CTX();
    for (uint32_t i = 0; i < A32(1) && A32(2); i++) {
        ffx_view *v = i < 8 ? c->rtv[i] : NULL;
        if (v) ffx_obj_addref(&v->obj);
        MEM32(A32(2) + 4 * i) = v ? ffx_obj_guest(&v->obj, 0) : 0;
    }
    if (A32(3)) { if (c->dsv) ffx_obj_addref(&c->dsv->obj); MEM32(A32(3)) = c->dsv ? ffx_obj_guest(&c->dsv->obj, 0) : 0; }
    RET(0, 4);
}

static void cx_ClearRenderTargetView(void) {               /* (this, rtv, float rgba[4]) */
    ffx_view *v = FFX_OBJ(ffx_view, A32(1));
    if (!v) RET(0, 3);
    VkClearColorValue col;
    memcpy(col.float32, APTR(2), 16);
    VkImageSubresourceRange r = { VK_IMAGE_ASPECT_COLOR_BIT, v->mip, 1, v->layer, v->nlayers };
    ffx_split_why = 3;
    if (ffx_draw_defer_clear(v, &(VkClearValue){ .color = col }, VK_IMAGE_ASPECT_COLOR_BIT, &r)) RET(0, 3);
    VkCommandBuffer cmd = ffx_vk_cmd();
    ffx_vk_barrier(cmd);
    vkCmdClearColorImage(cmd, v->tex->img, VK_IMAGE_LAYOUT_GENERAL, &col, 1, &r);
    RET(0, 3);
}
static void cx_ClearDepthStencilView(void) {               /* (this, dsv, flags, depth, stencil) */
    ffx_view *v = FFX_OBJ(ffx_view, A32(1));
    if (!v) RET(0, 5);
    uint32_t flags = A32(2), dbits = A32(3);
    VkClearDepthStencilValue ds;
    memcpy(&ds.depth, &dbits, 4);
    ds.stencil = A32(4) & 0xFF;
    VkImageAspectFlags a = 0;
    if (flags & 1) a |= VK_IMAGE_ASPECT_DEPTH_BIT;
    if ((flags & 2) && (v->tex->aspect & VK_IMAGE_ASPECT_STENCIL_BIT)) a |= VK_IMAGE_ASPECT_STENCIL_BIT;
    if (!a) RET(0, 5);
    VkImageSubresourceRange r = { a, v->mip, 1, v->layer, v->nlayers };
    ffx_split_why = 3;
    if (ffx_draw_defer_clear(v, &(VkClearValue){ .depthStencil = ds }, a, &r)) RET(0, 5);
    VkCommandBuffer cmd = ffx_vk_cmd();
    ffx_vk_barrier(cmd);
    vkCmdClearDepthStencilImage(cmd, v->tex->img, VK_IMAGE_LAYOUT_GENERAL, &ds, 1, &r);
    RET(0, 5);
}

/* ---------------------------------------------------------------- rasterizer */
static void cx_RSSetViewports(void) {                      /* (this, n, D3D11_VIEWPORT[n]) */
    ffx_context *c = CTX();
    uint32_t n = A32(1) > 16 ? 16 : A32(1);
    if (A32(2)) memcpy(c->vp, APTR(2), 24u * n);
    c->nvp = n;
    if (getenv("FFX_MSAA_TRACE") && n) { static float last[4]; float *f = (float *)c->vp;
        if (memcmp(last, f, 16)) { memcpy(last, f, 16); fprintf(stderr, "[msaa] viewport %g,%g %gx%g\n", f[0], f[1], f[2], f[3]); } }
    RET(0, 3);
}
static void cx_RSGetViewports(void) {                      /* (this, &n, out) */
    ffx_context *c = CTX();
    if (!A32(1)) RET(0, 3);
    if (A32(2)) { uint32_t n = MEM32(A32(1)) < c->nvp ? MEM32(A32(1)) : c->nvp; memcpy(APTR(2), c->vp, 24u * n); }
    MEM32(A32(1)) = c->nvp;
    RET(0, 3);
}

static void cx_Flush(void) { RET(0, 1); }

/* ---------------------------------------------------------------- bindings: the context holds a reference to each */
static void hold(void *slotp, uint32_t guest) {
    ffx_obj **slot = (ffx_obj **)slotp;
    ffx_obj *o = ffx_obj_of(guest);
    if (o) ffx_obj_addref(o);
    if (*slot) ffx_obj_release(*slot);
    *slot = o;
}
static uint32_t held(void *p) { ffx_obj *o = (ffx_obj *)p; if (o) ffx_obj_addref(o); return o ? ffx_obj_guest(o, 0) : 0; }

static void cx_IASetInputLayout(void) { hold(&CTX()->layout, A32(1)); RET(0, 2); }
static void cx_IAGetInputLayout(void) { if (A32(1)) MEM32(A32(1)) = held(CTX()->layout); RET(0, 2); }
static void cx_IASetVertexBuffers(void) {                  /* (this, start, n, bufs, strides, offsets) */
    ffx_context *c = CTX();
    for (uint32_t i = 0; i < A32(2) && A32(1) + i < 16; i++) {
        uint32_t s = A32(1) + i;
        hold(&c->vb[s].b, A32(3) ? MEM32(A32(3) + 4 * i) : 0);
        c->vb[s].stride = A32(4) ? MEM32(A32(4) + 4 * i) : 0;
        c->vb[s].off = A32(5) ? MEM32(A32(5) + 4 * i) : 0;
    }
    RET(0, 6);
}
static void cx_IASetIndexBuffer(void) {                    /* (this, buf, format, offset) */
    ffx_context *c = CTX();
    hold(&c->ib, A32(1));
    c->ibfmt = A32(2), c->iboff = A32(3);
    RET(0, 4);
}
static void cx_IASetPrimitiveTopology(void) { CTX()->topology = A32(1); RET(0, 2); }
static void cx_IAGetPrimitiveTopology(void) { if (A32(1)) MEM32(A32(1)) = CTX()->topology; RET(0, 2); }

/* shaders and their resources, one set per stage */
static void set_shader(int st) { hold(&CTX()->sh[st], A32(1)); RET(0, 4); }   /* (this, shader, class instances, n) */
static void set_cbs(int st) {                              /* (this, start, n, bufs) */
    ffx_context *c = CTX();
    for (uint32_t i = 0; i < A32(2) && A32(1) + i < 14; i++) hold(&c->cb[st][A32(1) + i], A32(3) ? MEM32(A32(3) + 4 * i) : 0);
    RET(0, 4);
}
static void set_srvs(int st) {
    ffx_context *c = CTX();
    for (uint32_t i = 0; i < A32(2) && A32(1) + i < 32; i++) hold(&c->srv[st][A32(1) + i], A32(3) ? MEM32(A32(3) + 4 * i) : 0);
    RET(0, 4);
}
static void set_samps(int st) {
    ffx_context *c = CTX();
    for (uint32_t i = 0; i < A32(2) && A32(1) + i < 16; i++) hold(&c->samp[st][A32(1) + i], A32(3) ? MEM32(A32(3) + 4 * i) : 0);
    RET(0, 4);
}
static void get_shader(int st) {                           /* (this, &shader, class instances, &n) */
    if (A32(1)) MEM32(A32(1)) = held(CTX()->sh[st]);
    if (A32(3)) MEM32(A32(3)) = 0;
    RET(0, 4);
}
static void get_cbs(int st) {
    for (uint32_t i = 0; i < A32(2) && A32(3); i++) MEM32(A32(3) + 4 * i) = A32(1) + i < 14 ? held(CTX()->cb[st][A32(1) + i]) : 0;
    RET(0, 4);
}
static void get_srvs(int st) {
    for (uint32_t i = 0; i < A32(2) && A32(3); i++) MEM32(A32(3) + 4 * i) = A32(1) + i < 32 ? held(CTX()->srv[st][A32(1) + i]) : 0;
    RET(0, 4);
}
static void get_samps(int st) {
    for (uint32_t i = 0; i < A32(2) && A32(3); i++) MEM32(A32(3) + 4 * i) = A32(1) + i < 16 ? held(CTX()->samp[st][A32(1) + i]) : 0;
    RET(0, 4);
}
#define STAGE(P, ST) \
    static void cx_##P##SetShader(void) { set_shader(ST); } \
    static void cx_##P##SetConstantBuffers(void) { set_cbs(ST); } \
    static void cx_##P##SetShaderResources(void) { set_srvs(ST); } \
    static void cx_##P##SetSamplers(void) { set_samps(ST); } \
    static void cx_##P##GetShader(void) { get_shader(ST); } \
    static void cx_##P##GetConstantBuffers(void) { get_cbs(ST); } \
    static void cx_##P##GetShaderResources(void) { get_srvs(ST); } \
    static void cx_##P##GetSamplers(void) { get_samps(ST); }
STAGE(VS, SH_VS) STAGE(PS, SH_PS) STAGE(GS, SH_GS) STAGE(HS, SH_HS) STAGE(DS, SH_DS) STAGE(CS, SH_CS)
#define STAGE_IMPL(P) \
    { #P "SetShader", cx_##P##SetShader }, { #P "SetConstantBuffers", cx_##P##SetConstantBuffers }, \
    { #P "SetShaderResources", cx_##P##SetShaderResources }, { #P "SetSamplers", cx_##P##SetSamplers }, \
    { #P "GetShader", cx_##P##GetShader }, { #P "GetConstantBuffers", cx_##P##GetConstantBuffers }, \
    { #P "GetShaderResources", cx_##P##GetShaderResources }, { #P "GetSamplers", cx_##P##GetSamplers }

/* output merger and rasterizer states */
static void cx_OMSetBlendState(void) {                     /* (this, state, factor[4], mask) */
    ffx_context *c = CTX();
    hold(&c->blend, A32(1));
    if (A32(2)) memcpy(c->blend_factor, APTR(2), 16);
    else c->blend_factor[0] = c->blend_factor[1] = c->blend_factor[2] = c->blend_factor[3] = 1.0f;
    c->sample_mask = A32(3);
    RET(0, 4);
}
static void cx_OMGetBlendState(void) {
    ffx_context *c = CTX();
    if (A32(1)) MEM32(A32(1)) = held(c->blend);
    if (A32(2)) memcpy(APTR(2), c->blend_factor, 16);
    if (A32(3)) MEM32(A32(3)) = c->sample_mask;
    RET(0, 4);
}
static void cx_OMSetDepthStencilState(void) { ffx_context *c = CTX(); hold(&c->depth, A32(1)); c->stencil_ref = A32(2); RET(0, 3); }
static void cx_OMGetDepthStencilState(void) {
    ffx_context *c = CTX();
    if (A32(1)) MEM32(A32(1)) = held(c->depth);
    if (A32(2)) MEM32(A32(2)) = c->stencil_ref;
    RET(0, 3);
}
static void cx_RSSetState(void) { hold(&CTX()->raster, A32(1)); RET(0, 2); }
static void cx_RSGetState(void) { if (A32(1)) MEM32(A32(1)) = held(CTX()->raster); RET(0, 2); }
static void cx_RSSetScissorRects(void) {                   /* (this, n, rects) */
    ffx_context *c = CTX();
    uint32_t n = A32(1) > 16 ? 16 : A32(1);
    if (A32(2)) memcpy(c->scissor, APTR(2), 16u * n);
    c->nscissor = n;
    RET(0, 3);
}
static void cx_RSGetScissorRects(void) {
    ffx_context *c = CTX();
    if (!A32(1)) RET(0, 3);
    if (A32(2)) { uint32_t n = MEM32(A32(1)) < c->nscissor ? MEM32(A32(1)) : c->nscissor; memcpy(APTR(2), c->scissor, 16u * n); }
    MEM32(A32(1)) = c->nscissor;
    RET(0, 3);
}

/* ---------------------------------------------------------------- resources */
static void cx_Map(void) {                                 /* (this, res, sub, type, flags, &mapped) */
    if (!A32(5)) RET(E_INVALIDARG, 6);
    ffx_resource_map(A32(1), A32(2), A32(3), A32(5));
    RET(S_OK, 6);
}
static void cx_Unmap(void) { ffx_resource_unmap(A32(1), A32(2)); RET(0, 3); }
static void cx_UpdateSubresource(void) {                   /* (this, res, sub, box, data, pitch, slice) */
    ffx_resource_update(A32(1), A32(2), A32(3), A32(4), A32(5), A32(6));
    RET(0, 7);
}

/* ---------------------------------------------------------------- queries */
static void cx_Begin(void) { RET(0, 2); }
static void cx_End(void) { RET(0, 2); }
static void cx_GetData(void) {                             /* (this, async, data, size, flags) */
    ffx_query_getdata(A32(1), A32(2), A32(3));
    RET(S_OK, 5);
}
static void cx_SetPredication(void) { RET(0, 3); }

/* ---------------------------------------------------------------- draws (d3d11_draw.c) */
static void cx_Draw(void)                 { ffx_draw(CTX(), DRAW, A32(1), 1, A32(2), 0, 0); CTX()->draws++; RET(0, 3); }
static void cx_DrawIndexed(void)          { ffx_draw(CTX(), DRAW_INDEXED, A32(1), 1, A32(2), (int32_t)A32(3), 0); CTX()->draws++; RET(0, 4); }
static void cx_DrawInstanced(void)        { ffx_draw(CTX(), DRAW_INSTANCED, A32(1), A32(2), A32(3), 0, A32(4)); CTX()->draws++; RET(0, 5); }
static void cx_DrawIndexedInstanced(void) { ffx_draw(CTX(), DRAW_INDEXED_INSTANCED, A32(1), A32(2), A32(3), (int32_t)A32(4), A32(5)); CTX()->draws++; RET(0, 6); }
static void cx_DrawAuto(void)             { RET(0, 1); }

/* ---------------------------------------------------------------- unused here: compute, UAVs, stream output */
/* FFX's shaders are shader model 4 vertex and pixel shaders: these calls only unbind. Anything
 * bound for real is reported once. */
static void report_once(const char *what, int nonnull) {
    static const char *told[16];
    if (!nonnull) return;
    for (int i = 0; i < 16; i++) { if (told[i] == what) return; if (!told[i]) { told[i] = what; break; } }
    fprintf(stderr, "[d3d11] %s with something bound: not drawn yet\n", what);
}
static int any(uint32_t arr, uint32_t n) { for (uint32_t i = 0; arr && i < n; i++) if (MEM32(arr + 4 * i)) return 1; return 0; }
static void cx_CSSetUnorderedAccessViews(void) { report_once("CSSetUnorderedAccessViews", any(A32(3), A32(2))); RET(0, 5); }
static void cx_CSGetUnorderedAccessViews(void) { for (uint32_t i = 0; A32(3) && i < A32(2); i++) MEM32(A32(3) + 4 * i) = 0; RET(0, 4); }
static void cx_OMSetRenderTargetsAndUnorderedAccessViews(void) {   /* (this, nrtv, rtvs, dsv, uav start, nuav, uavs, counts) */
    ffx_context *c = CTX();
    if (A32(1) != 0xFFFFFFFFu) {                             /* D3D11_KEEP_RENDER_TARGETS_AND_DEPTH_STENCIL */
        for (uint32_t i = 0; i < 8; i++) hold(&c->rtv[i], i < A32(1) && A32(2) ? MEM32(A32(2) + 4 * i) : 0);
        c->nrtv = A32(1);
        hold(&c->dsv, A32(3));
    }
    report_once("OMSetRenderTargetsAndUnorderedAccessViews", A32(5) != 0xFFFFFFFFu && any(A32(6), A32(5)));
    RET(0, 8);
}
static void cx_SOSetTargets(void) { report_once("SOSetTargets", any(A32(2), A32(1))); RET(0, 4); }
static void cx_SOGetTargets(void) { for (uint32_t i = 0; A32(2) && i < A32(1); i++) MEM32(A32(2) + 4 * i) = 0; RET(0, 3); }
static void cx_Dispatch(void) { report_once("Dispatch", 1); RET(0, 4); }
static void cx_SetResourceMinLOD(void) { RET(0, 3); }
static void cx_GetResourceMinLOD(void) { RET(0, 2); }
static void cx_GetType(void) { RET(0, 1); }                  /* D3D11_DEVICE_CONTEXT_IMMEDIATE */
static void cx_GetContextFlags(void) { RET(0, 1); }

/* ---------------------------------------------------------------- copies */
static void copy_tex(ffx_texture *d, uint32_t dmip, uint32_t dlayer, int32_t dx, int32_t dy,
                     ffx_texture *s, uint32_t smip, uint32_t slayer, int32_t sx, int32_t sy, uint32_t w, uint32_t h, uint32_t layers) {
    if (!d->img || !s->img || !w || !h) return;
    VkImageCopy r = {
        .srcSubresource = { s->aspect, smip, slayer, layers }, .srcOffset = { sx, sy, 0 },
        .dstSubresource = { d->aspect, dmip, dlayer, layers }, .dstOffset = { dx, dy, 0 }, .extent = { w, h, 1 },
    };
    ffx_split_why = 4;
    VkCommandBuffer cmd = ffx_vk_cmd();
    ffx_vk_barrier(cmd);
    vkCmdCopyImage(cmd, s->img, VK_IMAGE_LAYOUT_GENERAL, d->img, VK_IMAGE_LAYOUT_GENERAL, 1, &r);
    ffx_vk_barrier(cmd);
}
static void cx_CopyResource(void) {                        /* (this, dst, src) */
    ffx_obj *d = ffx_obj_of(A32(1)), *s = ffx_obj_of(A32(2));
    if (!d || !s) RET(0, 3);
    if (((ffx_texture *)d)->dim == DIM_BUFFER) {
        ffx_buffer *bd = (ffx_buffer *)d, *bs = (ffx_buffer *)s;
        uint32_t n = bd->size < bs->size ? bd->size : bs->size;
        memcpy(hle_ptr(bd->shadow), hle_ptr(bs->shadow), n);
        bd->dirty_lo = 0, bd->dirty_hi = bd->size;
        RET(0, 3);
    }
    ffx_texture *td = (ffx_texture *)d, *ts = (ffx_texture *)s;
    for (uint32_t m = 0; m < td->mips && m < ts->mips; m++) {
        uint32_t w = td->w >> m ? td->w >> m : 1, h = td->h >> m ? td->h >> m : 1;
        copy_tex(td, m, 0, 0, 0, ts, m, 0, 0, 0, w, h, td->layers < ts->layers ? td->layers : ts->layers);
    }
    RET(0, 3);
}
static void cx_CopySubresourceRegion(void) {               /* (this, dst, dsub, x, y, z, src, ssub, box) */
    ffx_obj *d = ffx_obj_of(A32(1)), *s = ffx_obj_of(A32(6));
    if (!d || !s) RET(0, 9);
    uint32_t box = A32(8);
    if (((ffx_texture *)d)->dim == DIM_BUFFER) {
        ffx_buffer *bd = (ffx_buffer *)d, *bs = (ffx_buffer *)s;
        uint32_t lo = box ? MEM32(box) : 0, hi = box ? MEM32(box + 12) : bs->size, at = A32(3);
        if (hi > bs->size) hi = bs->size;
        if (lo < hi && at + (hi - lo) <= bd->size) memcpy((uint8_t *)hle_ptr(bd->shadow) + at, (uint8_t *)hle_ptr(bs->shadow) + lo, hi - lo);
        bd->dirty_lo = 0, bd->dirty_hi = bd->size;
        RET(0, 9);
    }
    ffx_texture *td = (ffx_texture *)d, *ts = (ffx_texture *)s;
    uint32_t sm = A32(7) % ts->mips, sl = A32(7) / ts->mips, dm = A32(2) % td->mips, dl = A32(2) / td->mips;
    uint32_t sw = ts->w >> sm ? ts->w >> sm : 1, sh = ts->h >> sm ? ts->h >> sm : 1;
    int32_t sx = 0, sy = 0;
    uint32_t w = sw, h = sh;
    if (box) sx = (int32_t)MEM32(box), sy = (int32_t)MEM32(box + 4), w = MEM32(box + 12) - MEM32(box), h = MEM32(box + 16) - MEM32(box + 4);
    copy_tex(td, dm, dl, (int32_t)A32(3), (int32_t)A32(4), ts, sm, sl, sx, sy, w, h, 1);
    RET(0, 9);
}
/* (this, dst, dsub, src, ssub, format): a multisampled texture's samples averaged into a plain one
 * (FFX-2 at the launcher's High quality draws with MSAA). Color only, as D3D11 allows. */
static void cx_ResolveSubresource(void) {
    ffx_texture *d = (ffx_texture *)ffx_obj_of(A32(1)), *s = (ffx_texture *)ffx_obj_of(A32(3));
    if (!d || !s || d->dim == DIM_BUFFER || s->dim == DIM_BUFFER || !d->img || !s->img) RET(0, 6);
    uint32_t dm = A32(2) % d->mips, dl = A32(2) / d->mips, sm = A32(4) % s->mips, sl = A32(4) / s->mips;
    uint32_t w = s->w >> sm ? s->w >> sm : 1, h = s->h >> sm ? s->h >> sm : 1;
    if (s->desc[5] <= 1) {                                   /* not multisampled: a plain copy */
        copy_tex(d, dm, dl, 0, 0, s, sm, sl, 0, 0, w, h, 1);
        RET(0, 6);
    }
    if (getenv("FFX_MSAA_TRACE")) fprintf(stderr, "[msaa] resolve %ux%u (%u samples) -> %ux%u fmt %u\n", s->w, s->h, s->desc[5], d->w, d->h, A32(5));
    VkImageResolve r = {
        .srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, sm, sl, 1 }, .srcOffset = { 0, 0, 0 },
        .dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, dm, dl, 1 }, .dstOffset = { 0, 0, 0 }, .extent = { w, h, 1 },
    };
    ffx_split_why = 4;
    VkCommandBuffer cmd = ffx_vk_cmd();
    ffx_vk_barrier(cmd);
    vkCmdResolveImage(cmd, s->img, VK_IMAGE_LAYOUT_GENERAL, d->img, VK_IMAGE_LAYOUT_GENERAL, 1, &r);
    ffx_vk_barrier(cmd);
    RET(0, 6);
}
static void cx_GenerateMips(void) {                        /* (this, srv): each level a linear blit of the one above */
    ffx_view *v = FFX_OBJ(ffx_view, A32(1));
    if (!v || !v->tex || !v->tex->img) RET(0, 2);
    ffx_texture *t = v->tex;
    ffx_split_why = 6;
    VkCommandBuffer cmd = ffx_vk_cmd();
    for (uint32_t m = v->mip + 1; m < v->mip + v->nmips && m < t->mips; m++) {
        int32_t w0 = (int32_t)(t->w >> (m - 1) ? t->w >> (m - 1) : 1), h0 = (int32_t)(t->h >> (m - 1) ? t->h >> (m - 1) : 1);
        int32_t w1 = (int32_t)(t->w >> m ? t->w >> m : 1), h1 = (int32_t)(t->h >> m ? t->h >> m : 1);
        VkImageBlit b = { .srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, m - 1, v->layer, v->nlayers }, .srcOffsets = { { 0, 0, 0 }, { w0, h0, 1 } },
                          .dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, m, v->layer, v->nlayers }, .dstOffsets = { { 0, 0, 0 }, { w1, h1, 1 } } };
        ffx_vk_barrier(cmd);
        vkCmdBlitImage(cmd, t->img, VK_IMAGE_LAYOUT_GENERAL, t->img, VK_IMAGE_LAYOUT_GENERAL, 1, &b, VK_FILTER_LINEAR);
    }
    ffx_vk_barrier(cmd);
    RET(0, 2);
}

static void cx_ClearState(void) {
    ffx_context *c = CTX();
    for (int i = 0; i < 8; i++) hold(&c->rtv[i], 0);
    hold(&c->dsv, 0), hold(&c->layout, 0), hold(&c->ib, 0);
    for (int i = 0; i < 16; i++) hold(&c->vb[i].b, 0);
    for (int s = 0; s < SH_STAGES; s++) {
        hold(&c->sh[s], 0);
        for (int i = 0; i < 14; i++) hold(&c->cb[s][i], 0);
        for (int i = 0; i < 32; i++) hold(&c->srv[s][i], 0);
        for (int i = 0; i < 16; i++) hold(&c->samp[s][i], 0);
    }
    hold(&c->blend, 0), hold(&c->depth, 0), hold(&c->raster, 0);
    c->nrtv = c->nvp = c->nscissor = c->topology = 0;
    c->sample_mask = 0xFFFFFFFFu, c->stencil_ref = 0;
    c->blend_factor[0] = c->blend_factor[1] = c->blend_factor[2] = c->blend_factor[3] = 1.0f;
    RET(0, 1);
}


static const win32hle_shim k_context_impl[] = {
    FFX_IUNKNOWN, FFX_PRIVDATA,
    { "GetDevice",               cx_GetDevice },
    { "OMSetRenderTargets",      cx_OMSetRenderTargets },
    { "OMGetRenderTargets",      cx_OMGetRenderTargets },
    { "ClearRenderTargetView",   cx_ClearRenderTargetView },
    { "ClearDepthStencilView",   cx_ClearDepthStencilView },
    { "RSSetViewports",          cx_RSSetViewports },
    { "RSGetViewports",          cx_RSGetViewports },
    { "Flush",                   cx_Flush },
    { "IASetInputLayout",        cx_IASetInputLayout },
    { "IAGetInputLayout",        cx_IAGetInputLayout },
    { "IASetVertexBuffers",      cx_IASetVertexBuffers },
    { "IASetIndexBuffer",        cx_IASetIndexBuffer },
    { "IASetPrimitiveTopology",  cx_IASetPrimitiveTopology },
    { "IAGetPrimitiveTopology",  cx_IAGetPrimitiveTopology },
    STAGE_IMPL(VS), STAGE_IMPL(PS), STAGE_IMPL(GS), STAGE_IMPL(HS), STAGE_IMPL(DS), STAGE_IMPL(CS),
    { "OMSetBlendState",         cx_OMSetBlendState },
    { "OMGetBlendState",         cx_OMGetBlendState },
    { "OMSetDepthStencilState",  cx_OMSetDepthStencilState },
    { "OMGetDepthStencilState",  cx_OMGetDepthStencilState },
    { "RSSetState",              cx_RSSetState },
    { "RSGetState",              cx_RSGetState },
    { "RSSetScissorRects",       cx_RSSetScissorRects },
    { "RSGetScissorRects",       cx_RSGetScissorRects },
    { "Map",                     cx_Map },
    { "Unmap",                   cx_Unmap },
    { "UpdateSubresource",       cx_UpdateSubresource },
    { "Begin",                   cx_Begin },
    { "End",                     cx_End },
    { "GetData",                 cx_GetData },
    { "SetPredication",          cx_SetPredication },
    { "Draw",                    cx_Draw },
    { "DrawIndexed",             cx_DrawIndexed },
    { "DrawInstanced",           cx_DrawInstanced },
    { "DrawIndexedInstanced",    cx_DrawIndexedInstanced },
    { "DrawAuto",                cx_DrawAuto },
    { "ClearState",              cx_ClearState },
    { "CSSetUnorderedAccessViews", cx_CSSetUnorderedAccessViews },
    { "CSGetUnorderedAccessViews", cx_CSGetUnorderedAccessViews },
    { "OMSetRenderTargetsAndUnorderedAccessViews", cx_OMSetRenderTargetsAndUnorderedAccessViews },
    { "SOSetTargets",            cx_SOSetTargets },
    { "SOGetTargets",            cx_SOGetTargets },
    { "Dispatch",                cx_Dispatch },
    { "SetResourceMinLOD",       cx_SetResourceMinLOD },
    { "GetResourceMinLOD",       cx_GetResourceMinLOD },
    { "GetType",                 cx_GetType },
    { "GetContextFlags",         cx_GetContextFlags },
    { "CopyResource",            cx_CopyResource },
    { "CopySubresourceRegion",   cx_CopySubresourceRegion },
    { "ResolveSubresource",      cx_ResolveSubresource },
    { "GenerateMips",            cx_GenerateMips },
    { 0, 0 }
};

uint32_t ffx_d3d11_context_vtable(void) { return ffx_vtable("ID3D11DeviceContext", k_ID3D11DeviceContext, k_context_impl); }
