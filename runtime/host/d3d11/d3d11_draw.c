/* d3d11_draw.c - D3D11 draws on Vulkan: shaders (dxbc.c), pipelines made from the bound state
 * and cached, the render targets as dynamic rendering, and per draw a descriptor set and the
 * vertex, index and constant data.
 *
 * Buffer data: constant buffers, and DYNAMIC vertex and index buffers, are copied from their
 * guest shadow into this frame's ring (host-visible memory the GPU reads where it lies) when
 * they changed or the copy is from an older frame. DEFAULT and IMMUTABLE vertex and index
 * buffers live in device memory, uploaded when they change. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <pthread.h>
#include "d3d11_int.h"
#include "dxbc.h"

struct ffx_spirv_info { ffx_spirv s; };

static int g_log_draws = -1;
static void warn_once(const char *what) {
    static const char *told[64];
    for (int i = 0; i < 64; i++) { if (told[i] == what) return; if (!told[i]) { told[i] = what; break; } }
    fprintf(stderr, "[draw] %s\n", what);
}

/* ---------------------------------------------------------------- shaders */
uint64_t ffx_stat_pipe_ns, ffx_stat_shader_ns;          /* FFX_STATS: time making pipelines and shaders, this second */
int ffx_stat_newpipes, ffx_stat_newshaders;
static uint64_t mono_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec; }
static int shader_make(ffx_shader *s);
static int shader_ready(ffx_shader *s) {
    if (s->spv_state) return s->spv_state > 0;
    uint64_t t0 = mono_ns();
    int ok = shader_make(s);
    ffx_stat_shader_ns += mono_ns() - t0, ffx_stat_newshaders++;
    return ok;
}
static int shader_make(ffx_shader *s) {
    s->spv = (struct ffx_spirv_info *)calloc(1, sizeof *s->spv);
    char err[256];
    if (ffx_dxbc_to_spirv(s->code, s->len, &s->spv->s, err, sizeof err)) {
        fprintf(stderr, "[draw] shader %016llx not translated: %s\n", (unsigned long long)s->hash, err);
        s->spv_state = -1;
        return 0;
    }
    VkShaderModuleCreateInfo ci = { .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
                                    .codeSize = s->spv->s.nwords * 4u, .pCode = s->spv->s.code };
    VkResult r = vkCreateShaderModule(g_vk.dev, &ci, NULL, &s->mod);
    ffx_spirv_free(&s->spv->s);
    if (r != VK_SUCCESS) { fprintf(stderr, "[draw] vkCreateShaderModule: %d\n", (int)r); s->spv_state = -1; return 0; }
    s->spv_state = 1;
    return 1;
}
/* A pixel shader without its nearly transparent pixels. The game marks hair, lashes and leaves with alpha to
 * coverage: a see-through pixel then covers no sample and leaves the depth alone. With one sample such draws
 * blend instead (make_pipeline), and their see-through pixels must not hide what is drawn behind them later
 * (Yuna's blue eye, behind her fringe, was black). FFX_ALPHA_CUT: the least alpha kept; 0 turns this off. */
static float alpha_cut(void) {
    static float cut = -1.f;
    if (cut < 0.f) { const char *e = getenv("FFX_ALPHA_CUT"); cut = e && *e ? (float)atof(e) : 0.25f; if (!(cut >= 0.f && cut <= 1.f)) cut = 0.25f; }
    return cut;
}
static VkShaderModule shader_cut(ffx_shader *s) {
    if (!s->cut_state && alpha_cut() > 0.f) {
        ffx_spirv sp;
        char err[256];
        s->cut_state = -1;
        if (ffx_dxbc_to_spirv_cut(s->code, s->len, alpha_cut(), &sp, err, sizeof err) == 0) {
            VkShaderModuleCreateInfo ci = { .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = sp.nwords * 4u, .pCode = sp.code };
            if (vkCreateShaderModule(g_vk.dev, &ci, NULL, &s->mod_cut) == VK_SUCCESS) s->cut_state = 1;
            else s->mod_cut = VK_NULL_HANDLE;
            ffx_spirv_free(&sp);
        }
    }
    return s->cut_state > 0 ? s->mod_cut : s->mod;
}
void ffx_shader_destroyed(ffx_shader *s) {
    if (s->mod_cut) vkDestroyShaderModule(g_vk.dev, s->mod_cut, NULL);
    s->mod_cut = VK_NULL_HANDLE, s->cut_state = 0;
    if (s->mod) vkDestroyShaderModule(g_vk.dev, s->mod, NULL);    /* pipelines made from it stay good */
    free(s->spv);
    s->mod = VK_NULL_HANDLE, s->spv = NULL;
}

/* ---------------------------------------------------------------- samplers */
static VkSamplerAddressMode address(uint32_t a) {
    switch (a) { case 1: return VK_SAMPLER_ADDRESS_MODE_REPEAT; case 2: return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
                 case 4: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER; case 5: return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
                 default: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; }
}
static VkSampler make_sampler(const uint8_t *d) {               /* D3D11_SAMPLER_DESC */
    uint32_t w[13];
    memcpy(w, d, 52);
    float bias, border[4], minlod, maxlod;
    memcpy(&bias, &w[4], 4), memcpy(border, &w[7], 16), memcpy(&minlod, &w[11], 4), memcpy(&maxlod, &w[12], 4);
    uint32_t f = w[0];
    VkSamplerCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .magFilter = (f & 0x04) ? VK_FILTER_LINEAR : VK_FILTER_NEAREST,
        .minFilter = (f & 0x10) ? VK_FILTER_LINEAR : VK_FILTER_NEAREST,
        .mipmapMode = (f & 0x01) ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST,
        .addressModeU = address(w[1]), .addressModeV = address(w[2]), .addressModeW = address(w[3]),
        .mipLodBias = bias, .minLod = minlod, .maxLod = maxlod > 1000.f ? VK_LOD_CLAMP_NONE : maxlod,
    };
    if ((f & 0x40) && g_vk.feat.samplerAnisotropy && w[5] > 1) {
        ci.anisotropyEnable = VK_TRUE;
        ci.maxAnisotropy = (float)w[5] < g_vk.props.limits.maxSamplerAnisotropy ? (float)w[5] : g_vk.props.limits.maxSamplerAnisotropy;
        ci.magFilter = ci.minFilter = VK_FILTER_LINEAR, ci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    }
    if (f & 0x80) ci.compareEnable = VK_TRUE, ci.compareOp = (VkCompareOp)(w[6] ? w[6] - 1 : 0);
    int white = border[0] > 0.5f, opaque = border[3] > 0.5f;
    ci.borderColor = white ? VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE : opaque ? VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK : VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
    VkSampler s = VK_NULL_HANDLE;
    VkResult r = vkCreateSampler(g_vk.dev, &ci, NULL, &s);
    if (r != VK_SUCCESS) hle_fatal("[draw] vkCreateSampler: %d", (int)r);
    return s;
}

/* ---------------------------------------------------------------- stand-ins for what is not bound */
static struct {
    int ready;
    VkBuffer ubo, vb;
    ffx_mem ubo_mem, vb_mem;
    VkImageView view[8];       /* by VkImageViewType: 1D, 2D, 3D, cube, 1D array, 2D array, cube array */
    VkSampler sampler;
    VkBuffer tb;               /* a buffer texture's stand-in: 256 zero bytes, R32G32B32A32_SFLOAT */
    ffx_mem tb_mem;
    VkBufferView tb_view;
} g_dummy;
static void dummy_image(VkImageType type, uint32_t layers, VkImageCreateFlags flags, const VkImageViewType *views, int nviews) {
    VkImageCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .flags = flags, .imageType = type, .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = { 1, 1, 1 }, .mipLevels = 1, .arrayLayers = layers, .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL, .usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
    };
    VkImage img;
    ffx_mem mem;
    if (ffx_vk_image(&ci, &img, &mem)) hle_fatal("[draw] stand-in image");
    VkClearColorValue zero = { { 0, 0, 0, 0 } };
    VkImageSubresourceRange all = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, layers };
    vkCmdClearColorImage(ffx_vk_cmd(), img, VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &all);
    for (int i = 0; i < nviews; i++) {
        uint32_t n = views[i] == VK_IMAGE_VIEW_TYPE_CUBE ? 6 : views[i] == VK_IMAGE_VIEW_TYPE_CUBE_ARRAY ? 6 : 1;
        VkImageViewCreateInfo vi = { .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = img, .viewType = views[i],
                                     .format = VK_FORMAT_R8G8B8A8_UNORM, .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, n } };
        vkCreateImageView(g_vk.dev, &vi, NULL, &g_dummy.view[views[i]]);
    }
}
static void dummies(void) {
    if (g_dummy.ready) return;
    g_dummy.ready = 1;
    ffx_vk_buffer(65536, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                  &g_dummy.ubo, &g_dummy.ubo_mem);
    ffx_vk_buffer(256, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                  &g_dummy.vb, &g_dummy.vb_mem);
    VkCommandBuffer cmd = ffx_vk_cmd();
    vkCmdFillBuffer(cmd, g_dummy.ubo, 0, VK_WHOLE_SIZE, 0);
    vkCmdFillBuffer(cmd, g_dummy.vb, 0, VK_WHOLE_SIZE, 0);
    ffx_vk_buffer(256, VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                  &g_dummy.tb, &g_dummy.tb_mem);
    vkCmdFillBuffer(cmd, g_dummy.tb, 0, VK_WHOLE_SIZE, 0);
    VkBufferViewCreateInfo tvi = { .sType = VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO, .buffer = g_dummy.tb,
                                   .format = VK_FORMAT_R32G32B32A32_SFLOAT, .offset = 0, .range = VK_WHOLE_SIZE };
    vkCreateBufferView(g_vk.dev, &tvi, NULL, &g_dummy.tb_view);
    static const VkImageViewType v1[] = { VK_IMAGE_VIEW_TYPE_1D, VK_IMAGE_VIEW_TYPE_1D_ARRAY };
    static const VkImageViewType v2[] = { VK_IMAGE_VIEW_TYPE_2D, VK_IMAGE_VIEW_TYPE_2D_ARRAY };
    static const VkImageViewType v3[] = { VK_IMAGE_VIEW_TYPE_3D };
    static const VkImageViewType vc[] = { VK_IMAGE_VIEW_TYPE_CUBE, VK_IMAGE_VIEW_TYPE_CUBE_ARRAY };
    dummy_image(VK_IMAGE_TYPE_1D, 1, 0, v1, 2);
    dummy_image(VK_IMAGE_TYPE_2D, 1, 0, v2, 2);
    dummy_image(VK_IMAGE_TYPE_3D, 1, 0, v3, 1);
    dummy_image(VK_IMAGE_TYPE_2D, 6, VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT, vc, g_vk.feat.imageCubeArray ? 2 : 1);
    uint8_t lin[52] = { 0 };
    uint32_t w[13] = { 0x15, 3, 3, 3, 0, 1, 8, 0, 0, 0, 0, 0, 0x7F7FFFFF };   /* D3D11's default sampler */
    memcpy(lin, w, 52);
    g_dummy.sampler = make_sampler(lin);
    ffx_vk_barrier(cmd);
}
static VkImageViewType view_type_of(uint32_t dim) {
    switch (dim) {
    case 2: return VK_IMAGE_VIEW_TYPE_1D;
    case 7: return VK_IMAGE_VIEW_TYPE_1D_ARRAY;
    case 8: case 9: return VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    case 5: return VK_IMAGE_VIEW_TYPE_3D;
    case 6: return VK_IMAGE_VIEW_TYPE_CUBE;
    case 10: return VK_IMAGE_VIEW_TYPE_CUBE_ARRAY;
    default: return VK_IMAGE_VIEW_TYPE_2D;
    }
}

/* ---------------------------------------------------------------- pipeline layouts */
typedef struct { uint64_t key[3]; VkDescriptorSetLayout set; VkPipelineLayout layout; } layout_entry;
static layout_entry *g_layouts;
static int g_nlayouts;
static uint64_t stage_key(const ffx_spirv *s) {
    return s ? (uint64_t)s->cb_mask | (uint64_t)s->s_mask << 14 | (uint64_t)s->t_mask << 30 : 0;
}
/* the slots a shader reads as buffer textures (Buffer<T>): uniform texel buffers in Vulkan */
static uint32_t buffer_slots(const ffx_spirv *s) {
    uint32_t m = 0;
    for (uint32_t i = 0; s && i < 32; i++) if (((s->t_mask >> i) & 1) && s->t_dim[i] == 1) m |= 1u << i;
    return m;
}
static layout_entry *layout_for(const ffx_spirv *vs, const ffx_spirv *ps) {
    uint64_t k[3] = { stage_key(vs), stage_key(ps), (uint64_t)buffer_slots(vs) | (uint64_t)buffer_slots(ps) << 32 };
    for (int i = 0; i < g_nlayouts; i++)
        if (g_layouts[i].key[0] == k[0] && g_layouts[i].key[1] == k[1] && g_layouts[i].key[2] == k[2]) return &g_layouts[i];
    VkDescriptorSetLayoutBinding b[128];
    uint32_t n = 0;
    const ffx_spirv *st[2] = { vs, ps };
    for (uint32_t s = 0; s < 2; s++) {
        if (!st[s]) continue;
        VkShaderStageFlags flag = s ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
        for (uint32_t i = 0; i < 14; i++) if (st[s]->cb_mask & (1u << i))
            b[n++] = (VkDescriptorSetLayoutBinding){ FFX_BIND_CB(s, i), VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, flag, NULL };
        for (uint32_t i = 0; i < 16; i++) if (st[s]->s_mask & (1u << i))
            b[n++] = (VkDescriptorSetLayoutBinding){ FFX_BIND_S(s, i), VK_DESCRIPTOR_TYPE_SAMPLER, 1, flag, NULL };
        for (uint32_t i = 0; i < 32; i++) if (st[s]->t_mask & (1u << i))
            b[n++] = (VkDescriptorSetLayoutBinding){ FFX_BIND_T(s, i), st[s]->t_dim[i] == 1 ? VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER
                                                                     : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, flag, NULL };
    }
    g_layouts = (layout_entry *)realloc(g_layouts, (size_t)(g_nlayouts + 1) * sizeof *g_layouts);
    layout_entry *e = &g_layouts[g_nlayouts++];
    e->key[0] = k[0], e->key[1] = k[1], e->key[2] = k[2];
    VkDescriptorSetLayoutCreateInfo sci = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = n, .pBindings = b };
    VkResult r = vkCreateDescriptorSetLayout(g_vk.dev, &sci, NULL, &e->set);
    if (r != VK_SUCCESS) hle_fatal("[draw] vkCreateDescriptorSetLayout: %d", (int)r);
    VkPipelineLayoutCreateInfo pci = { .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &e->set };
    r = vkCreatePipelineLayout(g_vk.dev, &pci, NULL, &e->layout);
    if (r != VK_SUCCESS) hle_fatal("[draw] vkCreatePipelineLayout: %d", (int)r);
    return e;
}

/* ---------------------------------------------------------------- the render targets */
static struct {
    int active;
    uint32_t rtv[8], dsv, n;          /* view serials */
    VkExtent2D ext;
} g_pass;
int ffx_stat_passes, ffx_stat_split, ffx_stat_split_by[8];   /* FFX_STATS: passes begun, and how many only because something ended the one before (by ffx_split_why) */
int ffx_split_why;
static int g_pass_why;
/* Measuring switches, all off unless set (docs/ffx-rust-review.md):
 * FFX_GPU_PASSES=1      every 10 s, one frame's passes: size, draws and GPU time of each
 * FFX_PASS_BARRIER=1    a pass waits for the drawing before it only where it reads it, not for everything
 * FFX_CLEAR_LOAD=1      a clear becomes part of the pass that follows it on the same target */
#define PQ_SLOTS 4
#define PQ_MAX 160
static int g_pq_on = -1, g_soft_barrier, g_clear_load;
static struct { VkQueryPool q; uint64_t frame; uint32_t n; struct { uint32_t w, h, draws, nrt, fmt, dep; } p[PQ_MAX]; } g_pq[PQ_SLOTS];
static uint32_t g_pq_slot;
static void pass_switches(void) {
    const char *e = getenv("FFX_GPU_PASSES"); g_pq_on = e && *e == '1';
    e = getenv("FFX_PASS_BARRIER"); g_soft_barrier = e && *e == '1';
    e = getenv("FFX_CLEAR_LOAD"); g_clear_load = e && *e == '1';
}
static void pq_begin(VkCommandBuffer cmd, uint32_t w, uint32_t h, uint32_t nrt, uint32_t fmt, uint32_t dep) {
    uint64_t f = ffx_vk_frame_id();
    uint32_t s = (uint32_t)(f % PQ_SLOTS);
    if (g_pq[s].frame != f || !g_pq[s].q) {
        static uint64_t shown;
        if (!g_pq[s].q) {
            VkQueryPoolCreateInfo qi = { .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_TIMESTAMP, .queryCount = 2 * PQ_MAX };
            if (vkCreateQueryPool(g_vk.dev, &qi, NULL, &g_pq[s].q) != VK_SUCCESS) { g_pq_on = 0; return; }
        } else if (g_pq[s].n && f - shown >= 300) {
            static uint64_t t[2 * PQ_MAX];
            uint32_t n = g_pq[s].n;
            if (vkGetQueryPoolResults(g_vk.dev, g_pq[s].q, 0, 2 * n, sizeof t, t, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
                double ns = g_vk.props.limits.timestampPeriod, sum = 0;
                shown = f;
                for (uint32_t i = 0; i < n; i++) sum += (double)(t[2 * i + 1] - t[2 * i]) * ns / 1e6;
                fprintf(stderr, "[passes] %u passes, %.2f ms in passes, %.2f ms from first to last\n", n, sum, (double)(t[2 * n - 1] - t[0]) * ns / 1e6);
                for (uint32_t i = 0; i < n; i++)
                    fprintf(stderr, "[passes] %2u: %4ux%-4u rt %u fmt %u%s draws %3u  %.3f ms, gap before %.3f\n", i, g_pq[s].p[i].w, g_pq[s].p[i].h, g_pq[s].p[i].nrt, g_pq[s].p[i].fmt,
                            g_pq[s].p[i].dep ? " depth" : "", g_pq[s].p[i].draws, (double)(t[2 * i + 1] - t[2 * i]) * ns / 1e6, i ? (double)((int64_t)(t[2 * i] - t[2 * i - 1])) * ns / 1e6 : 0.0);
            }
        }
        vkCmdResetQueryPool(cmd, g_pq[s].q, 0, 2 * PQ_MAX);
        g_pq[s].frame = f, g_pq[s].n = 0;
    }
    g_pq_slot = s;
    uint32_t i = g_pq[s].n;
    if (i >= PQ_MAX) return;
    g_pq[s].p[i].w = w, g_pq[s].p[i].h = h, g_pq[s].p[i].nrt = nrt, g_pq[s].p[i].fmt = fmt, g_pq[s].p[i].dep = dep, g_pq[s].p[i].draws = 0;
    vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, g_pq[s].q, 2 * i);
}
static void pq_end(VkCommandBuffer cmd) {
    uint32_t s = g_pq_slot, i = g_pq[s].n;
    if (!g_pq[s].q || i >= PQ_MAX) return;
    vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, g_pq[s].q, 2 * i + 1);
    g_pq[s].n = i + 1;
}
/* clears waiting for the pass that follows (FFX_CLEAR_LOAD); every other command first carries them out */
static struct { ffx_view *v; VkClearValue val; VkImageAspectFlags a; uint32_t serial; VkImage img; VkImageSubresourceRange r; } g_pend[8];
static int g_npend, g_keep_pend;
static void pend_flush(VkCommandBuffer cmd) {
    if (!g_npend) return;
    ffx_vk_barrier(cmd);
    for (int i = 0; i < g_npend; i++) {
        if (g_pend[i].a & VK_IMAGE_ASPECT_COLOR_BIT) vkCmdClearColorImage(cmd, g_pend[i].img, VK_IMAGE_LAYOUT_GENERAL, &g_pend[i].val.color, 1, &g_pend[i].r);
        else vkCmdClearDepthStencilImage(cmd, g_pend[i].img, VK_IMAGE_LAYOUT_GENERAL, &g_pend[i].val.depthStencil, 1, &g_pend[i].r);
    }
    g_npend = 0;
}
int ffx_draw_defer_clear(ffx_view *v, const VkClearValue *val, VkImageAspectFlags a, const VkImageSubresourceRange *r) {
    if (g_pq_on < 0) pass_switches();
    if (!g_clear_load || !ffx_vk_end_pass_hook) return 0;
    g_keep_pend = 1;
    VkCommandBuffer cmd = ffx_vk_cmd();
    g_keep_pend = 0;
    for (int i = 0; i < g_npend; i++) if (g_pend[i].serial == v->obj.serial && g_pend[i].a == a) { g_pend[i].val = *val; return 1; }
    if (g_npend == 8) pend_flush(cmd);
    g_pend[g_npend].v = v, g_pend[g_npend].val = *val, g_pend[g_npend].a = a, g_pend[g_npend].serial = v->obj.serial;
    g_pend[g_npend].img = v->tex->img, g_pend[g_npend].r = *r, g_npend++;
    return 1;
}
/* the pending clear of this view, taken: 1 and its value */
static int pend_take(uint32_t serial, VkImageAspectFlags all, VkClearValue *val) {
    for (int i = 0; i < g_npend; i++) if (g_pend[i].serial == serial && g_pend[i].a == all) {
        *val = g_pend[i].val;
        g_pend[i] = g_pend[--g_npend];
        return 1;
    }
    return 0;
}
static void end_pass(void) {
    int why = ffx_split_why ? ffx_split_why : 5;          /* -1: not early (the frame's end, new targets) */
    ffx_split_why = 0;
    if (!g_pass.active) return;
    g_pass.active = 0;
    g_pass_why = why < 0 ? 0 : why;
    vkCmdEndRendering(ffx_vk_cmd_draw());
    if (g_pq_on > 0) pq_end(ffx_vk_cmd_draw());
}
static void pass_hook(void) {
    end_pass();
    if (g_npend && !g_keep_pend) pend_flush(ffx_vk_cmd_draw());
}
static VkExtent2D view_extent(const ffx_view *v) {
    uint32_t w = v->tex->w >> v->mip, h = v->tex->h >> v->mip;
    return (VkExtent2D){ w ? w : 1, h ? h : 1 };
}
static int begin_pass(ffx_context *c) {
    uint32_t n = 0, dsv = c->dsv ? c->dsv->obj.serial : 0, rtv[8] = { 0 };
    for (uint32_t i = 0; i < 8; i++) if (c->rtv[i]) rtv[i] = c->rtv[i]->obj.serial, n = i + 1;
    if (!n && !dsv) return 0;
    if (g_pass.active && g_pass.n == n && g_pass.dsv == dsv && !memcmp(g_pass.rtv, rtv, sizeof rtv)) return 1;
    if (g_pass.active) ffx_split_why = -1;               /* new targets: a pass of its own anyway */
    else if (g_pass_why && (g_pass.n != n || g_pass.dsv != dsv || memcmp(g_pass.rtv, rtv, sizeof rtv))) g_pass_why = 0;
    if (g_pq_on < 0) pass_switches();
    g_keep_pend = 1;
    VkCommandBuffer cmd = ffx_vk_cmd();                  /* ends the pass before */
    g_keep_pend = 0;
    if (g_soft_barrier) {
        VkMemoryBarrier mb = { .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT,
                               .dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT };
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0, 1, &mb, 0, NULL, 0, NULL);
    } else ffx_vk_barrier(cmd);
    VkRenderingAttachmentInfo col[8], dep = { 0 }, sten = { 0 };
    VkExtent2D ext = { 16384, 16384 };
    for (uint32_t i = 0; i < n; i++) {
        memset(&col[i], 0, sizeof col[i]);
        col[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        if (!c->rtv[i]) continue;
        col[i].imageView = c->rtv[i]->view, col[i].imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        col[i].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD, col[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkExtent2D e = view_extent(c->rtv[i]);
        if (e.width < ext.width) ext.width = e.width;
        if (e.height < ext.height) ext.height = e.height;
    }
    VkRenderingInfo ri = { .sType = VK_STRUCTURE_TYPE_RENDERING_INFO, .layerCount = 1, .colorAttachmentCount = n, .pColorAttachments = col };
    if (c->dsv) {
        dep.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        dep.imageView = c->dsv->view, dep.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        dep.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD, dep.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        ri.pDepthAttachment = &dep;
        if (c->dsv->tex->aspect & VK_IMAGE_ASPECT_STENCIL_BIT) sten = dep, ri.pStencilAttachment = &sten;
        VkExtent2D e = view_extent(c->dsv);
        if (e.width < ext.width) ext.width = e.width;
        if (e.height < ext.height) ext.height = e.height;
    }
    if (getenv("FFX_MSAA_TRACE") && c->dsv && n && c->rtv[0] && c->rtv[0]->tex->desc[5] != c->dsv->tex->desc[5]) {
        static int once; if (!once++) fprintf(stderr, "[msaa] MISMATCH: color %u samples, depth %u samples (%ux%u)\n",
            c->rtv[0]->tex->desc[5], c->dsv->tex->desc[5], c->dsv->tex->w, c->dsv->tex->h); }
    ri.renderArea.extent = ext;
    if (g_npend) {
        int whole = 1;
        for (uint32_t i = 0; i < n; i++) if (c->rtv[i]) { VkExtent2D e = view_extent(c->rtv[i]); if (e.width != ext.width || e.height != ext.height) whole = 0; }
        if (c->dsv) { VkExtent2D e = view_extent(c->dsv); if (e.width != ext.width || e.height != ext.height) whole = 0; }
        for (uint32_t i = 0; whole && i < n; i++)
            if (c->rtv[i] && c->rtv[i]->nlayers == 1 && pend_take(rtv[i], VK_IMAGE_ASPECT_COLOR_BIT, &col[i].clearValue)) col[i].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        if (whole && c->dsv && c->dsv->nlayers == 1) {
            VkImageAspectFlags all = VK_IMAGE_ASPECT_DEPTH_BIT | (c->dsv->tex->aspect & VK_IMAGE_ASPECT_STENCIL_BIT);
            if (pend_take(dsv, all, &dep.clearValue)) {
                dep.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
                sten.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, sten.clearValue = dep.clearValue;
            }
        }
        pend_flush(cmd);                                 /* the others: as ever */
    }
    if (g_pq_on > 0) pq_begin(cmd, ext.width, ext.height, n, n && c->rtv[0] ? (uint32_t)c->rtv[0]->vkfmt : 0, c->dsv != NULL);
    vkCmdBeginRendering(cmd, &ri);
    ffx_stat_passes++;
    if (g_pass_why) ffx_stat_split++, ffx_stat_split_by[g_pass_why]++;
    g_pass_why = 0;
    g_pass.active = 1, g_pass.n = n, g_pass.dsv = dsv, g_pass.ext = ext;
    memcpy(g_pass.rtv, rtv, sizeof rtv);
    return 1;
}

/* ---------------------------------------------------------------- pipelines */
typedef struct {
    uint32_t vs, ps, layout, topo;
    uint32_t blend, depth, raster, sample_mask;
    uint32_t strides[16];
    uint32_t rtfmt[8], dsfmt, samples, nrt;
} pkey;
typedef struct { pkey k; VkPipeline p; int used; } pentry;
static pentry *g_pipes;
static uint32_t g_pcap, g_pcount;
static VkPipelineCache g_pcache;

/* The pipeline cache is kept on disk between runs (vk_pipelines_<exe>.bin in the game folder):
 * the driver then rebuilds a pipeline seen before from its stored code rather than compiling its
 * shaders again, which took 5 to 15 ms a pipeline and made late frames on entering an area.
 * The file is checked against this GPU and driver (the header Vulkan defines) before use; it is
 * written a few seconds after the last new pipeline, from a thread of its own, through a
 * temporary file renamed into place, so a run cut short leaves the old file whole. */
extern const char *ffx_game_exe(void);
static int g_pcache_dirty;
static uint64_t g_pcache_last_new;
static volatile int g_pcache_writing;
extern int ffx_vk_own_driver;                                /* another driver keeps a file of its own */
static void pcache_path(char *p, size_t n, const char *suffix) { snprintf(p, n, "vk_pipelines_%s%s.bin%s", ffx_game_exe(), ffx_vk_own_driver ? "_own" : "", suffix); }
static VkPipelineCache pcache_create(void) {
    char path[128];
    pcache_path(path, sizeof path, "");
    void *data = NULL;
    long n = 0;
    FILE *f = fopen(path, "rb");
    if (f) {
        if (fseek(f, 0, SEEK_END) == 0) n = ftell(f);
        rewind(f);
        if (n >= 32 && n < (256l << 20) && (data = malloc((size_t)n)) && fread(data, 1, (size_t)n, f) != (size_t)n) free(data), data = NULL;
        fclose(f);
    }
    if (data) {
        uint32_t h[4];
        memcpy(h, data, 16);
        if (h[0] < 32 || h[1] != VK_PIPELINE_CACHE_HEADER_VERSION_ONE || h[2] != g_vk.props.vendorID || h[3] != g_vk.props.deviceID ||
            memcmp((uint8_t *)data + 16, g_vk.props.pipelineCacheUUID, VK_UUID_SIZE)) {
            fprintf(stderr, "[draw] pipeline cache %s is from another GPU or driver: starting afresh\n", path);
            free(data), data = NULL;
        }
    }
    VkPipelineCacheCreateInfo pc = { .sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO, .initialDataSize = data ? (size_t)n : 0, .pInitialData = data };
    VkPipelineCache c = VK_NULL_HANDLE;
    if (vkCreatePipelineCache(g_vk.dev, &pc, NULL, &c) != VK_SUCCESS && data) {
        pc.initialDataSize = 0, pc.pInitialData = NULL;
        vkCreatePipelineCache(g_vk.dev, &pc, NULL, &c);
    }
    if (data) fprintf(stderr, "[draw] pipeline cache: %ld KB from %s\n", n >> 10, path);
    free(data);
    return c;
}
typedef struct { void *data; size_t n; } pcache_job;
static void *pcache_write(void *arg) {
    pcache_job *j = (pcache_job *)arg;
    char path[128], tmp[136];
    pcache_path(path, sizeof path, ""), pcache_path(tmp, sizeof tmp, ".tmp");
    uint64_t t0 = mono_ns();
    FILE *f = fopen(tmp, "wb");
    int ok = f && fwrite(j->data, 1, j->n, f) == j->n;
    if (f && fclose(f) != 0) ok = 0;
    if (ok && rename(tmp, path) != 0) ok = 0;
    if (ok) fprintf(stderr, "[draw] pipeline cache: %zu KB kept in %s (%.1f ms)\n", j->n >> 10, path, (mono_ns() - t0) / 1e6);
    else fprintf(stderr, "[draw] pipeline cache: cannot write %s\n", tmp), remove(tmp);
    free(j->data), free(j);
    __sync_lock_release(&g_pcache_writing);
    return NULL;
}
/* each frame shown (vk.c): keep the cache once no pipeline has been new for three seconds */
void ffx_draw_pcache_tick(void) {
    if (!g_pcache_dirty || !g_pcache || mono_ns() - g_pcache_last_new < 3000000000ull) return;
    if (__sync_lock_test_and_set(&g_pcache_writing, 1)) return;
    g_pcache_dirty = 0;
    pcache_job *j = (pcache_job *)calloc(1, sizeof *j);
    if (j && vkGetPipelineCacheData(g_vk.dev, g_pcache, &j->n, NULL) == VK_SUCCESS && j->n && (j->data = malloc(j->n)) &&
        vkGetPipelineCacheData(g_vk.dev, g_pcache, &j->n, j->data) == VK_SUCCESS) {
        pthread_t t;
        pthread_attr_t a;
        pthread_attr_init(&a);
        pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
        if (pthread_create(&t, &a, pcache_write, j) == 0) { pthread_attr_destroy(&a); return; }
        pthread_attr_destroy(&a);
    }
    if (j) free(j->data), free(j);
    __sync_lock_release(&g_pcache_writing);
}

static uint64_t hash_key(const pkey *k) {
    const uint8_t *p = (const uint8_t *)k;
    uint64_t h = 0xCBF29CE484222325ull;
    for (size_t i = 0; i < sizeof *k; i++) h = (h ^ p[i]) * 0x100000001B3ull;
    return h;
}
static VkPrimitiveTopology topology(uint32_t t, int *restart) {
    *restart = 0;
    switch (t) {
    case 1: return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
    case 2: return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
    case 3: *restart = 1; return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
    case 5: *restart = 1; return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    case 10: return VK_PRIMITIVE_TOPOLOGY_LINE_LIST_WITH_ADJACENCY;
    case 11: *restart = 1; return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP_WITH_ADJACENCY;
    case 12: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST_WITH_ADJACENCY;
    case 13: *restart = 1; return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP_WITH_ADJACENCY;
    default: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    }
}
static VkBlendFactor blend_factor(uint32_t b) {
    switch (b) {
    case 1: return VK_BLEND_FACTOR_ZERO; case 2: return VK_BLEND_FACTOR_ONE;
    case 3: return VK_BLEND_FACTOR_SRC_COLOR; case 4: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    case 5: return VK_BLEND_FACTOR_SRC_ALPHA; case 6: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case 7: return VK_BLEND_FACTOR_DST_ALPHA; case 8: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    case 9: return VK_BLEND_FACTOR_DST_COLOR; case 10: return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
    case 11: return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
    case 14: return VK_BLEND_FACTOR_CONSTANT_COLOR; case 15: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR;
    case 16: return VK_BLEND_FACTOR_SRC1_COLOR; case 17: return VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR;
    case 18: return VK_BLEND_FACTOR_SRC1_ALPHA; case 19: return VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA;
    default: return VK_BLEND_FACTOR_ONE;
    }
}
static VkBlendOp blend_op(uint32_t o) {
    switch (o) { case 2: return VK_BLEND_OP_SUBTRACT; case 3: return VK_BLEND_OP_REVERSE_SUBTRACT;
                 case 4: return VK_BLEND_OP_MIN; case 5: return VK_BLEND_OP_MAX; default: return VK_BLEND_OP_ADD; }
}
static VkStencilOpState stencil_face(const uint32_t *f, uint8_t rmask, uint8_t wmask) {
    VkStencilOpState s = { (VkStencilOp)(f[0] ? f[0] - 1 : 0), (VkStencilOp)(f[2] ? f[2] - 1 : 0), (VkStencilOp)(f[1] ? f[1] - 1 : 0),
                           (VkCompareOp)(f[3] ? f[3] - 1 : 7), rmask, wmask, 0 };
    return s;
}
static VkFormat vertex_format(uint32_t dxgi) {
    const ffx_format *f = ffx_format_of(dxgi);
    return f ? f->vk : VK_FORMAT_UNDEFINED;
}
static int sem_eq(const char *a, const char *b) {
    for (; *a && *b; a++, b++) { char p = *a, q = *b; if (p >= 'a' && p <= 'z') p -= 32; if (q >= 'a' && q <= 'z') q -= 32; if (p != q) return 0; }
    return *a == *b;
}

static VkPipeline make_pipeline(ffx_context *c, const pkey *k, VkPipelineLayout pl) {
    ffx_shader *vs = c->sh[SH_VS], *ps = c->sh[SH_PS];
    const ffx_spirv *vi = &vs->spv->s;
    VkPipelineShaderStageCreateInfo st[2] = {
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = vs->mod, .pName = "main" },
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = ps ? ps->mod : VK_NULL_HANDLE, .pName = "main" },
    };
    /* vertex input: the layout's elements matched to the shader's inputs by semantic */
    VkVertexInputAttributeDescription at[32];
    VkVertexInputBindingDescription bd[17];
    uint32_t nat = 0, nbd = 0, slots = 0, inst = 0;
    ffx_layout *l = c->layout;
    for (uint32_t i = 0; i < vi->nin; i++) {
        const ffx_sig *in = &vi->in[i];
        if (in->sysval) continue;
        int found = 0;
        for (uint32_t e = 0; l && e < l->n && !found; e++) {
            if (l->e[e].idx != in->idx || !sem_eq(l->e[e].sem, in->name)) continue;
            VkFormat f = vertex_format(l->e[e].fmt);
            if (f == VK_FORMAT_UNDEFINED) { warn_once("a vertex format with no Vulkan match"); break; }
            at[nat++] = (VkVertexInputAttributeDescription){ in->reg, l->e[e].slot, f, l->e[e].off };
            slots |= 1u << l->e[e].slot;
            if (l->e[e].cls) inst |= 1u << l->e[e].slot;
            if (l->e[e].cls && l->e[e].step > 1) warn_once("an instance step rate above 1: drawn as 1");
            found = 1;
        }
        if (!found) {                                   /* not in the layout: reads zeros */
            VkFormat f = in->type == 1 ? VK_FORMAT_R32G32B32A32_UINT : in->type == 2 ? VK_FORMAT_R32G32B32A32_SINT : VK_FORMAT_R32G32B32A32_SFLOAT;
            at[nat++] = (VkVertexInputAttributeDescription){ in->reg, 16, f, 0 };
            slots |= 1u << 16;
        }
    }
    for (uint32_t s = 0; s < 17; s++)
        if (slots & (1u << s))
            bd[nbd++] = (VkVertexInputBindingDescription){ s, s < 16 ? k->strides[s] : 0,
                                                            (inst & (1u << s)) ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX };
    VkPipelineVertexInputStateCreateInfo vin = { .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        .vertexBindingDescriptionCount = nbd, .pVertexBindingDescriptions = bd, .vertexAttributeDescriptionCount = nat, .pVertexAttributeDescriptions = at };
    int restart;
    VkPipelineInputAssemblyStateCreateInfo ia = { .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
    ia.topology = topology(k->topo, &restart);
    ia.primitiveRestartEnable = (VkBool32)restart;
    VkPipelineViewportStateCreateInfo vp = { .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .scissorCount = 1 };

    /* rasterizer (D3D11_RASTERIZER_DESC; none bound: solid, back faces culled, depth clip on) */
    uint32_t rd[10] = { 3, 3, 0, 0, 0, 0, 1, 0, 0, 0 };
    if (c->raster) memcpy(rd, c->raster->desc, 40);
    float bias_clamp, slope;
    memcpy(&bias_clamp, &rd[4], 4), memcpy(&slope, &rd[5], 4);
    VkPipelineRasterizationStateCreateInfo rs = { .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = rd[0] == 2 && g_vk.feat.fillModeNonSolid ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_FILL,
        .cullMode = rd[1] == 2 ? VK_CULL_MODE_FRONT_BIT : rd[1] == 3 ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE,
        .frontFace = rd[2] ? VK_FRONT_FACE_COUNTER_CLOCKWISE : VK_FRONT_FACE_CLOCKWISE,
        .depthClampEnable = !rd[6] && g_vk.feat.depthClamp,
        .depthBiasEnable = rd[3] || slope != 0.f, .depthBiasConstantFactor = (float)(int32_t)rd[3],
        .depthBiasClamp = bias_clamp, .depthBiasSlopeFactor = slope, .lineWidth = 1.f };

    /* blend (D3D11_BLEND_DESC) */
    uint32_t bdsc[66] = { 0 };
    if (c->blend) memcpy(bdsc, c->blend->desc, 264);
    else for (int i = 0; i < 8; i++) bdsc[2 + 8 * i + 7] = 0xF;
    VkPipelineMultisampleStateCreateInfo ms = { .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = (VkSampleCountFlagBits)k->samples, .alphaToCoverageEnable = bdsc[0] != 0, .pSampleMask = &k->sample_mask };
    VkPipelineColorBlendAttachmentState ba[8];
    for (uint32_t i = 0; i < k->nrt; i++) {
        const uint32_t *r = &bdsc[2 + 8 * (bdsc[1] ? i : 0)];
        ba[i] = (VkPipelineColorBlendAttachmentState){
            .blendEnable = r[0] != 0, .srcColorBlendFactor = blend_factor(r[1]), .dstColorBlendFactor = blend_factor(r[2]),
            .colorBlendOp = blend_op(r[3]), .srcAlphaBlendFactor = blend_factor(r[4]), .dstAlphaBlendFactor = blend_factor(r[5]),
            .alphaBlendOp = blend_op(r[6]), .colorWriteMask = r[7] & 0xF };
    }
    /* alpha to coverage with one sample (FFX_MSAA=1) leaves each pixel all or nothing: the game's
       soft dust and steam became hard-edged blocks. Its alpha blends the first target instead. */
    if (k->samples == 1 && bdsc[0]) {
        ms.alphaToCoverageEnable = VK_FALSE;
        if (k->nrt && !ba[0].blendEnable) {
            ba[0].blendEnable = VK_TRUE;
            ba[0].srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA, ba[0].dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            ba[0].colorBlendOp = VK_BLEND_OP_ADD;
            ba[0].srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE, ba[0].dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            ba[0].alphaBlendOp = VK_BLEND_OP_ADD;
        }
    }
    VkPipelineColorBlendStateCreateInfo cb = { .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
                                               .attachmentCount = k->nrt, .pAttachments = ba };

    /* depth and stencil (D3D11_DEPTH_STENCIL_DESC; none bound: depth test LESS, written) */
    uint32_t dd[13] = { 1, 1, 2, 0, 0xFFFF, 1, 1, 1, 8, 1, 1, 1, 8 };
    if (c->depth) memcpy(dd, c->depth->desc, 52);
    uint8_t rmask = (uint8_t)(dd[4] & 0xFF), wmask = (uint8_t)((dd[4] >> 8) & 0xFF);
    VkPipelineDepthStencilStateCreateInfo ds = { .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    if (k->dsfmt) {
        ds.depthTestEnable = dd[0] != 0, ds.depthWriteEnable = dd[0] && dd[1];
        ds.depthCompareOp = (VkCompareOp)(dd[2] ? dd[2] - 1 : 1);
        ds.stencilTestEnable = dd[3] != 0;
        ds.front = stencil_face(&dd[5], rmask, wmask), ds.back = stencil_face(&dd[9], rmask, wmask);
    }
    if (ps && k->samples == 1 && bdsc[0] && ds.depthWriteEnable) st[1].module = shader_cut(ps);     /* soft dust writes no depth: left as it is */
    VkDynamicState dyn[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_BLEND_CONSTANTS, VK_DYNAMIC_STATE_STENCIL_REFERENCE };
    VkPipelineDynamicStateCreateInfo dy = { .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, .dynamicStateCount = 4, .pDynamicStates = dyn };
    VkFormat rtf[8];
    for (uint32_t i = 0; i < k->nrt; i++) rtf[i] = (VkFormat)k->rtfmt[i];
    VkFormat df = (VkFormat)k->dsfmt;
    int stencil = df == VK_FORMAT_D24_UNORM_S8_UINT || df == VK_FORMAT_D32_SFLOAT_S8_UINT;
    VkPipelineRenderingCreateInfo pr = { .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
        .colorAttachmentCount = k->nrt, .pColorAttachmentFormats = rtf, .depthAttachmentFormat = df,
        .stencilAttachmentFormat = stencil ? df : VK_FORMAT_UNDEFINED };
    VkGraphicsPipelineCreateInfo ci = { .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .pNext = &pr,
        .stageCount = ps ? 2u : 1u, .pStages = st, .pVertexInputState = &vin, .pInputAssemblyState = &ia, .pViewportState = &vp,
        .pRasterizationState = &rs, .pMultisampleState = &ms, .pDepthStencilState = &ds, .pColorBlendState = &cb,
        .pDynamicState = &dy, .layout = pl };
    if (!g_pcache) g_pcache = pcache_create();
    VkPipeline p = VK_NULL_HANDLE;
    extern int ffx_stat_pipes; ffx_stat_pipes++;
    uint64_t t0 = mono_ns();
    VkResult r = vkCreateGraphicsPipelines(g_vk.dev, g_pcache, 1, &ci, NULL, &p);
    ffx_stat_pipe_ns += mono_ns() - t0, ffx_stat_newpipes++;
    if (r != VK_SUCCESS) { fprintf(stderr, "[draw] vkCreateGraphicsPipelines: %d\n", (int)r); return VK_NULL_HANDLE; }
    g_pcache_dirty = 1, g_pcache_last_new = mono_ns();
    return p;
}
static VkPipeline pipeline_for(ffx_context *c, const pkey *k, VkPipelineLayout pl) {
    if (g_pcount * 2 >= g_pcap) {                        /* grow (open addressing, kept under half full) */
        uint32_t ncap = g_pcap ? g_pcap * 2 : 1024;
        pentry *n = (pentry *)calloc(ncap, sizeof *n);
        for (uint32_t i = 0; i < g_pcap; i++)
            if (g_pipes[i].used) {
                uint32_t at = (uint32_t)hash_key(&g_pipes[i].k) & (ncap - 1);
                while (n[at].used) at = (at + 1) & (ncap - 1);
                n[at] = g_pipes[i];
            }
        free(g_pipes);
        g_pipes = n, g_pcap = ncap;
    }
    uint32_t at = (uint32_t)hash_key(k) & (g_pcap - 1);
    while (g_pipes[at].used) {
        if (!memcmp(&g_pipes[at].k, k, sizeof *k)) return g_pipes[at].p;
        at = (at + 1) & (g_pcap - 1);
    }
    VkPipeline p = make_pipeline(c, k, pl);
    g_pipes[at].k = *k, g_pipes[at].p = p, g_pipes[at].used = 1;
    g_pcount++;
    if (g_log_draws > 0 && g_pcount % 100 == 0) fprintf(stderr, "[draw] %u pipelines\n", g_pcount);
    return p;
}

/* ---------------------------------------------------------------- buffer data */
uint64_t ffx_stat_copied, ffx_stat_copies;              /* FFX_STATS: bytes ring_copy moved */
uint64_t ffx_stat_big[4];                                 /* ... from buffers of <4K, <64K, <1M, more */
static void stat_copy(ffx_buffer *b, size_t n) {
    ffx_stat_copied += n, ffx_stat_copies++;
    ffx_stat_big[b->size < 4096 ? 0 : b->size < 65536 ? 1 : b->size < (1u << 20) ? 2 : 3] += n;
}
static int ring_copy(ffx_buffer *b, VkDeviceSize min_size, VkBuffer *buf, VkDeviceSize *off) {
    uint64_t fr = ffx_vk_frame_id();
    VkDeviceSize need = b->size > min_size ? b->size : min_size;
    int dirty = b->dirty_lo < b->dirty_hi;
    if (b->ring_frame == fr && b->ring_size >= need && (!dirty || b->last_map == 5)) {
        /* this frame's copy stands; after a NO_OVERWRITE map the new bytes go into it in place
         * (what earlier draws read the game promised not to touch) */
        if (dirty) memcpy(b->ring_ptr + b->dirty_lo, (uint8_t *)hle_ptr(b->shadow) + b->dirty_lo, b->dirty_hi - b->dirty_lo), stat_copy(b, b->dirty_hi - b->dirty_lo);
        b->dirty_lo = b->dirty_hi = 0;
        *buf = b->ring_buf, *off = b->ring_off;
        return 0;
    }
    VkDeviceSize align = g_vk.props.limits.minUniformBufferOffsetAlignment;    /* a constant buffer's, or a buffer texture's */
    if (align < g_vk.props.limits.minTexelBufferOffsetAlignment) align = g_vk.props.limits.minTexelBufferOffsetAlignment;
    if (align < 16) align = 16;
    uint8_t *p = ffx_vk_ring((need + 15) & ~(VkDeviceSize)15, align, &b->ring_buf, &b->ring_off);
    if (!p) return -1;
    memcpy(p, hle_ptr(b->shadow), b->size);
    stat_copy(b, b->size);
    if (need > b->size) memset(p + b->size, 0, (size_t)(need - b->size));
    b->ring_frame = fr, b->ring_size = need, b->ring_ptr = p;
    b->dirty_lo = b->dirty_hi = 0;
    *buf = b->ring_buf, *off = b->ring_off;
    return 0;
}
/* Large dynamic vertex and index buffers: only what a draw reads. FFX refills two 12 MB vertex
 * buffers and a 1.5 MB index buffer with WRITE_DISCARD maps several times a frame, writing a
 * little each time; copying each whole buffer at every map moved 100 MB a frame. A draw's
 * vertices are the range its indices (or first and count) name, and D3D promises the game does
 * not change data a draw already uses, so that range copied when the draw is made is what the
 * GPU must see. The copies sit in the ring at their own places: the draw's vertex numbering is
 * moved down by the range's start, and other bound buffers' offsets up by as much. */
#define RANGED_MIN (64u << 10)
static int ranged(const ffx_buffer *b) { return b && b->usage == 2 && b->size >= RANGED_MIN; }
static int ring_range(const ffx_buffer *b, uint64_t lo, uint64_t n, VkBuffer *buf, VkDeviceSize *off) {
    if (lo >= b->size) n = 0;
    else if (lo + n > b->size) n = b->size - lo;
    uint8_t *p = ffx_vk_ring(((n ? n : 16) + 15) & ~(VkDeviceSize)15, 16, buf, off);
    if (!p) return -1;
    if (n) memcpy(p, (const uint8_t *)hle_ptr(b->shadow) + lo, (size_t)n);
    stat_copy((ffx_buffer *)b, (size_t)n);
    return 0;
}
/* the lowest and highest vertex number count indices from first name (in a strip, the restart
 * index aside: D3D restarts strips there; in a list it is a vertex like any other) */
static int index_range(const ffx_buffer *ib, uint32_t off, int wide, int strip, uint32_t first, uint32_t count, uint32_t *lo, uint32_t *hi) {
    uint64_t at = (uint64_t)off + (uint64_t)first * (wide ? 4 : 2);
    if (at + (uint64_t)count * (wide ? 4 : 2) > ib->size) return -1;
    const uint8_t *p = (const uint8_t *)hle_ptr(ib->shadow) + at;
    uint32_t mn = ~0u, mx = 0, restart = wide ? ~0u : 0xFFFFu;
    if (wide) for (uint32_t i = 0; i < count; i++) { uint32_t v; memcpy(&v, p + 4 * i, 4); if (strip && v == restart) continue; if (v < mn) mn = v; if (v > mx) mx = v; }
    else for (uint32_t i = 0; i < count; i++) { uint16_t v; memcpy(&v, p + 2 * i, 2); if (strip && v == restart) continue; if (v < mn) mn = v; if (v > mx) mx = v; }
    if (mn > mx) mn = mx = 0;
    *lo = mn, *hi = mx + 1;
    return 0;
}

/* Vertex or index data: where the GPU reads it. May end the pass (an upload). */
static int buffer_data(ffx_buffer *b, VkBuffer *buf, VkDeviceSize *off) {
    /* A DEFAULT buffer the game rewrites (UpdateSubresource) after the GPU has its copy: its copy
     * goes into the ring like a DYNAMIC buffer's, as a GPU copy would end the render pass, and on
     * a tiling GPU each pass ended and begun again writes the whole picture out and reads it back.
     * Small ones only: the ring copy is the whole buffer, once a frame. FFX_HOTBUF=0: off. */
    static int hot_on = -1;
    if (hot_on < 0) { const char *e = getenv("FFX_HOTBUF"); hot_on = !(e && *e == '0'); }
    if (hot_on && !b->hot && b->usage == 0 && b->buf && b->dirty_lo < b->dirty_hi && b->size <= (256u << 10)) b->hot = 1;
    if (b->usage == 2 || b->usage == 3 || b->hot) return ring_copy(b, 0, buf, off);    /* DYNAMIC, STAGING, hot */
    if (!b->buf && ffx_vk_buffer(b->size, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                                 VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
                                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &b->buf, &b->mem)) return -1;
    if (b->dirty_lo < b->dirty_hi) {
        VkBuffer sb;
        VkDeviceSize so, lo = b->dirty_lo & ~(VkDeviceSize)3, n = ((b->dirty_hi + 3) & ~3u) - lo;
        if (lo + n > b->size) n = b->size - lo;
        uint8_t *p = ffx_vk_staging(n, &sb, &so);
        if (!p) return -1;
        memcpy(p, (uint8_t *)hle_ptr(b->shadow) + lo, (size_t)n);
        ffx_split_why = 1;
        VkCommandBuffer cmd = ffx_vk_cmd();
        ffx_vk_barrier(cmd);
        VkBufferCopy r = { so, lo, n };
        vkCmdCopyBuffer(cmd, sb, b->buf, 1, &r);
        ffx_vk_barrier(cmd);
        b->dirty_lo = b->dirty_hi = 0;
    }
    *buf = b->buf, *off = 0;
    return 0;
}

/* ---------------------------------------------------------------- buffer textures
 * A buffer's shader resource view (Buffer<float4> and the like: FFX's skinned characters read
 * their bone matrices from one in the vertex shader). The draw's copy of the buffer, as for a
 * constant buffer, seen through a VkBufferView in the view's format. A view is made per draw,
 * and freed once the frames that may still use it are done (FRAMES_KEPT later). */
#define FRAMES_KEPT 4
#define MAX_TB_VIEWS 4096
static struct { uint64_t frame; uint32_t n; VkBufferView v[MAX_TB_VIEWS]; } g_tbv[FRAMES_KEPT];
static VkBufferView texel_view(ffx_view *v) {
    if (!v || !v->buf) return g_dummy.tb_view;
    ffx_buffer *b = v->buf;
    const ffx_format *f = ffx_format_of(v->desc[0]);
    if (!f || !f->vk || !f->bytes || f->block) { warn_once("a buffer texture of a format with no texel form: a blank one instead"); return g_dummy.tb_view; }
    VkBuffer bb;
    VkDeviceSize bo;
    if (buffer_data(b, &bb, &bo)) return g_dummy.tb_view;
    VkDeviceSize first = (VkDeviceSize)v->desc[2] * f->bytes, n = (VkDeviceSize)v->desc[3] * f->bytes;
    if (first >= b->size) return g_dummy.tb_view;
    if (!n || first + n > b->size) n = b->size - first;
    n -= n % f->bytes;
    if (!n) return g_dummy.tb_view;
    VkDeviceSize align = g_vk.props.limits.minTexelBufferOffsetAlignment;
    if ((bo + first) % (align ? align : 1)) { warn_once("a buffer texture at an offset Vulkan cannot view: a blank one instead"); return g_dummy.tb_view; }
    uint64_t fr = ffx_vk_frame_id();
    int k = (int)(fr % FRAMES_KEPT);
    if (g_tbv[k].frame != fr) {                       /* this bucket's views are FRAMES_KEPT frames old */
        for (uint32_t i = 0; i < g_tbv[k].n; i++) vkDestroyBufferView(g_vk.dev, g_tbv[k].v[i], NULL);
        g_tbv[k].n = 0, g_tbv[k].frame = fr;
    }
    if (g_tbv[k].n == MAX_TB_VIEWS) { warn_once("over 4096 buffer textures in a frame: a blank one instead"); return g_dummy.tb_view; }
    VkDeviceSize maxn = (VkDeviceSize)g_vk.props.limits.maxTexelBufferElements * f->bytes;
    if (n > maxn) n = maxn;
    VkBufferViewCreateInfo ci = { .sType = VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO, .buffer = bb, .format = f->vk,
                                  .offset = bo + first, .range = n };
    VkBufferView bv;
    if (vkCreateBufferView(g_vk.dev, &ci, NULL, &bv) != VK_SUCCESS) return g_dummy.tb_view;
    g_tbv[k].v[g_tbv[k].n++] = bv;
    return bv;
}

/* ---------------------------------------------------------------- the draw */
int ffx_stat_pipes, ffx_stat_draws;
/* FFX_DRAW_TRACE=<path>: whenever that file exists (looked for twice a second), it is deleted and
 * the next frame's draws are listed on stderr, each with its shaders, target, viewport, scissor
 * and textures: to tell which draws are which (the mini-map's, say). */
static int g_trace_frame;
static unsigned g_trace_n;
void ffx_draw_trace_frame(void) {
    static const char *req = (const char *)-1;
    static unsigned frame;
    if (g_trace_frame) { g_trace_frame = 0; fprintf(stderr, "[trace] end, %u draws\n", g_trace_n); }
    if (req == (const char *)-1) req = getenv("FFX_DRAW_TRACE");
    if (!req || ++frame % 30) return;
    FILE *f = fopen(req, "rb");
    if (!f) return;
    fclose(f);
    remove(req);
    g_trace_frame = 1, g_trace_n = 0;
    fprintf(stderr, "[trace] frame start\n");
}
static void trace_draw(ffx_context *c, int kind, uint32_t count, uint32_t instances) {
    ffx_view *rt = c->nrtv ? c->rtv[0] : NULL;
    ffx_texture *rtt = rt ? rt->tex : NULL;
    char tex[256];
    int n = 0;
    tex[0] = 0;
    for (int i = 0; i < 4 && n < (int)sizeof tex - 48; i++) {
        ffx_view *v = c->srv[SH_PS][i];
        if (v && v->tex) n += snprintf(tex + n, sizeof tex - n, " t%d=%ux%u/%u@%p", i, v->tex->w, v->tex->h, v->tex->dxgi, (void *)v->tex);
    }
    fprintf(stderr, "[trace] #%u k%d n%u i%u top%u vs%016llx ps%016llx rt=%ux%u/%u@%p vp=%.0f,%.0f,%.0f,%.0f sc=%d,%d,%d,%d bl=%p dp=%p%s\n",
            g_trace_n++, kind, count, instances, c->topology,
            (unsigned long long)c->sh[SH_VS]->hash, (unsigned long long)(c->sh[SH_PS] ? c->sh[SH_PS]->hash : 0),
            rtt ? rtt->w : 0, rtt ? rtt->h : 0, rtt ? rtt->dxgi : 0, (void *)rtt,
            c->vp[0][0], c->vp[0][1], c->vp[0][2], c->vp[0][3],
            c->scissor[0][0], c->scissor[0][1], c->scissor[0][2], c->scissor[0][3],
            (void *)c->blend, (void *)c->depth, tex);
}

void ffx_draw(ffx_context *c, int kind, uint32_t count, uint32_t instances, uint32_t first, int32_t base, uint32_t first_inst) {
    ffx_stat_draws++;
    if (g_log_draws < 0) { const char *e = getenv("FFX_DRAW_LOG"); g_log_draws = e && *e == '1'; }
    if (!ffx_vk_end_pass_hook) ffx_vk_end_pass_hook = pass_hook;
    ffx_shader *vs = c->sh[SH_VS], *ps = c->sh[SH_PS];
    if (!count || !instances || !vs) return;
    if (g_trace_frame) trace_draw(c, kind, count, instances);
    /* FFX_SKIP_VS=<hex>,<hex>,...: draws whose vertex shader's hash starts so are left out (to see
     * which draws are which) */
    {
        static char skip[256] = { 1 };
        if (skip[0] == 1) { const char *e = getenv("FFX_SKIP_VS"); snprintf(skip, sizeof skip, "%s", e ? e : ""); }
        if (skip[0]) {
            char h[17];
            snprintf(h, sizeof h, "%016llx", (unsigned long long)vs->hash);
            for (const char *p = skip; *p;) {
                size_t n = strcspn(p, ",");
                if (n && !strncmp(h, p, n)) return;
                p += n + (p[n] == ',');
            }
        }
    }
    if (c->sh[SH_GS] || c->sh[SH_HS] || c->sh[SH_DS]) { warn_once("a draw with a geometry or tessellation shader: skipped"); return; }
    if (!shader_ready(vs) || (ps && !shader_ready(ps))) return;
    if (!c->topology) return;
    dummies();
    const ffx_spirv *vi = &vs->spv->s, *pi = ps ? &ps->spv->s : NULL;

    /* data first: uploads end the pass */
    VkBuffer vbuf[17];
    VkDeviceSize voff[17];
    VkBuffer ibuf = VK_NULL_HANDLE;
    VkDeviceSize ioff = 0;
    int indexed = kind == DRAW_INDEXED || kind == DRAW_INDEXED_INSTANCED;
    int wide = c->ibfmt == 42;
    if (indexed && !c->ib) return;
    /* which slots step per instance (the layout says), and whether any large dynamic buffer is
     * read in ranges (see ranged) */
    uint32_t inst = 0, any_v = 0, any_i = 0;
    for (uint32_t e = 0; c->layout && e < c->layout->n; e++) if (c->layout->e[e].cls) inst |= 1u << c->layout->e[e].slot;
    for (uint32_t s = 0; s < 16; s++)
        if (ranged(c->vb[s].b) && c->vb[s].stride) { if (inst & (1u << s)) any_i = 1; else any_v = 1; }
    uint32_t vlo = 0, vhi = 0, ilo = first_inst, ihi = first_inst + instances;
    if (any_v) {
        if (!indexed) vlo = first, vhi = first + count;
        else {
            uint32_t a, b;
            int strip = c->topology == 3 || c->topology == 5 || c->topology == 11 || c->topology == 13;   /* the strips */
            if (index_range(c->ib, c->iboff, wide, strip, first, count, &a, &b)) any_v = 0;
            else vlo = (uint32_t)((int32_t)a + base), vhi = (uint32_t)((int32_t)b + base);
            if ((int32_t)vlo < 0) any_v = 0;
        }
    }
    for (uint32_t s = 0; s < 16; s++) {
        vbuf[s] = g_dummy.vb, voff[s] = 0;
        ffx_buffer *b = c->vb[s].b;
        if (!b) continue;
        uint32_t stride = c->vb[s].stride, is_i = (inst >> s) & 1;
        uint32_t lo = is_i ? (any_i ? ilo : 0) : (any_v ? vlo : 0), hi = is_i ? ihi : vhi;
        if (ranged(b) && stride && (is_i ? any_i : any_v)) {
            if (ring_range(b, (uint64_t)c->vb[s].off + (uint64_t)lo * stride, (uint64_t)(hi - lo) * stride, &vbuf[s], &voff[s]))
                vbuf[s] = g_dummy.vb, voff[s] = 0;
        } else if (buffer_data(b, &vbuf[s], &voff[s]) == 0) voff[s] += c->vb[s].off + (VkDeviceSize)lo * stride;
        else vbuf[s] = g_dummy.vb, voff[s] = 0;
    }
    vbuf[16] = g_dummy.vb, voff[16] = 0;
    /* the draw numbered from the ranges' starts */
    if (any_v) { if (indexed) base -= (int32_t)vlo; else first -= vlo; }
    if (any_i) first_inst -= ilo;
    if (indexed) {
        if (ranged(c->ib)) {
            uint32_t isz = wide ? 4 : 2;
            if (ring_range(c->ib, (uint64_t)c->iboff + (uint64_t)first * isz, (uint64_t)count * isz, &ibuf, &ioff)) return;
            first = 0;
        } else {
            if (buffer_data(c->ib, &ibuf, &ioff)) return;
            ioff += c->iboff;
        }
    }
    VkDescriptorBufferInfo cbi[2][14];
    const ffx_spirv *st[2] = { vi, pi };
    int stage_of[2] = { SH_VS, SH_PS };
    for (int s = 0; s < 2; s++) {
        if (!st[s]) continue;
        for (uint32_t i = 0; i < 14; i++) {
            if (!(st[s]->cb_mask & (1u << i))) continue;
            VkDeviceSize want = st[s]->cb_size[i] * 16u;
            if (want > 65536) want = 65536;
            ffx_buffer *b = c->cb[stage_of[s]][i];
            VkBuffer bb;
            VkDeviceSize bo;
            if (b && ring_copy(b, want, &bb, &bo) == 0) {
                VkDeviceSize range = b->ring_size < 65536 ? b->ring_size : 65536;
                cbi[s][i] = (VkDescriptorBufferInfo){ bb, bo, range };
            } else cbi[s][i] = (VkDescriptorBufferInfo){ g_dummy.ubo, 0, 65536 };
        }
    }

    /* the targets */
    if (!begin_pass(c)) { warn_once("a draw with no render target: skipped"); return; }
    VkCommandBuffer cmd = ffx_vk_cmd_draw();

    /* the pipeline */
    pkey k;
    memset(&k, 0, sizeof k);
    k.vs = vs->obj.serial, k.ps = ps ? ps->obj.serial : 0, k.layout = c->layout ? c->layout->obj.serial : 0;
    k.topo = c->topology;
    k.blend = c->blend ? c->blend->obj.serial : 0, k.depth = c->depth ? c->depth->obj.serial : 0;
    k.raster = c->raster ? c->raster->obj.serial : 0, k.sample_mask = c->sample_mask;
    for (uint32_t s = 0; s < 16; s++) k.strides[s] = c->vb[s].b ? c->vb[s].stride : 0;
    k.nrt = g_pass.n;
    k.samples = 1;
    for (uint32_t i = 0; i < g_pass.n; i++) {
        k.rtfmt[i] = c->rtv[i] ? (uint32_t)c->rtv[i]->vkfmt : 0;
        if (c->rtv[i] && c->rtv[i]->tex->desc[5] > 1) k.samples = c->rtv[i]->tex->desc[5];
    }
    if (c->dsv) {
        k.dsfmt = (uint32_t)c->dsv->vkfmt;
        if (c->dsv->tex->desc[5] > 1) k.samples = c->dsv->tex->desc[5];
    }
    layout_entry *le = layout_for(vi, pi);
    VkPipeline p = pipeline_for(c, &k, le->layout);
    if (!p) return;

    /* the descriptor set */
    VkDescriptorSet set = ffx_vk_descset(le->set);
    VkWriteDescriptorSet w[128];
    VkDescriptorImageInfo ii[2][48];
    VkBufferView tv[2][32];
    uint32_t nw = 0;
    for (int s = 0; s < 2; s++) {
        if (!st[s]) continue;
        int sh = stage_of[s];
        for (uint32_t i = 0; i < 14; i++) if (st[s]->cb_mask & (1u << i))
            w[nw++] = (VkWriteDescriptorSet){ .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .dstBinding = FFX_BIND_CB(s, i),
                                              .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, .pBufferInfo = &cbi[s][i] };
        for (uint32_t i = 0; i < 16; i++) if (st[s]->s_mask & (1u << i)) {
            ffx_state *sm = c->samp[sh][i];
            if (sm && !sm->sampler) sm->sampler = make_sampler(sm->desc);
            ii[s][i] = (VkDescriptorImageInfo){ sm ? sm->sampler : g_dummy.sampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED };
            w[nw++] = (VkWriteDescriptorSet){ .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .dstBinding = FFX_BIND_S(s, i),
                                              .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER, .pImageInfo = &ii[s][i] };
        }
        for (uint32_t i = 0; i < 32; i++) if (st[s]->t_mask & (1u << i)) {
            ffx_view *v = c->srv[sh][i];
            if (st[s]->t_dim[i] == 1) {
                tv[s][i] = texel_view(v && v->buf ? v : NULL);
                w[nw++] = (VkWriteDescriptorSet){ .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .dstBinding = FFX_BIND_T(s, i),
                                                  .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER,
                                                  .pTexelBufferView = &tv[s][i] };
                continue;
            }
            VkImageViewType want = view_type_of(st[s]->t_dim[i]);
            VkImageView iv = g_dummy.view[want];
            if (v && v->view && v->tex) {
                if (v->vtype == want) iv = v->view;
                else warn_once("a texture bound with a different shape than the shader reads: a blank one instead");
            }
            if (!iv) iv = g_dummy.view[VK_IMAGE_VIEW_TYPE_2D];
            ii[s][16 + i] = (VkDescriptorImageInfo){ VK_NULL_HANDLE, iv, VK_IMAGE_LAYOUT_GENERAL };
            w[nw++] = (VkWriteDescriptorSet){ .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .dstBinding = FFX_BIND_T(s, i),
                                              .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, .pImageInfo = &ii[s][16 + i] };
        }
    }
    if (nw) vkUpdateDescriptorSets(g_vk.dev, nw, w, 0, NULL);

    /* record */
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
    if (nw) vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, le->layout, 0, 1, &set, 0, NULL);
    vkCmdBindVertexBuffers(cmd, 0, 17, vbuf, voff);
    if (indexed) vkCmdBindIndexBuffer(cmd, ibuf, ioff, c->ibfmt == 42 ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16);
    /* D3D's viewport, flipped: Vulkan's y points down, D3D's clip space up */
    VkViewport vpt = { 0, (float)g_pass.ext.height, (float)g_pass.ext.width, -(float)g_pass.ext.height, 0.f, 1.f };
    if (c->nvp) {
        const float *v = c->vp[0];
        vpt = (VkViewport){ v[0], v[1] + v[3], v[2], -v[3], v[4], v[5] };
        if (v[2] <= 0.f || v[3] <= 0.f) return;
    }
    vkCmdSetViewport(cmd, 0, 1, &vpt);
    VkRect2D sc = { { 0, 0 }, g_pass.ext };
    uint32_t rd6 = 0;
    if (c->raster) memcpy(&rd6, c->raster->desc + 28, 4);         /* ScissorEnable */
    if (rd6 && c->nscissor) {
        int32_t l = c->scissor[0][0], t = c->scissor[0][1], r = c->scissor[0][2], b = c->scissor[0][3];
        if (l < 0) l = 0;
        if (t < 0) t = 0;
        if (r <= l || b <= t) return;
        sc = (VkRect2D){ { l, t }, { (uint32_t)(r - l), (uint32_t)(b - t) } };
    }
    vkCmdSetScissor(cmd, 0, 1, &sc);
    vkCmdSetBlendConstants(cmd, c->blend_factor);
    vkCmdSetStencilReference(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, c->stencil_ref);
    if (g_pq_on > 0 && g_pq[g_pq_slot].n < PQ_MAX) g_pq[g_pq_slot].p[g_pq[g_pq_slot].n].draws++;
    if (indexed) vkCmdDrawIndexed(cmd, count, instances, first, base, first_inst);
    else vkCmdDraw(cmd, count, instances, first, first_inst);
}
