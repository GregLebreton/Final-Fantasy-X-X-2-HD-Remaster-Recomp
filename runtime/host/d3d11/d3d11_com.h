/* d3d11_com.h - guest COM objects for the D3D11/DXGI layer (see docs/d3d11.md).
 *
 * A host object (ffx_obj, embedded first in each type's struct) answers one or more
 * interface groups; each group is a guest object of its own (a "face": its vtable, a
 * magic word, the host object's address) and answers its IIDs from QueryInterface. All
 * faces share the host object's reference count. */
#ifndef FFX_D3D11_COM_H
#define FFX_D3D11_COM_H
#include <stdint.h>
#include <stddef.h>
#include "win32hle.h"
#include "com_methods.h"

#define FFX_MAX_FACES 4
#define FFX_MAX_IIDS 8

typedef struct ffx_obj ffx_obj;
struct ffx_obj {
    const char *type;                        /* for logs: "Device", "Texture2D", ... */
    uint32_t refs;
    int nface;
    struct { uint32_t guest; const unsigned char *iids[FFX_MAX_IIDS]; } face[FFX_MAX_FACES];
    void (*destroy)(ffx_obj *);              /* the last Release: free the type's own state (not the ffx_obj) */
    uint32_t priv_data;                      /* SetPrivateData: kept as nothing */
    uint32_t serial;                         /* never reused: what pipeline and pass caches compare */
};

#define S_OK 0u
#define S_FALSE_D3D 1u
#define E_NOINTERFACE 0x80004002u
#define E_NOTIMPL 0x80004001u
#define E_INVALIDARG 0x80070057u
#define E_OUTOFMEMORY 0x8007000Eu
#define DXGI_ERROR_NOT_FOUND 0x887A0002u

/* A vtable for `iface` (its slots from com_methods.h): each slot named "iface::Method"; impl
 * names a method's shim by its bare name; any other slot stops the run naming itself. */
uint32_t ffx_vtable(const char *iface, const ffx_com_method *slots, const win32hle_shim *impl);

int ffx_d3d_trace(void);                                /* FFX_D3D_TRACE: objects made and freed */
void *ffx_obj_new(const char *type, size_t size);       /* zeroed, refs 1, no faces yet */
/* Give the object a face: a guest object with `vtable`, answering the IIDs (NULL-terminated;
 * IUnknown is always answered by the first face). Returns the face's guest VA. */
uint32_t ffx_obj_face(ffx_obj *o, uint32_t vtable, const unsigned char *const *iids);
ffx_obj *ffx_obj_of(uint32_t guest);                    /* the host object of a face, or NULL */
#define FFX_OBJ(T, guest) ((T *)ffx_obj_of(guest))
uint32_t ffx_obj_guest(ffx_obj *o, int face);           /* a face's guest VA */
void ffx_obj_addref(ffx_obj *o);
uint32_t ffx_obj_query(ffx_obj *o, uint32_t riid, uint32_t out);   /* QueryInterface from the host: an HRESULT */
uint32_t ffx_obj_release(ffx_obj *o);                   /* the count left; at 0 destroyed */

/* IUnknown and ID3D11DeviceChild / IDXGIObject helpers, for impl tables */
void ffx_QueryInterface(void);
void ffx_AddRef(void);
void ffx_Release(void);
void ffx_SetPrivateData(void);
void ffx_SetPrivateDataInterface(void);
void ffx_GetPrivateData(void);
#define FFX_IUNKNOWN { "QueryInterface", ffx_QueryInterface }, { "AddRef", ffx_AddRef }, { "Release", ffx_Release }
#define FFX_PRIVDATA { "SetPrivateData", ffx_SetPrivateData }, { "SetPrivateDataInterface", ffx_SetPrivateDataInterface }, \
                     { "GetPrivateData", ffx_GetPrivateData }

int ffx_iid_eq(uint32_t guest_iid, const unsigned char *iid);
const char *ffx_iid_name(uint32_t guest_iid);           /* for logs */

#endif
