/* dxbc.c - DXBC shader model 4 to SPIR-V 1.0 for Vulkan. See dxbc.h.
 *
 * One pass over the shader's tokens: declarations make the SPIR-V variables, every instruction
 * becomes SPIR-V in place. Registers (r#, v#, o#) are function variables of uvec4 holding the
 * bits, as D3D's registers are untyped: an instruction loads its operands as the type it works
 * in (float, int or uint), works on all four components and writes the ones its mask names.
 * Moves keep the bits (no float NaN on the way). D3D's structured flow (if/else, loop, break)
 * maps onto SPIR-V's merge and continue blocks.
 *
 * Covers what FFX's 977 shaders use (tools/dxbc_survey.py) and the rest of shader model 4's
 * arithmetic; anything else (switch, subroutines, indexable temps, geometry shaders) fails with
 * its name, so a shader is never translated half right. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dxbc.h"

/* ---------------------------------------------------------------- SPIR-V words */
typedef struct { uint32_t *w; uint32_t n, cap; } wb;
static void wput(wb *b, uint32_t v) {
    if (b->n == b->cap) b->cap = b->cap ? b->cap * 2 : 256, b->w = (uint32_t *)realloc(b->w, b->cap * 4u);
    b->w[b->n++] = v;
}
static void ins(wb *b, uint32_t op, const uint32_t *a, uint32_t n) {
    wput(b, (n + 1) << 16 | op);
    for (uint32_t i = 0; i < n; i++) wput(b, a[i]);
}
#define ARGS(...) (const uint32_t[]){ __VA_ARGS__ }, (uint32_t)(sizeof((const uint32_t[]){ __VA_ARGS__ }) / 4)
#define I(b, op, ...) ins(b, op, ARGS(__VA_ARGS__))
static void ins_str(wb *b, uint32_t op, const uint32_t *pre, uint32_t npre, const char *s, const uint32_t *post, uint32_t npost) {
    uint32_t sl = (uint32_t)strlen(s) / 4 + 1;
    wput(b, (1 + npre + sl + npost) << 16 | op);
    for (uint32_t i = 0; i < npre; i++) wput(b, pre[i]);
    for (uint32_t i = 0; i < sl; i++) {
        uint32_t w = 0;
        for (uint32_t k = 0; k < 4; k++) { size_t at = i * 4 + k; if (at < strlen(s)) w |= (uint32_t)(uint8_t)s[at] << (8 * k); }
        wput(b, w);
    }
    for (uint32_t i = 0; i < npost; i++) wput(b, post[i]);
}

/* opcodes */
enum {
    OpExtInstImport = 11, OpExtInst = 12, OpMemoryModel = 14, OpEntryPoint = 15, OpExecutionMode = 16, OpCapability = 17,
    OpTypeVoid = 19, OpTypeBool = 20, OpTypeInt = 21, OpTypeFloat = 22, OpTypeVector = 23, OpTypeImage = 25,
    OpTypeSampler = 26, OpTypeSampledImage = 27, OpTypeArray = 28, OpTypeStruct = 30, OpTypePointer = 32,
    OpTypeFunction = 33, OpConstant = 43, OpConstantComposite = 44, OpConstantNull = 46, OpFunction = 54,
    OpFunctionEnd = 56, OpVariable = 59, OpLoad = 61, OpStore = 62, OpAccessChain = 65, OpDecorate = 71,
    OpMemberDecorate = 72, OpVectorShuffle = 79, OpCompositeConstruct = 80, OpCompositeExtract = 81,
    OpSampledImage = 86, OpImageSampleImplicitLod = 87, OpImageSampleExplicitLod = 88,
    OpImageSampleDrefImplicitLod = 89, OpImageSampleDrefExplicitLod = 90, OpImageFetch = 95,
    OpImageQuerySizeLod = 103, OpImageQuerySize = 104, OpImageQueryLevels = 106, OpImageQuerySamples = 107,
    OpConvertFToU = 109, OpConvertFToS = 110, OpConvertSToF = 111, OpConvertUToF = 112, OpBitcast = 124,
    OpSNegate = 126, OpFNegate = 127, OpIAdd = 128, OpFAdd = 129, OpISub = 130, OpFSub = 131, OpIMul = 132,
    OpFMul = 133, OpUDiv = 134, OpFDiv = 136, OpUMod = 137, OpDot = 148, OpUMulExtended = 151,
    OpSMulExtended = 152, OpSelect = 169, OpIEqual = 170, OpINotEqual = 171, OpUGreaterThanEqual = 174,
    OpSGreaterThanEqual = 175, OpULessThan = 176, OpSLessThan = 177, OpFOrdEqual = 180, OpFUnordNotEqual = 183,
    OpFOrdLessThan = 184, OpFOrdGreaterThanEqual = 190, OpShiftRightLogical = 194, OpShiftRightArithmetic = 195,
    OpShiftLeftLogical = 196, OpBitwiseOr = 197, OpBitwiseXor = 198, OpBitwiseAnd = 199, OpNot = 200,
    OpDPdx = 207, OpDPdy = 208, OpLoopMerge = 246, OpSelectionMerge = 247, OpLabel = 248, OpBranch = 249,
    OpBranchConditional = 250, OpKill = 252, OpReturn = 253,
};
/* GLSL.std.450 */
enum { GRoundEven = 2, GTrunc = 3, GFAbs = 4, GSAbs = 5, GFloor = 8, GCeil = 9, GFract = 10, GSin = 13, GCos = 14,
       GExp2 = 29, GLog2 = 30, GSqrt = 31, GInverseSqrt = 32, GUMin = 38, GSMin = 39, GUMax = 41, GSMax = 42,
       GNMin = 79, GNMax = 80, GNClamp = 81 };
enum { SC_UniformConstant = 0, SC_Input = 1, SC_Uniform = 2, SC_Output = 3, SC_Private = 6, SC_Function = 7 };
enum { D_Block = 2, D_ArrayStride = 6, D_BuiltIn = 11, D_NoPerspective = 13, D_Flat = 14, D_Centroid = 16,
       D_Sample = 17, D_Location = 30, D_Binding = 33, D_DescriptorSet = 34, D_Offset = 35 };
enum { B_Position = 0, B_FragCoord = 15, B_FrontFacing = 17, B_SampleId = 18, B_FragDepth = 22,
       B_VertexIndex = 42, B_InstanceIndex = 43 };
enum { CapShader = 1, CapSampleRateShading = 35, CapSampled1D = 43, CapSampledBuffer = 46, CapSampledCubeArray = 45,
       CapImageQuery = 50 };

/* ---------------------------------------------------------------- the translator's state */
enum { F = 0, SI = 1, U = 2 };                 /* the type an instruction works in */
enum { K_VOID = 1, K_BOOL, K_INT, K_FLOAT, K_VEC, K_PTR, K_FUNC, K_IMAGE, K_SAMPLER, K_SIMAGE, K_ARRAY, K_BLOCK,
       K_STRUCT2, C_SCALAR, C_COMP2, C_COMP3, C_COMP4, C_NULL };

typedef struct opnd {
    uint32_t type, ncomp, mask, mod, ndim;
    uint8_t sw[4];
    uint32_t imm[4];
    struct { uint32_t imm; struct opnd *rel; } idx[3];
} opnd;

typedef struct {
    wb caps, ep_iface, modes, dec, glob, vars, body;
    uint32_t id;
    struct { uint32_t k[6], id; } *tc;
    uint32_t ntc, captc;
    uint32_t caps_have[4];
    uint32_t glsl, fn;
    int stage;
    ffx_spirv *out;
    char *err;
    int errlen, failed;
    /* registers */
    uint32_t ntemps, *rv;
    uint32_t v_var[32], o_var[32];
    uint32_t v_mask[32], v_sysval[32], v_interp[32];
    uint32_t odepth;
    uint32_t cb_var[14], t_var[32], t_img[32], s_var[16], icb_var, icb_n;
    /* interface */
    struct { uint32_t var, reg, first, B; int kind; } outs[40];
    int nouts;
    int begun, depth_out;
    float cut;                      /* over 0: drop pixels whose first target's alpha is below it */
    /* signatures */
    ffx_sig isg[32], osg[32];
    uint32_t nisg, nosg;
    /* flow */
    struct { int kind; uint32_t merge, cont, header, elsel; int has_else; } cf[64];
    int ncf;
    opnd pool[24];
    int npool;
} X;

static void fail(X *x, const char *fmt, ...) {
    if (x->failed) return;
    x->failed = 1;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(x->err, (size_t)x->errlen, fmt, ap);
    va_end(ap);
}
static uint32_t nid(X *x) { return x->id++; }
static void cap(X *x, uint32_t c) {
    if (x->caps_have[c / 32] & (1u << (c % 32))) return;
    x->caps_have[c / 32] |= 1u << (c % 32);
    I(&x->caps, OpCapability, c);
}

/* types and constants, each made once */
static uint32_t tget(X *x, uint32_t k0, uint32_t k1, uint32_t k2, uint32_t k3, uint32_t k4, uint32_t k5) {
    uint32_t k[6] = { k0, k1, k2, k3, k4, k5 };
    for (uint32_t i = 0; i < x->ntc; i++) if (!memcmp(x->tc[i].k, k, sizeof k)) return x->tc[i].id;
    if (x->ntc == x->captc) x->captc = x->captc ? x->captc * 2 : 128, x->tc = realloc(x->tc, x->captc * sizeof *x->tc);
    uint32_t id = nid(x);
    memcpy(x->tc[x->ntc].k, k, sizeof k);
    x->tc[x->ntc++].id = id;
    wb *g = &x->glob;
    switch (k0) {
    case K_VOID: I(g, OpTypeVoid, id); break;
    case K_BOOL: I(g, OpTypeBool, id); break;
    case K_INT: I(g, OpTypeInt, id, 32, k1); break;
    case K_FLOAT: I(g, OpTypeFloat, id, 32); break;
    case K_VEC: I(g, OpTypeVector, id, k1, k2); break;
    case K_PTR: I(g, OpTypePointer, id, k1, k2); break;
    case K_FUNC: I(g, OpTypeFunction, id, k1); break;
    case K_IMAGE: I(g, OpTypeImage, id, k1, k2, 0, k3, k4, 1, 0); break;
    case K_SAMPLER: I(g, OpTypeSampler, id); break;
    case K_SIMAGE: I(g, OpTypeSampledImage, id, k1); break;
    case K_ARRAY:
        I(g, OpTypeArray, id, k1, k2);
        if (k3) I(&x->dec, OpDecorate, id, D_ArrayStride, k3);
        break;
    case K_BLOCK:
        I(g, OpTypeStruct, id, k1);
        I(&x->dec, OpDecorate, id, D_Block);
        I(&x->dec, OpMemberDecorate, id, 0, D_Offset, 0);
        break;
    case K_STRUCT2: I(g, OpTypeStruct, id, k1, k1); break;
    case C_SCALAR: I(g, OpConstant, k1, id, k2); break;
    case C_COMP2: I(g, OpConstantComposite, k1, id, k2, k3); break;
    case C_COMP3: I(g, OpConstantComposite, k1, id, k2, k3, k4); break;
    case C_COMP4: I(g, OpConstantComposite, k1, id, k2, k3, k4, k5); break;
    case C_NULL: I(g, OpConstantNull, k1, id); break;
    }
    return id;
}
static uint32_t tbase(X *x, int B) { return B == F ? tget(x, K_FLOAT, 0, 0, 0, 0, 0) : tget(x, K_INT, B == SI, 0, 0, 0, 0); }
static uint32_t tv(X *x, int B, uint32_t n) { return n == 1 ? tbase(x, B) : tget(x, K_VEC, tbase(x, B), n, 0, 0, 0); }
static uint32_t tbool(X *x, uint32_t n) {
    uint32_t b = tget(x, K_BOOL, 0, 0, 0, 0, 0);
    return n == 1 ? b : tget(x, K_VEC, b, n, 0, 0, 0);
}
static uint32_t tptr(X *x, uint32_t sc, uint32_t t) { return tget(x, K_PTR, sc, t, 0, 0, 0); }
static uint32_t cs(X *x, int B, uint32_t bits) { return tget(x, C_SCALAR, tbase(x, B), bits, 0, 0, 0); }
static uint32_t cv(X *x, int B, uint32_t n, const uint32_t *bits) {
    if (n == 1) return cs(x, B, bits[0]);
    uint32_t c[4] = { 0 };
    for (uint32_t i = 0; i < n; i++) c[i] = cs(x, B, bits[i]);
    return tget(x, n == 2 ? C_COMP2 : n == 3 ? C_COMP3 : C_COMP4, tv(x, B, n), c[0], c[1], c[2], c[3]);
}
static uint32_t cv4s(X *x, int B, uint32_t bits) { uint32_t b[4] = { bits, bits, bits, bits }; return cv(x, B, 4, b); }

/* instructions into the body */
static uint32_t E(X *x, uint32_t op, uint32_t type, const uint32_t *a, uint32_t n) {
    uint32_t id = nid(x);
    wput(&x->body, (n + 3) << 16 | op);
    wput(&x->body, type);
    wput(&x->body, id);
    for (uint32_t i = 0; i < n; i++) wput(&x->body, a[i]);
    return id;
}
#define EX(x, op, type, ...) E(x, op, type, ARGS(__VA_ARGS__))
#define GL(x, type, inst, ...) E(x, OpExtInst, type, ARGS((x)->glsl, inst, __VA_ARGS__))
static uint32_t load(X *x, uint32_t type, uint32_t ptr) { return EX(x, OpLoad, type, ptr); }
static void store(X *x, uint32_t ptr, uint32_t v) { I(&x->body, OpStore, ptr, v); }
static void label(X *x, uint32_t l) { I(&x->body, OpLabel, l); }
static void branch(X *x, uint32_t l) { I(&x->body, OpBranch, l); }

static uint32_t gvar(X *x, uint32_t sc, uint32_t type) {
    uint32_t id = nid(x);
    I(&x->glob, OpVariable, tptr(x, sc, type), id, sc);
    if (sc == SC_Input || sc == SC_Output) wput(&x->ep_iface, id);
    return id;
}
static uint32_t fvar(X *x, uint32_t type) {
    uint32_t id = nid(x);
    I(&x->vars, OpVariable, tptr(x, SC_Function, type), id, SC_Function, tget(x, C_NULL, type, 0, 0, 0, 0));
    return id;
}
static void deco(X *x, uint32_t id, uint32_t d, uint32_t v) { I(&x->dec, OpDecorate, id, d, v); }
static void deco0(X *x, uint32_t id, uint32_t d) { I(&x->dec, OpDecorate, id, d); }

static uint32_t shuf(X *x, int B, uint32_t v, const uint8_t *s) {
    if (s[0] == 0 && s[1] == 1 && s[2] == 2 && s[3] == 3) return v;
    return EX(x, OpVectorShuffle, tv(x, B, 4), v, v, s[0], s[1], s[2], s[3]);
}
static uint32_t take(X *x, int B, uint32_t v, uint32_t n) {        /* the first n components */
    if (n == 4) return v;
    if (n == 1) return EX(x, OpCompositeExtract, tbase(x, B), v, 0);
    if (n == 2) return EX(x, OpVectorShuffle, tv(x, B, 2), v, v, 0, 1);
    return EX(x, OpVectorShuffle, tv(x, B, 3), v, v, 0, 1, 2);
}
static uint32_t comp(X *x, int B, uint32_t v, uint32_t c) { return EX(x, OpCompositeExtract, tbase(x, B), v, c); }
static uint32_t splat(X *x, int B, uint32_t s) { return EX(x, OpCompositeConstruct, tv(x, B, 4), s, s, s, s); }
static uint32_t cast(X *x, int from, int to, uint32_t v, uint32_t n) { return from == to ? v : EX(x, OpBitcast, tv(x, to, n), v); }
/* old with the components of `nv` that `mask` names put in */
static uint32_t merge4(X *x, int B, uint32_t old, uint32_t nv, uint32_t mask) {
    if (mask == 0xF) return nv;
    return EX(x, OpVectorShuffle, tv(x, B, 4), old, nv, mask & 1 ? 4 : 0, mask & 2 ? 5 : 1, mask & 4 ? 6 : 2, mask & 8 ? 7 : 3);
}

/* ---------------------------------------------------------------- operands */
enum { OT_TEMP = 0, OT_INPUT = 1, OT_OUTPUT = 2, OT_IMM32 = 4, OT_IMM64 = 5, OT_SAMPLER = 6, OT_RESOURCE = 7,
       OT_CB = 8, OT_ICB = 9, OT_ODEPTH = 12, OT_NULL = 13 };

static uint32_t parse_op(X *x, const uint32_t *t, uint32_t j, uint32_t end, opnd *o) {
    memset(o, 0, sizeof *o);
    if (j >= end) { fail(x, "operand past the instruction"); return end; }
    uint32_t tok = t[j++];
    static const uint32_t ncomp[4] = { 0, 1, 4, 0 };
    o->ncomp = ncomp[tok & 3];
    o->mask = 0xF;
    for (int i = 0; i < 4; i++) o->sw[i] = (uint8_t)i;
    uint32_t mode = (tok >> 2) & 3;
    if (o->ncomp == 4) {
        if (mode == 0) o->mask = (tok >> 4) & 0xF;
        else if (mode == 1) for (int i = 0; i < 4; i++) o->sw[i] = (uint8_t)((tok >> (4 + 2 * i)) & 3);
        else for (int i = 0; i < 4; i++) o->sw[i] = (uint8_t)((tok >> 4) & 3);
    } else if (o->ncomp == 1) {
        o->mask = 1;
        for (int i = 0; i < 4; i++) o->sw[i] = 0;
    }
    o->type = (tok >> 12) & 0xFF;
    o->ndim = (tok >> 20) & 3;
    uint32_t ext = tok >> 31;
    while (ext && j < end) {
        uint32_t e = t[j++];
        if ((e & 0x3F) == 1) o->mod = (e >> 6) & 0xFF;
        ext = e >> 31;
    }
    if (o->type == OT_IMM32) {
        uint32_t n = o->ncomp ? o->ncomp : 1;
        for (uint32_t i = 0; i < n && j < end; i++) o->imm[i] = t[j++];
        if (n == 1) o->imm[1] = o->imm[2] = o->imm[3] = o->imm[0];
        return j;
    }
    if (o->type == OT_IMM64) { fail(x, "64-bit immediates"); return end; }
    for (uint32_t d = 0; d < o->ndim; d++) {
        uint32_t rep = (tok >> (22 + 3 * d)) & 7;
        if (rep == 0 || rep == 3) o->idx[d].imm = t[j++];
        else if (rep != 2) { fail(x, "64-bit register index"); return end; }
        if (rep == 2 || rep == 3) {
            if (x->npool >= 24) { fail(x, "too many relative indices"); return end; }
            o->idx[d].rel = &x->pool[x->npool++];
            j = parse_op(x, t, j, end, o->idx[d].rel);
        }
    }
    return j;
}

static uint32_t src(X *x, const opnd *o, int B);
static uint32_t index_of(X *x, const opnd *o, int d) {            /* an int */
    if (!o->idx[d].rel) return cs(x, SI, o->idx[d].imm);
    uint32_t r = comp(x, SI, src(x, o->idx[d].rel, SI), 0);
    return o->idx[d].imm ? EX(x, OpIAdd, tbase(x, SI), r, cs(x, SI, o->idx[d].imm)) : r;
}
static uint32_t mods(X *x, uint32_t v, int B, uint32_t mod) {
    if (mod & 2) v = B == F ? GL(x, tv(x, F, 4), GFAbs, v) : GL(x, tv(x, B, 4), GSAbs, v);
    if (mod & 1) v = EX(x, B == F ? OpFNegate : OpSNegate, tv(x, B, 4), v);
    return v;
}
/* An operand as a vec4 of type B: swizzled, modifiers applied. */
static uint32_t src(X *x, const opnd *o, int B) {
    uint32_t u4 = tv(x, U, 4), v;
    switch (o->type) {
    case OT_IMM32:
        return mods(x, cv(x, B, 4, o->imm), B, o->mod);
    case OT_TEMP:
        if (o->idx[0].imm >= x->ntemps) { fail(x, "r%u past dcl_temps", o->idx[0].imm); return cv4s(x, B, 0); }
        v = load(x, u4, x->rv[o->idx[0].imm]);
        break;
    case OT_INPUT:
        if (o->idx[0].rel || o->idx[0].imm >= 32 || !x->v_var[o->idx[0].imm]) { fail(x, "input v%u not declared", o->idx[0].imm); return cv4s(x, B, 0); }
        v = load(x, u4, x->v_var[o->idx[0].imm]);
        break;
    case OT_CB: {
        uint32_t slot = o->idx[0].imm;
        if (slot >= 14 || !x->cb_var[slot]) { fail(x, "cb%u not declared", slot); return cv4s(x, B, 0); }
        uint32_t p = EX(x, OpAccessChain, tptr(x, SC_Uniform, u4), x->cb_var[slot], cs(x, SI, 0), index_of(x, o, 1));
        v = load(x, u4, p);
        break;
    }
    case OT_ICB: {
        if (!x->icb_var) { fail(x, "icb without data"); return cv4s(x, B, 0); }
        uint32_t p = EX(x, OpAccessChain, tptr(x, SC_Private, u4), x->icb_var, index_of(x, o, 0));
        v = load(x, u4, p);
        break;
    }
    default:
        fail(x, "source operand type %u", o->type);
        return cv4s(x, B, 0);
    }
    v = shuf(x, U, v, o->sw);
    return mods(x, cast(x, U, B, v, 4), B, o->mod);
}
static uint32_t src_x(X *x, const opnd *o, int B) { return comp(x, B, src(x, o, B), 0); }

static uint32_t sat01(X *x, uint32_t v) { return GL(x, tv(x, F, 4), GNClamp, v, cv4s(x, F, 0), cv4s(x, F, 0x3F800000u)); }
/* Write v (a vec4 of type B) to the operand's register, the components its mask names. */
static void dst(X *x, const opnd *o, int B, uint32_t v, int sat) {
    if (o->type == OT_NULL) return;
    if (sat && B == F) v = sat01(x, v);
    uint32_t u4 = tv(x, U, 4);
    if (o->type == OT_ODEPTH) {
        x->depth_out = 1;
        store(x, x->odepth, comp(x, F, cast(x, B, F, v, 4), 0));
        return;
    }
    uint32_t var = 0, r = o->idx[0].imm;
    if (o->type == OT_TEMP && r < x->ntemps) var = x->rv[r];
    else if (o->type == OT_OUTPUT && r < 32) var = x->o_var[r];
    if (!var) { fail(x, "destination operand type %u register %u", o->type, r); return; }
    v = cast(x, B, U, v, 4);
    if (o->mask != 0xF) v = merge4(x, U, load(x, u4, var), v, o->mask);
    store(x, var, v);
}

/* ---------------------------------------------------------------- signatures */
static const uint8_t *find_chunk(const uint8_t *b, uint32_t len, const char *tag, uint32_t *size) {
    if (len < 32) return NULL;
    uint32_t n;
    memcpy(&n, b + 28, 4);
    for (uint32_t i = 0; i < n && 32 + 4 * i + 4 <= len; i++) {
        uint32_t off;
        memcpy(&off, b + 32 + 4 * i, 4);
        if (off + 8 > len) continue;
        if (!memcmp(b + off, tag, 4)) { memcpy(size, b + off + 4, 4); if (off + 8 + *size > len) return NULL; return b + off + 8; }
    }
    return NULL;
}
static uint32_t parse_sig(const uint8_t *c, uint32_t size, ffx_sig *s, uint32_t max) {
    if (!c || size < 8) return 0;
    uint32_t n;
    memcpy(&n, c, 4);
    if (n > max) n = max;
    for (uint32_t i = 0; i < n && 8 + 24 * (i + 1) <= size; i++) {
        const uint8_t *e = c + 8 + 24 * i;
        uint32_t w[5];
        memcpy(w, e, 20);
        memset(&s[i], 0, sizeof s[i]);
        if (w[0] < size) snprintf(s[i].name, sizeof s[i].name, "%s", (const char *)c + w[0]);
        s[i].idx = w[1], s[i].sysval = w[2], s[i].type = w[3], s[i].reg = w[4], s[i].mask = e[20];
    }
    return n;
}

/* the location of each semantic: one table for every shader */
static struct { char name[40]; uint32_t idx; } g_sem[64];
static uint32_t g_nsem;
static int eqi(const char *a, const char *b) {
    for (; *a && *b; a++, b++) { char p = *a, q = *b; if (p >= 'a' && p <= 'z') p -= 32; if (q >= 'a' && q <= 'z') q -= 32; if (p != q) return 0; }
    return *a == *b;
}
uint32_t ffx_dxbc_location(const char *name, uint32_t idx) {
    for (uint32_t i = 0; i < g_nsem; i++) if (g_sem[i].idx == idx && eqi(g_sem[i].name, name)) return i;
    if (g_nsem == 64) return 63;
    snprintf(g_sem[g_nsem].name, sizeof g_sem[g_nsem].name, "%s", name);
    g_sem[g_nsem].idx = idx;
    return g_nsem++;
}
uint32_t ffx_dxbc_locations(void) { return g_nsem; }

static int sig_base(uint32_t type) { return type == 1 ? U : type == 2 ? SI : F; }
static uint32_t first_bit(uint32_t m) { for (uint32_t i = 0; i < 4; i++) if (m & (1u << i)) return i; return 0; }

/* ---------------------------------------------------------------- inputs and outputs */
static uint32_t builtin_in(X *x, uint32_t type, uint32_t b) {
    uint32_t v = gvar(x, SC_Input, type);
    deco(x, v, D_BuiltIn, b);
    return v;
}
static void put_reg(X *x, uint32_t reg, uint32_t u4val, uint32_t mask) {
    uint32_t u4 = tv(x, U, 4);
    store(x, x->v_var[reg], merge4(x, U, load(x, u4, x->v_var[reg]), u4val, mask));
}
static void prologue(X *x) {
    uint32_t u4 = tv(x, U, 4);
    for (uint32_t i = 0; i < x->nisg; i++) {
        ffx_sig *e = &x->isg[i];
        uint32_t reg = e->reg;
        if (reg >= 32 || !x->v_var[reg]) continue;           /* not declared: never read */
        uint32_t sysval = e->sysval ? e->sysval : x->v_sysval[reg];
        uint32_t mask = e->mask & 0xF;
        if (x->out->nin < 32) x->out->in[x->out->nin++] = *e;
        if (x->stage == FFX_DXBC_VS) {
            if (sysval == 6 || sysval == 8) {                       /* SV_VertexID, SV_InstanceID */
                uint32_t v = builtin_in(x, tbase(x, SI), sysval == 6 ? B_VertexIndex : B_InstanceIndex);
                put_reg(x, reg, splat(x, U, cast(x, SI, U, load(x, tbase(x, SI), v), 1)), mask);
                continue;
            }
            if (sysval) { fail(x, "vertex input system value %u", sysval); return; }
            int B = sig_base(e->type);
            uint32_t v = gvar(x, SC_Input, tv(x, B, 4));
            deco(x, v, D_Location, reg);
            put_reg(x, reg, cast(x, B, U, load(x, tv(x, B, 4), v), 4), mask);
            continue;
        }
        /* pixel shader */
        if (sysval == 1) {                                         /* SV_Position: D3D's w is the clip w, Vulkan's is 1/w */
            uint32_t v = builtin_in(x, tv(x, F, 4), B_FragCoord);
            uint32_t fc = load(x, tv(x, F, 4), v);
            uint32_t w = EX(x, OpFDiv, tbase(x, F), cs(x, F, 0x3F800000u), comp(x, F, fc, 3));
            uint32_t xyzw = EX(x, OpCompositeConstruct, tv(x, F, 4), comp(x, F, fc, 0), comp(x, F, fc, 1), comp(x, F, fc, 2), w);
            put_reg(x, reg, cast(x, F, U, xyzw, 4), mask);
            continue;
        }
        if (sysval == 9) {                                         /* SV_IsFrontFace */
            uint32_t v = builtin_in(x, tbool(x, 1), B_FrontFacing);
            uint32_t s = EX(x, OpSelect, tbase(x, U), load(x, tbool(x, 1), v), cs(x, U, ~0u), cs(x, U, 0));
            put_reg(x, reg, splat(x, U, s), mask);
            continue;
        }
        if (sysval == 10) {                                        /* SV_SampleIndex */
            cap(x, CapSampleRateShading);
            uint32_t v = builtin_in(x, tbase(x, SI), B_SampleId);
            put_reg(x, reg, splat(x, U, cast(x, SI, U, load(x, tbase(x, SI), v), 1)), mask);
            continue;
        }
        if (sysval) { fail(x, "pixel input system value %u", sysval); return; }
        int B = sig_base(e->type);
        uint32_t v = gvar(x, SC_Input, tv(x, B, 4));
        deco(x, v, D_Location, ffx_dxbc_location(e->name, e->idx));
        uint32_t im = x->v_interp[reg];
        if (B != F || im == 1) deco0(x, v, D_Flat);
        else {
            if (im == 4 || im == 5 || im == 7) deco0(x, v, D_NoPerspective);
            if (im == 3 || im == 5) deco0(x, v, D_Centroid);
            if (im == 6 || im == 7) cap(x, CapSampleRateShading), deco0(x, v, D_Sample);
        }
        uint32_t in = cast(x, B, U, load(x, tv(x, B, 4), v), 4), f = first_bit(mask);
        uint32_t s[4];
        for (uint32_t c = 0; c < 4; c++) s[c] = (mask & (1u << c)) ? 4 + (c - f) : c;
        uint32_t old = load(x, u4, x->v_var[reg]);
        store(x, x->v_var[reg], EX(x, OpVectorShuffle, u4, old, in, s[0], s[1], s[2], s[3]));
    }
    /* outputs */
    for (uint32_t i = 0; i < x->nosg; i++) {
        ffx_sig *e = &x->osg[i];
        if (x->out->nout < 32) x->out->out[x->out->nout++] = *e;
        if (x->nouts >= 40) { fail(x, "too many outputs"); return; }
        int B = sig_base(e->type);
        if (x->stage == FFX_DXBC_PS) {
            if (eqi(e->name, "SV_Depth") || e->sysval == 65) continue;   /* oDepth: written through its own operand */
            if ((e->sysval && e->sysval != 64) || e->reg >= 8) { fail(x, "pixel output %s (system value %u)", e->name, e->sysval); return; }
            if (!x->o_var[e->reg]) x->o_var[e->reg] = fvar(x, u4);
            uint32_t v = gvar(x, SC_Output, tv(x, B, 4));
            deco(x, v, D_Location, e->reg);
            x->out->rt_mask |= 1u << e->reg;
            x->outs[x->nouts++] = (typeof(x->outs[0])){ v, e->reg, 0, (uint32_t)B, 0 };
            continue;
        }
        if (e->reg >= 32) { fail(x, "vertex output register %u", e->reg); return; }
        if (!x->o_var[e->reg]) x->o_var[e->reg] = fvar(x, u4);
        if (e->sysval == 1) {
            uint32_t v = gvar(x, SC_Output, tv(x, F, 4));
            deco(x, v, D_BuiltIn, B_Position);
            x->outs[x->nouts++] = (typeof(x->outs[0])){ v, e->reg, 0, F, 1 };
            continue;
        }
        if (e->sysval) { fail(x, "vertex output system value %u (%s)", e->sysval, e->name); return; }
        uint32_t v = gvar(x, SC_Output, tv(x, B, 4));
        deco(x, v, D_Location, ffx_dxbc_location(e->name, e->idx));
        x->outs[x->nouts++] = (typeof(x->outs[0])){ v, e->reg, first_bit(e->mask), (uint32_t)B, 0 };
    }
    if (x->depth_out || x->odepth) {
        uint32_t v = gvar(x, SC_Output, tbase(x, F));
        deco(x, v, D_BuiltIn, B_FragDepth);
        x->outs[x->nouts++] = (typeof(x->outs[0])){ v, 0, 0, F, 2 };
    }
}
static void cond_jump(X *x, uint32_t c, uint32_t target, int ret);
static void epilogue(X *x) {
    uint32_t u4 = tv(x, U, 4);
    if (x->cut > 0.f && x->stage == FFX_DXBC_PS && x->o_var[0]) {
        uint32_t bits, a = comp(x, F, cast(x, U, F, load(x, u4, x->o_var[0]), 4), 3);
        memcpy(&bits, &x->cut, 4);
        cond_jump(x, EX(x, OpFOrdLessThan, tbool(x, 1), a, cs(x, F, bits)), 0, 2);
    }
    for (int i = 0; i < x->nouts; i++) {
        if (x->outs[i].kind == 2) { store(x, x->outs[i].var, load(x, tbase(x, F), x->odepth)); continue; }
        uint32_t v = load(x, u4, x->o_var[x->outs[i].reg]);
        uint32_t f = x->outs[i].first;
        if (f) {
            uint8_t s[4];
            for (uint32_t c = 0; c < 4; c++) s[c] = (uint8_t)(f + c > 3 ? 3 : f + c);
            v = shuf(x, U, v, s);
        }
        store(x, x->outs[i].var, cast(x, U, (int)x->outs[i].B, v, 4));
    }
}

/* ---------------------------------------------------------------- declarations */
static uint32_t coord_n(uint32_t dim) {    /* the address components of a sample */
    switch (dim) { case 1: case 2: return 1; case 7: case 3: case 4: return 2; case 10: return 4; default: return 3; }
}
static uint32_t grad_n(uint32_t dim) {     /* the components of an offset or a gradient */
    switch (dim) { case 1: case 2: case 7: return 1; case 3: case 4: case 8: case 9: return 2; default: return 3; }
}
static int is_array(uint32_t dim) { return dim == 7 || dim == 8 || dim == 9 || dim == 10; }
/* FFX_MSAA (d3d11_resource.c): with multisampling off every texture has one sample, so a shader's
   multisampled texture is read as a plain one (ld_ms: its sample 0, at mip 0) */
int ffx_msaa_max(void);
static int ms_decl(uint32_t dim) { return dim == 4 || dim == 9; }
static int is_ms(uint32_t dim) { return ms_decl(dim) && ffx_msaa_max() > 1; }

static void dcl_resource(X *x, const uint32_t *t, uint32_t i, uint32_t len) {
    opnd o;
    uint32_t j = parse_op(x, t, i + 1, i + len, &o);
    uint32_t r = o.idx[0].imm, dim = (t[i] >> 11) & 0x1F, ret = j < i + len ? t[j] & 0xF : 5;
    if (r >= 32) { fail(x, "t%u", r); return; }
    int B = ret == 3 ? SI : ret == 4 ? U : F;
    uint32_t sdim;
    switch (dim) {
    case 1: sdim = 5; cap(x, CapSampledBuffer); break;
    case 2: case 7: sdim = 0; cap(x, CapSampled1D); break;
    case 3: case 4: case 8: case 9: sdim = 1; break;
    case 5: sdim = 2; break;
    case 6: case 10: sdim = 3; if (dim == 10) cap(x, CapSampledCubeArray); break;
    default: fail(x, "resource dimension %u", dim); return;
    }
    uint32_t img = tget(x, K_IMAGE, tbase(x, B), sdim, (uint32_t)is_array(dim), (uint32_t)is_ms(dim), 0);
    x->t_img[r] = img;
    x->t_var[r] = gvar(x, SC_UniformConstant, img);
    deco(x, x->t_var[r], D_DescriptorSet, 0);
    deco(x, x->t_var[r], D_Binding, FFX_BIND_T(x->stage, r));
    x->out->t_mask |= 1u << r;
    x->out->t_dim[r] = (uint8_t)dim;
    x->out->t_ret[r] = (uint8_t)(B == F ? 0 : B == SI ? 1 : 2);
}
static void dcl_cb(X *x, const uint32_t *t, uint32_t i, uint32_t len) {
    opnd o;
    parse_op(x, t, i + 1, i + len, &o);
    uint32_t slot = o.idx[0].imm, n = o.idx[1].imm ? o.idx[1].imm : 1;
    if (slot >= 14) { fail(x, "cb%u", slot); return; }
    uint32_t arr = tget(x, K_ARRAY, tv(x, U, 4), cs(x, U, n), 16, 0, 0);
    uint32_t blk = tget(x, K_BLOCK, arr, 0, 0, 0, 0);
    x->cb_var[slot] = gvar(x, SC_Uniform, blk);
    deco(x, x->cb_var[slot], D_DescriptorSet, 0);
    deco(x, x->cb_var[slot], D_Binding, FFX_BIND_CB(x->stage, slot));
    x->out->cb_mask |= 1u << slot;
    x->out->cb_size[slot] = n;
}
static void dcl_sampler(X *x, const uint32_t *t, uint32_t i, uint32_t len) {
    opnd o;
    parse_op(x, t, i + 1, i + len, &o);
    uint32_t s = o.idx[0].imm;
    if (s >= 16) { fail(x, "s%u", s); return; }
    x->s_var[s] = gvar(x, SC_UniformConstant, tget(x, K_SAMPLER, 0, 0, 0, 0, 0));
    deco(x, x->s_var[s], D_DescriptorSet, 0);
    deco(x, x->s_var[s], D_Binding, FFX_BIND_S(x->stage, s));
    x->out->s_mask |= 1u << s;
}
static void dcl_io(X *x, const uint32_t *t, uint32_t i, uint32_t len, uint32_t op) {
    opnd o;
    uint32_t j = parse_op(x, t, i + 1, i + len, &o);
    uint32_t name = (op == 96 || op == 97 || op == 99 || op == 100 || op == 102 || op == 103) && j < i + len ? t[j] : 0;
    uint32_t u4 = tv(x, U, 4);
    if (o.type == OT_INPUT) {
        uint32_t r = o.idx[0].imm;
        if (r >= 32 || o.ndim != 1) { fail(x, "input operand v%u (dims %u)", r, o.ndim); return; }
        if (!x->v_var[r]) x->v_var[r] = fvar(x, u4);
        x->v_mask[r] |= o.mask;
        if (name) x->v_sysval[r] = name;
        if (op >= 98 && op <= 100) x->v_interp[r] = (t[i] >> 11) & 0xF;
    } else if (o.type == OT_OUTPUT) {
        uint32_t r = o.idx[0].imm;
        if (r >= 32) { fail(x, "o%u", r); return; }
        if (!x->o_var[r]) x->o_var[r] = fvar(x, u4);
    } else if (o.type == OT_ODEPTH) {
        if (!x->odepth) x->odepth = fvar(x, tbase(x, F));
    } else fail(x, "declared operand type %u", o.type);
}
static void dcl_icb(X *x, const uint32_t *t, uint32_t i, uint32_t len) {
    uint32_t n = (len - 2) / 4;
    if (!n) return;
    uint32_t u4 = tv(x, U, 4);
    uint32_t arr = tget(x, K_ARRAY, u4, cs(x, U, n), 0, 0, 0);
    uint32_t *el = (uint32_t *)malloc(n * 4u);
    for (uint32_t k = 0; k < n; k++) el[k] = cv(x, U, 4, &t[i + 2 + 4 * k]);
    uint32_t c = nid(x);
    wput(&x->glob, (n + 3) << 16 | OpConstantComposite);
    wput(&x->glob, arr), wput(&x->glob, c);
    for (uint32_t k = 0; k < n; k++) wput(&x->glob, el[k]);
    free(el);
    x->icb_var = nid(x);
    I(&x->glob, OpVariable, tptr(x, SC_Private, arr), x->icb_var, SC_Private, c);
    x->icb_n = n;
}

/* ---------------------------------------------------------------- flow */
enum { CF_IF = 1, CF_LOOP = 2 };
static void new_block(X *x) { label(x, nid(x)); }              /* after a branch: the code that follows (maybe unreachable) */
static uint32_t cond(X *x, const opnd *o, int nz) {
    uint32_t s = src_x(x, o, U);
    return EX(x, nz ? OpINotEqual : OpIEqual, tbool(x, 1), s, cs(x, U, 0));
}
static int loop_of(X *x) { for (int i = x->ncf - 1; i >= 0; i--) if (x->cf[i].kind == CF_LOOP) return i; return -1; }
/* if (c) goto target, as SPIR-V wants it: a selection whose taken side branches out */
static void cond_jump(X *x, uint32_t c, uint32_t target, int ret) {
    uint32_t go = nid(x), after = nid(x);
    I(&x->body, OpSelectionMerge, after, 0);
    I(&x->body, OpBranchConditional, c, go, after);
    label(x, go);
    if (ret == 1) { epilogue(x); I(&x->body, OpReturn); }
    else if (ret == 2) I(&x->body, OpKill);
    else branch(x, target);
    label(x, after);
}

/* ---------------------------------------------------------------- instructions */
static const char *const k_names[] = {
    "add", "and", "break", "breakc", "call", "callc", "case", "continue", "continuec", "cut", "default", "deriv_rtx",
    "deriv_rty", "discard", "div", "dp2", "dp3", "dp4", "else", "emit", "emitthencut", "endif", "endloop",
    "endswitch", "eq", "exp", "frc", "ftoi", "ftou", "ge", "iadd", "if", "ieq", "ige", "ilt", "imad", "imax", "imin",
    "imul", "ine", "ineg", "ishl", "ishr", "itof", "label", "ld", "ld_ms", "log", "loop", "lt", "mad", "min", "max",
    "customdata", "mov", "movc", "mul", "ne", "nop", "not", "or", "resinfo", "ret", "retc", "round_ne", "round_ni",
    "round_pi", "round_z", "rsq", "sample", "sample_c", "sample_c_lz", "sample_l", "sample_d", "sample_b", "sqrt",
    "switch", "sincos", "udiv", "ult", "uge", "umul", "umad", "umax", "umin", "ushr", "utof", "xor",
};
static const char *op_name(uint32_t op) { return op < sizeof k_names / sizeof k_names[0] ? k_names[op] : "?"; }

static void sample(X *x, uint32_t op, const opnd *o, int n, const int8_t *off, int sat) {
    uint32_t r = o[2].idx[0].imm, sm = o[3].idx[0].imm;
    if (n < 4 || r >= 32 || !x->t_var[r] || sm >= 16 || !x->s_var[sm]) { fail(x, "%s: t%u/s%u not declared", op_name(op), r, sm); return; }
    uint32_t dim = x->out->t_dim[r];
    int B = x->out->t_ret[r] == 0 ? F : x->out->t_ret[r] == 1 ? SI : U;
    uint32_t nc = coord_n(dim), ng = grad_n(dim);
    uint32_t coord = take(x, F, src(x, &o[1], F), nc);
    uint32_t img = load(x, x->t_img[r], x->t_var[r]);
    uint32_t smp = load(x, tget(x, K_SAMPLER, 0, 0, 0, 0, 0), x->s_var[sm]);
    uint32_t si = EX(x, OpSampledImage, tget(x, K_SIMAGE, x->t_img[r], 0, 0, 0, 0), img, smp);
    int implicit = (op == 69 || op == 74 || op == 70) && x->stage == FFX_DXBC_PS;
    int dref = op == 70 || op == 71;
    uint32_t a[12], na = 0, mask = 0, opers[6], no = 0;
    if (op == 74 && implicit) mask |= 1, opers[no++] = src_x(x, &o[4], F);              /* bias */
    if (!implicit && op != 73) {                                                          /* lod */
        mask |= 2;
        opers[no++] = op == 72 ? src_x(x, &o[4], F) : cs(x, F, 0);
    }
    if (op == 73) {                                                                       /* gradients */
        mask |= 4;
        opers[no++] = take(x, F, src(x, &o[4], F), ng);
        opers[no++] = take(x, F, src(x, &o[5], F), ng);
    }
    if ((off[0] || off[1] || off[2]) && dim != 6 && dim != 10) {
        uint32_t b[3] = { (uint32_t)(int32_t)off[0], (uint32_t)(int32_t)off[1], (uint32_t)(int32_t)off[2] };
        mask |= 8, opers[no++] = cv(x, SI, ng, b);
    }
    a[na++] = si, a[na++] = coord;
    if (dref) a[na++] = src_x(x, &o[4], F);
    if (mask) { a[na++] = mask; for (uint32_t k = 0; k < no; k++) a[na++] = opers[k]; }
    uint32_t res;
    if (dref) {
        res = E(x, implicit ? OpImageSampleDrefImplicitLod : OpImageSampleDrefExplicitLod, tbase(x, F), a, na);
        res = splat(x, F, res);
        B = F;
    } else res = E(x, implicit ? OpImageSampleImplicitLod : OpImageSampleExplicitLod, tv(x, B, 4), a, na);
    dst(x, &o[0], B, shuf(x, B, res, o[2].sw), sat);
}
static void fetch(X *x, uint32_t op, const opnd *o, int n, const int8_t *off) {
    uint32_t r = o[2].idx[0].imm;
    if (n < 3 || r >= 32 || !x->t_var[r]) { fail(x, "%s: t%u not declared", op_name(op), r); return; }
    uint32_t dim = x->out->t_dim[r];
    int B = x->out->t_ret[r] == 0 ? F : x->out->t_ret[r] == 1 ? SI : U;
    uint32_t addr = src(x, &o[1], SI);
    uint32_t coord = take(x, SI, addr, coord_n(dim) > 3 ? 3 : coord_n(dim));
    uint32_t img = load(x, x->t_img[r], x->t_var[r]);
    uint32_t a[8], na = 0, mask = 0, opers[3], no = 0;
    if (dim != 1 && !is_ms(dim)) mask |= 2, opers[no++] = ms_decl(dim) ? cs(x, SI, 0) : comp(x, SI, addr, 3);
    if ((off[0] || off[1] || off[2]) && dim != 1 && dim != 6 && dim != 10) {
        uint32_t b[3] = { (uint32_t)(int32_t)off[0], (uint32_t)(int32_t)off[1], (uint32_t)(int32_t)off[2] };
        mask |= 8, opers[no++] = cv(x, SI, grad_n(dim), b);
    }
    if (op == 46) {
        if (n < 4) { fail(x, "ld_ms without a sample"); return; }
        if (is_ms(dim)) mask |= 0x40, opers[no++] = src_x(x, &o[3], SI);
    }
    a[na++] = img, a[na++] = coord;
    if (mask) { a[na++] = mask; for (uint32_t k = 0; k < no; k++) a[na++] = opers[k]; }
    uint32_t res = E(x, OpImageFetch, tv(x, B, 4), a, na);
    dst(x, &o[0], B, shuf(x, B, res, o[2].sw), 0);
}
static void resinfo(X *x, const opnd *o, int n, uint32_t rtype) {
    uint32_t r = o[2].idx[0].imm;
    if (n < 3 || r >= 32 || !x->t_var[r]) { fail(x, "resinfo: t%u not declared", r); return; }
    cap(x, CapImageQuery);
    uint32_t dim = x->out->t_dim[r];
    uint32_t img = load(x, x->t_img[r], x->t_var[r]);
    uint32_t ns = dim == 2 ? 1 : dim == 7 || dim == 3 || dim == 4 || dim == 6 ? 2 : 3;
    uint32_t sz, lv;
    if (is_ms(dim)) sz = EX(x, OpImageQuerySize, tv(x, SI, ns), img), lv = cs(x, SI, 1);
    else {
        sz = EX(x, OpImageQuerySizeLod, tv(x, SI, ns), img, src_x(x, &o[1], SI));
        lv = EX(x, OpImageQueryLevels, tbase(x, SI), img);
    }
    uint32_t c[4], zero = cs(x, SI, 0);
    for (uint32_t k = 0; k < 3; k++) c[k] = k < ns ? (ns == 1 ? sz : comp(x, SI, sz, k)) : zero;
    c[3] = lv;
    uint32_t v = EX(x, OpCompositeConstruct, tv(x, SI, 4), c[0], c[1], c[2], c[3]);
    if (rtype == 2) { dst(x, &o[0], U, shuf(x, U, cast(x, SI, U, v, 4), o[2].sw), 0); return; }
    uint32_t f = EX(x, OpConvertSToF, tv(x, F, 4), v);
    if (rtype == 1) {
        uint32_t rc = EX(x, OpFDiv, tv(x, F, 4), cv4s(x, F, 0x3F800000u), f);
        f = EX(x, OpVectorShuffle, tv(x, F, 4), rc, f, 0, 1, 2, 7);
    }
    dst(x, &o[0], F, shuf(x, F, f, o[2].sw), 0);
}

static void instruction(X *x, const uint32_t *t, uint32_t i, uint32_t len) {
    uint32_t tok = t[i], op = tok & 0x7FF;
    int sat = (tok >> 13) & 1, nz = (tok >> 18) & 1;
    int8_t off[3] = { 0, 0, 0 };
    uint32_t j = i + 1, ext = tok >> 31;
    while (ext && j < i + len) {
        uint32_t e = t[j++];
        if ((e & 0x3F) == 1) {
            off[0] = (int8_t)((int32_t)(e << 23) >> 28);           /* bits 9..12 */
            off[1] = (int8_t)((int32_t)(e << 19) >> 28);           /* 13..16 */
            off[2] = (int8_t)((int32_t)(e << 15) >> 28);           /* 17..20 */
        }
        ext = e >> 31;
    }
    opnd o[8];
    int n = 0;
    x->npool = 0;
    while (j < i + len && n < 8 && !x->failed) j = parse_op(x, t, j, i + len, &o[n++]);
    if (x->failed) return;
    uint32_t f4 = tv(x, F, 4), i4 = tv(x, SI, 4), u4 = tv(x, U, 4), b4 = tbool(x, 4);
#define NEED(k) do { if (n < (k)) { fail(x, "%s: %d operands", op_name(op), n); return; } } while (0)
#define FBIN(sop) do { NEED(3); dst(x, &o[0], F, EX(x, sop, f4, src(x, &o[1], F), src(x, &o[2], F)), sat); } while (0)
#define FGL1(g)   do { NEED(2); dst(x, &o[0], F, GL(x, f4, g, src(x, &o[1], F)), sat); } while (0)
#define FGL2(g)   do { NEED(3); dst(x, &o[0], F, GL(x, f4, g, src(x, &o[1], F), src(x, &o[2], F)), sat); } while (0)
#define IBIN(B, sop) do { NEED(3); dst(x, &o[0], B, EX(x, sop, tv(x, B, 4), src(x, &o[1], B), src(x, &o[2], B)), 0); } while (0)
#define IGL2(B, g) do { NEED(3); dst(x, &o[0], B, GL(x, tv(x, B, 4), g, src(x, &o[1], B), src(x, &o[2], B)), 0); } while (0)
#define CMP(B, sop) do { NEED(3); uint32_t c_ = EX(x, sop, b4, src(x, &o[1], B), src(x, &o[2], B)); \
                         dst(x, &o[0], U, EX(x, OpSelect, u4, c_, cv4s(x, U, ~0u), cv4s(x, U, 0)), 0); } while (0)
#define SHIFT(B, sop) do { NEED(3); uint32_t s_ = EX(x, OpBitwiseAnd, u4, src(x, &o[2], U), cv4s(x, U, 31)); \
                           dst(x, &o[0], B, EX(x, sop, tv(x, B, 4), src(x, &o[1], B), s_), 0); } while (0)
#define CONV(from, to, sop) do { NEED(2); dst(x, &o[0], to, EX(x, sop, tv(x, to, 4), src(x, &o[1], from)), 0); } while (0)
    switch (op) {
    case 0: FBIN(OpFAdd); break;
    case 56: FBIN(OpFMul); break;
    case 14: FBIN(OpFDiv); break;
    case 51: FGL2(GNMin); break;
    case 52: FGL2(GNMax); break;
    case 50: NEED(4); dst(x, &o[0], F, EX(x, OpFAdd, f4, EX(x, OpFMul, f4, src(x, &o[1], F), src(x, &o[2], F)), src(x, &o[3], F)), sat); break;
    case 26: FGL1(GFract); break;
    case 64: FGL1(GRoundEven); break;
    case 65: FGL1(GFloor); break;
    case 66: FGL1(GCeil); break;
    case 67: FGL1(GTrunc); break;
    case 68: FGL1(GInverseSqrt); break;
    case 75: FGL1(GSqrt); break;
    case 25: FGL1(GExp2); break;
    case 47: FGL1(GLog2); break;
    case 11: case 12:
        NEED(2);
        if (x->stage != FFX_DXBC_PS) { fail(x, "derivatives outside a pixel shader"); return; }
        dst(x, &o[0], F, EX(x, op == 11 ? OpDPdx : OpDPdy, f4, src(x, &o[1], F)), sat);
        break;
    case 15: case 16: case 17: {
        NEED(3);
        uint32_t k = op - 13;                         /* dp2: 2, dp3: 3, dp4: 4 */
        uint32_t a = take(x, F, src(x, &o[1], F), k), b = take(x, F, src(x, &o[2], F), k);
        dst(x, &o[0], F, splat(x, F, EX(x, OpDot, tbase(x, F), a, b)), sat);
        break;
    }
    case 77: {                                        /* sincos sin, cos, src */
        NEED(3);
        uint32_t s = src(x, &o[2], F);
        uint32_t sn = o[0].type != OT_NULL ? GL(x, f4, GSin, s) : 0, cn = o[1].type != OT_NULL ? GL(x, f4, GCos, s) : 0;
        if (sn) dst(x, &o[0], F, sn, sat);
        if (cn) dst(x, &o[1], F, cn, sat);
        break;
    }
    case 24: CMP(F, OpFOrdEqual); break;
    case 57: CMP(F, OpFUnordNotEqual); break;
    case 49: CMP(F, OpFOrdLessThan); break;
    case 29: CMP(F, OpFOrdGreaterThanEqual); break;
    case 32: CMP(U, OpIEqual); break;
    case 39: CMP(U, OpINotEqual); break;
    case 33: CMP(SI, OpSGreaterThanEqual); break;
    case 34: CMP(SI, OpSLessThan); break;
    case 80: CMP(U, OpUGreaterThanEqual); break;
    case 79: CMP(U, OpULessThan); break;
    case 30: IBIN(SI, OpIAdd); break;
    case 1: IBIN(U, OpBitwiseAnd); break;
    case 60: IBIN(U, OpBitwiseOr); break;
    case 87: IBIN(U, OpBitwiseXor); break;
    case 36: IGL2(SI, GSMax); break;
    case 37: IGL2(SI, GSMin); break;
    case 83: IGL2(U, GUMax); break;
    case 84: IGL2(U, GUMin); break;
    case 41: SHIFT(U, OpShiftLeftLogical); break;
    case 42: SHIFT(SI, OpShiftRightArithmetic); break;
    case 85: SHIFT(U, OpShiftRightLogical); break;
    case 59: NEED(2); dst(x, &o[0], U, EX(x, OpNot, u4, src(x, &o[1], U)), 0); break;
    case 40: NEED(2); dst(x, &o[0], SI, EX(x, OpSNegate, i4, src(x, &o[1], SI)), 0); break;
    case 43: CONV(SI, F, OpConvertSToF); break;
    case 86: CONV(U, F, OpConvertUToF); break;
    case 27: CONV(F, SI, OpConvertFToS); break;
    case 28: CONV(F, U, OpConvertFToU); break;
    case 35: case 82: {                               /* imad, umad */
        NEED(4);
        int B = op == 35 ? SI : U;
        uint32_t m = EX(x, OpIMul, tv(x, B, 4), src(x, &o[1], B), src(x, &o[2], B));
        dst(x, &o[0], B, EX(x, OpIAdd, tv(x, B, 4), m, src(x, &o[3], B)), 0);
        break;
    }
    case 38: case 81: {                               /* imul, umul: hi, lo, a, b */
        NEED(4);
        int B = op == 38 ? SI : U;
        uint32_t a = src(x, &o[2], B), b = src(x, &o[3], B);
        if (o[0].type == OT_NULL) { dst(x, &o[1], B, EX(x, OpIMul, tv(x, B, 4), a, b), 0); break; }
        uint32_t st = tget(x, K_STRUCT2, tv(x, B, 4), 0, 0, 0, 0);
        uint32_t m = EX(x, op == 38 ? OpSMulExtended : OpUMulExtended, st, a, b);
        uint32_t lo = EX(x, OpCompositeExtract, tv(x, B, 4), m, 0), hi = EX(x, OpCompositeExtract, tv(x, B, 4), m, 1);
        dst(x, &o[0], B, hi, 0);
        dst(x, &o[1], B, lo, 0);
        break;
    }
    case 78: {                                        /* udiv: quotient, remainder, a, b */
        NEED(4);
        uint32_t a = src(x, &o[2], U), b = src(x, &o[3], U);
        uint32_t q = o[0].type != OT_NULL ? EX(x, OpUDiv, u4, a, b) : 0, r = o[1].type != OT_NULL ? EX(x, OpUMod, u4, a, b) : 0;
        if (q) dst(x, &o[0], U, q, 0);
        if (r) dst(x, &o[1], U, r, 0);
        break;
    }
    case 54: {                                        /* mov: the bits, unless it saturates or has modifiers */
        NEED(2);
        int B = sat || o[1].mod ? F : U;
        dst(x, &o[0], B, src(x, &o[1], B), sat);
        break;
    }
    case 55: {                                        /* movc dst, cond, a, b */
        NEED(4);
        uint32_t c = EX(x, OpINotEqual, b4, src(x, &o[1], U), cv4s(x, U, 0));
        int B = sat || o[2].mod || o[3].mod ? F : U;
        dst(x, &o[0], B, EX(x, OpSelect, tv(x, B, 4), c, src(x, &o[2], B), src(x, &o[3], B)), sat);
        break;
    }
    case 69: case 70: case 71: case 72: case 73: case 74: sample(x, op, o, n, off, sat); break;
    case 45: case 46: fetch(x, op, o, n, off); break;
    case 61: resinfo(x, o, n, (tok >> 11) & 3); break;
    case 13:                                          /* discard_z / discard_nz */
        NEED(1);
        if (x->stage != FFX_DXBC_PS) { fail(x, "discard outside a pixel shader"); return; }
        cond_jump(x, cond(x, &o[0], nz), 0, 2);
        break;
    case 31: {                                        /* if */
        NEED(1);
        if (x->ncf >= 64) { fail(x, "flow nested too deep"); return; }
        uint32_t c = cond(x, &o[0], nz), then = nid(x), el = nid(x), merge = nid(x);
        I(&x->body, OpSelectionMerge, merge, 0);
        I(&x->body, OpBranchConditional, c, then, el);
        x->cf[x->ncf++] = (typeof(x->cf[0])){ CF_IF, merge, 0, 0, el, 0 };
        label(x, then);
        break;
    }
    case 18:                                          /* else */
        if (!x->ncf || x->cf[x->ncf - 1].kind != CF_IF || x->cf[x->ncf - 1].has_else) { fail(x, "else without if"); return; }
        branch(x, x->cf[x->ncf - 1].merge);
        label(x, x->cf[x->ncf - 1].elsel);
        x->cf[x->ncf - 1].has_else = 1;
        break;
    case 21:                                          /* endif */
        if (!x->ncf || x->cf[x->ncf - 1].kind != CF_IF) { fail(x, "endif without if"); return; }
        branch(x, x->cf[x->ncf - 1].merge);
        if (!x->cf[x->ncf - 1].has_else) { label(x, x->cf[x->ncf - 1].elsel); branch(x, x->cf[x->ncf - 1].merge); }
        label(x, x->cf[x->ncf - 1].merge);
        x->ncf--;
        break;
    case 48: {                                        /* loop */
        if (x->ncf >= 64) { fail(x, "flow nested too deep"); return; }
        uint32_t header = nid(x), body = nid(x), cont = nid(x), merge = nid(x);
        branch(x, header);
        label(x, header);
        I(&x->body, OpLoopMerge, merge, cont, 0);
        branch(x, body);
        label(x, body);
        x->cf[x->ncf++] = (typeof(x->cf[0])){ CF_LOOP, merge, cont, header, 0, 0 };
        break;
    }
    case 22:                                          /* endloop */
        if (!x->ncf || x->cf[x->ncf - 1].kind != CF_LOOP) { fail(x, "endloop without loop"); return; }
        branch(x, x->cf[x->ncf - 1].cont);
        label(x, x->cf[x->ncf - 1].cont);
        branch(x, x->cf[x->ncf - 1].header);
        label(x, x->cf[x->ncf - 1].merge);
        x->ncf--;
        break;
    case 2: case 7: {                                 /* break, continue */
        int l = loop_of(x);
        if (l < 0) { fail(x, "%s outside a loop", op_name(op)); return; }
        branch(x, op == 2 ? x->cf[l].merge : x->cf[l].cont);
        new_block(x);
        break;
    }
    case 3: case 8: {                                 /* breakc, continuec */
        NEED(1);
        int l = loop_of(x);
        if (l < 0) { fail(x, "%s outside a loop", op_name(op)); return; }
        cond_jump(x, cond(x, &o[0], nz), op == 3 ? x->cf[l].merge : x->cf[l].cont, 0);
        break;
    }
    case 62:                                          /* ret */
        epilogue(x);
        I(&x->body, OpReturn);
        new_block(x);
        break;
    case 63: NEED(1); cond_jump(x, cond(x, &o[0], nz), 0, 1); break;   /* retc */
    case 58: break;                                   /* nop */
    default:
        fail(x, "instruction %s (%u)", op_name(op), op);
    }
}

/* ---------------------------------------------------------------- the shader */
int ffx_dxbc_to_spirv(const uint8_t *dxbc, uint32_t len, ffx_spirv *out, char *err, int errlen) {
    return ffx_dxbc_to_spirv_cut(dxbc, len, 0.f, out, err, errlen);
}
int ffx_dxbc_to_spirv_cut(const uint8_t *dxbc, uint32_t len, float cut, ffx_spirv *out, char *err, int errlen) {
    memset(out, 0, sizeof *out);
    X *x = (X *)calloc(1, sizeof *x);
    x->err = err, x->errlen = errlen, x->out = out, x->id = 1, x->cut = cut;
    if (errlen) err[0] = 0;
    uint32_t size = 0;
    const uint8_t *code = find_chunk(dxbc, len, "SHDR", &size);
    if (!code) code = find_chunk(dxbc, len, "SHEX", &size);
    if (!code || size < 8) { fail(x, "no shader code chunk"); goto done; }
    const uint32_t *t = (const uint32_t *)code;
    uint32_t nt = size / 4, ver = t[0];
    if (t[1] < nt) nt = t[1];
    uint32_t kind = ver >> 16;
    if (kind != 0 && kind != 1) { fail(x, "shader kind %u (only vertex and pixel shaders)", kind); goto done; }
    x->stage = kind == 1 ? FFX_DXBC_VS : FFX_DXBC_PS;
    out->stage = (uint32_t)x->stage;
    uint32_t ssz = 0;
    const uint8_t *sg = find_chunk(dxbc, len, "ISGN", &ssz);
    x->nisg = parse_sig(sg, ssz, x->isg, 32);
    sg = find_chunk(dxbc, len, "OSGN", &ssz);
    x->nosg = parse_sig(sg, ssz, x->osg, 32);

    cap(x, CapShader);
    x->glsl = nid(x);
    uint32_t tvoid = tget(x, K_VOID, 0, 0, 0, 0, 0);
    uint32_t tfn = tget(x, K_FUNC, tvoid, 0, 0, 0, 0);
    x->fn = nid(x);

    for (uint32_t i = 2; i < nt && !x->failed;) {
        uint32_t tok = t[i], op = tok & 0x7FF, l = (tok >> 24) & 0x7F;
        if (op == 53) l = i + 1 < nt ? t[i + 1] : 0;              /* customdata: its length in the next token */
        if (!l || i + l > nt) { fail(x, "bad instruction length at token %u", i); break; }
        switch (op) {
        case 88: dcl_resource(x, t, i, l); break;
        case 89: dcl_cb(x, t, i, l); break;
        case 90: dcl_sampler(x, t, i, l); break;
        case 91: case 106: break;                                 /* index ranges, global flags */
        case 95: case 96: case 97: case 98: case 99: case 100: case 101: case 102: case 103: dcl_io(x, t, i, l, op); break;
        case 104: {
            x->ntemps = t[i + 1];
            x->rv = (uint32_t *)calloc(x->ntemps ? x->ntemps : 1, 4);
            for (uint32_t r = 0; r < x->ntemps; r++) x->rv[r] = fvar(x, tv(x, U, 4));
            break;
        }
        case 105: fail(x, "indexable temps (x#)"); break;
        case 53:
            if (((tok >> 11) & 0x1F) == 3) dcl_icb(x, t, i, l);
            break;
        case 92: case 93: case 94: fail(x, "geometry shader declarations"); break;
        default:
            if (!x->begun) { x->begun = 1; prologue(x); }
            if (!x->failed) instruction(x, t, i, l);
        }
        i += l;
    }
    if (!x->failed && x->ncf) fail(x, "flow left open");
    if (x->failed) goto done;
    I(&x->body, OpReturn);                                        /* the block after the last ret */
    if (x->depth_out) I(&x->modes, OpExecutionMode, x->fn, 12);   /* DepthReplacing */
    if (x->stage == FFX_DXBC_PS) I(&x->modes, OpExecutionMode, x->fn, 7);   /* OriginUpperLeft */

    /* the module */
    wb m = { 0 };
    wput(&m, 0x07230203u), wput(&m, 0x00010000u), wput(&m, 0x00464658u), wput(&m, x->id), wput(&m, 0);
    for (uint32_t k = 0; k < x->caps.n; k++) wput(&m, x->caps.w[k]);
    ins_str(&m, OpExtInstImport, ARGS(x->glsl), "GLSL.std.450", NULL, 0);
    I(&m, OpMemoryModel, 0, 1);
    ins_str(&m, OpEntryPoint, ARGS(x->stage == FFX_DXBC_VS ? 0u : 4u, x->fn), "main", x->ep_iface.w, x->ep_iface.n);
    for (uint32_t k = 0; k < x->modes.n; k++) wput(&m, x->modes.w[k]);
    for (uint32_t k = 0; k < x->dec.n; k++) wput(&m, x->dec.w[k]);
    for (uint32_t k = 0; k < x->glob.n; k++) wput(&m, x->glob.w[k]);
    I(&m, OpFunction, tvoid, x->fn, 0, tfn);
    I(&m, OpLabel, nid(x));
    m.w[3] = x->id;
    for (uint32_t k = 0; k < x->vars.n; k++) wput(&m, x->vars.w[k]);
    for (uint32_t k = 0; k < x->body.n; k++) wput(&m, x->body.w[k]);
    I(&m, OpFunctionEnd);
    out->code = m.w, out->nwords = m.n;
done:;
    int ok = !x->failed;
    free(x->caps.w), free(x->ep_iface.w), free(x->modes.w), free(x->dec.w), free(x->glob.w), free(x->vars.w), free(x->body.w);
    free(x->tc), free(x->rv), free(x);
    return ok ? 0 : -1;
}

void ffx_spirv_free(ffx_spirv *s) { free(s->code); s->code = NULL; s->nwords = 0; }
