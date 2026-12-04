#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Locate the US ROM's code and data inside another release of the game (jp-1).

    python3 -I tools/variant_map.py TG3000.sfc TG3000_JP.sfc [--out map/jp_map.txt] [--report FILE]

The other release is the same game rebuilt: most routines are the same instructions at a
different address. This walks every executed US instruction (map/code_starts.txt) and finds
it in the other ROM, comparing each instruction with the operands that point into the ROM
masked (they move with the code). It writes a piecewise offset table (US range -> other
ROM offset) and a report:

- every US routine (map/symbols.txt) classed as: same instructions apart from relocation;
  same apart from a work-RAM operand; same apart from an immediate; changed;
- the self-check: every masked operand that names code or data, mapped through the table,
  must equal the other ROM's operand (a miss is a real difference or a mapping error);
- US data ranges found in the other ROM, and the other ROM's bytes nothing maps to.

Nothing from either ROM goes into the outputs but offsets and counts. Static evidence only:
a routine "same apart from relocation" is not verified on the other release until its
difftest runs there.
"""
import argparse
import bisect
import importlib.util
import os
import re
import sys
from collections import Counter, defaultdict

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
spec = importlib.util.spec_from_file_location("listing", os.path.join(ROOT, "tools", "listing.py"))
L = importlib.util.module_from_spec(spec)
spec.loader.exec_module(L)

ROM_SIZE = 0x100000
STORES = {"sta", "stz", "stx", "sty", "inc", "dec", "asl", "lsr", "rol", "ror", "tsb", "trb"}
ANCHOR = 8          # instructions in a resync pattern
DATA_ANCHOR = 24    # bytes in a data resync pattern


def snes_to_off(addr):
    """File offset of a LoROM CPU address in ROM, or None (work RAM, I/O, the DSP-4)."""
    bank, a = addr >> 16, addr & 0xFFFF
    b = bank & 0x7F
    if b in (0x7E, 0x7F) or a < 0x8000:
        return None
    if 0x30 <= b < 0x40:
        return None  # the DSP-4's window ($30-$3F:8000-FFFF)
    return (b << 15) | (a & 0x7FFF)


class Insn:
    __slots__ = ("off", "n", "op", "mode", "ram", "imm", "rom")

    def __init__(self, off, n, op, mode):
        self.off, self.n, self.op, self.mode = off, n, op, mode
        self.ram = []  # byte positions (within the instruction) of a work-RAM / I/O operand
        self.imm = []  # immediate operand bytes
        self.rom = []  # operand bytes naming the ROM (moved with the code)


def classify(rom, off, n, op, mode):
    """Which operand bytes are ROM addresses (masked), RAM addresses or immediates."""
    ins = Insn(off, n, op, mode)
    ops = list(range(1, n))
    if mode in ("immm", "immx", "imm8"):
        if L.TABLE[op][0] not in ("rep", "sep"):
            ins.imm = ops
    elif mode in ("dp", "dpx", "dpy", "idp", "idpx", "idpy", "ildp", "ildpy", "sr", "isry", "pei"):
        ins.ram = ops
    elif mode in ("abs", "absx", "absy", "iabs", "iabsx"):
        a = rom[off + 1] | rom[off + 2] << 8
        mn = L.TABLE[op][0]
        if mn in ("jsr", "jmp") and mode != "iabs":
            ins.rom = ops
        elif a >= 0x8000 and mn not in STORES:
            ins.rom = ops  # ROM data when the data bank is a ROM bank (a load from $7E/$7F too)
        else:
            ins.ram = ops
    elif mode == "ilabs":
        ins.ram = ops  # jml [abs]: the pointer is in RAM
    elif mode in ("long", "longx"):
        a = rom[off + 1] | rom[off + 2] << 8 | rom[off + 3] << 16
        if snes_to_off(a) is None:
            ins.ram = ops
        else:
            ins.rom = ops
    elif mode in ("pea", "per"):
        ins.rom = ops  # a pushed pointer or bank pair: treated as moving with the code
    elif mode == "blk":
        ins.rom = ops  # mvn/mvp banks
    return ins


def decode_us(rom):
    """The executed US instructions in runs of consecutive ones."""
    code = bytearray(ROM_SIZE)
    for line in open(os.path.join(ROOT, "map", "rom_map.txt")):
        if line.startswith("#"):
            continue
        a, b, kind = line.split()[:3]
        if kind in ("code", "static"):
            for o in range(int(a, 16), int(b, 16)):
                code[o] = 1
    starts = {}
    for line in open(os.path.join(ROOT, "map", "code_starts.txt")):
        if line.startswith("#"):
            continue
        off, _, widths = line.split()
        starts[int(off, 16)] = set(widths.split(","))
    insns = []
    for off in sorted(starts):
        if not code[off]:
            continue
        ws = starts[off] - {"emu", "cpu"}
        if not ws:
            continue
        op = rom[off]
        mode = L.TABLE[op][1]
        if L.width_dependent(mode):
            key = 0 if mode == "immm" else 1
            sizes = {w[1:].split("x")[key] for w in ws}
            if len(sizes) != 1:
                continue
        w = sorted(ws)[0]
        n = L.length(op, w.startswith("m8"), w.endswith("x8"))
        if (off + n - 1) >> 15 != off >> 15:
            continue
        insns.append(classify(rom, off, n, op, mode))
    # drop overlapping decodes (the same bytes reached at two alignments): keep the first
    out, end = [], -1
    for i in insns:
        if i.off >= end:
            out.append(i)
            end = i.off + i.n
    return out


def pattern(rom, seq, mask_ram=False, mask_imm=False):
    parts = []
    for i in seq:
        b = rom[i.off:i.off + i.n]
        masked = set(i.rom) | (set(i.ram) if mask_ram else set()) | (set(i.imm) if mask_imm else set())
        for k in range(i.n):
            parts.append(b"." if k in masked else re.escape(b[k:k + 1]))
    return re.compile(b"".join(parts), re.S)


def same(us, jp, i, joff, mask_ram=False, mask_imm=False):
    if joff < 0 or joff + i.n > ROM_SIZE:
        return False
    for k in range(i.n):
        if k in i.rom or mask_ram and k in i.ram or mask_imm and k in i.imm:
            continue
        if us[i.off + k] != jp[joff + k]:
            return False
    return True


def resync(us, jp, insns, idx, delta):
    """The other ROM's delta for insns[idx..]: the anchor's match nearest the last delta."""
    seq = []
    for i in insns[idx:idx + ANCHOR]:
        if seq and i.off != seq[-1].off + seq[-1].n:
            break
        seq.append(i)
    if len(seq) < 4 or sum(x.n for x in seq) < 10:
        return None
    rx = pattern(us, seq)
    best = None
    for m in rx.finditer(jp):
        d = m.start() - insns[idx].off
        if best is None or abs(d - delta) < abs(best - delta):
            best = d
    return best


def map_code(us, jp, insns):
    """level per instruction: 0 same apart from ROM operands, 1 +RAM, 2 +immediate, None unmatched;
    and the delta each matched instruction got."""
    level, deltas = [None] * len(insns), [None] * len(insns)
    delta = 0
    idx = 0
    while idx < len(insns):
        i = insns[idx]
        hit = None
        for lv, (mr, mi) in enumerate(((False, False), (True, False), (True, True))):
            if same(us, jp, i, i.off + delta, mr, mi):
                hit = lv
                break
        if hit is not None and hit > 0:
            # a lower level elsewhere beats a masked match here (a resync may be due)
            d = resync(us, jp, insns, idx, delta)
            if d is not None and d != delta:
                delta, hit = d, 0
        if hit is None:
            d = resync(us, jp, insns, idx, delta)
            if d is not None:
                delta, hit = d, 0
        if hit is not None:
            level[idx], deltas[idx] = hit, delta
        idx += 1
    return level, deltas


def map_data(us, jp, ranges, code_table):
    """US data ranges -> (start, end, delta) pieces found in the other ROM, byte by byte."""
    pieces = []
    for a, b in ranges:
        o = a
        delta = None
        # first guess: the delta of the nearest mapped code before it
        k = bisect.bisect_right(code_table, (a, 1 << 30, 0)) - 1
        if k >= 0:
            delta = code_table[k][2]
        while o < b:
            if delta is not None and 0 <= o + delta < ROM_SIZE and us[o] == jp[o + delta]:
                s = o
                while o < b and 0 <= o + delta < ROM_SIZE and us[o] == jp[o + delta]:
                    o += 1
                pieces.append((s, o, delta))
                continue
            chunk = us[o:min(b, o + DATA_ANCHOR)]
            if len(chunk) < 8 or len(set(chunk)) < 3:
                o += 1
                continue
            best, start = None, 0
            while True:
                p = jp.find(chunk, start)
                if p < 0:
                    break
                d = p - o
                if best is None or delta is not None and abs(d - delta) < abs(best - delta):
                    best = d
                start = p + 1
            if best is None:
                o += 1
            else:
                delta = best
    return pieces


def merge(pieces):
    out = []
    for s, e, d in sorted(pieces):
        if out and out[-1][2] == d and out[-1][1] >= s:
            out[-1][1] = max(out[-1][1], e)
        else:
            out.append([s, e, d])
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("us")
    ap.add_argument("other")
    ap.add_argument("--out", default=os.path.join(ROOT, "map", "jp_map.txt"))
    ap.add_argument("--report", default=None)
    args = ap.parse_args()
    us, jp = open(args.us, "rb").read(), open(args.other, "rb").read()
    if len(us) != ROM_SIZE or len(jp) != ROM_SIZE:
        print("expected two 1 MB ROMs", file=sys.stderr)
        return 1
    insns = decode_us(us)
    level, deltas = map_code(us, jp, insns)

    # the code table: runs of consecutive matched instructions with one delta
    code_pieces = []
    for i, lv, d in zip(insns, level, deltas):
        if lv is None:
            continue
        if code_pieces and code_pieces[-1][2] == d and code_pieces[-1][1] == i.off:
            code_pieces[-1][1] = i.off + i.n
        else:
            code_pieces.append([i.off, i.off + i.n, d])
    code_table = [tuple(p) for p in code_pieces]

    data_ranges = []
    for line in open(os.path.join(ROOT, "map", "rom_map.txt")):
        if line.startswith("#"):
            continue
        a, b, kind = line.split()[:3]
        if kind == "data":
            data_ranges.append((int(a, 16), int(b, 16)))
    data_table = [tuple(p) for p in merge(map_data(us, jp, data_ranges, code_table))]
    table = sorted(code_table + data_table)
    starts = [t[0] for t in table]

    def to_other(off):
        if off is None:
            return None
        k = bisect.bisect_right(starts, off) - 1
        if k >= 0 and table[k][0] <= off < table[k][1]:
            return off + table[k][2]
        return None

    # self-check: control flow (JSR/JMP/JSL/JML) and long data operands must map through the
    # table exactly; a 16-bit data operand's bank is the data bank (not known here), so it
    # counts as relocated when some ROM bank's mapping gives the other ROM's operand.
    chk = Counter()
    for i, lv, d in zip(insns, level, deltas):
        if lv is None or not i.rom or i.mode in ("pea", "per", "blk"):
            continue
        mn = L.TABLE[i.op][0]
        flow = mn in ("jsr", "jmp", "jsl", "jml")
        jo = i.off + d
        if i.mode in ("long", "longx"):
            tgt = us[i.off + 1] | us[i.off + 2] << 8 | us[i.off + 3] << 16
            got = jp[jo + 1] | jp[jo + 2] << 8 | jp[jo + 3] << 16
            m = to_other(snes_to_off(tgt))
            what = "flow" if flow else "long data"
            if m is None:
                chk[(what, "target not mapped")] += 1
            else:
                chk[(what, "agree" if got & 0x7FFFFF == L.snes(m) & 0x7FFFFF else "DISAGREE")] += 1
            continue
        a = us[i.off + 1] | us[i.off + 2] << 8
        got = jp[jo + 1] | jp[jo + 2] << 8
        if flow:
            m = to_other(((L.snes(i.off) >> 16 & 0x7F) << 15) | (a & 0x7FFF))
            if m is None:
                chk[("flow", "target not mapped")] += 1
            else:
                chk[("flow", "agree" if got == L.snes(m) & 0xFFFF else "DISAGREE")] += 1
            continue
        if a == got:
            chk[("16-bit data", "same operand")] += 1
            continue
        hit = False
        for bank in range(0x20):
            m = to_other((bank << 15) | (a & 0x7FFF))
            if m is not None and L.snes(m) & 0xFFFF == got:
                hit = True
                break
        chk[("16-bit data", "relocated" if hit else "moved, its place not mapped")] += 1

    # routines
    funcs = []
    for line in open(os.path.join(ROOT, "map", "symbols.txt")):
        p = line.split(";")[0].split()
        if len(p) >= 3 and p[0] == "func":
            a = int(p[1], 16)
            t = snes_to_off(a)
            if t is not None:
                funcs.append((t, p[2]))
    funcs.sort()
    offs = [i.off for i in insns]
    kinds = Counter()
    per_func = {}
    entries = [f[0] for f in funcs]
    for n, (t, name) in enumerate(funcs):
        end = entries[n + 1] if n + 1 < len(funcs) else ROM_SIZE
        a = bisect.bisect_left(offs, t)
        b = bisect.bisect_left(offs, end)
        lv = level[a:b]
        ds = {deltas[k] for k in range(a, b) if level[k] is not None}
        if not lv:
            k = "no code decoded"
        elif any(x is None for x in lv):
            k = "changed"
        elif max(lv) == 2:
            k = "same apart from an immediate"
        elif max(lv) == 1:
            k = "same apart from a RAM operand"
        else:
            k = "same apart from relocation"
        if k.startswith("same") and len(ds) > 1:
            k += " (in pieces)"
        kinds[k] += 1
        per_func[name] = (k, len(lv), sum(1 for x in lv if x is None), sorted(ds)[:1])

    # coverage of the other ROM
    covered = bytearray(ROM_SIZE)
    for s, e, d in table:
        for o in range(s + d, e + d):
            if 0 <= o < ROM_SIZE:
                covered[o] = 1
    unc = Counter()
    for o in range(ROM_SIZE):
        if not covered[o]:
            unc[o >> 15] += 1

    with open(args.out, "w") as f:
        f.write("# US offset range -> other ROM offset (tools/variant_map.py; jp-1). kind: code or data\n")
        for s, e, d in table:
            kind = "code" if (s, e, d) in set(code_table) else "data"
            f.write(f"{s:06X} {e:06X} {s + d:06X} {kind}\n")

    lines = []
    tot = len(insns)
    lc = Counter(level)
    lines.append(f"US instructions: {tot}; same apart from ROM operands {lc[0]}, +RAM operand {lc[1]}, "
                 f"+immediate {lc[2]}, not found {lc[None]}")
    lines.append("self-check: " + "; ".join(f"{a} {b} {v}" for (a, b), v in sorted(chk.items())))
    lines.append("routines: " + "; ".join(f"{k} {v}" for k, v in kinds.most_common()))
    db = sum(e - s for s, e, _ in data_table)
    tdb = sum(b - a for a, b in data_ranges)
    lines.append(f"US data bytes found in the other ROM: {db}/{tdb}")
    lines.append("other ROM bytes nothing maps to, by 32 KB bank: " +
                 " ".join(f"{b:02X}:{unc[b]}" for b in sorted(unc)))
    lines.append("")
    for name, (k, n, nf, ds) in sorted(per_func.items(), key=lambda x: x[0]):
        if not k.startswith("same apart from relocation"):
            lines.append(f"  {name}: {k} ({nf}/{n} instructions not found)")
    text = "\n".join(lines) + "\n"
    if args.report:
        open(args.report, "w").write(text)
    print("\n".join(lines[:5]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
