/* formats.c - DXGI_FORMAT to Vulkan, with each format's size (per texel, or per 4x4 block). */
#include "d3d11_int.h"

static const ffx_format k_formats[] = {
    /* dxgi  vulkan                                  bytes block depth */
    {  1, VK_FORMAT_R32G32B32A32_SFLOAT,             16, 0, 0 },   /* R32G32B32A32_TYPELESS */
    {  2, VK_FORMAT_R32G32B32A32_SFLOAT,             16, 0, 0 },
    {  3, VK_FORMAT_R32G32B32A32_UINT,               16, 0, 0 },
    {  4, VK_FORMAT_R32G32B32A32_SINT,               16, 0, 0 },
    {  5, VK_FORMAT_R32G32B32_SFLOAT,                12, 0, 0 },   /* R32G32B32_TYPELESS */
    {  6, VK_FORMAT_R32G32B32_SFLOAT,                12, 0, 0 },
    {  7, VK_FORMAT_R32G32B32_UINT,                  12, 0, 0 },
    {  8, VK_FORMAT_R32G32B32_SINT,                  12, 0, 0 },
    {  9, VK_FORMAT_R16G16B16A16_SFLOAT,              8, 0, 0 },   /* R16G16B16A16_TYPELESS */
    { 10, VK_FORMAT_R16G16B16A16_SFLOAT,              8, 0, 0 },
    { 11, VK_FORMAT_R16G16B16A16_UNORM,               8, 0, 0 },
    { 12, VK_FORMAT_R16G16B16A16_UINT,                8, 0, 0 },
    { 13, VK_FORMAT_R16G16B16A16_SNORM,               8, 0, 0 },
    { 14, VK_FORMAT_R16G16B16A16_SINT,                8, 0, 0 },
    { 15, VK_FORMAT_R32G32_SFLOAT,                    8, 0, 0 },   /* R32G32_TYPELESS */
    { 16, VK_FORMAT_R32G32_SFLOAT,                    8, 0, 0 },
    { 17, VK_FORMAT_R32G32_UINT,                      8, 0, 0 },
    { 18, VK_FORMAT_R32G32_SINT,                      8, 0, 0 },
    { 23, VK_FORMAT_A2B10G10R10_UNORM_PACK32,         4, 0, 0 },   /* R10G10B10A2_TYPELESS */
    { 24, VK_FORMAT_A2B10G10R10_UNORM_PACK32,         4, 0, 0 },
    { 25, VK_FORMAT_A2B10G10R10_UINT_PACK32,          4, 0, 0 },
    { 26, VK_FORMAT_B10G11R11_UFLOAT_PACK32,          4, 0, 0 },
    { 27, VK_FORMAT_R8G8B8A8_UNORM,                   4, 0, 0 },   /* R8G8B8A8_TYPELESS */
    { 28, VK_FORMAT_R8G8B8A8_UNORM,                   4, 0, 0 },
    { 29, VK_FORMAT_R8G8B8A8_SRGB,                    4, 0, 0 },
    { 30, VK_FORMAT_R8G8B8A8_UINT,                    4, 0, 0 },
    { 31, VK_FORMAT_R8G8B8A8_SNORM,                   4, 0, 0 },
    { 32, VK_FORMAT_R8G8B8A8_SINT,                    4, 0, 0 },
    { 33, VK_FORMAT_R16G16_SFLOAT,                    4, 0, 0 },   /* R16G16_TYPELESS */
    { 34, VK_FORMAT_R16G16_SFLOAT,                    4, 0, 0 },
    { 35, VK_FORMAT_R16G16_UNORM,                     4, 0, 0 },
    { 36, VK_FORMAT_R16G16_UINT,                      4, 0, 0 },
    { 37, VK_FORMAT_R16G16_SNORM,                     4, 0, 0 },
    { 38, VK_FORMAT_R16G16_SINT,                      4, 0, 0 },
    { 39, VK_FORMAT_R32_SFLOAT,                       4, 0, 0 },   /* R32_TYPELESS (depth when bound as one) */
    { 40, VK_FORMAT_D32_SFLOAT,                       4, 0, 1 },
    { 41, VK_FORMAT_R32_SFLOAT,                       4, 0, 0 },
    { 42, VK_FORMAT_R32_UINT,                         4, 0, 0 },
    { 43, VK_FORMAT_R32_SINT,                         4, 0, 0 },
    { 44, VK_FORMAT_D24_UNORM_S8_UINT,                4, 0, 1 },   /* R24G8_TYPELESS */
    { 45, VK_FORMAT_D24_UNORM_S8_UINT,                4, 0, 1 },
    { 46, VK_FORMAT_D24_UNORM_S8_UINT,                4, 0, 1 },   /* R24_UNORM_X8_TYPELESS: its depth */
    { 47, VK_FORMAT_D24_UNORM_S8_UINT,                4, 0, 1 },   /* X24_TYPELESS_G8_UINT: its stencil */
    { 48, VK_FORMAT_R8G8_UNORM,                       2, 0, 0 },   /* R8G8_TYPELESS */
    { 49, VK_FORMAT_R8G8_UNORM,                       2, 0, 0 },
    { 50, VK_FORMAT_R8G8_UINT,                        2, 0, 0 },
    { 51, VK_FORMAT_R8G8_SNORM,                       2, 0, 0 },
    { 52, VK_FORMAT_R8G8_SINT,                        2, 0, 0 },
    { 53, VK_FORMAT_R16_UNORM,                        2, 0, 0 },   /* R16_TYPELESS */
    { 54, VK_FORMAT_R16_SFLOAT,                       2, 0, 0 },
    { 55, VK_FORMAT_D16_UNORM,                        2, 0, 1 },
    { 56, VK_FORMAT_R16_UNORM,                        2, 0, 0 },
    { 57, VK_FORMAT_R16_UINT,                         2, 0, 0 },
    { 58, VK_FORMAT_R16_SNORM,                        2, 0, 0 },
    { 59, VK_FORMAT_R16_SINT,                         2, 0, 0 },
    { 60, VK_FORMAT_R8_UNORM,                         1, 0, 0 },   /* R8_TYPELESS */
    { 61, VK_FORMAT_R8_UNORM,                         1, 0, 0 },
    { 62, VK_FORMAT_R8_UINT,                          1, 0, 0 },
    { 63, VK_FORMAT_R8_SNORM,                         1, 0, 0 },
    { 64, VK_FORMAT_R8_SINT,                          1, 0, 0 },
    { 65, VK_FORMAT_R8_UNORM,                         1, 0, 0 },   /* A8_UNORM: swizzled in its views */
    { 70, VK_FORMAT_BC1_RGBA_UNORM_BLOCK,             8, 1, 0 },   /* BC1_TYPELESS */
    { 71, VK_FORMAT_BC1_RGBA_UNORM_BLOCK,             8, 1, 0 },
    { 72, VK_FORMAT_BC1_RGBA_SRGB_BLOCK,              8, 1, 0 },
    { 73, VK_FORMAT_BC2_UNORM_BLOCK,                 16, 1, 0 },
    { 74, VK_FORMAT_BC2_UNORM_BLOCK,                 16, 1, 0 },
    { 75, VK_FORMAT_BC2_SRGB_BLOCK,                  16, 1, 0 },
    { 76, VK_FORMAT_BC3_UNORM_BLOCK,                 16, 1, 0 },
    { 77, VK_FORMAT_BC3_UNORM_BLOCK,                 16, 1, 0 },
    { 78, VK_FORMAT_BC3_SRGB_BLOCK,                  16, 1, 0 },
    { 79, VK_FORMAT_BC4_UNORM_BLOCK,                  8, 1, 0 },
    { 80, VK_FORMAT_BC4_UNORM_BLOCK,                  8, 1, 0 },
    { 81, VK_FORMAT_BC4_SNORM_BLOCK,                  8, 1, 0 },
    { 82, VK_FORMAT_BC5_UNORM_BLOCK,                 16, 1, 0 },
    { 83, VK_FORMAT_BC5_UNORM_BLOCK,                 16, 1, 0 },
    { 84, VK_FORMAT_BC5_SNORM_BLOCK,                 16, 1, 0 },
    { 85, VK_FORMAT_R5G6B5_UNORM_PACK16,              2, 0, 0 },   /* B5G6R5_UNORM */
    { 86, VK_FORMAT_A1R5G5B5_UNORM_PACK16,            2, 0, 0 },   /* B5G5R5A1_UNORM */
    { 87, VK_FORMAT_B8G8R8A8_UNORM,                   4, 0, 0 },
    { 88, VK_FORMAT_B8G8R8A8_UNORM,                   4, 0, 0 },   /* B8G8R8X8_UNORM: alpha 1 in its views */
    { 90, VK_FORMAT_B8G8R8A8_UNORM,                   4, 0, 0 },   /* B8G8R8A8_TYPELESS */
    { 91, VK_FORMAT_B8G8R8A8_SRGB,                    4, 0, 0 },
    { 92, VK_FORMAT_B8G8R8A8_UNORM,                   4, 0, 0 },   /* B8G8R8X8_TYPELESS */
    { 93, VK_FORMAT_B8G8R8A8_SRGB,                    4, 0, 0 },   /* B8G8R8X8_UNORM_SRGB */
    {  0, VK_FORMAT_UNDEFINED,                        0, 0, 0 },
};

const ffx_format *ffx_format_of(uint32_t dxgi) {
    for (const ffx_format *f = k_formats; f->dxgi; f++) if (f->dxgi == dxgi) return f;
    return NULL;
}

/* bytes of one row of texels (of blocks) and the number of rows, for a w x h level */
void ffx_format_pitch(const ffx_format *f, uint32_t w, uint32_t h, uint32_t *row, uint32_t *rows) {
    if (f->block) { *row = ((w + 3) / 4) * f->bytes, *rows = (h + 3) / 4; }
    else { *row = w * f->bytes, *rows = h; }
}
