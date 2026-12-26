/* ffx_shell.c - SHELL32, SHLWAPI, OLEAUT32 strings, VERSION, DBGHELP, and IMM32 (XInput: ffx_xinput.c)
 * calls FFX makes that win32hle does not answer.
 *
 * Folders: SHGetFolderPath answers a folder inside the game folder (guest C:), made on
 * first use, so the game's saves and settings ("My Documents\SQUARE ENIX\...") stay with
 * the game files on the device: C:\User\Documents, C:\User\AppData and so on.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "win32hle.h"
#include "ffx_shims.h"

static uint32_t wcslen_g(uint32_t s) { uint32_t n = 0; while (MEM16(s + 2 * n)) n++; return n; }
static void put_w(uint32_t dst, const char *s) { uint32_t i = 0; for (; s[i]; i++) MEM16(dst + 2 * i) = (uint8_t)s[i]; MEM16(dst + 2 * i) = 0; }

static const char *folder_of(uint32_t csidl) {
    switch (csidl & 0xFF) {
    case 0x05: return "Documents";          /* CSIDL_PERSONAL */
    case 0x1A: return "AppData";            /* CSIDL_APPDATA */
    case 0x1C: return "LocalAppData";       /* CSIDL_LOCAL_APPDATA */
    case 0x23: return "CommonAppData";      /* CSIDL_COMMON_APPDATA */
    case 0x2E: return "CommonDocuments";
    case 0x10: return "Desktop";
    default:   return NULL;
    }
}
/* the guest folder C:\User\<name>, made on the host too */
static int folder_path(uint32_t csidl, char *out, size_t n) {
    const char *f = folder_of(csidl);
    if (!f) return 0;
    char host[1100];
    snprintf(out, n, "C:\\User");
    hle_host_path(out, host, sizeof host);
    mkdir(host, 0755);
    snprintf(out, n, "C:\\User\\%s", f);
    hle_host_path(out, host, sizeof host);
    mkdir(host, 0755);
    return 1;
}
static void s_SHGetFolderPathW(void) {                  /* (hwnd, csidl, token, flags, path) */
    char p[300];
    if (!folder_path(A32(1), p, sizeof p)) { fprintf(stderr, "[shell] SHGetFolderPath(CSIDL 0x%X): none\n", A32(1)); RET(0x80004005u, 5); }
    put_w(A32(4), p);
    fprintf(stderr, "[shell] SHGetFolderPath(CSIDL 0x%X) -> %s\n", A32(1), p);
    RET(0, 5);
}
static void s_SHGetFolderPathA(void) {
    char p[300];
    if (!folder_path(A32(1), p, sizeof p)) RET(0x80004005u, 5);
    strcpy((char *)APTR(4), p);
    RET(0, 5);
}

/* CommandLineToArgvW(cmd, &argc): one heap block, the pointers then the strings */
static void s_CommandLineToArgvW(void) {
    uint32_t cmd = A32(0), pargc = A32(1), n = wcslen_g(cmd);
    uint32_t blk = hle_va(hle_heap_alloc(4 * (n + 2) + 2 * (n + 2), 1));
    uint32_t strs = blk + 4 * (n + 2), w = strs, argc = 0;
    uint32_t i = 0;
    while (i < n) {
        while (i < n && (MEM16(cmd + 2 * i) == ' ' || MEM16(cmd + 2 * i) == '\t')) i++;
        if (i >= n) break;
        MEM32(blk + 4 * argc++) = w;
        int q = 0;
        while (i < n && (q || (MEM16(cmd + 2 * i) != ' ' && MEM16(cmd + 2 * i) != '\t'))) {
            uint16_t c = MEM16(cmd + 2 * i++);
            if (c == '"') { q = !q; continue; }
            MEM16(w) = c, w += 2;
        }
        MEM16(w) = 0, w += 2;
    }
    MEM32(blk + 4 * argc) = 0;
    if (pargc) MEM32(pargc) = argc;
    RET(blk, 2);
}
static void s_ShellExecuteW(void) {                     /* (hwnd, op, file, params, dir, show): opens nothing */
    fprintf(stderr, "[shell] ShellExecuteW: not opened\n");
    RET(2, 6);                                           /* ERROR_FILE_NOT_FOUND (<= 32: failed) */
}

/* SHLWAPI paths */
static void s_PathRemoveFileSpecW(void) {
    uint32_t p = A32(0), n = wcslen_g(p), cut = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < n; i++) if (MEM16(p + 2 * i) == '\\' || MEM16(p + 2 * i) == '/') cut = i;
    if (cut == 0xFFFFFFFFu) RET(0, 1);
    if (cut == 2 && MEM16(p + 2) == ':') cut = 3;        /* C:\ stays a root */
    MEM16(p + 2 * cut) = 0;
    RET(1, 1);
}
static void s_PathRemoveFileSpecA(void) {
    char *p = ASTR(0), *s = strrchr(p, '\\'), *f = strrchr(p, '/');
    if (f > s) s = f;
    if (!s) RET(0, 1);
    if (s == p + 2 && p[1] == ':') s++;
    *s = 0;
    RET(1, 1);
}
static void s_PathCombineW(void) {                      /* (dst, dir, file) */
    uint32_t d = A32(0), a = A32(1), b = A32(2), k = 0;
    uint16_t tmp[600];
    if (a) for (uint32_t i = 0; MEM16(a + 2 * i) && k < 500; i++) tmp[k++] = MEM16(a + 2 * i);
    if (b && (MEM16(b) == '\\' || (MEM16(b) && MEM16(b + 2) == ':'))) k = 0;
    if (b && MEM16(b)) {
        if (k && tmp[k - 1] != '\\' && tmp[k - 1] != '/') tmp[k++] = '\\';
        for (uint32_t i = 0; MEM16(b + 2 * i) && k < 598; i++) tmp[k++] = MEM16(b + 2 * i);
    }
    for (uint32_t i = 0; i < k; i++) MEM16(d + 2 * i) = tmp[i];
    MEM16(d + 2 * k) = 0;
    RET(d, 3);
}
static void s_PathCombineA(void) {
    char *d = ASTR(0), tmp[600] = "";
    const char *a = ASTR(1), *b = ASTR(2);
    if (a) snprintf(tmp, sizeof tmp, "%s", a);
    if (b && (b[0] == '\\' || (b[0] && b[1] == ':'))) tmp[0] = 0;
    if (b && *b) {
        size_t k = strlen(tmp);
        if (k && tmp[k - 1] != '\\' && tmp[k - 1] != '/') strcat(tmp, "\\");
        strncat(tmp, b, sizeof tmp - strlen(tmp) - 1);
    }
    strcpy(d, tmp);
    RET(hle_va(d), 3);
}

/* OLEAUT32 BSTRs: a length prefix, then the WCHARs and a NUL */
static uint32_t bstr(uint32_t src, uint32_t n) {
    uint8_t *b = (uint8_t *)hle_heap_alloc(4 + 2 * n + 2, 1);
    uint32_t va = hle_va(b);
    MEM32(va) = 2 * n;
    for (uint32_t i = 0; src && i < n; i++) MEM16(va + 4 + 2 * i) = MEM16(src + 2 * i);
    return va + 4;
}
static void s_SysAllocString(void)    { uint32_t s = A32(0); RET(s ? bstr(s, wcslen_g(s)) : 0, 1); }
static void s_SysAllocStringLen(void) { RET(bstr(A32(0), A32(1)), 2); }
static void s_SysFreeString(void)     { if (A32(0)) hle_heap_free(hle_ptr(A32(0) - 4)); RET(0, 1); }
static void s_CoTaskMemFree(void)     { if (A32(0)) hle_heap_free(APTR(0)); RET(0, 1); }
static void s_PropVariantClear(void)  { if (A32(0)) memset(APTR(0), 0, 16); RET(0, 1); }
static void s_CoSetProxyBlanket(void) { RET(0, 8); }

static void s_VerQueryValueW(void) {                    /* (block, subblock, &ptr, &len): nothing */
    if (A32(2)) MEM32(A32(2)) = 0;
    if (A32(3)) MEM32(A32(3)) = 0;
    RET(0, 4);
}
static void s_MiniDumpWriteDump(void) { RET(0, 7); }
static void s_ImmAssociateContext(void) { RET(0, 2); }


static const win32hle_shim g_shell[] = {
    { "SHGetFolderPathW",     s_SHGetFolderPathW },
    { "SHGetFolderPathA",     s_SHGetFolderPathA },
    { "CommandLineToArgvW",   s_CommandLineToArgvW },
    { "ShellExecuteW",        s_ShellExecuteW },
    { "PathRemoveFileSpecW",  s_PathRemoveFileSpecW },
    { "PathRemoveFileSpecA",  s_PathRemoveFileSpecA },
    { "PathCombineW",         s_PathCombineW },
    { "PathCombineA",         s_PathCombineA },
    { "SysAllocString",       s_SysAllocString },
    { "SysAllocStringLen",    s_SysAllocStringLen },
    { "SysFreeString",        s_SysFreeString },
    { "CoTaskMemFree",        s_CoTaskMemFree },
    { "PropVariantClear",     s_PropVariantClear },
    { "CoSetProxyBlanket",    s_CoSetProxyBlanket },
    { "VerQueryValueW",       s_VerQueryValueW },
    { "MiniDumpWriteDump",    s_MiniDumpWriteDump },
    { "ImmAssociateContext",  s_ImmAssociateContext },
    { 0, 0 }
};

void ffx_shell_register(void) { win32hle_register(g_shell); }
