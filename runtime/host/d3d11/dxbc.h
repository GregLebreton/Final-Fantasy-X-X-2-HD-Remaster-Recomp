/* dxbc.h - DXBC (shader model 4, vertex and pixel shaders) to SPIR-V for Vulkan.
 *
 * Self-contained (no win32hle, no Vulkan): tools/dxbc_test.c builds it on its own to translate
 * a folder of dumped shaders and check each with spirv-val.
 *
 * What the SPIR-V expects of the draw:
 *  - one descriptor set (0); a stage's bindings start at stage * 64:
 *      constant buffer b at +b, sampler s at +16 + s, texture t at +32 + t;
 *  - vertex inputs at location = the input register;
 *  - vertex outputs and pixel inputs at a location per semantic (name and index), the same in
 *    every shader of the program (ffx_dxbc_location), so a vertex and a pixel shader pair up by
 *    semantic as in D3D, whatever registers each packed them in;
 *  - D3D's y-up clip space: the draw flips with a negative viewport height. */
#ifndef FFX_DXBC_H
#define FFX_DXBC_H
#include <stdint.h>

enum { FFX_DXBC_VS = 0, FFX_DXBC_PS = 1 };
#define FFX_BIND_CB(stage, i) ((stage) * 64u + (i))
#define FFX_BIND_S(stage, i)  ((stage) * 64u + 16u + (i))
#define FFX_BIND_T(stage, i)  ((stage) * 64u + 32u + (i))

typedef struct {
    char name[40];
    uint32_t idx, sysval, type, reg, mask;   /* type: 1 uint, 2 sint, 3 float (D3D_REGISTER_COMPONENT_TYPE) */
} ffx_sig;

typedef struct {
    uint32_t *code;                 /* the SPIR-V words (malloc'd) */
    uint32_t nwords;
    uint32_t stage;                 /* FFX_DXBC_VS or FFX_DXBC_PS */
    uint32_t cb_mask, s_mask, t_mask;
    uint32_t cb_size[14];           /* in 16-byte vectors */
    uint8_t t_dim[32];              /* D3D10_SB_RESOURCE_DIMENSION: 1 buffer, 3 2D, 4 2DMS, 5 3D, 6 cube, 8 2D array ... */
    uint8_t t_ret[32];              /* 0 float, 1 sint, 2 uint */
    uint32_t nin, nout;
    ffx_sig in[32], out[32];        /* the declared inputs and outputs */
    uint32_t rt_mask;               /* pixel shader: the render targets written */
} ffx_spirv;

/* 0 on success; otherwise -1 with the reason in err. */
int ffx_dxbc_to_spirv(const uint8_t *dxbc, uint32_t len, ffx_spirv *out, char *err, int errlen);
/* The same; a pixel shader's pixels whose first target gets an alpha below `cut` (over 0) are dropped. */
int ffx_dxbc_to_spirv_cut(const uint8_t *dxbc, uint32_t len, float cut, ffx_spirv *out, char *err, int errlen);
void ffx_spirv_free(ffx_spirv *s);
/* The location every shader gives a semantic (case ignored); how many there are so far. */
uint32_t ffx_dxbc_location(const char *name, uint32_t idx);
uint32_t ffx_dxbc_locations(void);
#endif
