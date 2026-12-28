#include "ffx_display.h"

#include <string.h>

int ffx_display_stretch(const char *mode) {
    return mode && strcmp(mode, "stretch") == 0;
}

ffx_display_rect ffx_display_rect_make(uint32_t src_w, uint32_t src_h,
        uint32_t dst_w, uint32_t dst_h, int stretch) {
    ffx_display_rect r = { 0, 0, dst_w, dst_h };
    if (!src_w || !src_h || !dst_w || !dst_h) {
        r.w = r.h = 0;
        return r;
    }
    if (stretch) return r;

    uint64_t w = dst_w;
    uint64_t h = (uint64_t)dst_w * src_h / src_w;
    if (h > dst_h) {
        h = dst_h;
        w = (uint64_t)dst_h * src_w / src_h;
    }
    /* Vulkan blits cannot have an empty destination, even for extreme ratios. */
    if (!w) w = 1;
    if (!h) h = 1;
    r.w = (uint32_t)w;
    r.h = (uint32_t)h;
    r.x = (int32_t)((dst_w - r.w) / 2);
    r.y = (int32_t)((dst_h - r.h) / 2);
    return r;
}
