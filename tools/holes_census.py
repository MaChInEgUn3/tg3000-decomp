#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""two-race-11: the rows' declared holes against the trusted coverage.

    python3 -I tools/holes_census.py [EXTRA.cov ...]

A row's holes (tools/bench/routines.c, `.holes`) only take paths out of its count: samples that run
them are still compared, but no gate movie has to reach them. This lists every hole span in which
traces/coverage.bin (every run the map takes: the gate movies, the 60k movie on the firmware, the
TAS) has an executed instruction start, so code real play runs that no check covers, and for each:
- `gate`: whether a gate movie runs it (build/cache/*.cov, the coverage verify_all's jobs leave,
  plus any EXTRA.cov given, e.g. two_race's);
- `C`: `trap` when a tg3000_unported in src/ names an address inside the span, else `ported`.
Coverage files are 1 MB, a byte per ROM byte, bit 0 an instruction start (LoROM, banks $80-$9F).
"""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def rom_offset(adr):
    return ((adr >> 16) & 0x7F) << 15 | (adr & 0x7FFF)


def starts(cov, a, b):
    return [x for x in range(a, b) if cov[rom_offset(x)] & 1]


def rows():
    src = open(os.path.join(ROOT, 'tools', 'bench', 'routines.c')).read()
    body = src[src.index('const Routine routines[]'):]
    for m in re.finditer(r'\{\.name = "(\w+)",', body):
        i = m.start()
        depth, j = 0, i
        while True:
            if body[j] == '{':
                depth += 1
            elif body[j] == '}':
                depth -= 1
                if depth == 0:
                    break
            j += 1
        row = body[i:j + 1]
        k = row.find('.holes = {')
        if k < 0:
            continue
        a = k + len('.holes = ')
        depth, b = 0, a
        while True:  # (two-race-19: the holes list's braces only, not an .alsoIn after it)
            depth += {'{': 1, '}': -1}.get(row[b], 0)
            if depth == 0 and row[b] == '}':
                break
            b += 1
        spans = [(int(x, 16), int(y, 16)) for x, y in re.findall(r'\{0x([0-9A-Fa-f]+), 0x([0-9A-Fa-f]+)\}', row[a:b + 1])]
        yield m.group(1), spans


def traps():
    out = []
    for f in glob.glob(os.path.join(ROOT, 'src', '*.c')):
        for line in open(f):
            for m in re.finditer(r'tg3000_unported\("\$([0-9A-F]{2}):([0-9A-F]{4})', line):
                out.append(int(m.group(1), 16) << 16 | int(m.group(2), 16))
    return out


def main():
    trusted = open(os.path.join(ROOT, 'traces', 'coverage.bin'), 'rb').read()
    gate = bytearray(len(trusted))
    for f in glob.glob(os.path.join(ROOT, 'build', 'cache', '*.cov')) + sys.argv[1:]:
        c = open(f, 'rb').read()
        for i in range(min(len(c), len(gate))):
            gate[i] |= c[i] & 1
    trap_at = traps()
    found = 0
    for name, spans in rows():
        for a, b in spans:
            ran = starts(trusted, a, b)
            if not ran:
                continue
            found += 1
            in_gate = bool(starts(gate, a, b))
            trapped = any(a <= t < b for t in trap_at)
            print('%-34s $%02X:%04X-$%04X  %3d starts run  gate:%-3s  C:%s' % (
                name, a >> 16, a & 0xFFFF, b & 0xFFFF, len(ran), 'yes' if in_gate else 'no', 'trap' if trapped else 'ported'))
    print('%d hole spans with code the trusted coverage runs' % found)
    return 0


if __name__ == '__main__':
    sys.exit(main())
