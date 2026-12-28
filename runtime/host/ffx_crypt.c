/* ffx_crypt.c - the CryptoAPI hashing FFX and FFX-2 import: acquire a provider, hash data
 * (MD5, SHA-1 or SHA-256), read the value. The algorithms from their standards (RFC 1321,
 * FIPS 180-4). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "win32hle.h"

#define CALG_MD5    0x8003u
#define CALG_SHA1   0x8004u
#define CALG_SHA256 0x800Cu
#define NTE_BAD_ALGID 0x80090008u

typedef struct {
    uint32_t alg, len_bytes;
    uint64_t total;
    uint32_t h[8];
    uint8_t buf[64];
    uint32_t nbuf;
    int done;
    uint8_t out[32];
} hash_t;

static uint32_t rol(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }
static uint32_t ror(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

static void md5_block(uint32_t *h, const uint8_t *p) {
    static const uint32_t K[64] = {
        0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
        0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
        0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
        0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
        0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
        0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
        0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
        0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391 };
    static const int S[64] = { 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 5, 9, 14, 20, 5, 9, 14, 20,
                               5, 9, 14, 20, 5, 9, 14, 20, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
                               6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21 };
    uint32_t m[16], a = h[0], b = h[1], c = h[2], d = h[3];
    for (int i = 0; i < 16; i++) m[i] = (uint32_t)p[4 * i] | (uint32_t)p[4 * i + 1] << 8 | (uint32_t)p[4 * i + 2] << 16 | (uint32_t)p[4 * i + 3] << 24;
    for (int i = 0; i < 64; i++) {
        uint32_t f;
        int g;
        if (i < 16) f = (b & c) | (~b & d), g = i;
        else if (i < 32) f = (d & b) | (~d & c), g = (5 * i + 1) & 15;
        else if (i < 48) f = b ^ c ^ d, g = (3 * i + 5) & 15;
        else f = c ^ (b | ~d), g = (7 * i) & 15;
        uint32_t t = d;
        d = c, c = b;
        b = b + rol(a + f + K[i] + m[g], S[i]);
        a = t;
    }
    h[0] += a, h[1] += b, h[2] += c, h[3] += d;
}

static void sha1_block(uint32_t *h, const uint8_t *p) {
    uint32_t w[80], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    for (int i = 0; i < 80; i++) {
        uint32_t f, k;
        if (i < 20) f = (b & c) | (~b & d), k = 0x5A827999;
        else if (i < 40) f = b ^ c ^ d, k = 0x6ED9EBA1;
        else if (i < 60) f = (b & c) | (b & d) | (c & d), k = 0x8F1BBCDC;
        else f = b ^ c ^ d, k = 0xCA62C1D6;
        uint32_t t = rol(a, 5) + f + e + k + w[i];
        e = d, d = c, c = rol(b, 30), b = a, a = t;
    }
    h[0] += a, h[1] += b, h[2] += c, h[3] += d, h[4] += e;
}

static void sha256_block(uint32_t *h, const uint8_t *p) {
    static const uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };
    uint32_t w[64], v[8];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    memcpy(v, h, 32);
    for (int i = 0; i < 64; i++) {
        uint32_t S1 = ror(v[4], 6) ^ ror(v[4], 11) ^ ror(v[4], 25), ch = (v[4] & v[5]) ^ (~v[4] & v[6]);
        uint32_t t1 = v[7] + S1 + ch + K[i] + w[i];
        uint32_t S0 = ror(v[0], 2) ^ ror(v[0], 13) ^ ror(v[0], 22), mj = (v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]);
        uint32_t t2 = S0 + mj;
        memmove(v + 1, v, 28);
        v[4] += t1, v[0] = t1 + t2;
    }
    for (int i = 0; i < 8; i++) h[i] += v[i];
}

static void block(hash_t *s, const uint8_t *p) {
    if (s->alg == CALG_MD5) md5_block(s->h, p);
    else if (s->alg == CALG_SHA1) sha1_block(s->h, p);
    else sha256_block(s->h, p);
}

static void hash_init(hash_t *s, uint32_t alg) {
    memset(s, 0, sizeof *s);
    s->alg = alg;
    if (alg == CALG_MD5) {
        static const uint32_t i[4] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 };
        memcpy(s->h, i, 16), s->len_bytes = 16;
    } else if (alg == CALG_SHA1) {
        static const uint32_t i[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
        memcpy(s->h, i, 20), s->len_bytes = 20;
    } else {
        static const uint32_t i[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
        memcpy(s->h, i, 32), s->len_bytes = 32;
    }
}
static void hash_add(hash_t *s, const uint8_t *p, uint32_t n) {
    s->total += n;
    while (n) {
        uint32_t k = 64 - s->nbuf < n ? 64 - s->nbuf : n;
        memcpy(s->buf + s->nbuf, p, k);
        s->nbuf += k, p += k, n -= k;
        if (s->nbuf == 64) block(s, s->buf), s->nbuf = 0;
    }
}
static void hash_end(hash_t *s) {
    if (s->done) return;
    uint64_t bits = s->total * 8;
    uint8_t pad = 0x80, zero = 0, len[8];
    uint64_t keep = s->total;
    hash_add(s, &pad, 1);
    while (s->nbuf != 56) hash_add(s, &zero, 1);
    for (int i = 0; i < 8; i++) len[i] = s->alg == CALG_MD5 ? (uint8_t)(bits >> (8 * i)) : (uint8_t)(bits >> (56 - 8 * i));
    hash_add(s, len, 8);
    s->total = keep;
    for (uint32_t i = 0; i < s->len_bytes / 4; i++) {
        uint32_t w = s->h[i];
        if (s->alg == CALG_MD5) s->out[4 * i] = (uint8_t)w, s->out[4 * i + 1] = (uint8_t)(w >> 8), s->out[4 * i + 2] = (uint8_t)(w >> 16), s->out[4 * i + 3] = (uint8_t)(w >> 24);
        else s->out[4 * i] = (uint8_t)(w >> 24), s->out[4 * i + 1] = (uint8_t)(w >> 16), s->out[4 * i + 2] = (uint8_t)(w >> 8), s->out[4 * i + 3] = (uint8_t)w;
    }
    s->done = 1;
}

void ffx_md5(const void *p, uint32_t n, uint8_t out[16]) {      /* ffx_mods.c */
    hash_t s;
    hash_init(&s, CALG_MD5), hash_add(&s, p, n), hash_end(&s);
    memcpy(out, s.out, 16);
}

/* a file's SHA-256 as lower-case hex (ffx_release.c); 0 if it cannot be read */
int ffx_sha256_file(const char *path, char hex[65]) {
    static uint8_t buf[1 << 16];
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    hash_t s;
    size_t n;
    hash_init(&s, CALG_SHA256);
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) hash_add(&s, buf, (uint32_t)n);
    int ok = !ferror(f);
    fclose(f);
    hash_end(&s);
    for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", s.out[i]);
    return ok;
}

/* handles: a hash is a host pointer kept in a table, its index + 0x100 the handle */
#define MAXH 64
static hash_t *g_h[MAXH];

static void k_CryptAcquireContextA(void) { if (A32(0)) MEM32(A32(0)) = 0xC0DE0001u; RET(1, 5); }
static void k_CryptReleaseContext(void) { RET(1, 2); }
static void k_CryptCreateHash(void) {                      /* (prov, alg, key, flags, &hash) */
    uint32_t alg = A32(1);
    if (alg != CALG_MD5 && alg != CALG_SHA1 && alg != CALG_SHA256) {
        fprintf(stderr, "[crypt] hash algorithm 0x%X not written\n", alg);
        hle_set_last_error(NTE_BAD_ALGID);
        RET(0, 5);
    }
    static int told;
    if (!told++) fprintf(stderr, "[crypt] hashing with %s\n", alg == CALG_MD5 ? "MD5" : alg == CALG_SHA1 ? "SHA-1" : "SHA-256");
    for (int i = 0; i < MAXH; i++)
        if (!g_h[i]) {
            g_h[i] = (hash_t *)malloc(sizeof(hash_t));
            hash_init(g_h[i], alg);
            MEM32(A32(4)) = 0x100u + (uint32_t)i;
            RET(1, 5);
        }
    hle_fatal("[crypt] more than %d hashes at once", MAXH);
}
static hash_t *of(uint32_t h) { return h >= 0x100 && h < 0x100 + MAXH ? g_h[h - 0x100] : NULL; }
static void k_CryptHashData(void) {                        /* (hash, data, len, flags) */
    hash_t *s = of(A32(0));
    if (!s || s->done) RET(0, 4);
    if (A32(2)) hash_add(s, (const uint8_t *)hle_ptr(A32(1)), A32(2));
    RET(1, 4);
}
static void k_CryptGetHashParam(void) {                    /* (hash, param, data, &len, flags) */
    hash_t *s = of(A32(0));
    if (!s || !A32(3)) RET(0, 5);
    uint32_t param = A32(1), want = MEM32(A32(3));
    uint8_t tmp[32];
    uint32_t n;
    if (param == 2) { hash_end(s); memcpy(tmp, s->out, s->len_bytes); n = s->len_bytes; }     /* HP_HASHVAL */
    else if (param == 4) { memcpy(tmp, &s->len_bytes, 4); n = 4; }                             /* HP_HASHSIZE */
    else if (param == 1) { memcpy(tmp, &s->alg, 4); n = 4; }                                   /* HP_ALGID */
    else { fprintf(stderr, "[crypt] CryptGetHashParam(%u)\n", param); RET(0, 5); }
    MEM32(A32(3)) = n;
    if (!A32(2)) RET(1, 5);
    if (want < n) { hle_set_last_error(234); RET(0, 5); }                                     /* ERROR_MORE_DATA */
    memcpy(hle_ptr(A32(2)), tmp, n);
    RET(1, 5);
}
static void k_CryptDestroyHash(void) {
    hash_t *s = of(A32(0));
    if (s) { free(s); g_h[A32(0) - 0x100] = NULL; }
    RET(1, 1);
}

static const win32hle_shim g_crypt[] = {
    { "CryptAcquireContextA", k_CryptAcquireContextA },
    { "CryptReleaseContext",  k_CryptReleaseContext },
    { "CryptCreateHash",      k_CryptCreateHash },
    { "CryptHashData",        k_CryptHashData },
    { "CryptGetHashParam",    k_CryptGetHashParam },
    { "CryptDestroyHash",     k_CryptDestroyHash },
    { 0, 0 }
};
void ffx_crypt_register(void) { win32hle_register(g_crypt); }

/* FFX_CRYPT_SELFTEST: the standard test vectors ("abc") */
void ffx_crypt_selftest(void) {
    static const struct { uint32_t alg; const char *hex; } v[] = {
        { CALG_MD5, "900150983cd24fb0d6963f7d28e17f72" },
        { CALG_SHA1, "a9993e364706816aba3e25717850c26c9cd0d89d" },
        { CALG_SHA256, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" } };
    for (int i = 0; i < 3; i++) {
        hash_t s;
        hash_init(&s, v[i].alg);
        hash_add(&s, (const uint8_t *)"abc", 3);
        hash_end(&s);
        char hex[65];
        for (uint32_t j = 0; j < s.len_bytes; j++) sprintf(hex + 2 * j, "%02x", s.out[j]);
        fprintf(stderr, "[crypt] selftest %s: %s\n", hex, strcmp(hex, v[i].hex) ? "WRONG" : "ok");
    }
}
