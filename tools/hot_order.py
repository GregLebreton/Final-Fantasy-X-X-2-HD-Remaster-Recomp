"""The functions a game spends its time in, hottest first, for the link to place side by side
(tools/build_android.py, --symbol-ordering-file). The lifted code is hundreds of MB and the few
thousand functions a scene runs lie all over it, so nearly every call lands on a page the CPU's
instruction TLB has dropped.

Usage: python tools/hot_order.py ffx|ffx2 <report.txt>...
  report.txt: `simpleperf report -i x.data --sort dso,symbol -n` from the Thor
Writes build/android/order-<game>.txt (it names game functions: keep it in build/). Samples are
summed over the reports. No file: the link keeps its usual order.
"""
import collections
import os
import re
import sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main():
    game, reports = sys.argv[1], sys.argv[2:]
    n = collections.Counter()
    for p in reports:
        with open(p, encoding='utf-8', errors='replace') as f:
            for line in f:
                m = re.match(r'\s*[\d.]+%%\s+(\d+)\s+\S*/lib%s\.so\s+([A-Za-z_]\w*)\s*$' % game, line)
                if m:
                    n[m.group(2)] += int(m.group(1))
    if not n:
        sys.exit(f'no lib{game}.so functions in {reports}')
    out = os.path.join(HERE, 'build', 'android', f'order-{game}.txt')
    with open(out, 'w', newline='\n') as f:
        for name, _ in n.most_common():
            f.write(name + '\n')
    print(f'{out}: {len(n)} functions, {sum(n.values())} samples')


if __name__ == '__main__':
    main()
