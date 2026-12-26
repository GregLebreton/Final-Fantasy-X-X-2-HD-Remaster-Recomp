/* d3d11_device.c - D3D11CreateDevice(AndSwapChain) and ID3D11Device. See docs/d3d11.md. */
#include <stdio.h>
#include <string.h>
#include "d3d11_com.h"
#include "d3d11_int.h"

static uint32_t g_vt_device, g_vt_dxgidevice, g_vt_context;
static ffx_device *g_dev;                                  /* the one device a game makes */

ffx_device *ffx_d3d11_device(void) { return g_dev; }

/* ---------------------------------------------------------------- ID3D11Device */
static void dv_GetFeatureLevel(void) { RET(g_dev->feature_level, 1); }
static void dv_GetCreationFlags(void) { RET(g_dev->flags, 1); }
static void dv_GetDeviceRemovedReason(void) { RET(S_OK, 1); }
static void dv_GetExceptionMode(void) { RET(0, 1); }
static void dv_SetExceptionMode(void) { RET(S_OK, 2); }
static void dv_GetImmediateContext(void) {               /* (this, &ctx) */
    if (A32(1)) { MEM32(A32(1)) = ffx_obj_guest(&g_dev->ctx->obj, 0); g_dev->ctx->obj.refs++; }
    RET(0, 2);
}

static void dv_CheckFormatSupport(void) {                 /* (this, format, &support) */
    const ffx_format *f = ffx_format_of(A32(1));
    if (!f) { if (A32(2)) MEM32(A32(2)) = 0; RET(0x80004005u, 3); }
    /* buffer, IA vertex/index, 2D/3D/cube textures, mips, sample, render target, blend, depth, display */
    uint32_t s = 0x1 | 0x2 | 0x4 | 0x20 | 0x40 | 0x80 | 0x100 | 0x200 | 0x400 | 0x800 | 0x2000 | 0x4000 | 0x8000;
    if (f->depth) s = 0x20 | 0x10000 | 0x100;
    if (f->block) s = 0x20 | 0x40 | 0x80 | 0x100 | 0x200;
    if (A32(2)) MEM32(A32(2)) = s;
    RET(S_OK, 3);
}
static void dv_CheckMultisampleQualityLevels(void) {      /* (this, format, count, &levels) */
    uint32_t n = A32(2);
    if (A32(3)) MEM32(A32(3)) = (n == 1 || n == 2 || n == 4 || n == 8) ? 1 : 0;
    RET(S_OK, 4);
}
static void dv_CheckFeatureSupport(void) {                /* (this, feature, data, size) */
    if (A32(2)) memset(APTR(2), 0, A32(3));
    RET(S_OK, 4);
}

static const win32hle_shim k_device_impl[] = {
    FFX_IUNKNOWN, FFX_PRIVDATA,
    { "GetFeatureLevel",        dv_GetFeatureLevel },
    { "GetCreationFlags",       dv_GetCreationFlags },
    { "GetDeviceRemovedReason", dv_GetDeviceRemovedReason },
    { "GetExceptionMode",       dv_GetExceptionMode },
    { "SetExceptionMode",       dv_SetExceptionMode },
    { "GetImmediateContext",    dv_GetImmediateContext },
    { "CreateTexture2D",        dv_CreateTexture2D },
    { "CreateRenderTargetView", dv_CreateRenderTargetView },
    { "CreateShaderResourceView", dv_CreateShaderResourceView },
    { "CreateDepthStencilView", dv_CreateDepthStencilView },
    { "CreateBuffer",           dv_CreateBuffer },
    { "CreateSamplerState",     dv_CreateSamplerState },
    { "CreateBlendState",       dv_CreateBlendState },
    { "CreateDepthStencilState", dv_CreateDepthStencilState },
    { "CreateRasterizerState",  dv_CreateRasterizerState },
    { "CreateVertexShader",     dv_CreateVertexShader },
    { "CreatePixelShader",      dv_CreatePixelShader },
    { "CreateGeometryShader",   dv_CreateGeometryShader },
    { "CreateInputLayout",      dv_CreateInputLayout },
    { "CreateQuery",            dv_CreateQuery },
    { "CheckFormatSupport",     dv_CheckFormatSupport },
    { "CheckMultisampleQualityLevels", dv_CheckMultisampleQualityLevels },
    { "CheckFeatureSupport",    dv_CheckFeatureSupport },
    { 0, 0 }
};

/* ---------------------------------------------------------------- IDXGIDevice */
static void dd_GetParent(void) {                          /* (this, riid, &out): the adapter */
    RET(ffx_obj_query(ffx_obj_of(ffx_dxgi_adapter()), A32(1), A32(2)), 3);
}
static void dd_GetAdapter(void) {                         /* (this, &adapter) */
    uint32_t ad = ffx_dxgi_adapter();
    ffx_obj_addref(ffx_obj_of(ad));
    if (A32(1)) MEM32(A32(1)) = ad;
    RET(S_OK, 2);
}
static void dd_SetGPUThreadPriority(void) { RET(S_OK, 2); }
static void dd_GetGPUThreadPriority(void) { if (A32(1)) MEM32(A32(1)) = 0; RET(S_OK, 2); }
static void dd_SetMaximumFrameLatency(void) { g_dev->max_latency = A32(1) ? A32(1) : 3; RET(S_OK, 2); }
static void dd_GetMaximumFrameLatency(void) { if (A32(1)) MEM32(A32(1)) = g_dev->max_latency; RET(S_OK, 2); }

static const win32hle_shim k_dxgidevice_impl[] = {
    FFX_IUNKNOWN, FFX_PRIVDATA,
    { "GetParent",               dd_GetParent },
    { "GetAdapter",              dd_GetAdapter },
    { "SetGPUThreadPriority",    dd_SetGPUThreadPriority },
    { "GetGPUThreadPriority",    dd_GetGPUThreadPriority },
    { "SetMaximumFrameLatency",  dd_SetMaximumFrameLatency },
    { "GetMaximumFrameLatency",  dd_GetMaximumFrameLatency },
    { 0, 0 }
};

/* ---------------------------------------------------------------- creation */
static void make_device(uint32_t flags, uint32_t levels, uint32_t nlevels) {
    if (!g_vt_device) {
        g_vt_device = ffx_vtable("ID3D11Device", k_ID3D11Device, k_device_impl);
        g_vt_dxgidevice = ffx_vtable("IDXGIDevice1", k_IDXGIDevice1, k_dxgidevice_impl);
        g_vt_context = ffx_d3d11_context_vtable();
    }
    /* the highest level asked for that is at most 11_0 (shader model 5 is not answered,
     * and FFX's shaders are all 4_0); none asked: 11_0 */
    uint32_t fl = 0;
    for (uint32_t i = 0; i < nlevels; i++) {
        uint32_t l = MEM32(levels + 4 * i);
        if (l <= 0xB000u && l > fl) fl = l;
    }
    if (!nlevels) fl = 0xB000u;
    g_dev = (ffx_device *)ffx_obj_new("Device", sizeof *g_dev);
    g_dev->feature_level = fl;
    g_dev->flags = flags;
    g_dev->max_latency = 3;
    static const unsigned char *const dev_iids[] = { IID_ID3D11Device_b, 0 };
    static const unsigned char *const dxgi_iids[] = { IID_IDXGIDevice1_b, IID_IDXGIDevice_b, IID_IDXGIObject_b, 0 };
    ffx_obj_face(&g_dev->obj, g_vt_device, dev_iids);
    ffx_obj_face(&g_dev->obj, g_vt_dxgidevice, dxgi_iids);
    g_dev->ctx = (ffx_context *)ffx_obj_new("DeviceContext", sizeof *g_dev->ctx);
    static const unsigned char *const ctx_iids[] = { IID_ID3D11DeviceContext_b, IID_ID3D11DeviceChild_b, 0 };
    ffx_obj_face(&g_dev->ctx->obj, g_vt_context, ctx_iids);
    g_dev->ctx->dev = g_dev;
    fprintf(stderr, "[d3d11] device: feature level %X.%X, flags 0x%X\n", fl >> 12, (fl >> 8) & 15, flags);
}

/* (adapter, driver type, software, flags, levels, nlevels, sdk, &device, &level, &context) */
static void k_D3D11CreateDevice(void) {
    uint32_t flags = A32(3), levels = A32(4), nlevels = A32(5);
    uint32_t pdev = A32(7), plevel = A32(8), pctx = A32(9);
    fprintf(stderr, "[d3d11] D3D11CreateDevice(adapter %08X, driver %u, flags 0x%X, %u levels)\n", A32(0), A32(1), flags, nlevels);
    /* the device is made once and the host keeps a reference of its own: a probe of the level
     * (no &device) and a later real creation get the same one */
    if (!g_dev) make_device(flags, levels, nlevels);
    if (plevel) MEM32(plevel) = g_dev->feature_level;
    if (pdev) { MEM32(pdev) = ffx_obj_guest(&g_dev->obj, 0); ffx_obj_addref(&g_dev->obj); }
    if (pctx) { MEM32(pctx) = ffx_obj_guest(&g_dev->ctx->obj, 0); g_dev->ctx->obj.refs++; }
    RET(S_OK, 10);
}
/* (adapter, driver type, software, flags, levels, nlevels, sdk, &desc, &swapchain, &device, &level, &context) */
static void k_D3D11CreateDeviceAndSwapChain(void) {
    uint32_t flags = A32(3), levels = A32(4), nlevels = A32(5), desc = A32(7), psc = A32(8);
    uint32_t pdev = A32(9), plevel = A32(10), pctx = A32(11);
    fprintf(stderr, "[d3d11] D3D11CreateDeviceAndSwapChain(driver %u, flags 0x%X, %u levels)\n", A32(1), flags, nlevels);
    if (!g_dev) make_device(flags, levels, nlevels);
    if (plevel) MEM32(plevel) = g_dev->feature_level;
    if (psc && desc) {
        uint32_t sc = ffx_dxgi_swapchain_new(desc);
        if (!sc) RET(E_INVALIDARG, 12);
        MEM32(psc) = sc;
    }
    if (pdev) { MEM32(pdev) = ffx_obj_guest(&g_dev->obj, 0); ffx_obj_addref(&g_dev->obj); }
    if (pctx) { MEM32(pctx) = ffx_obj_guest(&g_dev->ctx->obj, 0); g_dev->ctx->obj.refs++; }
    RET(S_OK, 12);
}

static const win32hle_shim g_d3d11[] = {
    { "D3D11CreateDevice",             k_D3D11CreateDevice },
    { "D3D11CreateDeviceAndSwapChain", k_D3D11CreateDeviceAndSwapChain },
    { 0, 0 }
};

void ffx_d3d11_register(void) {
    win32hle_register(g_d3d11);
    ffx_dxgi_register();
}
