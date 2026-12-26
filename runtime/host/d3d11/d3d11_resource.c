/* d3d11_resource.c - textures and their views. See docs/d3d11.md. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "d3d11_int.h"

static uint32_t g_vt_tex2d, g_vt_rtv;

void ffx_child_GetDevice(void) {                          /* (this, &device) */
    ffx_device *d = ffx_d3d11_device();
    if (A32(1)) { MEM32(A32(1)) = ffx_obj_guest(&d->obj, 0); d->obj.refs++; }
    RET(0, 2);
}

static int is_typeless(uint32_t f) {
    static const uint8_t k[] = { 1, 5, 9, 15, 23, 27, 33, 39, 44, 48, 53, 60, 70, 73, 76, 79, 82, 90, 92 };
    for (size_t i = 0; i < sizeof k; i++) if (k[i] == f) return 1;
    return 0;
}

/* ---------------------------------------------------------------- upload */
/* Copy subresources from guest memory into the image: subs[i] = { guest ptr, row pitch }, in
 * D3D's order (mip fastest, then array slice). */
static void upload(ffx_texture *t, const uint32_t (*subs)[2], uint32_t first_layer, uint32_t nlayers) {
    VkDeviceSize total = 0;
    for (uint32_t l = 0; l < nlayers; l++)
        for (uint32_t m = 0; m < t->mips; m++) {
            uint32_t lw = t->w >> m ? t->w >> m : 1, lh = t->h >> m ? t->h >> m : 1, row, rows;
            if (t->decoded_bytes) row = lw * t->decoded_bytes, rows = lh;
            else ffx_format_pitch(t->f, lw, lh, &row, &rows);
            total += ((VkDeviceSize)row * rows + 15) & ~(VkDeviceSize)15;
        }
    VkBuffer buf;
    VkDeviceSize base;
    uint8_t *map = ffx_vk_staging(total, &buf, &base);
    if (!map) hle_fatal("[d3d11] no staging memory for a %ux%u texture", t->w, t->h);
    VkBufferImageCopy *reg = (VkBufferImageCopy *)calloc((size_t)nlayers * t->mips, sizeof *reg);
    VkDeviceSize off = 0;
    uint32_t n = 0;
    for (uint32_t l = 0; l < nlayers; l++)
        for (uint32_t m = 0; m < t->mips; m++, n++) {
            uint32_t lw = t->w >> m ? t->w >> m : 1, lh = t->h >> m ? t->h >> m : 1, row, rows;
            const uint8_t *src = (const uint8_t *)hle_ptr(subs[n][0]);
            uint32_t pitch = subs[n][1];
            if (t->decoded_bytes) {
                ffx_bc_decode(t->dxgi, src, pitch, lw, lh, map + off);
                row = lw * t->decoded_bytes, rows = lh;
            } else {
                ffx_format_pitch(t->f, lw, lh, &row, &rows);
                if (!pitch) pitch = row;
                for (uint32_t y = 0; y < rows; y++) memcpy(map + off + (VkDeviceSize)y * row, src + (size_t)y * pitch, row);
            }
            reg[n].bufferOffset = base + off;
            reg[n].imageSubresource = (VkImageSubresourceLayers){ t->aspect & ~(VkImageAspectFlags)VK_IMAGE_ASPECT_STENCIL_BIT, m, first_layer + l, 1 };
            reg[n].imageExtent = (VkExtent3D){ lw, lh, 1 };
            off += ((VkDeviceSize)row * rows + 15) & ~(VkDeviceSize)15;
        }
    ffx_split_why = 2;
    VkCommandBuffer cmd = ffx_vk_cmd();
    ffx_vk_barrier(cmd);
    vkCmdCopyBufferToImage(cmd, buf, t->img, VK_IMAGE_LAYOUT_GENERAL, n, reg);
    ffx_vk_barrier(cmd);
    free(reg);
}

/* ---------------------------------------------------------------- ID3D11Texture2D */
static void tx_GetType(void) { if (A32(1)) MEM32(A32(1)) = FFX_OBJ(ffx_texture, A32(0))->dim; RET(0, 2); }
static void tx_SetEvictionPriority(void) { RET(0, 2); }
static void tx_GetEvictionPriority(void) { RET(0, 1); }
static void tx_GetDesc(void) { memcpy(APTR(1), FFX_OBJ(ffx_texture, A32(0))->desc, 44); RET(0, 2); }

static const win32hle_shim k_tex2d_impl[] = {
    FFX_IUNKNOWN, FFX_PRIVDATA,
    { "GetDevice",             ffx_child_GetDevice },
    { "GetType",               tx_GetType },
    { "SetEvictionPriority",   tx_SetEvictionPriority },
    { "GetEvictionPriority",   tx_GetEvictionPriority },
    { "GetDesc",               tx_GetDesc },
    { 0, 0 }
};

static void tex_destroy(ffx_obj *o) {
    ffx_texture *t = (ffx_texture *)o;
    if (t->img) ffx_vk_defer_image(t->img, &t->mem);
}

/* FFX_MSAA=n: the most samples a texture gets (default 1). The game makes its 1080p scene 8x
   multisampled whatever GameSetting.ini says; on the Thor's tiled GPU each of the frame's render
   passes then stores and reloads 66 MB, the biggest part of the heat. 1 makes every target plain
   (the game's resolves become copies, its multisampled reads plain loads: dxbc.c). */
int ffx_msaa_max(void) {
    static int m = -1;
    if (m < 0) {
        const char *e = getenv("FFX_MSAA");
        m = e && *e ? atoi(e) : 1;
        m = m >= 8 ? 8 : m >= 4 ? 4 : m >= 2 ? 2 : 1;
        fprintf(stderr, "[d3d11] multisampling at most %dx (FFX_MSAA)\n", m);
    }
    return m;
}
ffx_texture *ffx_texture_new2d(const uint32_t *desc, uint32_t init) {
    if (!g_vt_tex2d) g_vt_tex2d = ffx_vtable("ID3D11Texture2D", k_ID3D11Texture2D, k_tex2d_impl);
    if (ffx_vk_init()) hle_fatal("[d3d11] no Vulkan device");
    ffx_texture *t = (ffx_texture *)ffx_obj_new("Texture2D", sizeof *t);
    memcpy(t->desc, desc, 44);
    if (t->desc[5] > (uint32_t)ffx_msaa_max()) t->desc[5] = (uint32_t)ffx_msaa_max(), t->desc[6] = 0;
    desc = t->desc;
    t->dim = DIM_TEX2D;
    t->w = desc[0], t->h = desc[1], t->d = 1, t->mips = desc[2], t->layers = desc[3] ? desc[3] : 1;
    t->dxgi = desc[4], t->usage = desc[7], t->bind = desc[8], t->cpu = desc[9], t->misc = desc[10];
    if (!t->mips) {                                         /* the whole chain */
        uint32_t m = 1, s = t->w > t->h ? t->w : t->h;
        while (s > 1) s >>= 1, m++;
        t->mips = m, t->desc[2] = m;
    }
    t->f = ffx_format_of(t->dxgi);
    if (!t->f) hle_fatal("[d3d11] texture format %u not written yet", t->dxgi);
    if (t->usage == 3) hle_fatal("[d3d11] staging textures not written yet (%ux%u format %u)", t->w, t->h, t->dxgi);
    t->vkfmt = t->f->vk;
    t->aspect = VK_IMAGE_ASPECT_COLOR_BIT;
    if (t->f->block && !g_vk.bc) t->vkfmt = ffx_bc_target(t->dxgi, &t->decoded_bytes);
    if ((t->bind & 0x40) || t->f->depth) {                  /* D3D11_BIND_DEPTH_STENCIL */
        if (t->dxgi == 39) t->vkfmt = VK_FORMAT_D32_SFLOAT;
        if (t->dxgi == 53) t->vkfmt = VK_FORMAT_D16_UNORM;
        if (t->vkfmt == VK_FORMAT_D24_UNORM_S8_UINT) {
            VkFormatProperties fp;
            vkGetPhysicalDeviceFormatProperties(g_vk.phys, VK_FORMAT_D24_UNORM_S8_UINT, &fp);
            if (!(fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)) t->vkfmt = VK_FORMAT_D32_SFLOAT_S8_UINT;
        }
        t->aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
        if (t->vkfmt == VK_FORMAT_D24_UNORM_S8_UINT || t->vkfmt == VK_FORMAT_D32_SFLOAT_S8_UINT) t->aspect |= VK_IMAGE_ASPECT_STENCIL_BIT;
    }
    VkImageUsageFlags use = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (t->bind & 0x08) use |= VK_IMAGE_USAGE_SAMPLED_BIT;
    if (t->bind & 0x20) use |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    if (t->bind & 0x40) use |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    if (t->bind & 0x80) use |= VK_IMAGE_USAGE_STORAGE_BIT;
    if (getenv("FFX_MSAA_TRACE")) fprintf(stderr, "[msaa] tex %ux%u mips %u layers %u fmt %u samples %u q %u bind %X\n",
                                       desc[0], desc[1], desc[2], desc[3], desc[4], desc[5], desc[6], desc[8]);
    VkImageCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = t->vkfmt,
        .extent = { t->w, t->h, 1 }, .mipLevels = t->mips, .arrayLayers = t->layers,
        .samples = desc[5] > 1 ? (VkSampleCountFlagBits)desc[5] : VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL, .usage = use, .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
    };
    if (t->misc & 0x4) ci.flags |= VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;        /* D3D11_RESOURCE_MISC_TEXTURECUBE */
    if (is_typeless(t->dxgi) && !t->f->depth && !(t->bind & 0x40)) ci.flags |= VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT;
    if (ffx_vk_image(&ci, &t->img, &t->mem)) hle_fatal("[d3d11] no image for a %ux%u texture (format %u)", t->w, t->h, t->dxgi);
    t->obj.destroy = tex_destroy;
    static const unsigned char *const iids[] = { IID_ID3D11Texture2D_b, IID_ID3D11Resource_b, IID_ID3D11DeviceChild_b, 0 };
    ffx_obj_face(&t->obj, g_vt_tex2d, iids);
    if (init) {
        uint32_t n = t->mips * t->layers;
        uint32_t (*subs)[2] = (uint32_t (*)[2])malloc(n * sizeof *subs);
        for (uint32_t i = 0; i < n; i++) subs[i][0] = MEM32(init + 12 * i), subs[i][1] = MEM32(init + 12 * i + 4);
        upload(t, (const uint32_t (*)[2])subs, 0, t->layers);
        free(subs);
    }
    return t;
}
uint32_t ffx_texture_guest(ffx_texture *t) { return ffx_obj_guest(&t->obj, 0); }

void dv_CreateTexture2D(void) {                            /* (this, &desc, init, &texture) */
    uint32_t desc[11];
    memcpy(desc, APTR(1), 44);
    if (!A32(3)) RET(S_FALSE_D3D, 4);                       /* a check of the description only */
    ffx_texture *t = ffx_texture_new2d(desc, A32(2));
    MEM32(A32(3)) = ffx_texture_guest(t);
    RET(S_OK, 4);
}

/* ---------------------------------------------------------------- views */
static void vw_GetResource(void) {                        /* (this, &resource) */
    ffx_view *v = FFX_OBJ(ffx_view, A32(0));
    ffx_obj *r = v->tex ? &v->tex->obj : &v->buf->obj;
    ffx_obj_addref(r);
    if (A32(1)) MEM32(A32(1)) = ffx_obj_guest(r, 0);
    RET(0, 2);
}
static void vw_GetDesc(void) {
    ffx_view *v = FFX_OBJ(ffx_view, A32(0));
    memcpy(APTR(1), v->desc, v->kind == 2 ? 20 : v->kind == 3 ? 24 : 24);
    RET(0, 2);
}
static const win32hle_shim k_rtv_impl[] = {
    FFX_IUNKNOWN, FFX_PRIVDATA,
    { "GetDevice",   ffx_child_GetDevice },
    { "GetResource", vw_GetResource },
    { "GetDesc",     vw_GetDesc },
    { 0, 0 }
};
static void view_destroy(ffx_obj *o) {
    ffx_view *v = (ffx_view *)o;
    if (v->view) ffx_vk_defer_view(v->view);
    ffx_obj_release(v->tex ? &v->tex->obj : &v->buf->obj);
}

static VkImageView make_view(ffx_view *out, ffx_texture *t, uint32_t dxgi, VkImageAspectFlags aspect, uint32_t mip, uint32_t nmips,
                             uint32_t layer, uint32_t nlayers, VkImageViewType type) {
    VkFormat fmt = t->vkfmt;
    if (dxgi && dxgi != t->dxgi && !t->decoded_bytes && !t->f->depth) {
        const ffx_format *f = ffx_format_of(dxgi);
        if (f) fmt = f->vk;
    }
    VkImageViewCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = t->img, .viewType = type, .format = fmt,
        .subresourceRange = { aspect, mip, nmips, layer, nlayers },
    };
    VkImageView v = VK_NULL_HANDLE;
    VkResult r = vkCreateImageView(g_vk.dev, &ci, NULL, &v);
    if (r != VK_SUCCESS) hle_fatal("[d3d11] vkCreateImageView: %d (format %d)", (int)r, (int)fmt);
    out->vkfmt = fmt, out->vtype = type;
    return v;
}

void dv_CreateRenderTargetView(void) {                     /* (this, resource, &desc, &view) */
    if (!g_vt_rtv) g_vt_rtv = ffx_vtable("ID3D11RenderTargetView", k_ID3D11RenderTargetView, k_rtv_impl);
    ffx_texture *t = FFX_OBJ(ffx_texture, A32(1));
    if (!t || t->dim != DIM_TEX2D) hle_fatal("[d3d11] CreateRenderTargetView on a resource that is not a 2D texture yet");
    if (!A32(3)) RET(S_FALSE_D3D, 4);
    ffx_view *v = (ffx_view *)ffx_obj_new("RenderTargetView", sizeof *v);
    v->kind = 2;
    v->tex = t;
    ffx_obj_addref(&t->obj);
    v->nmips = 1, v->nlayers = 1;
    if (A32(2)) {
        memcpy(v->desc, APTR(2), 20);
        v->dxgi = v->desc[0];
        uint32_t dim = v->desc[1];
        v->mip = v->desc[2];
        if (dim == 5) v->layer = v->desc[3], v->nlayers = v->desc[4];          /* TEXTURE2DARRAY */
        else if (dim == 7) v->layer = v->desc[2], v->nlayers = v->desc[3], v->mip = 0;   /* TEXTURE2DMSARRAY */
        else if (dim == 6) v->mip = 0;                                         /* TEXTURE2DMS */
    } else {
        v->desc[0] = t->dxgi, v->desc[1] = t->desc[5] > 1 ? 6 : 4;
        v->dxgi = t->dxgi;
    }
    if (!v->dxgi) v->dxgi = t->dxgi;
    v->view = make_view(v, t, v->dxgi, VK_IMAGE_ASPECT_COLOR_BIT, v->mip, 1, v->layer, v->nlayers,
                        v->nlayers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D);
    v->obj.destroy = view_destroy;
    static const unsigned char *const iids[] = { IID_ID3D11RenderTargetView_b, IID_ID3D11View_b, IID_ID3D11DeviceChild_b, 0 };
    ffx_obj_face(&v->obj, g_vt_rtv, iids);
    MEM32(A32(3)) = ffx_obj_guest(&v->obj, 0);
    RET(S_OK, 4);
}

/* ---------------------------------------------------------------- one subresource's texels */
/* Copy a w x h region at (x, y) of mip/layer from host memory (rows `pitch` apart). */
static void upload_region(ffx_texture *t, uint32_t mip, uint32_t layer, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                          const uint8_t *src, uint32_t pitch) {
    if (!t->img || !w || !h) return;
    uint32_t row, rows;
    if (t->decoded_bytes) row = w * t->decoded_bytes, rows = h;
    else ffx_format_pitch(t->f, w, h, &row, &rows);
    VkBuffer buf;
    VkDeviceSize base;
    uint8_t *map = ffx_vk_staging((VkDeviceSize)row * rows, &buf, &base);
    if (!map) hle_fatal("[d3d11] no staging memory");
    if (t->decoded_bytes) ffx_bc_decode(t->dxgi, src, pitch, w, h, map);
    else for (uint32_t r = 0; r < rows; r++) memcpy(map + (size_t)r * row, src + (size_t)r * pitch, row);
    VkBufferImageCopy reg = {
        .bufferOffset = base,
        .imageSubresource = { t->aspect & ~(VkImageAspectFlags)VK_IMAGE_ASPECT_STENCIL_BIT, mip, layer, 1 },
        .imageOffset = { (int32_t)x, (int32_t)y, 0 }, .imageExtent = { w, h, 1 },
    };
    ffx_split_why = 2;
    VkCommandBuffer cmd = ffx_vk_cmd();
    ffx_vk_barrier(cmd);
    vkCmdCopyBufferToImage(cmd, buf, t->img, VK_IMAGE_LAYOUT_GENERAL, 1, &reg);
    ffx_vk_barrier(cmd);
}

/* ---------------------------------------------------------------- shader resource and depth views */
static uint32_t g_vt_srv, g_vt_dsv;
static const win32hle_shim k_srv_impl[] = {
    FFX_IUNKNOWN, FFX_PRIVDATA,
    { "GetDevice",   ffx_child_GetDevice },
    { "GetResource", vw_GetResource },
    { "GetDesc",     vw_GetDesc },
    { 0, 0 }
};

/* D3D's depth formats seen through a shader: the depth aspect */
static int depth_read_format(uint32_t f) { return f == 41 || f == 46 || f == 39 || f == 56 || f == 53; }

void dv_CreateShaderResourceView(void) {                   /* (this, resource, &desc, &view) */
    if (!g_vt_srv) g_vt_srv = ffx_vtable("ID3D11ShaderResourceView", k_ID3D11ShaderResourceView, k_srv_impl);
    ffx_obj *o = ffx_obj_of(A32(1));
    if (!o) RET(E_INVALIDARG, 4);
    if (!A32(3)) RET(S_FALSE_D3D, 4);
    ffx_view *v = (ffx_view *)ffx_obj_new("ShaderResourceView", sizeof *v);
    v->kind = 1;
    v->nmips = 1, v->nlayers = 1;
    if (((ffx_texture *)o)->dim == DIM_BUFFER) {
        v->buf = (ffx_buffer *)o;
        ffx_obj_addref(o);
        if (A32(2)) memcpy(v->desc, APTR(2), 24);
        if (!A32(2)) v->desc[0] = 0;                           /* no desc: the whole buffer, read as bytes are not; a blank instead */
    } else {
        ffx_texture *t = (ffx_texture *)o;
        if (t->dim != DIM_TEX2D) hle_fatal("[d3d11] SRV of a texture of dimension %u not written yet", t->dim);
        v->tex = t;
        ffx_obj_addref(o);
        VkImageViewType type = VK_IMAGE_VIEW_TYPE_2D;
        v->nmips = t->mips, v->nlayers = t->layers;
        if (A32(2)) {
            memcpy(v->desc, APTR(2), 24);
            v->dxgi = v->desc[0];
            uint32_t dim = v->desc[1];
            if (dim == 4 || dim == 9 || dim == 10) {           /* TEXTURE2D, TEXTURECUBE, TEXTURECUBEARRAY */
                v->mip = v->desc[2], v->nmips = v->desc[3];
                if (dim == 9) type = VK_IMAGE_VIEW_TYPE_CUBE, v->nlayers = 6;
                else v->nlayers = 1;
                if (dim == 10) type = VK_IMAGE_VIEW_TYPE_CUBE_ARRAY, v->layer = v->desc[4] * 6, v->nlayers = v->desc[5] * 6;
            } else if (dim == 5) {                              /* TEXTURE2DARRAY */
                v->mip = v->desc[2], v->nmips = v->desc[3], v->layer = v->desc[4], v->nlayers = v->desc[5];
                type = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
            } else if (dim == 6) v->mip = 0, v->nmips = 1, v->nlayers = 1;          /* TEXTURE2DMS */
            else hle_fatal("[d3d11] SRV dimension %u not written yet", dim);
        } else {
            v->desc[0] = t->dxgi, v->desc[1] = (t->misc & 4) ? 9 : t->layers > 1 ? 5 : 4;
            v->desc[2] = 0, v->desc[3] = t->mips;
            if (t->misc & 4) type = VK_IMAGE_VIEW_TYPE_CUBE, v->nlayers = 6;
            else if (t->layers > 1) type = VK_IMAGE_VIEW_TYPE_2D_ARRAY, v->desc[4] = 0, v->desc[5] = t->layers;
            v->dxgi = t->dxgi;
        }
        if (!v->dxgi) v->dxgi = t->dxgi;
        if (v->nmips == ~0u || v->mip + v->nmips > t->mips) v->nmips = t->mips - v->mip;
        VkImageAspectFlags a = VK_IMAGE_ASPECT_COLOR_BIT;
        if (t->aspect & VK_IMAGE_ASPECT_DEPTH_BIT) a = v->dxgi == 47 ? VK_IMAGE_ASPECT_STENCIL_BIT : VK_IMAGE_ASPECT_DEPTH_BIT;
        (void)depth_read_format;
        v->view = make_view(v, t, v->dxgi, a, v->mip, v->nmips, v->layer, v->nlayers, type);
    }
    v->obj.destroy = view_destroy;
    static const unsigned char *const iids[] = { IID_ID3D11ShaderResourceView_b, IID_ID3D11View_b, IID_ID3D11DeviceChild_b, 0 };
    ffx_obj_face(&v->obj, g_vt_srv, iids);
    MEM32(A32(3)) = ffx_obj_guest(&v->obj, 0);
    RET(S_OK, 4);
}

static const win32hle_shim k_dsv_impl[] = {
    FFX_IUNKNOWN, FFX_PRIVDATA,
    { "GetDevice",   ffx_child_GetDevice },
    { "GetResource", vw_GetResource },
    { "GetDesc",     vw_GetDesc },
    { 0, 0 }
};
void dv_CreateDepthStencilView(void) {                     /* (this, resource, &desc, &view) */
    if (!g_vt_dsv) g_vt_dsv = ffx_vtable("ID3D11DepthStencilView", k_ID3D11DepthStencilView, k_dsv_impl);
    ffx_texture *t = FFX_OBJ(ffx_texture, A32(1));
    if (!t || t->dim != DIM_TEX2D) hle_fatal("[d3d11] CreateDepthStencilView on a resource that is not a 2D texture");
    if (!A32(3)) RET(S_FALSE_D3D, 4);
    ffx_view *v = (ffx_view *)ffx_obj_new("DepthStencilView", sizeof *v);
    v->kind = 3, v->tex = t, v->nmips = 1, v->nlayers = 1;
    ffx_obj_addref(&t->obj);
    if (A32(2)) {
        memcpy(v->desc, APTR(2), 24);
        uint32_t dim = v->desc[1];
        if (dim == 3) v->mip = v->desc[3];                              /* TEXTURE2D: Format, Dim, Flags, MipSlice */
        else if (dim == 4) v->mip = v->desc[3], v->layer = v->desc[4], v->nlayers = v->desc[5];
        else if (dim == 6) v->layer = v->desc[3], v->nlayers = v->desc[4];
    } else v->desc[0] = t->dxgi, v->desc[1] = t->desc[5] > 1 ? 5 : 3;
    v->dxgi = v->desc[0] ? v->desc[0] : t->dxgi;
    v->view = make_view(v, t, 0, t->aspect, v->mip, 1, v->layer, v->nlayers,
                        v->nlayers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D);
    v->obj.destroy = view_destroy;
    static const unsigned char *const iids[] = { IID_ID3D11DepthStencilView_b, IID_ID3D11View_b, IID_ID3D11DeviceChild_b, 0 };
    ffx_obj_face(&v->obj, g_vt_dsv, iids);
    MEM32(A32(3)) = ffx_obj_guest(&v->obj, 0);
    RET(S_OK, 4);
}

/* ---------------------------------------------------------------- buffers */
static uint32_t g_vt_buffer;
static void bf_GetType(void) { if (A32(1)) MEM32(A32(1)) = DIM_BUFFER; RET(0, 2); }
static void bf_GetDesc(void) { memcpy(APTR(1), FFX_OBJ(ffx_buffer, A32(0))->desc, 24); RET(0, 2); }
static const win32hle_shim k_buffer_impl[] = {
    FFX_IUNKNOWN, FFX_PRIVDATA,
    { "GetDevice",             ffx_child_GetDevice },
    { "GetType",               bf_GetType },
    { "SetEvictionPriority",   tx_SetEvictionPriority },
    { "GetEvictionPriority",   tx_GetEvictionPriority },
    { "GetDesc",               bf_GetDesc },
    { 0, 0 }
};
static void buffer_destroy(ffx_obj *o) {
    ffx_buffer *b = (ffx_buffer *)o;
    if (b->buf) ffx_vk_defer_buffer(b->buf, &b->mem);
    if (b->shadow) hle_heap_free(hle_ptr(b->shadow));
}

void dv_CreateBuffer(void) {                               /* (this, &desc, init, &buffer) */
    if (!g_vt_buffer) g_vt_buffer = ffx_vtable("ID3D11Buffer", k_ID3D11Buffer, k_buffer_impl);
    if (!A32(3)) RET(S_FALSE_D3D, 4);
    ffx_buffer *b = (ffx_buffer *)ffx_obj_new("Buffer", sizeof *b);
    memcpy(b->desc, APTR(1), 24);
    b->dim = DIM_BUFFER;
    b->size = b->desc[0], b->usage = b->desc[1], b->bind = b->desc[2], b->cpu = b->desc[3];
    /* the contents live in guest memory (what Map hands out); the GPU's copy follows at a draw */
    b->shadow = hle_va(hle_heap_alloc((b->size + 15) & ~15u, 1));
    if (A32(2)) memcpy(hle_ptr(b->shadow), hle_ptr(MEM32(A32(2))), b->size);
    else memset(hle_ptr(b->shadow), 0, b->size);
    b->dirty_lo = 0, b->dirty_hi = b->size;
    b->obj.destroy = buffer_destroy;
    static const unsigned char *const iids[] = { IID_ID3D11Buffer_b, IID_ID3D11Resource_b, IID_ID3D11DeviceChild_b, 0 };
    ffx_obj_face(&b->obj, g_vt_buffer, iids);
    MEM32(A32(3)) = ffx_obj_guest(&b->obj, 0);
    RET(S_OK, 4);
}

/* ---------------------------------------------------------------- Map, Unmap, UpdateSubresource */
static uint32_t g_map_sub;           /* the subresource last mapped (one map at a time is what games do) */

void ffx_resource_map(uint32_t res, uint32_t sub, uint32_t type, uint32_t mapped) {
    ffx_obj *o = ffx_obj_of(res);
    if (!o) hle_fatal("[d3d11] Map of no resource (%08X)", res);
    if (((ffx_texture *)o)->dim == DIM_BUFFER) {
        ffx_buffer *b = (ffx_buffer *)o;
        b->last_map = type;
        MEM32(mapped) = b->shadow, MEM32(mapped + 4) = b->size, MEM32(mapped + 8) = b->size;
        return;
    }
    ffx_texture *t = (ffx_texture *)o;
    uint32_t mip = sub % t->mips;
    uint32_t lw = t->w >> mip ? t->w >> mip : 1, lh = t->h >> mip ? t->h >> mip : 1, row, rows;
    ffx_format_pitch(t->f, lw, lh, &row, &rows);
    if (!t->shadow || t->shadow_slice < row * rows) {
        if (t->shadow) hle_heap_free(hle_ptr(t->shadow));
        t->shadow = hle_va(hle_heap_alloc(row * rows + 16, 1));
        t->shadow_slice = row * rows;
    }
    if (type == 1 || type == 3) fprintf(stderr, "[d3d11] Map for reading a texture: contents not read back yet\n");
    t->shadow_pitch = row;
    g_map_sub = sub;
    MEM32(mapped) = t->shadow, MEM32(mapped + 4) = row, MEM32(mapped + 8) = row * rows;
}

void ffx_resource_unmap(uint32_t res, uint32_t sub) {
    ffx_obj *o = ffx_obj_of(res);
    if (!o) return;
    if (((ffx_texture *)o)->dim == DIM_BUFFER) {
        ffx_buffer *b = (ffx_buffer *)o;
        b->dirty_lo = 0, b->dirty_hi = b->size;
        return;
    }
    ffx_texture *t = (ffx_texture *)o;
    uint32_t mip = sub % t->mips, layer = sub / t->mips;
    uint32_t lw = t->w >> mip ? t->w >> mip : 1, lh = t->h >> mip ? t->h >> mip : 1;
    if (t->img) upload_region(t, mip, layer, 0, 0, lw, lh, (const uint8_t *)hle_ptr(t->shadow), t->shadow_pitch);
}

void ffx_resource_update(uint32_t res, uint32_t sub, uint32_t box, uint32_t data, uint32_t pitch, uint32_t slice) {
    (void)slice;
    ffx_obj *o = ffx_obj_of(res);
    if (!o || !data) return;
    if (((ffx_texture *)o)->dim == DIM_BUFFER) {
        ffx_buffer *b = (ffx_buffer *)o;
        uint32_t lo = 0, hi = b->size;
        if (box) lo = MEM32(box), hi = MEM32(box + 12);              /* D3D11_BOX left, right (bytes) */
        if (hi > b->size) hi = b->size;
        if (lo < hi) memcpy((uint8_t *)hle_ptr(b->shadow) + lo, hle_ptr(data), hi - lo);
        if (b->dirty_lo >= b->dirty_hi) b->dirty_lo = lo, b->dirty_hi = hi;
        else { if (lo < b->dirty_lo) b->dirty_lo = lo; if (hi > b->dirty_hi) b->dirty_hi = hi; }
        return;
    }
    ffx_texture *t = (ffx_texture *)o;
    uint32_t mip = sub % t->mips, layer = sub / t->mips;
    uint32_t lw = t->w >> mip ? t->w >> mip : 1, lh = t->h >> mip ? t->h >> mip : 1;
    uint32_t x = 0, y = 0, w = lw, h = lh;
    if (box) x = MEM32(box), y = MEM32(box + 4), w = MEM32(box + 12) - x, h = MEM32(box + 16) - y;
    upload_region(t, mip, layer, x, y, w, h, (const uint8_t *)hle_ptr(data), pitch);
}
