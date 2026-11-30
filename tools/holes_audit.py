#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""two-race-19: which of the rows' holes a compared sample now runs, over every gate job.

    python3 -I tools/holes_audit.py LOGDIR

LOGDIR holds the bench logs of a run of every gate job with DIFFTEST_NO_HOLES=1 (the holes'
instructions counted as paths) and DIFFTEST_ALL_PATHS=1 (every path not reached listed): a copy of
tools/verify_all.sh with its $tmp kept, e.g. (from the repo's root, into a scratch directory D)

    sed -e "s|^tmp=\\$(mktemp -d)|tmp=D|" -e "s|^trap .*EXIT|:|" \\
        -e "s|^root=.*|root=$PWD|" tools/verify_all.sh > D.sh
    DIFFTEST_NO_HOLES=1 DIFFTEST_ALL_PATHS=1 sh D.sh; git checkout map/verified.txt README*.md

(the copy writes map/verified.txt: its rows fail their path rule, the holes counted). A row's path
is reached when some job that reached the row did not list it; a hole span inside the row's extent
(.entry-.end; a span outside it is never decoded as paths) with no path left unreached can go. The
negative rows' job (neg*) is left out.
"""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def rows(s):
    """(name, row text, the holes list's text) for each row that has a .holes list."""
    start = s.index('const Routine routines[]')
    for m in re.finditer(r'\{\.name = "(\w+)",', s[start:]):
        i = start + m.start()
        depth, j = 0, i
        while True:
            depth += {'{': 1, '}': -1}.get(s[j], 0)
            if depth == 0 and s[j] == '}':
                break
            j += 1
        k = s.find('.holes = {', i, j)
        if k < 0:
            continue
        a = k + len('.holes = ')
        depth, b = 0, a
        while True:
            depth += {'{': 1, '}': -1}.get(s[b], 0)
            if depth == 0 and s[b] == '}':
                break
            b += 1
        yield m.group(1), s[i:j + 1], s[a:b + 1]


def spans(text):
    return [(int(x, 16), int(y, 16)) for x, y in re.findall(r'\{0x([0-9A-Fa-f]+), 0x([0-9A-Fa-f]+)\}', text)]


def main():
    runs = {}
    for f in glob.glob(os.path.join(sys.argv[1], '*.log')):
        if os.path.basename(f).startswith('neg'):
            continue
        cur = None
        for line in open(f, errors='replace'):
            m = re.match(r'difftest (\w+)\s+\$([0-9A-F]{6}): (\w+)', line)
            if m:
                cur = set() if m.group(3) != 'UNREACHED' else None
                if cur is not None:
                    runs.setdefault(m.group(1), []).append(cur)
            elif cur is not None and line.startswith('    paths not reached:'):
                cur.update(int(a, 16) for a in re.findall(r'\$([0-9A-F]{6})', line))
    unreached = {n: set.intersection(*v) for n, v in runs.items()}
    src = open(os.path.join(ROOT, 'tools', 'bench', 'routines.c')).read()
    can = 0
    for name, row, holes in rows(src):
        entry = int(re.search(r'\.entry = 0x([0-9A-Fa-f]+)', row).group(1), 16)
        end = int(re.search(r'\.end = 0x([0-9A-Fa-f]+)', row).group(1), 16)
        for a, b in spans(holes):
            if not (entry <= a and b <= end):
                why = 'outside the extent'
            elif name not in unreached:
                why = 'row unreached'
            else:
                left = [x for x in unreached[name] if a <= x < b]
                why = '%d path(s) unreached' % len(left) if left else None
            if why is None:
                can += 1
            print('%-6s %-34s {0x%06X, 0x%06X}%s' % ('REMOVE' if why is None else 'keep', name, a, b,
                                                     '' if why is None else '  ' + why))
    print('%d hole span(s) a compared sample now runs' % can)
    return 0


if __name__ == '__main__':
    sys.exit(main())
