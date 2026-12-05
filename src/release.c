// SPDX-License-Identifier: GPL-3.0-or-later
// jp-2: the USA's ROM addresses moved to the loaded release (see tg3000.h).
#include "tg3000.h"

TgRelease g_release = TG3000_USA;
const TgRomPiece* g_rom_pieces;
int g_rom_piece_count;

static int romPlace(uint32_t adr) {
  const uint32_t bank = (adr >> 16) & 0x7F;
  return (adr & 0xFFFF) >= 0x8000 && bank < 0x7E && !(bank >= 0x30 && bank < 0x40);
}

uint32_t tg3000_rom(uint32_t us) {
  if(g_rom_pieces == 0 || !romPlace(us)) return us;
  const uint32_t off = (((us >> 16) & 0x7F) << 15) | (us & 0x7FFF);
  int lo = 0, hi = g_rom_piece_count - 1, at = -1;
  while(lo <= hi) {  // the last piece starting at or below `off`
    const int mid = (lo + hi) / 2;
    if(g_rom_pieces[mid].from <= off) { at = mid; lo = mid + 1; } else hi = mid - 1;
  }
  if(at < 0) return us;
  // inside a piece, or past its end in the same bank (a place the map has no range for: the
  // nearest range below gives the offset)
  if(off >= g_rom_pieces[at].to && (g_rom_pieces[at].to - 1) >> 15 != off >> 15) return us;
  const uint32_t t = (uint32_t)((int32_t)off + g_rom_pieces[at].delta);
  return (us & 0x800000) | ((t >> 15) << 16) | 0x8000 | (t & 0x7FFF);
}

uint32_t tg3000_rom_us(uint32_t adr) {
  if(g_rom_pieces == 0 || !romPlace(adr)) return adr;
  const uint32_t off = (((adr >> 16) & 0x7F) << 15) | (adr & 0x7FFF);
  // (rare: a code address read back from work RAM). jp-6: a place in no piece takes the offset
  // of the piece that starts nearest below it in the same bank, as tg3000_rom does (a jump
  // table's handler the USA's traces never ran, e.g. mode 1's $82:F4C5, has no range)
  int32_t near = -1, nearFrom = -1;
  for(int i = 0; i < g_rom_piece_count; i++) {
    const TgRomPiece* p = &g_rom_pieces[i];
    const int32_t from = (int32_t)p->from + p->delta, to = (int32_t)p->to + p->delta;
    if((int32_t)off >= from && (int32_t)off < to) { near = i; break; }
    if(from <= (int32_t)off && from >> 15 == (int32_t)off >> 15 && from > nearFrom) { near = i; nearFrom = from; }
  }
  if(near < 0) return adr;
  const uint32_t u = (uint32_t)((int32_t)off - g_rom_pieces[near].delta);
  if(u >> 15 != (uint32_t)g_rom_pieces[near].from >> 15) return adr;  // (not across a bank)
  return (adr & 0x800000) | ((u >> 15) << 16) | 0x8000 | (u & 0x7FFF);
}

bool tg3000_rom_range_same(uint32_t us, uint32_t size) {
  if(g_rom_pieces == 0) return true;
  if(!romPlace(us) || size == 0) return false;
  const uint32_t off = (((us >> 16) & 0x7F) << 15) | (us & 0x7FFF);
  for(int i = 0; i < g_rom_piece_count; i++) {
    const TgRomPiece* p = &g_rom_pieces[i];
    if(p->same && p->from <= off && off + size <= p->to) return true;
  }
  return false;
}
