"""Compile one game's lifted C (gen/<game>/c, from tools/lift.py) for the Thor (arm64 Android),
with the flags tools/build_android.sh will use, and report which files fail. No linking: this is
the "does the lift compile" stage. Objects go to build/android/obj/<game> (reused when newer).

Usage: python tools/compile_check.py [ffx|ffx2|will|dll/<name>|dlls]
  dll/<name>   one lifted DLL (gen/dll/<name>, from tools/lift.py dlls); dlls: all of them.
               Its dispatch table is renamed dll_<name>_dispatch_table (ffx_modules.c).
  magic/<game> a game's magic DLLs (gen/magic_<game>, from tools/lift_magic.py), each table
               renamed magic_NNNN_dispatch_table, and their magic_table.c; objects in
               <obj>/magic_<game>.
Env: DEV_TOOLS, ANDROID_HOME, NDK, OPT (default -O2), JOBS (default: all cores)
TARGET=win: for the Windows x86_64 test host instead (llvm-mingw, objects in build/win/obj/<game>)

Python rather than sh: the project may live in a folder with a space, and a space in every path
is easier to get right with argument lists than with shell word splitting.
"""
import concurrent.futures as cf
import glob
import os
import shutil
import subprocess
import sys
import time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import buildflags

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAME = sys.argv[1] if len(sys.argv) > 1 else 'ffx'
DEV_TOOLS = os.environ.get('DEV_TOOLS', os.path.expanduser('~/dev-tools'))
ANDROID_HOME = os.environ.get('ANDROID_HOME', os.path.join(DEV_TOOLS, 'android-sdk'))
NDK = os.environ.get('NDK') or sorted(glob.glob(os.path.join(ANDROID_HOME, 'ndk', '*')))[-1]
HOST = 'windows-x86_64' if os.name == 'nt' else 'linux-x86_64'
EXE = '.exe' if os.name == 'nt' else ''
CLANG = os.path.join(NDK, 'toolchains', 'llvm', 'prebuilt', HOST, 'bin', 'clang' + EXE)
OPT = os.environ.get('OPT', '-O2')
TARGET = os.environ.get('TARGET', 'android')
if TARGET == 'win':
    MINGW = os.environ.get('MINGW') or sorted(glob.glob(os.path.join(DEV_TOOLS, 'llvm-mingw-*')))[-1]
    CLANG = os.path.join(MINGW, 'bin', 'x86_64-w64-mingw32-clang.exe')
JOBS = int(os.environ.get('JOBS', os.cpu_count() or 4))


def bash():
    if os.name != 'nt':
        return shutil.which('bash') or shutil.which('sh') or '/bin/sh'
    for c in (r'C:/Program Files/Git/bin/bash.exe', 'bash', 'sh'):
        if not os.path.isabs(c) or os.path.isfile(c):
            return c


def main():
    if GAME.startswith('magic/'):
        return compile_magic(GAME[6:])
    if GAME == 'dlls':
        bad = 0
        for d in sorted(os.listdir(os.path.join(HERE, 'gen', 'dll'))):
            if os.path.isdir(os.path.join(HERE, 'gen', 'dll', d, 'c')):
                bad += compile_one('dll/' + d)
        sys.exit(1 if bad else 0)
    sys.exit(1 if compile_one(GAME) else 0)


def base_flags(pcrecomp):
    flags = (['-D_FILE_OFFSET_BITS=64'] if TARGET == 'win' else ['--target=aarch64-linux-android30', '-fPIC'])
    return flags + ['-fno-strict-aliasing', '-fwrapv', '-w',
                    '-I', os.path.join(HERE, 'runtime', 'compat'),
                    '-I', os.path.join(pcrecomp, 'runtime', 'recomp32'),
                    '-I', os.path.join(pcrecomp, 'runtime', 'win32hle'), OPT] + buildflags.MEM_FLAGS


def run_jobs(jobs, label, log_path):
    """jobs: (src, obj, flags). Those whose object is newer than the source are skipped."""
    def one(job):
        src, o, fl = job
        if os.path.exists(o) and os.path.getmtime(o) > os.path.getmtime(src):
            return src, True, '', 0.0
        t = time.time()
        r = subprocess.run([CLANG] + fl + ['-c', src, '-o', o], capture_output=True, text=True)
        return src, r.returncode == 0, r.stderr, time.time() - t
    start, failed = time.time(), 0
    with open(log_path, 'w') as log, cf.ThreadPoolExecutor(JOBS) as pool:
        for src, ok, err, dt in pool.map(one, jobs):
            if not ok:
                failed += 1
                log.write(f'FAILED {src}\n{err}\n')
                log.flush()
    print(f'{label}: {len(jobs)} files, {failed} failed, {time.time() - start:.0f} s (log: {log_path})')
    return failed


def compile_magic(game):
    pcrecomp = subprocess.run([bash(), os.path.join(HERE, 'tools', 'pcrecomp.sh')], check=True,
                              capture_output=True, text=True).stdout.strip().splitlines()[-1]
    root = os.path.join(HERE, 'gen', f'magic_{game}')
    if not os.path.isfile(os.path.join(root, 'magic_table.c')):
        sys.exit(f'nothing lifted in {root}: run tools/lift_magic.py {game} first')
    obj = os.path.join(HERE, 'build', 'win' if TARGET == 'win' else 'android', 'obj', f'magic_{game}')
    os.makedirs(obj, exist_ok=True)
    common = base_flags(pcrecomp)
    if buildflags.flags_changed(obj, common):
        for o in glob.glob(os.path.join(obj, '*.o')):
            os.remove(o)
    jobs = [(os.path.join(root, 'magic_table.c'), os.path.join(obj, 'magic_table.o'),
             common + ['-I', os.path.join(HERE, 'runtime', 'host')])]
    for d in sorted(glob.glob(os.path.join(root, 'magic_*', 'c'))):
        n = os.path.basename(os.path.dirname(d))
        fl = common + ['-I', d, '-include', 'recomp_funcs.h',
                       f'-Drecomp_dispatch_table={n}_dispatch_table', f'-Drecomp_dispatch_count={n}_dispatch_count']
        for src in sorted(glob.glob(os.path.join(d, '*.c'))):
            jobs.append((src, os.path.join(obj, f'{n}__{os.path.basename(src)[:-2]}.o'), fl))
    sys.exit(1 if run_jobs(jobs, f'magic/{game}', os.path.join(HERE, 'build', f'compile-magic_{game}{"-win" if TARGET == "win" else ""}.log')) else 0)


def compile_one(GAME):
    pcrecomp = subprocess.run([bash(), os.path.join(HERE, 'tools', 'pcrecomp.sh')], check=True,
                              capture_output=True, text=True).stdout.strip().splitlines()[-1]
    gen = os.path.join(HERE, 'gen', GAME, 'c')
    if not os.path.isfile(os.path.join(gen, 'recomp_funcs.h')):
        sys.exit(f'nothing lifted in {gen}: run tools/lift.py {GAME} first')
    obj = os.path.join(HERE, 'build', 'win' if TARGET == 'win' else 'android', 'obj', GAME.replace('/', '_'))
    os.makedirs(obj, exist_ok=True)
    flags = (['-D_FILE_OFFSET_BITS=64'] if TARGET == 'win' else ['--target=aarch64-linux-android30', '-fPIC'])
    flags += ['-fno-strict-aliasing', '-fwrapv', '-w',
             '-I', os.path.join(HERE, 'runtime', 'compat'),
             '-I', os.path.join(pcrecomp, 'runtime', 'recomp32'),
             '-I', os.path.join(pcrecomp, 'runtime', 'win32hle'),
             '-I', gen, OPT, '-include', 'recomp_funcs.h']
    if GAME.startswith('dll/'):
        n = GAME[4:]
        flags += [f'-Drecomp_dispatch_table=dll_{n}_dispatch_table', f'-Drecomp_dispatch_count=dll_{n}_dispatch_count']
    flags += buildflags.MEM_FLAGS
    if buildflags.flags_changed(obj, flags):                      # other flags: every object again
        for o in glob.glob(os.path.join(obj, '*.o')):
            os.remove(o)
    files = sorted(glob.glob(os.path.join(gen, '*.c')))

    def one(src):
        o = os.path.join(obj, os.path.basename(src)[:-2] + '.o')
        if os.path.exists(o) and os.path.getmtime(o) > os.path.getmtime(src):
            return src, True, '', 0.0
        t = time.time()
        r = subprocess.run([CLANG] + flags + ['-c', src, '-o', o], capture_output=True, text=True)
        return src, r.returncode == 0, r.stderr, time.time() - t

    start = time.time()
    log_path = os.path.join(HERE, 'build', f'compile-{GAME.replace("/", "_")}{"-win" if TARGET == "win" else ""}.log')
    failed = 0
    slowest = []
    with open(log_path, 'w') as log, cf.ThreadPoolExecutor(JOBS) as pool:
        for src, ok, err, dt in pool.map(one, files):
            slowest.append((dt, os.path.basename(src)))
            if not ok:
                failed += 1
                log.write(f'FAILED {src}\n{err}\n')
                log.flush()
    slowest.sort(reverse=True)
    print(f'{GAME}: {len(files)} files, {failed} failed, {time.time() - start:.0f} s (log: {log_path})')
    print('slowest:', ', '.join(f'{n} {d:.0f}s' for d, n in slowest[:5]))
    return failed


if __name__ == '__main__':
    main()
