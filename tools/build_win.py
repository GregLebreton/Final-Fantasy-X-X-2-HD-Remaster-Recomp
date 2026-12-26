"""Build the Windows x86_64 test host for one lifted exe: build/win/<game>/ffx-host.exe.

This is the bring-up build, for running the lifted code on the PC before the Thor. It is
the Android build's runtime (pcrecomp's win32hle, runtime/host) compiled with llvm-mingw
for x86_64 Windows, with runtime/compat/win filling in the POSIX calls MinGW lacks. The
game code's objects come from tools/compile_check.py with TARGET=win (run that first; a
full compile takes about 15 minutes).

Usage: python tools/build_win.py [ffx|ffx2|will]
Then:  build/win/<game>/ffx-host.exe "<game folder>" FFX.exe
Env: DEV_TOOLS, MINGW (default dev-tools/llvm-mingw-*), JOBS

Game-derived output (everything in build/): never commit or share it.
"""
import concurrent.futures as cf
import glob
import os
import shutil
import subprocess
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import buildflags
import release

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAME = sys.argv[1] if len(sys.argv) > 1 else 'ffx'
DEV_TOOLS = os.environ.get('DEV_TOOLS', os.path.expanduser('~/dev-tools'))
MINGW = os.environ.get('MINGW') or sorted(glob.glob(os.path.join(DEV_TOOLS, 'llvm-mingw-*')))[-1]
CLANG = os.path.join(MINGW, 'bin', 'x86_64-w64-mingw32-clang.exe')
JOBS = int(os.environ.get('JOBS', os.cpu_count() or 4))
EXE_OF = {'ffx': 'FFX.exe', 'ffx2': 'FFX-2.exe', 'will': 'FFX&X-2_Will.exe'}


def bash():
    for c in (r'C:/Program Files/Git/bin/bash.exe', 'bash', 'sh'):
        if not os.path.isabs(c) or os.path.isfile(c):
            return c


def magic_objects(game):
    """A game's magic DLLs (tools/lift_magic.py, compile_check.py magic/<game>): every object
    (one per lifted C file, and magic_table.o), or none."""
    root = os.path.join(HERE, 'gen', f'magic_{game}')
    o = sorted(glob.glob(os.path.join(os.path.join(HERE, 'build', 'win', 'obj'), f'magic_{game}', '*.o')))
    n = len(glob.glob(os.path.join(root, 'magic_*', 'c', '*.c'))) + 1
    if not os.path.isfile(os.path.join(root, 'magic_table.c')):
        return []
    if len(o) != n:
        print(f'magic DLLs of {game}: {len(o)} of {n} objects, left out (compile_check.py magic/{game})', file=sys.stderr)
        return []
    print(f'magic DLLs: {len(o) - 1} objects')
    return o


def main():
    pcrecomp = subprocess.run([bash(), os.path.join(HERE, 'tools', 'pcrecomp.sh')], check=True,
                              capture_output=True, text=True).stdout.strip().splitlines()[-1]
    hle = os.path.join(pcrecomp, 'runtime', 'win32hle')
    r32 = os.path.join(pcrecomp, 'runtime', 'recomp32')
    compat = os.path.join(HERE, 'runtime', 'compat')
    win = os.path.join(compat, 'win')
    sdl = os.path.join(HERE, 'build', 'win', 'sdl2')
    stb = os.path.join(DEV_TOOLS, 'stb')
    if not os.path.isfile(os.path.join(sdl, 'libSDL2.dll.a')):
        sys.exit(f'no SDL2 for Windows in {sdl} (see docs/feasibility.md, "Windows test host")')
    gen_obj = os.path.join(HERE, 'build', 'win', 'obj', GAME)
    gobjs = sorted(glob.glob(os.path.join(gen_obj, '*.o')))
    nsrc = len(glob.glob(os.path.join(HERE, 'gen', GAME, 'c', '*.c')))
    if not gobjs or len(gobjs) != nsrc:
        sys.exit(f'{len(gobjs)} of {nsrc} game objects in {gen_obj}: run TARGET=win tools/compile_check.py {GAME}')

    # The Vulkan headers (Khronos, as the NDK ships them): the layer loads Vulkan through SDL
    vkinc = os.path.join(HERE, 'build', 'win', 'vkinc')
    if not os.path.isdir(os.path.join(vkinc, 'vulkan')):
        ndk = sorted(glob.glob(os.path.join(DEV_TOOLS, 'android-sdk', 'ndk', '*')))[-1]
        sysinc = os.path.join(ndk, 'toolchains', 'llvm', 'prebuilt', 'windows-x86_64', 'sysroot', 'usr', 'include')
        for d in ('vulkan', 'vk_video'):
            shutil.copytree(os.path.join(sysinc, d), os.path.join(vkinc, d))
    flags = ['-fno-strict-aliasing', '-fwrapv', '-w', '-O2', '-g', '-D_GNU_SOURCE', '-DHLE_NO_METAL',
             '-D_FILE_OFFSET_BITS=64', '-include', os.path.join(win, 'posix_win.h'),
             '-I', win, '-I', compat, '-I', os.path.join(sdl, 'include'),
             '-I', os.path.join(sdl, 'include-config-release', 'SDL2'), '-I', os.path.join(sdl, 'include', 'SDL2'),
             '-I', r32, '-I', hle, '-I', os.path.join(DEV_TOOLS, 'pl_mpeg'),
             '-I', os.path.join(HERE, 'runtime', 'host'), '-I', os.path.join(HERE, 'runtime', 'host', 'd3d11'), '-I', os.path.join(HERE, 'third_party', 'libvpx'), '-I', vkinc]
    flags += buildflags.MEM_FLAGS                                 # as the lifted code (tools/buildflags.py)
    try:
        flags += release.tables()                                 # the supported releases and this revision's addresses
    except release.ReleaseError as e:
        sys.exit(str(e))
    srcs = [f for f in glob.glob(os.path.join(hle, '*.c'))
            if not f.endswith('_selftest.c') and os.path.basename(f) != 'wsock32.c']
    srcs += glob.glob(os.path.join(win, '*.c')) + glob.glob(os.path.join(HERE, 'runtime', 'host', '*.c'))
    srcs += glob.glob(os.path.join(HERE, 'runtime', 'host', 'd3d11', '*.c'))
    extra = {}
    if os.path.isfile(os.path.join(stb, 'stb_truetype.h')):
        srcs.append(os.path.join(compat, 'ttf_stb.c'))
        extra[srcs[-1]] = ['-DHAVE_STB_TRUETYPE', '-I', stb]
    rt = os.path.join(HERE, 'build', 'win', 'obj', 'rt')
    os.makedirs(rt, exist_ok=True)
    if buildflags.flags_changed(rt, flags):                       # other flags: every object again
        for o in glob.glob(os.path.join(rt, '*.o')):
            os.remove(o)
    headers = (glob.glob(os.path.join(hle, '*.h')) + glob.glob(os.path.join(r32, '*.h'))
               + glob.glob(os.path.join(win, '**', '*.h'), recursive=True)
               + glob.glob(os.path.join(HERE, 'runtime', 'host', '**', '*.h'), recursive=True)
               + glob.glob(os.path.join(release.TABLES, '*.h')))
    newest_h = max(os.path.getmtime(h) for h in headers)

    def one(src):
        o = os.path.join(rt, os.path.basename(src)[:-2] + '.o')
        if os.path.exists(o) and os.path.getmtime(o) > max(os.path.getmtime(src), newest_h):
            return src, o, None
        r = subprocess.run([CLANG] + flags + extra.get(src, []) + ['-c', src, '-o', o], capture_output=True, text=True)
        return src, o, (r.stderr if r.returncode else None)

    objs, failed = [], 0
    with cf.ThreadPoolExecutor(JOBS) as pool:
        for src, o, err in pool.map(one, srcs):
            objs.append(o)
            if err:
                failed += 1
                print(f'FAILED {src}\n{err}', file=sys.stderr)
    if failed:
        sys.exit(f'{failed} runtime files failed')

    out = os.path.join(HERE, 'build', 'win', GAME)
    os.makedirs(out, exist_ok=True)
    exe = os.path.join(out, 'ffx-host.exe')
    # Many objects: pass them in a response file.
    rsp = os.path.join(out, 'link.rsp')
    # The game's own DLLs, lifted (tools/lift.py dlls, then TARGET=win tools/compile_check.py dlls):
    # each one found is linked in, and runtime/host/ffx_modules.c loads it.
    dobjs = []
    for d in sorted(glob.glob(os.path.join(HERE, 'build', 'win', 'obj', 'dll_*'))):
        n = os.path.basename(d)[4:]
        o = sorted(glob.glob(os.path.join(d, '*.o')))
        if len(o) == len(glob.glob(os.path.join(HERE, 'gen', 'dll', n, 'c', '*.c'))):
            dobjs += o
            print(f'lifted DLL: {n}.dll')
    with open(rsp, 'w') as f:
        for o in gobjs + dobjs + magic_objects(GAME) + objs:
            f.write('"' + o.replace('\\', '/') + '"\n')
    r = subprocess.run([CLANG, '-o', exe, '@' + rsp, '-L', sdl, '-lSDL2', '-lpthread', '-lws2_32', '-lwinmm', '-lole32',
                        os.path.join(HERE, 'build', 'vpx-win', 'libvpx.a'), '-ldbghelp', '-g', '-Wl,--stack,8388608'], capture_output=True, text=True)
    if r.returncode:
        undef = [l for l in r.stderr.splitlines() if 'undefined symbol' in l]
        print('\n'.join(undef[:60] if undef else r.stderr.splitlines()[:60]), file=sys.stderr)
        sys.exit(f'link failed ({len(undef)} undefined symbols)')
    shutil.copy2(os.path.join(sdl, 'SDL2.dll'), out)
    for dll in ('libunwind.dll', 'libc++.dll', 'libwinpthread-1.dll'):
        p = os.path.join(MINGW, 'x86_64-w64-mingw32', 'bin', dll)
        if os.path.isfile(p):
            shutil.copy2(p, out)
    print(f'{exe}\nrun: "{exe}" "<game folder>" {EXE_OF[GAME]}')


if __name__ == '__main__':
    main()
