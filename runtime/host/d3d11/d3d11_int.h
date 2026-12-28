/* d3d11_int.h - the layer's host-side types, shared by its files. */
#ifndef FFX_D3D11_INT_H
#define FFX_D3D11_INT_H
#include <stdint.h>
#include "d3d11_com.h"
#include "vk.h"

/* ---------------------------------------------------------------- formats (formats.c, bc.c) */
typedef struct {
    uint32_t dxgi;
    VkFormat vk;
    uint8_t bytes;          /* per texel, or per 4x4 block */
    uint8_t block;          /* BC */
    uint8_t depth;          /* a depth(-stencil) format */
} ffx_format;
const ffx_format *ffx_format_of(uint32_t dxgi);
void ffx_format_pitch(const ffx_format *f, uint32_t w, uint32_t h, uint32_t *row, uint32_t *rows);
void ffx_bc_decode(uint32_t dxgi, const uint8_t *src, uint32_t pitch, uint32_t w, uint32_t h, uint8_t *dst);
VkFormat ffx_bc_target(uint32_t dxgi, uint32_t *bytes);

/* ---------------------------------------------------------------- resources (d3d11_resource.c) */
enum { DIM_BUFFER = 1, DIM_TEX1D = 2, DIM_TEX2D = 3, DIM_TEX3D = 4 };

typedef struct ffx_texture {
    ffx_obj obj;
    uint32_t dim;
    uint32_t desc[11];      /* the D3D11_TEXTURE2D_DESC (1D and 3D in their own layouts) */
    uint32_t w, h, d, mips, layers, dxgi, usage, bind, cpu, misc;
    const ffx_format *f;
    VkFormat vkfmt;         /* what the image is: f->vk, or the decoded format for BC without BC */
    uint32_t decoded_bytes; /* BC decoded: bytes per texel */
    VkImageAspectFlags aspect;
    VkImage img;
    ffx_mem mem;
    uint32_t shadow;        /* DYNAMIC/STAGING: guest memory Map hands out (mip 0 of each slice, packed) */
    uint32_t shadow_pitch, shadow_slice;
} ffx_texture;

typedef struct ffx_buffer {
    ffx_obj obj;
    uint32_t dim;           /* DIM_BUFFER: at the same place as a texture's */
    uint32_t desc[6];       /* D3D11_BUFFER_DESC */
    uint32_t size, usage, bind, cpu;
    uint32_t shadow;        /* guest memory holding the contents: Map hands it out */
    uint32_t dirty_lo, dirty_hi;   /* the range written since the GPU copy was made */
    uint32_t last_map;             /* the last Map's type (4 WRITE_DISCARD, 5 NO_OVERWRITE) */
    VkBuffer buf;                  /* DEFAULT and IMMUTABLE vertex and index data: device memory */
    ffx_mem mem;
    uint64_t ring_frame;           /* otherwise: this frame's copy in the draw ring */
    VkBuffer ring_buf;
    VkDeviceSize ring_off, ring_size;
    uint8_t *ring_ptr;             /* where that copy is, mapped */
    int hot;                       /* DEFAULT, rewritten after first use: kept in the ring like DYNAMIC (d3d11_draw.c) */
} ffx_buffer;

/* why the next ffx_vk_cmd() ends the render pass (FFX_STATS counts the passes split so): 1 buffer
 * data, 2 texture data, 3 a clear, 4 a copy or resolve */
extern int ffx_split_why;

typedef struct ffx_view {
    ffx_obj obj;
    ffx_texture *tex;       /* NULL for a buffer's view */
    ffx_buffer *buf;
    uint32_t kind;          /* 1 SRV, 2 RTV, 3 DSV, 4 UAV */
    uint32_t desc[10];
    uint32_t dxgi, mip, nmips, layer, nlayers;
    VkImageView view;
    VkFormat vkfmt;
    VkImageViewType vtype;
} ffx_view;

ffx_texture *ffx_texture_new2d(const uint32_t *desc, uint32_t init);   /* desc: host copy of D3D11_TEXTURE2D_DESC */
uint32_t ffx_texture_guest(ffx_texture *t);
void dv_CreateTexture2D(void);
void dv_CreateRenderTargetView(void);
void dv_CreateShaderResourceView(void);
void dv_CreateDepthStencilView(void);
void dv_CreateBuffer(void);
void ffx_resource_map(uint32_t res, uint32_t sub, uint32_t type, uint32_t mapped);   /* the context's Map */
void ffx_resource_unmap(uint32_t res, uint32_t sub);
void ffx_resource_update(uint32_t res, uint32_t sub, uint32_t box, uint32_t data, uint32_t pitch, uint32_t slice);

/* ---------------------------------------------------------------- states and shaders (d3d11_state.c) */
enum { ST_SAMPLER, ST_BLEND, ST_DEPTH, ST_RASTER, ST_KINDS };
typedef struct ffx_state {
    ffx_obj obj;
    uint32_t kind, size;
    uint8_t desc[264];
    VkSampler sampler;      /* a sampler state's, made at its first draw */
} ffx_state;
enum { SH_VS, SH_PS, SH_GS, SH_HS, SH_DS, SH_CS, SH_STAGES };
typedef struct ffx_shader {
    ffx_obj obj;
    uint32_t stage, len;
    uint8_t *code;          /* the DXBC, a host copy */
    uint64_t hash;
    int spv_state;          /* 0 not translated yet, 1 ready, -1 failed */
    struct ffx_spirv_info *spv;
    VkShaderModule mod;
    VkShaderModule mod_cut; /* a pixel shader's: without its nearly transparent pixels (d3d11_draw.c) */
    int cut_state;          /* 0 not made yet, 1 ready, -1 failed */
} ffx_shader;
typedef struct ffx_layout {
    ffx_obj obj;
    uint32_t n;
    struct { char sem[32]; uint32_t idx, fmt, slot, off, cls, step; } e[32];
} ffx_layout;
typedef struct ffx_query {
    ffx_obj obj;
    uint32_t type, misc;
} ffx_query;
void dv_CreateSamplerState(void);
void dv_CreateBlendState(void);
void dv_CreateDepthStencilState(void);
void dv_CreateRasterizerState(void);
void dv_CreateVertexShader(void);
void dv_CreatePixelShader(void);
void dv_CreateGeometryShader(void);
void dv_CreateInputLayout(void);
void dv_CreateQuery(void);
void ffx_query_getdata(uint32_t q, uint32_t data, uint32_t size);
void ffx_child_GetDevice(void);           /* ID3D11DeviceChild::GetDevice */

/* ---------------------------------------------------------------- device and context */
typedef struct ffx_device ffx_device;
typedef struct ffx_context {
    ffx_obj obj;
    ffx_device *dev;
    ffx_view *rtv[8];
    ffx_view *dsv;
    uint32_t nrtv;
    float vp[16][6];        /* x, y, w, h, min depth, max depth */
    uint32_t nvp;
    int32_t scissor[16][4];
    uint32_t nscissor;
    ffx_layout *layout;
    struct { ffx_buffer *b; uint32_t stride, off; } vb[16];
    ffx_buffer *ib;
    uint32_t ibfmt, iboff, topology;
    ffx_shader *sh[SH_STAGES];
    ffx_buffer *cb[SH_STAGES][14];
    ffx_view *srv[SH_STAGES][32];
    ffx_state *samp[SH_STAGES][16];
    ffx_state *blend, *depth, *raster;
    float blend_factor[4];
    uint32_t sample_mask, stencil_ref;
    uint64_t draws;
} ffx_context;

struct ffx_device {
    ffx_obj obj;
    uint32_t feature_level, flags, max_latency;
    ffx_context *ctx;
};

ffx_device *ffx_d3d11_device(void);

/* ---------------------------------------------------------------- draws (d3d11_draw.c) */
enum { DRAW, DRAW_INDEXED, DRAW_INSTANCED, DRAW_INDEXED_INSTANCED };
int ffx_draw_defer_clear(ffx_view *v, const VkClearValue *val, VkImageAspectFlags a, const VkImageSubresourceRange *r);   /* 1: the next pass does it (FFX_CLEAR_LOAD) */
void ffx_draw(ffx_context *c, int kind, uint32_t count, uint32_t instances, uint32_t first, int32_t base, uint32_t first_inst);
void ffx_shader_destroyed(ffx_shader *s);
uint32_t ffx_d3d11_context_vtable(void);       /* d3d11_context.c */

/* ---------------------------------------------------------------- dxgi.c */
void ffx_dxgi_register(void);
uint32_t ffx_dxgi_adapter(void);               /* the one adapter's guest face (IDXGIAdapter1) */
uint32_t ffx_dxgi_factory(void);
uint32_t ffx_dxgi_swapchain_new(uint32_t desc);  /* from a DXGI_SWAP_CHAIN_DESC: the swap chain's guest face */
#endif
