"""compact_check.py <original C folder> <compacted C folder>: proves tools/compact.py changed no
code. Written apart from it: it follows each function's blocks from its entry, line by line.
  - every function of the original is there once, and nothing else is;
  - one that was not shared has the same text;
  - for one that was, walking the original from its entry and the shared body from the entry the
    switch gives meets the same lines in the same order, on every path."""
import glob
import os
import re
import sys

DEF = re.compile(r'(?:static )?void ((?:sub|share)_\w+)\(void\) \{')


def functions(folder):
    out = {}
    for p in sorted(glob.glob(os.path.join(folder, 'recomp_[0-9]*.c'))):
        name, buf = None, []
        for line in open(p, encoding='latin-1'):
            line = line.rstrip('\n')
            m = DEF.match(line)
            if m:
                name, buf = m[1], [line]
                if name in out:
                    sys.exit(f'{name} twice')
                out[name] = buf
                if line.endswith('}'):
                    name = None
            elif name:
                buf.append(line)
                if line == '}':
                    name = None
    return out


def leaves(buf):
    """The block's last line always leaves: a goto or return that no `if` guards."""
    l = re.sub(r'/\*.*?\*/', '', buf[-1]).strip()
    if l == '} }':
        return 'default:' in buf[-2] and 'return;' in buf[-2]
    return 'if (' not in l and '?' not in l and (l.startswith('goto ') or l.endswith('return; }'))


def walk(lines, start):
    """{label: (lines up to the next label, label run on into or None)} for all reached from start."""
    at = {l[2:10]: i for i, l in enumerate(lines) if re.match(r'L_[0-9A-F]{8}:', l)}
    seen, todo = {}, [start]
    while todo:
        k = todo.pop()
        if k in seen:
            continue
        i, buf, nxt = at[k] + 1, [lines[at[k]][11:]], None
        while i < len(lines):
            m = re.match(r'L_([0-9A-F]{8}):', lines[i])
            if m:
                nxt = m[1]
                break
            if lines[i].strip():
                buf.append(lines[i])
            i += 1
        if buf[-1].endswith(' /* on */'):               # share_fast.py: where it ran on before the order changed
            m = re.search(r'goto L_(\w{8});', buf.pop())
            nxt = m[1] if m else 'end'
        if buf[-1] == '}':                              # the function's end
            assert buf[-2].strip() == 'RECOMP_REGS_OUT();' and nxt is None
            buf, nxt = buf[:-2], 'end'
        if buf and leaves(buf):
            nxt = None
        seen[k] = (buf, nxt)
        todo += [t for l in buf for t in re.findall(r'goto L_(\w{8});', l)]
        if nxt and nxt != 'end':
            todo.append(nxt)
    return seen


def main(a, b):
    old, new = functions(a), functions(b)
    stubs = bad = 0
    if set(old) != {n for n in new if n.startswith('sub_')}:
        sys.exit('not the same functions')
    for n, o in old.items():
        t = new[n]
        if t == o:
            continue
        m = re.fullmatch(r'void sub_(\w{8})\(void\) \{ share_(\w{8})_at = 0x(\w{8})u; (?:__attribute__\(\(musttail\)\) return )?share_(\w{8})\(\); \}', '\n'.join(t))
        if not m or m[1] != m[3] or m[2] != m[4] or m[1] != n[4:12]:
            bad += 1
            print('changed:', n)
            continue
        stubs += 1
        s = new[f'share_{m[2]}']
        h = [l for l in s[1:] if l.strip()]
        sw = next(i for i, l in enumerate(h) if l.startswith('    switch ('))
        first = next(i for i, l in enumerate(o) if l.startswith('L_'))
        head = [l.replace(f'0x{m[1]}u', '@') for l in o[1:first] if l.strip()]
        entry = m[1]
        if head and head[-1].strip() == f'goto L_{m[1]};':
            head.pop()
        elif o[first][2:10] != entry:
            bad += 1
            print('entry:', n)
        if head != [l.replace(f'share_{m[2]}_at', '@') for l in h[:sw]] or f'    case 0x{entry}u: goto L_{entry};' not in h:
            bad += 1
            print('head:', n)
        elif walk(o, entry) != walk(s, entry):
            bad += 1
            print('body:', n)
    print(f'{b}: {len(old)} functions, {stubs} shared, {bad} wrong')
    return bad


if __name__ == '__main__':
    sys.exit(1 if main(*sys.argv[1:3]) else 0)
