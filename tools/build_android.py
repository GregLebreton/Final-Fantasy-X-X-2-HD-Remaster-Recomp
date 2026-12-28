"""Build the native libraries for the Thor APK (arm64-v8a) into build/jniLibs/arm64-v8a:
  libSDL2.so   SDL2 from source (CMake and Ninja from the Android SDK), Vulkan on
  libffx.so    FFX.exe lifted (objects from tools/compile_check.py ffx), its lifted DLLs,
               pcrecomp's win32hle and runtime/host
  libffx2.so   FFX-2.exe the same way, when it is compiled (tools/compile_check.py ffx2)
(each also kept unstripped in build/android/sym). Then package with Gradle in android/ (tools/run_thor.sh does both). Every library but SDL2
holds game code: never commit or share build/.

The runtime is built once and linked into each game's library. The lifted DLLs (msvcr110,
fmodex, ...) are the same files for both games, so their objects are shared too.

Usage: python tools/build_android.py
Env: DEV_TOOLS, ANDROID_HOME, NDK, SDL2_SRC, JOBS; RUNTIME_ONLY=1 (no game libraries), ONLY=ffx|ffx2 (link that game only)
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
DEV_TOOLS = os.environ.get('DEV_TOOLS', os.path.expanduser('~/dev-tools'))
ANDROID_HOME = os.environ.get('ANDROID_HOME', os.path.join(DEV_TOOLS, 'android-sdk'))
NDK = os.environ.get('NDK') or sorted(glob.glob(os.path.join(ANDROID_HOME, 'ndk', '*')))[-1]
SDL2_SRC = os.environ.get('SDL2_SRC') or sorted(glob.glob(os.path.join(DEV_TOOLS, 'SDL2', 'SDL2-*')))[-1]
CMAKE_BIN = sorted(glob.glob(os.path.join(ANDROID_HOME, 'cmake', '*', 'bin')))[-1]
JOBS = int(os.environ.get('JOBS', os.cpu_count() or 4))
API = 30
HOST = 'windows-x86_64' if os.name == 'nt' else 'linux-x86_64'
EXE = '.exe' if os.name == 'nt' else ''
CMAKE = os.path.join(CMAKE_BIN, 'cmake' + EXE)
NINJA = os.environ.get('NINJA') or os.path.join(CMAKE_BIN, 'ninja' + EXE)
CLANG = os.path.join(NDK, 'toolchains', 'llvm', 'prebuilt', HOST, 'bin', 'clang' + EXE)
TGT = [f'--target=aarch64-linux-android{API}']
B = os.path.join(HERE, 'build', 'android')
OUT = os.path.join(HERE, 'build', 'jniLibs', 'arm64-v8a')
GAMES = {'ffx': 'FFX.exe', 'ffx2': 'FFX-2.exe'}


def bash():
    if os.name != 'nt':
        return shutil.which('bash') or shutil.which('sh') or '/bin/sh'
    for c in (r'C:/Program Files/Git/bin/bash.exe', 'bash', 'sh'):
        if not os.path.isabs(c) or os.path.isfile(c):
            return c


def no_paths():
    """Flags that keep this PC's folders out of what is compiled (__FILE__, debug data)."""
    return [f'-ffile-prefix-map={a}=' for d in (HERE, DEV_TOOLS) for a in (d + os.sep, d.replace('\\', '/') + '/')]


def sdl2(share=False):
    out = os.path.join(B, 'sdl2_share' if share else 'sdl2')
    extra = ['-DCMAKE_C_FLAGS=' + ' '.join(f'"{f}"' for f in no_paths()), '-DCMAKE_SHARED_LINKER_FLAGS=-s'] if share else []
    if not os.path.isfile(os.path.join(out, 'libSDL2.so')):
        subprocess.run([CMAKE, '-S', SDL2_SRC, '-B', out, '-G', 'Ninja',
                        '-DCMAKE_MAKE_PROGRAM=' + NINJA,
                        '-DCMAKE_TOOLCHAIN_FILE=' + os.path.join(NDK, 'build', 'cmake', 'android.toolchain.cmake'),
                        '-DANDROID_ABI=arm64-v8a', f'-DANDROID_PLATFORM=android-{API}', '-DCMAKE_BUILD_TYPE=Release',
                        '-DSDL_SHARED=ON', '-DSDL_STATIC=OFF', '-DSDL_TEST=OFF', '-DSDL_VULKAN=ON'] + extra, check=True)
        subprocess.run([CMAKE, '--build', out, '-j', str(JOBS)], check=True)
    if not share:
        shutil.copy2(os.path.join(out, 'libSDL2.so'), OUT)
    return out


def runtime(sdl, pcrecomp, share=False):
    """The runtime's objects. share: for the public APK (tools/pack_ondevice.py): no debug data and
    no folder names of this PC in them, and without ffx_x87local.c, which includes game code."""
    hle = os.path.join(pcrecomp, 'runtime', 'win32hle')
    r32 = os.path.join(pcrecomp, 'runtime', 'recomp32')
    compat = os.path.join(HERE, 'runtime', 'compat')
    stb = os.path.join(DEV_TOOLS, 'stb')
    flags = TGT + ['-fPIC', '-fno-strict-aliasing', '-fwrapv', '-w', '-O2', '-g', '-D_GNU_SOURCE', '-DHLE_NO_METAL',
                   '-I', compat, '-I', os.path.join(sdl, 'include'),
                   '-I', os.path.join(sdl, 'include-config-release', 'SDL2'), '-I', os.path.join(sdl, 'include', 'SDL2'),
                   '-I', r32, '-I', hle, '-I', os.path.join(DEV_TOOLS, 'pl_mpeg'),
                   '-I', os.path.join(HERE, 'runtime', 'host'), '-I', os.path.join(HERE, 'runtime', 'host', 'd3d11'), '-I', os.path.join(HERE, 'third_party', 'libvpx')]
    flags += buildflags.MEM_FLAGS                                 # as the lifted code (tools/buildflags.py)
    try:
        flags += release.tables()                                 # the supported releases and this revision's addresses
    except release.ReleaseError as e:
        sys.exit(str(e))
    if share:
        flags.remove('-g')
        flags += no_paths()
    srcs = [f for f in glob.glob(os.path.join(hle, '*.c')) if not f.endswith('_selftest.c')]
    srcs += glob.glob(os.path.join(HERE, 'runtime', 'host', '*.c'))
    srcs += glob.glob(os.path.join(HERE, 'runtime', 'host', 'd3d11', '*.c'))
    if share:
        srcs = [f for f in srcs if os.path.basename(f) != 'ffx_x87local.c']
    extra = {}
    if os.path.isfile(os.path.join(stb, 'stb_truetype.h')):
        srcs.append(os.path.join(compat, 'ttf_stb.c'))
        extra[srcs[-1]] = ['-DHAVE_STB_TRUETYPE', '-I', stb]
    rt = os.path.join(B, 'obj', 'rt_share' if share else 'rt')
    os.makedirs(rt, exist_ok=True)
    if buildflags.flags_changed(rt, flags):
        for o in glob.glob(os.path.join(rt, '*.o')):
            os.remove(o)
    headers = (glob.glob(os.path.join(hle, '*.h')) + glob.glob(os.path.join(r32, '*.h'))
               + glob.glob(os.path.join(compat, '**', '*.h'), recursive=True)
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
                print(f'FAILED {src}\n{err[:3000]}', file=sys.stderr)
    if failed:
        sys.exit(f'{failed} runtime files failed')
    return objs


def objects(name):
    """A lifted module's objects, if every one of its C files is compiled."""
    o = sorted(glob.glob(os.path.join(B, 'obj', name.replace('/', '_'), '*.o')))
    src = glob.glob(os.path.join(HERE, 'gen', name, 'c', '*.c'))
    if not src or len(o) != len(src):
        return None
    when = {os.path.basename(x)[:-2]: os.path.getmtime(x) for x in o}
    old = sorted(os.path.basename(c) for c in src if when.get(os.path.basename(c)[:-2], 0) < os.path.getmtime(c))
    if old:   # linking these would leave out what changed (a new hook, say) without a word
        sys.exit(f'{name}: {len(old)} compiled before their source changed ({", ".join(old[:4])}): run tools/compile_check.py {name}')
    return o


def magic_objects(game):
    """A game's magic DLLs (tools/lift_magic.py, compile_check.py magic/<game>): every object
    (one per lifted C file, and magic_table.o), or none."""
    root = os.path.join(HERE, 'gen', f'magic_{game}')
    o = sorted(glob.glob(os.path.join(os.path.join(B, 'obj'), f'magic_{game}', '*.o')))
    n = len(glob.glob(os.path.join(root, 'magic_*', 'c', '*.c'))) + 1
    if not os.path.isfile(os.path.join(root, 'magic_table.c')):
        return []
    if len(o) != n:
        print(f'magic DLLs of {game}: {len(o)} of {n} objects, left out (compile_check.py magic/{game})', file=sys.stderr)
        return []
    print(f'magic DLLs: {len(o) - 1} objects')
    return o


def main():
    os.makedirs(OUT, exist_ok=True)
    pcrecomp = subprocess.run([bash(), os.path.join(HERE, 'tools', 'pcrecomp.sh')], check=True,
                              capture_output=True, text=True).stdout.strip().splitlines()[-1]
    sdl = sdl2()
    rt = runtime(sdl, pcrecomp)
    if os.environ.get('RUNTIME_ONLY') == '1':
        print(f'runtime objects in {os.path.join(B, "obj", "rt")}')
        return
    dobjs = []
    for d in sorted(os.listdir(os.path.join(HERE, 'gen', 'dll'))):
        o = objects('dll/' + d)
        if o:
            dobjs += o
            print(f'lifted DLL: {d}.dll')
        else:
            print(f'lifted DLL {d}.dll not compiled for Android: run tools/compile_check.py dll/{d}', file=sys.stderr)
    built = 0
    for game, exe in GAMES.items():
        if os.environ.get('ONLY', game) != game:              # the other game's last library stays: each holds its own runtime
            print(f'{exe}: left as it is (ONLY)')
            continue
        lib = os.path.join(OUT, f'lib{game}.so')
        if os.path.exists(lib):
            os.remove(lib)
        g = objects(game)
        if not g:
            print(f'{exe}: not compiled for Android (tools/compile_check.py {game}), left out')
            continue
        rsp = os.path.join(B, f'link-{game}.rsp')
        with open(rsp, 'w') as f:
            for o in g + dobjs + magic_objects(game) + rt:
                f.write('"' + o.replace('\\', '/') + '"\n')
        order = os.path.join(B, f'order-{game}.txt')      # hot functions side by side (tools/hot_order.py)
        place = [f'-Wl,--symbol-ordering-file={order}', '-Wl,--no-warn-symbol-ordering'] if os.path.isfile(order) else []
        print(f'{exe}: hot functions ' + ('placed together' if place else 'in link order: no ' + order))
        r = subprocess.run([CLANG] + TGT + place + ['-shared', '-o', lib, '@' + rsp, '-L', OUT, '-lSDL2', '-llog', '-landroid',
                                             os.path.join(HERE, 'build', 'vpx-arm64', 'libvpx.a'), '-lm', '-Wl,--no-undefined', '-Wl,-Bsymbolic', '-Wl,-z,max-page-size=16384'],
                           capture_output=True, text=True)
        if r.returncode:
            undef = [l for l in r.stderr.splitlines() if 'undefined symbol' in l]
            print('\n'.join(undef[:60] if undef else r.stderr.splitlines()[:60]), file=sys.stderr)
            sys.exit(f'{exe}: link failed ({len(undef)} undefined symbols)')
        # the APK's copy without debug symbols; the full one stays in build/android/sym for
        # llvm-addr2line on a crash report's libffx.so+0x... lines
        sym = os.path.join(B, 'sym')
        os.makedirs(sym, exist_ok=True)
        shutil.copy2(lib, os.path.join(sym, os.path.basename(lib)))
        strip = os.path.join(os.path.dirname(CLANG), 'llvm-strip' + EXE)
        subprocess.run([strip, '--strip-debug', lib], check=True)
        print(f'{exe}: {lib} ({os.path.getsize(lib) >> 20} MB; with symbols in {sym})')
        built += 1
    if not built:
        sys.exit('no game compiled for Android: run tools/compile_check.py ffx (and ffx2) first')


if __name__ == '__main__':
    main()
