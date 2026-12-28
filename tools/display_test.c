#include <stdio.h>

#include "ffx_display.h"

static int failed;

static void expect(const char *name, ffx_display_rect got,
        int32_t x, int32_t y, uint32_t w, uint32_t h) {
    int ok = got.x == x && got.y == y && got.w == w && got.h == h;
    if (!ok) {
        fprintf(stderr, "FAILED %s: got %d,%d %ux%u; expected %d,%d %ux%u\n",
                name, (int)got.x, (int)got.y, got.w, got.h, (int)x, (int)y, w, h);
        failed++;
    }
}

static void expect_mode(const char *name, const char *mode, int want) {
    int got = ffx_display_stretch(mode);
    if (got != want) {
        fprintf(stderr, "FAILED %s: got %d; expected %d\n", name, got, want);
        failed++;
    }
}

int main(void) {
    expect("fit same ratio", ffx_display_rect_make(1280, 720, 1920, 1080, 0), 0, 0, 1920, 1080);
    expect("fit letterbox", ffx_display_rect_make(1280, 720, 1920, 1200, 0), 0, 60, 1920, 1080);
    expect("fit pillarbox", ffx_display_rect_make(1024, 768, 1920, 1080, 0), 240, 0, 1440, 1080);
    expect("stretch fills", ffx_display_rect_make(1280, 720, 1920, 1200, 1), 0, 0, 1920, 1200);
    expect("empty source", ffx_display_rect_make(0, 720, 1920, 1080, 0), 0, 0, 0, 0);
    expect_mode("unset means fit", NULL, 0);
    expect_mode("fit means fit", "fit", 0);
    expect_mode("stretch means stretch", "stretch", 1);
    expect_mode("unknown means fit", "unknown", 0);

    if (!failed) puts("display tests passed");
    return failed ? 1 : 0;
}
