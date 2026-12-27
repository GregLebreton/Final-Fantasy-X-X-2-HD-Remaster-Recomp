"""Find the user's own copy of the game, say which release it is, and check its files.

A code revision (tools/releases/<revision>.revision.json) is one build of the game's code: what
the lifted C and every address in this project belong to. A release (<store>-<build>.json) is a
store's packaging of a revision: its exes. Both hold hashes, sizes and addresses only.

  python tools/release.py check [copy] [--game ffx|ffx2|will|both] [--full]
      which release it is, and whether its files are complete and original. The big archives
      are checked by size, header and samples; --full hashes them whole (some minutes).
  python tools/release.py path [copy] [--game ...]
      the same check; prints only the folder (for scripts), the rest on stderr
  python tools/release.py list
      the copies found on this PC, and the releases this project knows
  python tools/release.py tables
      the list as the runtime and the app read it (build/tables; the build runs this itself)
  python tools/release.py record <revision> <store>:<build>:<folder> [<store>:<build>:<folder>...]
      for maintainers: write the revision's file and each release's from known good copies

copy: a folder, or a store's name (steam, gog); default: GAME_DIR, else the first good copy found.
"""
import glob
import hashlib
import json
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(HERE, 'tools', 'releases')

EXES = {'ffx': 'FFX.exe', 'ffx2': 'FFX-2.exe', 'will': 'FFX&X-2_Will.exe'}
ARCHIVES = {'ffx': 'data/FFX_Data.vbf', 'ffx2': 'data/FFX2_Data.vbf'}
MAGIC = {'ffx': 'magicFiles/FFX/', 'ffx2': 'magicFiles/FFX-2/'}
LIBS = ['msvcr110.dll', 'msvcp110.dll', 'fmodex.dll', 'fmod_event.dll', 'iggy_w32.dll']
GAMES = {'ffx': ['ffx'], 'ffx2': ['ffx2'], 'will': ['will'], 'both': ['ffx', 'ffx2']}

STEAM_APP, GOG_ID = '359870', '1647578165'
FIX = {
    'steam': 'In Steam: right-click the game > Properties > Installed Files > Verify integrity of game files.',
    'gog': 'In GOG Galaxy: the game > Manage installation > Verify / Repair (or run the GOG installer again).',
}
BLOCK = 65536
SAMPLES = 64


class ReleaseError(Exception):
    """The copy cannot be used; the message says why and what to do."""


# ---------------------------------------------------------------- files
def sha(data):
    return hashlib.sha256(data).hexdigest()


def sha_file(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        while b := f.read(1 << 22):
            h.update(b)
    return h.hexdigest()


def zero_blocks(data):
    return sum(1 for i in range(0, len(data), BLOCK) if not any(data[i:i + BLOCK]))


def sample_zeros(path, size):
    """How many of the evenly spread sample blocks of a big file are blank (never written)."""
    n = 0
    with open(path, 'rb') as f:
        for i in range(SAMPLES):
            f.seek((size - BLOCK) * i // (SAMPLES - 1))
            n += not any(f.read(BLOCK))
    return n


def vbf_header(path):
    """SHA-256 of an archive's header (it lists every file inside, with an MD5 each), or None."""
    with open(path, 'rb') as f:
        head = f.read(8)
        if head[:4] != b'SRYK':
            return None
        n = struct.unpack_from('<I', head, 4)[0]
        return sha(head + f.read(max(0, min(n, 1 << 28) - 8)))


def pe_info(data):
    """Timestamp and sections of a 32-bit PE, or None. Sections: (name, va, offset, size)."""
    try:
        pe = struct.unpack_from('<I', data, 60)[0]
        if data[:2] != b'MZ' or data[pe:pe + 4] != b'PE\0\0' or struct.unpack_from('<H', data, pe + 4)[0] != 0x14C:
            return None
        count, stamp = struct.unpack_from('<HI', data, pe + 6)
        opt = struct.unpack_from('<H', data, pe + 20)[0]
        base = struct.unpack_from('<I', data, pe + 52)[0]
        secs = []
        for i in range(count):
            at = pe + 24 + opt + 40 * i
            _, va, raw, off = struct.unpack_from('<IIII', data, at + 8)
            secs.append((data[at:at + 8].rstrip(b'\0').decode('latin-1'), base + va, off, raw))
        return stamp, secs
    except struct.error:
        return None


def code_sections(data, info, variants):
    """Hash of each section the lifted code depends on, with the listed differences blanked.
    .rsrc is left out: the stores' exes differ there only in the manifest."""
    out = {}
    for name, va, off, raw in info[1]:
        if name == '.rsrc':
            continue
        body = bytearray(data[off:off + raw])
        for v in variants:
            a = int(v['address'], 16) - va
            if 0 <= a and a + v['size'] <= raw:
                body[a:a + v['size']] = bytes(v['size'])
        out[name] = [f'0x{va:08X}', raw, sha(body)]
    return out


# ---------------------------------------------------------------- the lists
def load():
    """(revisions by name, releases by id)"""
    revs, rels = {}, {}
    for p in sorted(glob.glob(os.path.join(DATA, '*.json'))):
        with open(p, encoding='utf-8') as f:
            d = json.load(f)
        if p.endswith('.revision.json'):
            revs[d['revision']] = d
        else:
            rels[d['id']] = d
    return revs, rels


# ---------------------------------------------------------------- finding copies
def _reg(root, key, name):
    try:
        import winreg
        with winreg.OpenKey(getattr(winreg, root), key) as k:
            return winreg.QueryValueEx(k, name)[0]
    except (ImportError, OSError):
        return None


def find_copies():
    """[(store, folder, note)] from Steam's library list and GOG's registry entry."""
    out = []
    gog = _reg('HKEY_LOCAL_MACHINE', rf'SOFTWARE\WOW6432Node\GOG.com\Games\{GOG_ID}', 'path')
    if gog and os.path.isdir(gog):
        out.append(('gog', os.path.normpath(gog), ''))
    steam = _reg('HKEY_CURRENT_USER', r'Software\Valve\Steam', 'SteamPath')
    libs = [steam] if steam else []
    try:
        with open(os.path.join(steam or '', 'steamapps', 'libraryfolders.vdf'), encoding='utf-8') as f:
            libs += [p.replace('\\\\', '\\') for p in re.findall(r'"path"\s+"([^"]+)"', f.read())]
    except OSError:
        pass
    seen = set()
    for lib in libs:
        lib = os.path.normpath(lib)
        if os.path.normcase(lib) in seen:
            continue
        seen.add(os.path.normcase(lib))
        try:
            with open(os.path.join(lib, 'steamapps', f'appmanifest_{STEAM_APP}.acf'), encoding='utf-8') as f:
                acf = dict(re.findall(r'"(\w+)"\s+"([^"]*)"', f.read()))
        except OSError:
            continue
        note = '' if acf.get('StateFlags') == '4' else 'Steam has not finished installing or updating it'
        out.append(('steam', os.path.join(lib, 'steamapps', 'common', acf.get('installdir', '')), note))
    return out


# ---------------------------------------------------------------- checking a copy
class Copy:
    def __init__(self, folder, release, revision):
        self.folder, self.release, self.revision = folder, release, revision

    @property
    def name(self):
        return f"{self.release['store_name']} build {self.release['build']} (code revision {self.revision['revision']})"


def _same_code(data, info, exe, revs):
    """The revision whose code this exe holds, whatever its packaging, or None."""
    for r in revs.values():
        e = r['exes'].get(exe)
        if not e or info[0] != int(e['timestamp'], 16) or code_sections(data, info, e['variants']) != e['sections']:
            continue
        at = {n: (va, off) for n, va, off, _ in info[1]}
        ok = True
        for v in e['variants']:
            va, off = at[v['section']]
            a = off + int(v['address'], 16) - va
            ok &= sha(data[a:a + v['size']]) in v['known'].values()
        if ok:
            return r
    return None


def _exe(folder, exe, revs, rels):
    """(release, problem) for one exe"""
    path = os.path.join(folder, exe)
    if not os.path.isfile(path):
        return None, ('missing', exe, '')
    with open(path, 'rb') as f:
        data = f.read()
    h = sha(data)
    for r in rels.values():
        if r['files'].get(exe, {}).get('sha256') == h:
            return r, None
    sizes = [r['files'][exe] for r in rels.values() if exe in r['files']]
    if not data or any(len(data) == s['size'] and zero_blocks(data) > s['zero_blocks'] for s in sizes):
        return None, ('incomplete', exe, 'parts of it are blank')
    info = pe_info(data)
    if not info:
        return None, ('modified', exe, 'it is not a 32-bit Windows program')
    if len(data) < max(off + raw for _, _, off, raw in info[1]):
        return None, ('incomplete', exe, 'it is cut short')
    if _same_code(data, info, exe, revs):
        return None, ('repackaged', exe, h)
    if any(int(r['exes'][exe]['timestamp'], 16) == info[0] for r in revs.values() if exe in r['exes']):
        return None, ('modified', exe, f'sha256 {h}')
    return None, ('unsupported', exe, f'timestamp 0x{info[0]:08X}, sha256 {h}')


def _shared(folder, name, want, full):
    path = os.path.join(folder, name)
    if not os.path.isfile(path):
        return 'missing', name, ''
    size = os.path.getsize(path)
    if 'header' in want:
        if size != want['size']:
            return ('incomplete' if size < want['size'] else 'modified'), name, f'{size:,} bytes, not {want["size"]:,}'
        if sample_zeros(path, size) > want['zero_samples']:
            return 'incomplete', name, 'parts of it are blank'
        if vbf_header(path) != want['header']:
            return 'modified', name, 'its list of files is not the original'
        if full and (h := sha_file(path)) != want['sha256']:
            return 'modified', name, f'sha256 {h}'
        return None
    with open(path, 'rb') as f:
        data = f.read()
    if sha(data) == want['sha256']:
        return None
    if not any(data) or (size == want['size'] and zero_blocks(data) > want.get('zero_blocks', 0)):
        return 'incomplete', name, 'it is blank' if not any(data) else 'parts of it are blank'
    return 'modified', name, f'sha256 {sha(data)}'


def wanted(revision, games):
    """The shared files these games need."""
    for name, want in revision['files'].items():
        if name in LIBS or any(name == ARCHIVES.get(g) or name.startswith(MAGIC.get(g, '\0')) for g in games):
            yield name, want


TEXT = {
    'missing': 'Missing',
    'incomplete': 'Incomplete (still downloading, or the download was interrupted)',
    'modified': 'Changed from the original',
    'repackaged': 'Same game code, in an exe this project has not seen',
    'unsupported': 'A different version of the game',
}


def explain(folder, problems, store, note, rels):
    lines = [f'This copy cannot be used: {folder}']
    if note:
        lines.append(f'  Note: {note}.')
    for kind, title in TEXT.items():
        hit = [(n, d) for k, n, d in problems if k == kind]
        if not hit:
            continue
        lines.append(f'  {title}: {len(hit)} file{"s" if len(hit) > 1 else ""}')
        lines += [f'    {n}' + (f'  ({d})' if d else '') for n, d in hit[:8]]
        if len(hit) > 8:
            lines.append(f'    and {len(hit) - 8} more')
    kinds = {k for k, _, _ in problems}
    if kinds & {'missing', 'incomplete', 'modified'}:
        lines += ['To fix it:'] + [f'  {FIX[s]}' for s in ([store] if store in FIX else FIX)]
        if 'modified' in kinds:
            lines.append('  Mods that replace these files have to be removed first.')
    if kinds & {'repackaged', 'unsupported'}:
        lines.append('Versions this project supports: ' + ', '.join(f"{r['store_name']} build {r['build']}" for r in rels.values()))
    if 'repackaged' in kinds:
        lines.append('Only its packaging is new: python tools/release.py record can add it.')
    return '\n'.join(lines)


def check(folder, game='both', full=False, store=None, note='', archives=True):
    """The Copy in `folder`, or ReleaseError saying everything that is wrong with it."""
    revs, rels = load()
    if not rels:
        raise ReleaseError(f'no releases listed in {DATA}')
    if not os.path.isdir(folder):
        raise ReleaseError(f'There is no folder {folder}')
    games = GAMES[game]
    if all(not os.path.isfile(os.path.join(folder, EXES[g])) for g in EXES):
        raise ReleaseError(f'The game is not in {folder}\n  It should hold {", ".join(EXES[g] for g in games)} and the data folder.'
                           + (f'\n  Note: {note}.' if note else ''))
    found, problems = {}, []
    for g in games:
        rel, bad = _exe(folder, EXES[g], revs, rels)
        if bad:
            problems.append(bad)
        else:
            found[EXES[g]] = rel
    if len({r['id'] for r in found.values()}) > 1:
        raise ReleaseError(f'Files from different releases are mixed in {folder}\n'
                           + '\n'.join(f"  {e}: {r['store_name']} build {r['build']}" for e, r in found.items())
                           + '\nUse one untouched copy.')
    rel = next(iter(found.values()), None)
    # an exe that is not usable still names the revision to check the other files by, except
    # another version's, whose files are expected to differ
    rev = revs[rel['revision']] if rel else None
    if rev is None and len(revs) == 1 and all(k != 'unsupported' for k, _, _ in problems):
        rev = next(iter(revs.values()))
    if rev:
        problems += [p for n, w in wanted(rev, games) if (archives or 'header' not in w) and (p := _shared(folder, n, w, full))]
    if problems:
        raise ReleaseError(explain(folder, problems, rel['store'] if rel else store, note, rels))
    return Copy(folder, rel, rev)


def choose(copy=None, game='both', full=False, log=sys.stderr):
    """The copy to use: a folder, a store's name, GAME_DIR, or the first good one on this PC."""
    copy = copy or os.environ.get('GAME_DIR')
    stores = {r['store'] for r in load()[1].values()}
    if copy and copy.lower() not in stores:
        c = check(copy, game, full)
        print(f'Using {c.name}\n  {c.folder}', file=log)
        return c
    found = [f for f in find_copies() if not copy or f[0] == copy.lower()]
    if not found:
        raise ReleaseError(f'No {copy or "Steam or GOG"} copy of FINAL FANTASY X/X-2 HD Remaster was found on this PC.\n'
                           '  Install it, or give its folder.')
    errors = []
    for store, folder, note in found:
        try:
            c = check(folder, game, full, store, note)
        except ReleaseError as e:
            errors.append(str(e))
            continue
        for e in errors:
            print(e + '\n', file=log)
        print(f'Using {c.name}\n  {c.folder}', file=log)
        return c
    raise ReleaseError('\n\n'.join(errors))


# ---------------------------------------------------------------- recording releases
def _runs(copies):
    """Spans where equally long byte strings differ (gaps under 16 bytes joined)."""
    first, out = copies[0], []
    for at in range(0, len(first), 4096):
        if all(c[at:at + 4096] == first[at:at + 4096] for c in copies[1:]):
            continue
        for i in range(at, min(at + 4096, len(first))):
            if any(c[i] != first[i] for c in copies[1:]):
                if out and i - out[-1][1] < 16:
                    out[-1][1] = i + 1
                else:
                    out.append([i, i + 1])
    return out


def record(revision, specs):
    """Write the revision's file and each release's, from copies known to be original."""
    copies = []
    for s in specs:
        store, build, folder = s.split(':', 2)
        copies.append((store.lower(), build, folder))
    ids = [f'{s}-{b}' for s, b, _ in copies]
    exes, files = {}, {i: {} for i in ids}
    for exe in EXES.values():
        data = [open(os.path.join(f, exe), 'rb').read() for _, _, f in copies]
        info = [pe_info(d) for d in data]
        if any(i is None for i in info):
            raise ReleaseError(f'{exe}: not a 32-bit Windows program')
        if any(i[0] != info[0][0] for i in info):
            raise ReleaseError(f'{exe}: the copies have different timestamps, so they are different revisions')
        code = [[s for s in i[1] if s[0] != '.rsrc'] for i in info]
        if any([(n, va, raw) for n, va, _, raw in c] != [(n, va, raw) for n, va, _, raw in code[0]] for c in code):
            raise ReleaseError(f'{exe}: the copies have different section layouts, so they are different revisions')
        variants = []
        for k, (name, va, _, raw) in enumerate(code[0]):
            body = [d[c[k][2]:c[k][2] + raw] for d, c in zip(data, code)]
            for a, b in _runs(body):
                variants.append({'section': name, 'address': f'0x{va + a:08X}', 'size': b - a,
                                 'known': {i: sha(x[a:b]) for i, x in zip(ids, body)}})
        if sum(v['size'] for v in variants) > 4096:
            raise ReleaseError(f'{exe}: the copies differ in {sum(v["size"] for v in variants)} bytes of code or data: '
                               'record them as different revisions')
        exes[exe] = {'timestamp': f'0x{info[0][0]:08X}', 'variants': variants,
                     'sections': code_sections(data[0], info[0], variants)}
        for i, d in zip(ids, data):
            files[i][exe] = {'size': len(d), 'sha256': sha(d), 'zero_blocks': zero_blocks(d)}
    shared = {}
    for n, (_, _, folder) in enumerate(copies):
        names = LIBS + list(ARCHIVES.values())
        for m in MAGIC.values():
            names += [m + f for f in sorted(os.listdir(os.path.join(folder, m))) if f.lower().endswith('.dll')]
        got = {}
        for name in names:
            path = os.path.join(folder, name)
            if name in ARCHIVES.values():
                size = os.path.getsize(path)
                print(f'hashing {path}', flush=True)
                got[name] = {'size': size, 'sha256': sha_file(path), 'header': vbf_header(path), 'zero_samples': sample_zeros(path, size)}
                continue
            with open(path, 'rb') as f:
                d = f.read()
            got[name] = {'size': len(d), 'sha256': sha(d)}
            if z := zero_blocks(d):
                got[name]['zero_blocks'] = z
        if n and got != shared:
            diff = sorted(k for k in set(got) | set(shared) if got.get(k) != shared.get(k))
            raise ReleaseError(f'{ids[n]} and {ids[0]} differ in {len(diff)} shared files, e.g. {", ".join(diff[:5])}')
        shared = got
    old = {}
    path = os.path.join(DATA, f'{revision}.revision.json')
    if os.path.exists(path):
        with open(path, encoding='utf-8') as f:
            old = json.load(f)
    if old and any(old['exes'][e]['timestamp'] != exes[e]['timestamp'] for e in exes):
        raise ReleaseError(f'{revision} is already the name of a different revision')
    gone = {i for e in old.get('exes', {}).values() for v in e['variants'] for i in v['known']} - set(ids)
    if gone:
        raise ReleaseError(f'{revision} also has {", ".join(sorted(gone))}: give those copies too')
    os.makedirs(DATA, exist_ok=True)
    out = [(path, {'revision': revision, 'exes': exes, 'files': shared})]
    for i, (store, build, _) in zip(ids, copies):
        out.append((os.path.join(DATA, f'{i}.json'), {
            'id': i, 'store': store, 'store_name': {'gog': 'GOG', 'steam': 'Steam'}.get(store, store), 'build': build,
            'revision': revision, 'files': files[i]}))
    for p, d in out:
        with open(p, 'w', encoding='utf-8', newline='\n') as f:
            json.dump(d, f, indent=1)
            f.write('\n')
        print(f'wrote {p}')


TABLES = os.path.join(HERE, 'build', 'tables')
FIRST = '2026-09-10'       # gen/ made before lift.py wrote release.json is of this one


def built_revision():
    """The code revision gen/ was converted from (lift.py notes it); both games must agree."""
    found = set()
    for p in glob.glob(os.path.join(HERE, 'gen', '*', 'c')):
        note = os.path.join(os.path.dirname(p), 'release.json')
        if os.path.exists(note):
            with open(note, encoding='utf-8') as f:
                found.add(json.load(f)['revision'])
        else:
            found.add(FIRST)
    if len(found) > 1:
        raise ReleaseError(f'gen/ holds code of different revisions ({", ".join(sorted(found))}): convert both games from one copy')
    rev = found.pop() if found else FIRST
    if not os.path.isfile(os.path.join(HERE, 'runtime', 'host', 'addr', f'{rev}.h')):
        raise ReleaseError(f'runtime/host/addr/{rev}.h is missing: the addresses of code revision {rev} have not been worked out')
    return rev


def tables():
    """ffx_releases.h for the runtime and assets/releases.txt for the app; the compiler's flags."""
    built, (revs, rels) = built_revision(), load()
    h = ['/* generated by tools/release.py from tools/releases: hashes only */', 'static const ffx_release k_releases[] = {']
    t = [f'built\t{built}']
    for r in rels.values():
        t.append('\t'.join(['release', r['id'], r['store_name'], r['build'], r['revision']]))
        for exe, w in r['files'].items():
            h.append(f'    {{ "{exe}", "{r["revision"]}", "{r["store_name"]} build {r["build"]}", "{w["sha256"]}" }},')
            t.append('\t'.join(['exe', r['id'], exe, str(w['size']), w['sha256'], str(w['zero_blocks'])]))
    h.append('};')
    for rev in revs.values():
        for n, w in rev['files'].items():
            blank = w.get('zero_samples', w.get('zero_blocks', 0))
            t.append('\t'.join(['file', rev['revision'], n, str(w['size']), w['sha256'], str(blank), w.get('header', '')]))
    os.makedirs(os.path.join(TABLES, 'assets'), exist_ok=True)
    for path, lines in ((os.path.join(TABLES, 'ffx_releases.h'), h), (os.path.join(TABLES, 'assets', 'releases.txt'), t)):
        text = '\n'.join(lines) + '\n'
        old = open(path, encoding='utf-8', newline='').read() if os.path.exists(path) else None
        if old != text:                      # untouched when the same: nothing to compile again
            with open(path, 'w', encoding='utf-8', newline='') as f:
                f.write(text)
    return ['-I', TABLES, f'-DFFX_ADDR_HEADER="addr/{built}.h"']


def main():
    args = sys.argv[1:]
    cmd = args.pop(0) if args and args[0] in ('check', 'path', 'list', 'record', 'tables') else 'check'
    full = '--full' in args
    args = [a for a in args if a != '--full']
    game = 'both'
    if '--game' in args:
        i = args.index('--game')
        game = (args[i + 1:i + 2] or [''])[0]
        del args[i:i + 2]
        if game not in GAMES:
            sys.exit(f'--game takes one of {", ".join(GAMES)}')
    if (cmd == 'record') != (len(args) > 1) or any(a.startswith('-') for a in args):
        sys.exit(__doc__)
    try:
        if cmd == 'record':
            record(args[0], args[1:])
        elif cmd == 'tables':
            tables()
            print(f'{TABLES}: code revision {built_revision()}')
        elif cmd == 'list':
            for store, folder, note in find_copies():
                print(f'found  {store}: {folder}' + (f' ({note})' if note else ''))
            for r in load()[1].values():
                print(f"known  {r['store_name']} build {r['build']}, code revision {r['revision']}")
        elif cmd == 'path':
            print(choose(args[0] if args else None, game, full).folder)
        else:
            choose(args[0] if args else None, game, full, sys.stdout)
            print('All files are original.' if full else
                  'Its files are original (the big archives checked by size, header and samples; --full reads them whole).')
    except ReleaseError as e:
        sys.exit(str(e))


if __name__ == '__main__':
    main()
