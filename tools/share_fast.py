"""share_fast.py: the fast builder's stage 1. Like compact.py (whose parsing and proof of equality it
uses), but code the game rarely runs is written only once. The existing builder keeps compact.py.

For a function that is not in the hot set (addresses recorded while playing, for one exact revision
of the exe):
  - functions that overlap are merged into one body, the union of their blocks, when every block they
    have in common is the same text and runs on into the same block;
  - that goes for functions that code calls directly, too; each function becomes a line that enters.
Hot functions are written as before, so what the game spends its time in compiles as it did.

An entry leaves by a guaranteed tail call: rarely run code may be compiled without optimization,
where a plain call would leave a frame behind at every jump between functions.
"""
import collections
import os
import re

import compact as C

SMALL = int(os.environ.get('SHARE_SMALL', 260))        # characters; below it an entry costs as much as the code
CAP = int(os.environ.get('SHARE_CAP', 1 << 20))        # characters in one merged body
MARK = '/* share_fast.py */\n'


class Body:
    """Functions merged into one: the union of their blocks."""
    __slots__ = ('head', 'blocks', 'next', 'fns', 'size')

    def __init__(self, f):
        self.head, self.blocks, self.next, self.fns, self.size = f.head, dict(f.blocks), dict(f.next), [f], sum(map(len, f.blocks.values()))

    def takes(self, f):
        """f may join: a block both have is the same text, and runs on into the same one."""
        if f.head != self.head:
            return False
        new = 0
        for k, b in f.blocks.items():
            o = self.blocks.get(k)
            if o is None:
                new += len(b)
            elif o != b or (f.next[k] != self.next[k] and not C.stops(b)):
                return False
        return self.size + new <= CAP

    def add(self, f):
        for k, b in f.blocks.items():
            if k not in self.blocks:
                self.blocks[k], self.next[k] = b, f.next[k]
                self.size += len(b)
        self.fns.append(f)


def merge(fns, hot):
    """The bodies of two functions or more; every other function stays as it is."""
    at, bodies = collections.defaultdict(list), []
    for f in sorted((f for f in fns if f.blocks and f.name not in hot and not f.name.endswith('_lifted') and len(f.text) > SMALL),
                    key=lambda f: (-len(f.blocks), f.va)):
        near = collections.Counter(id(b) for k in f.blocks for b in at[k])
        by = {id(b): b for k in f.blocks for b in at[k]}
        b = next((by[i] for i, _ in near.most_common(8) if by[i].takes(f)), None)
        if b is None:
            b = Body(f)
            bodies.append(b)
            fresh = f.blocks
        else:
            fresh = [k for k in f.blocks if k not in b.blocks]
            b.add(f)
        for k in fresh:
            at[k].append(b)
    return [b for b in bodies if len(b.fns) > 1]


def write(b):
    """The merged body and the entries. A block that ran on into the next one says so when the
    order no longer does (`/* on */`), and one that ran into the function's end leaves there."""
    p = min(b.fns, key=lambda f: f.va)
    name = f'share_{p.va}'
    out = [f'static uint32_t {name}_at;\nstatic void {name}(void) {{\n', b.head.replace('0x@u', f'{name}_at'), f'\n    switch ({name}_at) {{\n']
    out += [f'    case 0x{x.va}u: goto L_{x.va};\n' for x in sorted(b.fns, key=lambda x: x.va)]
    out.append('    default: __builtin_unreachable();\n    }\n\n')
    order = sorted(b.blocks)
    for k, after in zip(order, order[1:] + [None]):
        out.append(b.blocks[k])
        n = b.next[k]
        if not C.stops(b.blocks[k]) and n != after:
            out.append(f'\n    goto L_{n}; /* on */' if n else '\n    { RECOMP_REGS_OUT(); return; } /* on */')
        out.append('\n\n')
    out.append(C.TAIL[1:] + '\n\n')
    out += [f'void {x.name}(void) {{ {name}_at = 0x{x.va}u; __attribute__((musttail)) return {name}(); }}{x.after or chr(10)}' for x in b.fns]
    return ''.join(out)


def run(cdir, hot, split=C.SPLIT):
    """Shares and splits a module's C in place. `hot`: names of functions to leave alone."""
    names = sorted(n for n in os.listdir(cdir) if re.fullmatch(r'recomp_\d{4}\.c', n))
    before = after = shared = 0
    for n in names:
        path = os.path.join(cdir, n)
        s = open(path, encoding='latin-1').read()
        ms = list(C.FN.finditer(s))
        if MARK in s[:4000] or not ms:
            continue
        before += len(s)
        top = s[:ms[0].start()] + MARK + ''.join(f'void {m[1]}(void);\n' for m in ms if m[3])
        fns = [C.Fn(m[1], m[2], s[m.start():e]) for m, e in zip(ms, [m.start() for m in ms[1:]] + [len(s)])]
        bodies = merge(fns, hot)
        gone = {f.name for b in bodies for f in b.fns}
        first = {min(b.fns, key=lambda f: f.va).name: b for b in bodies}
        shared += len(gone)
        chunks, cur, size = [], [], 0
        for f in fns:
            t = write(first[f.name]) if f.name in first else '' if f.name in gone else f.text + f.after
            if not t:
                continue
            if size and size + len(t) > split:
                chunks.append(cur)
                cur, size = [], 0
            cur.append(t)
            size += len(t)
        if cur:
            chunks.append(cur)
        for i, c in enumerate(chunks):
            out = top + ''.join(c)
            after += len(out)
            with open(f'{path[:-2]}_{i:02d}.tmp', 'w', encoding='latin-1', newline='\n') as fh:
                fh.write(out)
        for i in range(len(chunks)):
            os.replace(f'{path[:-2]}_{i:02d}.tmp', f'{path[:-2]}_{i:02d}.c')
        os.remove(path)
    return before, after, shared
