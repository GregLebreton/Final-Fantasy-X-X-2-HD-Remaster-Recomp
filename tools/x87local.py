"""x87local.py <game>: copies of chosen lifted float routines, built with the x87 stack in locals.

pcrecomp's RECOMP_X87_LOCAL keeps the values a function pushes on the x87 stack in C locals, which
the compiler holds in host registers; without it each push, pop and arithmetic step is a store to
the global x87 ring, which any guest memory write may alias, so the compiler reloads everything
after every store. Built that way game-wide it crashed once in a Thor battle (2026-12-13), so the
game runs without it. These copies take it back for the routines where the game spends its time.
RECOMP_X87_LOCAL hands a function's values back to the ring at every call and return, so a copy
can call the game's other functions as they are.

For each routine in LIST this writes gen/<game>/x87local.inc (game-derived: never commit it):
  - x87l_<va>: the routine, compiled by runtime/host/ffx_x87local.c with RECOMP_X87_LOCAL; its
    calls go to the game's functions as usual. This is what runs.
  - x87v_<va>, and a copy of every function it calls, directly or not: the same code with each
    guest memory access logged, for FFX_X87LOCAL=verify, which runs the logged copy, notes every
    byte it touched and what it held, puts them back, runs the game's own code, and compares.
A routine is refused when its calls reach anything that cannot be run twice and undone: a call
through a pointer, an import other than the pure ones in PURE, or a bulk copy (rep movs/stos,
SSE) whose accesses the log would not see whole.

Each must also be in tools/lift.py's HOOKS (the wrapper that lets the host step in front).
Rerun after lift.py --wrap-only, before the native build.
"""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN = os.path.abspath(os.environ.get('GEN_DIR') or os.path.join(HERE, 'gen'))

# addresses of this code revision (tools/release.py); lift.py notes which one gen/<game> is of
REVISION = '2026-09-10'
LIST = {
    'ffx': [
        # leaf routines
        0x006ED5C0,   # 4x4 matrix times matrix (worker threads: skinning)
        0x006ED5D0,   # four floats times four floats
        0x00705850,   # vector routines on the worker threads
        0x007058F0,
        0x00705ED0,
        0x00705FA0,
        0x00706070,
        0x00450DE0,   # builds a 4x4 matrix from four vectors (main thread)
        0x004CC890,   # main thread float routine
        0x004F8580,   # clamp of a vector (main thread)
        0x004F84F0,
        0x00652470,
        0x005CB870,   # blend of two vertex arrays (render thread)
        # routines that call others
        0x004F6FC0,   # main thread: calls the matrix routines
        0x004CA360,
        0x006EE270,   # worker threads
        0x0083DE10,
        0x007161F0,
        0x0082DBC0,
        0x0059A650,   # render thread
        0x00640660,   # battle
    ],
}

# imports a copy may call: they write nothing but their own stack frame
PURE = {'_isnan', '_finite', 'strstr', 'sqrt', 'fabs', 'floor', 'ceil', 'atan2', 'sin', 'cos', 'tan',
        'asin', 'acos', 'atan', 'pow', 'exp', 'log', 'fmod',
        'IsDebuggerPresent'}   # only on __report_gsfailure's path: a smashed stack, which never returns
BULK = re.compile(r'MEMSET\d*\(|MEMCPY\d*\(|recomp_rep_|xmm_ld\(|xmm_st\(')
CALLEE = re.compile(r'\bsub_([0-9A-F]{8})\b')
ICALL = re.compile(r'RECOMP_ICALL\w*\(([^;]*?)\); /\* (0x[0-9A-F]+): ([^*]*?) \*/')


class Bodies:
    """The lifted functions' bodies, found on demand: an index of where each one starts (plain
    string searches: gen/ffx/c is some 700 MB), then the text up to its closing brace."""
    def __init__(self, cdir):
        self.texts, self.at = {}, {}
        for n in sorted(os.listdir(cdir)):
            if not n.endswith('.c'):
                continue
            text = open(os.path.join(cdir, n), encoding='latin-1', newline='').read()
            self.texts[n] = text
            i = text.find('\nvoid sub_')
            while i >= 0:
                name = text[i + 6:i + 18]
                wrapped = text.startswith('_lifted(void) {', i + 18)
                if wrapped or (text.startswith('(void) {', i + 18) and name not in self.at):   # (not a hook's wrapper)
                    self.at[name] = (n, i + 1, wrapped)
                i = text.find('\nvoid sub_', i + 1)

    def __contains__(self, name):
        return name in self.at

    def __getitem__(self, name):
        n, i, wrapped = self.at[name]
        text = self.texts[n]
        j = text.find('\n}', i)              # the first line that is a lone brace: indented ones are inner
        k = text.find('\n', j + 2)
        return text[i:k + 1], wrapped


def tree(root, bodies, iat):
    """Every function root reaches by direct calls, or (None, why)."""
    seen, todo = [], [root]
    while todo:
        f = todo.pop()
        if f in seen:
            continue
        if f not in bodies:
            return None, f'{f} has no lifted body'
        body = bodies[f][0]
        if BULK.search(body):
            return None, f'{f} has a bulk copy (rep movs/stos or SSE)'
        for arg, pc, asm in ICALL.findall(body):
            m = re.fullmatch(r'MEM32\((0x[0-9A-F]+)\)', arg.strip())
            name = iat.get('0x%08X' % int(m.group(1), 16), {}).get('name') if m else None
            if name not in PURE:
                return None, f'{f} calls "{asm.strip()}" at {pc}' + (f' ({name})' if name else '')
        seen.append(f)
        for c in CALLEE.findall(body.split('{', 1)[1]):
            if f'sub_{c}' != f:
                todo.append(f'sub_{c}')
    return seen, None


def main():
    game = sys.argv[1] if len(sys.argv) > 1 else 'ffx'
    note = os.path.join(GEN, game, 'release.json')
    if os.path.exists(note) and json.load(open(note))['revision'] != REVISION:
        sys.exit(f'{note}: LIST here holds the addresses of revision {REVISION} only')
    cdir = os.path.join(GEN, game, 'c')
    bodies = Bodies(cdir)
    iat = json.load(open(os.path.join(GEN, game, 'pe.json'))).get('iat_map', {})
    roots, verify, refused, externs, unset = [], [], [], set(), []
    for va in LIST.get(game, []):
        name = f'sub_{va:08X}'
        if name not in bodies:
            refused.append(f'{name}: not found')
            continue
        if not bodies[name][1]:
            refused.append(f'{name}: not in lift.py HOOKS (run lift.py {game} --wrap-only)')
            continue
        fns, why = tree(name, bodies, iat)
        if fns is None:
            refused.append(f'{name}: {why}')
            unset.append(va)              # wrapped all the same: its hook stays unset, the game's code runs
            continue
        roots.append((va, len(fns)))
        for f in fns:
            if f not in verify:
                verify.append(f)
        externs.update(f'sub_{c}' for c in CALLEE.findall(bodies[name][0].split('{', 1)[1]) if f'sub_{c}' != name)
    vset = set(verify)

    def renamed(f, prefix, calls_to_copies):
        text, wrapped = bodies[f]
        head = f'void {f}_lifted(void) {{' if wrapped else f'void {f}(void) {{'
        text = text.replace(head, f'static void {prefix}{f[4:]}(void) {{', 1)
        if calls_to_copies:
            first, rest = text.split('{', 1)
            rest = CALLEE.sub(lambda m: f'x87v_{m.group(1)}' if f'sub_{m.group(1)}' in vset else m.group(0), rest)
            text = first + '{' + rest
        return text

    out = os.path.join(GEN, game, 'x87local.inc')
    with open(out, 'w', newline='\n') as f:
        f.write(f'/* Generated by tools/x87local.py from gen/{game}/c: game-derived, never commit. */\n\n')
        # weak: the runtime's objects are linked into FFX-2's library too, which has none of these
        # (the copies are only installed once FFX.exe is found)
        for e in sorted(externs):
            f.write(f'void {e}(void) __attribute__((weak));\n')
        f.write('\n/* what runs: the routines, calling the game\'s functions as usual */\n')
        for va, _ in roots:
            f.write(renamed(f'sub_{va:08X}', 'x87l_', False) + '\n')
        f.write('\n/* FFX_X87LOCAL=verify: the routines and all they call, every guest access logged */\n')
        f.write('#pragma push_macro("ADDR")\n#undef ADDR\n#define ADDR(va) x87v_touch((uint32_t)(va))\n')
        for v in verify:
            f.write(f'static void x87v_{v[4:]}(void);\n')
        for v in verify:
            f.write(renamed(v, 'x87v_', True) + '\n')
        f.write('#pragma pop_macro("ADDR")\n\n')
        for va in [va for va, _ in roots] + unset:
            f.write(f'void (*ffx_hook_{va:08X})(void (*lifted)(void));\n')
        f.write('static x87l_fn x87l_fns[] = {\n')
        for va, _ in roots:
            f.write(f'    {{0x{va:08X}u, x87l_{va:08X}, x87v_{va:08X}, &ffx_hook_{va:08X}}},\n')
        f.write('};\n')
        for i, (va, _) in enumerate(roots):
            f.write(f'static void x87l_hook_{va:08X}(void (*lifted)(void)) {{ x87l_call(&x87l_fns[{i}], lifted); }}\n')
        f.write('static void (*const x87l_hooks[])(void (*)(void)) = {' + ', '.join(f'x87l_hook_{va:08X}' for va, _ in roots) + '};\n')
    for va, n in roots:
        print(f'sub_{va:08X}: {"a leaf" if n == 1 else f"with {n - 1} functions it calls"}')
    print(f'{len(verify)} functions copied for verify')
    for r in refused:
        print('refused', r)
    # the runtime file that includes it is rebuilt only when newer than its object
    os.utime(os.path.join(HERE, 'runtime', 'host', 'ffx_x87local.c'))


if __name__ == '__main__':
    main()
