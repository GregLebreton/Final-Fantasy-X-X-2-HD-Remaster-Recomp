"""hot_list.py <ffx|ffx2> <out.json> <simpleperf report>...: which game functions to optimize fully.

Reads reports of real play (`simpleperf report --sort dso,symbol -n`) and writes the addresses of
every game function seen, for one code revision of the exe. The file holds addresses and nothing else
from the game; the builder refuses it for any other revision. --min N leaves out functions with fewer
samples in all reports together (default 1: all that were seen).
"""
import collections
import json
import os
import re
import sys

LINE = re.compile(r'\s*[\d.]+%\s+(\d+)\s+(\S+)\s+(?:sub|share|x87l)_([0-9A-F]{8})')


def read(paths, game):
    n, per = collections.Counter(), {}
    for p in paths:
        c = collections.Counter()
        for line in open(p, encoding='utf-8', errors='replace'):
            m = LINE.match(line)
            if m and m[2].endswith(f'lib{game}.so'):
                c[m[3]] += int(m[1])
        per[os.path.basename(p)] = c
        n.update(c)
    return n, per


def main():
    a = sys.argv[1:]
    low = 1
    if '--min' in a:
        i = a.index('--min')
        low = int(a[i + 1])
        del a[i:i + 2]
    game, out, paths = a[0], a[1], a[2:]
    n, per = read(paths, game)
    rev = '2026-09-10'
    keep = sorted(v for v, c in n.items() if c >= low)
    with open(out, 'w', newline='\n') as f:
        json.dump({'game': game, 'revision': rev, 'functions': keep}, f)
    print(f'{game}: {len(keep)} functions from {len(paths)} recordings')
    for p, c in per.items():            # what the others would have missed: how far the list is from complete
        rest = set().union(*(set(d) for q, d in per.items() if q != p))
        t = sum(c.values())
        if t:
            print(f'  {p}: {len(c)} functions, {100 * sum(v for k, v in c.items() if k not in rest) / t:.1f}% of its time in functions no other recording has')


if __name__ == '__main__':
    main()
