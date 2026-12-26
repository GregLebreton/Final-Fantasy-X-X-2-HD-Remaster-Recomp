"""share_across.py <gen folder> <out folder> <hot.json> <module glob>...: stage 2 of the fast builder.
Functions that are the same but for where they and what they use lie, in one module or in several
(the 581 spell DLLs are mostly copies of each other), are compiled once. Run after share_fast.py.

A function becomes a template: labels and jump table cases count from its own address, and every
address in its own module (code or data, also negated) and every function it names becomes a
parameter. Functions with one and the same template text enter one body. A parameter that lies
equally far from the function in all of them is written as that distance; the others are read from
the function's own table. So a constant that only looks like an address does no harm: it is
still passed on unchanged. Hot functions are left alone. tools/share_across_check.py proves it.

Out: tpl_NN.c (the bodies), rest_NN.c (the entries, and what was not shared), dispatch.c (the
modules' tables, under the names the build gives them), recomp_funcs.h (empty).
"""
import collections
import glob
import hashlib
import json
import os
import re
import sys
from multiprocessing import Pool

SPLIT = int(os.environ.get('COMPACT_SPLIT', 4 << 20))
LEAST = int(os.environ.get('SHARE_LEAST', 300))         # characters of a body worth an entry and a table
FN = re.compile(r'^(static )?void (\w+)\(void\) \{', re.M)
COMMENT = re.compile(r'/\*.*?\*/')
TOK = re.compile(r'\bcase 0x([0-9A-F]{8})u|\bL_([0-9A-F]{8})\b|\bsub_([0-9A-F]{8})((?:_lifted)?)\b|(-?)\b0x([0-9A-F]{8})(u?)(?![0-9A-Fa-f])')
HOOK = re.compile(r'\bffx_hook_[0-9A-F]{8}\b')
STUB = re.compile(r'__attribute__\(\(musttail\)\) return (share_\w+)\(\); \}')
TOP = '#define RECOMP_GENERATED_CODE\n#include "recomp_types.h"\n#include <math.h>\n#include <string.h>\n'
PASS = '''typedef struct { uint32_t at, base; const void *t; } share_pass_t;
extern __attribute__((visibility("hidden"))) share_pass_t g_share;   /* one guest thread runs at a time */
'''


def template(text, name, lo, hi):
    """(template text, parameters); a parameter is (kind, value)."""
    base = int(name[-8:], 16)
    ids = {}

    def par(kind, v):
        return f'@{kind}{ids.setdefault((kind, v), len(ids))}@'

    def one(m):
        if m[1]:
            return f'case 0x{(int(m[1], 16) - base) & 0xFFFFFFFF:X}u'
        if m[2]:
            return f'L_{(int(m[2], 16) - base) & 0xFFFFFFFF:X}'
        if m[3]:
            return par('f', m[3] + m[4])
        v = int(m[6], 16)
        w = -v & 0xFFFFFFFF if m[5] else v
        if not lo <= w < hi:
            return m[0]
        # the literal's own type: `0x...` that fits an int is one, and so is its negative
        if m[5] and (m[7] or v >= 1 << 31):
            return m[0]
        return par('u' if m[7] or v >= 1 << 31 else 'i', w)
    body = text[text.index('{') + 1:]
    body = COMMENT.sub('', body).replace(name + '_at', '@at@').replace(f'RECOMP_ENTER(0x{name[-8:]}u)', 'RECOMP_ENTER(@at@)')
    body = body.replace('switch (@at@)', 'switch (@at@ - @base@)').replace('switch (_jt)', 'switch (_jt - @base@)')
    body = '\n'.join(l.rstrip() for l in body.split('\n') if l.strip())
    return TOK.sub(one, body), list(ids)


def functions(folder):
    """The module's pieces: [name, text, [entries]] with entries only for a shared body."""
    for p in sorted(glob.glob(os.path.join(folder, 'c', 'recomp_[0-9]*.c'))):
        s = open(p, encoding='latin-1').read()
        ms = list(FN.finditer(s))
        cur = None
        for m, e in zip(ms, [m.start() for m in ms[1:]] + [len(s)]):
            nl = s.index('\n', m.start())
            stub = STUB.search(s, m.start(), nl)
            if stub:
                assert cur and cur[0] == stub[1]
                cur[2].append(m[2])
                continue
            if cur:
                yield cur
            if s[nl - 1] == '}':                        # a hooked function's one line
                yield [m[2], s[m.start():nl + 1], []]
                cur = None
                continue
            cur = [m[2], s[m.start():s.index('\n}\n', m.start()) + 3], []]
        if cur:
            yield cur


def scan(a):
    folder, hot = a
    fns = list(functions(folder))
    own = [int(f[0][4:12], 16) for f in fns if f[0].startswith('sub_')] + [int(n[4:12], 16) for f in fns for n in f[2]]
    lo = min(own) & 0xFFFF0000
    hi = max(own) + 0x400000
    out = []
    for name, text, entries in fns:
        t = par = None
        if '\n    ' in text and name not in hot and name[-8:] not in hot and not name.endswith('_lifted'):
            t, par = template(text, name, lo, hi)
            if len(t) < LEAST:
                t = None
        out.append((name, entries, hashlib.sha256(t.encode('latin-1')).digest() if t else None, t, par, text))
    return os.path.basename(folder.rstrip('/')), out


def fill(t, n, insts):      # n: the group's name and a number
    """The template as C, and which parameters each instance's table holds."""
    pars = insts[0][2]
    tab_f, tab_k, say = [], [], {}
    for i, (kind, _) in enumerate(pars):
        vals = [x[2][i][1] for x in insts]
        if kind == 'f':
            if len(set(vals)) == 1:
                say[i] = 'sub_' + vals[0]
            else:
                say[i] = f'_f[{len(tab_f)}]'
                tab_f.append(i)
            continue
        far = {(v - x[1]) & 0xFFFFFFFF for v, x in zip(vals, insts)}
        if len(far) == 1:
            e = f'(_base + 0x{far.pop():X}u)'
        else:
            e = f'_k[{len(tab_k)}]'
            tab_k.append(i)
        say[i] = e if kind == 'u' else f'(int32_t){e}'
    s = re.sub(r'@[fui](\d+)@', lambda m: say[int(m[1])], t).replace('@at@', '_at').replace('@base@', '_base')
    head = f'void share_t{n}(void) {{\n    const uint32_t _at = g_share.at, _base = g_share.base;\n'
    if tab_f:
        head += '    const recomp_func_t *const _f = (const recomp_func_t *)g_share.t;\n'
    if tab_k:
        head += f'    const uint32_t *const _k = (const uint32_t *)((const recomp_func_t *)g_share.t + {len(tab_f)});\n'
    named = ''.join(f'void {v}(void);\n' for v in sorted({v for v in say.values() if v.startswith('sub_')}))
    return named + head + s + '\n', tab_f, tab_k


def entry(n, name, base, entries, pars, tab_f, tab_k):
    out, t = '', '0'
    if tab_f or tab_k:
        t = f'&t_{name}'
        f = f'recomp_func_t f[{len(tab_f)}]; ' if tab_f else ''
        k = f'uint32_t k[{len(tab_k)}]; ' if tab_k else ''
        vals = (['{' + ', '.join('sub_' + pars[i][1] for i in tab_f) + '}'] if tab_f else []) \
            + (['{' + ', '.join(f'0x{pars[i][1]:08X}u' for i in tab_k) + '}'] if tab_k else [])
        out = f'static const struct {{ {f}{k}}} t_{name} __attribute__((aligned(8))) = {{ {", ".join(vals)} }};\n'
    for e in entries or [name]:
        out += (f'void {e}(void) {{ g_share = (share_pass_t){{ 0x{e[4:12]}u, 0x{base:08X}u, {t} }}; '
                f'__attribute__((musttail)) return share_t{n}(); }}\n')
    return out


def write(path, i, top, parts):
    with open(f'{path}_{i:02d}.c', 'w', encoding='latin-1', newline='\n') as f:
        f.write(top)
        f.writelines(parts)


def chunks(parts):
    cur, size = [], 0
    for p in parts:
        if size and size + len(p) > SPLIT:
            yield cur
            cur, size = [], 0
        cur.append(p)
        size += len(p)
    if cur:
        yield cur


def main(gen, out, hot, globs, jobs=4):
    os.makedirs(out, exist_ok=True)
    mods = sorted(d.replace('\\', '/') for g in globs for d in glob.glob(os.path.join(gen, g)) if os.path.isdir(os.path.join(d, 'c')))
    shapes, texts, order = {}, {}, []
    with Pool(jobs) as pool:
        for mod, fns in pool.imap(scan, [(m, hot) for m in mods], 2):
            for name, entries, h, t, pars, text in fns:
                if h:
                    # one text a shape; the originals only until a second instance is seen
                    if h in shapes:
                        text = None
                    else:
                        shapes[h] = [t, []]
                    shapes[h][1].append((name, int(name[-8:], 16), pars, entries))
                order.append((name, entries, h, text))
    many = [h for h, (t, xs) in shapes.items() if len(xs) > 1]
    bodies, tabs = [], {}
    for i, h in enumerate(many):
        n = f'_{os.path.basename(out.rstrip("/"))}_{i}'
        t, xs = shapes[h]
        c, tf, tk = fill(t, n, xs)
        bodies.append(c)
        tabs.update({x[0]: entry(n, x[0], x[1], x[3], x[2], tf, tk) for x in xs})
    rest = []
    for name, entries, h, text in order:
        if name in tabs:
            rest.append(tabs[name])
            continue
        if entries:
            text = f'static uint32_t {name}_at;\n{text}' + ''.join(
                f'void {e}(void) {{ {name}_at = 0x{e[4:12]}u; __attribute__((musttail)) return {name}(); }}\n' for e in entries)
        rest.append(text)
    for old in glob.glob(os.path.join(out, '*.c')):
        os.remove(old)
    for i, c in enumerate(chunks(bodies)):
        write(os.path.join(out, 'tpl'), i, TOP + PASS + ('__attribute__((weak)) share_pass_t g_share;\n' if not i else ''), c)
    calls = re.compile(r'\bsub_[0-9A-F]{8}(?:_lifted)?\b')
    for i, c in enumerate(chunks(rest)):
        names = {x for t in c for x in calls.findall(t)}
        hooks = {x for t in c for x in HOOK.findall(t)}
        tpl = {x for t in c for x in re.findall(r'return (share_t\w+)\(', t)}
        write(os.path.join(out, 'rest'), i, TOP + PASS + ''.join(f'void {x}(void);\n' for x in sorted(names | tpl))
              + ''.join(f'extern void (*{x})(void (*)(void));\n' for x in sorted(hooks)), c)
    with open(os.path.join(out, 'dispatch.c'), 'w', newline='\n') as f:
        f.write('#include "recomp_types.h"\n')
        for m in mods:
            t = ('dll_' if '/dll/' in m else '') + os.path.basename(m.rstrip('/')) + '_'
            if re.search(r'/ffx2?/?$', m):
                t = ''                                  # the exe's own: the runtime reads it
            s = open(os.path.join(m, 'c', 'recomp_dispatch.c'), encoding='latin-1').read()
            f.write(''.join(f'void {x}(void);\n' for x in sorted(set(calls.findall(s)))))
            f.write(re.sub(r'\brecomp_dispatch_(table|count)\b', rf'{t}dispatch_\1' if t else r'recomp_dispatch_\1', re.sub(r'^#include.*\n', '', s, flags=re.M)))
    open(os.path.join(out, 'recomp_funcs.h'), 'w').close()
    n = sum(len(shapes[h][1]) for h in many)
    print(f'{len(mods)} modules, {len(order)} functions: {n} enter {len(many)} bodies, {len(order) - n} left as they were')


if __name__ == '__main__':
    names = {'sub_' + x for x in json.load(open(sys.argv[3]))['functions']} | set(json.load(open(sys.argv[3]))['functions'])
    main(sys.argv[1], sys.argv[2], names, sys.argv[4:])
