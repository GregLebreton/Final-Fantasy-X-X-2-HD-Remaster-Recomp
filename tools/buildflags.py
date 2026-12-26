"""Build settings shared by tools/compile_check.py (the lifted code) and tools/build_win.py (the
runtime), which must agree on them.

MEM_BASE: the host address of the guest's 4 GB (RECOMP_MEM_BASE). Lifted code adds it as a
constant; without it every guest access adds g_mem_base, a global the compiler reloads after
each store. 0x40_0000_0000 (256 GB) is free on Windows and fits Android's 39-bit address space.
Every object of one program must be built with the same value (env MEM_BASE to change it).

FAST (env FAST=0 to turn off): pcrecomp's three speed modes. RECOMP_X87_RING: the x87 stack as
a ring, a push or pop moving one value where the default shifts all eight. RECOMP_LOCAL_REGS: each
lifted function keeps the registers in locals, which the compiler holds in host registers, where
globals had to be reloaded after every guest store. RECOMP_X87_LOCAL: the same for the x87 values
a function pushes. Without them FFX ran at 8 frames a second on the Thor. The runtime and every
lifted object must agree, so they are in MEM_FLAGS, which all of them use; the lifted code must
come from a lifter that writes registers back at each exit (patch 0015 adds that to lift32).

REG_FILE (env REG_FILE=0 to turn off): the emulated registers in one block, and every symbol hidden
but the few Java and SDL look up (patch 0018). By default a shared library reaches each of its own
variables through an address table and each of its own functions through a stub; that was 40% of the
lifted code's bytes. -ffunction-sections lets the link put the hot functions side by side.

flags_changed: whether an object folder was built with other flags (a stamp file in it), so a
change of flags rebuilds every object, not only those whose source is newer.
"""
import os

MEM_BASE = os.environ.get('MEM_BASE', '0x4000000000')
MEM_FLAGS = [f'-DRECOMP_MEM_BASE={MEM_BASE}ull']
if os.environ.get('FAST', '1') != '0':
    MEM_FLAGS += ['-DRECOMP_X87_RING', '-DRECOMP_LOCAL_REGS']
    # X87_LOCAL=0: without the x87 values in locals (a Thor battle crash, 2026-12-13, under test)
    if os.environ.get('X87_LOCAL', '1') != '0':
        MEM_FLAGS += ['-DRECOMP_X87_LOCAL']
if os.environ.get('REG_FILE', '1') != '0':
    MEM_FLAGS += ['-DRECOMP_REG_FILE', '-fvisibility=hidden', '-ffunction-sections']


def flags_changed(objdir, flags):
    """True (and the stamp rewritten) when objdir's objects were built with other flags."""
    stamp = os.path.join(objdir, '.flags')
    want = '\n'.join(flags)
    try:
        with open(stamp) as f:
            if f.read() == want:
                return False
    except OSError:
        pass
    os.makedirs(objdir, exist_ok=True)
    with open(stamp, 'w') as f:
        f.write(want)
    return True
