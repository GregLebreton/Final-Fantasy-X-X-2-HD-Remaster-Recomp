"""Lift the user's own FINAL FANTASY X/X-2 HD Remaster exes (Steam or GOG) to C with pcrecomp.

Usage: python tools/lift.py [ffx|ffx2|will|dlls] [copy]
  ffx          FFX.exe into gen/ffx/ (default)
  ffx2         FFX-2.exe into gen/ffx2/
  will         FFX&X-2_Will.exe (Eternal Calm / Will) into gen/will/
  dlls         the game's own DLLs the three exes share (DLLS below) into gen/dll/<name>/,
               each from a copy rebased to its own address (build/rebased, by pcrecomp's
               tools/pe/rebase.py), so every lifted function's VA is unique. The host maps
               each DLL at the same address (runtime/host/ffx_modules.c holds the table).
  copy         the game's folder, or steam or gog (default: GAME_DIR, else the copy found on
               this PC). tools/release.py checks it: only complete, original files of a
               release listed in tools/releases are lifted
  --wrap-only  only put the HOOKS wrappers into the gen/<game>/c files already there

pcrecomp: this project's own patched copy in build/pcrecomp, made by tools/pcrecomp.sh from the
checkout in dev-tools/pcrecomp (PCRECOMP overrides it); the checkout is left as it is.

Writes gen/<game>/pe.json, functions.json, import_stubs.c and c/*.c (git-ignored: the output is
derived from the game and is never committed or shared), and release.json, naming the release it
came from. GEN_DIR=<folder> writes there instead of gen/ (to compare two copies). Run it with a Python that has capstone
and pefile, e.g. ../../../Users/<you>/Projects/re2-recomp/.venv/Scripts/python.exe tools/lift.py
"""
import json
import os
import shutil
import subprocess
import sys
import time

import release

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN = os.environ.get('GEN_DIR') or os.path.join(HERE, 'gen')
ARGS = sys.argv[1:]
WRAP_ONLY = '--wrap-only' in ARGS
ARGS = [a for a in ARGS if a != '--wrap-only']
GAME_ID = ARGS[0] if ARGS and ARGS[0] in ('ffx', 'ffx2', 'will', 'dlls') else 'ffx'
ARGS = [a for a in ARGS if a not in ('ffx', 'ffx2', 'will', 'dlls')]
COPY = ARGS[0] if ARGS else None

# Functions reached only through pointer tables in the game's data, which pcrecomp's scan
# misses (patches/pcrecomp-0002-lift-seeds.patch adds --seed), are in
# tools/seeds/<code revision>/<game>.txt (tools/seeds.py collects them).

# Functions the host can step in front of (runtime/host/ffx_hooks.h): the lifted sub_X becomes
# sub_X_lifted, and a new sub_X calls the host's hook ffx_hook_X with it, when one is set.
# Every caller, direct or through recomp_lookup, reaches the wrapper.
HOOKS = {'2026-09-10': {   # by code revision (tools/release.py): another build has other addresses
    'ffx': [
        0x00820AE0,   # the frame's time step, f(float dt) (Turbo: ffx_turbo.c)
        0x0081FD30,   # may more than one game step run this frame, f() (Turbo: ffx_turbo.c)
        0x0070ADD0,   # dialogue and voice advance, thiscall f(op, arg) (Turbo's fast-forward)
        0x007E3B70,   # spell effect data offsets to pointers, f(dst, src) (ffx_magicfix.c)
        0x00787E00,   # the effects: their update half (0) and drawing half (1) (ffx_effects.c)
        0x007FF680,   # the start of the main loop's drawing pass of the effects (ffx_effects.c)
        0x007EB580,   # effects, one of the pass's calls (op_gs1_transfer) (ffx_effects.c)
        0x009083E0,   # effects: the field's particles (ffx_effects.c)
        0x00762240,   # effects: the parts (ffx_effects.c)
        0x007EC470,   # effects: the ordering tables (ffx_effects.c)
        0x006A52F0,   # puts a geometry on the frame's effect list, thiscall f(flags) (ffx_effects.c)
        0x00645840,   # ends a path of that list (ffx_effects.c)
        0x00656940,   # adds a draw event to it, thiscall f(16 bytes) (ffx_effects.c)
        0x006F0070,   # read one save file, f(slot list index) (Continue: ffx_continue.c)
        0x004CA140,   # direction times matrix, thiscall f(out, in) (ffx_fastmath.c: done natively)
        0x004C9EB0,   # point times matrix, thiscall f(out, in) (ffx_fastmath.c)
        0x00598B50,   # clear the slots with a key, thiscall f(unused, key) (ffx_fastmath.c)
        0x006ED5C0,   # x87 float routine with its stack in registers (tools/x87local.py, ffx_x87local.c)
        0x006ED5D0,   # x87 float routine with its stack in registers (tools/x87local.py, ffx_x87local.c)
        0x00705850,   # x87 float routine with its stack in registers (tools/x87local.py, ffx_x87local.c)
        0x007058F0,   # x87 float routine with its stack in registers (tools/x87local.py, ffx_x87local.c)
        0x00705ED0,   # x87 float routine with its stack in registers (tools/x87local.py, ffx_x87local.c)
        0x00705FA0,   # x87 float routine with its stack in registers (tools/x87local.py, ffx_x87local.c)
        0x00706070,   # x87 float routine with its stack in registers (tools/x87local.py, ffx_x87local.c)
        0x00450DE0,   # x87 float routine with its stack in registers (tools/x87local.py, ffx_x87local.c)
        0x004CC890,   # x87 float routine with its stack in registers (tools/x87local.py, ffx_x87local.c)
        0x004F8580,   # x87 float routine with its stack in registers (tools/x87local.py, ffx_x87local.c)
        0x004F84F0,   # x87 float routine with its stack in registers (tools/x87local.py, ffx_x87local.c)
        0x00652470,   # x87 float routine with its stack in registers (tools/x87local.py, ffx_x87local.c)
        0x005CB870,   # x87 float routine with its stack in registers (tools/x87local.py, ffx_x87local.c)
        0x004F6FC0,   # x87 float routine with its stack in registers (tools/x87local.py, ffx_x87local.c)
        0x004CA360,   # x87 float routine with its stack in registers (tools/x87local.py, ffx_x87local.c)
        0x006EE270,   # x87 float routine with its stack in registers (tools/x87local.py, ffx_x87local.c)
        0x0083DE10,   # x87 float routine with its stack in registers (tools/x87local.py, ffx_x87local.c)
        0x007161F0,   # x87 float routine with its stack in registers (tools/x87local.py, ffx_x87local.c)
        0x0082DBC0,   # x87 float routine with its stack in registers (tools/x87local.py, ffx_x87local.c)
        0x0059A650,   # x87 float routine with its stack in registers (tools/x87local.py, ffx_x87local.c)
        0x00640660,   # x87 float routine with its stack in registers (tools/x87local.py, ffx_x87local.c)
    ],
    'ffx2': [
        0x0067C9D0,   # spell effect data offsets to pointers, f(dst, src) (ffx_magicfix.c)
        0x0051D0F0,   # read one save file, f(slot list index) (Continue: ffx_continue.c)
    ],
    'will': [],
}}
WRAP_MARK = '/* ffx hook wrapper */'


def wrap(cdir, vas):
    """Rename each hooked function's definition and append its wrapper (once)."""
    left = {f'sub_{va:08X}' for va in vas}
    for n in sorted(os.listdir(cdir)):
        if not left or not n.endswith('.c'):
            continue
        p = os.path.join(cdir, n)
        text = open(p, newline='').read()
        nl = '\r\n' if '\r\n' in text else '\n'
        hit = [f for f in left if f'{nl}void {f}(void) {{' in text or f'{nl}void {f}_lifted(void) {{' in text]
        if not hit:
            continue
        for f in sorted(hit):   # in order: the same output every run
            left.discard(f)
            if f'{nl}void {f}_lifted(void) {{' in text:
                continue   # already wrapped
            text = text.replace(f'{nl}void {f}(void) {{', f'{nl}void {f}_lifted(void) {{', 1)
            text += (f'{nl}{WRAP_MARK}{nl}extern void (*ffx_hook_{f[4:]})(void (*lifted)(void));{nl}'
                     f'void {f}(void) {{ if (ffx_hook_{f[4:]}) ffx_hook_{f[4:]}({f}_lifted); else {f}_lifted(); }}{nl}')
        open(p, 'w', newline='').write(text)
        print(f'wrapped {", ".join(sorted(hit))} in {n}')
    if left:
        sys.exit(f'not found to wrap: {", ".join(sorted(left))}')

# The DLLs the exes import that are lifted, at the bases they are rebased to: above the
# biggest exe (FFX.exe ends at 0x0277D000) and below 0x10000000, where win32hle's
# "anywhere" reservations (heap, stacks) start, so nothing else is ever put there.
# steam_api.dll (and Galaxy.dll under it) is not lifted: the host answers its 9 imports.
# Keep runtime/host/ffx_modules.c's table the same.
DLLS = [   # (file, base)
    ('msvcr110.dll',   0x02800000),
    ('msvcp110.dll',   0x02900000),
    ('fmodex.dll',     0x02A00000),
    ('fmod_event.dll', 0x02C00000),
    ('iggy_w32.dll',   0x02D00000),
]


def revision_data(copy, game):
    """The seeds and hooks of the copy's code revision. Addresses hold for one revision only."""
    rev = copy.revision['revision']
    path = seeds_path(rev, game)
    if rev not in HOOKS or not os.path.exists(path) and game != 'will':
        sys.exit(f'{copy.name}: its function addresses have not been worked out yet (HOOKS here, and {path}).')
    seeds = [int(l, 16) for l in open(path) if l.strip() and not l.startswith('#')] if os.path.exists(path) else []
    return sorted(set(seeds)), HOOKS[rev][game]


def seeds_path(revision, game):
    return os.path.join(HERE, 'tools', 'seeds', revision, f'{game}.txt')


def note_release(folder, copy):
    with open(os.path.join(folder, 'release.json'), 'w', newline='\n') as f:
        json.dump({'release': copy.release['id'], 'revision': copy.revision['revision']}, f)
        f.write('\n')


class KeepTimes:
    """pcrecomp rewrites every file. A file whose text came out the same gets its old time back,
    so the compile redoes only what changed."""
    def __init__(self, cdir):
        self.cdir, self.before = cdir, {}
        for n in os.listdir(cdir) if os.path.isdir(cdir) else []:
            p = os.path.join(cdir, n)
            self.before[n] = (release.sha_file(p), os.stat(p).st_mtime_ns)

    def restore(self):
        same = changed = 0
        for n in os.listdir(self.cdir):
            p = os.path.join(self.cdir, n)
            old = self.before.get(n)
            if old and release.sha_file(p) == old[0]:
                os.utime(p, ns=(old[1], old[1]))
                same += 1
            else:
                changed += 1
        if self.before:
            print(f'{changed} files changed, {same} unchanged (kept their old time)')


def find_bash():
    if os.name != 'nt':
        return shutil.which('bash') or shutil.which('sh') or '/bin/sh'
    for c in (r'C:/Program Files/Git/bin/bash.exe', r'C:/Program Files/Git/usr/bin/bash.exe', 'bash', 'sh'):
        if os.path.isabs(c) and not os.path.isfile(c):
            continue
        return c
    return 'sh'


def lift(pcrecomp, exe, gen, seeds=()):
    subprocess.run([sys.executable, '-m', 'tools', exe, '--all',
                    '--output', os.path.join(gen, 'c'),
                    '--pe-json', os.path.join(gen, 'pe.json'),
                    '--functions-json', os.path.join(gen, 'functions.json'),
                    '--stubs', os.path.join(gen, 'import_stubs.c')]
                   + [a for va in seeds for a in ('--seed', f'{va:x}')],
                   cwd=pcrecomp, check=True, stdout=subprocess.DEVNULL if not seeds else None)


def lift_dlls(pcrecomp, copy):
    rebased = os.path.join(HERE, 'build', 'rebased') if GEN == os.path.join(HERE, 'gen') else os.path.join(GEN, 'rebased')
    subprocess.run([sys.executable, os.path.join('tools', 'pe', 'rebase.py'), copy.folder, rebased]
                   + [f'{n}=0x{b:08X}' for n, b in DLLS]
                   + ['--json', os.path.join(rebased, 'layout.json')], cwd=pcrecomp, check=True)
    for n, _ in DLLS:
        gen = os.path.join(GEN, 'dll', n[:-4].lower())
        os.makedirs(gen, exist_ok=True)
        t = time.time()
        times = KeepTimes(os.path.join(gen, 'c'))
        lift(pcrecomp, os.path.join(rebased, n), gen)
        note_release(gen, copy)
        print(f'lifted {n} in {time.time() - t:.0f} s')
        times.restore()


def main():
    global GEN
    GEN = os.path.abspath(GEN)
    if WRAP_ONLY:
        # gen/<game> made before release.json was written is of the first revision
        note = os.path.join(GEN, GAME_ID, 'release.json')
        rev = json.load(open(note))['revision'] if os.path.exists(note) else '2026-09-10'
        return wrap(os.path.join(GEN, GAME_ID, 'c'), HOOKS[rev][GAME_ID])
    try:
        copy = release.choose(COPY, 'both' if GAME_ID == 'dlls' else GAME_ID, log=sys.stdout)
    except release.ReleaseError as e:
        sys.exit(str(e))
    if GAME_ID != 'dlls':
        seeds, hooks = revision_data(copy, GAME_ID)
    pcrecomp = subprocess.run([find_bash(), os.path.join(HERE, 'tools', 'pcrecomp.sh')],
                              check=True, capture_output=True, text=True).stdout.strip().splitlines()[-1]
    if GAME_ID == 'dlls':
        return lift_dlls(pcrecomp, copy)
    name = release.EXES[GAME_ID]
    gen = os.path.join(GEN, GAME_ID)
    os.makedirs(gen, exist_ok=True)
    cdir = os.path.join(gen, 'c')
    times = KeepTimes(cdir)
    t = time.time()
    lift(pcrecomp, os.path.join(copy.folder, name), gen, seeds)
    print(f'lifted {name} in {time.time() - t:.0f} s')
    if hooks:
        wrap(cdir, hooks)
    with open(os.path.join(gen, 'exe.sha256'), 'w') as f:
        f.write(copy.release['files'][name]['sha256'] + '\n')
    note_release(gen, copy)
    times.restore()


if __name__ == '__main__':
    main()
