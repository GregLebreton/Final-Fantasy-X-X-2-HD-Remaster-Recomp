/* ffx_dinput8.c - DirectInput 8 over win32hle's DirectInput (3/5): the system keyboard and
 * mouse, as IDirectInput8A and IDirectInputDevice8A, and one game controller listed (never
 * opened): FFX makes its pad from it and reads it through XInput (ffx_xinput.c).
 *
 * The objects are win32hle's, their vtables swapped for longer ones: DirectInput 8's
 * interfaces keep the old methods in the old slots and add some after them. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "win32hle.h"
#include "ffx_shims.h"

#define DI_OK            0u
#define DIERR_UNSUPPORTED 0x80004001u

static uint32_t g_vt_di8, g_vt_dev8;

static recomp_func_t shim(const char *name) {
    uint32_t va = hle_resolve(name);
    recomp_func_t f = va ? recomp_resolve(va) : NULL;
    if (!f) hle_fatal("[dinput8] no %s in win32hle", name);
    return f;
}

static void no_semantics(void) { RET(DI_OK, 5); }            /* EnumDevicesBySemantics(this, user, format, cb, ref, flags)... */
static void configure(void) { RET(DIERR_UNSUPPORTED, 5); }   /* ConfigureDevices(this, cb, params, flags, ref) */
static void dev_unsupported3(void) { RET(DIERR_UNSUPPORTED, 3); }
static void dev_unsupported4(void) { RET(DIERR_UNSUPPORTED, 4); }
static void dev_unsupported5(void) { RET(DIERR_UNSUPPORTED, 5); }

/* CreateDevice(this, guid, &device, outer): win32hle's device, with DirectInputDevice8's vtable */
static void di8_CreateDevice(void) {
    uint32_t a[4] = { A32(0), A32(1), A32(2), A32(3) };
    uint32_t hr = ffx_call_shim(shim("IDirectInputA::CreateDevice"), 4, a);
    if (hr == DI_OK && A32(2) && MEM32(A32(2))) MEM32(MEM32(A32(2))) = g_vt_dev8;
    RET(hr, 4);
}

/* EnumDevices(this, class, callback, ref, flags): the system mouse and keyboard, described as
 * DirectInput 8 describes them (its device types differ from DirectInput 3's, which
 * win32hle's enumeration gives: a game sorting devices by type would know neither), and one
 * game controller: an Xbox 360 pad (product {028E045E-0000-0000-0000-504944564944}). The game
 * asks WMI whether it is an XInput device (ffx_xinput.c answers yes) and then reads it through
 * XInput; it never opens it through DirectInput. Without it the game made no pad at all. */
static void put_guid(uint32_t at, uint32_t d1) {              /* {6F1D2B6x-D5A0-11CF-BFC7-444553540000} */
    static const uint8_t tail[12] = { 0xA0, 0xD5, 0xCF, 0x11, 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00 };
    MEM32(at) = d1;
    memcpy(hle_ptr(at + 4), tail, 12);
}
static void di8_EnumDevices(void) {
    uint32_t cls = A32(1), cb = A32(2), ref = A32(3);
    static const struct { uint32_t cls, guid, type; uint16_t usage; const char *name; } devs[] = {
        { 2, 0x6F1D2B60u, 0x0212u, 2, "Mouse" },               /* DI8DEVCLASS_POINTER, DI8DEVTYPE_MOUSE */
        { 3, 0x6F1D2B61u, 0x0413u, 6, "Keyboard" },            /* DI8DEVCLASS_KEYBOARD, DI8DEVTYPE_KEYBOARD (PC enhanced) */
        { 4, 0x6F1D2B70u, 0x10215u, 5, "Controller (XBOX 360 For Windows)" },  /* DI8DEVCLASS_GAMECTRL, a HID gamepad */
    };
    uint32_t mark = hle_scratch_mark(), p = hle_scratch(0x244);
    for (int i = 0; i < 3; i++) {
        if (cls && cls != devs[i].cls && !(cls == 1 && devs[i].cls != 4)) continue;   /* 0 all, 1 all but game controllers */
        memset(hle_ptr(p), 0, 0x244);
        MEM32(p) = 0x244;                                     /* DIDEVICEINSTANCEA */
        put_guid(p + 4, devs[i].guid), put_guid(p + 20, devs[i].guid);
        if (devs[i].cls == 4) {                               /* guidProduct: VID/PID, then "PIDVID" */
            static const uint8_t pidvid[12] = { 0, 0, 0, 0, 0, 0, 'P', 'I', 'D', 'V', 'I', 'D' };
            MEM32(p + 20) = 0x028E045Eu;
            memcpy(hle_ptr(p + 24), pidvid, 12);
        }
        MEM32(p + 36) = devs[i].type;
        strcpy((char *)hle_ptr(p + 40), devs[i].name), strcpy((char *)hle_ptr(p + 300), devs[i].name);
        MEM16(p + 576) = 1, MEM16(p + 578) = devs[i].usage;   /* HID usage page: generic desktop */
        uint32_t a[2] = { p, ref };
        if (!hle_call_guest(cb, 2, a)) break;                 /* DIENUM_STOP */
    }
    hle_scratch_release(mark);
    RET(DI_OK, 5);
}

static void vtables(void) {
    if (g_vt_di8) return;
    static const win32hle_shim mine[] = {
        { "IDirectInput8A::CreateDevice", di8_CreateDevice },
        { "IDirectInput8A::EnumDevices", di8_EnumDevices },
        { "IDirectInput8A::EnumDevicesBySemantics", no_semantics },
        { "IDirectInput8A::ConfigureDevices", configure },
        { "IDirectInputDevice8A::EnumEffectsInFile", dev_unsupported5 },
        { "IDirectInputDevice8A::WriteEffectToFile", dev_unsupported5 },
        { "IDirectInputDevice8A::BuildActionMap", dev_unsupported4 },
        { "IDirectInputDevice8A::SetActionMap", dev_unsupported4 },
        { "IDirectInputDevice8A::GetImageInfo", dev_unsupported3 },
        { 0, 0 } };
    win32hle_register(mine);
    static const char *const di8[] = {
        "IDirectInputA::QueryInterface", "IDirectInputA::AddRef", "IDirectInputA::Release", "IDirectInput8A::CreateDevice",
        "IDirectInput8A::EnumDevices", "IDirectInputA::GetDeviceStatus", "IDirectInputA::RunControlPanel",
        "IDirectInputA::Initialize", "IDirectInput2A::FindDevice", "IDirectInput8A::EnumDevicesBySemantics",
        "IDirectInput8A::ConfigureDevices", 0 };
    static const char *const dev8[] = {
        "IDirectInputDeviceA::QueryInterface", "IDirectInputDeviceA::AddRef", "IDirectInputDeviceA::Release",
        "IDirectInputDeviceA::GetCapabilities", "IDirectInputDeviceA::EnumObjects", "IDirectInputDeviceA::GetProperty",
        "IDirectInputDeviceA::SetProperty", "IDirectInputDeviceA::Acquire", "IDirectInputDeviceA::Unacquire",
        "IDirectInputDeviceA::GetDeviceState", "IDirectInputDeviceA::GetDeviceData", "IDirectInputDeviceA::SetDataFormat",
        "IDirectInputDeviceA::SetEventNotification", "IDirectInputDeviceA::SetCooperativeLevel",
        "IDirectInputDeviceA::GetObjectInfo", "IDirectInputDeviceA::GetDeviceInfo", "IDirectInputDeviceA::RunControlPanel",
        "IDirectInputDeviceA::Initialize", "IDirectInputDevice2A::CreateEffect", "IDirectInputDevice2A::EnumEffects",
        "IDirectInputDevice2A::GetEffectInfo", "IDirectInputDevice2A::GetForceFeedbackState",
        "IDirectInputDevice2A::SendForceFeedbackCommand", "IDirectInputDevice2A::EnumCreatedEffectObjects",
        "IDirectInputDevice2A::Escape", "IDirectInputDevice2A::Poll", "IDirectInputDevice2A::SendDeviceData",
        "IDirectInputDevice8A::EnumEffectsInFile", "IDirectInputDevice8A::WriteEffectToFile",
        "IDirectInputDevice8A::BuildActionMap", "IDirectInputDevice8A::SetActionMap", "IDirectInputDevice8A::GetImageInfo", 0 };
    int n = 0;
    while (di8[n]) n++;
    uint32_t *vt = (uint32_t *)hle_heap_alloc(4u * (uint32_t)n, 1);
    for (int i = 0; i < n; i++) if (!(vt[i] = hle_resolve(di8[i]))) hle_fatal("[dinput8] no %s", di8[i]);
    g_vt_di8 = hle_va(vt);
    n = 0;
    while (dev8[n]) n++;
    vt = (uint32_t *)hle_heap_alloc(4u * (uint32_t)n, 1);
    for (int i = 0; i < n; i++) if (!(vt[i] = hle_resolve(dev8[i]))) hle_fatal("[dinput8] no %s", dev8[i]);
    g_vt_dev8 = hle_va(vt);
}

/* DirectInput8Create(hinst, version, riid, &out, outer) */
static void k_DirectInput8Create(void) {
    uint32_t a[4] = { A32(0), 0x0500, A32(3), 0 };
    uint32_t hr = ffx_call_shim(shim("DirectInputCreateA"), 4, a);       /* made first: its vtables registered */
    vtables();
    if (hr == DI_OK && A32(3) && MEM32(A32(3))) MEM32(MEM32(A32(3))) = g_vt_di8;
    fprintf(stderr, "[dinput8] DirectInput8Create: keyboard, mouse and one XInput pad\n");
    RET(hr, 5);
}

static const win32hle_shim g_dinput8[] = {
    { "DirectInput8Create", k_DirectInput8Create },
    { 0, 0 }
};
void ffx_dinput8_register(void) { win32hle_register(g_dinput8); }
