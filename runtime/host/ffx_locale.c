/* ffx_locale.c - the wide-character locale calls, for the VC++ 2012 runtime.
 *
 * win32hle fails LCMapStringW, GetStringTypeW, CompareStringW and GetLocaleInfoW (as
 * Windows 95 did), so an older CRT takes its ANSI paths. MSVCR110 has no ANSI paths: its
 * startup builds the ctype and case tables with these calls and fails without them
 * ("R6030 CRT not initialized"). Here they answer for UTF-16 code units with Latin-1's
 * classes and case pairs (the C locale and English text); other characters are
 * "defined" and caseless.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "win32hle.h"
#include "ffx_shims.h"

#define C1_UPPER 0x001
#define C1_LOWER 0x002
#define C1_DIGIT 0x004
#define C1_SPACE 0x008
#define C1_PUNCT 0x010
#define C1_CNTRL 0x020
#define C1_BLANK 0x040
#define C1_XDIGIT 0x080
#define C1_ALPHA 0x100
#define C1_DEFINED 0x200

static int is_up(uint32_t c) { return (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7); }
static int is_lo(uint32_t c) { return (c >= 'a' && c <= 'z') || (c >= 0xDF && c <= 0xFF && c != 0xF7); }
static uint32_t to_lo(uint32_t c) { return is_up(c) ? c + 32 : c; }
static uint32_t to_up(uint32_t c) { return is_lo(c) && c != 0xDF && c != 0xFF ? c - 32 : c; }

static uint16_t ctype1(uint32_t c) {
    uint16_t t = C1_DEFINED;
    if (c < 0x20 || c == 0x7F || (c >= 0x80 && c < 0xA0)) t |= C1_CNTRL;
    if (c == ' ' || c == '\t' || c == 0xA0) t |= C1_BLANK;
    if (c == ' ' || (c >= 9 && c <= 13) || c == 0xA0) t |= C1_SPACE;
    if (c >= '0' && c <= '9') t |= C1_DIGIT | C1_XDIGIT;
    if ((c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')) t |= C1_XDIGIT;
    if (is_up(c)) t |= C1_UPPER | C1_ALPHA;
    if (is_lo(c)) t |= C1_LOWER | C1_ALPHA;
    if (c > 0xFF) t |= C1_ALPHA;                     /* letters of other scripts, as far as the CRT cares */
    if (!(t & (C1_ALPHA | C1_DIGIT | C1_CNTRL | C1_SPACE)) && c < 0x100) t |= C1_PUNCT;
    return t;
}

static uint32_t wlen(uint32_t s, int32_t n) {
    if (n >= 0) return (uint32_t)n;
    uint32_t k = 0;
    while (MEM16(s + 2 * k)) k++;
    return k + 1;                                     /* -1: up to and with the NUL */
}

static void k_GetStringTypeW(void) {                   /* (type, src, n, out) */
    uint32_t type = A32(0), src = A32(1), out = A32(3);
    uint32_t n = wlen(src, (int32_t)A32(2));
    for (uint32_t i = 0; i < n; i++)
        MEM16(out + 2 * i) = type == 1 ? ctype1(MEM16(src + 2 * i)) : 0;
    RET(1, 4);
}
static void k_GetStringTypeExW(void) {                 /* (lcid, type, src, n, out) */
    uint32_t type = A32(1), src = A32(2), out = A32(4);
    uint32_t n = wlen(src, (int32_t)A32(3));
    for (uint32_t i = 0; i < n; i++)
        MEM16(out + 2 * i) = type == 1 ? ctype1(MEM16(src + 2 * i)) : 0;
    RET(1, 5);
}

#define LCMAP_LOWERCASE 0x100
#define LCMAP_UPPERCASE 0x200
#define LCMAP_SORTKEY   0x400
static void k_LCMapStringW(void) {                     /* (lcid, flags, src, n, dst, cap) */
    uint32_t flags = A32(1), src = A32(2), dst = A32(4), cap = A32(5);
    uint32_t n = wlen(src, (int32_t)A32(3));
    if (flags & LCMAP_SORTKEY) {                       /* bytes: each unit's case-folded value, high byte first */
        uint32_t need = 2 * n + 1;
        if (!cap) RET(need, 6);
        if (cap < need) { hle_set_last_error(122); RET(0, 6); }
        for (uint32_t i = 0; i < n; i++) {
            uint32_t c = to_lo(MEM16(src + 2 * i));
            MEM8(dst + 2 * i) = (uint8_t)(c >> 8), MEM8(dst + 2 * i + 1) = (uint8_t)c;
        }
        MEM8(dst + 2 * n) = 0;
        RET(need, 6);
    }
    if (!cap) RET(n, 6);
    if (cap < n) { hle_set_last_error(122); RET(0, 6); }
    for (uint32_t i = 0; i < n; i++) {
        uint32_t c = MEM16(src + 2 * i);
        MEM16(dst + 2 * i) = (uint16_t)(flags & LCMAP_LOWERCASE ? to_lo(c) : flags & LCMAP_UPPERCASE ? to_up(c) : c);
    }
    RET(n, 6);
}
static void k_LCMapStringEx(void) {                    /* (name, flags, src, n, dst, cap, ver, res, sort) */
    uint32_t a[6] = { 0x409, A32(1), A32(2), A32(3), A32(4), A32(5) };
    RET(ffx_call_shim(k_LCMapStringW, 6, a), 9);
}

static void k_CompareStringW(void) {                   /* (lcid, flags, s1, n1, s2, n2) */
    uint32_t flags = A32(1), s1 = A32(2), s2 = A32(4);
    int32_t n1 = (int32_t)A32(3), n2 = (int32_t)A32(5);
    uint32_t l1 = n1 < 0 ? wlen(s1, -1) - 1 : (uint32_t)n1, l2 = n2 < 0 ? wlen(s2, -1) - 1 : (uint32_t)n2;
    for (uint32_t i = 0; i < l1 && i < l2; i++) {
        uint32_t a = MEM16(s1 + 2 * i), b = MEM16(s2 + 2 * i);
        if (flags & 1) a = to_lo(a), b = to_lo(b);    /* NORM_IGNORECASE */
        if (a != b) RET(a < b ? 1 : 3, 6);
    }
    RET(l1 < l2 ? 1 : l1 > l2 ? 3 : 2, 6);
}
static void k_CompareStringEx(void) {                  /* (name, flags, s1, n1, s2, n2, ver, res, param) */
    uint32_t a[6] = { 0x409, A32(1), A32(2), A32(3), A32(4), A32(5) };
    RET(ffx_call_shim(k_CompareStringW, 6, a), 9);
}

/* GetLocaleInfoW: the A answer widened; LOCALE_RETURN_NUMBER answers a DWORD */
static void k_GetLocaleInfoW(void) {                   /* (lcid, type, buf, cap) */
    uint32_t lcid = A32(0), type = A32(1), buf = A32(2), cap = A32(3);
    static recomp_func_t a_fn;
    if (!a_fn) a_fn = ffx_find_shim("GetLocaleInfoA");
    uint32_t mark = hle_scratch_mark(), tmp = hle_scratch(256);
    uint32_t a[4] = { lcid, type & ~0x20000000u, tmp, 256 };
    uint32_t n = a_fn ? ffx_call_shim(a_fn, 4, a) : 0;
    uint32_t ret = 0;
    if (n && (type & 0x20000000u)) {                   /* LOCALE_RETURN_NUMBER */
        uint32_t v = 0;
        for (const char *p = (const char *)hle_ptr(tmp); *p >= '0' && *p <= '9'; p++) v = v * 10 + (uint32_t)(*p - '0');
        if (!cap) ret = 2;
        else if (cap >= 2) MEM32(buf) = v, ret = 2;
    } else if (n) {
        if (!cap) ret = n;
        else if (cap >= n) {
            for (uint32_t i = 0; i < n; i++) MEM16(buf + 2 * i) = MEM8(tmp + i);
            ret = n;
        } else hle_set_last_error(122);
    }
    hle_scratch_release(mark);
    RET(ret, 4);
}
static void k_GetLocaleInfoEx(void) {                  /* (name, type, buf, cap) */
    uint32_t a[4] = { 0x409, A32(1), A32(2), A32(3) };
    RET(ffx_call_shim(k_GetLocaleInfoW, 4, a), 4);
}
static void k_GetUserDefaultLocaleName(void) {         /* (buf, cap) */
    const char *n = "en-US";
    uint32_t buf = A32(0), cap = A32(1);
    if (cap < 6) RET(0, 2);
    for (int i = 0; i < 6; i++) MEM16(buf + 2 * i) = (uint8_t)n[i];
    RET(6, 2);
}
static void k_IsValidLocaleName(void) { RET(1, 1); }

static const win32hle_shim g_locale[] = {
    { "GetStringTypeW",          k_GetStringTypeW },
    { "GetStringTypeExW",        k_GetStringTypeExW },
    { "LCMapStringW",            k_LCMapStringW },
    { "LCMapStringEx",           k_LCMapStringEx },
    { "CompareStringW",          k_CompareStringW },
    { "CompareStringEx",         k_CompareStringEx },
    { "GetLocaleInfoW",          k_GetLocaleInfoW },
    { "GetLocaleInfoEx",         k_GetLocaleInfoEx },
    { "GetUserDefaultLocaleName", k_GetUserDefaultLocaleName },
    { "IsValidLocaleName",       k_IsValidLocaleName },
    { 0, 0 }
};

void ffx_locale_register(void) { win32hle_register(g_locale); }
