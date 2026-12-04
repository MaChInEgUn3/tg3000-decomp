// SPDX-License-Identifier: GPL-3.0-or-later
// The road and the track: the road's rows and edges, the track's objects and events, the windows, the scenery (split from misc.c, two-race-89).
#include "misc.h"
#include <stddef.h>

#include "decompress.h"
#include "dsp4.h"
#include "frame.h"
#include "line_tables.h"
#include "pads.h"
#include "rng.h"
#include "scale.h"
#include "sound.h"
#include "platform.h"
#include "scroll_tables.h"
#include "shop.h"
#include "sprites.h"
#include "stars.h"
#include "text.h"
#include "video_dma.h"
#include "vram_queue.h"
#include "vs.h"
#include "hud.h"
#include "password.h"
#include "tg3000.h"
#include "track.h"
#include "util.h"
#include "misc_internal.h"

// TG3000_ROUTINE($83:FE9A) sound_request_cooldown
bool sound_request_cooldown(uint16_t dp, uint16_t a, uint16_t x, uint16_t y) {
  if(rd16(0x047C) & 0x8000) return false;
  if(rd16(dp + 0x23) != 0) {
    uint16_t left = (uint16_t)(rd16(dp + 0x23) - rd16(0x1E9E));
    wr16(dp + 0x23, left);
    if(!(left & 0x8000)) return true;
    wr16(dp + 0x23, y);
  }
  wr16(0x0466, 0);
  wr16(0x0465, x);
  wr16(0x0463, a);
  return false;
}

// TG3000_ROUTINE($82:EC09) track_entry_span
uint16_t track_entry_span(uint16_t x) {
  uint16_t b = rd8(0x8CB5 + (uint32_t)x);
  uint16_t a = (uint16_t)(rd8(0x8CB3 + (uint32_t)x) << 4);
  if(a & 0x0800) a |= 0xF000;  // the byte is the top of a signed 12-bit value
  wr16(DP + 0x1E, (uint16_t)(b << 1));
  return (uint16_t)(a - b);
}

// TG3000_ROUTINE($82:B78D) track_map_dot_position
uint16_t track_map_dot_position(uint16_t a) {
  uint32_t at = 0x4F31 + (uint32_t)((uint16_t)(a >> 2) & 0xFFFC);
  wr16(BLOCK_COLUMN, (uint16_t)((rd16(at) - 2) & 0xFF));
  uint16_t row = (uint16_t)((rd16(at + 1) - 2) & 0xFF);
  wr16(BLOCK_ROW_INDEX, row);
  return row;
}

// TG3000_ROUTINE($82:B7B0) track_map_dot_draw
void track_map_dot_draw(void) {
  uint16_t column = rd16(BLOCK_COLUMN), row = rd16(BLOCK_ROW_INDEX);
  uint16_t at = (uint16_t)(2 * row + rom16(0x838C65 + (column & 0xFFFE)));
  uint16_t mask = rom16(0x838C55 + 2 * (column & 7));  // one of 8 masks, in bank $83
  for(int i = 0; i < 10; i++) {
    uint32_t cell = BLOCK_MAP + (uint32_t)at + (i < 5 ? 2 * i : BLOCK_ROW + 2 * (i - 5));
    wr16(cell, (uint16_t)(rd16(cell) & bus_rd16(0x830000 + (uint32_t)mask + 2 * i)));
  }
}

// TG3000_ROUTINE($82:B838) track_map_block_restore
uint16_t track_map_block_restore(uint16_t at) {
  uint16_t last = 0;
  for(int i = 0; i < 10; i++) {
    uint16_t off = (uint16_t)(at + (i < 5 ? 2 * i : BLOCK_ROW + 2 * (i - 5)));
    last = rd16(BLOCK_SOURCE + (uint32_t)off);
    wr16(BLOCK_MAP + (uint32_t)off, last);
  }
  return last;
}

// TG3000_ROUTINE($80:DC5A) window_table_head
uint32_t window_table_head(uint32_t table, uint16_t a) {
  // entries of 3 bytes (line count, word); each written as two overlapping words, as the
  // original does
  wr16(DP + 0x14, a);
  uint16_t low = (uint16_t)((a & 0xFF) + 0x69), high = (uint16_t)(a >> 8);
  wr16(DP + 0x16, low);
  wr16(DP + 0x18, high);
  bus_wr16(table, 0xFF31);
  bus_wr16(table + 1, 0x00FF);
  table += 3;
  if(high != 0) {
    bus_wr16(table, high);
    bus_wr16(table + 1, (uint16_t)(((low << 8) | (low >> 8)) | low));
    table += 3;
  }
  bus_wr16(table, 0x0001);
  bus_wr16(table + 1, (uint16_t)(((low << 8) | (low >> 8)) | 0x69));
  table += 3;
  bus_wr16(table, (uint16_t)(0x4D - high));
  bus_wr16(table + 1, 0x00FF);
  table += 3;
  bus_wr16(table, 0x00B4);
  return table;
}

// TG3000_ROUTINE($83:FC05) track_object_in_reach
bool track_object_in_reach(uint16_t dp) {
  uint16_t x = rd16(0x011A), kind = rd16(0x011C);
  uint16_t v = (uint16_t)(rd8(0x8CB3 + (uint32_t)x) << 4);
  if(v & 0x0800) v |= 0xF000;  // a signed 12-bit value
  wr16(0x0128, v);
  // the original tests the sign of each difference (BPL/BMI), not a signed compare
  uint16_t d = (uint16_t)(v - rd16(dp + 0x06));
  if(!(d & 0x8000)) {
    if(!((uint16_t)(d - bus_rd16(0x8380CE + kind)) & 0x8000)) return false;
  } else {
    if((uint16_t)(d - bus_rd16(0x8380CC + kind)) & 0x8000) return false;
  }
  uint16_t h = (uint16_t)(-(uint16_t)((rd8(0x8CB5 + (uint32_t)x) & 0xF0) >> 1));
  uint16_t e = (uint16_t)(h - bus_rd16(0x81012C));
  if(!(e & 0x8000)) return ((uint16_t)(e - bus_rd16(0x83826E + kind)) & 0x8000) != 0;
  return !((uint16_t)(e - bus_rd16(0x83826C + kind)) & 0x8000);
}

// TG3000_ROUTINE($83:FD8A) track_object_hit
bool track_object_hit(uint16_t dp, uint16_t a) {
  if(rd16(0x0120) & 0x8000) return false;
  uint16_t kind = rd16(0x011C);
  // the same limits as track_object_in_reach, judged by the sign of each difference
  uint16_t d = (uint16_t)(a - rd16(dp + 0x06));
  if(!(d & 0x8000)) {
    if(!((uint16_t)(d - bus_rd16(0x8380CE + kind)) & 0x8000)) return false;
  } else if((uint16_t)(d - bus_rd16(0x8380CC + kind)) & 0x8000) return false;
  uint16_t e = (uint16_t)(rd16(0x012A) - bus_rd16(0x81012C));
  if(!(e & 0x8000)) {
    if(!((uint16_t)(e - bus_rd16(0x83826E + kind)) & 0x8000)) return false;
  } else if((uint16_t)(e - bus_rd16(0x83826C + kind)) & 0x8000) return false;

  // a hit
  wr16(dp + 0x7C, (uint16_t)(rd16(dp + 0x7C) & ~0x0008));
  sound_request_cooldown(dp, 0xFF23, rd16(0x1EBE), 0);
  if(!(rd16(0x1F31) & 0x8000)) {
    // D+$5A += (D+$0F / 2) * $1F30 / 32768, saturating at $FFFF (the product's bits 15-30,
    // with bit 31 as the carry in)
    uint32_t p = (uint32_t)dsp4_multiply((int16_t)(rd16(dp + 0x0F) >> 1), (int16_t)rd16(0x1F30));
    uint16_t top = (uint16_t)((p >> 15) & 0xFFFF);
    uint32_t sum = (uint32_t)top + rd16(dp + 0x5A) + (p >> 31);
    wr16(dp + 0x5A, sum > 0xFFFF ? 0xFFFF : (uint16_t)sum);
  }
  bool behind = (rd16(0x0128) & 0x8000) != 0;
  if(!((uint16_t)(rd16(dp + 0x10) - 0x60) & 0x8000) && rd16(dp + 0x1A) == 0) wr16(dp + 0x1A, behind ? 2 : 3);
  wr16(dp + 0x1C, behind ? 0x1000 : 0xF000);
  uint32_t v = ((uint32_t)rd16(dp + 0x18) << 16) | rd16(dp + 0x16);  // halved, keeping the sign
  v = (v >> 1) | (v & 0x80000000u);
  wr16(dp + 0x18, (uint16_t)(v >> 16));
  wr16(dp + 0x16, (uint16_t)v);
  return true;
}

// TG3000_ROUTINE($83:FDCD) track_object_hit_none
bool track_object_hit_none(void) { return false; }

// TG3000_ROUTINE($82:EA49) road_height_at
// TG3000_ROUTINE($85:CD78) road_height_at (its copy in bank $85, the VS road rows' JSR)
uint16_t road_height_at(uint16_t a) {
  uint16_t row = (uint16_t)((a >> 6) & 0xFF);
  uint16_t lo = (uint16_t)dsp4_multiply((int16_t)row, 10);  // only the product's low word is used
  uint32_t at = (uint32_t)lo + rd16(DP + 0x98);
  wr16(DP + 0x18, (uint16_t)at);
  // the carry out of that add goes into the next one
  uint32_t entry = (uint32_t)(a & 0x3E) + bus_rd16(0x840002 + (uint32_t)(uint16_t)at) + (at >> 16);
  return bus_rd16(0x850000 + (uint32_t)(uint16_t)entry);
}

// TG3000_ROUTINE($80:E0C8) scenery_column_address
uint16_t scenery_column_address(uint16_t a) {
  uint16_t d = (uint16_t)(a << 1);
  return (uint16_t)(d < 0x40 ? d + 0xB990 : d + 0x2400);
}

// TG3000_ROUTINE($85:CDAF) road_objects_mark_dupes (long)
bool road_objects_mark_dupes(uint16_t y) {
  wr16(DP + 0x14, y);
  uint16_t a = rd16((uint16_t)(0xF533 + y)), b = rd16((uint16_t)(0xF733 + y));
  wr16(DP + 0x16, a);
  wr16(DP + 0x18, b);
  uint16_t i = rd16(0x00FE);
  if(i == y) return false;
  do {
    if(rd16((uint16_t)(0xF733 + i)) == b && rd16((uint16_t)(0xF533 + i)) == a)
      wr16((uint16_t)(0xF733 + i), (uint16_t)(rd16((uint16_t)(0xF733 + i)) | 0x8000));
    i = (uint16_t)((i + 2) & 0xFF);
  } while(i != y);
  return true;
}

// TG3000_ROUTINE($82:B769) track_map_dot_put
void track_map_dot_put(uint16_t a, uint16_t y) {
  if((rom16(tg3000_rom(0x82DC68) + (uint32_t)rd16(0x047B)) & 0x8000) && y != 0) a = (y & 0x8000) ? 0 : (uint16_t)(rd16(0x019A) - 1);
  track_map_dot_position(a);
  track_map_dot_draw();
}

// TG3000_ROUTINE($83:FA32) clc_83FA32
void clc_83FA32(void) {}

// TG3000_ROUTINE($81:E7CE) far_7fff_4
void far_7fff_4(void) {
  wr16(DP + 0x24, 0x7FFF);
  wr16(DP + 0x26, 0x7FFF);
  wr16(DP + 0x2C, 0x7FFF);
  wr16(DP + 0x2E, 0x7FFF);
}

static void window_shape(uint16_t dp, uint16_t a, uint16_t x, uint32_t widths) {
  uint16_t y = (uint16_t)((uint16_t)window_table_head(0x7F0000 | x, a) + 0x0033);
  const uint16_t start = y;
  wr16(dp + 0x14, 0x001A);
  uint16_t row = rom16(tg3000_rom(0x81C852) + (uint32_t)(rd16(dp + 0x1E) & 0xFFFE));
  wr16(dp + 0x16, (uint16_t)((rd16(dp + 0x1E) >> 1) + 0x000C));
  do {
    uint8_t w = rom8(widths + row);
    uint8_t right = (uint8_t)((w >> 1) + rd8(dp + 0x2E) - rd8(dp + 0x20));
    wr8(WINDOW_BANK + (uint16_t)(y + 1), right);
    wr8(WINDOW_BANK + y, (uint8_t)(right - w + 1));
    y = (uint16_t)(y + 2);
    row = (uint16_t)(row + 1);
    wr16(dp + 0x14, (uint16_t)(rd16(dp + 0x14) - 1));
    wr16(dp + 0x16, (uint16_t)(rd16(dp + 0x16) - 1));
  } while(rd16(dp + 0x16) != 0);
  for(uint16_t n = rd16(dp + 0x14); n; n--, y = (uint16_t)(y + 2)) wr16(WINDOW_BANK + y, 0x00FF);
  wr16(WINDOW_BANK + y, 0x00FF);
  wr16(WINDOW_BANK + (uint16_t)(y + 2), 0);
  uint16_t to = start, from = start;  // the mirror above the start
  wr16(dp + 0x14, 0x0019);
  if(rd16(dp + 0x1E) & 1) {
    to = (uint16_t)(to - 2);
    wr16(WINDOW_BANK + to, rd16(WINDOW_BANK + from));
    wr16(dp + 0x14, (uint16_t)(rd16(dp + 0x14) - 1));
  }
  do {
    to = (uint16_t)(to - 2);
    from = (uint16_t)(from + 2);
    wr16(WINDOW_BANK + to, rd16(WINDOW_BANK + from));
    wr16(dp + 0x14, (uint16_t)(rd16(dp + 0x14) - 1));
  } while(rd16(dp + 0x14) != 0);
}

// TG3000_ROUTINE($80:DB7D) window_shape_a
void window_shape_a(uint16_t dp, uint16_t a, uint16_t x) { window_shape(dp, a, x, tg3000_rom(0x81C872)); }

// TG3000_ROUTINE($80:DBCB) window_shape_b
void window_shape_b(uint16_t dp, uint16_t a, uint16_t x) { window_shape(dp, a, x, tg3000_rom(0x81C9AA)); }

// TG3000_ROUTINE($82:EADA) track_event_clear
uint16_t track_event_clear(void) {
  const uint32_t x = rd16(DP + 0x1A);
  wr16(0x1F0E, 0);
  wr16(0x3C6C + x, 0);
  wr16(0x3CAC + x, 0);
  wr16(0x1F10, 0);
  wr16(0x3F6C + x, 0);
  wr16(0x3FAC + x, 0);
  uint16_t flags = (uint16_t)(rd16(0x3D6C + x) | 0x0001);
  wr16(0x3D6C + x, flags);
  wr16(0x3DAC + x, flags);
  return flags;
}

// TG3000_ROUTINE($82:EA81) track_event_set ($2007)
// TG3000_ROUTINE($82:EA87) track_event_set ($2047)
// TG3000_ROUTINE($82:EA8D) track_event_set ($2087)
// TG3000_ROUTINE($82:EACE) track_event_set ($2107)
// TG3000_ROUTINE($82:EAD4) track_event_set ($C2E7)
// TG3000_ROUTINE($82:EB1A) track_event_set (their shared tail: the pattern in A)
uint16_t track_event_set(uint16_t pattern, uint16_t y) {
  wr16(0x1F0A, pattern);
  uint16_t at = track_entry_span(y);
  const uint32_t x = rd16(DP + 0x1A);
  wr16(0x1F0E, at);
  wr16(0x3C6C + x, at);
  wr16(0x3CAC + x, at);
  uint16_t far = (uint16_t)(at + rd16(DP + 0x1E));
  wr16(0x1F10, far);
  wr16(0x3F6C + x, far);
  wr16(0x3FAC + x, far);
  uint16_t flags = (uint16_t)(rd16(0x3D6C + x) | 0x0001);
  wr16(0x3D6C + x, flags);
  wr16(0x3DAC + x, flags);
  return flags;
}

// map-fw-19: the track events mode 1 runs (the race never did): the first road's $82:EA93 and
// $82:EAFE, the second road's $82:EB45-$82:EC08 (on $1F0C, $1F12/$1F14 and the rows $41EC/$44EC/$42EC).
// Each returns its A at the RTS.
static uint16_t track_event_rows(uint16_t patternAt, uint16_t pattern, uint16_t nearWord, uint16_t farWord,
                                 uint32_t nearRow, uint32_t farRow, uint16_t nearAt, uint16_t farAt) {
  if(patternAt) wr16(patternAt, pattern);
  const uint32_t x = rd16(DP + 0x1A);
  wr16(nearWord, nearAt);
  wr16(nearRow + x, nearAt);
  wr16(nearRow + 0x40 + x, nearAt);
  wr16(farWord, farAt);
  wr16(farRow + x, farAt);
  wr16(farRow + 0x40 + x, farAt);
  return farAt;
}
static uint16_t track_event_flag(uint32_t flagRow) {
  const uint32_t x = rd16(DP + 0x1A);
  const uint16_t f = (uint16_t)(rd16(flagRow + x) | 0x0001);
  wr16(flagRow + x, f);
  wr16(flagRow + 0x40 + x, f);
  return f;
}

// TG3000_ROUTINE($82:EA93) track_event_20c7
uint16_t track_event_20c7(uint16_t y) {
  uint16_t at = (uint16_t)(rd8(0x8CB3 + (uint32_t)y) << 4);
  if(at & 0x0800) at |= 0xF000;  // a signed 12-bit place
  track_event_rows(0x1F0A, 0x20C7, 0x1F0E, 0x1F10, 0x3C6C, 0x3F6C, at, at);
  return track_event_flag(0x3D6C);
}

// TG3000_ROUTINE($82:EAFE) track_event_place_only
uint16_t track_event_place_only(uint16_t y) {
  const uint16_t at = track_entry_span(y);
  return track_event_rows(0, 0, 0x1F0E, 0x1F10, 0x3C6C, 0x3F6C, at, (uint16_t)(at + rd16(DP + 0x1E)));
}

// TG3000_ROUTINE($82:EBDE) track_event2_set (its entries $82:EB45 $2007, $EB4B $2047, $EB51 $2087,
// $EB57 $C2E7, $EB98 $2107)
uint16_t track_event2_set(uint16_t pattern, uint16_t y) {
  const uint16_t at = track_entry_span(y);
  track_event_rows(0x1F0C, pattern, 0x1F12, 0x1F14, 0x41EC, 0x44EC, at, (uint16_t)(at + rd16(DP + 0x1E)));
  return track_event_flag(0x42EC);
}

// TG3000_ROUTINE($82:EB5D) track_event2_20c7
uint16_t track_event2_20c7(uint16_t y) {
  uint16_t at = (uint16_t)(rd8(0x8CB3 + (uint32_t)y) << 4);
  if(at & 0x0800) at |= 0xF000;  // ($82:EB74: an incbin in the listing; road_rows_build's fuzz runs it)
  track_event_rows(0x1F0C, 0x20C7, 0x1F12, 0x1F14, 0x41EC, 0x44EC, at, at);
  return track_event_flag(0x42EC);
}

// TG3000_ROUTINE($82:EB9E) track_event2_clear
uint16_t track_event2_clear(void) {
  track_event_rows(0, 0, 0x1F12, 0x1F14, 0x41EC, 0x44EC, 0, 0);
  return track_event_flag(0x42EC);
}

// TG3000_ROUTINE($82:EBC2) track_event2_place_only
uint16_t track_event2_place_only(uint16_t y) {
  const uint16_t at = track_entry_span(y);
  return track_event_rows(0, 0, 0x1F12, 0x1F14, 0x41EC, 0x44EC, at, (uint16_t)(at + rd16(DP + 0x1E)));
}

// TG3000_ROUTINE($81:E7DA) track_entry_bounds
void track_entry_bounds(void) {
  const uint32_t x = rd16(DP + 0x14);
  uint16_t at = (uint16_t)(rd8(0x8CB3 + x) << 4);
  if(at & 0x0800) at |= 0xF000;
  wr16(DP + 0x28, at);
  const uint32_t pair = 0x8380D0 + (uint32_t)(uint16_t)(rd8(0x8CB4 + x) << 2);
  uint16_t a = (uint16_t)(rom16(pair) + at), b = (uint16_t)(rom16(pair + 2) + at);
  wr16(DP + 0x24, a);
  wr16(DP + 0x2C, a);
  wr16(DP + 0x26, b);
  wr16(DP + 0x2E, b);
}

static void spark_lay(uint16_t dp, uint16_t life, uint16_t at) {
  const uint32_t x = (uint16_t)(rd16(dp + 0x3E) + rd16(dp + 0x5E));
  wr16(SPARKS + x, life);
  wr16(SPARKS + 2 + x, at);
  wr16(dp + 0x3E, (uint16_t)((rd16(dp + 0x3E) + 4) & 0x007F));
}

// TG3000_ROUTINE($80:EA77) spark_step
void spark_step(uint16_t dp) {
  uint16_t x = (uint16_t)(rd16(dp + 0x3E) + rd16(dp + 0x5E));
  wr16(dp + 0x14, 0x0020);
  do {
    uint16_t life = rd16(SPARKS + (uint32_t)x), y = (uint16_t)((life >> 1) & 0xFFFE);
    if(y & 0x000F) {
      wr16(SPARKS + (uint32_t)x, (uint16_t)(life - 1));
      const uint32_t s = rd16(dp + 0x74);
      wr16(0x0902 + s, rom16(tg3000_rom(0x81D2C3) + (uint32_t)y));
      wr16(0x0900 + s, (uint16_t)(rd16(SPARKS + 2 + (uint32_t)x) + rd16(dp + 0xE7)));
      wr16(0x0B01 + s, 0x0100);
      wr16(dp + 0x74, (uint16_t)(s + 4));
    }
    x = (uint16_t)((x + 4) & 0x807F);
    wr16(dp + 0x14, (uint16_t)(rd16(dp + 0x14) - 1));
  } while(rd16(dp + 0x14) != 0);
  uint16_t n = rd16(dp + 0x86);
  if(n < 0x0064 || (uint16_t)(n - 0x0064) >= 0x001E) return;
  const uint32_t y = (uint16_t)((n - 0x0064) << 1);
  spark_lay(dp, 0x001C, rom16(tg3000_rom(0x81D2E3) + y));
  spark_lay(dp, 0x001C, (uint16_t)(rom16(tg3000_rom(0x81D2E3) + y) - 0x0808));
  if(n & 0x0003) return;
  spark_lay(dp, 0x001C, rom16(tg3000_rom(0x81D323) + y));
  spark_lay(dp, 0x003C, rom16(tg3000_rom(0x81D367) + y));  // (the original tests D+$86 & 3 again: the same)
}

// $0128 = the x of track object $011A: the byte at $7E:8CB3 + entry, the top 8 bits of a
// signed 12-bit value; $012A = 0.
static uint16_t track_object_x(void) {
  wr16(0x012A, 0);
  uint16_t v = (uint16_t)(rd8(0x8CB3 + (uint32_t)rd16(0x011A)) << 4);
  if(v & 0x0800) v |= 0xF000;
  wr16(0x0128, v);
  return v;
}

// TG3000_ROUTINE($83:FA34) track_object_test
bool track_object_test(uint16_t dp) {
  uint16_t v = track_object_x();
  if(rd8(0x8CB5 + (uint32_t)rd16(0x011A)) & 0x30) return track_object_hit_none();
  return track_object_hit(dp, v);
}

// TG3000_ROUTINE($83:FA6A) track_object_bump
void track_object_bump(uint16_t dp) {
  uint16_t d = (uint16_t)(track_object_x() - rd16(dp + 0x06)), kind = rd16(0x011C);
  // the original's CMP then BMI/BPL: the sign of the difference, not a signed compare
  if(!(d & 0x8000)) {
    if(!((uint16_t)(d - bus_rd16(0x8380CE + kind)) & 0x8000)) return;
  } else if((uint16_t)(d - bus_rd16(0x8380CC + kind)) & 0x8000) return;
  if(rd16(dp + 0x1A) != 0) return;
  wr16(dp + 0x7E, 0x0008);
  wr16(dp + 0x1A, 0x0006);
  sound_request_cooldown(dp, 0xFF1D, rd16(0x1EBE), 0x0000);
}

// TG3000_ROUTINE($83:FAD7) track_object_money
bool track_object_money(uint16_t dp) {
  if(!track_object_in_reach(dp)) return false;
  wr16(0x8CB3 + (uint32_t)rd16(0x011A), 0);
  const uint32_t car = rd16(0x1ECC);
  bool carry = false;
  wr16(0x038E + car, bcd_add4(rd16(0x038E + car), 0x4000, &carry));
  wr16(0x0390 + car, bcd_add4(rd16(0x0390 + car), 0x0000, &carry));
  bool refused = sound_request_cooldown(dp, 0xFF19, rd16(0x1EBE), 0x0000);
  wr16(dp + 0x4A, 0x801E);
  wr16(dp + 0x33, 0x0047);
  return refused;
}

static bool variant_2(void) { return (rd8(0x03DC) & 0x0F) == 2; }

// TG3000_ROUTINE($8A:9AB1) variant_lines
void variant_lines(void) { wr16(DP + 0x56, variant_2() ? 0x0004 : 0x0014); }

// TG3000_ROUTINE($8A:98F0) variant_5a
void variant_5a(void) { wr16(DP + 0x5A, variant_2() ? 0x0004 : 0x000A); }

// TG3000_ROUTINE($8A:99BE) variant_66
void variant_66(void) {
  if(variant_2()) wr16(DP + 0x66, 0x0008);
  else slot_end_default();
}

// TG3000_ROUTINE($83:FB15) track_object_count
bool track_object_count(uint16_t dp) {
  if(!track_object_in_reach(dp)) return false;
  if(rd8(dp + 0x4E) == 0x0A) return true;
  wr16(dp + 0x4E, (uint16_t)(rd16(dp + 0x4E) + 1));
  wr16(0x8CB3 + (uint32_t)rd16(0x011A), 0);
  bool refused = sound_request_cooldown(dp, 0xFF19, rd16(0x1EBE), 0x0000);
  wr16(dp + 0x4A, 0x801E);
  wr16(dp + 0x33, 0x004C);
  return refused;
}

static void row_copy(uint16_t a, uint16_t x, uint32_t to) {
  uint16_t from = (uint16_t)(a + bus_rd16(0x8384B1 + (uint32_t)x));  // DB = $83
  for(uint16_t y = 0; y < 0x20; y = (uint16_t)(y + 2), from = (uint16_t)(from + 2))
    wr16(to + y, bus_rd16(0x7F0000 + (uint32_t)from));
}

// TG3000_ROUTINE($85:82D8) row_copy_6a33
void row_copy_6a33(uint16_t a, uint16_t x) { row_copy(a, x, 0x6A33); }

// TG3000_ROUTINE($85:82FA) row_copy_6b33
void row_copy_6b33(uint16_t a, uint16_t x) { row_copy(a, x, 0x6B33); }

// TG3000_ROUTINE($85:831C) track_settings_load
void track_settings_load(void) {
  const uint16_t track = rd16(0x047B);
  const uint16_t x4 = (uint16_t)(track << 2), x2 = (uint16_t)(x4 >> 1), x = (uint16_t)(track << 1);
  wr16(DP + 0x98, bus_rd16(0x84A590 + (uint32_t)x4));
  wr16(DP + 0x9A, bus_rd16(0x84A592 + (uint32_t)x4));
  wr16(DP + 0x9C, bus_rd16(0x84FF59 + (uint32_t)x2));
  wr16(0x1F06, bus_rd16(0x839515 + (uint32_t)x));
  wr16(0x01E4, bus_rd16((rd8(0x039C) ? 0x8395F1 : 0x839583) + (uint32_t)x));
  wr16(0x01E6, bus_rd16((rd8(0x03CB) ? 0x8395F1 : 0x839583) + (uint32_t)x));
  wr16(0x1F34, bus_rd16(0x83965F + (uint32_t)x));
}

// TG3000_ROUTINE($8A:98B4) variant_offsets_add
void variant_offsets_add(void) {
  variant_5a();
  const uint32_t table = variant_2() ? tg3000_rom(0x8A9DB5) : tg3000_rom(0x8A9D8D);
  uint16_t x = 0;
  do {
    const uint16_t y = (uint16_t)(rd8(0x0446 + (uint32_t)x) << 1);
    wr16(0x041C + (uint32_t)y, (uint16_t)(rd16(0x041C + (uint32_t)y) + rom16(table + (uint32_t)(uint16_t)(x << 1))));
    x = (uint16_t)(x + 1);
    wr16(DP + 0x5A, (uint16_t)(rd16(DP + 0x5A) - 1));
  } while(rd16(DP + 0x5A) != 0);
}

// TG3000_ROUTINE($85:9D7B) track_map_load
uint16_t track_map_load(uint16_t dp, uint16_t* end) {
  if((bus_rd16(0x85A439 + (uint32_t)rd16(0x047B)) & 0x8000) && rd8(0x039C)) {
    for(uint32_t x = 0; x < 0x1040; x += 2) wr16(0x6C33 + x, 0x3FFF);
    return 0;
  }
  const uint32_t map = tg3000_rom(0x8C95E3);
  return decompress(dp, (uint8_t)(map >> 16), (uint16_t)map, 0x7E, 0x6C33, end);
}

// TG3000_ROUTINE($82:A954) track_segments_load
void track_segments_load(uint16_t dp) {
  uint16_t end;
  const uint32_t segs = tg3000_rom(0x9A8000);
  decompress(dp, (uint8_t)(segs >> 16), (uint16_t)segs, 0x7F, 0x0000, &end);
  const uint16_t t = (uint16_t)(rd16(0x047B) << 1);
  uint16_t from = bus_rd16(0x859FAA + (uint32_t)t), to = 0x4F31;
  const uint16_t n = bus_rd16(0x85A008 + (uint32_t)t);
  for(uint32_t i = 0; i < (n ? n : 0x10000u); i++) {  // MVN $7F to $7E, a byte at a time
    wr8(to, rd8(0x10000 + (uint32_t)from));
    from = (uint16_t)(from + 1);
    to = (uint16_t)(to + 1);
  }
  const uint16_t count = (uint16_t)(n >> 2);
  for(uint32_t field = 0; field < 4; field += 2) {
    uint16_t sum = 0;
    for(uint16_t k = 0, x = 0; k < count; k++, x = (uint16_t)(x + 4)) {
      sum = (uint16_t)(sum + rd16(0x4F31 + field + x));
      wr16(0x4F31 + field + x, sum);
    }
  }
}

// TG3000_ROUTINE($8A:B0E1) variant_flags_apply
bool variant_flags_apply(void) {
  bool carry;
  wr16(0x1528, (uint16_t)((rd16(0x1528) & 0xFFC3) | lsr_n((uint16_t)(rd16(0x03DC) & 0x0400), 8, &carry)));
  wr16(0x1526, (uint16_t)((rd16(0x1526) & 0xFFC3) | lsr_n((uint16_t)(rd16(0x03DC) & 0x0300), 6, &carry)));
  return carry;
}

// TG3000_ROUTINE($82:A1D3) track_backdrop_load
void track_backdrop_load(uint16_t dp) {
  uint16_t end;
  decompress(dp, 0x98, 0x9FEB, 0x7F, 0x0000, &end);
  const uint16_t k = (uint16_t)(bus_rd8(0x84A66C + (uint32_t)rd16(0x047B)) << 2);
  wr16(0x1F28, bus_rd16(0x85A33A + (uint32_t)k));
  wr16(0x1F2A, bus_rd16(0x85A33C + (uint32_t)k));
  const uint32_t x = (uint16_t)(k << 1);
  const uint16_t map1 = bus_rd16(0x85A34A + x), map2 = bus_rd16(0x85A34C + x);
  wr16(dp + 0x14, 0x007F);
  upload_vram_now(0x3800, 0x7F, bus_rd16(0x85A346 + x), bus_rd16(0x85A348 + x));
  wr16(dp + 0x14, 0x007F);
  upload_vram_now(0x3000, 0x7F, map1, 0x0600);
  wr16(dp + 0x14, 0x007F);
  upload_vram_now(0x3400, 0x7F, map2, 0x0600);
  uint16_t at = map1;
  for(int i = 0; i < 0x600; i++, at = (uint16_t)(at + 2))
    wr16(0x10000 + (uint32_t)at, (uint16_t)((rd16(0x10000 + (uint32_t)at) & 0xDFFF) + 0x0400));
  wr16(dp + 0x14, 0x007F);
  upload_vram_now(0x7400, 0x7F, map1, 0x0600);
  wr16(dp + 0x14, 0x007F);
  upload_vram_now(0x7800, 0x7F, map2, 0x0600);
}

// TG3000_ROUTINE($84:A41B) track_next
uint16_t track_next(void) {
  uint32_t list;
  switch(rd16(0x03DC) & 0x0300) {
    case 0x0100: list = tg3000_rom(0x8ACADE); break;
    case 0x0200: list = tg3000_rom(0x8ACB01); break;
    default:     list = tg3000_rom(0x8ACAC4); break;
  }
  uint16_t x = 0;
  while(bus_rd8(list + x) != rd16(0x0444)) x = (uint16_t)(x + 1);  // a 16-bit compare
  x = (uint16_t)(x + 1);
  wr16(0x0444, bus_rd8(list + x));
  return x;
}

// TG3000_ROUTINE($82:AF33) track_objects_stream
void track_objects_stream(void) {
  wr16(0x45EC, 0x0140);
  uint16_t x = rd16(DP + 0xA0);
  if(rd16(0x0226) < rd16(0x5B91 + (uint32_t)x)) return;  // never run
  for(;;) {
    const uint16_t kind = rd16(0x5B94 + (uint32_t)x), slot = rd8(0x5B93 + (uint32_t)x);
    if(kind == 0) {
      wr16(0x45EC, (uint16_t)(slot << 1));
    } else {
      const bool high = (kind & 0xFF00) != 0;
      const uint16_t t = bus_rd16((high ? 0x86AC36 : 0x86AE36) + (uint32_t)(uint16_t)(kind << 1));
      if(!t) {
        x = (uint16_t)(kind << 1);  // the quirk: the original moves on from X = 2 * kind here
      } else {
        wr16(DP + 0x14, bus_rd16((high ? 0x860022 : 0x86001E) + (uint32_t)t));
        wr16(DP + 0x16, bus_rd16((high ? 0x860024 : 0x860020) + (uint32_t)t));
        const uint16_t base = bus_rd16(0x860000 + (uint32_t)t);
        wr16(DP + 0x14, (uint16_t)(rd16(0x6591 + (uint32_t)base) + rd16(DP + 0x14)));
        wr16(DP + 0x18, (uint16_t)(slot << 5));
        wr16(DP + 0x1A, (uint16_t)(slot << 1));
        // the kinds with a high byte keep their slots in another table
        wr16((high ? 0x495C : 0x45EC) + (uint32_t)(uint16_t)((kind & 0x00FF) << 1), rd16(DP + 0x1A));
        const uint16_t src = rd16(DP + 0x14);
        wr16(DP + 0x14, 0x007F);
        upload_vram_now(rd16(DP + 0x18), 0x7F, src, rd16(DP + 0x16));
      }
    }
    x = (uint16_t)(x + 5);
    wr16(DP + 0xA0, x);
    if(rd16(0x0226) < rd16(0x5B91 + (uint32_t)x)) return;
  }
}

// TG3000_ROUTINE($8A:C2DD) track_snap
uint16_t track_snap(bool* overflow) {
  uint32_t list;
  switch(rd16(0x03DC) & 0x0300) {
    case 0x0100: list = tg3000_rom(0x8ACADE); break;
    case 0x0200: list = tg3000_rom(0x8ACB01); break;
    default:     list = tg3000_rom(0x8ACAC4); break;
  }
  uint16_t x = 0;
  for(;;) {
    const uint16_t d = (uint16_t)(bus_rd8(list + x) - rd16(0x0444));
    if(d == 0 || !(d & 0x8000)) break;
    x = (uint16_t)(x + 1);
    money_skip_bonus(overflow);
  }
  wr16(0x0444, bus_rd8(list + x));
  return x;
}

// The row's track object, by its kind (the handler table at $81:7FFE + 2 * kind).
static void track_row_object(uint16_t kind) {
  if(code_us(0x81, bus_rd16((tg3000_rom(0x818000) - 2) + (uint32_t)(uint16_t)(kind << 1))) == 0xE7DA) track_entry_bounds();
  else far_7fff_4();
}

// `v` moved toward the limit: kept while v - limit is negative, else the limit.
static uint16_t row_clip(uint16_t v, uint16_t limit) { return ((uint16_t)(v - limit) & 0x8000) ? v : limit; }

// TG3000_ROUTINE($81:E631) track_rows_build
void track_rows_build(void) {
  const uint16_t n = rd16(0x019A);
  wr16(DP + 0x1E, (uint16_t)(n << 1));
  // ASL, ASL, SBC #3: the carry of the second shift (bit 14 of n) is the SBC's
  wr16(DP + 0x14, (uint16_t)((n << 2) - 3 - ((n & 0x4000) ? 0 : 1)));
  wr16(DP + 0x16, 0xC001);
  wr16(DP + 0x1A, 0xC001);
  wr16(DP + 0x18, 0x3FFF);
  wr16(DP + 0x1C, 0x3FFF);
  const int16_t first = (int16_t)((((uint16_t)(n << 2) >> 8) & 0x00FF) - 1);
  wr16(DP + 0x2A, (uint16_t)((uint16_t)dsp4_multiply(first, 10) + rd16(DP + 0x98)));
  wr16(DP + 0x30, 0x0040);
  wr16(DP + 0x20, 0x00DB);
  wr16(DP + 0x22, 0x00DB);
  uint16_t x;
  do {
    const uint16_t y = bus_rd16(0x840004 + (uint32_t)rd16(DP + 0x2A)) == tg3000_rom16(0x85F8F3) ? 2 : 0;
    wr16(DP + 0x20, rd16(0x1F28 + (uint32_t)y));
    wr16(DP + 0x22, rd16(0x1F28 + (uint32_t)y));
    wr16(DP + 0x30, (uint16_t)(rd16(DP + 0x30) - 1));
    if(rd16(DP + 0x30) == 0) {
      wr16(DP + 0x2A, (uint16_t)(rd16(DP + 0x2A) - 0x000A));
      wr16(DP + 0x30, 0x0040);
    }
    wr16(DP + 0x16, (uint16_t)-row_clip((uint16_t)(0x0020 - rd16(DP + 0x16)), rd16(DP + 0x20)));
    wr16(DP + 0x18, row_clip((uint16_t)(rd16(DP + 0x18) + 0x0008), rd16(DP + 0x20)));
    wr16(DP + 0x1A, (uint16_t)-row_clip((uint16_t)(0x0008 - rd16(DP + 0x1A)), rd16(DP + 0x22)));
    wr16(DP + 0x1C, row_clip((uint16_t)(rd16(DP + 0x1C) + 0x0020), rd16(DP + 0x22)));
    const uint16_t kind = rd8(0x8CB4 + (uint32_t)rd16(DP + 0x14));
    if(kind) {
      track_row_object(kind);
      wr16(DP + 0x28, (uint16_t)(rd16(DP + 0x18) - rd16(DP + 0x26)));
      if((uint16_t)((uint16_t)(rd16(DP + 0x24) - rd16(DP + 0x16)) - rd16(DP + 0x28)) & 0x8000) {
        if((uint16_t)(rd16(DP + 0x16) - rd16(DP + 0x26)) & 0x8000) wr16(DP + 0x16, rd16(DP + 0x26));
      } else if((uint16_t)(rd16(DP + 0x24) - rd16(DP + 0x18)) & 0x8000) {
        wr16(DP + 0x18, rd16(DP + 0x24));
      }
    }
    const int16_t edge[4] = {(int16_t)rd16(DP + 0x16), (int16_t)rd16(DP + 0x18), (int16_t)rd16(DP + 0x1A),
                             (int16_t)rd16(DP + 0x1C)};
    uint16_t a = dsp4_row(edge);
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) - 4));
    x = rd16(DP + 0x1E);
    wr16(DP + 0x28, a);
    if(a & 0x8000) {
      a = (uint16_t)(a + 0x1000);
      wr16(DP + 0x28, a);
    }
    if(a & 0x0800) {
      wr16(DP + 0x24, (uint16_t)(a & 0xF0FF));
      a = (uint16_t)(((rd16(DP + 0x28) + 0x0100) & 0x0F00) | rd16(DP + 0x24));
      wr16(DP + 0x28, a);
    }
    if(a & 0x0080) {
      wr16(DP + 0x24, (uint16_t)(a & 0xFF0F));
      a = (uint16_t)(((rd16(DP + 0x28) + 0x0010) & 0x00F0) | rd16(DP + 0x24));
      wr16(DP + 0x28, a);
    }
    if(a & 0x0008) {  // never run; it leaves D+$28 as it was
      wr16(DP + 0x24, (uint16_t)(a & 0xFFF0));
      a = (uint16_t)(((rd16(DP + 0x28) + 0x0001) & 0x000F) | rd16(DP + 0x24));
    }
    wr16(0xD1B1 + (uint32_t)x, a);
    x = (uint16_t)(x - 2);
    wr16(DP + 0x1E, x);
  } while(x != 0);
  const uint16_t to = (uint16_t)((n << 1) + 0xD1B3);
  for(uint16_t i = 0; i < 0x10; i++) wr8((uint16_t)(to + i), rd8((uint16_t)(0xD1B3 + i)));  // MVN, upwards
}

// TG3000_ROUTINE($82:ADC2) track_block_triple
void track_block_triple(uint16_t dp) {
  uint16_t end;
  decompress(dp, 0x99, 0x97E4, 0x7F, 0x0000, &end);
  const uint16_t from = (uint16_t)dsp4_multiply((int16_t)rd16(0x047B), 0x0190);
  for(uint16_t i = 0; i < 0x0190; i++) wr8(0x217C + (uint32_t)i, rd8(0x10000 + (uint32_t)(uint16_t)(from + i)));
  for(uint16_t i = 0; i < 0x0190; i++) wr8(0x230C + (uint32_t)i, rd8(0x217C + (uint32_t)i));
  for(uint16_t i = 0; i < 0x0190; i++) wr8(0x249C + (uint32_t)i, rd8(0x217C + (uint32_t)i));
}

// TG3000_ROUTINE($82:A672) track_palettes_load
void track_palettes_load(uint16_t dp) {
  uint16_t end;
  const uint32_t pals = tg3000_rom(0x88929A);
  decompress(dp, (uint8_t)(pals >> 16), (uint16_t)pals, 0x7F, 0x0000, &end);
  const uint16_t first = (uint16_t)dsp4_multiply((int16_t)rd16(0x047B), 0x00E0);
  uint16_t from1 = first, from2 = first, pick1 = 0, pick2 = 0;
  const uint16_t e4 = rd16(0x01E4);
  if(!(e4 & 0x8000) && e4 != 0) pick1 = pick2 = 0x0070;
  if(bus_rd16(0x839583 + (uint32_t)(uint16_t)(rd16(0x047B) << 1)) == 0) {
    if(rd8(0x039C)) {
      from1 = (uint16_t)(from1 + 0x70);
      pick1 = 0x00E0;
    }
    if(rd8(0x03CB)) {  // never run
      from2 = (uint16_t)(from2 + 0x70);
      pick2 = 0x00E0;
    }
  }
  for(uint32_t row = 0, y = 0; row < 7; row++, y += 0x20) {
    // the original keeps each source in D+$16/$1A/$18/$1C, written back after its row
    palette_row(&from1, &pick1, 0x6A55 + y);
    palette_row(&from2, &pick2, 0x6B55 + y);
  }
  wr16(dp + 0x16, from1);
  wr16(dp + 0x1A, from2);
  wr16(dp + 0x18, pick1);
  wr16(dp + 0x1C, pick2);
  wr16(dp + 0x14, 0);
}

// TG3000_ROUTINE($83:FC65) track_object_test_sides
bool track_object_test_sides(uint16_t dp) {
  const uint16_t x = track_object_x();
  const uint16_t sel = (uint16_t)((rd8(0x8CB5 + (uint32_t)rd16(0x011A)) & 0x30) >> 4);
  if(sel == 1) {
    if(track_object_hit(dp, x) || track_object_hit_none()) return true;
    wr16(0x0128, (uint16_t)-x);
    return track_object_hit(dp, (uint16_t)-x) || track_object_hit_none();
  }
  // x, -x, -x - $80, x + $80: each step works on $0128
  for(int step = 0; step < 4; step++) {
    if(step == 1 || step == 3) wr16(0x0128, (uint16_t)-rd16(0x0128));
    if(step == 2) wr16(0x0128, (uint16_t)(rd16(0x0128) - 0x0080));
    const bool hit = sel == 2 ? track_object_hit_none() : track_object_hit(dp, rd16(0x0128));
    if(hit) return true;
  }
  return false;
}

// A palette row: 16 bytes from $86:`from` to `to` (MVN).
static void scenery_row(uint16_t from, uint16_t to) {
  for(uint16_t i = 0; i < 0x10; i++) wr8((uint16_t)(to + i), bus_rd8(0x860000 + (uint32_t)(uint16_t)(from + i)));
}

// A block of `rows` x `cols` words copied from $7F:`from` to the map at $7F:`at` (rows $40
// bytes apart), each plus D+$84 with the carry of the add before (one CLC first).
static void scenery_block(uint16_t dp, uint16_t from, uint16_t at, int rows, int cols) {
  uint32_t carry = 0;
  for(int r = 0; r < rows; r++)
    for(int c = 0; c < cols; c++) {
      const uint32_t sum = (uint32_t)rd16(0x10000 + (uint32_t)from) + rd16(dp + 0x84) + carry;
      carry = sum >> 16;
      wr16(0x10000 + (uint32_t)(uint16_t)(at + r * 0x40 + c * 2), (uint16_t)sum);
      from = (uint16_t)(from + 2);
    }
}

// TG3000_ROUTINE($80:DCBB) scenery_build
void scenery_build(uint16_t dp) {
  uint16_t y = bus_rd16(tg3000_rom(0x81C3D0) + (uint32_t)(uint16_t)(bus_rd8(0x84A240 + (uint32_t)rd16(0x0444)) << 1));
  wr16(dp + 0x7C, 0x8000);
  wr16(dp + 0x7E, 0x2002);
  wr16(dp + 0x7A, 0x000F);
  wr16(dp + 0x80, 0x000A);
  wr16(dp + 0x82, 0);
  wr16(dp + 0x86, 0);
  wr16(dp + 0x88, 0x0001);
  for(;; y = (uint16_t)(y + 0x0E)) {
    const uint32_t rec = tg3000_rom(0x81C3E8) - 0xC3E8 + y;  // (the fields by their USA operands)
    const uint16_t kind = bus_rd16(rec + 0xC3E8);
    if(kind == 0) break;
    const uint16_t column = bus_rd16(rec + 0xC3EA);
    uint16_t x = rd16(dp + 0x86);
    wr16(0x0882 + (uint32_t)x, (uint16_t)(kind & 0x7FFF));
    wr16(0x0884 + (uint32_t)x, (uint16_t)((uint16_t)(column << 3) + bus_rd16(tg3000_rom(0x81CAE2) + (uint32_t)(kind & 0x7FFF))));
    wr16(dp + 0x86, (uint16_t)(x + 4));
    if(kind & 0x8000) {
      if(!(rd16(dp + 0x88) & rd16(0x036A))) {
        x = rd16(dp + 0x82);
        wr16(0x0802 + (uint32_t)x, (uint16_t)(kind & 0x7FFF));
        wr16(0x0804 + (uint32_t)x, (uint16_t)((uint16_t)(column << 3) + bus_rd16(tg3000_rom(0x81CAE2) + (uint32_t)(kind & 0x7FFF))));
        wr16(0x0806 + (uint32_t)x, bus_rd16(rec + 0xC3F4));
        wr16(0x0808 + (uint32_t)x, rd16(dp + 0x88));
        wr16(dp + 0x82, (uint16_t)(x + 8));
      }
      wr16(dp + 0x88, (uint16_t)(rd16(dp + 0x88) << 1));
    }
    const uint16_t k = (uint16_t)(kind & 0x7FFF);
    if(k == 0) break;  // the table's first handler is the end
    if(k == 2) {
      const uint16_t v = (uint16_t)(column << 1);
      uint16_t at = (uint16_t)(v + (v < 0x40 ? 0xB250 : 0xCED0));  // the first: never run
      uint16_t w = 0x11DC;
      for(int r = 0; r < 6; r++)
        for(int c = 0; c < 6; c++) wr16(0x10000 + (uint32_t)(uint16_t)(at + r * 0x40 + c * 2), w++);
      wr16(0x0706, (uint16_t)(column << 3));
      wr16(0x0700, bus_rd16(rec + 0xC3F0));
      wr16(0x0702, 0);
      const uint16_t pal = bus_rd16(rec + 0xC3EC);
      for(uint16_t i = 0; i < 0x20; i++) wr8((uint16_t)(0x0580 + i), bus_rd8(0x860000 + (uint32_t)(uint16_t)(pal + i)));
      for(uint16_t i = 0; i < 0x10; i++) wr8((uint16_t)(0x0680 + i), bus_rd8(tg3000_rom(0x86DAC9) + i));
      continue;
    }
    static const uint16_t from[4][2] = {{0xBC50, 0xBC70}, {0xBC90, 0xBCB0}, {0xBCD0, 0xBCE8}, {0xBD00, 0xBD08}};
    const uint16_t a7a = rd16(dp + 0x7A);
    wr16(dp + 0x84, (uint16_t)(((a7a << 1) & 0x001C) << 8));
    const uint16_t src = from[k / 2 - 2][a7a & 1];
    const uint16_t at = scenery_column_address(column);
    if(k == 4 || k == 6) scenery_block(dp, src, at, 4, 4);
    else if(k == 8) scenery_block(dp, src, at, 4, 3);
    else scenery_block(dp, src, (uint16_t)(at + 0x40), 2, 2);
    const uint16_t row = (uint16_t)((uint16_t)(rd16(dp + 0x7A) << 4) + 0x0500);
    wr16(dp + 0x84, row);
    scenery_row(bus_rd16(rec + 0xC3EC), row);
    scenery_row(bus_rd16(rec + 0xC3F2), (uint16_t)(row + 0x0100));
    uint16_t end;
    const uint16_t len = decompress_near(dp, 0x91, bus_rd16(rec + 0xC3EE), 0x7E, rd16(dp + 0x7C), &end);
    wr16(dp + 0x7C, (uint16_t)(len + rd16(dp + 0x7C)));
    const uint16_t v = (uint16_t)(column << 1);
    const uint16_t mx = (uint16_t)(v + (v < 0x40 ? 0x1310 : 0x19D0));
    uint16_t w = rd16(dp + 0x7E);
    for(int r = 0; r < 4; r++)
      for(int c = 0; c < 4; c++) wr16(0x1AE40 + (uint32_t)(uint16_t)(mx + r * 0x40 + c * 2), w++);
    wr16(dp + 0x7E, w);
    x = rd16(dp + 0x80);
    wr16(0x0700 + (uint32_t)x, bus_rd16(rec + 0xC3F0));
    wr16(0x0702 + (uint32_t)x, 0);
    wr16(0x0704 + (uint32_t)x, bus_rd16(tg3000_rom(0x81C2DA) + (uint32_t)(uint16_t)(((rd16(dp + 0x7A) & 1) | kind) << 1)));
    wr16(0x0706 + (uint32_t)x, (uint16_t)(column << 3));
    wr16(0x0708 + (uint32_t)x, (uint16_t)((rd16(dp + 0x7A) << 8) & 0xFE00));
    wr16(0x070A + (uint32_t)x, 0);
    wr16(dp + 0x80, (uint16_t)(x + 0x0A));
    wr16(dp + 0x7A, (uint16_t)(rd16(dp + 0x7A) - 1));
  }
  wr16(0x0800, rd16(dp + 0x82));
  wr16(0x0880, rd16(dp + 0x86));
}

// TG3000_ROUTINE($85:8000) track_tiles_load
void track_tiles_load(uint16_t track) {
  const uint16_t k = bus_rd8(0x838410 + (uint32_t)track);
  const uint16_t y = (uint16_t)(bus_rd16(0x838447 + (uint32_t)k) << 1);
  const uint16_t banks = bus_rd16(0x838597 + (uint32_t)y);
  uint16_t end;
  decompress(DP, (uint8_t)banks, bus_rd16(0x838585 + (uint32_t)y), (uint8_t)(banks >> 8), 0x0000, &end);
  static const uint16_t offsets[4][5] = {
    {0x0420, 0x0020, 0x0220, 0x0020, 0x0220},
    {0x0820, 0x0020, 0x0220, 0x0420, 0x0620},
    {0x0440, 0x0040, 0x0240, 0x0040, 0x0240},
    {0x0840, 0x0040, 0x0240, 0x0440, 0x0640},
  };
  const uint16_t handler = code_us(0x85, bus_rd16(tg3000_rom(0x858025) + (uint32_t)(uint16_t)(rd16(0x047B) << 1)));
  const int layout = handler == 0x8093 ? 0 : handler == 0x80C5 ? 1 : handler == 0x80F7 ? 2 : 3;
  if(layout & 1) wr16(0x1F33, (uint16_t)(rd16(0x1F33) | 0x0080));
  else wr16(0x1F33, (uint16_t)(rd16(0x1F33) & ~0x0080));
  const uint16_t* o = offsets[layout];
  tiles_planar_upload_5fe0(o[0], k);
  upload_tiles_3300(k, o[1]);
  upload_tiles_3700(k, o[2]);
  upload_tiles_7700(k, o[3]);
  upload_tiles_7b00(k, o[4]);
  const bool rows = layout >= 2;
  row_copy_6a33((rows && rd8(0x039C)) ? 0x0020 : 0, k);  // the fourth layout's: never run
  row_copy_6b33((rows && rd8(0x03CB)) ? 0x0020 : 0, k);  // never run
}

// TG3000_ROUTINE($8A:8BC2) track_tiles_preview
void track_tiles_preview(uint16_t track) {
  const uint16_t k = bus_rd8(0x838410 + (uint32_t)track);
  const uint16_t y = (uint16_t)(bus_rd16(0x838447 + (uint32_t)k) << 1);
  const uint16_t banks = bus_rd16(0x838597 + (uint32_t)y);
  uint16_t end;
  decompress(DP, (uint8_t)banks, bus_rd16(0x838585 + (uint32_t)y), (uint8_t)(banks >> 8), 0x0000, &end);
  static const uint16_t offsets[4][3] = {
    {0x0420, 0x0000, 0x0200}, {0x0820, 0x0000, 0x0200}, {0x0440, 0x0020, 0x0220}, {0x0840, 0x0020, 0x0220},
  };
  const uint16_t handler = code_us(0x8A, bus_rd16(tg3000_rom(0x8A8BED) + (uint32_t)(uint16_t)(rd16(0x0444) << 1)));
  const uint16_t* o = offsets[handler == 0x8C5B ? 0 : handler == 0x8C72 ? 1 : handler == 0x8C89 ? 2 : 3];
  tiles_planar_upload(o[0], k);
  upload_tiles_c280(k, o[1]);
  upload_tiles_c680(k, o[2]);
  palette_load_70(k);
}
static const RoadShift shift1 = {
  .mid = 0x020B, .rows = 0x3DEC, .flags = 0x3D6C, .bytes = 0x3AEF, .out = 0x020A, .car = 0x1EF4,
  .base = 0x1EC2, .shiftFlags = 0x1E66, .steer = 0x01CE, .at = 0x0204, .at0 = 0x0200, .place = 0x0206,
};

// The road shift's front ($82:F1C1, $82:EFDA): D+$22 = the record's middle word ($020B); the
// 32-bit sum of the two DSP-4 multiplies, negated into $020A:$020C; D+$24 = -$1EF6.
static void road_shift_front(const RoadShift* r) {
  wr16(DP + 0x22, rd16(r->mid));
  const uint32_t x = rd16(DP + 0x16);
  const uint16_t near = rd16(r->rows + x), mid = rd16(r->rows + 2 + x);
  int32_t p = dsp4_multiply((int16_t)(uint16_t)((uint16_t)(mid - near) << 2),
                            (int16_t)(uint16_t)((uint16_t)(0x8000 - rd16(DP + 0x14)) >> 1));
  wr16(DP + 0x1A, (uint16_t)p);
  wr16(DP + 0x1C, (uint16_t)((uint32_t)p >> 16));
  uint16_t width;
  const uint16_t flags = rd16(r->flags + x);
  if((flags & 0x8000) && !(flags & 0x0002))
    width = (uint16_t)(mid - (uint16_t)(int16_t)(int8_t)rd8(r->bytes + x) - near);
  else
    width = (uint16_t)(rd16(r->rows + 4 + x) - mid);
  p = dsp4_multiply((int16_t)(uint16_t)(width << 1), (int16_t)rd16(DP + 0x14));
  const uint32_t lo = (uint32_t)rd16(DP + 0x1A) + (uint16_t)p;
  wr16(DP + 0x1A, (uint16_t)lo);
  wr16(DP + 0x1C, (uint16_t)(rd16(DP + 0x1C) + (uint16_t)((uint32_t)p >> 16) + (lo >> 16)));
  const uint32_t sum = (uint32_t)rd16(DP + 0x1A) | (uint32_t)rd16(DP + 0x1C) << 16;
  wr16(r->out, (uint16_t)-sum);
  wr16(r->out + 2, (uint16_t)((uint32_t)-sum >> 16));
  wr16(DP + 0x24, (uint16_t)-rd16(r->car + 2));
}

// The car's offset D+$1E:$20 = $1EF4:$1EF6 less $1EC2:$1EC4.
static void road_shift_offset(const RoadShift* r) {
  const uint32_t off = ((uint32_t)rd16(r->car) | (uint32_t)rd16(r->car + 2) << 16) -
                       ((uint32_t)rd16(r->base) | (uint32_t)rd16(r->base + 2) << 16);
  wr16(DP + 0x1E, (uint16_t)off);
  wr16(DP + 0x20, (uint16_t)(off >> 16));
}

// The road shift's tail: $01CE gains D+$22 less the new $020B; $0204:$0206 lose the offset,
// are copied to $0200:$0202 and added to $1EF4:$1EF6.
static void road_shift_move(const RoadShift* r) {
  wr16(r->steer, (uint16_t)(rd16(DP + 0x22) - rd16(r->mid) + rd16(r->steer)));
  const uint32_t at = ((uint32_t)rd16(r->at) | (uint32_t)rd16(r->at + 2) << 16) -
                      ((uint32_t)rd16(DP + 0x1E) | (uint32_t)rd16(DP + 0x20) << 16);
  wr16(r->at, (uint16_t)at);
  wr16(r->at + 2, (uint16_t)(at >> 16));
  wr16(r->at0, (uint16_t)at);
  wr16(r->at0 + 2, (uint16_t)(at >> 16));
  const uint32_t car = ((uint32_t)rd16(r->car) | (uint32_t)rd16(r->car + 2) << 16) + at;
  wr16(r->car, (uint16_t)car);
  wr16(r->car + 2, (uint16_t)(car >> 16));
}

// The apply ($82:F1C1; mode 1's player 2's copy, $82:F95D, port request AC): the front, then the
// offset ($1E66 bit 15) or none ($020C cleared), then the move.
void road_shift_apply_for(const RoadShift* r) {
  road_shift_front(r);
  if(!(rd16(r->shiftFlags) & 0x8000)) {
    wr16(r->out + 2, 0);
    wr16(DP + 0x1E, 0);
    wr16(DP + 0x20, 0);
  } else {
    road_shift_offset(r);
  }
  road_shift_move(r);
}

// TG3000_ROUTINE($82:F1C1) road_shift_apply
void road_shift_apply(void) { road_shift_apply_for(&shift1); }

// The settle ($82:EFDA; mode 1's player 2's copy, $82:F772).
void road_shift_settle_for(const RoadShift* r) {
  road_shift_front(r);
  uint16_t s24 = rd16(DP + 0x24);
  const uint16_t a206 = rd16(r->place);
  uint16_t v;
  if((a206 ^ s24) & 0x8000) goto zero;
  if(!(((uint16_t)(a206 - s24) ^ s24) & 0x8000)) goto snap;
  {
    uint16_t v26 = a206;
    if(a206 & 0x8000) {
      s24 = (uint16_t)-s24;
      wr16(DP + 0x24, s24);
      v26 = (uint16_t)-a206;
    }
    wr16(DP + 0x26, v26);
    if(!((uint16_t)(s24 - 0x0100) & 0x8000)) {
      const uint16_t a = (uint16_t)-(uint16_t)((s24 >> 1) - v26);
      if(!((uint16_t)(a - 0x0080) & 0x8000)) goto snap;
      if((uint16_t)(a - 0xFF80) & 0x8000) goto zero;
      v = (uint16_t)(a + 0x0080);
    } else {
      // the fraction remainder * 256 / s, on the CPU divider ($FFFF and the dividend kept
      // as the remainder for a divisor of 0)
      const uint8_t d = (uint8_t)s24;
      const uint16_t r = d ? (uint16_t)(v26 % d) : v26;
      const uint16_t r8 = (uint16_t)(r << 8 | r >> 8);
      v = d ? (uint16_t)(r8 / d) : 0xFFFF;
    }
  }
  wr16(DP + 0x28, v);
  {
    int32_t p = dsp4_multiply((int16_t)v, (int16_t)rd16(r->out + 2));
    wr16(DP + 0x24, (uint16_t)p);
    wr16(DP + 0x26, (uint16_t)((uint32_t)p >> 16));
    wr16(r->out + 2, rd16(DP + 0x25));
    p = dsp4_multiply((int16_t)v, (int16_t)(uint16_t)(rd16(r->car + 2) - rd16(r->base + 2)));
    wr16(DP + 0x24, (uint16_t)p);
    wr16(DP + 0x26, (uint16_t)((uint32_t)p >> 16));
    wr16(DP + 0x1E, (uint16_t)(rd16(DP + 0x23) & 0xFF00));
    wr16(DP + 0x20, rd16(DP + 0x25));
  }
  road_shift_move(r);
  return;
zero:
  wr16(r->out + 2, 0);
  wr16(DP + 0x1E, 0);
  wr16(DP + 0x20, 0);
  wr16(r->shiftFlags, (uint16_t)(rd16(r->shiftFlags) & ~0x8000));
  road_shift_move(r);
  return;
snap:
  wr16(DP + 0x1E, rd16(r->car));
  wr16(DP + 0x20, rd16(r->car + 2));
  wr16(r->shiftFlags, (uint16_t)(rd16(r->shiftFlags) | 0x8000));
  road_shift_offset(r);
  road_shift_move(r);
}

// TG3000_ROUTINE($82:EFDA) road_shift_settle
void road_shift_settle(void) { road_shift_settle_for(&shift1); }

// TG3000_ROUTINE($83:FB4A) track_object_random
void track_object_random(uint16_t dp) {
  if(!track_object_in_reach(dp)) return;
  wr16(0x8CB3 + (uint32_t)rd16(0x011A), 0);
  sound_request_cooldown(dp, 0xFF19, rd16(0x1EBE), 0x0000);
  wr16(dp + 0x4A, 0x801E);
  const uint32_t car = rd16(0x1ECC);
  uint16_t lo = 0, hi = 0, shown = 0;
  switch(code_us(0x83, bus_rd16(tg3000_rom(0x83FB76) + (uint32_t)(rng_next_long(0) & 0x001E)))) {
    case 0xFBA8: lo = 0x4000; shown = 0x0047; break;
    case 0xFBC0: lo = 0x1000; shown = 0x0048; break;
    case 0xFBB4: hi = 0x0001; shown = 0x004D; break;
    case 0xFB96:
      if((rd16(dp + 0x4E) & 0x00FF) == 10) return;
      wr16(dp + 0x4E, (uint16_t)(rd16(dp + 0x4E) + 1));
      wr16(dp + 0x33, 0x004C);
      return;
    case 0xFBE2:
      wr16(dp + 0x58, 0x0028);
      wr16(dp + 0x56, 0xFFFF);
      wr16(dp + 0x33, 0x004A);
      return;
    case 0xFBF2:
      wr16(dp + 0x5A, 0);
      wr16(dp + 0x33, 0x004B);
      return;
    default:  // $FBFA
      wr16(dp + 0x48, 0x0300);
      wr16(dp + 0x33, 0x004E);
      return;
  }
  wr16(dp + 0x33, shown);
  bool carry = false;
  wr16(0x038E + car, bcd_add4(rd16(0x038E + car), lo, &carry));
  wr16(0x0390 + car, bcd_add4(rd16(0x0390 + car), hi, &carry));
}

// One track object's handler, by its kind's entry in the table at $83:7FFE (kinds 1-104;
// those whose entry is 0 never occur).
void track_object_run(uint16_t dp, uint16_t kind) {
  switch(code_us(0x83, bus_rd16((tg3000_rom(0x838000) - 2) + 2u * kind))) {
    case 0xFA34: track_object_test(dp); break;
    case 0xFC65: track_object_test_sides(dp); break;
    case 0xFA32: clc_83FA32(); break;
    case 0xFB15: track_object_count(dp); break;
    case 0xFAD7: track_object_money(dp); break;
    case 0xFB4A: track_object_random(dp); break;
    case 0xFA6A: track_object_bump(dp); break;
    case 0xFD26: car_set_53(dp, 1); break;
    case 0xFD31: car_set_53(dp, 2); break;
    case 0xFD5D: car_set_53(dp, 3); break;
    case 0xFD3C: car_clear_53(dp); break;
    case 0xFD45: car_object_mark(dp); break;
    case 0xFD68: car_object_stop(dp); break;
    default: break;
  }
}

// The player's place against a segment's start: $0226 + 2 - start - 1 (+1 when $0226 + 2
// wrapped: the carry of the original's ADC #2 feeds its SBC).
uint16_t segment_gap(uint32_t seg) {
  const uint32_t a = (uint32_t)rd16(0x0226) + 2;
  return (uint16_t)(a - bus_rd16(0x840000 + seg) - 1 + (a >> 16));
}

// The player's place against a segment's start (see segment_gap).
static uint16_t segment_gap_of(const SegmentPlayer* p, uint32_t seg) {
  const uint32_t a = (uint32_t)rd16(p->place) + 2;
  return (uint16_t)(a - bus_rd16(0x840000 + seg) - 1 + (a >> 16));
}

void segment_step(const SegmentPlayer* p) {
  wr16(DP + 0x2A, 0);
  if(rd16(p->place) >= rd16(p->jumpAt)) {
    wr16(p->place, (uint16_t)(rd16(p->jumpBy) + rd16(p->place)));
    wr16(p->place2, (uint16_t)(rd16(p->jumpBy) + rd16(p->place2)));
    const uint32_t x = (uint16_t)(rd16(p->jumpAt) << 1) & 0x003E;
    const uint16_t d = (uint16_t)(rd16(p->rows + 2 + x) - rd16(p->rows + 4 + x));
    const uint16_t v = (uint16_t)(d + rd16(p->rows + 2 + x));
    wr16(p->rows + x, v);
    wr16(p->rows2 + x, v);
    wr16(p->at6, (uint16_t)(rd16(p->at6) - v));
    wr16(p->at2, rd16(p->at6));
    wr16(p->atC, d);
    wr16(p->shiftLo, 0);
    wr16(p->shiftHi, rd16(p->rows + x));
    wr16(p->jumpBy, 0);
    wr16(p->jumpAt, 0x7FFF);
  }
  for(;;) {
    uint32_t seg = (uint16_t)(rd16(0x019C) + rd16(p->cursor));
    if(!((uint16_t)(segment_gap_of(p, seg) - 0x0040) & 0x8000)) {
      const uint32_t table = tg3000_rom(p->handlers);  // (its handlers move with it)
      const uint16_t handler = bus_rd16(table + (uint32_t)bus_rd8(0x840002 + seg));
      if(handler == (uint16_t)(table + 0x0D)) {  // kinds 6 and 10
        if(rd16(p->flags) & 0x8000) {
          const uint32_t at = ((uint32_t)rd16(p->at4) | (uint32_t)rd16(p->at6) << 16) +
                              ((uint32_t)rd16(p->shiftLo) | (uint32_t)rd16(p->shiftHi) << 16);
          wr16(p->at4, (uint16_t)at);
          wr16(p->at6, (uint16_t)(at >> 16));
          const uint32_t s1 = (uint32_t)bus_rd16(0x840000 + seg) + 0x003F;
          wr16(p->jumpAt, (uint16_t)(s1 + bus_rd16(0x840010 + seg) + (s1 >> 16)));
          wr16(p->jumpBy, bus_rd16(0x840012 + seg));
          wr16(p->atA, 0);
          wr16(p->atC, 0);
        } else {
          wr16(p->place, (uint16_t)(rd16(p->pending) + rd16(p->place)));
          wr16(p->place2, (uint16_t)(rd16(p->pending) + rd16(p->place2)));
          wr16(p->pending, 0);
        }
      } else if(handler == (uint16_t)(table + 0x5C)) {  // kind 8 (kinds 0-4: nothing)
        wr16(p->flags, 0);
      }
      wr16(p->cursor, (uint16_t)(rd16(p->cursor) + 0x0014));
      continue;
    }
    seg = (uint16_t)(rd16(0x019C) + rd16(p->cursor2));
    if(segment_gap_of(p, seg) & 0x8000) return;
    wr16(p->cursor2, (uint16_t)(rd16(p->cursor2) + 0x0014));
    wr16(DP + 0x2A, (uint16_t)(rd16(DP + 0x2A) | 0x0002));
  }
}

// TG3000_ROUTINE($82:EEB7) road_shift_by_place
void road_shift_by_place(void) {
  const uint16_t flags = rd16(0x1E66);
  if(rd16(0x0226) & 0x0020) {
    wr16(0x1E66, (uint16_t)(((flags & 0x7FFF) >> 1) | ((flags & 0x0001) ? 0x8000 : 0)));
    road_shift_apply();
    wr16(0x1E66, flags);
  } else {
    road_shift_settle();
    wr16(0x1E66, (uint16_t)((flags & 0xFFFE) | (rd16(0x1E66) >> 15)));
  }
}

// The high word of a DSP-4 product.
static uint16_t dsp4_high(uint16_t a, uint16_t b) {
  return (uint16_t)((uint32_t)dsp4_multiply((int16_t)a, (int16_t)b) >> 16);
}

// A road row's place at t: the row's word plus the high word of (its slope * 2) * t.
static uint16_t road_row_at(uint32_t row, uint32_t x, uint16_t t) {
  return (uint16_t)(dsp4_high((uint16_t)((uint16_t)(rd16(row + 2 + x) - rd16(row + x)) << 1), t) + rd16(row + x));
}
const RoadEdgeRec road_edge_rec1 = {
  .car = 0x1EF6, .rowsL = 0x3C6C, .rowsR = 0x3F6C, .rowsMid = 0x3E6C, .rows = 0x3DEC, .at = 0x0202, .side = 0x0242,
  .sideOut = 0x0208, .width = 0x1EF8, .width2 = 0x1EFA, .out = 0x020A, .atLo = 0x0204, .at0 = 0x0200, .carLo = 0x1EF4,
  .clr1 = 0x1EEE, .clr2 = 0x1EF0,
};

void road_edges_side_for(const RoadEdgeRec* e) {
  const uint32_t x = rd16(DP + 0x16);
  const uint16_t t = rd16(DP + 0x14);
  wr16(DP + 0x1C, (uint16_t)(rd16(e->car) - road_row_at(e->rowsL, x, t)));
  wr16(DP + 0x1E, (uint16_t)(rd16(e->car) - road_row_at(e->rowsR, x, t)));
  const uint16_t a = (uint16_t)-rd16(e->at);
  if(!((uint16_t)(a - rd16(DP + 0x1C)) & 0x8000) || ((uint16_t)(a - rd16(DP + 0x1E)) & 0x8000)) {
    wr16(e->side, 0);
    wr16(e->sideOut, 0);
    wr16(DP + 0x3C, 0);
    return;
  }
  const uint16_t slope = (uint16_t)((uint16_t)(rd16(e->rowsMid + 2 + x) - rd16(e->rowsMid + x)) << 1);
  wr16(DP + 0x18, slope);
  wr16(e->side, (uint16_t)-(uint16_t)(dsp4_high(slope, t) + rd16(e->rowsMid + x)));
  const uint32_t p = (uint32_t)dsp4_multiply((int16_t)(uint16_t)(rd16(e->width) << 2), (int16_t)(uint16_t)((uint16_t)(0x8000 - t) >> 1));
  wr16(DP + 0x1A, (uint16_t)p);
  wr16(DP + 0x1C, (uint16_t)(p >> 16));
  const uint32_t q = (uint32_t)dsp4_multiply((int16_t)slope, (int16_t)t);
  const uint32_t lo = (uint32_t)rd16(DP + 0x1A) + (uint16_t)q;
  wr16(DP + 0x1A, (uint16_t)lo);
  wr16(DP + 0x1C, (uint16_t)(rd16(DP + 0x1C) + (uint16_t)(q >> 16) + (lo >> 16)));
  wr16(e->sideOut, (uint16_t)-rd16(DP + 0x1B));
  wr16(DP + 0x3C, 1);
}
static void road_edges_side(void) { road_edges_side_for(&road_edge_rec1); }

// TG3000_ROUTINE($82:EE2A) road_edge_shift
// The edge shift (never run): with D+$3C clear, race_scroll_commit's moves without its
// $1EEE/$1EF0 clears; else $020A = 0 and $020C = -($1EFA * 4 * ($8000 - t) / 2 plus the
// row $3DEC's slope * 2 * t, the high word), $1EEE = $1EF0 = 0.
void road_edge_shift_for(const RoadEdgeRec* e) {
  const uint32_t x = rd16(DP + 0x16);
  const uint16_t t = rd16(DP + 0x14);
  if(rd16(DP + 0x3C) == 0) {
    wr16(e->out, 0);
    wr16(e->out + 2, 0);
    wr16(e->at0, rd16(e->atLo));
    const uint32_t lo = (uint32_t)rd16(e->atLo) + rd16(e->carLo);
    wr16(e->carLo, (uint16_t)lo);
    wr16(e->at, rd16(e->atLo + 2));
    wr16(e->car, (uint16_t)(rd16(e->atLo + 2) + rd16(e->car) + (lo >> 16)));
    return;
  }
  const uint32_t p = (uint32_t)dsp4_multiply((int16_t)(uint16_t)(rd16(e->width2) << 2), (int16_t)(uint16_t)((uint16_t)(0x8000 - t) >> 1));
  wr16(DP + 0x1A, (uint16_t)p);
  wr16(e->out + 2, (uint16_t)(p >> 16));
  wr16(e->out, 0);
  const uint32_t q = (uint32_t)dsp4_multiply((int16_t)(uint16_t)((uint16_t)(rd16(e->rows + 2 + x) - rd16(e->rows + x)) << 1), (int16_t)t);
  const uint16_t carry = (uint16_t)(((uint32_t)rd16(DP + 0x1A) + (uint16_t)q) >> 16);
  wr16(e->out + 2, (uint16_t)-(uint16_t)((uint16_t)(q >> 16) + carry + rd16(e->out + 2)));
  wr16(e->clr1, 0);
  wr16(e->clr2, 0);
}
static void road_edge_shift(void) { road_edge_shift_for(&road_edge_rec1); }

// TG3000_ROUTINE($82:EC36) road_shift_frame
void road_shift_frame(void) {
  wr16(DP + 0x3C, 0);
  const uint32_t x = (uint16_t)(rd16(0x0226) << 1) & 0x003E;
  wr16(DP + 0x16, (uint16_t)x);
  const uint16_t t = (uint16_t)((rd16(0x0224) >> 1) & 0xFF80);
  const uint32_t p = (uint32_t)dsp4_multiply((int16_t)(uint16_t)((uint16_t)(rd16(0x3DEE + x) - rd16(0x3DEC + x)) << 1), (int16_t)t);
  wr16(DP + 0x14, t);
  wr16(0x1EF4, (uint16_t)p);
  uint16_t at = (uint16_t)((uint16_t)(p >> 16) + rd16(0x3DEC + x));
  if(at != 0 && !(at & 0x8000)) at--;
  wr16(0x1EF6, at);
  switch(code_us(0x82, bus_rd16(tg3000_rom(0x82ED23) + (uint32_t)rd8(0x0261)))) {
    case 0xECEA: race_clear_0242_0208(); break;
    case 0xED27: road_edges_side(); break;
    default: break;
  }
  const uint16_t lo = rd16(0x1EF4), hi = rd16(0x1EF6);
  switch(code_us(0x82, bus_rd16(tg3000_rom(0x82ED17) + (uint32_t)rd8(0x0260)))) {
    case 0xECF1: race_scroll_commit(); break;
    case 0xEE2A: road_edge_shift(); break;
    case 0xEEB7: road_shift_by_place(); break;
    case 0xEFCC:  // never run: by the row
      if((rd16(0x0226) & 0x003E) < 0x0018) road_shift_settle();
      else road_shift_apply();
      break;
    case 0xF1C1: road_shift_apply(); break;
    default: break;
  }
  wr16(0x1EC4, hi);
  wr16(0x1EC2, lo);
  const uint16_t v = rd16(0x01CE);
  wr16(0x0229, v);
  const uint16_t n = (v & 0x8000) ? (uint16_t)-v : v;
  const uint8_t d = rd8(0x1E9E);
  const uint16_t q = d ? (uint16_t)(n / d) : 0xFFFF;  // the CPU divider
  wr16(0x01CE, (uint16_t)dsp4_multiply((v & 0x8000) ? 1 : -1, (int16_t)q));
}

// TG3000_ROUTINE($82:EC32) road_shift_frame_call
void road_shift_frame_call(void) { road_shift_frame(); }

// TG3000_ROUTINE($82:EA80) track_event_none
void track_event_none(void) {}

// A bank-$85 table entry for track $047B, or (negative) the word the track header names.
static uint16_t track_setup_word(uint32_t table, uint32_t x) {
  const uint16_t v = bus_rd16(table + x);
  if(!(v & 0x8000)) return v;
  return bus_rd16(0x908000 + (uint32_t)(uint16_t)(rd16(0x5395) - 0x8007));
}

// TG3000_ROUTINE($82:A7F9) track_setup_load
void track_setup_load(void) {
  uint16_t end;
  const uint32_t x2 = (uint16_t)(rd16(0x047B) << 1);
  decompress(DP, 0x9B, bus_rd16(0x84FD33 + x2), 0x7E, 0x5391, &end);
  const uint16_t banks = bus_rd16(0x84FE0F + x2);
  decompress(DP, (uint8_t)banks, bus_rd16(0x84FDA1 + x2), 0x7E, 0x8CB3, &end);
  const uint32_t x4 = (uint16_t)(rd16(0x047B) << 2);
  const uint16_t src = bus_rd16(0x84FE7D + x4), count = bus_rd16(0x84FE7F + x4);
  for(uint32_t i = 0; i <= count; i++)  // MVN $7E,$8B: count + 1 bytes
    wr8((uint16_t)(0x5B91 + i), bus_rd8(0x8B0000 + (uint32_t)(uint16_t)(src + i)));
  const bool variant2 = (rd16(0x03DC) & 0x0003) == 0x0002;
  uint32_t gfx;
  if(variant2) gfx = tg3000_rom(0x898512);  // never run
  else if(rd16(0x01E4) & 0x8000) gfx = tg3000_rom(0x968020);
  else if(rd16(0x01E4) == 0) gfx = tg3000_rom(0x968097);
  else gfx = tg3000_rom(0x97A24D);
  decompress(DP, (uint8_t)(gfx >> 16), (uint16_t)gfx, 0x7F, 0x0000, &end);
  wr16(0x003A, track_setup_word((rd8(0x039C) ? 0x85A3CC : 0x85A35E), x2));
  wr16(0x0038, track_setup_word((rd8(0x03CB) ? 0x85A3CC : 0x85A35E), x2));  // $85:A3CC: never run
  wr16(DP + 0x14, variant2 ? 0x0612 : 0x00D2);
  for(uint32_t y = 0x0200; y > 0; y -= 2) wr16(0x658F + y, 0xFFFF);
  for(uint16_t y = (uint16_t)(rd16(0x019A) << 2); y != 0; y = (uint16_t)(y - 4)) {
    const uint8_t kind = rd8(0x8CB0 + (uint32_t)y);
    if(kind == 0) continue;
    const uint16_t x = bus_rd16(0x86AE36 + 2u * kind);
    if(x == 0) continue;
    const uint32_t slot = 0x6591 + (uint32_t)bus_rd16(0x860000 + (uint32_t)x);
    if(rd16(slot) != 0xFFFF) continue;
    const uint16_t at = rd16(DP + 0x14);
    wr16(slot, at);
    const uint16_t len = decompress(DP, (uint8_t)bus_rd16(0x860002 + (uint32_t)x), bus_rd16(0x860004 + (uint32_t)x), 0x7F, at, &end);
    wr16(DP + 0x14, (uint16_t)(len + at));
  }
}

// Object `y`'s track event (kind: its +1 byte), by its handler in the table at $82:819E: the
// first road's track_event_set/_clear/_20c7/_place_only, the second road's track_event2_* (map-fw-19:
// $82:EA93, $82:EAFE and the second road's run in mode 1).
void track_event_run(uint16_t kind, uint16_t y) {
  const uint16_t handler = code_us(0x82, bus_rd16(tg3000_rom(0x82819E) + 2u * kind));
  switch(handler) {
    case 0xEA81: track_event_set(0x2007, y); break;
    case 0xEA87: track_event_set(0x2047, y); break;
    case 0xEA8D: track_event_set(0x2087, y); break;
    case 0xEACE: track_event_set(0x2107, y); break;
    case 0xEAD4: track_event_set(0xC2E7, y); break;
    case 0xEADA: track_event_clear(); break;
    case 0xEA93: (void)track_event_20c7(y); break;  // (map-fw-19: these run in mode 1)
    case 0xEAFE: (void)track_event_place_only(y); break;
    case 0xEB45: (void)track_event2_set(0x2007, y); break;
    case 0xEB4B: (void)track_event2_set(0x2047, y); break;
    case 0xEB51: (void)track_event2_set(0x2087, y); break;
    case 0xEB57: (void)track_event2_set(0xC2E7, y); break;
    case 0xEB98: (void)track_event2_set(0x2107, y); break;
    case 0xEB5D: (void)track_event2_20c7(y); break;
    case 0xEB9E: (void)track_event2_clear(); break;
    case 0xEBC2: (void)track_event2_place_only(y); break;
    default:  // $EA80: nothing
      break;
  }
}

// One road object spawned from the stream at $7E:5B91 + x into slot y (the tables at
// $7E:F433-$F933): its kind's entry (`table`, `field` its offsets), its graphics slot's
// place added, its lane and row from the stream's bytes; road_objects_mark_dupes. Returns the next slot.
static uint16_t road_object_spawn(uint32_t x, uint16_t y, uint16_t kind2, uint32_t table, uint32_t field, uint16_t base) {
  const uint32_t t = bus_rd16(table + kind2);
  const uint32_t s = y;
  wr16(0xF533 + s, bus_rd16(0x860000 + field + t));
  wr16(0xF433 + s, bus_rd16(0x860002 + field + t));
  wr16(0xF733 + s, 0x007F);
  wr16(0xF533 + s, (uint16_t)(rd16(0x6591 + (uint32_t)bus_rd16(0x860000 + t)) + rd16(0xF533 + s)));
  const uint16_t lane = rd8(0x5B93 + x);
  wr16(0xF633 + s, (uint16_t)(lane << 5));
  wr16(0xF933 + s, (uint16_t)(lane << 1));
  wr16(0xF833 + s, (uint16_t)((rd8(0x5B94 + x) << 1) + base));
  road_objects_mark_dupes(y);
  return (uint16_t)((y + 2) & 0x00FF);
}

// TG3000_ROUTINE($82:DFAD) road_rows_build
void road_rows_build(void) {
  // the road's sideways place $01CE over the rows crossed ($7E:3AEE, by DSP-4 products)
  uint32_t x = (uint16_t)((uint16_t)(rd16(0x023E) + rd16(0x1EE6)) << 1) & 0x003E;
  uint16_t crossed = (uint16_t)(rd16(0x0226) - rd16(0x023E));
  if(crossed != 0) {
    const uint16_t back = (uint16_t)(0 - rd16(0x023C));
    uint32_t p = (uint32_t)dsp4_multiply((int16_t)((back >> 8) & 0x00FF), (int16_t)rd16(0x3AEE + x));
    wr16(DP + 0x14, (uint16_t)((p << 8) & 0xFF00));
    wr16(DP + 0x16, (uint16_t)((p >> 8) & 0x00FF));
    uint16_t a = (uint16_t)(p >> 8);
    wr16(0x01CE, a);
    x += 2;
    if(--crossed != 0) {
      uint32_t c = rd16(0x023C) == 0;  // the carry of the SBC above
      do {
        const uint32_t sum = (uint32_t)a + rd16(0x3AEE + x) + c;
        a = (uint16_t)sum;
        c = sum >> 16;
        x += 2;
      } while(--crossed != 0);
      wr16(0x01CE, a);
    }
    p = (uint32_t)dsp4_multiply((int16_t)(uint16_t)((rd16(0x0224) & 0xFF00) >> 1), (int16_t)(uint16_t)(rd16(0x3AEE + x) << 1));
    wr16(0x01CE, (uint16_t)((uint16_t)(p >> 16) + rd16(0x01CE)));
  } else {
    const uint32_t p = (uint32_t)dsp4_multiply((int16_t)(uint16_t)((uint16_t)((rd16(0x0224) & 0xFF00) - rd16(0x023C)) >> 1),
                                               (int16_t)(uint16_t)(rd16(0x3AEE + x) << 1));
    wr16(0x01CE, (uint16_t)(p >> 16));
  }
  uint16_t row = (uint16_t)(rd16(0x023E) + 0x0020 + rd16(0x1EE6));
  if(row >= rd16(0x019A)) row = (uint16_t)(row - rd16(0x019A));
  wr16(DP + 0x16, row);
  wr16(0x023C, (uint16_t)(rd16(0x0224) & 0xFF00));
  const uint16_t rows = (uint16_t)(rd16(0x0226) - rd16(0x023E));
  if(rows != 0) {
    wr16(DP + 0x14, rows);
    wr16(0x0240, (uint16_t)(rows + rd16(0x0240)));
    wr16(DP + 0x22, rd16(0x1EDE));
    x = (uint16_t)(rd16(0x023E) << 1) & 0x003E;
    wr16(0x1EF8, (uint16_t)(rd16(0x3E6E + x) - rd16(0x3E6C + x)));
    wr16(0x1EFA, (uint16_t)(rd16(0x3DEE + x) - rd16(0x3DEC + x)));
    // each new row of the road (D+$14 of them), at row D+$16
    do {
      if(rd16(DP + 0x16) >= rd16(DP + 0x22)) {  // the armed jump: the rows past it
        wr16(DP + 0x16, (uint16_t)(rd16(DP + 0x16) + rd16(0x1EE0)));
        wr16(DP + 0x22, 0x7FFF);
      }
      const uint16_t d16 = rd16(DP + 0x16);
      wr16(DP + 0x18, (uint16_t)((uint16_t)dsp4_multiply((int16_t)((uint16_t)(d16 << 2) >> 8), 0x000A) + rd16(DP + 0x98)));
      const uint32_t entry = rd16(DP + 0x18);
      const uint32_t y = (uint16_t)(d16 << 1) & 0x003E;
      wr16(DP + 0x1A, (uint16_t)y);
      wr16(DP + 0x1C, (uint16_t)(d16 & 0x003E));
      const uint32_t c16 = d16 >> 15;  // the ASL's carry
      uint32_t at = (uint16_t)(rd16(DP + 0x1C) + bus_rd16(0x840000 + entry) + c16);
      wr16(0x3AEC + y, bus_rd16(0x850000 + at));
      wr16(0x3B2C + y, bus_rd16(0x850000 + at));
      at = (uint16_t)(rd16(DP + 0x1C) + bus_rd16(0x840002 + entry));
      const uint16_t up = (uint16_t)(bus_rd16(0x850000 + at) - rd16(0x1E1E));
      wr16(0x3B6C + y, up);
      wr16(0x3BAC + y, up);
      if((y & 0x0006) == 0x0006) wr16(0x1E1E, bus_rd16(0x850000 + at));
      uint16_t a = (y & 0x0002) ? (uint16_t)(rd16(DP + 0x1C) | 0x0001) : rd16(DP + 0x1C);
      a = (uint16_t)(a << 1);
      if(!(a & 0x0040)) at = (uint16_t)(a + bus_rd16(0x840006 + entry));
      else at = (uint16_t)((a & 0x003F) + bus_rd16(0x840008 + entry));
      wr16(0x3CEC + y, rd16(0x5391 + at));
      wr16(0x3D2C + y, rd16(0x5391 + at));
      // the first pair of the list at $85:(+4) whose limit reaches the row
      uint32_t list = bus_rd16(0x840004 + entry);
      uint16_t v;
      for(;;) {
        v = bus_rd16(0x850000 + list);
        if(bus_rd16(0x850002 + list) >= rd16(DP + 0x1A)) break;
        v = bus_rd16(0x850004 + list);  // never run
        if(bus_rd16(0x850006 + list) >= rd16(DP + 0x1A)) break;
        list = (uint16_t)(list + 8);
      }
      wr16(0x3BEC + y, v);
      wr16(0x3C2C + y, v);
      wr16(0x3D6C + y, 0);
      wr16(0x3DAC + y, 0);
      uint32_t seg = (uint16_t)(rd16(DP + 0x9C) + rd16(DP + 0xA2));
      if(rd16(DP + 0x16) < bus_rd16(0x840000 + seg)) {  // before the segment
        if((uint16_t)(rd16(DP + 0x16) + 1) == rd16(DP + 0x22) && (rd16(0x1E66) & 0x8000)) {
          wr16(0x3D6C + y, 0x8002);
          wr16(0x3DAC + y, 0x8002);
        }
        const uint16_t edge = (uint16_t)(((rd16(DP + 0x16) & 0x0007) << 3) + rd16(0x1F0A));
        wr16(0x3FEC + y, edge);
        wr16(0x402C + y, edge);
        goto flat;
      }
      uint16_t diff = (uint16_t)(rd16(DP + 0x16) - bus_rd16(0x840000 + seg));
      while(diff >= 0x0040) {  // past the segment's end: the next ones
        const uint16_t f = (uint16_t)(0x0008 | rd16(0x3D6C + y));
        wr16(0x3D6C + y, f);
        wr16(0x3DAC + y, f);
        wr16(0x3FEC + y, rd16(0x3CEA + y));
        wr16(0x402C + y, rd16(0x3CEA + y));
        wr16(DP + 0xA2, (uint16_t)(rd16(DP + 0xA2) + 0x0014));
        if(!(rd16(0x1E66) & 0x8000)) {
          wr16(0x1EE6, bus_rd16(0x840010 + seg));
          wr16(DP + 0x16, (uint16_t)(rd16(0x1EE6) + rd16(DP + 0x16)));
        }
        seg = (uint16_t)(rd16(DP + 0x9C) + rd16(DP + 0xA2));
        if(rd16(DP + 0x16) < bus_rd16(0x840000 + seg)) goto flat;
        diff = (uint16_t)(rd16(DP + 0x16) - bus_rd16(0x840000 + seg));
      }
      if(diff == 0x003E && (rd16(0x1E66) & 0x8000)) {
        wr16(0x3D6C + y, 0x8001);
        wr16(0x3DAC + y, 0x8001);
      }
      {
        const uint16_t d1e = (uint16_t)(diff << 1);
        wr16(DP + 0x1E, d1e);
        wr16(DP + 0x20, (uint16_t)seg);
        at = (uint16_t)(d1e + bus_rd16(0x840004 + seg));
        wr16(0x3DEC + y, bus_rd16(0x850000 + at));
        wr16(0x3E2C + y, bus_rd16(0x850000 + at));
        at = (uint16_t)(d1e + bus_rd16(0x840006 + seg));
        wr16(0x3E6C + y, bus_rd16(0x850000 + at));
        wr16(0x3EAC + y, bus_rd16(0x850000 + at));
        if(code_us(0x82, bus_rd16(tg3000_rom(0x82E261) + (uint32_t)bus_rd16(0x84000A + seg))) == 0xE265) {  // a flat shape
          wr16(0x3C6C + y, 0xFF00);
          wr16(0x3CAC + y, 0xFF00);
          wr16(0x3F6C + y, 0x0100);
          wr16(0x3FAC + y, 0x0100);
        } else if(rd16(0x3DEC + y) & 0x8000) {  // $E279: the edges by the curve's sign
          const uint16_t e = (uint16_t)((rd16(0x3DEC + y) >> 1) | 0x8000);
          wr16(0x3C6C + y, e);
          wr16(0x3CAC + y, e);
          wr16(0x3F6C + y, 0x3FFF);
          wr16(0x3FAC + y, 0x3FFF);
        } else {
          const uint16_t e = (uint16_t)(rd16(0x3DEC + y) >> 1);
          wr16(0x3F6C + y, e);
          wr16(0x3FAC + y, e);
          wr16(0x3C6C + y, 0xC001);
          wr16(0x3CAC + y, 0xC001);
        }
        uint32_t s2 = rd16(DP + 0x20);
        uint16_t b = d1e;
        if(b >= 0x0040) {
          b = (uint16_t)(b - 0x0040);
          s2 += 2;
        }
        at = (uint16_t)(b + bus_rd16(0x84000C + s2));
        wr16(0x3FEC + y, rd16(0x5391 + at));
        wr16(0x402C + y, rd16(0x5391 + at));
        goto event;
      }
    flat:  // $E2D5: no curve, the edges at the events' places
      wr16(0x3DEC + y, 0);
      wr16(0x3E2C + y, 0);
      wr16(0x3E6C + y, 0);
      wr16(0x3EAC + y, 0);
      wr16(0x3C6C + y, rd16(0x1F0E));
      wr16(0x3CAC + y, rd16(0x1F0E));
      wr16(0x3F6C + y, rd16(0x1F10));
      wr16(0x3FAC + y, rd16(0x1F10));
    event: {
        const uint16_t obj = (uint16_t)(rd16(DP + 0x16) << 2);
        const uint16_t kind = rd8(0x8CB4 + (uint32_t)obj);
        if(kind != 0) track_event_run(kind, obj);
      }
      wr16(DP + 0x16, (uint16_t)(rd16(DP + 0x16) + 1));
      if(rd16(DP + 0x16) == rd16(0x019A)) {
        wr16(DP + 0x16, 0);
        wr16(DP + 0xA2, 0);
      }
      wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) - 1));
    } while(rd16(DP + 0x14) != 0);
    // the road objects whose place came up, and the lap's wrap
    for(;;) {
      uint32_t ox = rd16(DP + 0xA0);
      if(rd16(0x0226) >= rd16(0x5B91 + ox)) {
        uint16_t slot = rd16(0x0100);
        do {
          const uint16_t v = rd16(0x5B94 + ox);
          if(v == 0) {
            wr16(0x45EC, (uint16_t)(rd8(0x5B93 + ox) << 1));
          } else if(v & 0xFF00) {
            slot = road_object_spawn(ox, slot, (uint16_t)(v << 1), 0x86AC36, 0x22, 0x495C);
          } else {
            slot = road_object_spawn(ox, slot, (uint16_t)(v << 1), 0x86AE36, 0x1E, 0x45EC);
          }
          ox += 5;
          wr16(DP + 0xA0, (uint16_t)ox);
        } while(rd16(0x0226) >= rd16(0x5B91 + ox));
        wr16(0x0100, slot);
      }
      if(rd16(0x0226) < rd16(0x019A)) break;
      wr16(0x0226, (uint16_t)(rd16(0x0226) - rd16(0x019A)));
      wr16(0x023E, rd16(0x0226));
      wr16(DP + 0xA0, 0);
      wr16(0x1E5E, 0);
      wr16(0x1E60, 0);
      wr16(0x45EC, 0x0140);
    }
    wr16(0x023E, rd16(0x0226));
    // the road's kind at the player ($0260): the segment it is in
    wr16(0x0260, 0);
    for(uint32_t s = rd16(DP + 0x9C);; s = (uint16_t)(s + 0x0014)) {
      const uint16_t ahead = (uint16_t)(rd16(0x0226) + 2);
      const uint16_t start = bus_rd16(0x840000 + s);
      if(ahead < start) break;
      const uint16_t into = (uint16_t)(ahead - start);
      if(into >= 0x0041) continue;
      if((bus_rd16(0x840002 + s) & 0x00FF) == 0x000A && (uint16_t)(rd16(0x1EDE) + 1) == start) break;
      wr16(0x0260, bus_rd16(0x840002 + s));
      break;
    }
    wr16(0x0142, (uint16_t)(rd16(0x0260) & 0x00FF));
  }
  // $E497: the road's tilt $0237 from the heights a row ahead and three behind
  uint16_t a = (uint16_t)(rd16(0x0226) + 1);
  if(a >= rd16(0x019A)) a = (uint16_t)(a - rd16(0x019A));
  wr16(DP + 0x14, road_height_at(a));
  a = rd16(0x0226);
  if(a < 3) a = (uint16_t)(a - 3 + rd16(0x019A));
  else a = (uint16_t)(a - 3);
  wr16(DP + 0x16, road_height_at(a));
  const uint16_t d16 = rd16(DP + 0x16);
  const uint32_t p = (uint32_t)dsp4_multiply((int16_t)(uint16_t)(rd16(DP + 0x14) - d16), (int16_t)(uint16_t)((rd16(0x0225) + 0x0100) & 0x03FF));
  const uint16_t top = (d16 & 0x8000) ? 3 : 0;
  const uint16_t r = (uint16_t)((uint16_t)(d16 << 2) | top);
  uint16_t s = (uint16_t)(((r >> 8) | (r << 8)) & 0x03FF);
  if(s & 0x0080) s |= 0xFF00;
  wr16(0x0237, (uint16_t)-(uint16_t)((uint16_t)(s + (uint16_t)(p >> 16)) + 9));
}

// map-fw-15: mode 1's road rows for view 2 ($82:E503), drafted by a delegated agent from the listing
// and road_rows_build; checked by the differential test
// ---- draft: mode 1's road rows for view 2 ($82:E503-$82:EA48), to append to src/misc.c ----

// One road object spawned for view 2 (road_object_spawn's copy at $82:E896/$82:E8FF): its
// priority word $017F (the race's $007F) and $1000 added to its lane place (the race adds none).
uint16_t road_object_spawn_view2(uint32_t x, uint16_t y, uint16_t kind2, uint32_t table, uint32_t field, uint16_t base) {
  const uint32_t t = bus_rd16(table + kind2);
  const uint32_t s = y;
  wr16(0xF533 + s, bus_rd16(0x860000 + field + t));
  wr16(0xF433 + s, bus_rd16(0x860002 + field + t));
  wr16(0xF733 + s, 0x017F);
  wr16(0xF533 + s, (uint16_t)(rd16(0x6591 + (uint32_t)bus_rd16(0x860000 + t)) + rd16(0xF533 + s)));
  const uint16_t lane = rd8(0x5B93 + x);
  wr16(0xF633 + s, (uint16_t)((lane << 5) + 0x1000));  // the LSRs' carry is 0 (lane << 8's low bits)
  wr16(0xF933 + s, (uint16_t)(lane << 1));
  wr16(0xF833 + s, (uint16_t)((rd8(0x5B94 + x) << 1) + base));
  road_objects_mark_dupes(y);
  return (uint16_t)((y + 2) & 0x00FF);
}

/* ---- notes for the port of $82:E503 (mode1_road_rows_view2) ----

Every operand difference, address by address (race road_rows_build: insn operand -> E503: operand;
branch/label-only and JMP-target-only lines left out), then the same grouped:
  DFB1 lda.w $023E -> E507 $02F1;  DFB5 adc.w $1EE6 -> E50B $1EE8;  DFBD lda.w $0226 -> E513 $02D9
  DFC1 sbc.w $023E -> E517 $02F1;  DFCF sbc.w $023C -> E525 $02EF;  DFDA lda.w $3AEE,x -> E530 $406E,x
  DFFD sta.w $01CE -> E553 $01D2;  E005 adc.w $3AEE,x -> E55B $406E,x;  E00D sta.w $01CE -> E563 $01D2
  E017 lda.w $0224 -> E56D $02D7;  E022 lda.w $3AEE,x -> E578 $406E,x;  E037 adc.w $01CE -> E58D $01D2
  E03A sta.w $01CE -> E590 $01D2;  E046 lda.w $0224 -> E59C $02D7;  E04D sbc.w $023C -> E5A3 $02EF
  E055 lda.w $3AEE,x -> E5AB $406E,x;  E066 sta.w $01CE -> E5BC $01D2;  E069 lda.w $023E -> E5BF $02F1
  E071 adc.w $1EE6 -> E5C7 $1EE8;  E07E lda.w $0224 -> E5D4 $02D7;  E084 sta.w $023C -> E5DA $02EF
  E087 lda.w $0226 -> E5DD $02D9;  E08B sbc.w $023E -> E5E1 $02F1;  E096 adc.w $0240 -> E5EC $02F3
  E099 sta.w $0240 -> E5EF $02F3;  E09C lda.w $1EDE -> E5F2 $1EE2;  E0A1 lda.w $023E -> E5F7 $02F1
  E0A9 lda.l $7E3E6E,x -> E5FF $7E43EE,x;  E0AE sbc.l $7E3E6C,x -> E604 $7E43EC,x;  E0B2 sta.w $1EF8 -> E608 $1F02
  E0B5 lda.l $7E3DEE,x -> E60B $7E436E,x;  E0BA sbc.l $7E3DEC,x -> E610 $7E436C,x;  E0BE sta.w $1EFA -> E614 $1F04
  E0C8 adc.w $1EE0 -> E61E $1EE4;  E114 sta.w $3AEC,y -> E66A $406C,y;  E117 sta.w $3B2C,y -> E66D $40AC,y
  E129 sbc.w $1E1E -> E67F $1E20;  E12C sta.w $3B6C,y -> E682 $40EC,y;  E12F sta.w $3BAC,y -> E685 $412C,y
  E13F sta.w $1E1E -> E695 $1E20;  E16B sta.w $3CEC,y -> E6C1 $426C,y;  E16E sta.w $3D2C,y -> E6C4 $42AC,y
  E19D sta.w $3BEC,y -> E6F3 $416C,y;  E1A0 sta.w $3C2C,y -> E6F6 $41AC,y;  E1A6 sta.w $3D6C,y -> E6FC $42EC,y
  E1A9 sta.w $3DAC,y -> E6FF $432C,y;  E1AF adc.b $A2 -> E705 $A6;  E1C2 bit.w $1E66 -> E718 $1E68
  E1CA sta.w $3D6C,y -> E720 $42EC,y;  E1CD sta.w $3DAC,y -> E723 $432C,y;  E1DB ora.w $3D6C,y -> E731 $42EC,y
  E1DE sta.w $3D6C,y -> E734 $42EC,y;  E1E1 sta.w $3DAC,y -> E737 $432C,y;  E1E4 lda.w $3CEA,y -> E73A $426A,y
  E1E7 sta.w $3FEC,y -> E73D $456C,y;  E1EA sta.w $402C,y -> E740 $45AC,y;  E1ED lda.b $A2 -> E743 $A6
  E1F3 sta.b $A2 -> E749 $A6;  E1F5 bit.w $1E66 -> E74B $1E68;  E1FE sta.w $1EE6 -> E754 $1EE8
  E209 adc.b $A2 -> E75F $A6;  E21D bit.w $1E66 -> E773 $1E68;  E225 sta.w $3D6C,y -> E77B $42EC,y
  E228 sta.w $3DAC,y -> E77E $432C,y;  E23D sta.w $3DEC,y -> E793 $436C,y;  E240 sta.w $3E2C,y -> E796 $43AC,y
  E251 sta.w $3E6C,y -> E7A7 $43EC,y;  E254 sta.w $3EAC,y -> E7AA $442C,y;  E25E jmp.w ($E261,x) -> E7B4 ($E7B7,x)
  ~ ???? incbin -> | ????;  E279 lda.w $3DEC,y -> E7CF $436C,y;  E292 sta.w $3F6C,y -> E7E8 $44EC,y
  E295 sta.w $3FAC,y -> E7EB $452C,y;  E29B sta.w $3C6C,y -> E7F1 $41EC,y;  E29E sta.w $3CAC,y -> E7F4 $422C,y
  E2BB sta.w $3FEC,y -> E811 $456C,y;  E2BE sta.w $402C,y -> E814 $45AC,y;  E2CC adc.w $1F0A -> E822 $1F0C
  E2CF sta.w $3FEC,y -> E825 $456C,y;  E2D2 sta.w $402C,y -> E828 $45AC,y;  E2D8 sta.w $3DEC,y -> E82E $436C,y
  E2DB sta.w $3E2C,y -> E831 $43AC,y;  E2DE sta.w $3E6C,y -> E834 $43EC,y;  E2E1 sta.w $3EAC,y -> E837 $442C,y
  E2E4 lda.w $1F0E -> E83A $1F12;  E2E7 sta.w $3C6C,y -> E83D $41EC,y;  E2EA sta.w $3CAC,y -> E840 $422C,y
  E2ED lda.w $1F10 -> E843 $1F14;  E2F0 sta.w $3F6C,y -> E846 $44EC,y;  E2F3 sta.w $3FAC,y -> E849 $452C,y
  E307 jsr.w ($819E,x) -> E85D ($826E,x);  E315 stz.b $A2 -> E86B $A6;  E322 ldx.b $A0 -> E878 $A4
  E324 lda.w $0226 -> E87A $02D9;  E353 lda.w #$007F -> E8A9 #$017F;  E369 ldx.b $A0 -> E8BF $A4
  E38E adc.w #$45EC -> E8E7 #$46C8;  E3B9 lda.w #$007F -> E912 #$017F;  E3CF ldx.b $A0 -> E928 $A4
  E3F4 adc.w #$495C -> E950 #$4A38;  E418 stx.b $A0 -> E974 $A4;  E41A lda.w $0226 -> E976 $02D9
  E42A lda.w $0226 -> E986 $02D9;  E435 sta.w $0226 -> E991 $02D9;  E438 sta.w $023E -> E994 $02F1
  E43B stz.b $A0 -> E997 $A4;  E43D stz.w $1E5E -> E999 $1E62;  E440 stz.w $1E60 -> E99C $1E64
  E446 sta.l $7E45EC -> E9A2 $7E46C8;  E44D sta.w $0226 -> E9A9 $02D9;  E450 sta.w $023E -> E9AC $02F1
  E453 stz.w $0260 -> E9AF $0313;  E458 lda.w $0226 -> E9B4 $02D9;  E48B sta.w $0260 -> E9D1 $0313
  E48E lda.w $0260 -> E9D4 $0313;  E494 sta.w $0142 -> E9DA $0144;  E497 lda.w $0226 -> E9DD $02D9
  E4AB lda.w $0226 -> E9F1 $02D9;  E4CC lda.w $0225 -> EA12 $02D8;  E4FE sta.w $0237 -> EA44 $02EA
  
  structural: E185-E198 (list's next pairs) -> E6DB-E6EF incbin; E265-E277 (flat shape) -> in incbin
  E7B7-E7CE; E27E-E28F (negative curve) -> E7D4-E7E6 incbin; E337 beq E3A1 -> E88D db $F0,$6B (beq E8FA);
  (none) -> E8CC/E935 adc #$1000; E3A1 jmp E407 -> E8FA-E8FC incbin; E407-E412 ($45EC = lane << 1) ->
  E963-E96E incbin; E471-E485 (road kind $0A check) -> absent.
Grouped, from a script pairing the two listings line by line (normalised operands, difflib):
  record:  $023E -> $02F1, $0226 -> $02D9, $023C -> $02EF, $0224 -> $02D7, $0225 -> $02D8,
           $0240 -> $02F3, $0260 -> $0313, $0142 -> $0144, $0237 -> $02EA
  words:   $01CE -> $01D2, $1EE6 -> $1EE8 (DFB5->E50B, E071->E5C7, E1FE->E754),
           $1EDE -> $1EE2 (E09C->E5F2, the armed jump's row D+$22), $1EE0 -> $1EE4 (E0C8->E61E),
           $1EF8 -> $1F02, $1EFA -> $1F04 (E0B2->E608, E0BE->E614), $1E1E -> $1E20,
           $1E66 -> $1E68 (E1C2, E1F5, E21D), $1F0A -> $1F0C (E2CC->E822),
           $1F0E -> $1F12, $1F10 -> $1F14 (flat edges), $1E5E/$1E60 -> $1E62/$1E64 (lap wrap)
  tables (all + $580): $3AEE -> $406E, $3AEC/$3B2C -> $406C/$40AC, $3B6C/$3BAC -> $40EC/$412C,
           $3CEC/$3D2C -> $426C/$42AC, $3BEC/$3C2C -> $416C/$41AC, $3D6C/$3DAC -> $42EC/$432C,
           $3CEA -> $426A, $3FEC/$402C -> $456C/$45AC, $3DEC/$3E2C -> $436C/$43AC,
           $3E6C/$3EAC -> $43EC/$442C, $3DEE/$3E6E -> $436E/$43EE,
           $3C6C/$3CAC -> $41EC/$422C, $3F6C/$3FAC -> $44EC/$452C
  cursors: D+$A0 -> D+$A4 (object stream), D+$A2 -> D+$A6 (segment)
  objects: $45EC -> $46C8 (E38E->E8E7 base, E446->E9A2 the wrap's $0140), $495C -> $4A38 (E3F4->E950),
           $F733 #$007F -> #$017F (E353->E8A9, E3B9->E912), + #$1000 on $F633 (E8CC, E935; no CLC:
           the carry out of the three LSRs is 0)
  events:  JSR ($819E,x) -> JSR ($826E,x) (E307->E85D): $826E - $819E = $D0 = 2 * $68, so the
           C calls track_event_run(kind + $68, obj) (kind is a byte: no overflow)
  shapes:  JMP ($E261,x) -> JMP ($E7B7,x) (E25E->E7B4)
  same in both (checked): $019A, $0100, D+$98, D+$9C, $5391, $6591, $8CB4, $5B91-$5B94,
           $84/$85/$86 tables, road_objects_mark_dupes, road_height_at, the DSP-4 sequences, every SEP/REP (none;
           the routine stays 16-bit), every carry.
  The brief's "E503 adds $1EE8 where the race does not" is not so: the race adds $1EE6 at the
  same two places (DFB5, E071); only the address differs. Likewise $E5F2 `lda $1EE2; sta $22` is
  the race's `lda $1EDE; sta $22` (E09C), and $E617's `cmp $22` is the race's $E0C1.
  Absent in E503 (mirrored): the race's $E471-$E485 road-kind check (kind $0A and $1EDE + 1 ==
  the segment's start: leave $0260 0) - E503 always stores $840002,x.

Traps (never-run paths, incbin in the listing):
  $82:E6DB  BCS at $E6D9 not taken: a row list's second pair (race $E185-$E198, its "never run")
  $82:E7B4  the shape handler is not $E7CF (the table $E7B7-$E7BA and the flat shape $E7BB-$E7CE
            are incbin; the race's flat shape at $E265 - the race row has it as a hole too)
  $82:E7D4  BPL at $E7D2 not taken: a negative curve (race $E27E-$E28F)
  $82:E8FA  the BEQ (db $F0,$6B) at $E88D taken: a stream entry of kind 0 (race $E3A1 jmp $E407 ->
            $E407: $45EC = lane << 1; E503's $E963-$E96E incbin)

Unsure:
  - The handler table at $82:826E (read through track_event_run at kind + $68): its entries are
    data I could not see. Presumably the second road's handlers ($EB45..$EBC2, writing
    $1F0C/$1F12/$1F14 and $41EC/$44EC/$42EC = view 2's tables) and $EA80. Those handlers never
    ran live in the race, but the race row's fuzz (fuzz_road_rows_build: "both roads', the
    never-run ones among them") already drives their C. An unknown handler does nothing, as in
    the race (no trap). $EB72's sign extension ($EB74, incbin) is done in C by
    track_event_place, as in the race.
  - The shape table: assumed {$E7BB flat, $E7CF curve} by the byte counts (24 bytes = 4 of
    table + 20 of flat code, the race's flat code is 20 bytes); the C only accepts $E7CF.
  - The trap at $E6DB fires after reading the first pair, before the stores (the race C would
    loop); nothing is written by then that the trap could lose.

Bench adapter (mirroring call_road_rows_build): no register outputs but DB = $83 (the PLB at
$EA47 pulls the $83 the PEA at $E503 left; the PEA/PLB pair at $E874/$E985 nets to the same);
flags judged by the bench as for the race. At the RTS: A = the word stored to $02EA, X = the second
road_height_at's last TAX (its row entry's $85 offset), Y = its TAY (the row it was given), N=1 Z=0 from the
PLB of $83, C from the CLC/ADC #$0009 chain (EOR/INC do not touch C); M/X 16-bit, DB $83. None
of A/X/Y is compared by the race row (no ALL_OUTPUTS). Row:
  {.name = "mode1_road_rows_view2", .entry = 0x82E503, .end = 0x82EA49, .source = "src/misc.c",
   .needM16 = true, .needX16 = true, .fixedD = true, .db = 0x83, .call = call_mode1_road_rows_view2,
   .fuzz = <a view-2 copy of fuzz_road_rows_build on $02D9/$02F1/$02EF/$02D7, D+$A4/$A6,
            $1E68, $1EE2/$1EE8 and the $406C.. tables>, .fuzzStack = 0x1FF1 (check: the caller
            at $82:DF9F-ish JSRs road_rows_build then $E503, so the entry SP is the race's),
   .holes = {{0x82E6DB, 0x82E6F0}, {0x82E7B7, 0x82E7CF}, {0x82E7D4, 0x82E7E7},
             {0x82E8FA, 0x82E8FD}, {0x82E963, 0x82E96F}}}
  static void call_mode1_road_rows_view2(const Regs* in, Regs* out) {
    (void)in;
    mode1_road_rows_view2();
    out->db = 0x83;
  }
Also: a declaration `void mode1_road_rows_view2(void);` in src/misc.h, and the symbol line
  func    82E503   mode1_road_rows_view2 ; road_rows_build for mode 1's bottom view (player 2's record) -> src/misc.c
*/

// TG3000_ROUTINE($82:DFA9) road_rows_build_call
void road_rows_build_call(void) { road_rows_build(); }

// the product's high word, by the native multiply (dsp4-08g: no DSP-4 port on a race path)
uint16_t road_product_hi(uint16_t a, uint16_t b) {
  return (uint16_t)((uint32_t)dsp4_multiply((int16_t)a, (int16_t)b) >> 16);
}

// TG3000_ROUTINE($81:89F5) dsp4_answers_store, folded in (dsp4-08g): the original stores the
// chip's two runs of answers; here the native $08 gives them.
// a row of the window command $08 (dsp4-08g): the row's words (its height, road 1's x and
// line, road 2's x and line) and an edge pair's, twice; each road's (address, word) answers
// stored in bank $7E (an address of $FFFF puts its word's high byte at $7F:0000)
static void road_window_row(Dsp4Window* w, uint32_t row, uint32_t at) {
  const uint16_t words[9] = {rd16(0x38EC + row), rd16(0x35EC + row), rd16(0x37EC + row), rd16(0x366C + row),
                             rd16(0x386C + row), rd16(0x3C6C + at),  rd16(0x3F6C + at),  rd16(0x3C6C + at),
                             rd16(0x3F6C + at)};
  if(words[2] != words[4]) tg3000_unported("$81:879A: the window command with the two roads' lines unequal (never run; unmeasured)");
  static uint16_t run0[512][2], run1[512][2];
  uint16_t (*runs[2])[2] = {run0, run1};
  unsigned n[2];
  dsp4_window_row(w, words, runs, n, 512);
  for(int k = 0; k < 2; k++)
    for(unsigned i = 0; i < n[k] && i < 512; i++) wr16(runs[k][i][0], runs[k][i][1]);
}

// a product's high byte, rounded and kept in 0-$FF
static uint16_t road_edge_byte(uint16_t a, uint16_t b) {
  uint16_t v = (uint16_t)(road_product_hi(a, b) + 0x0080);
  if(v & 0x8000) v = 0;
  if(v & 0xFF00) v = 0x00FF;
  return v;
}

// TG3000_ROUTINE($81:8564) road_rows_stream
bool road_rows_stream(void) {
  const uint16_t buffer = rd16(0x00B4) ? 0x2E2C : 0x318C;
  wr16(DP + 0x16, buffer);
  wr16(0x1E4E, buffer);
  wr16(DP + 0x1A, (uint16_t)((rd16(0x0226) << 1) & 0x003E));
  for(uint32_t x = buffer, n = 0; n < 0x1B; n++, x += 0x20)
    for(uint32_t k = 0; k < 0x20; k += 4) {
      wr16(x + k, 0x00FF);
      wr16(x + k + 2, 0xFF00);
    }
  uint32_t x = rd16(DP + 0x1A);
  const uint16_t row = (uint16_t)(((rd16(0x0225) >> 1) & 0x007F) << 8);
  wr16(DP + 0x1E, row);
  wr16(DP + 0x1C, (uint16_t)(road_product_hi((uint16_t)((rd16(0x3C6E + x) - rd16(0x3C6C + x)) << 1), row) + rd16(0x3C6C + x)));
  wr16(DP + 0x1E, (uint16_t)(road_product_hi((uint16_t)((rd16(0x3F6E + x) - rd16(0x3F6C + x)) << 1), rd16(DP + 0x1E)) +
                             rd16(0x3F6C + x)));
  // the windows, DSP-4 command $08, native (dsp4-08g): its 45 header words
  static const uint16_t fixed[] = {0x00FF, 0x00FF, 0x00FF, 0x00FF, 0, 0, 0, 0, 0x00A6, 0x00A6, 0x00A6, 0x00A6,
                                   0x00A5, 0x00A5, 0x00A7, 0x00A7, 0x0081, 0x007F, 0x0081, 0x007F};
  uint16_t head[45];
  for(unsigned i = 0; i < sizeof fixed / sizeof fixed[0]; i++) head[i] = fixed[i];
  const uint16_t base = rd16(DP + 0x16), p1 = rd16(0x0242), p2 = rd16(0x1EF2);
  if(p1 != p2) tg3000_unported("$81:8674: the window command with $0242 and $1EF2 unequal (never run; unmeasured)");
  uint16_t a = (uint16_t)(base + 0x035C);
  if(p1 & 0x8000) {
    a = (uint16_t)((uint16_t)(p1 << 2) + base + 0x035C);
    if(a < base) a = base;
  }
  head[20] = head[21] = a;
  wr16(DP + 0x18, a);
  a = (uint16_t)(base + 0x035E);
  if(p2 & 0x8000) {
    a = (uint16_t)((uint16_t)(p2 << 2) + base + 0x035E);
    if(a < base) a = (uint16_t)(base + 2);
  }
  head[22] = head[23] = a;
  head[24] = head[25] = (p1 & 0x8000) ? (uint16_t)(p1 + 0x0033) : 0x0033;
  head[26] = head[27] = (p2 & 0x8000) ? (uint16_t)(p2 + 0x0033) : 0x0033;
  static const uint16_t mid[] = {0xFF5B, 0xFF5B, 0xFF5B, 0xFF5B, 0x2FC8, 0x0034, 0xFF5C, 0x0035, 0x7FFF};
  for(unsigned i = 0; i < sizeof mid / sizeof mid[0]; i++) head[28 + i] = mid[i];
  head[37] = rd16(0x0202);
  head[38] = (uint16_t)(p1 + 0x0033);
  head[39] = rd16(0x1EF6);
  head[40] = (uint16_t)(p2 + 0x0033);
  x = rd16(DP + 0x1A);
  if(rd16(0x3D6E + x) & 1) {
    wr16(DP + 0x1C, rd16(0x3C6C + x));
    wr16(DP + 0x1E, rd16(0x3F6C + x));
  }
  for(int i = 0; i < 2; i++) {
    head[41 + 2 * i] = rd16(DP + 0x1C);
    head[42 + 2 * i] = rd16(DP + 0x1E);
  }
  Dsp4Window win;
  const uint16_t w = dsp4_window_begin(&win, head);
  const uint16_t fill = (uint16_t)(0 - p1);
  if(!(fill & 0x8000) && fill != 0) {  // $0242 negative: the lines above the camera's filled
    uint32_t at = rd16(DP + 0x18);
    for(uint16_t n = fill < 0x00D8 ? fill : 0x00D8; n != 0; n--) {
      at = (uint16_t)(at + 4);
      wr16(at, w);
    }
  }
  wr16(DP + 0x14, 2);
  do {
    x = rd16(DP + 0x1A);
    road_window_row(&win, rd16(DP + 0x14), (rd16(0x3D6E + x) & 1) ? x : x + 2);
    if(rd16(0x3D6E + (uint32_t)rd16(DP + 0x1A)) & 1)  // sent again: the answers may land anywhere
      road_window_row(&win, rd16(DP + 0x14), rd16(DP + 0x1A) + 2);
    wr16(DP + 0x1A, (uint16_t)(rd16(DP + 0x1A) + 2));
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 2));
  } while(rd16(DP + 0x14) != rd16(0x0190));
  const bool far = dsp4_window_end(&win) != 0;
  static const uint8_t hdma_near[] = {0xC2, 0xB0, 0xA1}, hdma_far[] = {0xC8, 0xB0, 0x21, 0x20, 0x42, 0x82};
  wr16(DP + 0xC8, far ? 1 : 0);
  for(int i = 0; i < 3; i++) wr8(DP + 0xB6 + (uint32_t)i, far ? hdma_far[i] : hdma_near[i]);
  for(int i = 0; i < 3; i++) wr8(DP + 0xB9 + (uint32_t)i, far ? hdma_far[3 + i] : rd8(0x4E55 + 2 * (uint32_t)i));  // never run when far
  wr16(DP + 0x14, 0x3FFF);
  wr16(DP + 0x16, far ? 0xC001 : 0x3FFF);
  for(uint32_t r = 2;; ) {
    uint16_t v = rd16(0x386C + r);
    if(v == rd16(DP + 0x14) || cmp_n(v, rd16(DP + 0x14))) {
      wr16(DP + 0x14, v);
      wr16(DP + 0x18, (uint16_t)r);
    }
    v = rd16(0x37EC + r);
    const bool take = far ? !cmp_n(v, rd16(DP + 0x16)) : (v == rd16(DP + 0x16) || cmp_n(v, rd16(DP + 0x16)));
    if(take) {
      wr16(DP + 0x16, v);
      wr16(DP + 0x1A, (uint16_t)r);
    }
    r = (uint16_t)(r + 2);
    if(r == rd16(0x0194)) break;
  }
  bool split = false;
  if(cmp_n(rd16(DP + 0x16), rd16(DP + 0x14))) {  // never run
    split = true;
    x = rd16(DP + 0x1A);
    wr16(DP + 0x18, rd16(0x34EC + x));
    wr16(DP + 0x1C, rd16(0x38EC + x));
    x = (uint16_t)(((rd16(0x0226) << 1) & 0x003E) + rd16(DP + 0x1A));
    wr16(DP + 0x1A, (uint16_t)-(rd16(0x3F6C + x) + rd16(DP + 0x18)));
    wr16(DP + 0x18, (uint16_t)-(rd16(0x3C6C + x) + rd16(DP + 0x18)));
    const uint16_t lo = road_edge_byte((uint16_t)(rd16(DP + 0x18) << 1), rd16(DP + 0x1C));
    const uint16_t hi = road_edge_byte((uint16_t)(rd16(DP + 0x1A) << 1), rd16(DP + 0x1C));
    wr16(DP + 0x18, (uint16_t)(hi << 8 | lo));
    wr16(DP + 0x14, (uint16_t)(((uint16_t)(rd16(DP + 0x14) + 0x00A5) << 2) + rd16(0x1E4E)));
    uint32_t at = (uint16_t)(((uint16_t)(rd16(DP + 0x16) + 0x00A5) << 2) + rd16(0x1E4E));
    do {
      wr16(0x0002 + at, rd16(DP + 0x18));
      at = (uint16_t)(at + 4);
    } while(at != rd16(DP + 0x14));
  }
  uint16_t e = (uint16_t)(rd16(0x00EA) + 0x0011);
  if(e == tg3000_rom16(0x83A422)) e = tg3000_rom16(0x83A411);
  wr16(0x00EA, e);
  return split;
}

/*
 * Differences applied (race $81:8564 -> view 1 $81:DBAC -> view 2 $81:E0F8)
 *
 *  buffer flag      $00B4 -> $00B4 -> $00B6           ($856B / $DBB3 / $E0FF)
 *  buffers          $2E2C,$318C -> same -> $2FDC,$333C ($8568 / $DBB0 / $E0FC, $E104)
 *  buffer saved at  $1E4E -> $1E4E -> $1E50           ($8575 / $DBBD / $E109)
 *  segment word     $0226 -> $0226 -> $02D9           ($8578 / $DBC0 / $E10C)
 *  row byte         $0225 -> $0225 -> $02D8           ($85DA / $DC88 / $E1D1)
 *  clear            $1B x $20 bytes -> 6 x $40 + $20 ($1A0 bytes) -> the same, but its last $20
 *                   bytes all $00FF (no LDA #$FF00 between $E1A3 and $E1A6)
 *  edge tables      $3C6C/$3C6E/$3F6C/$3F6E -> same -> $41EC/$41EE/$44EC/$44EE
 *  bit table        $3D6E -> $3D6E -> $42EE
 *  window bases     D+$16 + $035C / $035E -> + $019C / $019E (both views) ($DD3B, $DD61)
 *  words p1, p2     $0242, $1EF2 -> same -> $02F5, $1EFC
 *  header 28-31, 34 $FF5B, $FF5C -> $FFCB, $FFCC (both views) ($DD92, $DDAD)
 *  header 32        $2FC8 -> $2FC8 -> $3178          ($86F3 / $DDA1 / $E2EA)
 *  header 37, 39    $0202, $1EF6 -> same -> $02B5, $1F00
 *  row tables       $38EC/$35EC/$37EC/$366C/$386C -> same -> $392C/$362C/$382C/$36AC/$38AC
 *  answer store     JSR $89F5 -> JSR $E0A3 -> JSR $E5DC (copies of $89F5; folded)
 *  row loop end     $0190 -> $0190 -> $0192;  JMP $879C -> JMP $DE4A -> JMP $E393
 *  view 2           an extra LDX $14 at $E451 (no effect)
 *  far flag         D+$C8 -> D+$C8 -> D+$CA (STZ, 16-bit)
 *  HDMA bytes       D+$B6..$BB -> same -> D+$C2..$C7; $7E:4E55/57/59 -> same -> $7E:4E5B/5D/5F
 *  scan end         $0194 -> $0194 -> $0196
 *  $00EA step       race and view 1 add $11 (wrapping $A422 -> $A411); view 2 does not:
 *                   its no-split JMP $E5DA lands on PLB / RTL
 *
 * Not ported (traps), because the listing has incbin there (the code is not disassembled, not
 * absent: each gap is the race's code's length): $0242/$1EF2 negative ($DD27..$DD37 $11 bytes,
 * $DD4B..$DD5D $13, $DD6F..$DD74 6, $DD83..$DD88 6; view 2 $E270, $E294, $E2B8, $E2CC), the
 * fill above the camera ($DE18..$DE35 $1E; view 2 $E361), the far windows ($DF79..$DFC7 $4F;
 * view 2 $E4C4), the split fill ($DFCE..$E08E $C1; view 2 $E519..$E5D9). The task's "lacks the
 * asl asl clc adc $16", "lacks clc adc #$0033 bra" and "lacks the clamp to $D8" are these gaps.
 * The views' bases for negative words are thus not decoded; only the non-negative ones are known.
 *
 * Uncertain:
 *  - The race's two "unequal" traps (p1 != p2; the roads' lines unequal) are kept with the
 *    views' addresses: unmeasured for mode 1 as for the race.
 *  - src/dsp4.c's window reads only header words 20, 22, 24, 26 and 38-44; it ignores 28-36,
 *    so the views' $FFCB/$FFCC (race $FF5B/$FF5C) and view 2's $3178 do not reach it. If those
 *    words bound the window on the chip (a half screen's lower limit), the native answers
 *    could differ for mode 1: to measure against the firmware (not fixed here).
 *  - Return value always false (the split path traps); an adapter like road_rows_stream's would
 *    report X = $0194 / $0196 and, for view 2, A not $00EA's new value (no ADC #$0011 / CMP
 *    #$A422 there: its A, C, V come from the scan's CMP / the end's state instead).
 */

uint16_t xba16(uint16_t v) { return (uint16_t)(v << 8 | v >> 8); }

// The same product by the native multiply (dsp4-00a, the port's request: no DSP-4 port on a race
// path): road_rows_project and road_rows_project2, and the VS road's passes (dsp4-0d-1).
void road_product32(uint16_t a, uint16_t b, uint16_t* lo, uint16_t* hi) {
  const uint32_t p = (uint32_t)dsp4_multiply((int16_t)a, (int16_t)b);
  *lo = (uint16_t)p;
  *hi = (uint16_t)(p >> 16);
}

// The colour road ($0F, $10; port-req-U): with D+$E4 not negative (the Infra-Red item, $039C, chose
// the colour word D+$E4 from $83:95F1), each object's four colour words are sent to the chip with a
// weight (the first from $83:ACEC by the row D+$14, the others from $7E:6C33) and its answers, the
// colours blended toward D+$E4 (src/dsp4.c's dsp4_colour_blend, dsp4-0f-2), are stored instead of
// the copy: $7E:(D+$18 - 8) + 1, +3, +5, +7, and D+$18 goes down by 8 as the copy's.
// (two-race-13: mode 1's views blend toward their own words, D+$E4 with the weights at $7E:6C33 and
// D+$E6 with those at $7E:7C73)
void road_colour_object_at(uint32_t src, uint16_t towardsAt, uint32_t weights) {
  const uint16_t y = (uint16_t)(rd16(DP + 0x18) - 8);
  wr16(DP + 0x18, y);
  const uint32_t row = rd16(DP + 0x14);
  const uint16_t towards = rd16((uint16_t)(DP + towardsAt));
  for(uint32_t j = 0; j < 4; j++) {
    const uint16_t w = j == 0 ? bus_rd16(tg3000_rom(0x83ACEC) + row) : rd16(weights + row);
    bus_wr16(0x7E0001 + (uint32_t)y + 2 * j, dsp4_colour_blend(towards, (int16_t)w, bus_rd16(src + 2 * j)));
  }
}
static void road_colour_object(uint32_t src) { road_colour_object_at(src, 0xE4, 0x6C33); }

// two-race-12/-15: a road edge, when the row's word at the track table + $27E is negative: DSP-4
// $8001 and 3 words (the row's height at the rows' table + $3FE + D+$24, then two offsets from the
// track tables), src/dsp4.c's dsp4_road_edge. The race's ($85:B75D: tables $3AEC, rows $34EC) and
// mode 1's views' ($83:D547, the race's bytes; $83:D0F6: tables $406C, rows $352C).
void road_edge_send(Dsp4Road* road, uint16_t tab, uint16_t rows, uint32_t k) {
  const uint16_t edge = rd16(tab + 0x27E + k);
  if(!(edge & 0x8000)) return;
  uint16_t e[3];
  e[0] = rd16(rows + 0x3FE + (uint32_t)rd16(DP + 0x24));  // the row's height, just stored
  if(edge & 0x0002) {
    wr16(DP + 0x20, (uint16_t)(int16_t)(int8_t)rd8(tab + 1 + k));
    const uint16_t d = (uint16_t)(rd16(tab + 0x302 + k) - rd16(tab + 0x304 + k));
    e[1] = (uint16_t)-(uint16_t)(d + rd16(tab + 0x302 + k));
    e[2] = (uint16_t)(d - rd16(DP + 0x20));
  } else {
    wr16(DP + 0x20, (uint16_t)(int16_t)(int8_t)rd8(tab - 1 + k));  // (its negative byte never ran)
    e[1] = rd16(tab + 0x300 + k);
    e[2] = (uint16_t)(rd16(tab + 0x300 + k) - rd16(tab + 0x2FE + k) - rd16(DP + 0x20));
  }
  dsp4_road_edge(road, e);
}

// TG3000_ROUTINE($85:B3D7) road_rows_project
void road_rows_project(void) {
  const bool small = rd16(0x00B4) != 0;
  const uint16_t band = small ? 0x0023 : 0x0045;
  wr16(DP + 0x18, small ? 0x272B : 0x282B);
  wr16(DP + 0x1A, small ? 0x06BC : 0x0D7C);
  wr16(DP + 0x1C, small ? 0x0004 : 0x01A4);
  wr16(DP + 0x14, (uint16_t)(0x0080 - ((rd16(0x0225) >> 1) & 0x007E)));
  wr16(DP + 0x16, (uint16_t)((rd16(0x0226) << 1) & 0x003E));
  const uint32_t x = rd16(DP + 0x16);
  const uint16_t at = rd16(DP + 0x14);
  const uint16_t ahead = xba16((uint16_t)((uint16_t)(0x0080 - at) >> 1)), behind = xba16((uint16_t)(at >> 1));
  uint16_t lo, hi;
  road_product32(rd16(0x3AEC + x), 0xFC00, &lo, &hi);
  wr16(0x0174, (uint16_t)(hi + (lo >= 0x8000 ? 1 : 0)));
  road_product32(rd16(0x3B6E + x), ahead, &lo, &hi);
  wr16(DP + 0x1E, (uint16_t)(rd16(0x0208) - (uint16_t)(hi << 2 | lo >> 14)));
  road_product32(rd16(0x0208), behind, &lo, &hi);
  wr16(DP + 0x20, (uint16_t)(hi << 2 | lo >> 14));
  road_product32(rd16(0x3AEE + x), ahead, &lo, &hi);
  {
    const uint16_t d = (uint16_t)-(uint16_t)(hi << 2 | lo >> 14);
    const uint32_t c1 = (hi >> 14) & 1;  // the second ROL's carry, into the ADC
    const uint32_t s = (uint32_t)rd16(0x020B) + d + c1;
    wr16(DP + 0x26, (uint16_t)s);
    wr16(DP + 0x28, (uint16_t)(sext8(rd8(0x020D)) + ((d & 0x8000) ? 0xFFFF : 0) + (s >> 16)));
  }
  road_product32(rd16(DP + 0x26), behind, &lo, &hi);
  wr16(DP + 0x2A, hi);
  wr16(DP + 0x2C, (hi & 0x8000) ? 0xFFFF : 0);
  {
    const uint16_t top = (uint16_t)(rd16(DP + 0x28) + ((rd16(DP + 0x26) & 0x8000) ? 1 : 0));
    road_product32(top, behind, &lo, &hi);
    const uint32_t s = (uint32_t)lo + rd16(DP + 0x2A);
    const uint16_t h = (uint16_t)(hi + rd16(DP + 0x2C) + (s >> 16));
    wr16(DP + 0x2A, (uint16_t)(s << 2));
    wr16(DP + 0x2C, (uint16_t)(h << 2 | (uint16_t)s >> 14));
  }
  wr16(0x4CFD + (uint32_t)band, 0);
  // the road, DSP-4 command $01, native (dsp4-01t); with D+$E4 not negative $0F, the same road with
  // the objects' colours blended (road_colour_object)
  const bool colour = !(rd16(DP + 0xE4) & 0x8000);
  const uint16_t p = rd16(0x0242);
  const bool in = (p & 0x8000) != 0;
  if(in) tg3000_unported("$85:B54B: the road with $0242 negative (never run; the native road unmeasured there)");
  uint16_t head[15];
  head[0] = 0;
  head[1] = (uint16_t)(p + 0x0033);
  wr16(0x4CFD + (uint32_t)band, in ? (uint16_t)(p + 0x0033 + 0x00A9) : 0x00DC);
  head[2] = in ? (uint16_t)(p + 0x0033) : 0x0033;
  head[3] = 0xFF5B;
  head[4] = 0x00BF;
  head[5] = in ? (uint16_t)(p + 0x00DC) : 0x00DC;
  head[6] = rd16(0x0200);
  uint16_t v = rd16(0x0202);
  if(v != 0) {
    v = (uint16_t)(v - 1);
    if(v & 0x8000) v = (uint16_t)(v + 2);
  }
  head[7] = v;
  head[8] = 0x0180;
  head[9] = in ? (uint16_t)((uint16_t)(p << 2) + rd16(DP + 0x1A)) : rd16(DP + 0x1A);
  head[10] = 0x00C0;
  wr16(DP + 0x22, (uint16_t)(band - 1));
  head[11] = (uint16_t)(rd16(DP + 0x1D) & 0xFF00);
  head[12] = sext8(rd8(DP + 0x1F));
  head[13] = (uint16_t)((rd16(DP + 0x25) & 0xFF00) | rd8(0x020A));
  head[14] = rd16(DP + 0x27);
  Dsp4Road road;
  dsp4_road_start(&road, head);
  wr16(DP + 0x24, 2);
  bool first = true;
  do {
    const uint32_t row = rd16(DP + 0x14);
    wr16(DP + 0x30, bus_rd16(tg3000_rom(0x83ACEC) + row));
    uint16_t firstWords[3];
    if(first) {
      firstWords[0] = rd16(DP + 0x20);
      firstWords[1] = (uint16_t)(rd16(DP + 0x29) & 0xFF00);
      firstWords[2] = rd16(DP + 0x2B);
    }
    uint32_t k = rd16(DP + 0x16);
    const uint16_t track[3] = {rd16(0x3B6E + k), rd16(0x3AEE + k), rd16(0x3BEC + k)};
    wr16(DP + 0x16, (uint16_t)(k + 2));
    uint16_t answer[4];
    static uint16_t lines[512][3];
    const uint16_t count = (uint16_t)dsp4_road_row(&road, rd16(DP + 0x30), first ? firstWords : NULL, track, answer, lines, 512);
    first = false;
    k = rd16(DP + 0x24);
    wr16(0x34EC + k, answer[0]);
    wr16(0x35EC + k, answer[1]);
    wr16(0x36EC + k, answer[2]);
    wr16(0x37EC + k, answer[3]);
    wr16(0x38EC + k, rd16(DP + 0x30));
    wr16(0x39EC + k, rd16(DP + 0x14));
    wr16(DP + 0x24, (uint16_t)(k + 2));
    if(count != 0) {
      const uint32_t b = rd16(DP + 0x22);
      wr8(0x4CFD + b, (uint8_t)(rd8(0x4CFE + b) - (uint8_t)count));
      const uint32_t s = rd16(0x3CEA + (uint32_t)rd16(DP + 0x16));  // the object's bytes in bank $90
      if(colour) road_colour_object(0x900000 + (uint16_t)(s - 7));
      else {
        const uint16_t y = rd16(DP + 0x18);  // copied (MVP, top down)
        for(uint16_t i = 0; i < 8; i++) wr8((uint16_t)(y - i), bus_rd8(0x900000 + (uint16_t)(s - i)));
        wr16(DP + 0x18, (uint16_t)(y - 8));
      }
      for(uint16_t n = 0; n < count && n < 512; n++) {
        const uint32_t i = lines[n][0];
        wr16(0x0798 + i, lines[n][1]);  // in low WRAM (DB $30)
        wr16(0x0796 + i, lines[n][2]);
      }
      wr16(DP + 0x22, (uint16_t)(rd16(DP + 0x22) - 1));
    }
    k = rd16(DP + 0x16);
    road_edge_send(&road, 0x3AEC, 0x34EC, k);  // two-race-12: a road edge ($85:B75D; the TAS's)
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 0x0080));
  } while(rd16(DP + 0x14) < 0x0E00);
  wr16(DP + 0x90, rd16(DP + 0x24));
  uint16_t end = 0;
  if(in) {
    end = (uint16_t)(p + 0x00DC);
    if((uint16_t)(end - 4) & 0x8000) end = 4;
  }
  wr16(0x4CFD + (uint32_t)band, end);
  wr16(0x0164, rd16(DP + 0x22));
  wr16(0x015C, (uint16_t)(rd16(DP + 0x18) + 1));
  wr16(0x1E3E, rd16(DP + 0x1A));
}

/*
 * Differences applied (race road_rows_project $85:B3D7 -> view 1 $83:D1C1 -> view 2 $83:CD70):
 *  selector            $00B4 -> $00B4 ($D1D5) -> $00B6 ($CD84, $D18D)
 *  D+$18 small/big     $272B/$282B -> same ($D1C8/$D1DD) -> $2B2B/$2C2B ($CD77/$CD8C)
 *  D+$1A small/big     $06BC/$0D7C -> $019C/$033C ($D1CB/$D1E0) -> $019C/$033C ($CD7A/$CD8F)
 *  D+$1C small/big     $0004/$01A4 -> same -> same
 *  record              $0200.. -> same -> $02B3..: $0225/$0226 -> $02D8/$02D9, $0208 -> $02BB,
 *                      $020A -> $02BD, $020B -> $02BE, $020D -> $02C0, $0200/$0202 -> $02B3/$02B5,
 *                      $0242 -> $02F5
 *  tables              $3AEC/$3AEE/$3B6E/$3BEC/$3CEA/$3D6A -> same ->
 *                      $406C/$406E/$40EE/$416C/$426A/$42EA (the edge's $3AEB/$3AED/$3DEA..$3DF0
 *                      -> $406B/$406D/$436A..$4370: not ported, behind the edge trap)
 *  first word          $0174 -> $0174 ($D225) -> $0178 ($CDD4)
 *  band bytes          $4CFD/$4CFE -> same -> $4D95/$4D96
 *  band start, head 5  $00DC/$00DC -> $006C/$006C ($D349, $D379) -> $00DC/$00DC ($CEF8, $CF28)
 *  head 3              $FF5B -> $FFCB ($D362) -> $FFCB ($CF11)
 *  head 8, 10, 4       $0180, $00C0, $00BF -> same -> same
 *  command word        D+$E4 -> D+$E4 -> D+$E6 ($CEC8, $D026)
 *  row answers         $34EC..$39EC -> same -> $352C..$3A2C
 *  object source       $7E6C33 (colour path only; the race's ported, port-req-U) -> same -> $7E7C73
 *                      (not used: mode 1's $0F traps)
 *  lines' pairs        $0798/$0796 -> same -> $0AF8/$0AF6
 *  D+$24's copy        D+$90 -> D+$90 ($D5D9) -> D+$92 ($D188)
 *  tail                $0164/$015C/$1E3E -> same -> $0166/$015E/$1E42
 *  traps               $0F: $85:B533 (ported: road_colour_object, port-req-U) -> $83:D31D -> $83:CECC
 *                      +$42 negative: $85:B54B -> $83:D335 -> $83:CEE4 (incbin in both views; the
 *                      later tests' incbins $D356/$D373/$D39D/$D5EE and $CF05/$CF22/$CF4C/$D19D
 *                      are unreachable after it)
 *                      edge: $85:B75D -> $83:D547 (the whole edge block $D547..$D5BF is incbin,
 *                      $79 bytes = the race's $B75D..$B7D5) -> $83:D0F6 (decoded; its two
 *                      ORA #$FF00 at $D118/$D158 are incbin)
 *
 * Checked mechanically (a script pairing the three listings by offset from the entry): every
 * operand that differs is in the list above; the rest are the labels.
 *
 * Unsure:
 *  - View 2's edge block ($83:D0F6..$D16E) is decoded without "static" tags, so some trace ran it
 *    (only its two ORA #$FF00, $D118/$D158, are incbin). It traps here, as the race's ($85:B75D,
 *    also decoded) does in road_rows_project: src/dsp4.c's road (dsp4_road_row) has no $8001
 *    edge entry. View 2 may therefore trap on a mode 1 movie. Porting it would need that entry;
 *    the block's WRAM side effect is D+$20 (the sign-extended byte at tab+$1/tab-$1 + D+$16),
 *    its chip words the previous row's rows+$3FE word and the tab+$282.. differences.
 *  - The record's +$42 negative arithmetic (head words 1, 2, 5, 9, the band start, the end clamp)
 *    is absent here, not computed after the trap as the race C does: the listing has incbin there.
 *    tg3000_unported does not return, so the end's band store is always 0.
 *  - The adapter (not written): RTL; A = D+$1A, X = the band ($23/$45), Y = at18's value ($015C /
 *    $015E), DB = $83 (PLB: N set, Z clear), C set (the rows' CMP #$0E00), V clear, as
 *    call_road_rows_project with $0242 non-negative.
 *  - The fuzz's chip script must match the native road (dsp4_road_row) as the race's row does;
 *    the per-view tables need their own bank-$90 pointers (tab + $1FE) when a row draws.
 */

// an object's source byte: bank $90 (ROM) when the pointer is negative, else bank $7E (road_object_word,
// its words for the chip, went with $0F and $10 in dsp4-07b)
uint8_t road_object_byte(bool rom, uint16_t at) { return rom ? bus_rd8(0x900000 + at) : rd8(at); }

// TG3000_ROUTINE($85:B828) road_rows_project2
void road_rows_project2(void) {
  const bool small = rd16(0x00B4) != 0;
  const uint16_t band = small ? 0x0023 : 0x0045;
  wr16(DP + 0x18, small ? 0x292B : 0x2A2B);
  wr16(DP + 0x1A, small ? 0x035C : 0x050C);
  wr16(DP + 0x1C, small ? 0x0004 : 0x01A4);
  wr16(DP + 0x14, (uint16_t)(0x0080 - ((rd16(0x0225) >> 1) & 0x007E)));
  wr16(DP + 0x16, (uint16_t)((rd16(0x0226) << 1) & 0x003E));
  const uint32_t x = rd16(DP + 0x16);
  const uint16_t at = rd16(DP + 0x14);
  const uint16_t ahead = xba16((uint16_t)((uint16_t)(0x0080 - at) >> 1)), behind = xba16((uint16_t)(at >> 1));
  wr16(0x376C, rd16(0x3E6C + x));
  wr16(0x356C, rd16(0x3DEC + x));
  uint16_t lo, hi;
  road_product32((uint16_t)((rd16(0x3E6E + x) - rd16(0x3E6C + x)) << 1), (uint16_t)((rd16(0x0224) >> 1) & 0xFF00), &lo, &hi);
  wr16(0x1EF2, (uint16_t)(rd16(0x0242) + hi + rd16(0x3E6C + x)));
  road_product32(rd16(0x3AEC + x), 0xFC00, &lo, &hi);
  wr16(0x017C, (uint16_t)(hi + (lo >= 0x8000 ? 1 : 0)));
  road_product32(rd16(0x3B6E + x), ahead, &lo, &hi);
  wr16(DP + 0x1E, (uint16_t)(rd16(0x1EDA) - (uint16_t)(hi << 2 | lo >> 14)));
  road_product32(rd16(0x3AEE + x), ahead, &lo, &hi);
  wr16(DP + 0x26, (uint16_t)-(uint16_t)(hi << 2 | lo >> 14));
  road_product32(rd16(DP + 0x26), behind, &lo, &hi);
  wr16(DP + 0x2A, (uint16_t)(hi << 2 | lo >> 14));
  wr16(0x4D49 + (uint32_t)band, 0);
  // the second road, DSP-4 command $07, native (dsp4-07b; $10, with the chip's own objects, never ran)
  const bool colour = !(rd16(DP + 0xE4) & 0x8000);  // $10: the colour road (road_colour_object)
  const uint16_t q = rd16(0x1EF2);
  const bool in = (q & 0x8000) != 0;
  if(in) tg3000_unported("$85:B96F: the second road with $1EF2 negative (never run; the native road unmeasured there)");
  uint16_t head[11];
  head[0] = 0;
  head[1] = (uint16_t)(q + 0x0033);
  wr16(0x4D49 + (uint32_t)band, 0x00DC);
  head[2] = 0x0033;
  head[3] = 0xFF5B;
  head[4] = 0x00BF;
  head[5] = 0x00DC;
  head[6] = rd16(0x1EF4);
  head[7] = rd16(0x1EF6);
  head[8] = 0x0180;
  head[9] = rd16(DP + 0x1A);
  head[10] = 0x00C0;
  wr16(DP + 0x22, (uint16_t)(band - 1));
  wr16(DP + 0x24, 2);
  Dsp4Road road;
  dsp4_road2_start(&road, head);
  do {
    wr16(DP + 0x30, bus_rd16(tg3000_rom(0x83ACEC) + (uint32_t)rd16(DP + 0x14)));
    uint32_t r = rd16(DP + 0x24), k = rd16(DP + 0x16);
    const uint16_t words[6] = {rd16(DP + 0x30), rd16(0x37EC + r), rd16(0x3E6E + k), rd16(0x35EC + r), rd16(0x3DEE + k),
                               rd16(0x3BEC + k)};
    k += 2;
    wr16(DP + 0x16, (uint16_t)k);
    wr16(0x376C + r, (uint16_t)(rd16(0x3E6C + k) + rd16(0x36EC + r)));
    wr16(0x356C + r, (uint16_t)(rd16(0x3DEC + k) + rd16(0x34EC + r)));
    uint16_t answer[2];
    static uint16_t lines[512][3];
    const uint16_t count = (uint16_t)dsp4_road2_row(&road, words, answer, lines, 512);
    wr16(0x366C + r, answer[0]);
    wr16(0x386C + r, answer[1]);
    wr16(0x396C + r, rd16(DP + 0x30));
    wr16(0x3A6C + r, rd16(DP + 0x14));
    wr16(DP + 0x24, (uint16_t)(r + 2));
    if(count != 0) {
      const uint32_t b = rd16(DP + 0x22);
      wr8(0x4D49 + b, (uint8_t)(rd8(0x4D4A + b) - (uint8_t)count));
      const uint16_t s = rd16(0x3FEC + (uint32_t)rd16(DP + 0x16));  // the object's bytes
      if(colour) {  // from bank $90 or $7E by the sign of the object's first byte's address (s - 7)
        const uint16_t at = (uint16_t)(s - 7);
        road_colour_object(((at & 0x8000) ? 0x900000 : 0x7E0000) + at);
      } else {
        const bool rom = (s & 0x8000) != 0;  // copied (MVP, top down), from bank $90 or $7E by its sign
        const uint16_t y = rd16(DP + 0x18);
        for(uint16_t i = 0; i < 8; i++) wr8((uint16_t)(y - i), road_object_byte(rom, (uint16_t)(s - i)));
        wr16(DP + 0x18, (uint16_t)(y - 8));
      }
      for(uint16_t n = 0; n < count && n < 512; n++) {
        const uint32_t i = lines[n][0];
        wr16(0x0E58 + i, lines[n][1]);  // in low WRAM (DB $30)
        wr16(0x0E56 + i, lines[n][2]);
      }
      wr16(DP + 0x22, (uint16_t)(rd16(DP + 0x22) - 1));
    }
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 0x0080));
  } while(rd16(DP + 0x14) < 0x0E00);
  wr16(DP + 0x94, rd16(DP + 0x24));
  uint16_t end = 0;
  if(in) {
    end = (uint16_t)(q + 0x00DC);
    if((uint16_t)(end - 4) & 0x8000) end = 4;
  }
  wr16(0x4D49 + (uint32_t)band, end);
  wr16(0x0168, rd16(DP + 0x22));
  wr16(0x0160, (uint16_t)(rd16(DP + 0x18) + 1));
  wr16(0x1E40, rd16(DP + 0x1A));
}

// TG3000_ROUTINE($8A:8768) track_preview_maybe
bool track_preview_maybe(void) {
  const uint16_t track = rd16(0x1536);
  if(!(bus_rd16(0x8A9351 + (uint32_t)(uint16_t)(track << 3)) & 0x0002)) return false;
  track_tiles_preview(track);
  return true;
}
