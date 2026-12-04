// SPDX-License-Identifier: GPL-3.0-or-later
// jp-2: see variant.h.
#include "variant.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tg3000.h"

#define ROM_SIZE 0x100000u
#define NONE 0xFFFFFFFFu

static uint32_t* forward;  // USA file offset -> release file offset (NONE: unmapped)
static uint32_t* backward;  // release file offset -> USA file offset (NONE)

static uint32_t fnv1a(const uint8_t* p, uint32_t n) {
  uint32_t h = 2166136261u;
  for(uint32_t i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
  return h;
}

bool variant_load(const char* path, const uint8_t* rom) {
  FILE* f = fopen(path, "r");
  if(f == NULL) { fprintf(stderr, "variant: cannot read %s\n", path); return false; }
  forward = malloc(ROM_SIZE * sizeof *forward);
  backward = malloc(ROM_SIZE * sizeof *backward);
  memset(forward, 0xFF, ROM_SIZE * sizeof *forward);
  memset(backward, 0xFF, ROM_SIZE * sizeof *backward);
  char line[256];
  bool sumOk = false;
  TgRomPiece* pieces = NULL;
  int count = 0, cap = 0;
  const uint32_t sum = fnv1a(rom, ROM_SIZE);
  while(fgets(line, sizeof line, f)) {
    unsigned s, e, o, want;
    if(sscanf(line, "# fnv1a %x", &want) == 1) { sumOk = want == sum; continue; }
    if(line[0] == '#' || sscanf(line, "%x %x %x", &s, &e, &o) != 3) continue;
    if(count == cap) pieces = realloc(pieces, (size_t)(cap = cap ? 2 * cap : 1024) * sizeof *pieces);
    pieces[count++] = (TgRomPiece){s, e, (int32_t)o - (int32_t)s, strstr(line, "data") != NULL};  // (the C's copy: src/release.c)
    for(uint32_t i = s; i < e && i < ROM_SIZE; i++) {
      const uint32_t t = o + (i - s);
      if(t >= ROM_SIZE) break;
      forward[i] = t;
      if(backward[t] == NONE) backward[t] = i;
    }
  }
  fclose(f);
  if(!sumOk) {
    fprintf(stderr, "variant: %s was not made for this ROM (its fnv1a line; the ROM's is %08x)\n", path, sum);
    free(forward); free(backward); free(pieces);
    forward = backward = NULL;
    return false;
  }
  g_rom_pieces = pieces;
  g_rom_piece_count = count;
  const uint8_t region = rom[0x7FD9];  // the header's region byte
  g_release = region == 0x00 ? TG3000_JAPAN : region == 0x02 ? TG3000_EUROPE : TG3000_USA;
  return true;
}

bool variant_on(void) { return forward != NULL; }

static int inRom(uint32_t adr) {
  const uint32_t bank = (adr >> 16) & 0x7F, a = adr & 0xFFFF;
  return a >= 0x8000 && bank < 0x7E && !(bank >= 0x30 && bank < 0x40);
}
static uint32_t offOf(uint32_t adr) { return (((adr >> 16) & 0x7F) << 15) | (adr & 0x7FFF); }
static uint32_t cpuOf(uint32_t off, uint32_t like) {
  return (like & 0x800000) | ((off >> 15) << 16) | 0x8000 | (off & 0x7FFF);
}

uint32_t variant_addr(uint32_t us, bool* exact) {
  if(exact) *exact = true;
  if(forward == NULL || !inRom(us)) return us;
  const uint32_t off = offOf(us);
  if(forward[off] != NONE) return cpuOf(forward[off], us);
  if(exact) *exact = false;
  for(uint32_t o = off; o-- > (off & ~0x7FFFu);)  // the nearest mapped byte below, in its bank
    if(forward[o] != NONE) return cpuOf(forward[o] + (off - o), us);
  return us;
}

uint32_t variant_us(uint32_t adr) {
  if(backward == NULL || !inRom(adr)) return adr;
  const uint32_t b = backward[offOf(adr)];
  return b == NONE ? adr : cpuOf(b, adr);
}
