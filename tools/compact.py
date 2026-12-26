"""compact.py <folder of lifted C> [...]: the same code in less C, in files small enough to compile
on the Thor. Run on what tools/lift.py wrote (the on-device build does; tools/ondevice_build.py).

pcrecomp writes a function for every address that may be jumped to, and one that starts inside
another function repeats the rest of that function: two thirds of FFX's 2 GB of C is such copies,
and clang needs about 80 times a file's size in memory.

Sharing. A function X becomes one line that enters a shared body at X's label, when all of this is
proved on the text of the C:
  - each of X's blocks is in a longer function P, with exactly the same text;
  - each block that can run on into the next is followed by the same block in P;
  - the lines before the first block are the same but for the address.
P itself is written as it was, and its blocks once more as the shared body, which starts with a
switch on the entry: P's own code, which the game spends its time in, compiles as before. Functions
that any code calls directly, and the hooked ones (sub_X_lifted), are never replaced.

Splitting. Files are cut between functions at SPLIT bytes; a shared body and the functions that
enter it stay in one file.
"""
import collections
import os
import re
import sys

SPLIT = int(os.environ.get('COMPACT_SPLIT', 4 << 20))
FN = re.compile(r'^void (sub_(\w{8})(_lifted)?)\(void\) \{\n', re.M)
LABEL = re.compile(r'^(?=L_[0-9A-F]{8}:)', re.M)
CALL = re.compile(r'\bRECOMP_CALL\w*\((sub_\w+)')
# How a block that never runs on into the next one ends: a plain goto or return (not one under an
# `if`), or a switch whose default returns. Any other end counts as running on, which only shares less.
STOPS = re.compile(r'goto L_[0-9A-F]{8};|(?:RECOMP_FLAGS_OUT\(\); )?(?:esp \+= \d+; )?(?:RECOMP_ITAIL\([^;]*\); )?'
                   r'\{ RECOMP_REGS_OUT\(\); return; \}')
COMMENT = re.compile(r'/\*.*?\*/')
TAIL = '\n    RECOMP_REGS_OUT();\n}'
MARK = '/* compact.py */\n'


class Fn:
    __slots__ = ('name', 'va', 'text', 'after', 'head', 'blocks', 'order', 'next')

    def __init__(self, name, va, text):
        self.name, self.va, self.blocks = name, va, None
        end = text.find('\n}\n')
        self.text, self.after = text[:end + 3], text[end + 3:]
        cut = self.text.rfind(TAIL)
        if end < 0 or cut < 0 or self.text[cut:] != TAIL + '\n':
            return                                      # not as the lifter writes them: left alone
        parts = LABEL.split(self.text[:cut] + '\n')
        head = parts[0].split('{\n', 1)[1].replace(f'0x{va}u', '0x@u')
        self.head = '\n'.join(l for l in head.split('\n') if l.strip() and l.strip() != f'goto L_{va};')
        order = [p[2:10] for p in parts[1:]]
        if va in order and len(set(order)) == len(order):
            self.order = order
            self.blocks = {k: p.rstrip() for k, p in zip(order, parts[1:])}
            self.next = dict(zip(order, order[1:] + [None]))


def stops(block):
    lines = block.rsplit('\n', 2)
    last = COMMENT.sub('', lines[-1]).strip()
    return bool(STOPS.fullmatch(last)) or last == '} }' and lines[-2].lstrip().startswith('default: RECOMP_ITAIL(_jt); { RECOMP_REGS_OUT(); return; }')


def fits(x, p):
    """Every block of x is in p, with the same text and the same way out."""
    if x.head != p.head:
        return False
    for k, b in x.blocks.items():
        if p.blocks.get(k) != b or (x.next[k] != p.next[k] and not stops(b)):
            return False
    return True


def share(fns, called):
    """[(P or None, [functions])]: what to write, in order; with P, the functions enter its shared body."""
    by_block, into = collections.defaultdict(list), collections.defaultdict(list)
    for f in sorted((f for f in fns if f.blocks), key=lambda f: (-len(f.blocks), f.va)):
        if f.name not in called and not f.name.endswith('_lifted') and len(f.text) > 1200:
            p = next((p for p in by_block[f.va] if fits(f, p)), None)
            if p:
                into[p.name].append(f)
                continue
        for k in f.blocks:
            by_block[k].append(f)
    return into


def shared_body(p, xs):
    name = f'share_{p.va}'
    head = p.text[:p.text.index('{\n') + 2] + p.head.replace('0x@u', f'{name}_at') + '\n'
    head = head.replace(f'void {p.name}(void)', f'static void {name}(void)', 1)
    arms = ''.join(f'    case 0x{x.va}u: goto L_{x.va};\n' for x in sorted(xs, key=lambda x: x.va))
    body = '\n\n'.join(p.blocks[k] for k in p.order)
    # a static, not an argument: a tail call must be between functions of one type. Guest threads
    # run one at a time and none gives up its turn between the store and the read.
    return (f'static uint32_t {name}_at;\n{head}    switch ({name}_at) {{\n{arms}    default: __builtin_unreachable();\n    }}\n\n'
            f'{body}\n{TAIL}\n\n'
            + ''.join(f'void {x.name}(void) {{ {name}_at = 0x{x.va}u; {name}(); }}{x.after or chr(10)}' for x in xs))


def called_in(paths):
    out = set()
    for p in paths:
        s = open(p, encoding='latin-1').read()
        at = [(m.start(), m[1]) for m in FN.finditer(s)] + [(len(s), '')]
        for (a, me), (b, _) in zip(at, at[1:]):
            out.update(t for t in CALL.findall(s, a, b) if t != me)
    return out


def compact(cdir, log=print):
    names = sorted(n for n in os.listdir(cdir) if re.fullmatch(r'recomp_\d{4}\.c', n))
    paths = [os.path.join(cdir, n) for n in names]
    before = after = shared = files = 0
    called = called_in(paths)
    for path in paths:
        s = open(path, encoding='latin-1').read()       # universal newlines: \n on every system
        if MARK in s[:4000]:
            continue                                    # done already
        ms = list(FN.finditer(s))
        if not ms:
            continue
        before += len(s)
        # a hooked function's wrapper (lift.py puts it last) may land in another file than its code
        top = s[:ms[0].start()] + MARK + ''.join(f'void {m[1]}(void);\n' for m in ms if m[3])
        fns = [Fn(m[1], m[2], s[m.start():n]) for m, n in zip(ms, [m.start() for m in ms[1:]] + [len(s)])]
        into = share(fns, called)
        gone = {x.name for xs in into.values() for x in xs}
        shared += len(gone)
        chunk, size, k = [], 0, 0

        def flush():
            nonlocal chunk, size, k, after, files
            if chunk:
                out = top + ''.join(chunk)
                with open(f'{path[:-2]}_{k:02d}.tmp', 'w', encoding='latin-1', newline='\n') as fh:
                    fh.write(out)
                after, files, k = after + len(out), files + 1, k + 1
                chunk, size = [], 0
        for f in fns:
            if f.name in gone:
                continue
            t = f.text + f.after + (shared_body(f, into[f.name]) if f.name in into else '')
            if size and size + len(t) > SPLIT:
                flush()
            chunk.append(t)
            size += len(t)
        flush()
        for i in range(k):
            os.replace(f'{path[:-2]}_{i:02d}.tmp', f'{path[:-2]}_{i:02d}.c')
        os.remove(path)
    log(f'{cdir}: {before >> 20} MB to {after >> 20} MB in {files} files, {shared} functions shared')
    return before, after


if __name__ == '__main__':
    for d in sys.argv[1:]:
        compact(d)
