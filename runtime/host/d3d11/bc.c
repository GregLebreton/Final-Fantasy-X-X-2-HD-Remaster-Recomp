/* bc.c - BC1-BC5 decoded to plain texels, for GPUs without BC in Vulkan (Adreno). Written
 * from the format's definition (the D3D/Khronos data format spec). */
#include <string.h>
#include "d3d11_int.h"

static void rgb565(uint16_t c, uint8_t *o) {
    o[0] = (uint8_t)(((c >> 11) & 31) * 255 / 31);
    o[1] = (uint8_t)(((c >> 5) & 63) * 255 / 63);
    o[2] = (uint8_t)((c & 31) * 255 / 31);
}

/* the colour half of BC1-3: 4x4 RGBA8 into out (16 texels); bc1 picks the 3-colour mode */
static void color_block(const uint8_t *b, uint8_t *out, int bc1) {
    uint16_t c0 = (uint16_t)(b[0] | b[1] << 8), c1 = (uint16_t)(b[2] | b[3] << 8);
    uint8_t p[4][4];
    rgb565(c0, p[0]), rgb565(c1, p[1]);
    p[0][3] = p[1][3] = p[2][3] = p[3][3] = 255;
    if (!bc1 || c0 > c1) {
        for (int k = 0; k < 3; k++) {
            p[2][k] = (uint8_t)((2 * p[0][k] + p[1][k] + 1) / 3);
            p[3][k] = (uint8_t)((p[0][k] + 2 * p[1][k] + 1) / 3);
        }
    } else {
        for (int k = 0; k < 3; k++) p[2][k] = (uint8_t)((p[0][k] + p[1][k] + 1) / 2), p[3][k] = 0;
        p[3][3] = 0;                                     /* transparent black */
    }
    uint32_t bits = (uint32_t)b[4] | (uint32_t)b[5] << 8 | (uint32_t)b[6] << 16 | (uint32_t)b[7] << 24;
    for (int i = 0; i < 16; i++) memcpy(out + 4 * i, p[(bits >> (2 * i)) & 3], 4);
}

/* the BC3/BC4/BC5 interpolated channel: 16 values */
static void alpha_block(const uint8_t *b, uint8_t *v16, int snorm) {
    int a0 = snorm ? (int8_t)b[0] : b[0], a1 = snorm ? (int8_t)b[1] : b[1];
    int a[8] = { a0, a1 };
    if (a0 > a1) for (int i = 1; i < 7; i++) a[i + 1] = ((7 - i) * a0 + i * a1 + 3) / 7;
    else {
        for (int i = 1; i < 5; i++) a[i + 1] = ((5 - i) * a0 + i * a1 + 2) / 5;
        a[6] = snorm ? -127 : 0, a[7] = snorm ? 127 : 255;
    }
    uint64_t bits = 0;
    for (int i = 0; i < 6; i++) bits |= (uint64_t)b[2 + i] << (8 * i);
    for (int i = 0; i < 16; i++) v16[i] = (uint8_t)a[(bits >> (3 * i)) & 7];
}

/* Decode one level (w x h, rows of blocks `pitch` apart) to tightly packed texels of
 * `out_bytes` each (4 for BC1-3, 1 for BC4, 2 for BC5). */
void ffx_bc_decode(uint32_t dxgi, const uint8_t *src, uint32_t pitch, uint32_t w, uint32_t h, uint8_t *dst) {
    int kind = dxgi <= 72 ? 1 : dxgi <= 75 ? 2 : dxgi <= 78 ? 3 : dxgi <= 81 ? 4 : 5;
    int ob = kind <= 3 ? 4 : kind == 4 ? 1 : 2, bb = kind == 1 || kind == 4 ? 8 : 16;
    int snorm = dxgi == 81 || dxgi == 84;
    for (uint32_t by = 0; by < (h + 3) / 4; by++)
        for (uint32_t bx = 0; bx < (w + 3) / 4; bx++) {
            const uint8_t *b = src + by * pitch + bx * (uint32_t)bb;
            uint8_t t[16 * 4], a[16], g[16];
            if (kind == 1) color_block(b, t, 1);
            else if (kind == 2) {
                color_block(b + 8, t, 0);
                for (int i = 0; i < 16; i++) t[4 * i + 3] = (uint8_t)(((b[i / 2] >> (4 * (i & 1))) & 15) * 17);
            } else if (kind == 3) {
                color_block(b + 8, t, 0);
                alpha_block(b, a, 0);
                for (int i = 0; i < 16; i++) t[4 * i + 3] = a[i];
            } else if (kind == 4) {
                alpha_block(b, a, snorm);
                for (int i = 0; i < 16; i++) t[i] = a[i];
            } else {
                alpha_block(b, a, snorm), alpha_block(b + 8, g, snorm);
                for (int i = 0; i < 16; i++) t[2 * i] = a[i], t[2 * i + 1] = g[i];
            }
            for (int y = 0; y < 4; y++)
                for (int x = 0; x < 4; x++) {
                    uint32_t X = bx * 4 + (uint32_t)x, Y = by * 4 + (uint32_t)y;
                    if (X < w && Y < h) memcpy(dst + ((size_t)Y * w + X) * (size_t)ob, t + (y * 4 + x) * ob, (size_t)ob);
                }
        }
}

/* what a BC format becomes when decoded */
VkFormat ffx_bc_target(uint32_t dxgi, uint32_t *bytes) {
    if (dxgi <= 78) { *bytes = 4; return dxgi == 72 || dxgi == 75 || dxgi == 78 ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM; }
    if (dxgi <= 81) { *bytes = 1; return dxgi == 81 ? VK_FORMAT_R8_SNORM : VK_FORMAT_R8_UNORM; }
    *bytes = 2;
    return dxgi == 84 ? VK_FORMAT_R8G8_SNORM : VK_FORMAT_R8G8_UNORM;
}
