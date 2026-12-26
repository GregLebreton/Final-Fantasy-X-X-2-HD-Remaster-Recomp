"""share_across_check.py <gen folder> <shared folder> <module glob>...: proves tools/share_across.py
changed no code. Written apart from it: it reads the C that was written, puts each entry's own
values (g_share and its table) into the body it enters, and compares that word by word with the
function as it was. Constants compare by value and by C type, labels and case values by address."""
import glob
import os
import re
import sys

DEF = re.compile(r'^(?:static )?void (\w+)\(void\) \{')
WORD = re.compile(r'\(int32_t\)(?:_k\[\d+\]|\(_base \+ 0x[0-9A-F]+u\))|_k\[\d+\]|_f\[\d+\]|\(_base \+ 0x[0-9A-F]+u\)'
                  r'|case 0x[0-9A-F]+u|\(_jt - _base\)|\(_at - _base\)|-?\b0x[0-9A-Fa-f]+u?\b|\w+|\S')
ENTRY = re.compile(r'void (sub_\w{8})\(void\) \{ g_share = \(share_pass_t\)\{ 0x(\w{8})u, 0x(\w{8})u, (0|&t_\w+) \}; '
                   r'__attribute__\(\(musttail\)\) return (share_t\w+)\(\); \}')
OLD = re.compile(r'void (sub_\w{8})\(void\) \{ (share_\w{8})_at = 0x(\w{8})u; __attribute__\(\(musttail\)\) return (share_\w{8})\(\); \}')
TABLE = re.compile(r'static const struct \{ (?:recomp_func_t f\[(\d+)\]; )?(?:uint32_t k\[(\d+)\]; )?\} (t_\w+) __attribute__\(\(aligned\(8\)\)\) = \{ (.*) \};')
M = 0xFFFFFFFF


def read(paths):
    """{name: text}, {table: (functions, constants)}"""
    out, tabs = {}, {}
    for p in paths:
        name, buf = None, []
        for l in open(p, encoding='latin-1'):
            t = TABLE.match(l) if l.startswith('static const struct') else None
            if t:
                g = re.findall(r'\{([^{}]*)\}', t[4])
                f = g.pop(0).split(', ') if t[1] else []
                k = [int(x[:-1], 16) for x in g.pop(0).split(', ')] if t[2] else []
                if g or len(f) != int(t[1] or 0) or len(k) != int(t[2] or 0) or t[3] in tabs:
                    sys.exit(f'table {t[3]}')
                tabs[t[3]] = f, k
                continue
            m = DEF.match(l) if name is None else None
            if m:
                name, buf = m[1], []
                if name in out:
                    sys.exit(f'{name} twice')
            if name:
                buf.append(l)
                if l.rstrip() == '}' or len(buf) == 1 and l.rstrip().endswith('}'):
                    out[name], name = ''.join(buf), None
    return out, tabs


def number(w):
    """A constant as C sees it: (value, is it unsigned)."""
    neg, u = w[0] == '-', w[-1] == 'u'
    v = int(w.lstrip('-').rstrip('u'), 16)
    if v > M:
        return w
    return (-v & M if neg else v), u or v >= 1 << 31


def body(text):
    text = re.sub(r'/\*.*?\*/', '', text[text.index('{') + 1:])
    return WORD.findall(text)


def was(words):
    """The function as it was."""
    out = []
    for w in words:
        if w.startswith('L_'):
            out.append(('L', int(w[2:], 16)))
        elif w.startswith('case 0x'):
            out.append(('case', int(w[7:-1], 16)))
        elif re.match(r'-?0x', w):
            out.append(number(w))
        elif re.fullmatch(r'share_\w{8}_at', w):
            out.append('@at')
        else:
            out.append(w)
    return out


def now(words, base, at, f, k):
    """The body with an entry's values in it; `at`: what _at holds, the switch variable or one address."""
    out = []

    def value(e):
        return k[int(e[3:-1])] if e.startswith('_k[') else (base + int(e[len('(_base + 0x'):-2], 16)) & M
    for w in words:
        if w.startswith('(int32_t)'):
            out.append((value(w[9:]), False))
        elif w.startswith('_k[') or w.startswith('(_base +'):
            out.append((value(w), True))
        elif w.startswith('_f['):
            out.append(f[int(w[3:-1])])
        elif w.startswith('L_'):
            out.append(('L', (base + int(w[2:], 16)) & M))
        elif w.startswith('case 0x'):
            out.append(('case', (base + int(w[7:-1], 16)) & M))
        elif w == '(_jt - _base)':
            out += ['(', '_jt', ')']
        elif w == '(_at - _base)':
            out += ['(', '@at', ')']
        elif w == '_at':
            out.append(at)
        elif re.match(r'-?0x', w):
            out.append(number(w))
        else:
            out.append(w)
    return out


HEAD = ('const uint32_t _at = g_share.at, _base = g_share.base;',
        'const recomp_func_t *const _f = (const recomp_func_t *)g_share.t;')


def strip_head(name, text):
    """Takes away the lines that fetch the parameters; returns the rest and how _k is offset."""
    ls = text.split('\n')
    if ls[1].strip() != HEAD[0]:
        sys.exit(f'{name}: head')
    i, off = 2, 0
    if ls[i].strip() == HEAD[1]:
        i += 1
    m = re.fullmatch(r'const uint32_t \*const _k = \(const uint32_t \*\)\(\(const recomp_func_t \*\)g_share\.t \+ (\d+)\);', ls[i].strip())
    if m:
        i, off = i + 1, int(m[1])
    return '{' + '\n'.join(ls[i:]), off


def main(gen, out, globs):
    new, tabs = read(sorted(glob.glob(os.path.join(out, 'tpl_*.c')) + glob.glob(os.path.join(out, 'rest_*.c'))))
    bodies = {n: strip_head(n, t) for n, t in new.items() if n.startswith('share_t_')}
    bodies = {n: (body(t), off) for n, (t, off) in bodies.items()}
    mods = [d for g in globs for d in sorted(glob.glob(os.path.join(gen, g))) if os.path.isdir(os.path.join(d, 'c'))]
    left, total, shared, bad = set(new), 0, 0, []
    for d in mods:
        old, _ = read(sorted(glob.glob(os.path.join(d, 'c', 'recomp_[0-9]*.c'))))
        words = {}
        for n, t in old.items():
            if not n.startswith('sub_'):
                continue
            total += 1
            o = OLD.match(t)
            src = o[2] if o else n
            if o and not (o[2] == o[4] and o[1][4:] == o[3]):
                bad.append(n)
                continue
            e = ENTRY.match(new.get(n, ''))
            left.discard(n)
            if not e:
                left.discard(src)
                if new.get(n) != t or new.get(src) != old[src]:
                    bad.append(n)
                continue
            shared += 1
            b, off = bodies[e[5]]
            f, k = tabs[e[4][1:]] if e[4] != '0' else ([], [])
            if e[1] != n or e[2] != n[4:] or len(f) != off and k:
                bad.append(n)
                continue
            key = src, e[3], e[4], e[5]
            if key not in words:
                words[key] = was(body(old[src])) == now(b, int(e[3], 16), '@at' if o else (int(e[2], 16), True), f, k)
            if not words[key]:
                bad.append(n)
            elif o and f'case 0x{o[3]}u' not in old[src]:
                bad.append(n)
    left -= set(bodies)
    print(f'{len(mods)} modules, {total} functions, {shared} enter {len(bodies)} bodies, {len(bad)} wrong, {len(left)} left over', bad[:6])
    return len(bad) + len(left)


if __name__ == '__main__':
    sys.exit(1 if main(sys.argv[1], sys.argv[2], sys.argv[3:]) else 0)
