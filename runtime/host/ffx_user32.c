/* ffx_user32.c - USER32 calls FFX makes that win32hle does not answer. The window is
 * win32hle's (one SDL window, full screen on the Thor); these answer for it. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "win32hle.h"
#include "ffx_shims.h"

/* device arrival notices (pads plugged in): accepted, none ever sent */
static void u_RegisterDeviceNotificationA(void) { RET(0x00DE0001u, 3); }
static void u_UnregisterDeviceNotification(void) { RET(1, 1); }
static void u_ChangeDisplaySettingsA(void) { RET(0, 2); }           /* DISP_CHANGE_SUCCESSFUL */
static void u_CharLowerBuffA(void) {
    char *p = ASTR(0);
    uint32_t n = A32(1);
    for (uint32_t i = 0; i < n; i++) if (p[i] >= 'A' && p[i] <= 'Z') p[i] += 32;
    RET(n, 2);
}
static void u_GetClipCursor(void) {                                 /* the whole screen */
    uint32_t r = A32(0);
    MEM32(r) = 0, MEM32(r + 4) = 0, MEM32(r + 8) = 1920, MEM32(r + 12) = 1080;
    RET(1, 1);
}
static void u_GetWindowThreadProcessId(void) {                      /* (hwnd, &pid): the game's own */
    if (A32(1)) MEM32(A32(1)) = ffx_call_shim(ffx_find_shim("GetCurrentProcessId"), 0, NULL);
    RET(ffx_call_shim(ffx_find_shim("GetCurrentThreadId"), 0, NULL), 2);
}
static void u_SetParent(void) { RET(0, 2); }
/* WINDOWINFO (60 bytes): the window and client rects from GetWindowRect/GetClientRect */
static void u_GetWindowInfo(void) {
    uint32_t hwnd = A32(0), wi = A32(1);
    memset(hle_ptr(wi + 4), 0, 56);
    MEM32(wi) = 60;
    uint32_t a[2] = { hwnd, wi + 4 };
    ffx_call_shim(ffx_find_shim("GetWindowRect"), 2, a);
    uint32_t c[2] = { hwnd, wi + 20 };
    ffx_call_shim(ffx_find_shim("GetClientRect"), 2, c);
    MEM32(wi + 36) = 0x16CF0000u;                                    /* WS_OVERLAPPEDWINDOW | WS_VISIBLE */
    MEM32(wi + 44) = 1;                                              /* WS_ACTIVECAPTION */
    RET(1, 2);
}

/* wsprintfW(buf, fmt, ...): cdecl (the caller pops); %s %d %i %u %x %X %c %%, widths */
static void u_wsprintfW(void) {
    uint32_t out = A32(0), fmt = A32(1), ai = 2, k = 0;
    for (uint32_t i = 0; MEM16(fmt + 2 * i) && k < 1023; i++) {
        uint16_t c = MEM16(fmt + 2 * i);
        if (c != '%') { MEM16(out + 2 * k++) = c; continue; }
        char spec[16] = "%";
        int sn = 1;
        while (sn < 12) {
            uint16_t d = MEM16(fmt + 2 * ++i);
            if (!d) { i--; break; }
            if (d == 'l' || d == 'h') continue;                      /* size: all 32-bit here */
            spec[sn++] = (char)d;
            if (strchr("sdiuxXc%", (char)d)) break;
        }
        spec[sn] = 0;
        char t = spec[sn - 1];
        char buf[256];
        if (t == '%') { MEM16(out + 2 * k++) = '%'; continue; }
        if (t == 's') {
            uint32_t s = A32(ai++);
            for (uint32_t j = 0; s && MEM16(s + 2 * j) && k < 1023; j++) MEM16(out + 2 * k++) = MEM16(s + 2 * j);
            continue;
        }
        snprintf(buf, sizeof buf, spec, A32(ai++));
        for (char *b = buf; *b && k < 1023; b++) MEM16(out + 2 * k++) = (uint8_t)*b;
    }
    MEM16(out + 2 * k) = 0;
    RET(k, 0);
}

static const win32hle_shim g_user[] = {
    { "RegisterDeviceNotificationA",  u_RegisterDeviceNotificationA },
    { "UnregisterDeviceNotification", u_UnregisterDeviceNotification },
    { "ChangeDisplaySettingsA",       u_ChangeDisplaySettingsA },
    { "CharLowerBuffA",               u_CharLowerBuffA },
    { "GetClipCursor",                u_GetClipCursor },
    { "GetWindowThreadProcessId",     u_GetWindowThreadProcessId },
    { "SetParent",                    u_SetParent },
    { "GetWindowInfo",                u_GetWindowInfo },
    { "wsprintfW",                    u_wsprintfW },
    { 0, 0 }
};

void ffx_user32_register(void) { win32hle_register(g_user); }
