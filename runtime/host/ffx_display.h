#ifndef FFX_DISPLAY_H
#define FFX_DISPLAY_H

#include <stdint.h>

typedef struct {
    int32_t x, y;
    uint32_t w, h;
} ffx_display_rect;

/* Fit keeps the source shape and centers it; stretch fills the destination. */
ffx_display_rect ffx_display_rect_make(uint32_t src_w, uint32_t src_h,
        uint32_t dst_w, uint32_t dst_h, int stretch);

/* FFX_DISPLAY_MODE: "stretch" selects stretch; NULL and other values mean fit. */
int ffx_display_stretch(const char *mode);

#endif
