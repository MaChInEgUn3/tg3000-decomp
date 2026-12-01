#!/usr/bin/env python3
"""Make a password the game accepts, from the values it restores (two-race-58).

    python3 -I tools/password_encode.py [ROM] track=46 parts=7 money=9999 ...

The model is the game's own decode, read from src/password.c (the C is verified against the
original):
- password_decode ($8A:BCEA) shifts each typed letter's index in the alphabet ($8A:BC5F) into a
  256-bit number, 5 bits a letter, least significant bit first, from the last data letter down to
  the first. After every bit the number's low word is added to a sum.
- password_checksum_ok ($8A:BD25): the last two letters are the sum's low 10 bits (the first letter
  bits 0-4, the second bits 5-9).
- password_unpack ($8A:BAFF) takes the fields of the table at $8A:CF61 from the last to the first,
  each `width` bits off the bottom of the number (the first bit off is the value's top bit), XORed
  with the word at $8A:BC3D + width, masked, shifted into its WRAM field.

Fields are named by their address. Each name=value sets the field(s) at that address; every other
field gets 0. The named groups:
- track ($0444),
- money ($038E) and its copy ($03BD),
- parts: the five levels $0393-$0397 and their copies $03C2-$03C6,
- mode ($03DC: three fields, bit 0, bit 5, bits 8-9).

It prints the password, then checks it by decoding it the same way. The ROM is read for the
alphabet and the two tables; nothing of it is printed.
"""
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def off(a):
    return ((a >> 16) & 0x7F) << 15 | (a & 0x7FFF)


def main():
    args = sys.argv[1:]
    rom_path = os.path.join(ROOT, "TG3000.sfc")
    if args and "=" not in args[0]:
        rom_path = args.pop(0)
    rom = open(rom_path, "rb").read()
    rom16 = lambda a: rom[off(a)] | rom[off(a) + 1] << 8
    alphabet = rom[off(0x8ABC5F):off(0x8ABC5F) + 32].decode("ascii")
    fields = []  # (address, shift, width)
    x = 0
    while rom16(0x8ACF61 + x) != 0:
        shape = rom16(0x8ACF65 + x)
        fields.append((rom16(0x8ACF61 + x), shape & 0xFF, shape >> 8))
        x += 6
    want = {}
    groups = {"track": [0x0444], "money": [0x038E, 0x03BD], "mode": [0x03DC],
              "parts": [0x0393, 0x0394, 0x0395, 0x0396, 0x0397, 0x03C2, 0x03C3, 0x03C4, 0x03C5, 0x03C6]}
    for a in args:
        name, value = a.split("=", 1)
        for adr in groups.get(name, [int(name, 16)] if name.startswith("0") else []):
            want[adr] = int(value, 0)
    # the number's bits from the bottom: the last field first, each value's top bit first
    big, pos = 0, 0
    for adr, shift, width in reversed(fields):
        mask = (1 << width) - 1
        value = want.get(adr, 0)
        if adr == 0x03DC:  # three fields share the word: each takes its own bits
            value = (value >> shift) & mask
        out = (value ^ rom16(0x8ABC3D + width)) & mask
        for j in range(width):
            big |= ((out >> (width - 1 - j)) & 1) << pos
            pos += 1
    letters = (pos + 4) // 5
    # letter x's bit k is the number's bit 5x + 4 - k
    idx = [sum(((big >> (5 * i + 4 - k)) & 1) << k for k in range(5)) for i in range(letters)]
    # the checksum: decode's shifts from the last data letter down to the first
    total, num = 0, 0
    for i in reversed(range(letters)):
        for k in range(5):
            num = ((num << 1) | ((idx[i] >> k) & 1)) & ((1 << 256) - 1)
            total = (total + (num & 0xFFFF)) & 0xFFFF
    total &= 0x3FF
    word = "".join(alphabet[i] for i in idx) + alphabet[total & 31] + alphabet[total >> 5]
    assert num == big, "the decode does not give the number back"
    # the fields back, as password_unpack takes them
    back, n = {}, num
    for adr, shift, width in reversed(fields):
        mask = (1 << width) - 1
        out = 0
        for _ in range(width):
            out = (out << 1) | (n & 1)
            n >>= 1
        back.setdefault(adr, 0)
        back[adr] |= (((out ^ rom16(0x8ABC3D + width)) & mask) << shift)
    for adr, value in want.items():
        assert back[adr] == value, "field $%04X: %d back as %d" % (adr, value, back[adr])
    if any(c in "AEIOU" for c in word[:4]):
        print("warning: a vowel in the first four letters (password_no_vowel: the codes' way)", file=sys.stderr)
    print(word)


if __name__ == "__main__":
    main()
