#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Port request Y: the championship menu's passes a frame in src/menus.c (its constants in src/misc_internal.h) against the original's.

    python3 -I tools/menu_passes_check.py

The original's menu loop ($80:C2BB) runs without a wait, so its passes a frame are what the CPU
time left allows; the C makes a fixed fraction per task (CHAMP_PASSES_TASK1_P/Q, TASK2_P/Q in
src/misc.c, an accumulator from 0 at the menu's first frame). This runs the bench with
--pc-count 80:C2BB over the movies below, takes each task's longest run of menu frames, and
compares the running total of passes with the C's. Exit status 0 when every running error stays
within MAX passes (not frame-exact: the original's count jitters with the interrupts).
"""
import collections
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BENCH = os.path.join(ROOT, 'build', 'bench', 'bench')
ROM = os.path.join(ROOT, 'TG3000.sfc')
MOVIES = [('two_players', 6500), ('race1', 4500), ('shop_infrared', 7000)]
MAX = 3


def constants():
    src = open(os.path.join(ROOT, 'src', 'misc_internal.h')).read()  # (two-race-89: moved from misc.c)
    get = lambda n: int(re.search(r'#define %s (\d+)' % n, src).group(1))
    return {0x0100: (get('CHAMP_PASSES_TASK1_P'), get('CHAMP_PASSES_TASK1_Q')),
            0x0200: (get('CHAMP_PASSES_TASK2_P'), get('CHAMP_PASSES_TASK2_Q'))}


def longest_run(frames):
    best, start, prev = (0, -1), None, None
    for f in sorted(frames) + [None]:
        if f is None or prev is None or f != prev + 1:
            if prev is not None and prev - start > best[1] - best[0]:
                best = (start, prev)
            start = f
        prev = f
    return best


def main():
    rates = constants()
    ok = True
    with tempfile.TemporaryDirectory() as tmp:
        for name, steps in MOVIES:
            out = os.path.join(tmp, name + '.txt')
            subprocess.run([BENCH, ROM, str(steps), '--movie', os.path.join(ROOT, 'tools', 'bench', 'movies', name + '.txt'),
                            '--pc-count', '80:C2BB', out], check=True, capture_output=True)
            per = collections.defaultdict(collections.Counter)
            for line in open(out):
                step, frame, d = line.split()
                per[int(d, 16)][int(frame)] += 1
            for d, counts in sorted(per.items()):
                if d not in rates:
                    print('%s: passes on D = $%04X, not a menu task' % (name, d))
                    ok = False
                    continue
                a, b = longest_run(counts)
                p, q = rates[d]
                acc = cum = worst = bad = 0
                for f in range(a, b + 1):
                    acc += p
                    n, acc = acc // q, acc % q
                    cum += counts[f] - n
                    worst = max(worst, abs(cum))
                    bad += counts[f] != n
                print('%s: task D = $%04X, frames %d-%d: %d of %d frames differ, running error at most %d passes' % (
                    name, d, a, b, bad, b - a + 1, worst))
                ok = ok and worst <= MAX
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
