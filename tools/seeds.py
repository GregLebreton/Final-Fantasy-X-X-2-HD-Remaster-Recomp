"""Collect function addresses the lift missed into tools/seeds/<code revision>/<game>.txt (read
by tools/lift.py).

Two sources:
  python tools/seeds.py <game> --initterm <first VA> <end VA>
      every entry of a table of function pointers in the exe (the C runtime's
      initializer tables, which _initterm walks: pcrecomp's scan does not follow them)
  python tools/seeds.py <game> <run log> ...
      every "ICALL: unresolved VA" in a host run's log that lies in the exe's code

The file holds addresses only (one hex VA a line, sorted): facts about that build of the exe, no
game content, so it is committed. Re-lift afterwards: python tools/lift.py <game>.
The copy used: GAME_DIR (a folder, steam or gog), else the one found on this PC (tools/release.py).
"""
import os
import re
import struct
import sys

import release

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXE = release.EXES


def main():
    game, args = sys.argv[1], sys.argv[2:]
    import pefile
    try:
        copy = release.choose(None, game)
    except release.ReleaseError as e:
        sys.exit(str(e))
    pe = pefile.PE(os.path.join(copy.folder, EXE[game]))
    base = pe.OPTIONAL_HEADER.ImageBase
    text = [s for s in pe.sections if s.Name.startswith(b'.text')][0]
    lo, hi = base + text.VirtualAddress, base + text.VirtualAddress + text.Misc_VirtualSize
    path = os.path.join(HERE, 'tools', 'seeds', copy.revision['revision'], f'{game}.txt')
    os.makedirs(os.path.dirname(path), exist_ok=True)
    seeds = set()
    if os.path.exists(path):
        seeds = {int(l, 16) for l in open(path) if l.strip() and not l.startswith('#')}
    before = len(seeds)
    if args[:1] == ['--initterm']:
        a, b = int(args[1], 16), int(args[2], 16)
        data = pe.get_data(a - base, b - a)
        seeds |= {v for (v,) in struct.iter_unpack('<I', data) if lo <= v < hi}
    else:
        for log in args:
            for m in re.finditer(r'unresolved VA 0x([0-9A-Fa-f]{8})', open(log, errors='replace').read()):
                v = int(m.group(1), 16)
                if lo <= v < hi:
                    seeds.add(v)
    with open(path, 'w') as f:
        f.write(f'# {EXE[game]}: functions the scan misses (tools/seeds.py)\n')
        f.writelines(f'{v:08X}\n' for v in sorted(seeds))
    print(f'{path}: {len(seeds)} seeds ({len(seeds) - before} new)')


if __name__ == '__main__':
    main()
