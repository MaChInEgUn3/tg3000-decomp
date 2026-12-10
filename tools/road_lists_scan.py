#!/usr/bin/env python3
"""jp-22: whether any track's row needs a row list's second pair ($82:E185-$82:E199 in road_rows_build).

road_rows_build ($82:DFAD) takes each new row d16's entry from bank $84: D+$18 = (d16 << 2 >> 8) * 10 +
D+$98, and from the entry's +4 word a list in bank $85. It keeps the list's first pair when its limit
(the list's +2 word) reaches D+$1A = (d16 << 1) & $3E; the second pair runs only when it does not.
track_settings_load ($85:831C) sets D+$98 and the lap D+$9A ($019A) from the track's two words at
$84:A590 + 4 * track. This reads every track's rows 0 to lap - 1 and counts those whose first pair's
limit is below D+$1A.

Usage: python3 -I tools/road_lists_scan.py [ROM ...]   (default TG3000.sfc; the ROM is not in the repo)
"""
import sys


def lorom(a):
    return ((a >> 16) & 0x7F) * 0x8000 + (a & 0x7FFF)


def scan(path):
    rom = open(path, 'rb').read()
    if len(rom) % 0x8000 == 0x200:  # a copier header
        rom = rom[0x200:]

    def r16(a):
        o = lorom(a)
        return rom[o] | rom[o + 1] << 8

    seen, tracks, rows, need = set(), 0, 0, []
    for t in range(64):
        d98, lap = r16(0x84A590 + 4 * t), r16(0x84A592 + 4 * t)
        if d98 < 0x8000 or not 0x100 <= lap <= 0x4000:  # past the table
            break
        if (d98, lap) in seen:
            continue
        seen.add((d98, lap))
        tracks += 1
        for d16 in range(lap):
            rows += 1
            entry = (d98 + 10 * (((d16 << 2) & 0xFFFF) >> 8)) & 0xFFFF
            lst = r16(0x840004 + entry)
            if r16(0x850002 + lst) < ((d16 << 1) & 0x3E):
                need.append((t, d16))
    return tracks, rows, need


def main():
    paths = sys.argv[1:] or ['TG3000.sfc']
    bad = False
    for p in paths:
        tracks, rows, need = scan(p)
        print(f'{p}: {tracks} tracks, {rows} rows; rows that need the second pair: {len(need)}'
              + (f' (first: track {need[0][0]}, row ${need[0][1]:04X})' if need else ''))
        bad |= bool(need)
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
