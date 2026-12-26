"""The programs of the fast on-device build, for the device (tools/native): the converter and the compiler.

  python tools/build_native.py      (with a Python that has capstone, for its headers)

Writes build/native/arm64/convert and pool, linked against the Termux libraries that pack_ondevice.py
packs (TERMUX: as there). They hold no game code: only tools/native's sources go in.
"""
import concurrent.futures as cf
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_android as ba  # noqa: E402

SRC = os.path.join(ba.HERE, 'tools', 'native')
OUT = os.path.join(ba.HERE, 'build', 'native', 'arm64')
CONVERT = ['x86', 'find', 'lift', 'flags', 'regs', 'share', 'convert']
POOL = ['pool', 'direct', 'alloc']


def build(termux):
    """Returns the paths of the two programs, made again when a source is newer."""
    import capstone
    lib = os.path.join(termux, 'root', 'data', 'data', 'com.termux', 'files', 'usr', 'lib')
    cxx = os.path.join(ba.NDK, 'toolchains', 'llvm', 'prebuilt', 'windows-x86_64', 'bin', 'clang++.exe')
    base = [cxx, '--target=aarch64-linux-android30', '-std=c++17', '-O2', '-static-libstdc++', '-Wl,--strip-all', '-Wl,-z,max-page-size=16384']
    newest = max(os.path.getmtime(os.path.join(SRC, n)) for n in os.listdir(SRC) if n.endswith(('.cpp', '.h', '.inc')))
    os.makedirs(OUT, exist_ok=True)
    jobs = {'convert': [f'{SRC}/{n}.cpp' for n in CONVERT] + ['-I', os.path.join(os.path.dirname(capstone.__file__), 'include'),
                                                              os.path.realpath(os.path.join(lib, 'libcapstone.so'))],
            'pool': [f'{SRC}/{n}.cpp' for n in POOL] + ['-Wno-return-type', os.path.realpath(os.path.join(lib, 'libLLVM.so')), '-Wl,--allow-shlib-undefined']}

    def one(n):
        out = os.path.join(OUT, n)
        if not os.path.exists(out) or os.path.getmtime(out) < newest:
            r = subprocess.run(base + jobs[n] + ['-o', out], capture_output=True, text=True)
            if r.returncode:
                sys.exit(f'{n}: {r.stderr[-3000:]}')
        return out
    with cf.ThreadPoolExecutor(2) as ex:
        return tuple(ex.map(one, ('convert', 'pool')))


if __name__ == '__main__':
    print(*build(os.environ.get('TERMUX') or os.path.expanduser('~/Projects/re2-recomp/build/termux')), sep='\n')
