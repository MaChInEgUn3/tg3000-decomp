// SPDX-License-Identifier: GPL-3.0-or-later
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

// TG3000_ROUTINE($81:F251) cars_order_nop
void cars_order_nop(void) {}

// TG3000_ROUTINE($8A:8001) clear_dp_scratch (long call)
void clear_dp_scratch(void) {
  for(int i = 0x7E; i >= 0; i -= 2) wr16(DP + 0x14 + i, 0);
}

#define ORDER_LIST 0x1E6A   // 20 words
#define ORDER_LAST 0x1E90
#define ORDER_NEXT 0xFACD   // in bank $7E

// TG3000_ROUTINE($81:F1FC) cars_order_relink
uint16_t cars_order_relink(void) {
  uint16_t index = rd16(ORDER_LIST);
  for(uint16_t i = 0; i < 0x26; i += 2) {
    uint16_t value = rd16(ORDER_LIST + 2 + i);
    wr16(ORDER_NEXT + index, value);
    index = value;
  }
  uint16_t first = rd16(ORDER_LIST);
  wr16(ORDER_NEXT + rd16(ORDER_LAST), first);
  return first;
}

// TG3000_ROUTINE($8A:A216) sprite_frame_column
void sprite_frame_column(uint16_t entry) {
  uint16_t slot = take_slot(DP + 0x8C);
  wr16(0x0500 + slot, 0xFFFF);
  wr16(0x0600 + slot, rd16(0x0D60 + entry));
  wr16(0x0700 + slot, rd16(0x0D68 + entry));
  wr16(0x0800 + slot, 0x3002);
  slot = take_slot(DP + 0x8C);
  wr16(0x0500 + slot, 0xFFFF);
  wr16(0x0600 + slot, rd16(0x0D60 + entry));
  wr16(0x0700 + slot, (uint16_t)(rd16(0x0D68 + entry) + 2 * rd16(DP + 0x4C)));
  wr16(0x0800 + slot, 0xB002);
  wr16(0x0D60 + entry, (uint16_t)(rd16(0x0D60 + entry) + 8));
}

// TG3000_ROUTINE($8A:92CF) scene_object_small
uint16_t scene_object_small(uint16_t slot) {
  uint16_t x = rd16(DP + 0x7A), y = rd16(DP + 0x7C);
  wr16(0x06C0 + slot, x);
  wr16(0x06C2 + slot, (uint16_t)(x + 0x10));
  wr16(0x07C0 + slot, y);
  wr16(0x07C2 + slot, y);
  wr16(0x05C0 + slot, 1);
  wr16(0x05C2 + slot, 1);
  wr16(0x08C0 + slot, 0x04A0);
  wr16(0x08C2 + slot, 0x04A2);
  return (uint16_t)(slot + 4);
}

// TG3000_ROUTINE($8A:B909) tilemap_offset
uint16_t tilemap_offset(void) {
  uint16_t column = (uint16_t)(rd16(DP + 0x36) << 1);
  wr16(DP + 0x36, column);
  return (uint16_t)((rd16(DP + 0x38) << 6) + column);
}

// TG3000_ROUTINE($8A:B700) text_odd_half_shift
void text_odd_half_shift(void) {
  int16_t i = (int16_t)(rd16(DP + 0x3C) - 10);
  if(i < 0) return;
  wr16(0x0D04 + (uint16_t)i, (rd16(DP + 0x5A) & 1) ? 4 : 0);
}

// TG3000_ROUTINE($8A:A264) step_toward: $0D80,x towards $0D88,x
// TG3000_ROUTINE($8A:A27D) step_toward: $0D70,x towards $0D78,x
// TG3000_ROUTINE($8A:A296) step_toward: $0D68,x towards $0D90,x
uint16_t step_toward(uint16_t value, uint16_t target, uint16_t steps, uint16_t* last_diff) {
  for(;;) {
    uint16_t diff = (uint16_t)(rd16(target) - rd16(value));
    *last_diff = diff;
    if(diff == 0) return steps;
    wr16(value, (uint16_t)(rd16(value) + ((int16_t)diff < 0 ? -1 : 1)));
    if(--steps == 0) return 0;
  }
}

// TG3000_ROUTINE($8A:9C19) byte_buffer_push (8-bit A)
void byte_buffer_push(uint8_t b) {
  uint16_t i = rd16(DP + 0x58);
  wr8(0x17D00 + i, b);
  wr16(DP + 0x58, (uint16_t)(i + 1));
  wr8(DP + 0x60, (uint8_t)(rd8(DP + 0x60) + 1));
}

// TG3000_ROUTINE($8A:B942) wipe_columns_step
void wipe_columns_step(void) {
  uint16_t base = rd16(DP + 0x70);
  for(int row = 0; row < 0x1C; row++) {
    uint32_t ptr = ((uint32_t)rd8(DP + 0x72) << 16) | rd16(DP + 0x70);
    uint16_t cols[2] = {rd16(DP + 0x76), rd16(DP + 0x74)};
    for(int k = 0; k < 2; k++) {
      if(bus_rd16(ptr + cols[k]) != 0x003D) wr16(DP + 0x78, (uint16_t)(rd16(DP + 0x78) + 1));
      bus_wr16(ptr + cols[k], 0x003D);
    }
    wr16(DP + 0x70, (uint16_t)(rd16(DP + 0x70) + 0x40));
  }
  wr16(DP + 0x70, base);
  wr16(DP + 0x76, (uint16_t)(rd16(DP + 0x76) + 2));
  wr16(DP + 0x74, (uint16_t)(rd16(DP + 0x74) - 2));
}

// TG3000_ROUTINE($8A:A47E) clear_object_slots
void clear_object_slots(void) {
  wr16(DP + 0x8C, 0);
  for(int i = 0xF6; i >= 0; i -= 2) wr16(0x0500 + i, 0);
}

// TG3000_ROUTINE($8A:A469) menu_frame_target_set
void menu_frame_target_set(void) {
  wr16(0x0D90, (uint16_t)((rd16(DP + 0x3C) << 3) - 0x1C));
  wr16(0x0D78, (uint16_t)(rd16(DP + 0x5A) << 3));
}

// TG3000_ROUTINE($8A:A4CF) string_list_nth
uint16_t string_list_nth(uint32_t list, uint16_t n) {
  uint32_t bank = list & 0xFF0000;
  wr16(DP + 0x44, (uint16_t)list);
  for(; n; n--) {
    while(bus_rd8(bank | rd16(DP + 0x44)) != 0) wr16(DP + 0x44, (uint16_t)(rd16(DP + 0x44) + 1));
    wr8(DP + 0x44, (uint8_t)(rd8(DP + 0x44) + 1));  // 8-bit: no carry into $0145
  }
  return rd16(DP + 0x44);
}

// TG3000_ROUTINE($80:8542) take_nibble
uint16_t take_nibble(uint16_t dp) {
  uint32_t v = ((uint32_t)rd16(dp + 0x18) << 16) | rd16(dp + 0x1A);
  wr16(dp + 0x18, (uint16_t)(v >> 12));
  wr16(dp + 0x1A, (uint16_t)(v << 4));
  return (uint16_t)(v >> 28);
}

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

// One piece of a sprite frame: a slot from take_slot with tile/attributes `tile` at
// (`x`, `y`), $0500 = $FFFF.
static void frame_piece(uint16_t tile, uint16_t x, uint16_t y) {
  uint16_t slot = take_slot(DP + 0x8C);
  wr16(0x0500 + slot, 0xFFFF);
  wr16(0x0800 + slot, tile);
  wr16(0x0600 + slot, x);
  wr16(0x0700 + slot, y);
}

// TG3000_ROUTINE($8A:A0F9) sprite_frame
void sprite_frame(uint16_t entry) {
  uint16_t diff;
  step_toward(0x0D70 + entry, 0x0D78 + entry, rd16(DP + 0x7E), &diff);
  step_toward(0x0D68 + entry, 0x0D90 + entry, rd16(DP + 0x7C), &diff);
  step_toward(0x0D80 + entry, 0x0D88 + entry, rd16(DP + 0x7A), &diff);
  uint16_t x = rd16(0x0D60 + entry), y = rd16(0x0D68 + entry), width = rd16(0x0D70 + entry);
  uint16_t row = rd16(DP + 0x4C);
  wr16(DP + 0x48, width >> 1);
  uint16_t left = (uint16_t)(x - (width >> 1) + rd16(0x0D80 + entry));
  wr16(0x0D60 + entry, left);
  frame_piece(0x3000, left, y);  // left column: corner, side, corner flipped vertically
  frame_piece(0x3001, left, (uint16_t)(y + row));
  frame_piece(0xB000, left, (uint16_t)(y + 2 * row));
  wr16(0x0D60 + entry, (uint16_t)(left + 8));
  while(rd16(0x0D70 + entry) >= 8) {  // middle columns, 8 pixels each
    wr16(0x0D70 + entry, (uint16_t)(rd16(0x0D70 + entry) - 8));
    sprite_frame_column(entry);
  }
  uint16_t right = (uint16_t)(rd16(0x0D70 + entry) + rd16(0x0D60 + entry) - 8);
  wr16(0x0D60 + entry, right);
  frame_piece(0x7000, right, y);  // right column: the left one flipped horizontally
  frame_piece(0x7001, right, (uint16_t)(y + row));
  frame_piece(0xF000, right, (uint16_t)(y + 2 * row));
  wr16(0x0D70 + entry, width);
  wr16(0x0D68 + entry, y);
  wr16(0x0D60 + entry, x);
}

#define MASK_OBJECTS 0x8A9FE9  // object offsets into $1516, $FFFF-terminated
#define MASK_TABLE   0x8A9FF9  // one mask word per value of $0158

// TG3000_ROUTINE($8A:9FA1) menu_items_mask_apply
void menu_items_mask_apply(void) {
  uint16_t mask = rom16(MASK_TABLE + 2 * rd16(DP + 0x58));
  for(uint16_t i = 0;; i += 2, mask >>= 1) {
    uint16_t object = rom16(MASK_OBJECTS + i);
    if(object == 0xFFFF) return;
    uint16_t flags = rd16(0x1516 + object);
    wr16(0x1516 + object, (mask & 1) ? (uint16_t)(flags & 0xFF7F) : (uint16_t)(flags | 0x0080));
  }
}

// TG3000_ROUTINE($8A:B981) clear_tilemap_7f
void clear_tilemap_7f(void) {
  for(uint32_t i = 0; i < 0x1000; i += 2) wr16(0x10000 + i, 0x003D);
}

// TG3000_ROUTINE($8A:BC32) password_checksum_add
void password_checksum_add(void) { wr16(DP + 0x92, (uint16_t)(rd16(DP + 0x92) + rd16(0x0DCA))); }

// TG3000_ROUTINE($8A:BC7F) password_bits_clear
void password_bits_clear(void) {
  for(uint16_t i = 0; i < 0x20; i += 2) wr16(0x0DAC + i, 0);
}

// TG3000_ROUTINE($82:EC09) track_entry_span
uint16_t track_entry_span(uint16_t x) {
  uint16_t b = rd8(0x8CB5 + (uint32_t)x);
  uint16_t a = (uint16_t)(rd8(0x8CB3 + (uint32_t)x) << 4);
  if(a & 0x0800) a |= 0xF000;  // the byte is the top of a signed 12-bit value
  wr16(DP + 0x1E, (uint16_t)(b << 1));
  return (uint16_t)(a - b);
}

// TG3000_ROUTINE($8A:B91A) wipe_columns
uint16_t wipe_columns(void) {
  wr16(DP + 0x70, 0x0000);  // the map at $7F:0000
  wr16(DP + 0x72, 0x007F);
  wr16(DP + 0x76, 0);       // from the left edge and the right edge inwards
  wr16(DP + 0x74, 0x003E);
  uint16_t last = 0;
  for(int step = 0; step < 16; step++) {
    wr16(DP + 0x78, 0);
    wipe_columns_step();
    last = 0;
    if(rd16(DP + 0x78) != 0) last = wait_frames(1);
  }
  return last;
}

// (two-race-88: was set_mode_fb) a menu sound into the task's sound byte D+$FB, sent by
// sfx_queue_send; the idle timer $0D7E restarted
static void menu_sfx_set(uint8_t sound) {
  wr8(DP + 0xFB, sound);
  wr16(0x0D7E, 0x0A8C);
}

// TG3000_ROUTINE($8A:A48D) menu_sfx_click
void menu_sfx_click(void) { menu_sfx_set(0x11); }

// TG3000_ROUTINE($8A:A49E) menu_sfx_confirm
void menu_sfx_confirm(void) { menu_sfx_set(0x13); }

// TG3000_ROUTINE($8A:A4AF) menu_sfx_error (A not kept: $0A8C)
void menu_sfx_error(void) { menu_sfx_set(0x12); }

// TG3000_ROUTINE($8A:8F02) clear_sprites (long call)
void clear_sprites(void) {
  for(uint16_t i = 0; i < 0x200; i += 4) wr16(0x0900 + i, 0xE000);
}

// TG3000_ROUTINE($83:EA9B) car_handling_load
uint16_t car_handling_load(uint16_t i) {
  wr16(0x1EA2, rom16(0x86DB47 + i));
  wr16(0x1EA4, rom16(0x86DB99 + i));
  wr16(0x1EA6, rom16(0x86DBEB + i));
  wr16(0x1EAA, rom16(0x86DC3D + i));
  wr16(0x1EAC, rom16(0x86DC8F + i));
  uint16_t first = rom16(0x86DAF5 + i);
  wr16(0x1EA0, first);
  return first;
}

#define BIG_NUMBER 0x0DAC  // 16 words, $0DAC the most significant: a 256-bit number
#define BIG_WORDS 16

// TG3000_ROUTINE($8A:BB5C) password_bits_pull
uint16_t password_bits_pull(uint16_t count, bool* carry) {
  uint16_t out = 0;
  bool in = *carry;
  do {
    for(int w = 0; w < BIG_WORDS; w++) {  // shift right, `in` entering at the top
      uint16_t v = rd16(BIG_NUMBER + 2 * w);
      wr16(BIG_NUMBER + 2 * w, (uint16_t)((v >> 1) | (in ? 0x8000 : 0)));
      in = v & 1;
    }
    out = (uint16_t)((out << 1) | in);  // the bit that fell off the bottom
    uint16_t feed = rd16(DP + 0x46);
    in = (feed & 0x8000) != 0;  // the next bit in comes from $0146, which fills with 1s
    wr16(DP + 0x46, (uint16_t)((feed << 1) | 1));
  } while(--count != 0);
  *carry = in;
  return out;
}

// TG3000_ROUTINE($8A:BBF4) password_bits_push
void password_bits_push(uint16_t bits, uint16_t count) {
  do {
    bool in = bits & 1;
    bits >>= 1;
    for(int w = BIG_WORDS - 1; w >= 0; w--) {  // shift left, `in` entering at the bottom
      uint16_t v = rd16(BIG_NUMBER + 2 * w);
      wr16(BIG_NUMBER + 2 * w, (uint16_t)((v << 1) | in));
      in = (v & 0x8000) != 0;
    }
    wr16(DP + 0x84, (uint16_t)(rd16(DP + 0x84) + 1));
    password_checksum_add();
  } while(--count != 0);
}

// TG3000_ROUTINE($80:85CA) take_nibble16
uint16_t take_nibble16(uint16_t dp) {
  uint16_t v = rd16(dp + 0x1A);
  wr16(dp + 0x1A, (uint16_t)(v << 4));
  return (uint16_t)(v >> 12);
}

#define BLOCK_MAP 0x230C      // bank $7E: blocks of 2 rows x 5 words, rows $50 bytes apart
#define BLOCK_SOURCE 0x217C   // bank $7E: the same layout, copied in by track_map_block_restore
#define BLOCK_ROW 0x50
#define BLOCK_COLUMN 0x0156   // set by track_map_dot_position
#define BLOCK_ROW_INDEX 0x0158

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

#define SLOT_USED 0x17FBC   // $7F:7FBC, one word per slot: 0 free, $FFFF taken
#define SLOT_KIND 0x81041C  // the slots' kinds (low WRAM $041C through bank $81)

// TG3000_ROUTINE($8A:9BB5) slot_take_best
bool slot_take_best(uint16_t* slot) {
  for(;;) {
    uint16_t want = rd16(DP + 0x68), end = rd16(DP + 0x66);
    for(uint16_t x = 0; x != end; x = (uint16_t)(x + 2)) {
      if(rd16(SLOT_USED + (uint32_t)x) == 0 && bus_rd16(SLOT_KIND + x) == want) {
        wr16(SLOT_USED + (uint32_t)x, 0xFFFF);
        *slot = x;
        return true;
      }
    }
    if(want == 0) {
      *slot = end;
      return false;
    }
    wr16(DP + 0x68, (uint16_t)(want - 1));  // settle for a lower kind
  }
}

// TG3000_ROUTINE($8A:8EEF) objects_clear_all (long call)
void objects_clear_all(void) {
  wr16(DP + 0x30, 0);
  for(uint16_t i = 0; i < 0x100; i += 2) wr16(0x0500 + i, 0);
  clear_sprites();
}

// TG3000_ROUTINE($8A:9BAA) text_line_next
void text_line_next(void) {
  wr16(DP + 0x54, (uint16_t)(rd16(DP + 0x54) + 0x10));
  wr16(DP + 0x56, (uint16_t)(rd16(DP + 0x56) - 1));
}

// TG3000_ROUTINE($8A:9BE2) slot_kind_max
uint16_t slot_kind_max(void) {
  wr16(DP + 0x68, 0);
  for(int x = 0x26; x >= 0; x -= 2) {
    uint16_t kind = bus_rd16(SLOT_KIND + (uint32_t)x);
    // the original keeps the larger one by the sign of kind - best (BMI), not a true
    // signed compare
    if(!((uint16_t)(kind - rd16(DP + 0x68)) & 0x8000)) wr16(DP + 0x68, kind);
  }
  return rd16(DP + 0x68);
}

// TG3000_ROUTINE($8A:B680) menu_flags_init
void menu_flags_init(uint32_t list) {
  uint32_t bank = list & 0xFF0000;
  uint16_t at = (uint16_t)list;
  wr16(DP + 0x60, at);
  while(bus_rd16(bank + at) != 0) {
    uint16_t x = bus_rd16(bank + at + 4);
    bus_wr16(bank + 0x1516 + x, bus_rd16(bank + at + 6));
    at = (uint16_t)(at + 8);
    wr16(DP + 0x60, at);
  }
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

// The high word of start + (end - start) * 2 * frac / 65536 (a DSP-4 multiply whose low
// word the original skips by writing to the chip).
static uint16_t lerp(uint16_t start, uint16_t end, uint16_t frac) {
  uint16_t span = (uint16_t)((uint16_t)(end - start) << 1);
  uint16_t high = (uint16_t)((uint32_t)dsp4_multiply((int16_t)frac, (int16_t)span) >> 16);
  return (uint16_t)(start + high);
}

// TG3000_ROUTINE($82:AB3F) car_screen_xy
uint16_t car_screen_xy(uint16_t x, uint16_t y) {
  uint16_t frac = (uint16_t)((rd16(0xFAB4 + (uint32_t)x) & 0xFF00) >> 1);  // the byte $FAB5,x / 256, as 1.15
  wr16(DP + 0x14, frac);
  uint16_t a = lerp(rd16(0x34EC + (uint32_t)y), rd16(0x34EE + (uint32_t)y), frac);
  wr16(DP + 0x16, (uint16_t)(a - rd16(0xFABB + (uint32_t)x)));
  uint16_t b = lerp(rd16(0x36EC + (uint32_t)y), rd16(0x36EE + (uint32_t)y), frac);
  wr16(DP + 0x18, (uint16_t)(b - 0x0C));
  return rd16(DP + 0x18);
}

// Move `cur` towards `target` by at most `step`; "past the target" is judged by the sign of
// each difference (BMI/BPL), as the original does.
static uint16_t approach(uint16_t cur, uint16_t target, uint16_t step) {
  if((uint16_t)(target - cur) & 0x8000) {
    uint16_t t = (uint16_t)(cur - step);
    return ((uint16_t)(t - target) & 0x8000) ? target : t;
  }
  uint16_t t = (uint16_t)(cur + step);
  return ((uint16_t)(t - target) & 0x8000) ? t : target;
}

// TG3000_ROUTINE($82:A9B7) target_marker_track
uint16_t target_marker_track(void) {
  if(rd16(0x0281) & 0x8000) {
    wr16(DP + 0x18, 0xFFD0);
    wr16(DP + 0x16, 0);
  } else {
    car_screen_xy(rd16(0x0281), rd16(0x0283));
    int16_t scale = (int16_t)rd16(0x0293);
    uint16_t h1 = (uint16_t)((uint32_t)dsp4_multiply((int16_t)(rd16(DP + 0x16) << 1), scale) >> 16);
    wr16(DP + 0x16, (uint16_t)-h1);
    uint16_t h2 = (uint16_t)((uint32_t)dsp4_multiply((int16_t)(rd16(DP + 0x18) << 1), scale) >> 16);
    wr16(DP + 0x18, (uint16_t)(h2 - 0x33));
  }
  uint16_t step = (uint16_t)(rd16(0x1E9E) << 2);
  wr16(0x028B, approach(rd16(0x028B), rd16(DP + 0x16), step));
  wr16(0x028D, approach(rd16(0x028D), rd16(DP + 0x18), step));
  return rd16(0x028D);
}

// map-fw-16: target_marker_track for mode 1's second car (its record's $0334/$0336/$0346 and $033E/$0340)
// TG3000_ROUTINE($82:AA7B) target_marker_track_view2
uint16_t target_marker_track_view2(void) {
  if(rd16(0x0334) & 0x8000) {
    wr16(DP + 0x18, 0xFFD0);
    wr16(DP + 0x16, 0);
  } else {
    car_screen_xy(rd16(0x0334), rd16(0x0336));
    int16_t scale = (int16_t)rd16(0x0346);
    uint16_t h1 = (uint16_t)((uint32_t)dsp4_multiply((int16_t)(rd16(DP + 0x16) << 1), scale) >> 16);
    wr16(DP + 0x16, (uint16_t)-h1);
    uint16_t h2 = (uint16_t)((uint32_t)dsp4_multiply((int16_t)(rd16(DP + 0x18) << 1), scale) >> 16);
    wr16(DP + 0x18, (uint16_t)(h2 - 0x33));
  }
  uint16_t step = (uint16_t)(rd16(0x1E9E) << 2);
  wr16(0x033E, approach(rd16(0x033E), rd16(DP + 0x16), step));
  wr16(0x0340, approach(rd16(0x0340), rd16(DP + 0x18), step));
  return rd16(0x0340);
}

// v unless v - $3000 is non-negative (by sign, as the original's BMI), then $3000.
static uint16_t cap_3000(uint16_t v) { return ((uint16_t)(v - 0x3000) & 0x8000) ? v : 0x3000; }

// TG3000_ROUTINE($82:AC52) engine_sound_update
void engine_sound_update(void) {
  uint32_t p = (uint32_t)dsp4_multiply((int16_t)rd16(0x0213), 0x0300);
  wr16(DP + 0x14, (uint16_t)((p >> 8) & 0xFF));  // scratch: the product's byte 1
  wr16(0x4E2D, cap_3000((uint16_t)((uint16_t)(p >> 8) - 0x0B00)));  // bits 8-23 of the product
  uint16_t flags = rd16(0x0244);
  if(!(flags & 1)) return;
  // the high word of the 32-bit difference $7E:FAB4/$FAB6 - $0224/$0226, at least 0
  uint32_t a = ((uint32_t)rd16(0xFAB6) << 16) | rd16(0xFAB4), b = ((uint32_t)rd16(0x0226) << 16) | rd16(0x0224);
  uint16_t far = (uint16_t)((a - b) >> 16);
  if(far & 0x8000) far = 0;
  wr16(DP + 0x14, (uint16_t)(far << 1));
  uint16_t near = (uint16_t)(0xB0 - (uint16_t)(far << 1));
  if(near & 0x8000) near = 0;
  wr16(0x4E35, (uint16_t)(near & 0xF8));
  if(!(flags & 4)) return;
  uint16_t w = (uint16_t)(rd16(0x4E2D) + 0x0B00);
  if(w & 0x8000) w = 0;
  uint16_t d = (uint16_t)(rd16(0xFAB6) - rd16(0x0226));
  if(d & 0x8000) d = 0;
  d = (uint16_t)(d + 0x10);
  if(d >= 0xD0) d = 0xD0;
  uint16_t q = (uint16_t)(w / (uint8_t)d);  // the CPU's 16 / 8 divider
  wr16(0x4E2D, cap_3000((uint16_t)((uint16_t)(q << 4) - 0x0B00)));
}

// TG3000_ROUTINE($8A:9A99) byte_buffer_space
void byte_buffer_space(void) { byte_buffer_push(0x20); }

// TG3000_ROUTINE($80:B537) vram_queue_push_dp
uint16_t vram_queue_push_dp(uint16_t dp, uint16_t a, uint16_t x, uint16_t y) {
  uint16_t i = rd16(dp + 0x8C);
  wr16(0x1900 + i, a);
  wr16(0x19C0 + i, y);
  wr16(0x1940 + i, x);
  wr16(0x1980 + i, rd16(dp + 0x14));
  uint16_t next = (uint16_t)(((i + 2) & 0x3F) + rd16(dp + 0x8A));
  wr16(dp + 0x8C, next);
  return next;
}

// TG3000_ROUTINE($8A:99B4) byte_buffer_pad
void byte_buffer_pad(uint16_t count) {
  while(rd16(DP + 0x60) != count) byte_buffer_space();
}

// TG3000_ROUTINE($8A:99D6) byte_buffer_end
void byte_buffer_end(void) {
  byte_buffer_push(0x80);
  wr16(DP + 0x60, 0);
}

#define DECIMAL_POWERS 0x8A9D83  // 10000, 1000, 100, 10, 1

// TG3000_ROUTINE($8A:9A33) byte_buffer_decimal
void byte_buffer_decimal(uint16_t value) {
  if(value == 0) {
    byte_buffer_push('0');
    return;
  }
  wr16(DP + 0x5A, 0);  // 0 while only leading zeros have been met
  uint16_t rest = value;
  for(uint16_t i = 0; i != 10; i = (uint16_t)(i + 2)) {
    uint16_t power = rom16(DECIMAL_POWERS + i);
    uint8_t digit = '0';
    for(; rest >= power; rest = (uint16_t)(rest - power)) digit++;
    wr16(DP + 0x5C, rest);
    if(rd16(DP + 0x5A) == 0) {
      if(digit == '0') continue;
      wr16(DP + 0x5A, 1);
    }
    byte_buffer_push(digit);
  }
}

// TG3000_ROUTINE($80:E4C5) sfx_click
// (two-race-2: the two-player shop runs it on task 2's direct page, $0200)
void sfx_click_at(uint16_t dp) { wr8(dp + 0xFB, 0x11); }  // (on its caller's direct page: two-race-2)
void sfx_click(void) { sfx_click_at(DP); }

// TG3000_ROUTINE($80:E4DB) sfx_confirm
// (two-race-2: the two-player shop runs it on task 2's direct page, $0200)
void sfx_confirm_at(uint16_t dp) { wr8(dp + 0xFB, 0x13); }  // (on its caller's direct page: two-race-2)
void sfx_confirm(void) { sfx_confirm_at(DP); }

// TG3000_ROUTINE($80:B58D) type_text_switch
// (two-race-2: the two-player shop runs it on task 2's direct page, $0200)
void type_text_switch_at(uint16_t dp, uint8_t a, uint16_t x) {  // (on its caller's direct page: two-race-2)
  wr16(dp + 0xCC, x);
  wr8(dp + 0xCE, a);
  wr16(dp + 0xE3, 0);
  wr16(dp + 0xE1, 9);
}
void type_text_switch(uint8_t a, uint16_t x) { type_text_switch_at(DP, a, x); }

// TG3000_ROUTINE($8A:BFBC) bcd_digit_take
uint16_t bcd_digit_take(uint16_t low, bool* carry) {
  uint16_t high = rd16(DP + 0x46), mid = rd16(DP + 0x44);
  for(int i = 0; i < 4; i++) {  // LSR high, ROR mid, ROR low
    low = (uint16_t)(low >> 1 | (mid & 1) << 15);
    mid = (uint16_t)(mid >> 1 | (high & 1) << 15);
    high >>= 1;
  }
  wr16(DP + 0x46, high);
  wr16(DP + 0x44, mid);
  return lsr_n(low, 12, carry);
}

#define BCD_WEIGHTS 0x8ACABA  // 1, 10, 100, 1000, 10000

// TG3000_ROUTINE($8A:BF9E) bcd_to_binary
uint16_t bcd_to_binary(uint16_t a) {
  uint16_t sum = 0;
  wr16(DP + 0x42, 0);
  for(uint16_t i = 0; i != 10; i = (uint16_t)(i + 2)) {
    bool carry;
    uint16_t digit = bcd_digit_take(a, &carry);
    a = digit;
    for(; digit != 0; digit--) {
      sum = (uint16_t)(sum + rom16(BCD_WEIGHTS + i));
      wr16(DP + 0x42, sum);
      a = sum;
    }
  }
  return a;
}

// TG3000_ROUTINE($80:899F) sfx_queue_push
// (Through DB = $81, as the original's STA $1B30,X: an index past 7, which the VS race leaves
// in $1B24, reaches past low WRAM.)
uint16_t sfx_queue_push(uint8_t b, uint16_t x) {
  if(b == 0) return x;
  bus_wr8(0x810000 | (uint16_t)(0x1B30 + x), b);
  return (uint16_t)((x + 1) & 7);
}

// TG3000_ROUTINE($8A:A022) pad_present_bit
uint16_t pad_present_bit(uint16_t a) {
  uint16_t bit = (uint16_t)((a ^ 1) & 1);
  wr16(DP + 0x56, (uint16_t)(rd16(DP + 0x56) << 1 | bit));
  uint16_t sum = (uint16_t)(rd16(DP + 0x58) + bit);
  wr16(DP + 0x58, sum);
  return sum;
}

// TG3000_ROUTINE($80:B7BB) type_cells_unmark_cursor
// (two-race-2: the two-player shop runs it on task 2's direct page, $0200)
void type_cells_unmark_cursor_at(uint16_t dp) {  // (on its caller's direct page: two-race-2)
  uint16_t v = rd16(dp + 0xDD);
  for(uint16_t x = 14; x != 0; x = (uint16_t)(x - 2))
    if(rd16(dp + 0xCD + x) == v) wr16(dp + 0xCD + x, 0xFFFF);
}
void type_cells_unmark_cursor(void) { type_cells_unmark_cursor_at(DP); }

// TG3000_ROUTINE($8A:9A81) byte_buffer_decimal2
void byte_buffer_decimal2(void) {
  uint16_t v = rd16(DP + 0x5E);
  if((uint16_t)(v - 10) & 0x8000) byte_buffer_push(0x20);
  byte_buffer_decimal(v);
}

// TG3000_ROUTINE($80:894E) sfx_queue_send
void sfx_queue_send(void) {
  static const uint16_t sources[4] = {0x01FB, 0x01FC, 0x02FB, 0x02FC};
  uint16_t w = rd16(0x1B24);
  for(int i = 0; i < 4; i++) w = sfx_queue_push(rd8(sources[i]), w);
  wr16(0x1B24, w);
  for(int i = 0; i < 4; i++) wr8(sources[i], 0);
  uint16_t r = rd16(0x1B26);
  if(w == r) return;
  wr16(0x0466, 0);
  wr16(0x0465, 0xFF00);
  // (through DB = $81: the VS race leaves an index past 7 in $1B26, and the original then
  // reads the ROM at $81:$1B30 + index)
  wr16(0x0463, (uint16_t)(bus_rd16(0x810000 | (uint16_t)(0x1B30 + r)) | 0xFF00));
  wr16(0x1B26, (uint16_t)((r + 1) & 7));
}

// TG3000_ROUTINE($80:86C9) binary_to_bcd
uint32_t binary_to_bcd(uint16_t dp, uint16_t value) {
  uint32_t bcd = 0;
  for(int i = 0; i < 8; i++) {
    bcd = bcd >> 4 | (uint32_t)(value % 10) << 28;
    value = (uint16_t)(value / 10);
  }
  wr16(dp + 0x16, (uint16_t)bcd);
  wr16(dp + 0x18, (uint16_t)(bcd >> 16));
  return bcd;
}

// TG3000_ROUTINE($8A:A005) pads_present_count
uint16_t pads_present_count(void) {
  wr16(DP + 0x56, 0);
  wr16(DP + 0x58, 0);
  pad_present_bit(rd16(0x0018));
  pad_present_bit(rd16(0x0014));
  pad_present_bit(rd16(0x0010));
  return pad_present_bit(rd16(0x000C));
}

// TG3000_ROUTINE($80:E0C8) scenery_column_address
uint16_t scenery_column_address(uint16_t a) {
  uint16_t d = (uint16_t)(a << 1);
  return (uint16_t)(d < 0x40 ? d + 0xB990 : d + 0x2400);
}

// TG3000_ROUTINE($80:83E8) oam_clear
void oam_clear(void) {
  for(uint16_t x = 0x0200; x != 0; x = (uint16_t)(x - 2)) wr16(0x08FE + x, 0xE0E0);
  wr16(0x0172, 0);
  wr16(0x0174, 0);
}

// TG3000_ROUTINE($80:FBD8) oam_clear_long
void oam_clear_long(void) { oam_clear(); }

// TG3000_ROUTINE($80:8FFC) shop_level_marks_return
// (two-race-2: the two-player shop runs it on task 2's direct page, $0200)
uint16_t shop_level_marks_return_at(uint16_t dp) {  // (on its caller's direct page: two-race-2)
  uint16_t x = rd16(dp + 0x74), count = rd16(dp + 0xEE);
  if(count != 0) wr16(dp + 0xEE, --count);
  // absolute,X past $FFFF carries into DB + 1, whose low 8 KB is the same WRAM: 16 bits
  wr16((uint16_t)(0x0902 + x), 0x3892);
  wr16((uint16_t)(0x0900 + x), (uint16_t)(0x085A + count + rd16(dp + 0xE7)));
  wr16((uint16_t)(0x0B01 + x), 0x0100);
  wr16((uint16_t)(0x0906 + x), 0x3890);
  wr16((uint16_t)(0x0904 + x), (uint16_t)(0x0A5C + rd16(dp + 0xE7)));
  wr16((uint16_t)(0x0B05 + x), 0x0100);
  wr16(dp + 0x74, (uint16_t)(x + 8));
  return (uint16_t)(x + 8);
}
uint16_t shop_level_marks_return(void) { return shop_level_marks_return_at(DP); }

// TG3000_ROUTINE($8A:A4BE) menus_flags_init
void menus_flags_init(uint32_t table) {
  uint32_t bank = table & 0xFF0000;
  wr16(DP + 0x4A, (uint16_t)table);
  for(uint16_t y = 0;; y = (uint16_t)(y + 2)) {
    // (dp),Y through D+$4A, re-read each time as the original does; the index may carry
    // into the next bank
    uint16_t p = bus_rd16((bank | rd16(DP + 0x4A)) + y);
    if(p == 0) return;
    menu_flags_init(bank | (uint16_t)(p + 4));
  }
}

// TG3000_ROUTINE($8A:8232) title_view_line_a
uint16_t title_view_line_a(void) {
  uint16_t v = (uint16_t)((rd16(DP + 0x36) >> 2) + 0x0108);
  wr16(DP + 0x4A, v);
  return v;
}

// TG3000_ROUTINE($82:AD12) sound_request
void sound_request(uint16_t a, uint16_t x) {
  if(rd16(0x047C) & 0x8000) return;
  wr16(0x0466, 0);
  wr16(0x0465, x);
  wr16(0x0463, a);
}

// TG3000_ROUTINE($8A:BFD0) binary_to_bcd5
void binary_to_bcd5(void) {
  uint16_t v = rd16(DP + 0x42), lo = 0, hi = 0;
  for(int x = 8; x >= 0; x -= 2) {
    uint16_t w = rom16(BCD_WEIGHTS + (uint32_t)x);
    for(; v >= w; v = (uint16_t)(v - w)) lo++;
    for(int i = 0; i < 4; i++) {  // ASL lo, ROL hi
      hi = (uint16_t)(hi << 1 | lo >> 15);
      lo = (uint16_t)(lo << 1);
    }
  }
  for(int i = 0; i < 4; i++) {  // LSR hi, ROR lo
    lo = (uint16_t)(lo >> 1 | (hi & 1) << 15);
    hi >>= 1;
  }
  wr16(DP + 0x42, v);
  wr16(DP + 0x44, lo);
  wr16(DP + 0x46, hi);
}

// TG3000_ROUTINE($82:F380) func_82F380
void func_82F380(void) {}

// TG3000_ROUTINE($82:FB1C) func_82FB1C
void func_82FB1C(void) {}

static bool shift32(uint16_t lo_adr, uint16_t hi_adr, bool left) {
  uint16_t lo = rd16(lo_adr), hi = rd16(hi_adr);
  bool out = false;
  for(int i = 0; i < 12; i++) {
    if(left) {  // ASL lo, ROL hi
      out = hi >> 15;
      hi = (uint16_t)(hi << 1 | lo >> 15);
      lo = (uint16_t)(lo << 1);
    } else {    // LSR hi, ROR lo
      out = lo & 1;
      lo = (uint16_t)(lo >> 1 | (hi & 1) << 15);
      hi >>= 1;
    }
  }
  wr16(lo_adr, lo);
  wr16(hi_adr, hi);
  return out;
}

// TG3000_ROUTINE($8A:C03D) money_shift_up12
bool money_shift_up12(void) {
  shift32(0x038E, 0x0390, true);
  return shift32(0x03BD, 0x03BF, true);
}

// TG3000_ROUTINE($8A:C024) money_shift_down12
bool money_shift_down12(void) {
  shift32(0x038E, 0x0390, false);
  return shift32(0x03BD, 0x03BF, false);
}

// TG3000_ROUTINE($8A:A32B) menu_item_colour_set
//
// The bit-7 path ($8A:A345) runs in the options movie (VS MODE's menu) and in the fuzz.
uint8_t menu_item_colour_set(uint16_t x) {
  uint8_t i = rom8(0x8AC599 + (uint8_t)(rd8(DP + 0x3C) - 10));
  uint8_t flags = rd8((uint16_t)(0x1516 + x)), v;
  if(flags & 0x80) {
    v = 0xE0;
  } else if(!(flags & 0x40)) {
    v = 0xE7;
  } else {
    uint8_t k = rom8(0x8AC5B7 + (rd8(DP + 0x6E) & 0x1F));
    v = (uint8_t)((rd8(0x0D23 + i) & 0xE0) | k);
    wr8(DP + 0x6E, (uint8_t)(rd8(DP + 0x6E) + 1));
  }
  wr8(0x0D23 + i, v);
  return v;
}

static void object_flags_41(uint16_t x, uint16_t set_at) {
  wr16((uint16_t)(0x1516 + x), (uint16_t)(rd16((uint16_t)(0x1516 + x)) & 0xFFBE));
  wr16((uint16_t)(set_at + x), (uint16_t)(rd16((uint16_t)(set_at + x)) | 0x0041));
  wr16(DP + 0x64, 0);
  wr16(DP + 0x66, 0);
  wr16(DP + 0x6E, 0);
  menu_sfx_click();
}

// TG3000_ROUTINE($8A:A381) menu_focus_updown
//
// The bit-11 path ($8A:A3C2) runs in no recorded movie; it is checked by the fuzz. The
// original lowers D+$4A by 2 to read the word before it and puts it back afterwards.
int menu_focus_updown(uint16_t x) {
  static const uint16_t words[4] = {0x000E, 0x0012, 0x0016, 0x001A};
  for(int bit = 11; bit >= 10; bit--) {
    uint16_t mask = (uint16_t)(1u << bit);
    for(int i = 0; i < 4; i++) {
      uint16_t w = rd16(words[i]);
      if(!(w & mask)) continue;
      wr16(words[i], (uint16_t)(w & ~mask));
      uint16_t p = rd16(DP + 0x4A);
      if(bit == 11) {
        if(bus_rd16(0x8A0000 | (uint16_t)(p - 2)) != 0xFFFF) object_flags_41(x, 0x1514);
      } else {
        if(bus_rd16((0x8A0000 | p) + 8) != 0) object_flags_41(x, 0x1518);
      }
      return bit;
    }
  }
  return 0;
}

// TG3000_ROUTINE($8A:8290) title_bob_step
//
// Everything past the first test ($8A:8295) runs in no recorded movie; it is checked by
// the fuzz.
uint16_t title_bob_step(void) {
  if(rd16(DP + 0x54) == 0) return 0;
  uint16_t count = (uint16_t)(rd16(DP + 0x52) + 1);
  wr16(DP + 0x52, count);
  if(count & 7) return (uint16_t)(count & 7);
  uint16_t x = rd16(DP + 0x50);
  uint16_t v = bus_rd16(0x8A82B4 + (uint32_t)x);  // LDA long,X: the index may carry into $8B
  wr16(DP + 0x64, v);
  x = (uint16_t)(x + 2);
  wr16(DP + 0x50, x == 12 ? 0 : x);
  return v;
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

// TG3000_ROUTINE($8A:869A) title_bg2_scroll
uint16_t title_bg2_scroll(void) {
  uint16_t v = (uint16_t)(0x2A - (rd16(DP + 0x3C) >> 4));
  wr16(DP + 0x3A, v);
  return v;
}

// TG3000_ROUTINE($8A:823D) title_view_line_b
uint16_t title_view_line_b(void) {
  uint16_t v = (uint16_t)((rd16(DP + 0x38) >> 2) + 0xFFB7 + rd16(DP + 0x64));
  wr16(DP + 0x4C, v);
  return v;
}

// TG3000_ROUTINE($8A:8325) scene_lead_sprite_place
uint16_t scene_lead_sprite_place(void) {
  wr16(0x0600, (uint16_t)((rd16(DP + 0x3C) >> 2) - 0xCA));
  uint16_t v = (uint16_t)((rd16(DP + 0x3E) >> 2) + 0x1B);
  wr16(0x0700, v);
  return v;
}

// TG3000_ROUTINE($80:B556) type_text_start
// (two-race-2: the two-player shop runs it on task 2's direct page, $0200)
void type_text_start_at(uint16_t dp, uint8_t a, uint16_t x, uint16_t y) {  // (on its caller's direct page: two-race-2)
  wr16(dp + 0xCC, x);
  wr8(dp + 0xCE, a);
  wr16(dp + 0xC8, y);
  wr16(dp + 0xCA, 0);
  for(uint16_t i = 0xCF; i <= 0xDD; i = (uint16_t)(i + 2)) wr16(dp + i, 0xFFFF);
  wr16(dp + 0xC6, 0);
  wr16(dp + 0xE3, 0);
  wr16(dp + 0xE5, 0x0100);
  wr16(dp + 0xE1, 9);
  wr16(dp + 0xF6, 0);
  wr16(dp + 0xF8, 0);
  wr16(dp + 0xF9, 0x0019);
}
void type_text_start(uint8_t a, uint16_t x, uint16_t y) { type_text_start_at(DP, a, x, y); }

// TG3000_ROUTINE($8A:BF76) money_to_bcd
bool money_to_bcd(void) {
  static const uint16_t words[2] = {0x038E, 0x03BD};
  for(int i = 0; i < 2; i++) {
    wr16(DP + 0x42, rd16(words[i]));
    binary_to_bcd5();
    wr16(words[i], rd16(DP + 0x44));
    wr16((uint16_t)(words[i] + 2), rd16(DP + 0x46));
  }
  return money_shift_up12();
}

// TG3000_ROUTINE($8A:BF4E) money_from_bcd
uint16_t money_from_bcd(void) {
  static const uint16_t words[2] = {0x038E, 0x03BD};
  money_shift_down12();
  uint16_t a = 0;
  for(int i = 0; i < 2; i++) {
    wr16(DP + 0x44, rd16(words[i]));
    wr16(DP + 0x46, rd16((uint16_t)(words[i] + 2)));
    bcd_to_binary(rd16((uint16_t)(words[i] + 2)));
    a = rd16(DP + 0x42);
    wr16(words[i], a);
  }
  return a;
}

// TG3000_ROUTINE($8A:9202) scene_object_large
uint16_t scene_object_large(uint16_t x) {
  static const uint16_t tiles[10] = {0x04AA, 0x04AC, 0x04AE, 0x04C0, 0x04C2, 0x04C4, 0x04C6, 0x04C8, 0x04CA, 0x04CC};
  uint16_t base = rd16(DP + 0x7A), y = rd16(DP + 0x7C), a = base;
  uint32_t carry = 0;
  for(int k = 0; k < 10; k++) {
    if(k == 5) a = base;  // the second row restarts from D+$7A, keeping the carry
    wr16((uint16_t)(0x06C0 + x + 2 * k), a);
    if(k != 4 && k != 9) {
      uint32_t sum = (uint32_t)a + 0x10 + carry;
      carry = sum >> 16;
      a = (uint16_t)sum;
    }
  }
  for(int k = 0; k < 10; k++) wr16((uint16_t)(0x07C0 + x + 2 * k), k < 5 ? y : (uint16_t)(y + 0x10));
  for(int k = 0; k < 10; k++) wr16((uint16_t)(0x05C0 + x + 2 * k), 1);
  for(int k = 0; k < 10; k++) wr16((uint16_t)(0x08C0 + x + 2 * k), tiles[k]);
  return (uint16_t)(x + 0x14);
}

// TG3000_ROUTINE($8A:8000) title_nmi_none
void title_nmi_none(void) {}

// TG3000_ROUTINE($8A:987F) results_nmi_none
void results_nmi_none(void) {}

static uint16_t divide16by8(uint16_t dividend, uint8_t divisor) {  // the CPU divider
  return divisor ? (uint16_t)(dividend / divisor) : 0xFFFF;
}

// TG3000_ROUTINE($80:D6F3) velocity_toward_target
//
// Its four negations ($80:D700, $80:D712, $80:D767, $80:D773) run in no recorded movie;
// they are checked by the fuzz.
uint16_t velocity_toward_target(uint16_t target) {
  wr16(DP + 0x26, target);
  uint16_t dx = (uint16_t)(((target & 0xFF) << 8) - rd16(DP + 0x34));
  wr16(DP + 0x16, dx);
  uint16_t ax = (dx & 0x8000) ? (uint16_t)-dx : dx;
  wr16(DP + 0x14, ax);
  uint16_t dy = (uint16_t)((target & 0xFF00) - rd16(DP + 0x36));
  wr16(DP + 0x18, dy);
  uint16_t ay = (dy & 0x8000) ? (uint16_t)-dy : dy;
  if(!((uint16_t)(ay - ax) & 0x8000)) {  // CMP + BMI: the sign of the difference
    uint8_t d = (uint8_t)(ay >> 8);
    wr16(DP + 0x26, d);
    wr16(DP + 0x38, divide16by8(ax & 0xFF00, d));
    wr16(DP + 0x3A, 0x0100);
  } else {
    uint8_t d = (uint8_t)(ax >> 8);
    wr16(DP + 0x26, d);
    wr16(DP + 0x3A, divide16by8(ay, d));
    wr16(DP + 0x38, 0x0100);
  }
  if(dx & 0x8000) wr16(DP + 0x38, (uint16_t)-rd16(DP + 0x38));
  uint16_t a = dy;
  if(dy & 0x8000) {
    a = (uint16_t)-rd16(DP + 0x3A);
    wr16(DP + 0x3A, a);
  }
  wr8(DP + 0x34, (uint8_t)a);
  wr8(DP + 0x36, (uint8_t)a);
  return a;
}

// TG3000_ROUTINE($8A:A050) menu_vblank (long)
uint16_t menu_vblank(void) {
  if(rd16(DP + 0x8E) != 0) {
    upload_7f_to_3000();
    oam_from_objects();
    uint16_t n = (uint16_t)(rd16(0x0164) + 1);
    wr16(0x0164, n);
    if((n & 7) == 0) wr16(0x0166, (uint16_t)(rd16(0x0166) + 1));
  }
  return pads_present_count();
}

// TG3000_ROUTINE($8A:BAF2) fade_in_start
void fade_in_start(void) {
  wr16(0x0198, 0x0F00);
  wr16(0x0196, 0x0080);
}

// TG3000_ROUTINE($8A:A09F) hdma_window_tables_init
void hdma_window_tables_init(void) {
  wr8(0x0D00, 0x4C);
  for(uint16_t a = 0x0D03; a <= 0x0D15; a += 3) wr8(a, 0x18);
  wr8(0x0D18, 0x00);
  wr8(0x0D20, 0x4C);
  for(uint16_t a = 0x0D22; a <= 0x0D2E; a += 2) wr8(a, 0x18);
  wr8(0x0D30, 0x00);
  for(uint16_t a = 0x0D23; a <= 0x0D2F; a += 2) wr8(a, 0xE0);
}

// TG3000_ROUTINE($8A:BC8A) password_encode
//
// The first shift's carry in is the borrow of the count division (bits / 5 by
// subtraction), the next ones what the previous shift left.
uint16_t password_encode(uint16_t bits, uint16_t* x, uint16_t* y) {
  uint16_t chars = 0, rest = bits;
  bool carry;
  do {
    chars++;
    carry = rest >= 5;
    rest = (uint16_t)(rest - 5);
  } while(!(rest & 0x8000));
  wr16(DP + 0x42, (uint16_t)(chars - 1));
  uint16_t at = 0;
  uint16_t left;
  do {
    uint16_t index = password_bits_pull(5, &carry);
    wr8((uint32_t)(0x0D40 + at), rom8(0x8ABC5F + index));
    at++;
    left = (uint16_t)(rd16(DP + 0x42) - 1);
    wr16(DP + 0x42, left);
  } while(!(left & 0x8000));
  wr8((uint32_t)(0x0D40 + at), 0);
  wr8((uint32_t)(0x0D41 + at), 0);
  uint16_t index = rd16(DP + 0x92) & 0x001F;
  wr16((uint32_t)(0x0D40 + at), (uint16_t)(rom8(0x8ABC5F + index) | rd16((uint32_t)(0x0D40 + at))));
  at++;
  index = (uint16_t)((rd16(DP + 0x92) & 0x03E0) >> 5);
  uint16_t last = (uint16_t)(rom8(0x8ABC5F + index) | rd16((uint32_t)(0x0D40 + at)));
  wr16((uint32_t)(0x0D40 + at), last);
  at++;
  wr16((uint32_t)(0x0D40 + at), 0);
  *x = at;
  *y = index;
  return last;
}


static void fade_out_start(void) {
  wr16(0x0198, 0);
  wr16(0x0196, 0xFF80);
}

// TG3000_ROUTINE($8A:BAE3) fade_out_wait
void fade_out_wait(void) {
  fade_out_start();
  while(rd16(0x0196) != 0) platform_wait_vblank();
}

// a new A, B, X or Y press of the pad pair at `pressed`, taken
static bool take_confirm(uint32_t pressed) {
  uint16_t bits = rd16(pressed);
  wr16(pressed, (uint16_t)(bits & ~0xC0C0));
  return (bits & 0xC0C0) != 0;
}

// TG3000_ROUTINE($8A:9675) fade_out_on_confirm
bool fade_out_on_confirm(void) {
  if(!take_confirm(PAD_BASE + 2) && !take_confirm(PAD_BASE + 6)) return false;
  fade_out_start();
  return true;
}

// TG3000_ROUTINE($8A:8181) fade_out_on_confirm_once
void fade_out_on_confirm_once(void) {
  if(rd16(DP + 0x8C) != 0) return;
  if(!take_confirm(PAD_BASE + 2) && !take_confirm(PAD_BASE + 6)) return;
  fade_out_start();
  wr16(DP + 0x8C, (uint16_t)(rd16(DP + 0x8C) + 1));
}

// TG3000_ROUTINE($8A:99D0) slot_end_default
void slot_end_default(void) { wr16(DP + 0x66, 0x0028); }

// TG3000_ROUTINE($8A:96C2) results_frame_count
uint16_t results_frame_count(void) {
  wr16(DP + 0x40, (uint16_t)(rd16(DP + 0x40) + 1));
  return rd16(DP + 0x40);
}

// TG3000_ROUTINE($8A:9C86) hdma_table_0d00_init
void hdma_table_0d00_init(void) {
  wr8(0x0D00, 0x36);
  wr8(0x0D01, 0xFF);
  uint32_t x = 0;
  for(int n = 0; n < 0x15; n++, x += 2) {
    wr8(0x0D02 + x, 0x08);
    wr8(0x0D03 + x, 0xFF);
  }
  wr8(0x0D02 + x, 0);
  wr8(0x0D03 + x, 0);
}

// TG3000_ROUTINE($8A:BF2A) string_space_fours
void string_space_fours(void) {
  uint32_t x = 0, y = 0;
  uint8_t c;
  do {
    c = rd8(0x0D40 + x);
    wr8(0x0D60 + y, c);
    x = (uint16_t)(x + 1);
    y = (uint16_t)(y + 1);
    if((x & 3) == 0) {
      wr8(0x0D60 + y, 0x20);
      y = (uint16_t)(y + 1);
    }
  } while(c != 0);
}

// TG3000_ROUTINE($8A:8AE7) table_062a_fill
void table_062a_fill(uint16_t x) {
  uint16_t first = rd16(DP + 0x3C);
  for(int n = 0; n < 12; n++, x = (uint16_t)(x + 2)) {
    wr16(0x062A + (uint32_t)x, rd16(DP + 0x3C));
    wr16(0x072A + (uint32_t)x, rd16(DP + 0x3E));
    wr16(DP + 0x3C, (uint16_t)(rd16(DP + 0x3C) + 0x10));
  }
  wr16(DP + 0x3C, first);
}

// TG3000_ROUTINE($8A:BB99) password_pack
uint16_t password_pack(void) {
  password_bits_clear();
  wr16(DP + 0x48, 0);
  wr16(DP + 0x92, 0);
  wr16(DP + 0x84, 0);
  for(uint32_t x = 0;; x += 6) {
    uint16_t at = rom16(0x8ACF61 + x);
    if(at == 0) break;
    wr16(DP + 0x42, at);
    wr16(DP + 0x44, rom16(0x8ACF63 + x));
    uint16_t shape = rom16(0x8ACF65 + x), width = (uint16_t)(shape >> 8);
    uint32_t field = ((uint32_t)rd8(DP + 0x44) << 16 | rd16(DP + 0x42));
    uint16_t value = bus_rd16(field);
    bool carry;
    value = lsr_n(value, (uint16_t)(shape & 0x00FF), &carry);
    password_bits_push((uint16_t)(value ^ rom16(0x8ABC3D + (uint32_t)width)), width);
  }
  return rd16(DP + 0x84);
}

// TG3000_ROUTINE($8A:9C27) hdma_table_0d00_step
void hdma_table_0d00_step(void) {
  wr16(DP + 0x6C, (uint16_t)(rd16(DP + 0x6C) + 1));
  if(rd16(DP + 0x6C) & 0x0003) return;
  uint16_t x = rd16(DP + 0x6E);
  if(x == 0x002A) return;
  if(rd16(0x0D01 + (uint32_t)x) != 0x00E0) wr16(0x0D01 + (uint32_t)x, (uint16_t)(rd16(0x0D01 + (uint32_t)x) - 1));
  wr16(DP + 0x6E, (uint16_t)(x + 2));
}

#define RACE_ORDER 0x4CFD  // $7E: 20 car indices (words)

static uint64_t race_total(uint16_t car) {
  return (uint64_t)rd16(0x69E1 + (uint32_t)car) << 32 | (uint64_t)rd16(0x69B9 + (uint32_t)car) << 16 |
         rd16(0x6991 + (uint32_t)car);
}

// TG3000_ROUTINE($85:A066) race_order_sort (long)
uint16_t race_order_sort(uint16_t* x, uint16_t* y) {
  for(uint32_t i = 0; i < 20; i++) wr16(RACE_ORDER + 2 * i, (uint16_t)(2 * i));
  for(wr16(DP + 0x14, 0x0026); rd16(DP + 0x14) != 0; wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) - 2))) {
    for(wr16(DP + 0x16, 0); rd16(DP + 0x16) != rd16(DP + 0x14); wr16(DP + 0x16, (uint16_t)(rd16(DP + 0x16) + 2))) {
      const uint32_t at = RACE_ORDER + rd16(DP + 0x16);
      uint16_t a = rd16(at), b = rd16(at + 2);
      if(race_total(a) < race_total(b)) {  // the higher total first
        wr16(at, b);
        wr16(at + 2, a);
      }
    }
  }
  for(uint32_t i = 0; i < 20; i++) {
    uint16_t car = rd16(RACE_ORDER + 2 * i);
    if(rd16(0x6A09 + (uint32_t)car) & 0x0004) continue;
    uint16_t n = rd16(0x6A31);
    wr8(0x0446 + (uint32_t)n, (uint8_t)(car >> 1));
    wr16(0x6A31, (uint16_t)(n + 1));
  }
  wr16(0x03A8, 0xFFFF);
  wr16(0x03D7, 0xFFFF);
  uint16_t place = 0, left = 10, both;
  do {
    uint8_t car = rd8(0x0446 + (uint32_t)place);
    if(car == 0) wr16(0x03A8, place);
    else if(car == 1) wr16(0x03D7, place);
    place++;
    both = (uint16_t)(rd16(0x03A8) | rd16(0x03D7));
    if(!(both & 0x8000)) break;
  } while(--left);
  *x = place;
  *y = left;
  return both;
}

// TG3000_ROUTINE($8A:9C48) hdma_table_0d00_settle
void hdma_table_0d00_settle(void) {
  hdma_table_0d00_step();
  for(uint32_t x = 0; x < 0x2A; x += 2) {
    uint8_t b = rd8(0x0D01 + x);
    if(b != 0xFF && b != 0xE0) wr8(0x0D01 + x, (uint8_t)(b - 1));
  }
}

// TG3000_ROUTINE($80:D6A0) steer_state_init
void steer_state_init(void) {
  static const uint8_t cleared[] = {0x28, 0x34, 0x36, 0x24, 0x1E, 0x2C};
  for(unsigned i = 0; i < sizeof cleared; i++) wr16(DP + cleared[i], 0);
  wr16(DP + 0x30, 0x0028);
  wr16(DP + 0x32, 0x04B0);
  wr16(DP + 0x38, 0);
  wr16(DP + 0x3A, 0);
  wr16(DP + 0x3C, 0x0050);
  uint16_t at = rd16(0x0804);
  wr16(DP + 0x2A, at);
  wr16(DP + 0x2E, at);
  uint16_t a = at < 0x0080 ? 0 : (uint16_t)(at - 0x0080);
  if(a >= 0x0100) a = 0x0100;  // never run
  a = (uint16_t)(a - a % 3);   // the CPU's 16 / 8 divider's remainder
  wr16(DP + 0x22, a);
  wr16(DP + 0x20, a);
}

// A channel of the gradient (red, green, blue) keeps five words at $1516 + 10 * channel:
// its value before and now (8.8), its first and second steps, its dither pattern.
static uint16_t gradient_value(uint16_t colour, int channel) {
  switch(channel) {
  case 0: return (uint16_t)((colour & 0x001F) << 8);
  case 1: return (uint16_t)((colour & 0x03E0) << 3);
  default: return (uint16_t)((colour & 0x7C00) >> 2);
  }
}

// a step: 2 * the difference of two 8.8 values whose low bytes are 0 (its high byte)
static uint16_t gradient_step(uint16_t to, uint16_t from) {
  uint16_t d = (uint16_t)(to - from);
  if(d & 0x8000) d |= 0x00FF;
  d = (uint16_t)((d << 8) | (d >> 8));  // XBA
  return (uint16_t)(d << 1);
}

// TG3000_ROUTINE($8A:8FA4) hdma_gradient_build (long)
void hdma_gradient_build(void) {
  for(int c = 0; c < 3; c++) {
    const uint32_t f = 0x1516 + 10 * (uint32_t)c;  // before, now, step 1, step 2, dither
    uint16_t from = gradient_value(rd16(DP + 0x34), c), mid = gradient_value(rd16(DP + 0x36), c),
             to = gradient_value(rd16(DP + 0x38), c);
    wr16(f, from);
    wr16(f + 2, from);
    wr16(f + 8, 0);
    wr16(f + 6, gradient_step(to, mid));
    wr16(f + 4, gradient_step(mid, from));
  }
  for(int half = 0; half < 2; half++) {
    uint16_t pattern = rd16(DP + (half ? 0x3C : 0x3A));
    for(int line = 0; line < 0x80; line++) {
      uint16_t colour = 0;
      for(int c = 0; c < 3; c++) {
        const uint32_t f = 0x1516 + 10 * (uint32_t)c;
        uint16_t dither = rd16(f + 8);
        wr16(f + 8, (uint16_t)(dither >> 1));
        uint16_t v = (uint16_t)((dither & 1 ? rd16(f) : rd16(f + 2)) & 0x1F00);
        colour |= c == 0 ? (uint16_t)(v >> 8) : c == 1 ? (uint16_t)(v >> 3) : (uint16_t)(v << 2);
      }
      wr16(DP + 0x3E, colour);
      uint32_t table = (uint32_t)rd8(DP + 0x6A) << 16 | rd16(DP + 0x68);
      uint16_t y = rd16(DP + 0x6C);
      bus_wr16((table + y) & 0xFFFFFF, 0);
      bus_wr16((table + (uint16_t)(y + 2)) & 0xFFFFFF, colour);
      wr16(DP + 0x6C, (uint16_t)(y + 4));
      for(int c = 0; c < 3; c++) {
        const uint32_t f = 0x1516 + 10 * (uint32_t)c;
        uint16_t now = rd16(f + 2), next = (uint16_t)(now + rd16(f + (half ? 6 : 4)));
        if((now & 0xFF00) != (next & 0xFF00)) {  // a whole value crossed: dither the two
          wr16(f + 8, pattern);
          wr16(f, now);
        }
        wr16(f + 2, next);
      }
    }
  }
  wr16(DP + 0x70, 0);
}

// TG3000_ROUTINE($8A:9F64) flag_03dc_from_52
void flag_03dc_from_52(void) {
  if(rd16(DP + 0x52) != 0) wr16(0x03DC, (uint16_t)(rd16(0x03DC) | 0x1000));  // never run
  else wr16(0x03DC, (uint16_t)(rd16(0x03DC) & ~0x1000));
}

// TG3000_ROUTINE($8A:9F76) timer_0d7e_tick
uint16_t timer_0d7e_tick(uint16_t a) {
  wr16(0x0D7E, (uint16_t)(rd16(0x0D7E) - 1));
  if(rd16(0x0D7E) != 0) return a;
  // never run: its random pick goes through a third copy of rng_next ($8A:AE9B, which the
  // VS menus run)
  wr16(0x03DC, 0x2000);
  bool carry;
  uint16_t pick = (uint16_t)(rng_next(RNG_STATE, &carry) & 0x0003);
  if(pick == 3) pick = 2;
  wr16(0x03DC, (uint16_t)(pick | rd16(0x03DC)));
  wr16(DP + 0x6C, (uint16_t)(rd16(DP + 0x6C) + 1));
  return (uint16_t)(rd16(0x03DC) & 0x0007);
}

// TG3000_ROUTINE($8A:9B85) text_line_put
uint16_t text_line_put(uint16_t at, uint16_t bank) {
  wr16(DP + 0x62, at);
  wr16(DP + 0x64, bank);
  const uint32_t src = (uint32_t)(bank & 0xFF) << 16 | at;
  uint16_t x = rd16(DP + 0x54), n = 0;
  for(;;) {
    uint8_t c = bus_rd8((src + n) & 0xFFFFFF);
    wr8((0x17918 + (uint32_t)(uint16_t)(x + n)) & 0x1FFFF, c);
    if(c == 0) break;
    n++;
  }
  text_line_next();
  return n;
}

// TG3000_ROUTINE($82:ECEA) race_clear_0242_0208
void race_clear_0242_0208(void) {
  wr16(0x0242, 0);
  wr16(0x0208, 0);
}

// a countdown step passed: its value had reached `mark` (signed) and now has not
static bool countdown_passed(uint16_t before, uint16_t after, uint16_t mark) {
  return !((uint16_t)(before - mark) & 0x8000) && ((uint16_t)(after - mark) & 0x8000);
}

// TG3000_ROUTINE($82:AB9D) race_countdown
void race_countdown(void) {
  uint16_t count = rd16(0x1ECE);
  if(count & 0x8000) {
    if(rd16(0x047C) & 0x8000) return;
    wr16(0x0233, 0x003D);
    wr16(0x02E6, 0x003E);
    if((rd16(0x03DC) & 0x00F0) != 0x0030) wr16(0x02E6, 0x0045);
    return;
  }
  if(count == 0) return;
  uint16_t left = (uint16_t)(count - rd16(0x1E9E));
  if(left & 0x8000) left = 0;
  wr16(0x1ECE, left);
  wr16(DP + 0x14, 0x001E);
  uint16_t light = 0;
  if(countdown_passed(count, left, 0x00D2)) light = 2;
  if(countdown_passed(count, left, 0x008C)) light = 3;
  if(countdown_passed(count, left, 0x0046)) light = 4;
  if(countdown_passed(count, left, 0x0002)) {  // GO
    wr16(DP + 0x14, 0x0022);
    wr16(0x1ECE, 1);
    static const uint16_t flags[] = {0x0244, 0x02F7, 0x02A6, 0x0359};
    for(int i = 0; i < 4; i++) wr16(flags[i], (uint16_t)(rd16(flags[i]) | 0x0008));
    light = 5;
  }
  wr16(0x0233, light);
  wr16(0x02E6, light);
  wr16(0x0295, light);
  wr16(0x0348, light);
  if(light == 0) return;
  uint16_t volume = rd16(DP + 0x14);
  sound_request((uint16_t)(volume | 0xFF00), (uint16_t)(0x2000 | (volume >> 8)));
}

// TG3000_ROUTINE($82:ECF1) race_scroll_commit
uint16_t race_scroll_commit(void) {
  wr16(0x1EEE, 0);
  wr16(0x1EF0, 0);
  uint32_t total = ((uint32_t)rd16(0x1EF6) << 16 | rd16(0x1EF4)) + ((uint32_t)rd16(0x0206) << 16 | rd16(0x0204));
  wr16(0x0200, rd16(0x0204));
  wr16(0x0202, rd16(0x0206));
  wr16(0x1EF4, (uint16_t)total);
  wr16(0x1EF6, (uint16_t)(total >> 16));
  wr16(0x020A, 0);
  wr16(0x020C, 0);
  return (uint16_t)(total >> 16);
}

// TG3000_ROUTINE($83:F9D1) car_lap_check
void car_lap_check(uint16_t dp) {
  if(rd16(dp + 0x26) < rd16(0x019A)) return;
  wr16(dp + 0x35, (uint16_t)(rd16(dp + 0x35) + 1));
  if(rd16(dp + 0x35) == 0) return;
  uint16_t left = (uint16_t)(rd16(0x1F06) - rd16(dp + 0x35));
  if(left != 0) {
    wr16(dp + 0x33, (uint16_t)(left + 9));
    return;
  }
  if(rd16(dp + 0x31) != 0) wr16(dp + 0x7C, (uint16_t)(rd16(dp + 0x7C) | 0x0001));
  const uint32_t mark = 0xFADE + (uint32_t)rd16(0x1EBA);
  wr16(mark, (uint16_t)(rd16(mark) | 0x0004));
  wr16(dp + 0x44, (uint16_t)(rd16(dp + 0x44) | 0x0001));
  wr16(dp + 0x25, 0);
  wr16(dp + 0x26, rd16(0x019A));
  uint16_t x = rd16(0x1F08);
  wr16(0x0446 + (uint32_t)x, rd16(0x1ECA));
  wr16(dp + 0x33, (uint16_t)(x + 0x12));
  wr16(0x1F08, (uint16_t)(x + 1));
  wr16(dp + 0x44, (uint16_t)((rd16(dp + 0x44) | 0x0004) & ~0x0008));
}

// TG3000_ROUTINE($82:B769) track_map_dot_put
void track_map_dot_put(uint16_t a, uint16_t y) {
  if((rom16(0x82DC68 + (uint32_t)rd16(0x047B)) & 0x8000) && y != 0) a = (y & 0x8000) ? 0 : (uint16_t)(rd16(0x019A) - 1);
  track_map_dot_position(a);
  track_map_dot_draw();
}

// TG3000_ROUTINE($80:B94F) empty_80B94F
void empty_80B94F(void) {}

// TG3000_ROUTINE($82:DA46) clc_82DA46
void clc_82DA46(void) {}

// TG3000_ROUTINE($83:FA32) clc_83FA32
void clc_83FA32(void) {}

// TG3000_ROUTINE($81:E7CE) far_7fff_4
void far_7fff_4(void) {
  wr16(DP + 0x24, 0x7FFF);
  wr16(DP + 0x26, 0x7FFF);
  wr16(DP + 0x2C, 0x7FFF);
  wr16(DP + 0x2E, 0x7FFF);
}

// TG3000_ROUTINE($80:F225) empty_80F225
void empty_80F225(void) {}

#define WINDOW_BANK 0x10000  // $7F:0000

static void window_shape(uint16_t dp, uint16_t a, uint16_t x, uint32_t widths) {
  uint16_t y = (uint16_t)((uint16_t)window_table_head(0x7F0000 | x, a) + 0x0033);
  const uint16_t start = y;
  wr16(dp + 0x14, 0x001A);
  uint16_t row = rom16(0x81C852 + (uint32_t)(rd16(dp + 0x1E) & 0xFFFE));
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
void window_shape_a(uint16_t dp, uint16_t a, uint16_t x) { window_shape(dp, a, x, 0x81C872); }

// TG3000_ROUTINE($80:DBCB) window_shape_b
void window_shape_b(uint16_t dp, uint16_t a, uint16_t x) { window_shape(dp, a, x, 0x81C9AA); }

// A message `message` replaces the one at `slot` when its priority ($83:A0A4 + 2 * message)
// is at least the current one's.
static void message_request(uint32_t slot, uint16_t message) {
  uint16_t current = rom16(0x83A0A4 + (uint32_t)(uint16_t)(rd16(slot) << 1));
  if(current <= rom16(0x83A0A4 + (uint32_t)(uint16_t)(message << 1))) wr16(slot, message);
}

// TG3000_ROUTINE($83:FEBD) car_message_request
void car_message_request(uint16_t dp, uint16_t message) { message_request((uint16_t)(dp + 0x33), message); }

// TG3000_ROUTINE($82:9BC9) race_message_request_0233
void race_message_request_0233(uint16_t message) { message_request(0x0233, message); }

// TG3000_ROUTINE($82:9BE5) race_message_request_02e6
void race_message_request_02e6(uint16_t message) { message_request(0x02E6, message); }

// TG3000_ROUTINE($82:9C01) race_message_request_0295
// (the third and fourth cars' slots: only the VS race runs them)
void race_message_request_0295(uint16_t message) { message_request(0x0295, message); }

// TG3000_ROUTINE($82:9C1D) race_message_request_0348
void race_message_request_0348(uint16_t message) { message_request(0x0348, message); }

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

// TG3000_ROUTINE($8A:824B) title_sprites_place
void title_sprites_place(void) {
  if(rd16(DP + 0x62) != 0xFFFF) return;  // never run
  wr16(0x080A, 0x00A4);
  wr16(0x060A, (uint16_t)(0x404D - rd16(DP + 0x4A) + rd16(DP + 0x74)));
  wr16(0x070A, (uint16_t)(0x0053 - rd16(DP + 0x4C) + rd16(DP + 0x76)));
  wr16(0x080C, 0x00A6);
  wr16(0x060C, (uint16_t)(rd16(0x060A) + 0x0010));
  wr16(0x070C, rd16(0x070A));
}

// TG3000_ROUTINE($8A:867C) rotation_from_angle
void rotation_from_angle(void) {
  const uint32_t x = (uint16_t)((rd16(DP + 0x34) >> 3) & 0x03FE);
  wr16(DP + 0x14, rom16(0x81CEA9 + x));
  wr16(DP + 0x1A, rom16(0x81CEA9 + x));
  wr16(DP + 0x16, rom16(0x81CDA9 + x));
  wr16(DP + 0x18, (uint16_t)(0 - rom16(0x81CDA9 + x)));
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

#define SPARKS 0x11000  // $7F:1000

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
      wr16(0x0902 + s, rom16(0x81D2C3 + (uint32_t)y));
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
  spark_lay(dp, 0x001C, rom16(0x81D2E3 + y));
  spark_lay(dp, 0x001C, (uint16_t)(rom16(0x81D2E3 + y) - 0x0808));
  if(n & 0x0003) return;
  spark_lay(dp, 0x001C, rom16(0x81D323 + y));
  spark_lay(dp, 0x003C, rom16(0x81D367 + y));  // (the original tests D+$86 & 3 again: the same)
}

// TG3000_ROUTINE($83:FD3C) car_clear_53
void car_clear_53(uint16_t dp) { wr8(dp + 0x53, 0); }

// TG3000_ROUTINE($80:E8B5) block_copy_7f2000
void block_copy_7f2000(uint16_t dp, uint16_t* x, uint16_t* y) {
  // DB-relative reads ($D419,Y with DB = $81): past $81:FFFF they reach bank $82
  wr16(dp + 0x14, bus_rd16((0x81D419 + (uint32_t)*y) & 0xFFFFFF));
  *y = (uint16_t)(*y + 2);
  do {  // the count is an 8-bit DEC
    wr8(0x12000 + (uint32_t)*x, bus_rd8((0x81D419 + (uint32_t)*y) & 0xFFFFFF));
    *x = (uint16_t)(*x + 1);
    *y = (uint16_t)(*y + 1);
    wr8(dp + 0x14, (uint8_t)(rd8(dp + 0x14) - 1));
  } while(rd8(dp + 0x14) != 0);
}

// TG3000_ROUTINE($8A:99E2) text_line_push
void text_line_push(uint16_t x) {
  for(uint16_t at = (uint16_t)((x >> 1) << 4);; at = (uint16_t)(at + 1)) {
    uint8_t c = rd8(0x17918 + (uint32_t)at);
    if(c == 0) break;
    byte_buffer_push(c);
  }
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

// One BCD digit group add (the 65816's ADC in decimal mode, for valid BCD): the four
// digits of a + b + carry, and the carry out.
static uint16_t bcd_add4(uint16_t a, uint16_t b, bool* carry) {
  uint16_t sum = 0;
  unsigned c = *carry;
  for(int shift = 0; shift < 16; shift += 4) {
    unsigned d = ((a >> shift) & 0xF) + ((b >> shift) & 0xF) + c;
    c = d > 9;
    if(c) d -= 10;
    sum |= (uint16_t)(d << shift);
  }
  *carry = c;
  return sum;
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

// TG3000_ROUTINE($83:FD26) car_set_53 (value 1)
// TG3000_ROUTINE($83:FD31) car_set_53 (value 2)
// TG3000_ROUTINE($83:FD45) car_set_53 (their shared tail: D+$53 as set)
void car_set_53(uint16_t dp, uint8_t value) {
  wr8(dp + 0x53, value);
  const uint32_t x = rd16(0x011A);
  wr16(dp + 0xB1, (uint16_t)(rd8(0x8CB3 + x) | rd8(0x8CB5 + x) << 8));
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

// TG3000_ROUTINE($8A:9AC9) text_lines_copy
void text_lines_copy(void) {
  if(rd16(DP + 0x56) == 0) return;
  uint16_t y = 0;
  do {
    uint16_t x = rd16(DP + 0x54);
    uint8_t c;
    do {
      c = rom8(0x8A9DEE + (uint32_t)y);
      wr8(0x17918 + (uint32_t)x, c);
      x = (uint16_t)(x + 1);
      y = (uint16_t)(y + 1);
    } while(c != 0);
    wr16(DP + 0x54, (uint16_t)(rd16(DP + 0x54) + 0x0010));
    wr16(DP + 0x56, (uint16_t)(rd16(DP + 0x56) - 1));
  } while(rd16(DP + 0x56) != 0);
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

static void race_section_seek(uint16_t position, uint16_t offset) {
  for(;;) {
    uint16_t pos = rd16(position);
    uint16_t entry = bus_rd16(0x840000 + (uint32_t)(uint16_t)(rd16(DP + 0x9C) + rd16(DP + offset)));
    if(pos < entry || (uint16_t)(pos - entry) < 0x0040) return;
    wr16(DP + offset, (uint16_t)(rd16(DP + offset) + 0x0014));
  }
}

// TG3000_ROUTINE($85:9D39) race_section_seek_1
void race_section_seek_1(void) { race_section_seek(0x023E, 0xA2); }

// TG3000_ROUTINE($85:9D5A) race_section_seek_2
void race_section_seek_2(void) { race_section_seek(0x02F1, 0xA6); }

static void row_copy(uint16_t a, uint16_t x, uint32_t to) {
  uint16_t from = (uint16_t)(a + bus_rd16(0x8384B1 + (uint32_t)x));  // DB = $83
  for(uint16_t y = 0; y < 0x20; y = (uint16_t)(y + 2), from = (uint16_t)(from + 2))
    wr16(to + y, bus_rd16(0x7F0000 + (uint32_t)from));
}

// TG3000_ROUTINE($85:82D8) row_copy_6a33
void row_copy_6a33(uint16_t a, uint16_t x) { row_copy(a, x, 0x6A33); }

// TG3000_ROUTINE($85:82FA) row_copy_6b33
void row_copy_6b33(uint16_t a, uint16_t x) { row_copy(a, x, 0x6B33); }

// TG3000_ROUTINE($82:AD99) tile_block_5x5
void tile_block_5x5(uint16_t first) {
  wr16(DP + 0x16, first);
  uint16_t x = 0;
  wr16(DP + 0x14, 0x0005);
  do {
    for(int row = 0; row < 5; row++) {
      wr16(0x10130 + (uint32_t)x, rd16(DP + 0x16));
      wr16(DP + 0x16, (uint16_t)(rd16(DP + 0x16) + 1));
      x = (uint16_t)(x + 0x0040);
    }
    x = (uint16_t)(x - 0x013E);  // back to the top, one column on
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) - 1));
  } while(rd16(DP + 0x14) != 0);
}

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

// TG3000_ROUTINE($86:CE4A) rows_7f_copy8
void rows_7f_copy8(uint16_t* x, uint16_t* y) {
  for(int row = 0; row < 8; row++) {
    if(row) *y = (uint16_t)(*y + 8);
    for(int i = 0; i < 0x38; i++) {  // MVN: a byte at a time, upwards
      wr8(0x10000 + (uint32_t)*y, rd8(0x10000 + (uint32_t)*x));
      *x = (uint16_t)(*x + 1);
      *y = (uint16_t)(*y + 1);
    }
  }
}

// TG3000_ROUTINE($80:C31A) block_c4_build
void block_c4_build(uint16_t dp) {
  const uint16_t at = rd16(dp + 0xC4);
  // two MVNs into bank $81 (opcode, destination bank, source bank)
  for(uint16_t i = 0; i < 0x60; i++) wr8((uint16_t)(at + i), rom8(0x9B8000 + i));
  for(uint16_t i = 0; i < 0x20; i++) wr8((uint16_t)(at + 0x60 + i), rom8(0x80B2D2 + i));
  wr16((uint16_t)(at + 0x0102), 0x0E03);
  wr16((uint16_t)(at + 0x0104), 0x0040);
  wr16((uint16_t)(at + 0x0106), 0x109F);
  wr16((uint16_t)(at + 0x0108), 0x0000);
  wr16((uint16_t)(at + 0x0122), 0x0E03);
  wr16((uint16_t)(at + 0x0124), 0x0040);
}

// TG3000_ROUTINE($80:EBCE) queue_7f_init
void queue_7f_init(uint16_t dp) {
  wr16(dp + 0xCC, 0);
  wr16(dp + 0xC6, 0);
  wr16(dp + 0xE5, 0x0080);
  wr16(dp + 0xE1, 0x0040);
  wr16(dp + 0xD1, 0);
  uint16_t x = rd16(dp + 0x5E);
  for(int i = 0; i < 0x1C; i++, x = (uint16_t)(x + 2)) wr16(0x10000 + (uint32_t)x, 0xFFFF);
  wr16(0x10000 + (uint32_t)x, 0xFFFE);
}

// TG3000_ROUTINE($8A:9BF6) text_map_clear
void text_map_clear(void) {
  wr16(DP + 0x60, 0);
  wr16(DP + 0x14, 0);
  wr16(DP + 0x58, 0);
  for(uint32_t x = 0; x <= 0x140; x += 2) wr16(0x17918 + x, 0);
  for(uint32_t x = 0; x <= 0x26; x += 2) wr16(0x17FBC + x, 0);
}

// TG3000_ROUTINE($8A:98B4) variant_offsets_add
void variant_offsets_add(void) {
  variant_5a();
  const uint32_t table = variant_2() ? 0x8A9DB5 : 0x8A9D8D;
  uint16_t x = 0;
  do {
    const uint16_t y = (uint16_t)(rd8(0x0446 + (uint32_t)x) << 1);
    wr16(0x041C + (uint32_t)y, (uint16_t)(rd16(0x041C + (uint32_t)y) + rom16(table + (uint32_t)(uint16_t)(x << 1))));
    x = (uint16_t)(x + 1);
    wr16(DP + 0x5A, (uint16_t)(rd16(DP + 0x5A) - 1));
  } while(rd16(DP + 0x5A) != 0);
}

// TG3000_ROUTINE($8A:81BA) palettes_load_8a
void palettes_load_8a(void) {
  upload_cgram_now(0x80, 0x7E, 0x81E2, 0x0020);
  upload_cgram_now(0x90, 0x7E, 0x8202, 0x0020);
  upload_cgram_now(0xA0, 0x7E, 0x8222, 0x0020);
  upload_cgram_now(0x01, 0x7E, 0x8114, 0x001E);
  const uint16_t at = bus_rd16(0x8A934F + (uint32_t)(uint16_t)(rd16(0x1536) << 3));
  upload_cgram_now(0xA0, 0x7E, at, 0x0020);
}

// TG3000_ROUTINE($85:9D7B) track_map_load
uint16_t track_map_load(uint16_t dp, uint16_t* end) {
  if((bus_rd16(0x85A439 + (uint32_t)rd16(0x047B)) & 0x8000) && rd8(0x039C)) {
    for(uint32_t x = 0; x < 0x1040; x += 2) wr16(0x6C33 + x, 0x3FFF);
    return 0;
  }
  return decompress(dp, 0x8C, 0x95E3, 0x7E, 0x6C33, end);
}

// TG3000_ROUTINE($82:A954) track_segments_load
void track_segments_load(uint16_t dp) {
  uint16_t end;
  decompress(dp, 0x9A, 0x8000, 0x7F, 0x0000, &end);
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

// TG3000_ROUTINE($8A:C19C) sprite_slots_six
void sprite_slots_six(void) {
  for(uint32_t x = 0; x < 0x0C; x += 2) {
    wr16(0x0800 + x, (uint16_t)(rom16(0x8AC443 + x) | 0x2000));
    wr16(0x0600 + x, rd16(DP + 0x42));
    wr16(DP + 0x42, (uint16_t)(rd16(DP + 0x42) + 0x0010));
    wr16(0x0700 + x, rd16(DP + 0x44));
    wr16(0x0500 + x, 0x0001);
  }
}

static void tiles_planar_to(uint16_t offset, uint16_t x, uint16_t vram);

// TG3000_ROUTINE($8A:8CB7) tiles_planar_upload
void tiles_planar_upload(uint16_t offset, uint16_t x) { tiles_planar_to(offset, x, 0x6FE0); }

// TG3000_ROUTINE($85:817B) tiles_planar_upload_5fe0
void tiles_planar_upload_5fe0(uint16_t offset, uint16_t x) { tiles_planar_to(offset, x, 0x5FE0); }

static void tiles_planar_to(uint16_t offset, uint16_t x, uint16_t vram) {
  wr16(DP + 0x38, offset);
  const uint16_t size = bus_rd16(0x83851B + (uint32_t)x);  // DB = $83 at entry
  wr16(DP + 0x3C, (uint16_t)(size >> 5));  // tiles
  uint16_t at = (uint16_t)(bus_rd16(0x8384B1 + (uint32_t)x) + offset);
  do {
    for(uint32_t row = 0; row < 0x10; row += 2) {
      wr8(DP + 0x3A, 0x04);
      do {  // a byte: two pixels, high nibble first, each bit rotated into its plane byte
        uint8_t b = rd8(0x10000 + (uint32_t)at);
        for(int half = 0; half < 2; half++, b = (uint8_t)(b << 4)) {
          static const uint8_t plane[4] = {0x25, 0x24, 0x15, 0x14};  // bit 3, 2, 1, 0
          for(int bit = 0; bit < 4; bit++) {
            const uint32_t p = DP + plane[bit] + row;
            wr8(p, (uint8_t)((rd8(p) << 1) | ((b >> (7 - bit)) & 1)));
          }
        }
        at = (uint16_t)(at + 1);
        wr8(DP + 0x3A, (uint8_t)(rd8(DP + 0x3A) - 1));
      } while(rd8(DP + 0x3A) != 0);
    }
    at = (uint16_t)(at - 0x20);
    for(uint32_t i = 0; i < 0x20; i += 2) wr16(0x10000 + (uint32_t)(uint16_t)(at + i), rd16(DP + 0x14 + i));
    at = (uint16_t)(at + 0x20);
    wr16(DP + 0x3C, (uint16_t)(rd16(DP + 0x3C) - 1));
  } while(rd16(DP + 0x3C) != 0);
  wr16(DP + 0x14, 0x007F);
  upload_vram_now(vram, 0x7F, (uint16_t)(bus_rd16(0x8384B1 + (uint32_t)x) + rd16(DP + 0x38)), size);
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

// A car's progress: the words at $7E:FAB5, $FAB7 and $FAD3 + `x`, low to high.
static uint64_t car_progress(uint16_t x) {
  return (uint64_t)rd16(0xFAB5 + (uint32_t)x) | (uint64_t)rd16(0xFAB7 + (uint32_t)x) << 16 |
         (uint64_t)rd16(0xFAD3 + (uint32_t)x) << 32;
}

// TG3000_ROUTINE($82:AD2C) race_positions_update
void race_positions_update(void) {
  wr16(0x0142, 0);
  wr16(0x0144, 0);
  const uint64_t p1 = car_progress(0x0000), p2 = car_progress(0x0035);
  for(uint16_t car = 0, x = 0; car < 20; car++, x = (uint16_t)(x + 0x35)) {
    const uint64_t v = car_progress(x);
    if(!(((v - p1) >> 47) & 1)) wr16(0x0142, (uint16_t)(rd16(0x0142) + 1));
    if(!(((v - p2) >> 47) & 1)) wr16(0x0144, (uint16_t)(rd16(0x0144) + 1));
  }
  if(rd16(0x0142) != rd16(0x1ED2)) {
    wr16(0x1ED2, rd16(0x0142));
    race_message_request_0233((uint16_t)(rd16(0x0142) + 0x25));
  }
  if(rd16(0x0144) != rd16(0x1ED4)) {
    wr16(0x1ED4, rd16(0x0144));
    race_message_request_02e6((uint16_t)(rd16(0x0144) + 0x25));
  }
}

// The band merge's two views (vs-race-10): the one-player race and the VS race's first pair
// use the first, the VS race's second pair the second.
typedef struct {
  uint16_t aAt, bAt;       // the lists' start indices
  uint32_t aList, bList;   // the two players' line lists (bank $7E)
  uint16_t split;          // non-zero: the merged table starts at 2 (else $34)
  uint16_t yKept;          // where the start is kept
  uint16_t marks, lines, flags;
} BandsView;
static const BandsView bandsViews[2] = {
  {0x0164, 0x0168, 0x4CFE, 0x4D4A, 0x00B4, 0x00C0, 0x047E, 0x0486, 0x0596},
  {0x0166, 0x016A, 0x4D96, 0x4DE2, 0x00B6, 0x00C6, 0x0482, 0x050E, 0x061E},
};

static uint16_t bands_merge(const BandsView* v) {
  wr16(DP + 0x14, rd16(v->aAt));
  wr16(DP + 0x16, rd16(v->bAt));
  wr16(DP + 0x18, 0x8080);
  uint16_t y = 0x0002, x = 0x0002;
  if(rd16(v->split) == 0) {
    y = 0x0034;
    x = 0x0000;
  }
  wr16(v->yKept, y);
  wr16(DP + 0x1A, x);
#define BAND_A() rd8(v->aList + (uint32_t)rd16(DP + 0x14))
#define BAND_B() rd8(v->bList + (uint32_t)rd16(DP + 0x16))
  uint8_t a = BAND_A(), b = BAND_B();
  if(a == b) {
    wr8(v->marks + (uint32_t)x, 0x39);
  } else {
    wr8(v->marks + (uint32_t)x, a < b ? 0x19 : 0x29);
    wr8(v->marks + 1 + (uint32_t)x, 0x39);
  }
  for(;;) {
    a = BAND_A();
    b = BAND_B();
    if(a == b) {
      wr8(v->lines + (uint32_t)y, a);
      if(a == 0) return y;
      wr8(v->flags + (uint32_t)y, (uint8_t)(0x0E | rd8(DP + 0x18) | rd8(DP + 0x19)));
      wr8(DP + 0x18, 0);
      wr8(DP + 0x19, 0);
      y = (uint16_t)(y + 1);
      wr8(DP + 0x14, (uint8_t)(rd8(DP + 0x14) + 1));
      wr8(DP + 0x16, (uint8_t)(rd8(DP + 0x16) + 1));
      continue;
    }
    // the lower line goes first; a list already at its zero gives way to the other
    bool first = a < b;
    for(;;) {
      if(first) {
        if((a = BAND_A()) == 0) { first = false; continue; }
        wr8(v->lines + (uint32_t)y, a);
        wr8(v->flags + (uint32_t)y, (uint8_t)(0x02 | rd8(DP + 0x19)));
        wr8(DP + 0x19, 0);
        wr8(DP + 0x14, (uint8_t)(rd8(DP + 0x14) + 1));
      } else {
        if((b = BAND_B()) == 0) { first = true; continue; }
        wr8(v->lines + (uint32_t)y, b);
        wr8(v->flags + (uint32_t)y, (uint8_t)(0x0C | rd8(DP + 0x18)));
        wr8(DP + 0x18, 0);
        wr8(DP + 0x16, (uint8_t)(rd8(DP + 0x16) + 1));
      }
      y = (uint16_t)(y + 1);
      break;
    }
  }
#undef BAND_A
#undef BAND_B
}

// TG3000_ROUTINE($85:B1FF) race_bands_merge
uint16_t race_bands_merge(void) { return bands_merge(&bandsViews[0]); }

// TG3000_ROUTINE($85:B2B7) race_bands_merge2
uint16_t race_bands_merge2(void) { return bands_merge(&bandsViews[1]); }

// TG3000_ROUTINE($85:B1F9) vs_bands_merge
uint16_t vs_bands_merge(void) {
  (void)race_bands_merge();
  return race_bands_merge2();
}

// TG3000_ROUTINE($8A:8F18) hdma_gradients_init
void hdma_gradients_init(void) {
  wr8(0x2C00, 0xFF);
  wr8(0x2C03, 0xFF);
  wr8(0x2C06, 0x00);
  wr16(0x2C01, 0x2800);
  wr16(0x2C04, 0x2A00);
  wr16(DP + 0x68, 0x2000);
  wr16(DP + 0x6A, 0x007E);
  wr16(DP + 0x6C, 0x0000);
  wr16(DP + 0x3A, 0);
  wr16(DP + 0x3C, 0);
  wr16(DP + 0x34, 0);
  wr16(DP + 0x36, 0);
  wr16(DP + 0x38, 0);
  hdma_gradient_build();
  uint32_t x = (uint16_t)(rd16(0x1536) << 3);
  wr16(DP + 0x34, 0);
  wr16(DP + 0x36, 0);
  wr16(DP + 0x38, bus_rd16(0x8A934B + x));
  hdma_gradient_build();
  wr16(DP + 0x3A, 1);
  wr16(DP + 0x3C, 1);
  x = (uint16_t)(rd16(0x1536) << 3);
  wr16(DP + 0x34, bus_rd16(0x8A934B + x));
  wr16(DP + 0x36, bus_rd16(0x8A934D + x));
  wr16(DP + 0x38, rd16(DP + 0x72));
  hdma_gradient_build();
}

static void flags_1e9c(uint16_t bits) { wr16(0x1E9C, (uint16_t)(rd16(0x1E9C) | bits)); }

// The original's TRB of `mask` from `at` (the pad's new presses: $000E, or $0012 for the second pad):
// true when any of its bits were set.
static bool pressed_take_at(uint16_t at, uint16_t mask) {
  uint16_t m = rd16(at);
  wr16(at, (uint16_t)(m & ~mask));
  return (m & mask) != 0;
}

// A player's controls by hand, when its car is not the computer's: player_frame_setup's ($83:E383)
// and mode1_player2_frame_setup's ($83:E4E3, two-race-1). Both skip player_road_limits.
typedef struct {
  uint16_t pad;     // the held buttons ($000C, $0010); the new presses at +2
  uint16_t keys;    // the five key words: accelerate, brake, item, next, previous ($039D, $03CC)
  uint16_t item;    // the item chosen ($014C, $014E)
  uint16_t items;   // the items carried, a byte each ($0397, $03C6)
  uint16_t parts;   // the item's byte to show ($024E, $0301) and where it goes ($025C, $030F)
  uint16_t shown;
  uint16_t view;    // the brake's view word ($2142, $2160)
  bool last_guard;  // the second player's "next" first tests the item for 5 ($83:E572)
} PlayerKeys;

static void player_controls(const PlayerKeys* k) {
  const uint16_t pad = rd16(k->pad), presses = (uint16_t)(k->pad + 2);
  if(pad & rd16(k->keys)) flags_1e9c(0x0001);
  uint16_t view = 0x0058;
  if(pad & rd16((uint16_t)(k->keys + 2))) {
    flags_1e9c(0x0002);
    view = 0x109F;
  }
  wr16(k->view, view);
  if(pad & 0x0200) flags_1e9c(0x0004);
  if(pad & 0x0100) flags_1e9c(0x0008);
  const uint16_t use = rd16((uint16_t)(k->keys + 4));
  if(pressed_take_at(presses, use)) flags_1e9c(bus_rd16(0x86DD59 + (uint32_t)(uint16_t)(rd16(k->item) << 1)));
  if(use & rd16(k->pad)) flags_1e9c(bus_rd16(0x86DD63 + (uint32_t)(uint16_t)(rd16(k->item) << 1)));
  if(pressed_take_at(presses, rd16((uint16_t)(k->keys + 8)))) {  // the previous item carried, or item 0
    for(uint16_t i = rd16(k->item);;) {
      i = (uint16_t)(i - 1);
      if(i == 0) { wr16(k->item, i); break; }
      if(i & 0x8000) break;
      if(rd8(k->items + (uint32_t)i)) { wr16(k->item, i); break; }
    }
  }
  if(pressed_take_at(presses, rd16((uint16_t)(k->keys + 6))) && !(k->last_guard && rd16(k->item) == 5)) {
    for(uint16_t i = rd16(k->item);;) {  // the next item carried, below 5
      i = (uint16_t)(i + 1);
      if(i == 5) break;
      if(rd8(k->items + (uint32_t)i)) { wr16(k->item, i); break; }
    }
  }
  const uint16_t item = rd16(k->item);
  wr16(k->shown, rd8(k->parts + (uint32_t)item));
  wr16(0x1F2E, item);
}
static const PlayerKeys player1_keys = {0x000C, 0x039D, 0x014C, 0x0397, 0x024E, 0x025C, 0x2142, false};
static const PlayerKeys player2_keys = {0x0010, 0x03CC, 0x014E, 0x03C6, 0x0301, 0x030F, 0x2160, true};

// TG3000_ROUTINE($83:E2D7) player_frame_setup
void player_frame_setup(void) {
  wr16(0x1EBE, 0x8000);
  const uint16_t t = rd8(0x0395);
  wr16(0x1EB2, t);
  wr16(0x022B, car_handling_load((uint16_t)((rd16(0x021F) << 1) + bus_rd16(0x86DAD9 + (uint32_t)((t & 0x7F) << 1)))));
  uint32_t x = (uint32_t)rd8(0x0393) << 1;
  wr16(0x1EA8, bus_rd16(0x86DCE1 + x));
  wr16(0x1EC0, bus_rd16(0x86DCED + x));
  x = (uint32_t)rd8(0x0397) << 1;
  wr16(0x1EB4, bus_rd16(0x86DD29 + x));
  wr16(0x1EB6, bus_rd16(0x86DD35 + x));
  wr16(0x1EB8, bus_rd16(0x86DD41 + ((uint32_t)rd8(0x0394) << 1)));
  wr16(0x1F30, bus_rd16(0x86DD4D + ((uint32_t)rd8(0x0396) << 1)));
  wr16(0x1ECA, 0);
  wr16(0x1EBA, 0);
  wr16(0x1ECC, 0);
  wr16(0x1F2C, rd16(0x1E66));
  wr16(0x1EBC, (uint16_t)((rd16(0x0226) << 1) & 0x003E));
  wr16(0x1E9C, 0);
  if((rd16(0x0244) & 0x0004) || !(rd16(0x03DC) & 0x0010)) {
    player_road_limits(0x0200);
    return;
  }
  player_controls(&player1_keys);
}

// One object: D+$7C = D+$84 + `dy`, D+$7A = the word at D+`base` + `dx` + that sum's carry.
static void scene_object_at(uint16_t dy, uint16_t base, uint16_t dx) {
  const uint32_t sum = (uint32_t)rd16(DP + 0x84) + dy;
  wr16(DP + 0x7C, (uint16_t)sum);
  wr16(DP + 0x7A, (uint16_t)(rd16(DP + base) + dx + (sum >> 16)));
}

// TG3000_ROUTINE($8A:86AB) scene_objects_place
uint16_t scene_objects_place(void) {
  const uint16_t x8 = (uint16_t)(rd16(0x1536) << 3);
  if(!(bus_rd16(0x8A9351 + (uint32_t)x8) & 0x0001)) return x8;
  const uint16_t v = (uint16_t)(rd16(DP + 0x3C) >> 6);
  wr16(DP + 0x7E, v);
  wr16(DP + 0x80, (uint16_t)(v >> 1));
  wr16(DP + 0x82, (uint16_t)(v >> 1));
  const uint16_t neg = (uint16_t)-rd16(DP + 0x62);
  wr16(DP + 0x84, neg);
  wr16(DP + 0x86, neg);
  wr16(DP + 0x88, neg);
  uint16_t x = 0;
  scene_object_at(0x0010, 0x7E, 0x0014);
  x = scene_object_large(x);
  scene_object_at(0x0020, 0x7E, 0x00C8);
  x = scene_object_large(x);
  wr16(DP + 0x7C, rd16(DP + 0x84));  // no add: the carry stays clear
  wr16(DP + 0x7A, (uint16_t)(rd16(DP + 0x80) + 0x000A));
  x = scene_object_small(x);
  scene_object_at(0x0032, 0x82, 0x0012);
  x = scene_object_small(x);
  scene_object_at(0x0028, 0x80, 0x00F0);
  x = scene_object_small(x);
  scene_object_at(0x0032, 0x82, 0x00C8);
  x = scene_object_small(x);
  scene_object_at(0x0019, 0x82, 0x0080);
  x = scene_object_small(x);
  // CLC then SBC #$0A: $0B less; its carry (no borrow) goes into the ADC
  const uint16_t y = rd16(DP + 0x84);
  wr16(DP + 0x7C, (uint16_t)(y - 0x000B));
  wr16(DP + 0x7A, (uint16_t)(rd16(DP + 0x80) + 0x0140 + (y >= 0x000B)));
  return scene_object_small(x);
}

// The results table by variant (bits 8-9 of $03DC), and the offset result_tally adds.
static uint32_t result_table(uint16_t* offset) {
  switch(rd16(0x03DC) & 0x0300) {
    case 0x0000: *offset = 0x0000; return 0x85D501;
    case 0x0100: *offset = 0x001C; return 0x85D530;
    default:     *offset = 0x0044; return 0x85D55F;
  }
}

// TG3000_ROUTINE($84:A31B) result_slot_step
void result_slot_step(void) { result_slot_step_at(rd16(0x0444)); }

// TG3000_ROUTINE($84:A31E) result_slot_step_at
void result_slot_step_at(uint16_t track) {
  uint16_t off;
  const uint32_t t = result_table(&off);
  if(bus_rd8(t + (uint32_t)track)) wr16(0x036C, (uint16_t)(rd16(0x036C) + 4));
}

// TG3000_ROUTINE($82:884B) race_pause
bool race_pause(void) {
  wr16(0x0026, (uint16_t)(rd16(0x0026) | 0x0010));
  wr16(0x03E0, 0xFFFC);
  if(rd16(0x03E2) & 0x0004) wr16(0x1E94, (rd16(0x1E94) & 0x8000) ? rd16(0x047B) : 0x8000);
  const uint16_t saved = rd16(0x4E4D);  // $7E:4E4D
  wr16(0x4E4D, 0);
  for(;;) {
    for(int shown = 1; shown >= 0; shown--) {  // "PAUSE", then a blank
      text_centred_line_at(0x4E61, shown ? 0x0088 : 0x008C);
      wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0004));
      for(uint16_t x = 0x0040; x != 0; x--) {
        const uint16_t pad = rd16(0x000E);
        wr16(0x000E, (uint16_t)(pad & ~0x1000));  // TRB: Start taken off
        if(pad & 0x1000) {
          text_centred_line_at(0x4E61, (uint16_t)(rd16(0x0233) << 1));
          wr16(0x4E4D, saved);
          wr16(0x03E0, 0x0004);
          wr16(0x0026, (uint16_t)(rd16(0x0026) & ~0x0010));
          return false;
        }
        if(shown) wait_frames(1);
        if((rd16(0x000C) & 0x0030) == 0x0030) {  // L and R held: quit
          wr16(0x0148, 0);
          wr16(0x0146, 0xFF00);
          while(rd16(0x0146) != 0) platform_wait_vblank();  // (two-race-33: the fade, done by the NMI)
          wr16(0x0446, 0xFFFF);
          return true;
        }
        if(!shown) wait_frames(1);
      }
    }
  }
}

// TG3000_ROUTINE($84:A34B) result_tally
void result_tally(void) { result_tally_at(rd16(0x0444)); }

// TG3000_ROUTINE($84:A34E) result_tally_at
void result_tally_at(uint16_t track) {
  uint16_t off;
  const uint32_t t = result_table(&off);
  if(!bus_rd8(t + (uint32_t)track)) return;
  const uint16_t x = bus_rd16(0x85D590 + (uint32_t)(uint16_t)(off + rd16(0x036C)));
  wr16(0x036E + (uint32_t)x, (uint16_t)(rd16(0x036E + (uint32_t)x) + 1));
}

// TG3000_ROUTINE($8A:94C3) results_screen (long)
void results_screen(void) {
  results_screen_load();
  results_screen_show();
}

// (the part up to the first wait: no TG3000_ROUTINE of its own, its row is results_screen's
// entry with endAt $8A:95EB)
static void results_screen_load_rest(void);
void results_screen_load(void) {
  wr16(0x1B38, (uint16_t)(rd16(0x1B38) & ~0x00FF));
  results_screen_load_rest();
}

// TG3000_ROUTINE($8A:96AD) two_player_last_screen (long)
// The two-player game's last screen (two-race-52, from its bytes; never run: no movie plays the
// two-player game's eight tracks): results_screen with $1B38's low byte set ($FF: TSB) instead
// of cleared; its own text_map_clear, variant_offsets_add and results_text, then JMP $94D5, into
// results_screen's code (to its RTL).
void two_player_last_screen(void) {
  wr16(0x1B38, (uint16_t)(rd16(0x1B38) | 0x00FF));
  results_screen_load_rest();
  results_screen_show();
}

// two-player-load: two_player_last_screen's part up to the first wait (its row's endAt $8A:95EB)
void two_player_last_screen_load(void) {
  wr16(0x1B38, (uint16_t)(rd16(0x1B38) | 0x00FF));
  results_screen_load_rest();
}

static void results_screen_load_rest(void) {
  text_map_clear();
  variant_offsets_add();
  results_text();
  clear_vram();
  wr16(0x0196, 0);
  wr16(0x0198, 0);
  wr16(0x019A, 0);
  video_load_screen_long(0x8A9D31);
  wr16(0x0008, 0x8934);  // the NMI hook: nmi_tail
  decompress_to_vram(DP, 0x88, 0x8601, 0x1000);
  upload_cgram_now(0x60, 0x86, 0xF40B, 0x0040);
  upload_cgram_now(0x10, 0x8A, 0x9D2D, 0x0020);
  decompress_to_vram(DP, 0x91, 0xAADF, 0x7400);
  for(uint32_t x = 0; x < 0x7000; x += 2) wr16(0x10800 + x, 0);  // $7F:0800
  for(uint16_t i = 0; i < 0x10; i++) video_write_vram_word((uint16_t)(0x5000 + i), 0);
  oam_clear_long();
  upload_cgram_now(0x80, 0x8C, 0x95C3, 0x0020);
  upload_cgram_now(0x00, 0x86, 0xF44B, 0x0020);
  decompress_to_vram(DP, 0x87, 0xF861, 0x0800);
  clear_tilemap_7f();
  wr16(DP + 0x6A, (uint16_t)(rd16(DP + 0x6A) + 1));
  stars_scatter_8a();
  stars_draw_8a(0x0000, 0x0040);
  oam_finish_0b00(DP);
  video_set_bg2_vofs(0x0008);
  wr16(DP + 0x7A, 0x27FF);
  wr16(DP + 0x7C, 0);
  wr16(DP + 0x80, 0);
  wr16(DP + 0x82, 0);
  wr16(DP + 0x86, 0x4000);
  hdma_coldata_setup();
  wr16(0x000E, 0);
  wr16(0x0012, 0);
  wr16(DP + 0x40, 0);
  wr16(DP + 0x7C, 0x0100);
  wr16(DP + 0x86, 0);
  wr16(0x0008, 0xFC14);  // the NMI hook: $80:FC14
  wr16(DP + 0x90, 0xFFFF);
  wr16(DP + 0x2C, 0x0001);
  wr16(DP + 0x3A, 0x0002);
  wr16(DP + 0x3C, 0x0007);
  text_buffer_screen();
  upload_7f_to_3000();
}

// TG3000_ROUTINE($8A:95EB) results_screen_show
void results_screen_show(void) {
  wait_frames(1);
  video_hdma_enable(0x04);
  platform_set_rom_speed(0x00);  // (a 16-bit store at $420C)
  wr16(0x0198, 0x0F00);
  wr16(0x0196, 0x0080);
  wr16(DP + 0x6E, 0);
  for(;;) {
    wait_frames(1);
    video_upload_vram(0x4000, 0x7F0800, 0x0800);
    results_frame_count();
    stars_draw_8a(rd16(DP + 0x7C), (uint16_t)(rd16(DP + 0x86) >> 8));
    oam_finish_0b00(DP);
    wr16(0x0026, (uint16_t)(rd16(0x0026) | 0x0002));
    if(!(rd16(0x1B37) & 0x8000) || rd16(0x019A) == 0x0F00) fade_out_on_confirm();
    wr16(DP + 0xF8, (uint16_t)(rd16(DP + 0xF8) & ~0x0001));
    if(rd16(0x019A) == 0) return;
    hdma_table_0d00_settle();
  }
}

// TG3000_ROUTINE($8A:9D1E) clear_041c
void clear_041c(void) {
  for(uint32_t x = 0; x < 0x28; x += 2) wr16(0x041C + x, 0);
}

// TG3000_ROUTINE($80:E8CE) name_copy_7f2000
void name_copy_7f2000(uint16_t dp, uint16_t* x, uint16_t* y) {
  *y = rd16(dp + 0x94);
  for(uint8_t c; (c = rd8(0x037E + (uint32_t)*y)) != 0; *x = (uint16_t)(*x + 1), *y = (uint16_t)(*y + 1))
    wr8(0x12000 + (uint32_t)*x, c);
  wr16(0x12000 + (uint32_t)*x, 0x0100);
  wr16(0x12002 + (uint32_t)*x, 0x1400);
  *x = (uint16_t)(*x + 4);
}

static uint16_t player_car(uint16_t dp) { return rd16(0x03A8 + (uint32_t)rd16(dp + 0x94)); }

// TG3000_ROUTINE($80:E8F4) car_blocks_7f2000
void car_blocks_7f2000(uint16_t dp, uint16_t* x, uint16_t* y) {
  const uint16_t car = player_car(dp);
  if(car & 0x8000) {
    *y = 0x00A8;
    block_copy_7f2000(dp, x, y);
    return;
  }
  *y = rom16(0x81D3C9 + (uint32_t)(uint16_t)(car << 1));
  block_copy_7f2000(dp, x, y);
  *y = 0x00BE;
  block_copy_7f2000(dp, x, y);
}

// TG3000_ROUTINE($80:E911) car_block_7f2000
void car_block_7f2000(uint16_t dp, uint16_t* x, uint16_t* y) {
  uint16_t car = player_car(dp);
  if(car & 0x8000) car = 0x0013;
  *y = rom16(0x81D3F1 + (uint32_t)(uint16_t)(car << 1));
  block_copy_7f2000(dp, x, y);
}

// TG3000_ROUTINE($84:A41B) track_next
uint16_t track_next(void) {
  uint32_t list;
  switch(rd16(0x03DC) & 0x0300) {
    case 0x0100: list = 0x8ACADE; break;
    case 0x0200: list = 0x8ACB01; break;
    default:     list = 0x8ACAC4; break;
  }
  uint16_t x = 0;
  while(bus_rd8(list + x) != rd16(0x0444)) x = (uint16_t)(x + 1);  // a 16-bit compare
  x = (uint16_t)(x + 1);
  wr16(0x0444, bus_rd8(list + x));
  return x;
}

// TG3000_ROUTINE($84:A4ED) results_init
void results_init(void) {
  wr16(0x0444, 0);
  for(uint16_t i = 0; i < 0x16; i++) wr8(0x0368 + i, rom8(0x8385AB + i));
  for(uint16_t i = 0; i < 0x0F; i++) wr8(0x038E + i, rom8(0x8385D1 + i));
  for(uint16_t i = 0; i < 0x0F; i++) wr8(0x03BD + i, rom8(0x838600 + i));
  for(uint16_t i = 0, v = 0x0100; i < 10; i++, v = (uint16_t)(v + 0x0202)) wr16(0x0446 + 2u * i, v);
  wr16(0x036C, 0);
  if(rd16(0x03E2) & 0x0002) {
    static const uint16_t items[8] = {0x0398, 0x0399, 0x039A, 0x039C, 0x03C7, 0x03C8, 0x03C9, 0x03CB};
    for(int i = 0; i < 8; i++) wr8(items[i], 0x01);
  }
}

// TG3000_ROUTINE($84:A553) demo_track_pick
// The demo race's track into $047B, from the random generator: in the two-player mode
// ($03DC & 3 == 2) its low three bits; otherwise the high word of (its value >> 1) times 94,
// by the DSP-4's multiply (0-46).
void demo_track_pick(void) {
  if((rd16(0x03DC) & 3) == 2) {
    wr16(0x047B, (uint16_t)(rng_next_long(NULL) & 7));
    return;
  }
  const uint16_t r = (uint16_t)(rng_next_long(NULL) >> 1);
  wr16(0x047B, (uint16_t)((uint32_t)dsp4_multiply((int16_t)r, 0x005E) >> 16));
}

// The 65816's 16-bit ADC in decimal mode, a digit at a time as the CPU does it (also for
// digits above 9, as in the unused $FFFF bonus entries); *carry in and out; *overflow =
// its V (taken before the last digit's adjustment, as the CPU does).
static uint16_t adc_decimal16(uint16_t a, uint16_t b, bool* carry, bool* overflow) {
  uint32_t r = (a & 0xF) + (b & 0xF) + (*carry ? 1u : 0u);
  if(r > 0x9) r = ((r + 0x6) & 0xF) + 0x10;
  r = (a & 0xF0) + (b & 0xF0) + r;
  if(r > 0x9F) r = ((r + 0x60) & 0xFF) + 0x100;
  r = (a & 0xF00) + (b & 0xF00) + r;
  if(r > 0x9FF) r = ((r + 0x600) & 0xFFF) + 0x1000;
  r = (uint32_t)(a & 0xF000) + (b & 0xF000) + r;
  *overflow = (a & 0x8000) == (b & 0x8000) && (b & 0x8000) != (r & 0x8000);
  if(r > 0x9FFF) r += 0x6000;
  *carry = r > 0xFFFF;
  return (uint16_t)r;
}

// One player's prize: decimal adds into the money at `money`; *v = the last add's V.
static bool prize_one(uint16_t place_at, uint16_t money, uint16_t bonus_at, bool carry, bool* v) {
  const uint16_t place = rd16(place_at);
  if(place & 0x8000) return carry;
  const uint32_t p = (uint16_t)(place << 2);
  bool c = false;
  wr16(money, adc_decimal16(rd16(money), bus_rd16(0x84A2B3 + p), &c, v));
  wr16(money + 2u, adc_decimal16(rd16(money + 2u), bus_rd16(0x84A2B5 + p), &c, v));
  for(uint32_t x = 0;; x += 4) {
    const uint16_t bits = rd16(bonus_at);
    wr16(bonus_at, (uint16_t)(bits >> 1));
    c = bits & 1;
    if(c) {
      c = false;
      wr16(money, adc_decimal16(rd16(money), bus_rd16(0x84A2DB + x), &c, v));
      wr16(money + 2u, adc_decimal16(rd16(money + 2u), bus_rd16(0x84A2DD + x), &c, v));
    }
    if(rd16(bonus_at) == 0) return c;
  }
}

// TG3000_ROUTINE($84:A388) prize_money_award
bool prize_money_award(bool carry, bool* overflow) {
  carry = prize_one(0x03A8, 0x038E, 0x03AB, carry, overflow);
  return prize_one(0x03D7, 0x03BD, 0x03DA, carry, overflow);
}

// TG3000_ROUTINE($8A:9CF8) slot_order_fill
uint16_t slot_order_fill(void) {
  for(uint32_t x = 0; x <= 0x26; x += 2) wr16(0x17FBC + x, 0);
  slot_kind_max();
  slot_end_default();
  uint16_t y = 0, slot;
  while(slot_take_best(&slot)) {
    wr16(0x0D00 + (uint32_t)y, (uint16_t)(slot >> 1));
    y = (uint16_t)(y + 2);
  }
  return y;
}

// TG3000_ROUTINE($8A:9AF1) player_names_put
void player_names_put(void) {
  const uint16_t v = (uint16_t)(rd16(0x03DC) & 0x000F);
  if(v == 0) {
    text_line_put(0x037E, 0x81);
    return;
  }
  if(v == 2) {
    text_line_put(0x03E4, 0x81);
    text_line_put(0x03F1, 0x81);
    text_line_put(0x03FE, 0x81);
    text_line_put(0x040B, 0x81);
    return;
  }
  if(v != 1) return;
  const uint16_t who = rd16(0x03DC);
  if((who & 0x0030) == 0x0010) {
    text_line_put(0x037E, 0x81);
    text_line_put(0x9B7D, 0x8A);  // "PLAYER2"
    return;
  }
  if(who & 0x0010) text_line_put(0x037E, 0x81);
  if(who & 0x0020) text_line_put(0x03AD, 0x81);
}


// A player's shake: shake_step's code for player 1 ($0231, $1F18, the item $0397, $1F1C/$1F20) and
// shake_step2's for mode 1's second player ($02E4, $1F1A, $03C6, $1F1E/$1F22; two-race-6: it runs
// in a two-player race; the bytes the listing left as incbin are the first copy's, with its
// addresses).
typedef struct { uint16_t on, state, item, dx, dy; } Shake;
static void shake_step_for(const Shake* sh) {
  if(rd16(sh->on) == 0) {
    wr16(sh->state, 0x8000);
    return;
  }
  const uint16_t s = rd16(sh->state);
  if(s & 0x8000) {
    wr16(sh->state, rd8(sh->item) >= 4 ? 0x0030 : 0x0000);
    return;
  }
  if(s < 0x0098) {
    wr16(sh->dx, 0xFFFD);
    wr16(sh->dy, 0x0002);
    const uint16_t before = (uint16_t)(s & 0xFFF8);
    const uint16_t now = (uint16_t)((rd16(0x1E9E) << 1) + s);
    wr16(sh->state, now);
    const uint16_t step = (uint16_t)(now & 0xFFF8);
    if(step >= 0x0098) wr16(sh->state, 0x00B0);
    else if(step >= 0x0030 && before < 0x0030) wr16(sh->state, 0x0098);
    return;
  }
  bool c;
  uint16_t k;
  do {
    wr16(sh->dx, (uint16_t)((uint32_t)dsp4_multiply((int16_t)(rng_next_long(&c) >> 1), -10) >> 16));
    wr16(sh->dy, (uint16_t)((uint32_t)dsp4_multiply((int16_t)(rng_next_long(&c) >> 1), 10) >> 16));
    k = (uint16_t)(rng_next_long(&c) & 0x0006);
  } while(k == 0x0006);
  wr16(sh->state, rom16((rd16(sh->state) >= 0x00B0 ? 0x82913F : 0x829139) + k));
}

// TG3000_ROUTINE($82:8F8F) shake_step
void shake_step(void) {
  static const Shake k = {0x0231, 0x1F18, 0x0397, 0x1F1C, 0x1F20};
  shake_step_for(&k);
}

// map-fw-16, two-race-6: shake_step's copy for mode 1's second player
// TG3000_ROUTINE($82:9064) shake_step2
void shake_step2(void) {
  static const Shake k = {0x02E4, 0x1F1A, 0x03C6, 0x1F1E, 0x1F22};
  shake_step_for(&k);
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

// map-fw-22: track_objects_stream for mode 1's second player: $46C8, D+$A4, $02D9, the high kinds'
// slots in $4A38, the VRAM slot + $1000. two-race-34: its early return, kind 0 (a lane-only entry)
// and a low kind's empty entry, data in the listing, are track_objects_stream's in its bytes (the
// same code on these addresses): as there.
// TG3000_ROUTINE($82:B026) mode1_track_objects_stream2
void mode1_track_objects_stream2(void) {
  wr16(0x46C8, 0x0140);
  uint16_t x = rd16(DP + 0xA4);
  if(rd16(0x02D9) < rd16(0x5B91 + (uint32_t)x)) return;  // (no movie)
  for(;;) {
    const uint16_t kind = rd16(0x5B94 + (uint32_t)x), slot = rd8(0x5B93 + (uint32_t)x);
    const bool high = (kind & 0xFF00) != 0;
    const uint16_t t = kind ? bus_rd16((high ? 0x86AC36 : 0x86AE36) + (uint32_t)(uint16_t)(kind << 1)) : 0;
    if(kind == 0) {  // a lane-only entry (no movie)
      wr16(0x46C8, (uint16_t)(slot << 1));
    } else if(!t) {
      x = (uint16_t)(kind << 1);  // the quirk, as in track_objects_stream (a low kind's: no movie)
    } else {
      wr16(DP + 0x14, bus_rd16((high ? 0x860022 : 0x86001E) + (uint32_t)t));
      wr16(DP + 0x16, bus_rd16((high ? 0x860024 : 0x860020) + (uint32_t)t));
      const uint16_t base = bus_rd16(0x860000 + (uint32_t)t);
      wr16(DP + 0x14, (uint16_t)(rd16(0x6591 + (uint32_t)base) + rd16(DP + 0x14)));
      wr16(DP + 0x18, (uint16_t)((slot << 5) + 0x1000));
      wr16(DP + 0x1A, (uint16_t)(slot << 1));
      wr16((high ? 0x4A38 : 0x46C8) + (uint32_t)(uint16_t)((kind & 0x00FF) << 1), rd16(DP + 0x1A));
      const uint16_t src = rd16(DP + 0x14);
      wr16(DP + 0x14, 0x007F);
      upload_vram_now(rd16(DP + 0x18), 0x7F, src, rd16(DP + 0x16));
    }
    x = (uint16_t)(x + 5);
    wr16(DP + 0xA4, x);
    if(rd16(0x02D9) < rd16(0x5B91 + (uint32_t)x)) return;
  }
}

// TG3000_ROUTINE($8A:9AA5) results_text_build
void results_text_build(void) {
  wr16(DP + 0x54, 0);
  variant_lines();
  player_names_put();
  text_lines_copy();
}

// TG3000_ROUTINE($8A:9CB0) player_in_top5
bool player_in_top5(void) {
  slot_order_fill();
  const uint16_t dc = rd16(0x03DC);
  const bool two = (dc & 0x000F) && (dc & 0x0030) != 0x0010;
  bool found = false;
  for(uint32_t x = 0; x < 0x0A && !found; x += 2) {
    const uint16_t slot = rd16(0x0D00 + x);
    found = slot == 0 || (two && slot == 1);
  }
  clear_041c();
  return !found;
}

// TG3000_ROUTINE($80:F6FD) title_scroll_start
void title_scroll_start(void) {
  wr16(0x0198, 0);
  wr16(0x0196, 0xFF80);
  wr16(DP + 0x3E, (uint16_t)(rd16(DP + 0x3E) + 1));
}

// TG3000_ROUTINE($80:8199) save_data_seal
void save_data_seal(void) {
  uint16_t sum = 0;
  for(uint32_t x = 0x78; x != 0; x--) sum = (uint16_t)(sum + rd8(0x0367 + x));
  wr16(0x0114, sum);
  wr16(0x0366, (uint16_t)(sum ^ 0x7645));
  for(uint32_t i = 0; i < 0x7A; i++) wr8(0xFA3B + i, rd8(0x0366 + i));
}

// TG3000_ROUTINE($8A:C355) money_skip_bonus
void money_skip_bonus(bool* overflow) {
  if(!(rd16(0x03DC) & 0x1000)) return;
  bool c = false;
  const uint16_t lo = adc_decimal16(rd16(0x038E), 0x5000, &c, overflow);
  wr16(0x038E, lo);
  wr16(0x03BD, lo);
  const uint16_t hi = adc_decimal16(rd16(0x0390), 0x0007, &c, overflow);
  wr16(0x0390, hi);
  wr16(0x03BF, hi);
}

// TG3000_ROUTINE($8A:C2DD) track_snap
uint16_t track_snap(bool* overflow) {
  uint32_t list;
  switch(rd16(0x03DC) & 0x0300) {
    case 0x0100: list = 0x8ACADE; break;
    case 0x0200: list = 0x8ACB01; break;
    default:     list = 0x8ACAC4; break;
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

// TG3000_ROUTINE($81:F48B) effect_request_p1
bool effect_request_p1(uint16_t a, uint16_t x, uint16_t y) { return sound_request_cooldown(0x0200, a, x, y); }

// TG3000_ROUTINE($8A:8600) anim_tiles_put
void anim_tiles_put(uint16_t x) {
  static const uint16_t rows[3] = {0x0496, 0x0516, 0x0596};
  for(uint32_t r = 0; r < 3; r++)
    for(uint32_t k = 0; k < 5; k++)
      video_write_vram_word((uint16_t)(rows[r] + k), rd16(0x8000 + (uint32_t)(uint16_t)(x + 2 * (5 * r + k))));
}

// TG3000_ROUTINE($8A:85AF) tile_anim_step
void tile_anim_step(void) {
  const uint16_t mode = rd16(DP + 0x42);
  if(mode == 0) return;
  if(mode == 1) {
    const uint16_t f = (uint16_t)((rd16(DP + 0x40) + 1) & 0x0007);
    wr16(DP + 0x40, f);
    if(f == 1) anim_tiles_put(0x005A);
    else if(f == 3) anim_tiles_put(0x0078);
    else if(f == 5) anim_tiles_put(0x003C);
    return;
  }
  const uint16_t f = (uint16_t)((rd16(DP + 0x40) + 1) & 0x000F);
  wr16(DP + 0x40, f);
  anim_tiles_put((f & 0x0002) ? 0x0000 : 0x001E);
}

// The row's track object, by its kind (the handler table at $81:7FFE + 2 * kind).
static void track_row_object(uint16_t kind) {
  if(bus_rd16(0x817FFE + (uint32_t)(uint16_t)(kind << 1)) == 0xE7DA) track_entry_bounds();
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
    const uint16_t y = bus_rd16(0x840004 + (uint32_t)rd16(DP + 0x2A)) == 0xF8F3 ? 2 : 0;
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

// One player's palette row: 8 words from $7F:(*from) at `to` + 4, and 7 from $85:A1EC +
// *pick at `to`, `to` + 2 and `to` + $14-$1C; both sources move on by $10.
static void palette_row(uint16_t* from, uint16_t* pick, uint32_t to) {
  for(uint32_t k = 0; k < 16; k += 2) wr16(to + 4 + k, rd16(0x10000 + (uint32_t)(uint16_t)(*from + k)));
  *from = (uint16_t)(*from + 0x10);
  static const uint8_t at[7] = {0x00, 0x02, 0x14, 0x16, 0x18, 0x1A, 0x1C};
  for(uint32_t k = 0; k < 7; k++) wr16(to + at[k], bus_rd16(0x85A1EC + (uint32_t)(uint16_t)(*pick + 2 * k)));
  *pick = (uint16_t)(*pick + 0x10);
}

// TG3000_ROUTINE($82:A672) track_palettes_load
void track_palettes_load(uint16_t dp) {
  uint16_t end;
  decompress(dp, 0x88, 0x929A, 0x7F, 0x0000, &end);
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

// A component less the fade, 0 if it would go below.
static uint16_t fade_part(uint32_t at, uint16_t s) {
  const uint16_t v = bus_rd16(at);
  return v >= s ? (uint16_t)(v - s) : 0;
}

static uint16_t swap_bytes(uint16_t v) { return (uint16_t)(v << 8 | v >> 8); }

// TG3000_ROUTINE($80:FAEE) palette_fade_60
void palette_fade_60(uint16_t level) {
  const uint16_t s = (uint16_t)(bus_rd16(0x81D9AC + (uint16_t)(level << 1)) & 0x001F);
  wr16(DP + 0x14, s);
  for(uint32_t x = 0; x < 0x20; x += 2) {
    wr16(DP + 0x16, fade_part(0x81DB4C + x, s));
    wr16(DP + 0x16, (uint16_t)((swap_bytes(fade_part(0x81DB6C + x, s)) >> 3) | rd16(DP + 0x16)));
    wr16(0x0500 + x, (uint16_t)((uint16_t)(swap_bytes(fade_part(0x81DB8C + x, s)) << 2) | rd16(DP + 0x16)));
  }
  video_upload_cgram(0x60, 0x810500, 0x0020);
}

// TG3000_ROUTINE($8A:9C69) hdma_coldata_setup
void hdma_coldata_setup(void) {
  hdma_table_0d00_init();
  dma_hdma_setup(2, 0x00, 0x32, 0x810D00);
}

// TG3000_ROUTINE($8A:8787) hdma_title_setup
void hdma_title_setup(void) {
  dma_hdma_setup(1, 0x00, 0x05, 0x8A88DE);
  dma_hdma_setup(2, 0x00, 0x2C, 0x8A88E7);
  dma_hdma_setup(4, 0x00, 0x0B, 0x8A88F0);
  dma_hdma_setup(3, 0x00, 0x07, 0x8A88F9);
  for(uint32_t i = 0; i < 13; i++) wr8(0x0D00 + i, bus_rd8(0x8A8902 + i));  // MVN
  dma_hdma_setup(5, 0x02, 0x0E, 0x810D00);
  dma_hdma_set_indirect_bank(5, 0x81);
  for(uint32_t i = 0; i < 13; i++) wr8(0x0D20 + i, bus_rd8(0x8A890F + i));  // MVN
  dma_hdma_setup(7, 0x02, 0x0D, 0xA10D20);
  dma_hdma_set_indirect_bank(7, 0xA1);
}

// TG3000_ROUTINE($8A:8DBF) palette_load_70
void palette_load_70(uint16_t pick) {
  const uint16_t p = bus_rd16(0x8384B1 + (uint32_t)pick);
  video_set_color(0, (uint16_t)(bus_rd8(0x7F0000 + (uint32_t)p) | bus_rd8(0x7F0001 + (uint32_t)p) << 8));
  wr16(DP + 0x72, bus_rd16(0x7F0000 + (uint32_t)p));
  upload_cgram_now(0x70, 0x7F, p, 0x0020);
}

// TG3000_ROUTINE($8A:C1C6) text_screen_init
void text_screen_init(uint16_t str) {
  wr16(0x0D7C, (uint16_t)(rd16(0x0D7C) + 1));
  wr16(DP + 0x3E, 0x0000);
  wr16(DP + 0x40, 0x001F);
  wr16(DP + 0x68, 0);
  wr16(DP + 0x86, 0x0001);
  wr16(DP + 0x3C, 0x0003);
  for(uint16_t i = 0; i <= 0x60; i++) video_write_vram_word((uint16_t)(0x1000 + i), bus_rd16(0x8AC8E4 + 2u * i));
  for(uint32_t i = 0; i < 0x1C; i++) wr16(0x10184 + 2 * i, 0x0502);
  text_print_centered(0x8A0000 | str);
  for(uint32_t i = 0; i < 0x80; i++) wr16(0x10080 + 2 * i, (uint16_t)(rd16(0x10080 + 2 * i) & 0xE3FF));
}

// TG3000_ROUTINE($8A:A06D) hdma_window_setup
void hdma_window_setup(void) {
  hdma_window_tables_init();
  dma_hdma_setup(7, 0x02, 0x0F, 0x810D00);
  dma_hdma_setup(1, 0x00, 0x32, 0x810D20);
}

// TG3000_ROUTINE($8A:BACB) text_tiles_put_0
void text_tiles_put_0(void) {
  for(uint16_t i = 0; i <= 0x60; i++) video_write_vram_word(i, bus_rd16(0x8AC8E4 + 2u * i));
}

// TG3000_ROUTINE($8A:C24B) text_palettes_load
void text_palettes_load(void) {
  for(uint8_t i = 0; i < 0x30; i++) video_set_color((uint8_t)(0x20 + i), 0);
  upload_cgram_now(0x80, 0x8A, 0xC964, 0x0020);
  upload_cgram_now(0x60, 0x8A, 0xC984, 0x0040);
}

// A 32-bit word at `at` (low word first).
static uint32_t rd32w(uint32_t at) { return rd16(at) | (uint32_t)rd16(at + 2) << 16; }

// An object's car slot: by the $81:FE16 table in modes where $03DC & 3 is set (never run),
// else slot 0 for object 0 and none ($FFFF) for the others.
static uint16_t contact_slot(uint16_t obj) {
  if(rd16(0x03DC) & 0x0003) return bus_rd16(0x81FE16 + (uint32_t)(uint16_t)((obj / 0x35) << 1));
  return obj ? 0xFFFF : 0x0000;
}

// The original's division: the speed at `from` (+$14, 32 bits) times 2 over the slot's
// $022B, 40 shift-and-subtract steps through D+$20/$22 and A; the result goes to the
// slot's $0216/$0218.
static void contact_speed(uint16_t from, uint16_t slot) {
  wr16(DP + 0x24, rd16(0x022B + (uint32_t)slot));
  const uint16_t lo = rd16(0xFAC9 + (uint32_t)from), hi = rd16(0xFACB + (uint32_t)from);
  uint16_t q0 = (uint16_t)(lo << 1), q1 = (uint16_t)(hi << 1 | lo >> 15), a = (uint16_t)(hi >> 15);
  const uint16_t d = rd16(DP + 0x24);
  for(int i = 0; i < 0x28; i++) {
    bool c = a >= d;
    if(c) a = (uint16_t)(a - d);
    const bool c0 = (q0 & 0x8000) != 0;
    q0 = (uint16_t)(q0 << 1 | c);
    const bool c1 = (q1 & 0x8000) != 0;
    q1 = (uint16_t)(q1 << 1 | c0);
    a = (uint16_t)(a << 1 | c1);
  }
  wr16(DP + 0x20, q0);
  wr16(DP + 0x22, q1);
  wr16(0x0216 + (uint32_t)slot, q0);
  wr16(0x0218 + (uint32_t)slot, q1);
}

// TG3000_ROUTINE($81:F252) car_pair_contact
bool car_pair_contact(uint16_t x, uint16_t y) {
  if((rd16(0xFADE + (uint32_t)y) | rd16(0xFADE + (uint32_t)x)) & 0x0088) return false;
  const uint16_t d = (uint16_t)(rd16(0xFABF + (uint32_t)y) - rd16(0xFABF + (uint32_t)x));
  if(!(d & 0x8000) ? !((uint16_t)(d - 0x0018) & 0x8000) : ((uint16_t)(d - 0xFFE8) & 0x8000)) return false;
  const uint16_t e = (uint16_t)(rd16(0xFABB + (uint32_t)y) - rd16(0xFABB + (uint32_t)x));
  if(!(e & 0x8000) ? !((uint16_t)(e - 0x0040) & 0x8000) : ((uint16_t)(e - 0xFFC0) & 0x8000)) return false;
  wr16(DP + 0x14, x);
  wr16(DP + 0x16, y);
  wr16(DP + 0x18, contact_slot(x));
  wr16(DP + 0x1A, contact_slot(y));
  const uint32_t gap = rd32w(0xFAC1 + (uint32_t)y) - rd32w(0xFAC1 + (uint32_t)x);
  wr16(DP + 0x1C, (uint16_t)gap);
  wr16(DP + 0x1E, (uint16_t)(gap >> 16));
  const uint16_t sx = rd16(DP + 0x18), sy = rd16(DP + 0x1A);
  if((gap - 0x60) & 0x80000000u) {  // y less than $60 ahead: x pushed beside it
    const bool below = ((uint16_t)(rd16(0xFAD5 + (uint32_t)y) - rd16(0xFAD5 + (uint32_t)x)) & 0x8000) != 0;
    const uint16_t side = (uint16_t)(rd16(0xFABB + (uint32_t)y) + (below ? 0x0040 : (uint16_t)-0x0040));
    wr16(0xFABB + (uint32_t)x, side);
    if(!(sx & 0x8000) && !(rd16(0x0244 + (uint32_t)sx) & 0x0004))
      wr16(0x0206 + (uint32_t)sx, (uint16_t)(side + rd16(0x029C + (uint32_t)sx)));
    return false;  // the original leaves this way with the carry clear, as a miss
  }
  if(!(sy & 0x8000)) contact_speed(x, sy);
  if(!(sx & 0x8000)) {
    if(!(rd16(0x0244 + (uint32_t)sx) & 0x0004)) wr16(0x027C + (uint32_t)sx, (uint16_t)(rd16(0x027C + (uint32_t)sx) & 0xFFFB));
    contact_speed(y, sx);
  }
  const uint16_t vx_lo = rd16(0xFAC9 + (uint32_t)x), vx_hi = rd16(0xFACB + (uint32_t)x);
  wr16(0xFAC9 + (uint32_t)x, rd16(0xFAC9 + (uint32_t)y));
  wr16(0xFAC9 + (uint32_t)y, vx_lo);
  wr16(0xFACB + (uint32_t)x, rd16(0xFACB + (uint32_t)y));
  wr16(0xFACB + (uint32_t)y, vx_hi);
  const uint32_t was = rd32w(0xFAB5 + (uint32_t)x);
  uint32_t now = rd32w(0xFAB5 + (uint32_t)y) - 0x60;
  if((now - rd32w(0xFAC1 + (uint32_t)x)) & 0x80000000u) now = rd32w(0xFAC1 + (uint32_t)x);  // never run
  wr16(0xFAB5 + (uint32_t)x, (uint16_t)now);
  wr16(0xFAB7 + (uint32_t)x, (uint16_t)(now >> 16));
  const uint32_t drop = was - now;
  wr16(DP + 0x1C, (uint16_t)drop);
  wr16(DP + 0x1E, (uint16_t)(drop >> 16));
  if(!(sx & 0x8000) && !(rd16(0x0244 + (uint32_t)sx) & 0x0001)) {
    const uint32_t v = rd32w(0x0225 + (uint32_t)sx) - drop;
    wr16(0x0225 + (uint32_t)sx, (uint16_t)v);
    wr16(0x0227 + (uint32_t)sx, (uint16_t)(v >> 16));
  }
  uint16_t m = 0x0004;
  if(!(sx & 0x8000)) m &= rd16(0x0244 + (uint32_t)sx);
  if(!(sy & 0x8000)) m &= rd16(0x0244 + (uint32_t)sy);
  if(!(m & 0x0004)) effect_request_p1(0xFF24, 0x8000, y);
  return true;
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

// A queue word at $7F:`at`.
static uint16_t q7f(uint16_t at) { return rd16(0x10000 + (uint32_t)at); }

// One 2-tile sprite (16 pixels tall) at D+$CA: tiles `top` and `bottom`, both | D+$16.
static void ticker_sprite(uint16_t dp, uint16_t top, uint16_t bottom) {
  const uint32_t o = rd16(dp + 0x74);
  wr16(0x0902 + o, (uint16_t)(top | rd16(dp + 0x16)));
  wr16(0x0906 + o, (uint16_t)(bottom | rd16(dp + 0x16)));
  wr16(0x0900 + o, rd16(dp + 0xCA));
  wr16(0x0904 + o, (uint16_t)(rd16(dp + 0xCA) + 0x0800));
  wr16(0x0B01 + o, 0);
  wr16(0x0B05 + o, 0);
  wr16(dp + 0x74, (uint16_t)(o + 8));
}

// The end: the marker while D+$E1 is $1E or more, and its countdown.
static void ticker_end(uint16_t dp) {
  if(rd16(dp + 0xE1) & 0x8000) return;
  if(q7f((uint16_t)(rd16(dp + 0x5E) + 0x1A)) != 0xFFFF) wr16(dp + 0xE1, 0x003B);
  uint16_t e = rd16(dp + 0xE1);
  if(e >= 0x001E) {
    uint16_t a = (uint16_t)(e - 0x0020);
    if(a & 0x8000) a = 0;
    wr16(dp + 0x16, (uint16_t)((((a >> 1) & 0x000E) << 8) + 0x3200));
    const uint32_t o = rd16(dp + 0x74);
    wr16(0x0902 + o, (uint16_t)(rd16(dp + 0x16) + bus_rd16(0x81CDA1)));
    wr16(0x0906 + o, (uint16_t)(bus_rd16(0x81CDA3) + rd16(dp + 0x16)));
    wr16(0x0900 + o, rd16(dp + 0xCA));
    wr16(0x0904 + o, (uint16_t)(rd16(dp + 0xCA) + 0x0800));
    wr16(0x0B01 + o, 0);
    wr16(0x0B05 + o, 0);
    wr16(dp + 0x74, (uint16_t)(o + 8));
  }
  e = (uint16_t)(rd16(dp + 0xE1) - 1);
  wr16(dp + 0xE1, (e & 0x8000) ? 0x003B : e);
}

// TG3000_ROUTINE($80:EBF7) ticker_draw
void ticker_draw(uint16_t dp, uint8_t bank, uint16_t x, uint16_t text) {
  const uint32_t b = (uint32_t)bank << 16;
  wr16(dp + 0xC8, x);
  wr16(dp + 0xCA, x);
  wr16(dp + 0xC6, (uint16_t)(rd16(dp + 0xC6) + rd16(dp + 0xE5)));
  wr16(dp + 0xD3, 0);
  uint16_t q = rd16(dp + 0x5E);
  for(int i = 0; i < 0x1B; i++, q = (uint16_t)(q + 2)) wr16(0x10000 + (uint32_t)q, q7f((uint16_t)(q + 2)));
  wr16(0x10000 + (uint32_t)q, 0xFFFF);
  // A quirk: after a step the loop goes on with A = the old D+$CC, not D+$C6, so it takes
  // one $100 step (more only while the counter is $100 or more)
  for(uint16_t a = rd16(dp + 0xC6); a >= 0x0100;) {
    wr16(dp + 0xC6, (uint16_t)(a - 0x0100));
    a = rd16(dp + 0xCC);
    wr16(0x10000 + (uint32_t)q, a);
    wr16(dp + 0xCC, (uint16_t)(a + 1));
  }
  wr16(dp + 0xDF, 0);
  uint16_t first = 0;
  for(uint16_t at = rd16(dp + 0x5E), n = 0x1C; n != 0; n--, at = (uint16_t)(at + 2))
    if(q7f(at) != 0xFFFF) {
      first = at;
      break;
    }
  wr16(dp + 0xCF, first);
  uint16_t y = text;
  if(rd16(dp + 0xDF) == rd16(dp + 0xCC)) {
    ticker_end(dp);
    return;
  }
  for(;;) {
    const uint16_t w = bus_rd16(b + y);
    if(!(w & 0x00FF)) {  // a control code
      y = (uint16_t)(y + 1);
      switch(w >> 8) {
        case 0:  // the end: the pointer stays on it
          y = (uint16_t)(y - 2);
          wr16(dp + 0xC6, 0);
          goto next;
        case 1: {
          const uint16_t nx = (uint16_t)(bus_rd16(b + (uint32_t)(uint16_t)(y + 1)) + rd16(dp + 0xC8));
          wr16(dp + 0xCA, nx);
          wr16(dp + 0xC8, nx);
          y = (uint16_t)(y + 3);
          continue;
        }
        case 2: {  // never run
          const uint16_t df1 = (uint16_t)(rd16(dp + 0xDF) + 1);
          if(df1 != rd16(dp + 0xCC)) {
            if((uint16_t)(df1 + 1) != rd16(dp + 0xCC)) {
              y = (uint16_t)(y + 3);
              continue;
            }
            wr16(dp + 0xCC, (uint16_t)(rd16(dp + 0xCC) - 1));
          }
          if(rd16(dp + 0xD1) == 0) wr16(dp + 0xD1, bus_rd16(b + (uint32_t)(uint16_t)(y + 1)));
          wr16(dp + 0xD1, (uint16_t)(rd16(dp + 0xD1) - 1));
          if(rd16(dp + 0xD1) != 0) {
            wr16(0x10000 + (uint32_t)(uint16_t)(rd16(dp + 0x5E) + 0x36), 0xFFFF);
            ticker_end(dp);
            return;
          }
          wr16(dp + 0xCC, (uint16_t)(rd16(dp + 0xCC) + 1));
          y = (uint16_t)(y + 3);
          continue;
        }
        case 3:  // never run
          wr16(dp + 0xE1, (uint16_t)(rd16(dp + 0xE1) | 0x8000));
          y = (uint16_t)(y + 1);
          continue;
        case 4:
          wr16(dp + 0xD3, bus_rd16(b + (uint32_t)(uint16_t)(y + 1)));
          y = (uint16_t)(y + 3);
          continue;
        default:  // 5
          wr16(dp + 0xD3, 0);
          y = (uint16_t)(y + 1);
          continue;
      }
    }
    if(rd16(dp + 0xD3) != 0 && (uint16_t)(rd16(dp + 0xDF) + 1) < q7f(rd16(dp + 0xCF))) {
      const uint16_t d3 = rd16(dp + 0xD3);
      const uint16_t tile = bus_rd16(0x81D2E3 + (uint32_t)d3);
      wr16(dp + 0xD3, (uint16_t)(d3 + 2));
      const uint32_t o = rd16(dp + 0x74);
      wr16(0x0902 + o, tile);
      wr16(0x0900 + o, rd16(dp + 0xCA));
      wr16(dp + 0xCA, (uint16_t)(rd16(dp + 0xCA) + 0x0010));
      wr16(0x0B01 + o, 0x0100);
      wr16(dp + 0x74, (uint16_t)(o + 4));
      wr16(dp + 0xDF, (uint16_t)(rd16(dp + 0xDF) + 2));
      y = (uint16_t)(y + 2);
      continue;
    }
    wr16(dp + 0x16, 0x3200);
    uint16_t at = rd16(dp + 0xCF);
    if(rd16(dp + 0xDF) == q7f(at)) {
      wr16(dp + 0x16, (uint16_t)(((((uint16_t)(at - rd16(dp + 0x5E)) >> 2) & 0x000E) << 8) + 0x3200));
      do at = (uint16_t)(at + 2); while(q7f(at) == 0xFFFF);
      wr16(dp + 0xCF, at);
    }
    const uint16_t c = w & 0x00FF;
    uint16_t t;
    if(c >= 0x30 && c < 0x3A) t = (uint16_t)(c - 0x16);
    else if(c >= 0x41 && c < 0x5B) t = (uint16_t)(c - 0x41);
    else if(c == 0x20) goto space;
    else {  // never run: a mark from the table at $80:EDE7 ($24-$32), or $33
      t = 0x24;
      while(t != 0x33 && bus_rd8(0x80EDC3 + (uint32_t)t) != c) t++;
    }
    wr16(dp + 0x14, (uint16_t)(t << 2));
    ticker_sprite(dp, bus_rd16(0x81CCD9 + (uint32_t)(uint16_t)(t << 2)), bus_rd16(0x81CCDB + (uint32_t)(uint16_t)(t << 2)));
  space:
    wr16(dp + 0xCA, (uint16_t)(rd16(dp + 0xCA) + 8));
  next:
    y = (uint16_t)(y + 1);
    wr16(dp + 0xDF, (uint16_t)(rd16(dp + 0xDF) + 1));
    if(rd16(dp + 0xDF) == rd16(dp + 0xCC)) break;
  }
  ticker_end(dp);
}

// TG3000_ROUTINE($8A:C15D) text_buffer_screen
void text_buffer_screen(void) {
  for(uint16_t x = 0;; x++) {
    const uint8_t c = rd8(0x17D00 + (uint32_t)x);
    if(c == 0) break;
    if(c != 0x80) {
      text_put_tile_char(c);
      continue;
    }
    wr16(DP + 0x3C, (uint16_t)(rd16(DP + 0x3C) + 1));
    wr16(DP + 0x3A, 0x0002);
    if(!((uint16_t)(rd16(DP + 0x3C) - 0x000C) & 0x8000)) {
      wr16(DP + 0x90, 0);
      if(rd16(DP + 0x3C) == 0x000C) wr16(DP + 0x3C, 0x000D);
    }
  }
  text_screen_init((rd16(0x1B37) & 0x8000) ? 0xC238 : 0xC224);  // the first: never run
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
  uint16_t y = bus_rd16(0x81C3D0 + (uint32_t)(uint16_t)(bus_rd8(0x84A240 + (uint32_t)rd16(0x0444)) << 1));
  wr16(dp + 0x7C, 0x8000);
  wr16(dp + 0x7E, 0x2002);
  wr16(dp + 0x7A, 0x000F);
  wr16(dp + 0x80, 0x000A);
  wr16(dp + 0x82, 0);
  wr16(dp + 0x86, 0);
  wr16(dp + 0x88, 0x0001);
  for(;; y = (uint16_t)(y + 0x0E)) {
    const uint32_t rec = 0x810000 | y;
    const uint16_t kind = bus_rd16(rec + 0xC3E8);
    if(kind == 0) break;
    const uint16_t column = bus_rd16(rec + 0xC3EA);
    uint16_t x = rd16(dp + 0x86);
    wr16(0x0882 + (uint32_t)x, (uint16_t)(kind & 0x7FFF));
    wr16(0x0884 + (uint32_t)x, (uint16_t)((uint16_t)(column << 3) + bus_rd16(0x81CAE2 + (uint32_t)(kind & 0x7FFF))));
    wr16(dp + 0x86, (uint16_t)(x + 4));
    if(kind & 0x8000) {
      if(!(rd16(dp + 0x88) & rd16(0x036A))) {
        x = rd16(dp + 0x82);
        wr16(0x0802 + (uint32_t)x, (uint16_t)(kind & 0x7FFF));
        wr16(0x0804 + (uint32_t)x, (uint16_t)((uint16_t)(column << 3) + bus_rd16(0x81CAE2 + (uint32_t)(kind & 0x7FFF))));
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
      for(uint16_t i = 0; i < 0x10; i++) wr8((uint16_t)(0x0680 + i), bus_rd8(0x86DAC9 + i));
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
    wr16(0x0704 + (uint32_t)x, bus_rd16(0x81C2DA + (uint32_t)(uint16_t)(((rd16(dp + 0x7A) & 1) | kind) << 1)));
    wr16(0x0706 + (uint32_t)x, (uint16_t)(column << 3));
    wr16(0x0708 + (uint32_t)x, (uint16_t)((rd16(dp + 0x7A) << 8) & 0xFE00));
    wr16(0x070A + (uint32_t)x, 0);
    wr16(dp + 0x80, (uint16_t)(x + 0x0A));
    wr16(dp + 0x7A, (uint16_t)(rd16(dp + 0x7A) - 1));
  }
  wr16(0x0800, rd16(dp + 0x82));
  wr16(0x0880, rd16(dp + 0x86));
}

// TG3000_ROUTINE($81:F21E) car_contacts_chain
bool car_contacts_chain(uint16_t x, uint16_t y) {
  if((uint16_t)(rd16(0xFAB5 + (uint32_t)y) - rd16(0xFAB5 + (uint32_t)x)) >= 0x0060) return true;  // BCS to the RTS
  wr16(DP + 0x3C, (uint16_t)(rd16(DP + 0x3C) + 1));
  const uint16_t count = rd16(DP + 0x3C);
  bool hit = false;
  for(;;) {
    if(car_pair_contact(x, y)) {
      hit = true;
      break;
    }
    y = rd16(0xFACD + (uint32_t)y);
    if((uint16_t)(rd16(0xFAB5 + (uint32_t)y) - rd16(0xFAB5 + (uint32_t)x)) >= 0x0060) break;
    wr16(DP + 0x3C, (uint16_t)(rd16(DP + 0x3C) - 1));
    if(rd16(DP + 0x3C) == 0) break;
  }
  wr16(DP + 0x3C, count);
  return hit;
}

// The high byte of a word, sign-extended.
static uint16_t high_signed(uint16_t v) { return (uint16_t)(int16_t)(int8_t)(v >> 8); }

// TG3000_ROUTINE($80:E925) ticker_scene_step
bool ticker_scene_step(uint16_t dp) {
  uint16_t a = rd16(dp + 0x82);
  if(a & 0x8000) {  // never run
    a = (uint16_t)(a + 0x0012);
    if(!(a & 0x8000)) a = 0;
  } else {
    a = (uint16_t)(a - 0x0012);
    if(a & 0x8000) a = 0;
  }
  wr16(dp + 0x82, a);
  const uint16_t v80 = rd16(dp + 0x80);
  const uint32_t lo = (uint32_t)rd16(dp + 0x7B) + v80;
  wr16(dp + 0x7B, (uint16_t)lo);
  wr8(dp + 0x7D, (uint8_t)(((v80 & 0x8000) ? 0xFF : 0x00) + rd8(dp + 0x7D) + (lo >> 16)));
  wr16(dp + 0x7E, (uint16_t)(rd16(dp + 0x82) + rd16(dp + 0x7E)));
  wr16(0x0026, (uint16_t)(rd16(0x0026) | 0x0002));
  const uint16_t x = (uint16_t)(rd16(dp + 0x84) & 0x03FE);
  uint16_t c = rd16(dp + 0x7C);
  for(int i = 0; i < 3; i++) c = (uint16_t)((c >> 1) | (c & 0x8000));
  wr16(dp + 0x2E, (uint16_t)(c + 0x0088));
  wr16(dp + 0x2E, (uint16_t)(high_signed(rd16(dp + 0x22)) + rd16(dp + 0x2E)));
  uint16_t row = rd16(dp + 0x7E);
  row = (uint16_t)(row << 8 | row >> 8);
  row = (uint16_t)(((row << 1) | (row >> 15)) & 0x01FF);
  if(row & 0x0100) row |= 0xFE00;  // never run
  wr16(dp + 0x30, (uint16_t)(row - 0x002E - rd16(dp + 0xE8)));
  wr16(dp + 0x30, (uint16_t)(high_signed(rd16(dp + 0x24)) + rd16(dp + 0x30)));
  wr16(dp + 0x32, bus_rd16(0x81CEA9 + (uint32_t)x));
  wr16(dp + 0x38, bus_rd16(0x81CEA9 + (uint32_t)x));
  wr16(dp + 0x34, bus_rd16(0x81CDA9 + (uint32_t)x));
  wr16(dp + 0x36, (uint16_t)-rd16(dp + 0x34));
  wr16(dp + 0x3A, rd16(dp + 0x2C));
  wr16(dp + 0x3C, 0x001C);
  const uint16_t at = (uint16_t)(0x0A10 + rd16(dp + 0xE7));
  if(!(rd16(dp + 0x46) & 0x8000)) {
    ticker_draw(dp, 0x7F, at, (uint16_t)(0x2000 + rd16(dp + 0x5E)));
  } else {
    if(!(rd16(dp + 0x46) & 0x0001)) {
      if(rd16(dp + 0x48) == 0) {
        wr16(dp + 0x98, 0);
        wr16(dp + 0x96, 0xFF80);
      } else {
        bool out;
        do {
          wr16(dp + 0x4A, (uint16_t)(rd16(dp + 0x4A) + 2));
          out = (rd16(dp + 0x48) & 1) != 0;
          wr16(dp + 0x48, (uint16_t)(rd16(dp + 0x48) >> 1));
        } while(!out);
        wr16(dp + 0x46, (uint16_t)(rd16(dp + 0x46) + 1));
        queue_7f_init(dp);
        wr16(dp + 0x4C, 0x00A0);
      }
    }
    ticker_draw(dp, 0x81, at, bus_rd16(0x81D5CF + (uint32_t)rd16(dp + 0x4A)));
    wr16(dp + 0x4C, (uint16_t)(rd16(dp + 0x4C) - 1));
    if(rd16(dp + 0x4C) == 0) wr16(dp + 0x46, (uint16_t)(rd16(dp + 0x46) + 1));
  }
  if(rd16(0x03A8 + (uint32_t)rd16(dp + 0x94)) == 0) spark_step(dp);
  ticker_sprite_draw(dp);
  oam_finish_near(dp);
  wr16(dp + 0x86, (uint16_t)(rd16(dp + 0x86) + 1));
  const uint16_t s = rd16(dp + 0x46);
  // the carry the original returns: its CMP #$FFFF with D+$46 negative, else oam_finish's
  const bool carry = (s & 0x8000) ? s == 0xFFFF : rd16(dp + 0x6C) >= 0x0900;
  if(!(s & 0x8000)) {
    wr16(dp + 0x46, (uint16_t)(s - 1));
    if(rd16(dp + 0x46) != 0) return carry;
    if(rd16(dp + 0x48) != 0 && !(rd16(0x03A8 + (uint32_t)rd16(dp + 0x94)) & 0x8000)) {
      wr16(dp + 0x46, 0x8000);
      return carry;
    }
    wr16(dp + 0x46, (uint16_t)(rd16(dp + 0x46) + 1));
  } else if(s != 0xFFFF) {
    return carry;
  }
  wr16(dp + 0x98, 0);
  wr16(dp + 0x96, 0xFF80);
  return carry;
}

// The window settings of the title's picture ($80:F644): windows 1 and 2 at 255-0, BG1/BG2
// masked by window 1, the line tables cleared.
static void title_windows(void) {
  wr16(DP + 0x7E, 0xFFFF);
  video_set_window_bg12(0x0A);
  wr16(0x0D00, 0);
  wr16(0x0D40, 0);
  wr16(0x0E00, 0);
  wr16(0x0E40, 0);
  video_set_window_position(0, 0xFF);
  video_set_window_position(1, 0x00);
  video_set_window_position(2, 0xFF);
  video_set_window_position(3, 0x00);
  video_set_window_bg12(0x02);
  video_set_window_bg34(0x00);
  video_set_window_logic_bg(0x00);
  video_set_window_logic_obj(0x00);
}

static uint16_t title_frame_tail(void);

// TG3000_ROUTINE($80:F5DE) title_frame_step
uint16_t title_frame_step(void) {
  static const uint16_t from[4] = {0x9180, 0x9768, 0x9D50, 0xA338}, to[4] = {0x0000, 0x02F4, 0x05E8, 0x08DC};
  const uint16_t f = rd16(DP + 0x40);
  for(int i = 0; i < 4; i++)
    if(f == 0x013A + 2 * i) video_upload_vram(to[i], 0x7E0000 | from[i], 0x0614);
  title_windows();
  return title_frame_tail();
}

// $80:F670 on: the curve from frame $15C, the frame's picture, the next frame.
static uint16_t title_frame_tail(void) {
  if(rd16(DP + 0x40) >= 0x015C) {
    wr16(DP + 0x42, (uint16_t)(rd16(DP + 0x42) + 1));
    wr16(DP + 0x30, (uint16_t)((rd16(DP + 0x42) >> 1) + 0x0040));
    wr16(DP + 0x36, 0x0800);
    window_curve_build();
  }
  uint16_t end;
  const uint16_t src = rd16(0xA920 + (uint32_t)(rd16(DP + 0x40) & 0xFFFE));
  const uint16_t len = decompress_near(DP, 0x7E, src, 0x7F, 0x0000, &end);
  wr16(DP + 0x40, (uint16_t)(rd16(DP + 0x40) + 2));
  if(rd16(DP + 0x40) == 0x017C) wr16(DP + 0x3E, (uint16_t)(rd16(DP + 0x3E) + 1));
  return len;
}

// TG3000_ROUTINE($80:F6AD) title_fade_step
uint16_t title_fade_step(void) {
  const uint16_t n = (uint16_t)(rd16(DP + 0x42) + 1);
  if(n == 0x007F) wr16(DP + 0x3E, (uint16_t)(rd16(DP + 0x3E) + 1));
  wr16(DP + 0x42, n);
  uint16_t level;
  if(n < 0x0020) {
    level = (uint16_t)((n >> 1) + 0x0040);
  } else {
    const uint16_t t = n >= 0x003F ? (uint16_t)(n - 0x003F) : 0;
    level = (uint16_t)((t >> 1) + 0x0020);
    if(level >= 0x0040) level = 0x003F;
  }
  wr16(DP + 0x30, level);
  palette_fade_60(level);
  wr16(DP + 0x36, 0x0800);
  window_curve_build();
  if(rd16(DP + 0x42) != 0x003F) return 0;
  uint16_t end;
  return decompress_near(DP, 0x7E, 0xC730, 0x7F, 0x0000, &end);
}

// TG3000_ROUTINE($80:F5CD) title_frame_begin
uint16_t title_frame_begin(void) {
  wr16(DP + 0x40, 0);
  wr16(DP + 0x3E, (uint16_t)(rd16(DP + 0x3E) + 1));
  wr16(DP + 0x42, 0x0001);
  wr16(DP + 0x1E, 0x003C);
  return title_frame_tail();
}

// TG3000_ROUTINE($80:C35E) menu_bar_draw
void menu_bar_draw(uint16_t dp) {
  const uint16_t at = (uint16_t)(rd16(dp + 0x4A) & 0xFF00);
  for(uint16_t x = 0;; x = (uint16_t)(x + 2)) {
    const uint16_t key = bus_rd16(0x81BE0A + (uint32_t)x), d = (uint16_t)(at - key);
    if(d & 0x8000) {
      const uint8_t step = (uint8_t)(bus_rd8(0x81BE0B + (uint32_t)x) - bus_rd8(0x81BE09 + (uint32_t)x));
      const uint16_t q = step ? (uint16_t)((uint16_t)(key - at) / step) : 0xFFFF;  // the CPU divider
      const uint8_t m = (uint8_t)(bus_rd8(0x81BE12 + (uint32_t)x) - bus_rd8(0x81BE10 + (uint32_t)x));
      video_set_m7a((int16_t)q);
      video_set_m7b((int16_t)(m << 8 | q >> 8));
      const uint16_t mid = (uint16_t)((uint32_t)((int32_t)(int16_t)q * (int8_t)m) >> 8);
      wr16(dp + 0x14, (uint16_t)(bus_rd16(0x81BE12 + (uint32_t)x) - mid));
      break;
    }
    if(d == 0) {
      wr16(dp + 0x14, bus_rd16(0x81BE12 + (uint32_t)x));
      break;
    }
  }
  uint16_t slot = rd16(dp + 0x74);
  wr16(dp + 0x18, (uint16_t)(rd16(dp + 0x4A) + 0x1D80 + rd16(dp + 0xE7)));
  wr16(dp + 0x1A, 0);
  slot = sprite_bar8(dp, slot);
  wr16(dp + 0x18, (uint16_t)(rd16(dp + 0x18) + 0x0600));
  wr16(dp + 0x1A, 0x8000);
  slot = sprite_bar8(dp, slot);
  wr16(dp + 0x74, slot);
  wr16(dp + 0x18, (uint16_t)(0x2080 + rd16(dp + 0xE7)));
  wr16(dp + 0x1A, (uint16_t)(rd16(dp + 0x48) + 1));
  static const uint16_t label[4] = {0xBDE0, 0xBDE5, 0xBDED, 0xBDF3};
  for(int i = 0; i < 4; i++) {
    wr16(dp + 0x14, 0x0100);
    wr16(dp + 0x1A, (uint16_t)(rd16(dp + 0x1A) - 1));
    if(rd16(dp + 0x1A) == 0) wr16(dp + 0x14, 0x0300);
    sprite_text_centered_at(dp, 0x810000 | label[i], (uint16_t)(rd16(dp + 0x18) + 0x0B00 * i));
  }
  const uint16_t key = bus_rd16(0x81BE0A + (uint32_t)(uint16_t)(rd16(dp + 0x48) << 1));
  const uint16_t d = (uint16_t)(at - key);
  if(d != 0) wr16(dp + 0x4B, (uint16_t)(rd16(dp + 0x4B) + ((d & 0x8000) ? 1 : (uint16_t)-1)));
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
  const uint16_t handler = bus_rd16(0x858025 + (uint32_t)(uint16_t)(rd16(0x047B) << 1));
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
  const uint16_t handler = bus_rd16(0x8A8BED + (uint32_t)(uint16_t)(rd16(0x0444) << 1));
  const uint16_t* o = offsets[handler == 0x8C5B ? 0 : handler == 0x8C72 ? 1 : handler == 0x8C89 ? 2 : 3];
  tiles_planar_upload(o[0], k);
  upload_tiles_c280(k, o[1]);
  upload_tiles_c680(k, o[2]);
  palette_load_70(k);
}

// TG3000_ROUTINE($8A:C056) title_card_show
uint16_t title_card_show(void) {
  const uint16_t handler = rd16(0x0008);
  wr16(0x0196, 0);
  wr16(0x0198, 0);
  wr16(0x019A, 0);
  clear_dp_scratch();
  wr16(DP + 0x8E, 0);
  video_load_screen_long(0x8AC4B0);
  clear_vram();
  menu_gfx_load(DP);
  decompress_to_vram(DP, 0x87, 0xF861, 0x0800);
  text_palettes_load();
  decompress_to_vram(DP, 0x87, 0xF5BC, 0x0000);
  objects_clear_all();
  clear_tilemap_7f();
  wr16(0x0008, 0xFC5F);
  wr16(DP + 0x8E, (uint16_t)(rd16(DP + 0x8E) + 1));
  video_set_bg1_vofs(0xFFBF);
  wr16(DP + 0x42, 0x0058);
  wr16(DP + 0x44, 0x0014);
  sprite_slots_six();
  title_card_text();
  wr16(0x0198, 0x0F00);
  wr16(0x0196, 0x0080);
  uint16_t frame = 0;
  for(int i = 0; i < 0xB4; i++) frame = wait_frames(1);
  wr16(0x0198, 0);
  wr16(0x0196, 0xFFC0);
  while(rd16(0x019A) != 0) platform_wait_vblank();
  wr16(0x0008, handler);
  return frame;
}

// TG3000_ROUTINE($8A:8828) vram_planes_build
void vram_planes_build(void) {
  video_set_vram_address(0x0000);
  dma_stream_setup(0, 0x00, 0x19, 0x7E8633);
  dma_stream_size(0, 0x1200);
  dma_stream_kick(0x01);
  video_set_vram_address(0x1200);
  dma_stream_setup(0, 0x00, 0x19, 0x7E9833);
  dma_stream_size(0, 0x06C0);
  dma_stream_kick(0x01);
  video_set_vram_address(0x0000);
  video_set_vram_increment(0x00);
  dma_stream_setup(0, 0x08, 0x18, 0x8A88DD);  // a fixed source
  dma_stream_size(0, 0x4000);
  dma_stream_kick(0x01);
  for(uint32_t i = 0; i < 6; i++) {
    dma_stream_setup(0, 0x00, 0x18, 0x7E80BA + 15 * i);
    dma_stream_size(0, 0x000F);
    video_set_vram_address((uint16_t)(0x0308 + 0x80 * i));
    dma_stream_kick(0x01);
  }
  video_set_vram_increment(0x80);
}

// The road shift's player record (two-race-16): player 1's ($82:EFDA, $82:F1C1) or mode 1's
// player 2's copy ($82:F772). `mid` is the middle word of the 32-bit `out` ($020A:$020C).
typedef struct {
  uint16_t mid, rows, flags, bytes, out, car, base, shiftFlags, steer, at, at0, place;
} RoadShift;
static const RoadShift shift1 = {
  .mid = 0x020B, .rows = 0x3DEC, .flags = 0x3D6C, .bytes = 0x3AEF, .out = 0x020A, .car = 0x1EF4,
  .base = 0x1EC2, .shiftFlags = 0x1E66, .steer = 0x01CE, .at = 0x0204, .at0 = 0x0200, .place = 0x0206,
};
static const RoadShift shift2 = {
  .mid = 0x02BE, .rows = 0x436C, .flags = 0x42EC, .bytes = 0x406F, .out = 0x02BD, .car = 0x1EFE,
  .base = 0x1EC6, .shiftFlags = 0x1E68, .steer = 0x01D2, .at = 0x02B7, .at0 = 0x02B3, .place = 0x02B9,
  // (port request AE: its settle's negative row flag, $82:F7A8-$F7CA, incbin, decoded from its
  // bytes: player 1's, BIT #2 then the byte at $406F, sign-extended)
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
static void road_shift_apply_for(const RoadShift* r) {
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
static void road_shift_settle_for(const RoadShift* r) {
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

// TG3000_ROUTINE($82:F772) mode1_road_shift_settle2
void mode1_road_shift_settle2(void) { road_shift_settle_for(&shift2); }

// TG3000_ROUTINE($82:F95D) mode1_road_shift_apply2
void mode1_road_shift_apply2(void) { road_shift_apply_for(&shift2); }

// A 32-bit word pair at `at` (low word first).
static uint32_t rd32pair(uint32_t at) { return rd16(at) | (uint32_t)rd16(at + 2) << 16; }

// TG3000_ROUTINE($83:F73E) follow_car_step
void follow_car_step(uint16_t dp) {
  if(!(rd16(dp + 0x44) & 0x0001)) return;  // never run
  const uint32_t car = rd32pair(0xFAB5 + (uint32_t)rd16(0x1EBA));
  uint32_t gap = car - rd32pair(dp + 0x25) - 0x40;
  wr16(0x0114, (uint16_t)gap);
  wr16(0x0116, (uint16_t)(gap >> 16));
  uint16_t step = (uint16_t)((uint16_t)(rd16(0x0114) >> 4) + 8);
  if(step >= 0x0080) step = 0x0080;
  const uint32_t pos = rd32pair(dp + 0x25) + (uint32_t)dsp4_multiply((int16_t)rd16(0x1E9E), (int16_t)step);
  wr16(dp + 0x25, (uint16_t)pos);
  wr16(dp + 0x27, (uint16_t)(pos >> 16));
  const uint32_t ahead = car - pos;  // before the $40
  gap = ahead - 0x40;
  wr16(0x0114, (uint16_t)gap);
  wr16(0x0116, (uint16_t)(gap >> 16));
  if(gap != 0 && ahead >= 0x40) return;
  const uint32_t at = car - 0x40;
  wr16(dp + 0x25, (uint16_t)at);
  wr16(dp + 0x27, (uint16_t)(at >> 16));
  wr16(dp + 0x44, (uint16_t)(rd16(dp + 0x44) & ~0x0001));
  wr16(0x1ECE, (uint16_t)(rd16(0x1ECE) - 1));
  if(rd16(0x1ECE) == 0x8000) wr16(0x1ECE, 0x0118);
}

// The tile pair of digit `d` at $83:A4AC.
static void hud_digit(uint16_t d, uint32_t lo, uint32_t hi) {
  wr16(lo, bus_rd16(0x83A4AC + 4u * d));
  wr16(hi, bus_rd16(0x83A4AE + 4u * d));
}

// The 8 rows of a bar's partial cell at $0080-$008E: `first`, then $0022 from row n on.
static void hud_bar_cell(uint16_t n, uint16_t first) {
  wr16(DP + 0x14, n);
  uint16_t a = first;
  for(int y = 0x0E; y >= 0; y -= 2) {
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) - 1));
    if(rd16(DP + 0x14) == 0) a = 0x0022;
    wr16(0x0080 + (uint32_t)y, a);
  }
}

// The offset of the block track_map_dot_draw masked (the X it leaves): 2 * $0158 + the word at
// $83:8C65 + ($0156 & ~1).
static uint16_t hud_block_offset(void) {
  return (uint16_t)(2 * rd16(DP + 0x58) + bus_rd16(0x838C65 + (uint32_t)(rd16(DP + 0x56) & 0xFFFE)));
}

// TG3000_ROUTINE($82:B4ED) race_hud_digits
void race_hud_digits(void) {
  if(!(rd16(0x0244) & 0x0004)) {
    uint16_t a = (uint16_t)((uint32_t)dsp4_multiply((int16_t)rd16(0x0213), 0x0160) >> 16);
    if(a & 0x8000) a = (uint16_t)-a;  // never run
    if(a >= 0x000C) a = 0x000C;
    wr16(0x003E, a);
    static const uint16_t blanks[] = {0x0042, 0x0044, 0x0046, 0x0048, 0x1E96, 0x1E98};
    for(unsigned i = 0; i < sizeof blanks / sizeof blanks[0]; i++) wr16(blanks[i], 0x0157);
    uint16_t s = rd16(0x0210);
    if(s & 0x8000) s = (uint16_t)-s;  // never run
    a = (uint16_t)((uint32_t)dsp4_multiply((int16_t)(uint16_t)(s << 3), (int16_t)(rd8(0x03A7) ? 0x4D3B : 0x3000)) >> 16);
    if(!(rd16(0x1E94) & 0x8000)) a = (uint16_t)(rd16(0x1E94) + 1);  // never run
    if(a >= 0x03E8) {  // never run
      hud_digit((uint16_t)(a / 0x03E8), 0x1E96, 0x1E98);
      a = (uint16_t)(a % 0x03E8);
    }
    if(a >= 10) {
      if(a >= 100) {  // the CPU divider
        hud_digit((uint16_t)(a / 100), 0x0042, 0x0044);
        a = (uint16_t)(a % 100);
      }
      hud_digit((uint16_t)(a / 10), 0x0046, 0x0048);
      a = (uint16_t)(a % 10);
    }
    hud_digit(a, 0x004A, 0x004C);
    wr16(0x0064, 0x0157);
    a = rd16(DP + 0x42);
    if(a >= 10) {
      if(a >= 20) {
        wr16(0x0064, bus_rd16(0x83A488));
        a = (uint16_t)(a - 20);
      } else {
        wr16(0x0064, bus_rd16(0x83A486));
        a = (uint16_t)(a - 10);
      }
    }
    wr16(0x0066, bus_rd16(0x83A484 + 2u * a));
    a = rd16(0x0258);
    if(a < 9 && (rd16(0x0297) & 0x8000)) a = 0;
    wr16(0x0074, 0x295B);
    if(a < 8) {
      wr16(0x0074, 0x295C);
      hud_bar_cell((uint16_t)(a + 1), 0x1C3E);
      wr16(0x008E, 0x003E);
      for(int x = 6; x >= 0; x -= 2) wr16(0x006C + (uint32_t)x, 0x2959);
    } else {
      for(int x = 6; x >= 0; x -= 2) {
        a = (uint16_t)(a - 8);
        if(a >= 8) {
          wr16(0x006C + (uint32_t)x, 0x295A);
          continue;
        }
        wr16(0x006C + (uint32_t)x, 0x295C);
        hud_bar_cell((uint16_t)(a + 1), 0x1C22);
        for(x -= 2; x >= 0; x -= 2) wr16(0x006C + (uint32_t)x, 0x2959);
        break;
      }
    }
    wr16(0x00A0, bus_rd16(0x838C35 + (uint32_t)((rd16(0x025B) >> 3) & 0x001E)));
    const uint32_t row = (uint16_t)(rd16(DP + 0x4C) << 3);
    for(uint32_t i = 0; i < 8; i += 2) wr16(0x00A4 + i, bus_rd16(0x83A4D4 + row + i));
  }
  if(rd16(0x03DC) & 0x0003) {  // never run: both players' blocks
    track_map_block_restore(rd16(DP + 0x50));
    track_map_block_restore(rd16(DP + 0x52));
    track_map_dot_put(rd16(0x0226), rd16(0x0235));
    wr16(DP + 0x50, hud_block_offset());
    track_map_dot_put(rd16(0x02D9), rd16(0x02E8));
    wr16(DP + 0x52, hud_block_offset());
  } else {
    track_map_block_restore(rd16(DP + 0x50));
    track_map_dot_put(rd16(0x0226), rd16(0x0235));
    wr16(DP + 0x50, hud_block_offset());
  }
  wr16(DP + 0x14, rd16(0x4E3D));
  wr16(DP + 0x16, rd16(0x0233));
  wr16(DP + 0x18, 0x4E61);
  wr16(DP + 0x1A, rd16(0x4E45));
  wr16(DP + 0x1C, rd16(0x4E4D));
  wr16(DP + 0x3A, 0x0C00);
  race_message_update();
  wr16(0x4E3D, rd16(DP + 0x14));
  wr16(0x0233, rd16(DP + 0x16));
  wr16(0x4E45, rd16(DP + 0x1A));
  wr16(0x4E4D, rd16(DP + 0x1C));
}

// map-fw-28: mode 1's HUD numbers ($82:B234), drafted by a delegated agent from the listing,
// hud_markers_write and race_hud_digits; checked by the differential test
static void hud_bar_cell_at(uint32_t rows, uint16_t n, uint16_t first) {
  wr16(DP + 0x14, n);
  uint16_t a = first;
  for(int y = 0x0E; y >= 0; y -= 2) {
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) - 1));
    if(rd16(DP + 0x14) == 0) a = 0x0022;
    wr16(rows + (uint32_t)y, a);
  }
}

// map-fw-29: mode 1, the two-view race: its setup and frame loop, drafted by a delegated agent from
// the listing and the race's pieces; checked by the differential test
// TG3000_ROUTINE($82:DFA2) mode1_road_rows_build_call
// JSR road_rows_build; JSR mode1_road_rows_view2; RTS (mode 1's call: both players' road rows).
void mode1_road_rows_build_call(void) {
  road_rows_build();
  mode1_road_rows_view2();
}

// TG3000_ROUTINE($82:EC2B) mode1_road_shift_frame_call
// JSR road_shift_frame; JSR mode1_road_shift_frame2; RTS (mode 1's call: both players' shifts).
void mode1_road_shift_frame_call(void) {
  road_shift_frame();
  mode1_road_shift_frame2();
}

// mode1_hud_numbers ($82:B234) cut at $82:B2D6, its JSR to race_hud_digits, where mode 1's loop
// enters it ($82:8C25), as the race's loop calls race_hud_digits without hud_markers_write's
// markers. On integration mode1_hud_numbers (src/misc.c) becomes the markers below and a call to
// mode1_hud_digits; the body after the markers moves here unchanged.
// TG3000_ROUTINE($82:B234) mode1_hud_numbers
void mode1_hud_numbers(void) {
  mode1_hud_markers();
  mode1_hud_digits();
}

static void hud_markers_at(uint16_t vram, uint16_t flags, uint16_t badge, uint16_t badgeVram);

// (mode1_hud_numbers up to $82:B2D6: its row's C if that row is cut there, .endAt = 0x82B2D6)
void mode1_hud_markers(void) {
  // the markers: hud_markers_put's for both players (two-race-31: its code byte for byte on mode 1's
  // places; a set marker or a badge never ran, the bytes are incbin): player 1's at $7C57 (its
  // badge at $7D85), player 2's at $7E17 from $03C7 (its badge $03D6 at $7F45)
  // (port request AJ: the runs noted for the port, as hud_markers_put's, at mode 1's own first words)
  video_note_hud_run(HUD_RUN_MARKERS, 0x7C57);
  if(rd8(0x03A7) != 0) video_note_hud_run(HUD_RUN_BADGE, 0x7D85);
  hud_markers_at(0x7C57, 0x0398, 0x03A7, 0x7D85);
  video_note_hud_run(HUD_RUN_MARKERS, 0x7E17);
  if(rd8(0x03D6) != 0) video_note_hud_run(HUD_RUN_BADGE, 0x7F45);
  hud_markers_at(0x7E17, 0x03C7, 0x03D6, 0x7F45);
}

// TG3000_ROUTINE($82:B2D6) mode1_hud_digits
// mode1_hud_numbers after its markers: race_hud_digits, then player 2's numbers and messages.
void mode1_hud_digits(void) {
  race_hud_digits();
  // player 2's numbers: race_hud_digits' first half on the record at $02B3 (two-race-31: its
  // incbin sides byte for byte race_hud_digits': bit 2 of $02F7 skips the numbers, to the message
  // line at $82:B4B1; a negative product or speed is made positive; the badge's speed scale)
  if(!(rd16(0x02F7) & 0x0004)) {
  uint16_t a = (uint16_t)((uint32_t)dsp4_multiply((int16_t)rd16(0x02C6), 0x0160) >> 16);
  if(a & 0x8000) a = (uint16_t)-a;
  if(a >= 0x000C) a = 0x000C;
  wr16(0x0040, a);
  for(uint32_t at = 0x004E; at <= 0x0054; at += 2) wr16(at, 0x0157);
  uint16_t s = rd16(0x02C3);
  if(s & 0x8000) s = (uint16_t)-s;
  a = (uint16_t)((uint32_t)dsp4_multiply((int16_t)(uint16_t)(s << 3), (int16_t)(rd8(0x03D6) ? 0x4D3B : 0x3000)) >> 16);
  if(a >= 10) {
    if(a >= 100) {  // the CPU divider (the quotient unclamped: no thousands here)
      hud_digit((uint16_t)(a / 100), 0x004E, 0x0050);
      a = (uint16_t)(a % 100);
    }
    hud_digit((uint16_t)(a / 10), 0x0052, 0x0054);
    a = (uint16_t)(a % 10);
  }
  hud_digit(a, 0x0056, 0x0058);
  wr16(0x0068, 0x0157);
  a = rd16(DP + 0x44);
  if(a >= 10) {
    if(a >= 20) {
      wr16(0x0068, bus_rd16(0x83A488));
      a = (uint16_t)(a - 20);
    } else {
      wr16(0x0068, bus_rd16(0x83A486));
      a = (uint16_t)(a - 10);
    }
  }
  wr16(0x006A, bus_rd16(0x83A484 + (uint32_t)(uint16_t)(a << 1)));
  a = rd16(0x030B);
  if(a < 9 && (rd16(0x034A) & 0x8000)) a = 0;
  wr16(0x007E, 0x295B);
  if(a < 8) {
    wr16(0x007E, 0x295D);
    hud_bar_cell_at(0x0090, (uint16_t)(a + 1), 0x1C3E);
    wr16(0x009E, 0x003E);
    for(int x = 6; x >= 0; x -= 2) wr16(0x0076 + (uint32_t)x, 0x2959);
  } else {
    for(int x = 6; x >= 0; x -= 2) {
      a = (uint16_t)(a - 8);
      if(a >= 8) {
        wr16(0x0076 + (uint32_t)x, 0x295A);
        continue;
      }
      wr16(0x0076 + (uint32_t)x, 0x295D);
      hud_bar_cell_at(0x0090, (uint16_t)(a + 1), 0x1C22);
      for(x -= 2; x >= 0; x -= 2) wr16(0x0076 + (uint32_t)x, 0x2959);
      break;
    }
  }
  wr16(0x00A2, bus_rd16(0x838C35 + (uint32_t)((rd16(0x030E) >> 3) & 0x001E)));
  const uint32_t row = (uint16_t)(rd16(DP + 0x4E) << 3);
  for(uint32_t i = 0; i < 8; i += 2) wr16(0x00AC + i, bus_rd16(0x83A4D4 + row + i));
  }
  // player 2's message line ($82:B4B1)
  wr16(DP + 0x14, rd16(0x4E3F));
  wr16(DP + 0x16, rd16(0x02E6));
  wr16(DP + 0x18, 0x4E95);
  wr16(DP + 0x1A, rd16(0x4E47));
  wr16(DP + 0x1C, rd16(0x4E4F));
  wr16(DP + 0x3A, 0x0C00);
  race_message_update();
  wr16(0x4E3F, rd16(DP + 0x14));
  wr16(0x02E6, rd16(DP + 0x16));
  wr16(0x4E47, rd16(DP + 0x1A));
  wr16(0x4E4F, rd16(DP + 0x1C));
}

// TG3000_ROUTINE($85:9DAD) mode1_track_map_load2
// track_map_load's second half for mode 1 (RTL), right after it: the track's map unpacked again,
// from $8C:95E3 to $7E:7C73 (the second view's copy, $1040 bytes after the first). two-race-41: a
// track whose $85:A439 word is negative, with player 2's $03CB set, fills it with $3FFF instead,
// track_map_load's fill on $03CB ($85:9DB6, incbin, from its bytes). (The trap was there before,
// on every such track: several are, so a mode 1 race on one of them stopped.)
uint16_t mode1_track_map_load2(uint16_t dp, uint16_t* end) {
  if((bus_rd16(0x85A439 + (uint32_t)rd16(0x047B)) & 0x8000) && rd8(0x03CB)) {
    for(uint32_t x = 0; x < 0x1040; x += 2) wr16(0x7C73 + x, 0x3FFF);
    return 0;
  }
  return decompress(dp, 0x8C, 0x95E3, 0x7E, 0x7C73, end);
}

// TG3000_ROUTINE($85:BED1) mode1_road_frame
// Mode 1's road for both views at once (RTL; its setup's first road frame, race_road_frame_alt's
// counterpart): the two views' projections, $1E46/$1E4A = $00D0 and $1E48/$1E4C = $00D2, the HDMA
// lists, $016C-$0172 = $015C-$0162, $01DC/$01DE = $00E0; then both band merges (vs_bands_merge,
// its result returned).
uint16_t mode1_road_frame(void) {
  mode1_road_project_view1();
  mode1_road_project2_view1();
  mode1_road_project_view2();
  mode1_road_project2_view2();
  wr16(0x1E46, rd16(0x00D0));
  wr16(0x1E4A, rd16(0x00D0));
  wr16(0x1E48, rd16(0x00D2));
  wr16(0x1E4C, rd16(0x00D2));
  mode1_road_lists();
  wr16(0x016C, rd16(0x015C));
  wr16(0x016E, rd16(0x015E));
  wr16(0x0170, rd16(0x0160));
  wr16(0x0172, rd16(0x0162));
  wr16(0x01DC, rd16(0x00E0));
  wr16(0x01DE, rd16(0x00E0));
  return vs_bands_merge();
}

// TG3000_ROUTINE($82:89B5) mode1_load_head
// Mode 1's setup's head, entered from the race wrapper's mode table ($82:8418, mode 1), up to
// $82:89C5: the screen image (race_load's), then a frame's wait (the race has none here).
void mode1_load_head(void) {
  video_load_screen_long(0x8396DD);
  wait_frames(1);
}

// TG3000_ROUTINE($82:89C5) mode1_load
// Mode 1's setup after its first wait, up to the track's piece ($82:8AFB): race_load's with
// mode 1's interrupt vectors (the NMI's entry $85:8AF2, nmi_mode1_prologue; its dispatch $0008 =
// $8B05, nmi_mode1_tail; the IRQ $85:95BD, irq_ack_only); the fixed colour; the track's settings; race_state_reset; the track's segments; the graphics (the car's
// by $01E4) unpacked to VRAM and to $7F:0000 (from $8F:852E); the track's sky row; the blocks
// twice (VRAM $7C00 and $7DC0, $380 bytes each: one a view), the backdrop, the HUD rows; 32
// colours from $8D:8B70; the HUD's tiles; then the track's tiles (race_load loads them first).
// The sound loader runs outside the demo only: mode1_sound (two-race-1).
void mode1_load(void) {
  // (LDA $4210: the NMI flag read, its value unused; the platform acknowledges for itself)
  wr16(0x0008, 0x8B05);
  wr16(0x0005, 0x95BD);
  wr8(0x0007, 0x85);
  wr16(0x0001, 0x8AF2);
  wr8(0x0003, 0x85);
  video_set_fixed_color(0x25);
  video_set_fixed_color(0x4B);
  video_set_fixed_color(0x8A);
  track_settings_load();
  race_state_reset();
  track_segments_load(DP);
  decompress_to_vram(DP, 0x8F, 0x85F5, 0x5AC0);
  const uint16_t car = rd16(0x01E4);
  if(car & 0x8000) decompress_to_vram(DP, 0x9D, 0x9F2A, 0x0000);
  else if(car != 0) decompress_to_vram(DP, 0x9C, 0xA04F, 0x0000);
  else decompress_to_vram(DP, 0x9C, 0x9093, 0x0000);  // (two-race-40: $82:8A19, incbin, from its bytes;
                                                       // the port saw race_load's same pick)
  uint16_t end;
  decompress(DP, 0x8F, 0x852E, 0x7F, 0x0000, &end);
  wr16(0x10078, bus_rd16(0x83A484 + (uint32_t)(uint16_t)(rd16(0x1F06) << 1)));
  tile_block_5x5(0x30F4);
  wr16(DP + 0x14, 0x007F);  // (the uploads' bank, kept in D+$14 as the original does)
  upload_vram_now(0x7C00, 0x7F, 0x0000, 0x0380);
  tile_block_5x5(0x30F4);
  wr16(DP + 0x14, 0x007F);
  upload_vram_now(0x7DC0, 0x7F, 0x0000, 0x0380);
  track_backdrop_load(DP);
  track_block_triple(DP);
  wr16(DP + 0x14, 0x007E);
  upload_vram_now(0x57A0, 0x7E, 0x217C, 0x0190);
  wr16(DP + 0x14, 0x007E);
  upload_vram_now(0x5868, 0x7E, 0x217C, 0x0190);
  upload_cgram_now(0x00, 0x8D, 0x8B70, 0x0040);
  decompress_to_vram(DP, 0x99, 0xB3D5, 0x0EE0);
  track_tiles_load(rd16(0x047B));
}

// TG3000_ROUTINE($82:8ADE) mode1_sound
// (two-race-1) Outside the demo, after mode1_load's test of $047C: the race's sound, race_sound's
// code inline (wait_03e0, sound_load_race, the volume $7F, $045F from $03DD bit 2).
void mode1_sound(void) { race_sound(); }

// TG3000_ROUTINE($82:8AFB) mode1_track_build
// Mode 1's track piece, up to its first wait ($82:8B6C): race_track_build's clears (of the direct
// page words, D+$50-$58 alone); the map (track_map_load, then mode 1's second copy), the track,
// both players' objects, the HUD's numbers (mode1_hud_numbers: hud_markers_write's place); then
// the sizes of DMA slots 1-3 cleared (the race clears them after its wait).
void mode1_track_build(void) {
  wr16(0x002E, 0x0010);
  wr16(0x0030, 0x0000);
  wr16(0x0212, 0);
  wr16(0x02C5, 0);
  wr16(0x003E, 0);
  wr16(0x0040, 0);
  wr16(DP + 0x3E, 0);
  wr16(DP + 0x40, 0);
  wr16(0x005A, 0);
  wr16(0x005C, 0);
  wr16(0x005D, 0);
  wr16(0x005F, 0);
  wr16(0x0235, 0xFFFF);
  wr16(0x02E8, 0xFFFF);
  wr16(0x0060, 3);
  wr16(0x0062, 3);
  wr16(0x0142, 0x000C);
  wr16(0x0144, 0x000B);
  static const uint8_t dp_words[] = {0x50, 0x52, 0x54, 0x56, 0x58};
  for(unsigned i = 0; i < sizeof dp_words; i++) wr16((uint16_t)(DP + dp_words[i]), 0);
  uint16_t end;
  track_map_load(DP, &end);
  mode1_track_map_load2(DP, &end);
  track_setup_load();
  track_rows_build();
  track_objects_stream();
  mode1_track_objects_stream2();
  mode1_hud_numbers();
  dma_stream_size(1, 0);
  dma_stream_size(2, 0);
  dma_stream_size(3, 0);
}

// TG3000_ROUTINE($82:8B6C) mode1_track_start_head
// After the track's piece, up to the JSL to mode1_road_frame ($82:8B98; race_track_start's cut,
// dsp4-01t): a frame's wait; mode 1's race vectors (the NMI's dispatch $0008 = $8B49,
// nmi_mode1_full; its entry $85:8AF2 and the IRQ $85:95BD again); both players' road rows.
void mode1_track_start_head(void) {
  wait_frames(1);
  // (LDA $4210: the NMI flag read; the platform acknowledges for itself)
  wr16(0x0008, 0x8B49);
  wr16(0x0005, 0x95BD);
  wr8(0x0007, 0x85);
  wr16(0x0001, 0x8AF2);
  wr8(0x0003, 0x85);
  mode1_road_rows_build_call();
}

// TG3000_ROUTINE($82:8B9C) mode1_track_start_tail
// After the road's first frame, up to the first frame drawn ($82:8BD5): the fade in and the
// countdown's start ($1ECE = $8002); a frame's wait; the race's frame counts; the announcement
// ($11, $1000); a frame's wait; the announcement ($11, $4000).
void mode1_track_start_tail(void) {
  wr16(0x0148, 0x0F00);
  wr16(0x0146, 0x0080);
  wr16(0x1ECE, 0x8002);
  wait_frames(1);
  wr16(0x00BA, 0);
  wr16(0x1E9E, 1);
  sound_request(0x0011, 0x1000);
  wait_frames(1);
  sound_request(0x0011, 0x4000);
}

// TG3000_ROUTINE($82:8BD5) mode1_first_frame
// The setup's last piece, up to the loop ($82:8C00): the bottom view drawn and flagged for the
// NMI ($00B8 bit 1), its wait; the top view drawn and flagged (bit 0), its wait; the interrupts
// on (CLI); in the demo, both players' message $43.
void mode1_first_frame(void) {
  mode1_frame_draw_view2();
  wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0002));
  while(rd16(0x00B8) & 0x0002) platform_wait_vblank();
  mode1_frame_draw_view1();
  wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0001));
  while(rd16(0x00B8) & 0x0001) platform_wait_vblank();
  // (CLI)
  if(rd16(0x047C) & 0x8000) {
    wr16(0x0233, 0x0043);
    wr16(0x02E6, 0x0043);
  }
}

// Mode 1's setup from its track's first wait up to the loop ($82:8B6C-$82:8C00).
void mode1_track_start(void) {
  mode1_track_start_head();
  mode1_road_frame();
  mode1_track_start_tail();
  mode1_first_frame();
}

// TG3000_ROUTINE($82:8C00) mode1_frame_head
// Mode 1's loop, from its head up to its first wait ($82:8C3A): the countdown, both cars' frames,
// the other cars', both players' bands, segments, road rows and shifts, the places; the HUD's
// numbers once per drawn frame (mode1_hud_digits); the bottom view drawn and flagged ($00B8 bit 1).
void mode1_frame_head(void) {
  race_countdown();
  mode1_cars_frame();
  race_cars_frame();
  mode1_car_bands();
  player_segment_step();
  player2_segment_step();
  mode1_road_rows_build_call();
  mode1_road_shift_frame_call();
  race_positions_update();
  if(!(rd16(0x00B8) & 0x0004)) {
    mode1_hud_digits();
    wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0004));
  }
  mode1_frame_draw_view2();
  wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0002));
  platform_view_flagged(0x0002);  // (port request AM)
}

// TG3000_ROUTINE($82:8C3A) mode1_frame_wait
// The loop's first wait: until the NMI has taken the last top view ($00B8 bit 0 cleared; A = 1).
void mode1_frame_wait(void) {
  while(rd16(0x00B8) & 0x0001) platform_wait_vblank();
}

// TG3000_ROUTINE($82:8C3F) mode1_frame_view1
// The top view drawn and flagged for the NMI ($00B8 bit 0), up to the second wait ($82:8C4B).
void mode1_frame_view1(void) {
  mode1_frame_draw_view1();
  wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0001));
  platform_view_flagged(0x0001);  // (port request AM)
}

// TG3000_ROUTINE($82:8C4B) mode1_frame_wait2
// The loop's second wait: until the NMI has taken the bottom view ($00B8 bit 1 cleared; A = 2).
void mode1_frame_wait2(void) {
  while(rd16(0x00B8) & 0x0002) platform_wait_vblank();
}

// TG3000_ROUTINE($82:8E33) mode1_pause
// (two-race-7) Mode 1's pause, race_pause's for two views: "PAUSE" ($88) and a blank ($8C) by turns
// on both views' lines ($7E:4E61 and $7E:4E95, their words $4E4D/$4E4F saved and cleared), $40
// frames each; Start on either pad resumes (the two players' lines put back from $0233 and $02E6).
// two-race-32: L and R held on either pad quits ($82:8EFC, incbin, from its bytes: race_pause's
// quit, the fade, $0446 = $FFFF, then four PLAs, its return address among them, and JMP $8D6D, mode
// 1's way out without the results' order): true. $03E2 bit 2's way ($82:8E48, incbin) is race_pause's.
bool mode1_pause(void) {
  wr16(0x0026, (uint16_t)(rd16(0x0026) | 0x0010));
  wr16(0x03E0, 0xFFFC);
  if(rd16(0x03E2) & 0x0004) wr16(0x1E94, (rd16(0x1E94) & 0x8000) ? rd16(0x047B) : 0x8000);
  const uint16_t saved1 = rd16(0x4E4D), saved2 = rd16(0x4E4F);  // $7E:4E4D, $7E:4E4F
  wr16(0x4E4D, 0);
  wr16(0x4E4F, 0);
  for(;;) {
    for(int shown = 1; shown >= 0; shown--) {
      text_centred_line_at(0x4E61, shown ? 0x0088 : 0x008C);
      text_centred_line_at(0x4E95, shown ? 0x0088 : 0x008C);
      wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0004));
      for(uint16_t x = 0x0040; x != 0; x--) {
        if(pressed_take_at(0x0012, 0x1000) || pressed_take_at(0x000E, 0x1000)) {
          text_centred_line_at(0x4E61, (uint16_t)(rd16(0x0233) << 1));
          text_centred_line_at(0x4E95, (uint16_t)(rd16(0x02E6) << 1));
          wr16(0x4E4F, saved2);
          wr16(0x4E4D, saved1);
          wr16(0x03E0, 0x0004);
          wr16(0x0026, (uint16_t)(rd16(0x0026) & ~0x0010));
          return false;
        }
        if((rd16(0x000C) & 0x0030) == 0x0030 || (rd16(0x0010) & 0x0030) == 0x0030) {  // L and R: quit
          wr16(0x0148, 0);
          wr16(0x0146, 0xFF00);
          while(rd16(0x0146) != 0) platform_wait_vblank();  // (the fade, done by the NMI)
          wr16(0x0446, 0xFFFF);
          return true;
        }
        wait_frames(1);
      }
    }
  }
}

// TG3000_ROUTINE($82:8C50) mode1_frame_rest
// The loop's rest, up to the jump back ($82:8D61): the frames the NMI took kept ($1E9E); the
// demo's end on any button; outside the demo, Start on either pad pauses (mode1_pause); the race's
// end (both players' bit 2 of $0244/$02F7, or $1F08 at 10: $82:8CC7) as race_frame_rest's, with
// player 2's $02E6 (two-race-7). The $03E2 bit 2 test ($82:8C9A) never runs (a trap). True when
// the loop ends (the fade done: $82:8D64).
// two-race-7: in two rows, split where the pause returns ($82:8C92): mode1_frame_start, the frames
// read and the pad tests (with the pause), and mode1_frame_rest_at, the rest, on those frames (X)
static bool mode1Quit;  // two-race-32: the pause quit (L and R): the loop leaves at $82:8D6D

uint16_t mode1_frame_start(void) {
  const uint16_t frames = rd16(0x00BA);
  if(!(rd16(0x047C) & 0x8000)) {  // outside the demo: Start on either pad pauses (two-race-1, -7)
    if((pressed_take_at(0x000E, 0x1000) || pressed_take_at(0x0012, 0x1000)) && rd16(0x014A) == 0x0F00)
      mode1Quit = mode1_pause();
  } else if((rd16(0x000C) | rd16(0x0010) | rd16(0x0014) | rd16(0x0018)) & 0xFFF0) {  // the demo's end
    wr16(0x047D, (uint16_t)(rd16(0x047D) & ~0x007F));
    wr16(0x0148, 0);
    wr16(0x0146, 0xFF80);
  }
  return frames;
}

static bool mode1Restart;  // (two-race-56: the debug track select's JMP back to mode1_load_head)

// TG3000_ROUTINE($82:8C92) mode1_frame_rest2
bool mode1_frame_rest_at(uint16_t frames) {
  if(rd16(0x03E2) & 0x0004) {  // INFODATA: Select opens the debug track select (two-race-56)
    const uint16_t p = rd16(0x000E);
    wr16(0x000E, (uint16_t)(p & ~0x2000));
    if(p & 0x2000) {
      mode1_debug_select();
      mode1Restart = true;
      return true;
    }
  }
  wr16(0x00BA, 0);
  wr16(0x1E9E, frames);
  const uint16_t done = (uint16_t)((rd16(0x0244) ^ rd16(0x02F7) ^ 0x0004) & rd16(0x0244));
  if((done & 0x0004) || rd16(0x1F08) >= 0x000A) {  // the race over (two-race-7): race_frame_rest's
    uint16_t t = rd16(0x1ED0);
    if(t == 0) {
      // port request AA: player 1 not done when the race ends (player 2 finished, or $1F08 at 10):
      // its line "3C" as player 2's (ported from the ROM's bytes, $82:8CD4: LDA #$3C, STA $0233;
      // no movie runs it yet)
      if(!(rd16(0x0244) & 0x0004)) wr16(0x0233, 0x003C);
      if(!(rd16(0x02F7) & 0x0004)) wr16(0x02E6, 0x003C);  // player 2's line: "3C" as the race's $0233
      for(uint32_t y = 0, x = 0; y < 0x28; y += 2, x += 0x35) {
        wr16(0x6991 + y, rd16(0xFAB5 + x));
        wr16(0x69B9 + y, rd16(0xFAB7 + x));
        wr16(0x69E1 + y, rd16(0xFAD3 + x));
        wr16(0x6A09 + y, rd16(0xFADE + x));
      }
      wr16(0x6A31, rd16(0x1F08));
      t = 0x7F10;
      wr16(0x1ED0, t);
    }
    if(!(t & 0x8000)) {
      t = (uint16_t)(rd16(0x1ED0) + rd16(0x1E9E));
      wr16(0x1ED0, t);
      if(t & 0x8000) {
        wr16(0x0148, 0);
        wr16(0x0146, 0xFF80);
        if(!(rd16(0x047C) & 0x8000)) wr16(0x03E0, 0xFFFF);
      }
    }
  }
  platform_frame_overrun();  // (port request AI: the NMI that lands inside the frame on the console)
  return rd16(0x0146) == 0 && !(rd16(0x014A) & 0x0F00);
}

bool mode1_frame_rest(void) {
  const uint16_t frames = mode1_frame_start();
  if(mode1Quit) return true;  // (the pause quit: straight to $82:8D6D)
  return mode1_frame_rest_at(frames);
}

// TG3000_ROUTINE($82:8D64) mode1_end
// The loop's way out, race_end's: outside the demo the cars ordered for the results
// (race_order_sort, $82:8D69: two-race-7); HDMA off and the interrupts off (SEI), a frame's wait;
// the setup returns (race_wrapper).
void mode1_end(void) {
  const bool quit = mode1Quit;  // (the pause quit enters at $82:8D6D: no results' order)
  mode1Quit = false;
  if(!quit && !(rd16(0x047C) & 0x8000)) {
    uint16_t x, y;
    race_order_sort(&x, &y);
  }
  video_hdma_enable(0x00);  // (its 16-bit STZ $420B: no DMA kicked, and HDMA off)
  wait_frames(1);  // (after SEI)
}

// $82:89B5 whole, the race wrapper's mode 1: the setup's pieces, then the loop ($82:8C00) until
// mode1_frame_rest says it is over, then its way out. (race_wrapper's case 1 calls it.)
void race_mode_1(void) {
  for(;;) {
    mode1_load_head();
    mode1_load();
    mode1_sound();
    mode1_track_build();
    mode1_track_start();
    do {
      mode1_frame_head();
      mode1_frame_wait();
      mode1_frame_view1();
      mode1_frame_wait2();
    } while(!mode1_frame_rest());
    if(!mode1Restart) break;  // (two-race-56: the race again, on the chosen track)
    mode1Restart = false;
  }
  mode1_end();
}

// TG3000_ROUTINE($83:FB4A) track_object_random
void track_object_random(uint16_t dp) {
  if(!track_object_in_reach(dp)) return;
  wr16(0x8CB3 + (uint32_t)rd16(0x011A), 0);
  sound_request_cooldown(dp, 0xFF19, rd16(0x1EBE), 0x0000);
  wr16(dp + 0x4A, 0x801E);
  const uint32_t car = rd16(0x1ECC);
  uint16_t lo = 0, hi = 0, shown = 0;
  switch(bus_rd16(0x83FB76 + (uint32_t)(rng_next_long(0) & 0x001E))) {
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

// The car's 32-bit position at D+$25.
static uint32_t car_position(uint16_t dp) { return rd16(dp + 0x25) | (uint32_t)rd16(dp + 0x27) << 16; }
static void car_position_set(uint16_t dp, uint32_t v) {
  wr16(dp + 0x25, (uint16_t)v);
  wr16(dp + 0x27, (uint16_t)(v >> 16));
}
// The segment the position is in (its bits 8-23, rounded up by $100).
static uint16_t car_segment(uint16_t dp) { return (uint16_t)((car_position(dp) + 0x100) >> 8); }

// $83:F898 / $83:F8AA: D+$70 rises by 4 * $1E9E to at most $100 (`rise`), then the position
// moves by $1E9E * D+$70 (a DSP-4 multiply).
static void car_step_speed(uint16_t dp, bool rise) {
  if(rise) {
    uint16_t v = (uint16_t)(4 * rd16(0x1E9E) + rd16(dp + 0x70));
    if(v >= 0x0100) v = 0x0100;
    wr16(dp + 0x70, v);
  }
  car_position_set(dp, car_position(dp) + (uint32_t)dsp4_multiply((int16_t)rd16(0x1E9E), (int16_t)rd16(dp + 0x70)));
}

// $83:FD45: D+$B1 = the object entry's bytes 0 and 2 (the tail of car_set_53).
static void car_object_mark(uint16_t dp) {
  const uint32_t x = rd16(0x011A);
  wr16(dp + 0xB1, (uint16_t)(rd8(0x8CB3 + x) | rd8(0x8CB5 + x) << 8));
}

// TG3000_ROUTINE($83:FD68) car_object_stop
// A stop marker: unless bit 5 of D+$44 is set, D+$53 = 4, D+$B1 = the entry's byte 0 and
// D+$5E = its word at +2 (the segment to stop at). (map-fw-20: mode 1 runs it; public for its row)
void car_object_stop(uint16_t dp) {
  if(rd16(dp + 0x44) & 0x0020) return;
  wr8(dp + 0x53, 4);
  const uint32_t x = rd16(0x011A);
  wr16(dp + 0xB1, rd8(0x8CB3 + x));
  wr16(dp + 0x5E, rd16(0x8CB5 + x));
}

// One track object's handler, by its kind's entry in the table at $83:7FFE (kinds 1-104;
// those whose entry is 0 never occur).
static void track_object_run(uint16_t dp, uint16_t kind) {
  switch(bus_rd16(0x837FFE + 2u * kind)) {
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

// TG3000_ROUTINE($83:F7F9) car_track_step
void car_track_step(uint16_t dp) {
  wr16(dp + 0x2D, rd16(dp + 0x25));
  wr16(dp + 0x2F, rd16(dp + 0x27));
  wr16(0x0114, car_segment(dp));
  wr16(0x0120, 0);
  if(rd16(dp + 0x44) & 0x0080) {
    wr16(dp + 0x44, (uint16_t)(rd16(dp + 0x44) & ~0x0080));
    const uint32_t f = 0xFADE + (uint32_t)rd16(0x1EBA);
    wr16(f, (uint16_t)(rd16(f) & 0xFFF7));
  }
  const uint16_t state = rd16(dp + 0x44);
  bool end = false;
  if(!(state & 0x0020)) {
    if(!(state & 0x0001))
      car_position_set(dp, car_position(dp) + (uint32_t)dsp4_multiply((int16_t)rd16(0x1E9E), (int16_t)rd16(dp + 0x10)));
  } else if(!(state & 0x0001)) {
    if(state & 0x0100) {
      if(rd16(dp + 0x5E) != 0) {
        const uint16_t v = rd16(dp + 0x5E), step = rd16(0x1E9E);
        wr16(dp + 0x5E, v >= step ? (uint16_t)(v - step) : 0);
        car_step_speed(dp, true);
      } else {
        const uint16_t v = (uint16_t)(rd16(dp + 0x70) - 4 * rd16(0x1E9E));
        if((uint16_t)(v - rd16(dp + 0x72)) & 0x8000) end = true;
        else {
          wr16(dp + 0x70, v);
          car_step_speed(dp, false);
        }
      }
    } else {
      car_step_speed(dp, true);
      if(rd16(dp + 0x26) >= rd16(dp + 0x5E)) {
        wr16(dp + 0x26, rd16(dp + 0x5E));
        end = true;
      } else {
        wr16(0x0120, (uint16_t)(rd16(0x0120) - 1));
      }
    }
  }
  if(end) {
    wr16(dp + 0x44, (uint16_t)((rd16(dp + 0x44) & ~0x0120) | 0x0080));
    wr16(dp + 0x1A, 0x0004);
    sound_request_cooldown(dp, 0xFF2A, rd16(0x1EBE), 0x0000);
    wr16(0x0120, (uint16_t)(rd16(0x0120) - 1));
  }
  car_lap_check(dp);
  wr16(0x0116, (uint16_t)(car_segment(dp) - rd16(0x0114)));
  if(rd16(0x0116) != 0) {
    wr16(0x0114, (uint16_t)(rd16(0x0114) << 2));
    wr16(0x0118, (uint16_t)(rd16(0x019A) << 2));
    wr16(0x012C, rd16(0xFABF + (uint32_t)rd16(0x1EBA)));
    wr16(0x011E, (uint16_t)-rd16(0x3DEC + (uint32_t)((rd16(0x0114) >> 1) & 0x003E)));
    do {
      const uint32_t x = (rd16(0x0114) >> 1) & 0x003E;
      const uint16_t curve = (uint16_t)(rd16(0x3DEE + x) - rd16(0x3DEC + x));
      wr16(0x011E, (uint16_t)(rd16(0x011E) - curve - rd16(dp + 0x0C)));
      if(rd16(0x0114) >= rd16(0x0118)) wr16(0x0114, (uint16_t)(rd16(0x0114) - rd16(0x0118)));
      wr16(0x011A, rd16(0x0114));
      const uint16_t entry = rd16(0x8CB3 + (uint32_t)rd16(0x0114));
      if(entry != 0) {
        wr16(0x011C, (uint16_t)((entry >> 8) << 2));
        track_object_run(dp, (uint16_t)(entry >> 8));
      }
      wr16(0x0114, (uint16_t)(rd16(0x0114) + 4));
      wr16(0x0116, (uint16_t)(rd16(0x0116) - 1));
    } while(rd16(0x0116) != 0);
  }
  const uint32_t moved = car_position(dp) - (rd16(dp + 0x2D) | (uint32_t)rd16(dp + 0x2F) << 16);
  wr16(dp + 0x2D, (uint16_t)moved);
  wr16(dp + 0x2F, (uint16_t)(moved >> 16));
}

// TG3000_ROUTINE($82:D8C6) minimap_car
void minimap_car(uint16_t y, uint16_t at, uint16_t attr) {
  if((bus_rd16(0x82DC68 + (uint32_t)rd16(0x047B)) & 0x8000) && rd16(DP + 0x14) != 0)
    at = (rd16(DP + 0x14) & 0x8000) ? 0 : (uint16_t)(((uint16_t)(rd16(0x019A) - 1) >> 2) & 0xFFFC);
  const uint16_t py = (uint16_t)((y + rd8(0x4F32 + (uint32_t)at)) & 0x00FF);
  const uint16_t px = (uint16_t)(rd8(0x4F31 + (uint32_t)at) + 0x00BE);
  uint16_t out[2];
  if(!dsp4_list_sprite(px, py, attr, out)) return;  // $000B in the list (dsp4-09o)
  const uint32_t o = rd16(0x0184);
  wr16(0x1576 + o, out[0]);
  wr16(0x1578 + o, out[1]);
  wr16(0x0184, (uint16_t)(o + 4));
}

// The player's place against a segment's start: $0226 + 2 - start - 1 (+1 when $0226 + 2
// wrapped: the carry of the original's ADC #2 feeds its SBC).
static uint16_t segment_gap(uint32_t seg) {
  const uint32_t a = (uint32_t)rd16(0x0226) + 2;
  return (uint16_t)(a - bus_rd16(0x840000 + seg) - 1 + (a >> 16));
}

// TG3000_ROUTINE($82:F2B3) player_segment_step
void player_segment_step(void) {
  wr16(DP + 0x2A, 0);
  if(rd16(0x0226) >= rd16(0x1EDE)) {
    wr16(0x0226, (uint16_t)(rd16(0x1EE0) + rd16(0x0226)));
    wr16(0x023E, (uint16_t)(rd16(0x1EE0) + rd16(0x023E)));
    const uint32_t x = (uint16_t)(rd16(0x1EDE) << 1) & 0x003E;
    const uint16_t d = (uint16_t)(rd16(0x3DEE + x) - rd16(0x3DF0 + x));
    const uint16_t v = (uint16_t)(d + rd16(0x3DEE + x));
    wr16(0x3DEC + x, v);
    wr16(0x3E2C + x, v);
    wr16(0x0206, (uint16_t)(rd16(0x0206) - v));
    wr16(0x0202, rd16(0x0206));
    wr16(0x020C, d);
    wr16(0x1EC2, 0);
    wr16(0x1EC4, rd16(0x3DEC + x));
    wr16(0x1EE0, 0);
    wr16(0x1EDE, 0x7FFF);
  }
  for(;;) {
    uint32_t seg = (uint16_t)(rd16(0x019C) + rd16(0x1E5E));
    if(!((uint16_t)(segment_gap(seg) - 0x0040) & 0x8000)) {
      switch(bus_rd16(0x82F374 + (uint32_t)bus_rd8(0x840002 + seg))) {
        case 0xF381:  // never run
          if(rd16(0x1E66) & 0x8000) {
            const uint32_t at = ((uint32_t)rd16(0x0204) | (uint32_t)rd16(0x0206) << 16) +
                                ((uint32_t)rd16(0x1EC2) | (uint32_t)rd16(0x1EC4) << 16);
            wr16(0x0204, (uint16_t)at);
            wr16(0x0206, (uint16_t)(at >> 16));
            const uint32_t s1 = (uint32_t)bus_rd16(0x840000 + seg) + 0x003F;
            wr16(0x1EDE, (uint16_t)(s1 + bus_rd16(0x840010 + seg) + (s1 >> 16)));
            wr16(0x1EE0, bus_rd16(0x840012 + seg));
            wr16(0x020A, 0);
            wr16(0x020C, 0);
          } else {
            wr16(0x0226, (uint16_t)(rd16(0x1EE6) + rd16(0x0226)));
            wr16(0x023E, (uint16_t)(rd16(0x1EE6) + rd16(0x023E)));
            wr16(0x1EE6, 0);
          }
          break;
        case 0xF3D0:  // never run
          wr16(0x1E66, 0);
          break;
        default:  // $F380: nothing
          break;
      }
      wr16(0x1E5E, (uint16_t)(rd16(0x1E5E) + 0x0014));
      continue;
    }
    seg = (uint16_t)(rd16(0x019C) + rd16(0x1E60));
    if(segment_gap(seg) & 0x8000) return;
    wr16(0x1E60, (uint16_t)(rd16(0x1E60) + 0x0014));
    wr16(DP + 0x2A, (uint16_t)(rd16(DP + 0x2A) | 0x0002));
  }
}

// One player's words for the segment step ($82:F2B3 and $82:FA4F differ only in these). The
// handlers sit at fixed places after their table: +$0C nothing, +$0D kinds 6/10, +$5C kind 8.
typedef struct {
  uint16_t place, place2, jumpAt, jumpBy, cursor, cursor2, rows, rows2;
  uint16_t at0, at2, at4, at6, atA, atC, shiftLo, shiftHi, flags, pending;
  uint32_t handlers;
} SegmentPlayer;

// The player's place against a segment's start (see segment_gap).
static uint16_t segment_gap_of(const SegmentPlayer* p, uint32_t seg) {
  const uint32_t a = (uint32_t)rd16(p->place) + 2;
  return (uint16_t)(a - bus_rd16(0x840000 + seg) - 1 + (a >> 16));
}

static void segment_step(const SegmentPlayer* p) {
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
      const uint16_t handler = bus_rd16(p->handlers + (uint32_t)bus_rd8(0x840002 + seg));
      if(handler == (uint16_t)(p->handlers + 0x0D)) {  // kinds 6 and 10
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
      } else if(handler == (uint16_t)(p->handlers + 0x5C)) {  // kind 8 (kinds 0-4: nothing)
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

// TG3000_ROUTINE($82:FA4F) player2_segment_step
void player2_segment_step(void) {
  static const SegmentPlayer second = {
    .place = 0x02D9, .place2 = 0x02F1, .jumpAt = 0x1EE2, .jumpBy = 0x1EE4, .cursor = 0x1E62,
    .cursor2 = 0x1E64, .rows = 0x436C, .rows2 = 0x43AC, .at0 = 0x02B3, .at2 = 0x02B5,
    .at4 = 0x02B7, .at6 = 0x02B9, .atA = 0x02BD, .atC = 0x02BF, .shiftLo = 0x1EC6,
    .shiftHi = 0x1EC8, .flags = 0x1E68, .pending = 0x1EE8, .handlers = 0x82FB10,
  };
  segment_step(&second);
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

// TG3000_ROUTINE($82:ED27) road_edges_side
// The road's edges against the car (never run): D+$1C and D+$1E = $1EF6 less the rows
// $3C6C and $3F6C at t; unless -$0202 lies below the first and at or above the second,
// $0242, $0208 and D+$3C are cleared. Else $0242 = -(row $3E6C at t), D+$18 = its slope * 2,
// D+$1A:$1C = $1EF8 * 4 * ($8000 - t) / 2 plus that slope * t (DSP-4 multiplies), $0208 =
// -(its bits 8-23) and D+$3C = 1.
// two-race-30: the player's words the edge routines use: player 1's, or mode 1's player 2's copies
// ($82:F4C5, $82:F5C8: the same code on these addresses, byte for byte otherwise).
typedef struct {
  uint16_t car, rowsL, rowsR, rowsMid, rows, at, side, sideOut, width, width2, out, atLo, at0, carLo, clr1, clr2;
} RoadEdgeRec;
static const RoadEdgeRec edge1 = {
  .car = 0x1EF6, .rowsL = 0x3C6C, .rowsR = 0x3F6C, .rowsMid = 0x3E6C, .rows = 0x3DEC, .at = 0x0202, .side = 0x0242,
  .sideOut = 0x0208, .width = 0x1EF8, .width2 = 0x1EFA, .out = 0x020A, .atLo = 0x0204, .at0 = 0x0200, .carLo = 0x1EF4,
  .clr1 = 0x1EEE, .clr2 = 0x1EF0,
};
static const RoadEdgeRec edge2 = {
  .car = 0x1F00, .rowsL = 0x41EC, .rowsR = 0x44EC, .rowsMid = 0x43EC, .rows = 0x436C, .at = 0x02B5, .side = 0x02F5,
  .sideOut = 0x02BB, .width = 0x1F02, .width2 = 0x1F04, .out = 0x02BD, .atLo = 0x02B7, .at0 = 0x02B3, .carLo = 0x1EFE,
  .clr1 = 0x1EEA, .clr2 = 0x1EEC,
};

static void road_edges_side_for(const RoadEdgeRec* e) {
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
static void road_edges_side(void) { road_edges_side_for(&edge1); }

// TG3000_ROUTINE($82:EE2A) road_edge_shift
// The edge shift (never run): with D+$3C clear, race_scroll_commit's moves without its
// $1EEE/$1EF0 clears; else $020A = 0 and $020C = -($1EFA * 4 * ($8000 - t) / 2 plus the
// row $3DEC's slope * 2 * t, the high word), $1EEE = $1EF0 = 0.
static void road_edge_shift_for(const RoadEdgeRec* e) {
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
static void road_edge_shift(void) { road_edge_shift_for(&edge1); }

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
  switch(bus_rd16(0x82ED23 + (uint32_t)rd8(0x0261))) {
    case 0xECEA: race_clear_0242_0208(); break;
    case 0xED27: road_edges_side(); break;
    default: break;
  }
  const uint16_t lo = rd16(0x1EF4), hi = rd16(0x1EF6);
  switch(bus_rd16(0x82ED17 + (uint32_t)rd8(0x0260))) {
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

// map-fw-27: road_shift_frame for mode 1's second player: its record ($02D7, $02D9, $0313/$0314,
// $02B3-$02BF, $02DC), its rows ($436C/$436E), $1EFE/$1F00, $1EC6/$1EC8, $01D2, its own handler
// tables ($82:F4C1, $82:F4B5). demo_mode1 runs the clear ($F488) and the commit ($F48F); race1 on
// into the title's second mode 1 demo (race1_demos.txt) runs the by place ($F655, two-race-16/-18),
// by the row ($F764) and the apply ($F95D, port request AD). Its copies of road_edges_side ($F4C5)
// and road_edge_shift ($F5C8, incbin) stay traps.
// TG3000_ROUTINE($82:F3D4) mode1_road_shift_frame2
void mode1_road_shift_frame2(void) {
  wr16(DP + 0x3C, 0);
  const uint32_t x = (uint16_t)(rd16(0x02D9) << 1) & 0x003E;
  wr16(DP + 0x16, (uint16_t)x);
  const uint16_t t = (uint16_t)((rd16(0x02D7) >> 1) & 0xFF80);
  const uint32_t p = (uint32_t)dsp4_multiply((int16_t)(uint16_t)((uint16_t)(rd16(0x436E + x) - rd16(0x436C + x)) << 1), (int16_t)t);
  wr16(DP + 0x14, t);
  wr16(0x1EFE, (uint16_t)p);
  uint16_t at = (uint16_t)((uint16_t)(p >> 16) + rd16(0x436C + x));
  if(at != 0 && !(at & 0x8000)) at--;
  wr16(0x1F00, at);
  if(bus_rd16(0x82F4C1 + (uint32_t)rd8(0x0314)) == 0xF4C5) {
    road_edges_side_for(&edge2);  // two-race-30: road_edges_side's copy ($F4C5, from its bytes)
  } else {
    if(bus_rd16(0x82F4C1 + (uint32_t)rd8(0x0314)) != 0xF488)
      tg3000_unported("$82:F41D: mode 1's second road shift, a first handler past its table");
    wr16(0x02F5, 0);  // $F488: the clear
    wr16(0x02BB, 0);
  }
  const uint16_t lo = rd16(0x1EFE), hi = rd16(0x1F00);
  const uint16_t handler = bus_rd16(0x82F4B5 + (uint32_t)rd8(0x0313));
  if(handler == 0xF655) {  // two-race-16: road_shift_by_place's copy (the title's mode 1 demo)
    const uint16_t flags = rd16(0x1E68);
    if(rd16(0x02D9) & 0x0040) {  // port request AC: the apply's side ($82:F65D, incbin: from its bytes)
      wr16(0x1E68, (uint16_t)(((flags & 0x7FFF) >> 1) | ((flags & 0x0001) ? 0x8000 : 0)));
      mode1_road_shift_apply2();
      wr16(0x1E68, flags);
    } else {
      mode1_road_shift_settle2();
      wr16(0x1E68, (uint16_t)((flags & 0xFFFE) | (rd16(0x1E68) >> 15)));
    }
  } else if(handler == 0xF764) {  // port request AD: by the row (race1 on, the title's mode 1 demo)
    if((rd16(0x02D9) & 0x003E) < 0x0018) mode1_road_shift_settle2();
    else mode1_road_shift_apply2();
  } else if(handler == 0xF95D) {  // port request AD: the apply
    mode1_road_shift_apply2();
  } else if(handler == 0xF5C8) {  // two-race-30: road_edge_shift's copy (from its bytes)
    road_edge_shift_for(&edge2);
  } else if(handler != 0xF48F) {
    tg3000_unported("$82:F42F: mode 1's second road shift, a handler past its table");
  } else {  // $F48F: race_scroll_commit's, with player 2's record
    wr16(0x1EEA, 0);
    wr16(0x1EEC, 0);
    const uint32_t total = ((uint32_t)rd16(0x1F00) << 16 | rd16(0x1EFE)) + ((uint32_t)rd16(0x02B9) << 16 | rd16(0x02B7));
    wr16(0x02B3, rd16(0x02B7));
    wr16(0x02B5, rd16(0x02B9));
    wr16(0x1EFE, (uint16_t)total);
    wr16(0x1F00, (uint16_t)(total >> 16));
    wr16(0x02BD, 0);
    wr16(0x02BF, 0);
  }
  wr16(0x1EC8, hi);
  wr16(0x1EC6, lo);
  const uint16_t v = rd16(0x01D2);
  wr16(0x02DC, v);
  const uint16_t n = (v & 0x8000) ? (uint16_t)-v : v;
  const uint8_t d = rd8(0x1E9E);
  const uint16_t q = d ? (uint16_t)(n / d) : 0xFFFF;  // the CPU divider
  wr16(0x01D2, (uint16_t)dsp4_multiply((v & 0x8000) ? 1 : -1, (int16_t)q));
}

// TG3000_ROUTINE($82:EC32) road_shift_frame_call
void road_shift_frame_call(void) { road_shift_frame(); }

// TG3000_ROUTINE($82:EA80) track_event_none
void track_event_none(void) {}

// TG3000_ROUTINE($82:A9AF) player_segment_step_long
void player_segment_step_long(void) { player_segment_step(); }

// TG3000_ROUTINE($82:A9B3) player2_segment_step_long
void player2_segment_step_long(void) { player2_segment_step(); }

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
  if(variant2) decompress(DP, 0x89, 0x8512, 0x7F, 0x0000, &end);  // never run
  else if(rd16(0x01E4) & 0x8000) decompress(DP, 0x96, 0x8020, 0x7F, 0x0000, &end);
  else if(rd16(0x01E4) == 0) decompress(DP, 0x96, 0x8097, 0x7F, 0x0000, &end);
  else decompress(DP, 0x97, 0xA24D, 0x7F, 0x0000, &end);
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

// The bytes at $8A:`at` pushed to the byte buffer up to `stop`.
static void byte_buffer_string(uint16_t at, uint8_t stop) {
  for(uint32_t i = 0; bus_rd8(0x8A0000 + (uint32_t)(uint16_t)(at + i)) != stop; i++)
    byte_buffer_push(bus_rd8(0x8A0000 + (uint32_t)(uint16_t)(at + i)));
}

// TG3000_ROUTINE($8A:99FC) text_line_centered
void text_line_centered(uint16_t x) {
  const uint32_t line = 0x7F7918 - 0x7E0000 + (uint32_t)(uint16_t)((x >> 1) << 4);
  uint16_t pad = 0x001C;
  for(uint32_t i = 0; rd8(line + (uint16_t)i) != 0; i++) pad = (uint16_t)(pad - 1);
  uint16_t n = (uint16_t)(pad >> 1);
  do {
    byte_buffer_space();
    n = (uint16_t)(n - 1);
  } while(n != 0);
  for(uint32_t i = 0; rd8(line + (uint16_t)i) != 0; i++) byte_buffer_push(rd8(line + (uint16_t)i));
}

// TG3000_ROUTINE($8A:9908) results_text
void results_text(void) {
  results_text_build();
  slot_kind_max();
  wr16(DP + 0x5E, 0);
  variant_66();
  uint16_t slot;
  while(slot_take_best(&slot)) {
    wr16(DP + 0x5E, (uint16_t)(rd16(DP + 0x5E) + 1));
    byte_buffer_decimal2();
    byte_buffer_space();
    text_line_push(slot);
    byte_buffer_pad(0x0016);
    byte_buffer_space();
    byte_buffer_space();
    byte_buffer_space();
    byte_buffer_decimal(rd16(0x041C + (uint32_t)slot));
    byte_buffer_end();
  }
  if(rd16(0x1B37) & 0x8000) {  // never run
    byte_buffer_end();
    byte_buffer_end();
    byte_buffer_string(0x9DBF, 0x00);
    slot_kind_max();
    wr16(DP + 0x5E, 0);
    wr16(DP + 0x66, 0x0008);
    for(uint32_t i = 0; i < 8; i += 2) wr16(0x17FBC + i, 0);
    slot_take_best(&slot);
    byte_buffer_end();
    byte_buffer_end();
    text_line_centered(slot);
    byte_buffer_end();
    byte_buffer_end();
    byte_buffer_string(0x9DD5, 0x00);
  }
  byte_buffer_string(0x9DBD, 0xFF);
}

// The $78 bytes after `at` summed into a word (kept in $0114, as the original's running
// sum), ^ $7645 (the saved data's checksum).
static uint16_t save_data_sum(uint32_t at) {
  uint16_t sum = 0;
  for(uint32_t x = 0x78; x != 0; x--) sum = (uint16_t)(sum + rd8(at + x));
  wr16(0x0114, sum);
  return (uint16_t)(sum ^ 0x7645);
}

// TG3000_ROUTINE($80:8119) save_data_check
bool save_data_check(void) {
  wr16(0x03E2, 0);
  if(save_data_sum(0xFA3C) == rd16(0xFA3B)) {  // the stored copy restored (after a reset: reset.txt, two-race-71)
    for(uint32_t i = 0; i < 0x7A; i++) wr8(0x0368 + i, rd8(0xFA3D + i));
    wr16(0x045A, (uint16_t)(rd16(0x045A) & ~0x00FF));
    return false;
  }
  if(save_data_sum(0x0367) == rd16(0x0366)) {  // never run (the copy is sealed with it)
    wr16(0x045A, (uint16_t)(rd16(0x045A) & ~0x00FF));
    return false;
  }
  for(uint32_t i = 0; i < 0x7A; i++) wr8(0x0366 + i, bus_rd8(0x8385A9 + i));
  save_data_seal();
  wr16(0x045A, (uint16_t)(rd16(0x045A) | 0x00FF));
  return true;
}

// TG3000_ROUTINE($82:AE15) oam_high_load
void oam_high_load(void) {
  uint16_t high[16];
  dsp4_high_table(high);  // $0006, native (dsp4-09o)
  const uint32_t y = rd16(DP + 0x8E);
  for(uint32_t i = 0; i < 32; i += 2) wr16(0x1776 + y + i, high[i / 2]);
  const uint16_t room = (uint16_t)(0x0200 - (uint16_t)(rd16(DP + 0x86) - rd16(DP + 0x8E)));
  if(room == 0) return;
  uint16_t n = (uint16_t)(room >> 2), at = rd16(DP + 0x86);
  do {
    wr16(0x1576 + (uint32_t)at, 0xE0E0);
    at = (uint16_t)(at + 4);
    n = (uint16_t)(n - 1);
  } while(n != 0);
}

// TG3000_ROUTINE($82:AEA4) oam_high_load2
// oam_high_load for the VS race's second sprite table: the chip's 16 words to $1BB6 + D+$8E,
// the unused sprites from D+$88 off screen in the table at $19B6.
void oam_high_load2(void) {
  uint16_t high[16];
  dsp4_high_table(high);  // $0006, native (dsp4-0e-2)
  const uint32_t y = rd16(DP + 0x8E);
  for(uint32_t i = 0; i < 32; i += 2) wr16(0x1BB6 + y + i, high[i / 2]);
  const uint16_t room = (uint16_t)(0x0200 - (uint16_t)(rd16(DP + 0x88) - rd16(DP + 0x8E)));
  if(room == 0) return;
  uint16_t n = (uint16_t)(room >> 2), at = rd16(DP + 0x88);
  do {
    wr16(0x19B6 + (uint32_t)at, 0xE0E0);
    at = (uint16_t)(at + 4);
    n = (uint16_t)(n - 1);
  } while(n != 0);
}

// $82:DDBF's overflow: the part's remaining entries dropped, then the `open` lists still
// open ended (native: the original drains the chip's answers and sends a 0 word each).
static void sprite_parts_drain(int open) {
  for(int i = 0; i < open; i++) dsp4_objects_list_end();
}

// One part's entries (native: dsp4_objects_part) to $1574 + *y, 4 bytes an entry. Returns
// false when *y reached D+$1A after one (the rest of the part's entries dropped).
static bool sprite_part_entries(uint16_t w, uint16_t a, uint16_t b, uint16_t* y) {
  uint16_t out[2][2];
  const unsigned n = dsp4_objects_part(w, a, b, out);
  for(unsigned i = 0; i < n; i++) {
    *y = (uint16_t)(*y + 2);
    wr16(0x1574 + (uint32_t)*y, out[i][0]);
    *y = (uint16_t)(*y + 2);
    wr16(0x1574 + (uint32_t)*y, out[i][1]);
    if(*y == rd16(DP + 0x1A)) return false;
  }
  return true;
}

// One list of parts from $7F:0000 + *x (the 0 word ending it left at *x), native. Returns
// false when the buffer filled (`open` lists ended).
static bool sprite_parts_list(uint16_t* x, uint16_t* y, int open) {
  uint16_t w = rd16(0x10000 + (uint32_t)*x);
  while(w != 0) {
    if(!sprite_part_entries(w, rd16(0x10002 + (uint32_t)*x), rd16(0x10004 + (uint32_t)*x), y)) {
      sprite_parts_drain(open);
      return false;
    }
    *x = (uint16_t)(*x + 6);
    w = rd16(0x10000 + (uint32_t)*x);
  }
  dsp4_objects_list_end();
  return true;
}

// TG3000_ROUTINE($82:DDBF) sprite_parts_stream
bool sprite_parts_stream(uint16_t x) {
  uint16_t y = rd16(DP + 0x84);
  bool full = !sprite_parts_list(&x, &y, 2);  // the first list's overflow: never run
  if(!full) {
    x = (uint16_t)(x + 2);
    full = !sprite_parts_list(&x, &y, 1);
  }
  wr16(DP + 0x84, y);
  return full;
}

// The object's graphics place: its slot's place plus its part set's offset (the row's place
// looked up in `sets`: $84:8000, or $84:8080 for sprite_put_rows_c).
static uint16_t sprite_parts_at(uint32_t sets) {
  const uint16_t d24 = rd16(DP + 0x24);
  const uint16_t place = rd16(0x6591 + (uint32_t)bus_rd16(0x860000 + (uint32_t)d24));
  const uint16_t set = (uint16_t)(bus_rd16(sets + (uint32_t)rd16(0x39EC + (uint32_t)rd16(DP + 0x14))) + d24);
  return (uint16_t)(place + bus_rd16(0x860002 + (uint32_t)set));
}

static bool sprite_put_rows(uint32_t first, uint32_t second, uint32_t third, uint32_t fourth, uint16_t flags,
                            uint32_t sets) {
  const uint32_t x = rd16(DP + 0x14);
  const uint16_t head[7] = {rd16(first + x), rd16(second + x), rd16(third + x), rd16(fourth + x),
                            rd16(DP + 0x20), rd16(DP + 0x22), (uint16_t)(rd16(DP + 0x26) | flags)};
  dsp4_objects_scenery(head);  // native
  return sprite_parts_stream(sprite_parts_at(sets));
}

// TG3000_ROUTINE($82:D934) sprite_put_rows_a
bool sprite_put_rows_a(void) { return sprite_put_rows(0x386C, 0x38EC, 0x35EC, 0x37EC, rd16(DP + 0x3A), 0x848000); }

// TG3000_ROUTINE($82:D988) sprite_put_rows_b
bool sprite_put_rows_b(void) { return sprite_put_rows(0x386C, 0x38EC, 0x366C, 0x386C, 0x1000, 0x848000); }

// TG3000_ROUTINE($82:CAE5) sprite_put_rows_c
bool sprite_put_rows_c(void) { return sprite_put_rows(0x37EC, 0x38EC, 0x35EC, 0x37EC, rd16(DP + 0x3A), 0x848080); }

// TG3000_ROUTINE($82:DCEC) object_sprite_kind0
bool object_sprite_kind0(uint16_t x) {
  wr16(DP + 0x24, bus_rd16(0x86AF06 + (uint32_t)x));
  const uint32_t o = rd16(DP + 0x1C);
  uint16_t at = (uint16_t)(rd8(0x8CB3 + o) << 4);
  if(at & 0x0800) at |= 0xF000;
  wr16(DP + 0x20, at);
  wr16(DP + 0x26, (uint16_t)(((rd16(0x8CB4 + o) & 0x0700) << 1) | rd16(DP + 0x26)));
  const uint32_t r = (uint16_t)(rd16(0x0024) - rd16(0x8CB6 + o)) & 0x003E;
  wr16(DP + 0x22, (uint16_t)(bus_rd16(0x84A200 + r) - 0x0040));
  if(sprite_put_rows_c()) return true;
  wr16(DP + 0x22, 0);
  wr16(DP + 0x24, 0xBC30);
  return sprite_put_rows_c();
}

// One list of parts from `base` + *x (bus addresses: $7F:0000 or $86:0000), as
// sprite_parts_list.
static bool sprite_parts_list_at(uint32_t base, uint16_t* x, uint16_t* y, int open) {
  uint16_t w = bus_rd16(base + *x);
  while(w != 0) {
    if(!sprite_part_entries(w, bus_rd16(base + (uint16_t)(*x + 2)), bus_rd16(base + (uint16_t)(*x + 4)), y)) {
      sprite_parts_drain(open);
      return false;
    }
    *x = (uint16_t)(*x + 6);
    w = bus_rd16(base + *x);
  }
  dsp4_objects_list_end();
  return true;
}

// TG3000_ROUTINE($82:DEA8) sprite_parts_stream_rom
bool sprite_parts_stream_rom(uint16_t x) {
  uint16_t y = rd16(DP + 0x84);
  bool full = !sprite_parts_list_at(0x860000, &x, &y, 2);  // the first list's overflow: never run
  if(!full) {
    x = (uint16_t)(x + 2);
    full = !sprite_parts_list_at(0x860000, &x, &y, 1);
  }
  wr16(DP + 0x84, y);
  return full;
}

// car_sprite_head's code with the player's height byte at `height_at` (map-fw-6)
static uint16_t car_sprite_head_at(uint16_t x, uint16_t y, uint32_t height_at) {
  uint16_t h = rd8(height_at);
  if(h & 0x0080) h |= 0xFF00;  // never run
  const uint16_t height = (uint16_t)(h + 0x0033 + rd16(DP + 0x34));
  const uint16_t frame = (uint16_t)(((rd16(0xFAB5 + (uint32_t)y) >> 1) & 0x007E) + rd16(0x39EC + (uint32_t)rd16(DP + 0x14)));
  const uint16_t head[9] = {rd16(0x386A + (uint32_t)x), 0x9000, rd16(0xFAB4 + (uint32_t)y), height, height, 0,
                            rd16(DP + 0x32), bus_rd16(0x83ACEC + (uint32_t)frame), 0};
  const uint16_t answer = dsp4_objects_car(head);  // native
  wr16(DP + 0x2A, answer);
  return answer;
}

// TG3000_ROUTINE($82:D267) car_sprite_head
uint16_t car_sprite_head(uint16_t x, uint16_t y) { return car_sprite_head_at(x, y, 0x0243); }

// TG3000_ROUTINE($82:D863) car_sprite_head2
// car_sprite_head for mode 1's second player: its height byte at $02F6 (record $02B3 + $43); the
// same code byte for byte but for it (and a NOP fewer, its timing).
uint16_t car_sprite_head2(uint16_t x, uint16_t y) { return car_sprite_head_at(x, y, 0x02F6); }

// The object sprite's common setup: D+$24, D+$26's bits, D+$20 (see object_sprite_raised).
static uint32_t object_sprite_setup(uint16_t x) {
  wr16(DP + 0x24, bus_rd16(0x86AF06 + (uint32_t)x));
  const uint32_t o = rd16(DP + 0x1C);
  wr16(DP + 0x26, (uint16_t)(((rd16(0x8CB4 + o) & 0x0700) << 1) | rd16(DP + 0x26)));
  uint16_t at = (uint16_t)(rd8(0x8CB3 + o) << 4);
  if(at & 0x0800) at |= 0xF000;
  wr16(DP + 0x20, at);
  return o;
}

// TG3000_ROUTINE($82:DAFD) object_sprite_raised
bool object_sprite_raised(uint16_t x) {
  wr16(DP + 0x24, bus_rd16(0x86AF06 + (uint32_t)x));
  const uint32_t o = rd16(DP + 0x1C);
  uint16_t at = (uint16_t)(rd8(0x8CB3 + o) << 4);
  if(at & 0x0800) at |= 0xF000;
  wr16(DP + 0x20, at);
  wr16(DP + 0x26, (uint16_t)(((rd16(0x8CB4 + o) & 0x0700) << 1) | rd16(DP + 0x26)));
  const uint16_t lift = (uint16_t)((rd16(0x8CB5 + o) & 0x00F0) >> 1);
  const uint32_t row = (uint16_t)(rd16(0x0024) - rd16(0x8CB6 + o)) & 0x003E;
  wr16(DP + 0x22, (uint16_t)(bus_rd16(0x84A200 + row) - lift - 0x0020));
  return sprite_put_rows_a();
}

// TG3000_ROUTINE($82:DB4D) object_sprite_flat
bool object_sprite_flat(uint16_t x) {
  const uint32_t o = object_sprite_setup(x);
  wr16(DP + 0x22, 0);
  return (rd16(0x8CB5 + o) & 0x0010) ? sprite_put_rows_b() : sprite_put_rows_a();
}

// D+$20 negated, or less $80.
static void sprite_place_negate(void) { wr16(DP + 0x20, (uint16_t)-rd16(DP + 0x20)); }
static void sprite_place_back(void) { wr16(DP + 0x20, (uint16_t)(rd16(DP + 0x20) - 0x0080)); }

// TG3000_ROUTINE($82:DB87) object_sprite_group
bool object_sprite_group(uint16_t x) {
  wr16(DP + 0x24, bus_rd16(0x86AF06 + (uint32_t)x));
  const uint32_t o = rd16(DP + 0x1C);
  wr16(DP + 0x26, (uint16_t)(((rd16(0x8CB4 + o) & 0x0700) << 1) | rd16(DP + 0x26)));
  const uint16_t handler = bus_rd16(0x82DBAA + (uint32_t)((rd16(0x8CB5 + o) & 0x0030) >> 3));
  uint16_t at = (uint16_t)(rd8(0x8CB3 + o) << 4);
  if(at & 0x0800) at |= 0xF000;  // kind 2's: never run
  wr16(DP + 0x20, at);
  wr16(DP + 0x22, 0);
  if(handler == 0xDBF5) {  // kind 1: _a and _b at p, then at -p
    if(sprite_put_rows_a() || sprite_put_rows_b()) return true;
    sprite_place_negate();
    if(sprite_put_rows_a()) return true;
    return sprite_put_rows_b();
  }
  bool (*put)(void) = handler == 0xDC27 ? sprite_put_rows_b : sprite_put_rows_a;
  if(put()) return true;
  sprite_place_negate();
  if(put()) return true;
  sprite_place_back();
  if(put()) return true;
  sprite_place_negate();
  return put();
}

// TG3000_ROUTINE($82:DA48) object_sprite_shadowed
bool object_sprite_shadowed(uint16_t x) {
  wr16(DP + 0x24, bus_rd16(0x86AF06 + (uint32_t)x));
  const uint32_t o = rd16(DP + 0x1C);
  uint16_t at = (uint16_t)(rd8(0x8CB3 + o) << 4);
  if(at & 0x0800) at |= 0xF000;
  wr16(DP + 0x20, at);
  wr16(DP + 0x26, (uint16_t)(((rd16(0x8CB4 + o) & 0x0700) << 1) | rd16(DP + 0x26)));
  const uint32_t r = (uint16_t)(rd16(0x0024) - rd16(0x8CB6 + o)) & 0x003E;
  wr16(DP + 0x22, (uint16_t)(bus_rd16(0x84A200 + r) - 0x0040));
  const bool second_b = (rd16(0x8CB5 + r) & 0x0010) != 0;  // indexed by r, as the original
  if(sprite_put_rows_a()) return true;
  wr16(DP + 0x22, 0);
  wr16(DP + 0x24, 0xBC30);
  return second_b ? sprite_put_rows_b() : sprite_put_rows_a();
}

// TG3000_ROUTINE($81:8527) sprite_part_put
bool sprite_part_put(uint16_t x, uint16_t* y) {
  return !sprite_part_entries(x, (uint16_t)(rd16(DP + 0x32) - 8), rd16(DP + 0x16), y);  // full: never run
}

// TG3000_ROUTINE($81:8487) sprite_bar_put
bool sprite_bar_put(uint16_t length, uint16_t at, uint16_t d32) {
  if(length == 0) {  // both lists ended
    dsp4_objects_list_end();
    dsp4_objects_list_end();
    return false;
  }
  wr16(DP + 0x32, d32);
  const uint16_t saved14 = rd16(DP + 0x14), saved16 = rd16(DP + 0x16);
  wr16(DP + 0x14, (uint16_t)(length | 1));
  wr16(DP + 0x16, (uint16_t)(at - (rd16(DP + 0x14) >> 1)));
  uint16_t y = rd16(DP + 0x84);
  dsp4_objects_list_end();  // the first list
  uint16_t part = 0x20F6;
  for(;;) {
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) - 8));
    if(rd16(DP + 0x14) & 0x8000) break;
    if(sprite_part_put(part, &y)) goto full;
    wr16(DP + 0x16, (uint16_t)(rd16(DP + 0x16) + 8));
    part = 0x20F7;
  }
  wr16(DP + 0x16, (uint16_t)(rd16(DP + 0x14) + rd16(DP + 0x16)));
  if(sprite_part_put(0x60F6, &y)) goto full;
  wr16(DP + 0x16, saved16);
  wr16(DP + 0x14, saved14);
  dsp4_objects_list_end();
  wr16(DP + 0x84, y);
  return false;
full:  // never run: the part's other entries dropped, the list ended
  dsp4_objects_list_end();
  wr16(DP + 0x84, y);
  return true;
}

// TG3000_ROUTINE($85:9ADB) race_grid_setup
void race_grid_setup(void) {
  wr16(DP + 0x18, 0x00B9);
  wr16(DP + 0x1A, 0);
  wr16(DP + 0x1C, 0);
  wr16(DP + 0x16, 0x0040);
  wr16(DP + 0x14, (uint16_t)(rd16(0x019A) - 0x0014));
  const uint16_t variant = rd16(0x03DD) & 0x0003;
  uint16_t ahead = bus_rd8(0x859FA7 + variant);
  wr16(DP + 0x1E, ahead);
  const uint32_t t = (uint16_t)(rd16(0x047B) << 1);
  const uint32_t table = variant == 0 ? 0x859EEB : variant == 1 ? 0x859E8D : 0x859E2F;  // variant 0: never run
  wr16(DP + 0x1E, (uint16_t)(bus_rd16(table + t) + ahead));
  wr16(DP + 0x20, bus_rd16(0x859F49 + t));
  wr16(DP + 0x22, (uint16_t)((rd16(0x0391) & 0xFF00) << 1));
  wr16(DP + 0x24, (uint16_t)((rd16(0x03C0) & 0xFF00) << 1));
  for(uint32_t x = 0, y = 0; y != 0x28; x += 0x35, y += 2) {
    wr16(0xFADD + x, rd16(DP + 0x1C));
    wr16(DP + 0x1C, (uint16_t)(rd16(DP + 0x1C) + 1));
    static const uint16_t cleared[] = {0xFAB5, 0xFAB7, 0xFABD, 0xFABF, 0xFAB9, 0xFABB, 0xFAC5, 0xFADE};
    for(unsigned i = 0; i < sizeof cleared / sizeof cleared[0]; i++) wr16(cleared[i] + x, 0);
    wr16(0xFAD3 + x, 0xFFFF);
    wr16(0xFAE0 + x, rd16(0x019C));
    wr16(0xFAE2 + x, 0x7000);
    wr16(0xFACB + x, 0);
    wr16(DP + 0x18, 0);  // (0 - 5, negative, kept at 0)
    uint16_t lane = rd16(DP + 0x1A);
    wr16(0xFAD1 + x, lane);
    do {
      lane = (uint16_t)(lane + 0x0200);
      if(lane == 0x0E00) lane = 0;
    } while(lane == rd16(DP + 0x22) || lane == rd16(DP + 0x24));
    wr16(DP + 0x1A, lane);
    const uint16_t r = (uint16_t)(rng_next_long(0) & 0x001F);
    wr16(0xFAD7 + x, (uint16_t)(bus_rd16(0x859DDF + y) - r - rd16(DP + 0x1E)));
    wr16(0xFAD9 + x, (uint16_t)(bus_rd16(0x859E07 + y) - rd16(DP + 0x20)));
    uint16_t drift;
    for(;;) {
      drift = rng_next_long(0);
      if((uint16_t)(drift - 0xFFF0) & 0x8000) break;
      if(!((uint16_t)(drift - 0x0010) & 0x8000)) break;
    }
    drift &= 0x81FF;
    if(drift & 0x8000) drift |= 0xFE00;
    wr16(0xFADB + x, drift);
  }
  wr16(0xFAD1, (uint16_t)((rd16(0x0391) & 0xFF00) << 1));
  wr16(0xFB06, (uint16_t)((rd16(0x03C0) & 0xFF00) << 1));
  wr16(DP + 0x16, 0x0040);
  wr16(DP + 0x14, (uint16_t)(rd16(0x019A) - 0x0014));
  for(uint32_t y = 0; y != 0x28; y += 2) {
    const uint32_t x = rd16(0x1E6A + y);
    wr16(0xFAB6 + x, rd16(DP + 0x14));
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 1));
    wr16(0xFABB + x, rd16(DP + 0x16));
    wr16(DP + 0x16, (uint16_t)(rd16(DP + 0x16) ^ 0xFF80));
  }
  wr16(DP + 0x14, 0);
  wr16(DP + 0x16, 0);
  for(uint32_t y = 0; y != 0x28; y += 2) {
    const uint32_t x = rd16(0x1E6A + y);
    wr16(0xFAE6 + x, rd16(DP + 0x14));
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 0x0600));
    wr16(0xFAE8 + x, rd16(DP + 0x16));
    wr16(DP + 0x16, (uint16_t)(rd16(DP + 0x16) + 0x0300));
  }
  wr16(0xFADE, 2);
  wr16(0xFB13, 2);
  wr16(0xFED9, 0xFFFF);
  wr16(0xFEDB, 0x7FFF);
  uint32_t p = (rd16(0xFAB5) | (uint32_t)rd16(0xFAB7) << 16) - 0x4040;
  wr16(0x0225, (uint16_t)p);
  wr16(0x0227, (uint16_t)(p >> 16));
  wr16(0xFAC5, 2);
  p = (rd16(0xFAEA) | (uint32_t)rd16(0xFAEC) << 16) - 0x4040;
  wr16(0x02D8, (uint16_t)p);
  wr16(0x02DA, (uint16_t)(p >> 16));
  wr16(0xFAFA, 4);
  wr16(0x023E, (uint16_t)(rd16(0x0226) - 0x0020));
  wr16(0x02F1, (uint16_t)(rd16(0x02D9) - 0x0020));
  wr16(0xFED9, 0xFFFF);
  wr16(0xFEDB, 0x7FFF);
  wr16(0x1E92, 0x0424);
  wr16(0x1EDE, 0xFFFF);
  wr16(0x1EE2, 0xFFFF);
  race_section_seek_1();
  race_section_seek_2();
  player_segment_step_long();
  player2_segment_step_long();
  wr16(0x1EE6, 0);
  wr16(0x1EE8, 0);
  wr16(0x1EDE, 0xFFFF);
  wr16(0x1EE2, 0xFFFF);
  wr16(0x0204, rd16(0xFAB9));
  wr16(0x0206, rd16(0xFABB));
  wr16(0x02B7, rd16(0xFAB9 + 0x35));
  wr16(0x02B9, rd16(0xFABB + 0x35));
}

// TG3000_ROUTINE($82:8342) race_wrapper_head
// The race wrapper's head (its long entry, after SEI, PHD, PHB and DB = $83), up to the mode's call
// ($82:83B8): NMI and the pads on, HDMA off (its 16-bit STZ $420B), a frame's wait, the IRQ vector
// ($83:8623); $000C-$00FF and $0200-$02FF cleared; the track's settings; $0196 and $019A cleared;
// $7E:4CD9 = 0, $7E:4CDB = $FFFF, then $7E:4CDD-$7E:4CFB cleared. Then the mode's routine by
// $03DC & 3 (0: the race, 2: the VS race) runs.
void race_wrapper_head(void) {
  platform_set_interrupts(0x81);
  video_hdma_enable(0x00);
  wait_frames(1);
  wr16(0x0001, 0x8623);
  wr8(0x0003, 0x83);
  for(uint16_t x = 0x000C; x != 0x0100; x = (uint16_t)(x + 2)) wr16(x, 0);
  for(uint16_t x = 0x0000; x != 0x0100; x = (uint16_t)(x + 2)) wr16((uint16_t)(0x0200 + x), 0);
  track_settings_load();
  wr16(0x0196, 0);
  wr16(0x019A, 0);
  wr16(0x4CD9, 0x0000);
  wr16(0x4CDB, 0xFFFF);
  for(uint16_t x = 0x0020; x != 0; x = (uint16_t)(x - 2)) wr16((uint16_t)(0x4CDB + x), 0);
}

// $82:8428, the race wrapper's mode 0: the setup's pieces, then the race loop ($82:8645) until
// race_frame_rest says the race is over, then its way out. The debug track select (two-race-55)
// ends with a JMP back to race_load: the race again, on the chosen track.
static bool raceRestart;
void race_mode_one(void) {
  for(;;) {
    race_load();
    race_sound();
    race_track_build();
    race_track_start();
    do {
      race_frame_head();
      race_frame_wait();
      race_frame_body();
    } while(!race_frame_rest());
    if(!raceRestart) break;
    raceRestart = false;
  }
  race_end();
}

// TG3000_ROUTINE($82:878A) race_debug_select
// The race left on Select with the INFODATA code on ($03E2 bit 2; two-race-55, from its bytes): a
// track select. $1E94 starts at the track ($047B); each frame the HUD's digits (once $00B8 bit 2 is
// clear, which then sets it); R the next track (past $2E: 0), L the one before (below 0: $2E), X
// shows the number (sound_request, $1E94 | $FF00 at $1000); Select takes it: $047B, a fade-out and
// its wait, the frame's flags' wait, a frame; the race's vectors (NMI $83:838A, IRQ trampoline
// $83:8B8E), $0446-$0458 = $0100, $0302, ... ; a frame. Then the original JMPs to race_load.
static bool pad_take(uint16_t bit) {  // LDA #bit; TRB $000E; BEQ
  const uint16_t p = rd16(0x000E);
  wr16(0x000E, (uint16_t)(p & ~bit));
  return (p & bit) != 0;
}
static void race_debug_select_hud(void) {  // once a frame: $00B8 bit 2 clear (the NMI clears it)
  if(!(rd16(0x00B8) & 0x0004)) {
    race_hud_digits();
    wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0004));
  }
}
// TG3000_ROUTINE($82:8D78) mode1_debug_select
// Mode 1's copy of race_debug_select (two-race-56, from its bytes): mode1_hud_digits; R and L, no X;
// no $03E0 write; after the $0446 table (8-bit, SEP #$30) the bytes $0446 and $0450 swapped, then
// $0447 and $0454; the vectors $0005 = $95BD, $0008 = $8B05; a frame; then the original JMPs to
// mode1_load_head.
static void mode1_debug_select_hud(void) {
  if(!(rd16(0x00B8) & 0x0004)) {
    mode1_hud_digits();
    wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0004));
  }
}
void mode1_debug_select(void) {
  wr16(0x1E94, rd16(0x047B));
  mode1_debug_select_hud();
  for(;;) {
    if(pad_take(0x0010)) {
      wr16(0x1E94, (uint16_t)(rd16(0x1E94) + 1));
      if(!((uint16_t)(rd16(0x1E94) - 0x002F) & 0x8000)) wr16(0x1E94, 0);
    }
    if(pad_take(0x0020)) {
      wr16(0x1E94, (uint16_t)(rd16(0x1E94) - 1));
      if(rd16(0x1E94) & 0x8000) wr16(0x1E94, 0x002E);
    }
    if(pad_take(0x2000)) break;
    mode1_debug_select_hud();  // the next pass's head (as race_debug_select)
    platform_wait_vblank();
  }
  wr16(0x047B, rd16(0x1E94));
  wr16(0x1E94, 0xFFFF);
  wr16(0x0148, 0);
  wr16(0x0146, 0xFF00);
  while(rd16(0x0146) != 0) platform_wait_vblank();
  while(rd16(0x00B8) & 0x0003) platform_wait_vblank();
  wait_frames(1);
  for(uint16_t i = 0; i < 10; i++) wr16((uint16_t)(0x0446 + 2 * i), (uint16_t)(0x0100 + 0x0202 * i));
  uint8_t a = rd8(0x0446), x = rd8(0x0450);
  wr8(0x0450, a);
  wr8(0x0446, x);
  a = rd8(0x0447), x = rd8(0x0454);
  wr8(0x0454, a);
  wr8(0x0447, x);
  wr16(0x0005, 0x95BD);  // (after SEI)
  wr16(0x0008, 0x8B05);
  wait_frames(1);
}

void race_debug_select(void) {
  wr16(0x1E94, rd16(0x047B));
  race_debug_select_hud();
  for(;;) {
    if(pad_take(0x0010)) {
      wr16(0x1E94, (uint16_t)(rd16(0x1E94) + 1));
      if(!((uint16_t)(rd16(0x1E94) - 0x002F) & 0x8000)) wr16(0x1E94, 0);
    }
    if(pad_take(0x0020)) {
      wr16(0x1E94, (uint16_t)(rd16(0x1E94) - 1));
      if(rd16(0x1E94) & 0x8000) wr16(0x1E94, 0x002E);
    }
    if(pad_take(0x0040)) sound_request((uint16_t)(rd16(0x1E94) | 0xFF00), 0x1000);
    if(pad_take(0x2000)) break;
    race_debug_select_hud();  // the next pass's head
    // the original polls: the pads and $00B8 change at the NMI, which lands in the pad tests
    // (most of a pass): that pass's tests see the new pads, the next pass draws the HUD
    platform_wait_vblank();
  }
  wr16(0x047B, rd16(0x1E94));
  wr16(0x1E94, 0xFFFF);
  wr16(0x0148, 0);
  wr16(0x0146, 0xFF00);
  wr16(0x03E0, 0xFFFF);
  while(rd16(0x0146) != 0) platform_wait_vblank();
  while(rd16(0x00B8) & 0x0003) platform_wait_vblank();
  wait_frames(1);
  wr8(0x0007, 0x83);  // (after SEI)
  wr16(0x0005, 0x8B8E);
  wr16(0x0008, 0x838A);
  for(uint16_t i = 0; i < 10; i++) wr16((uint16_t)(0x0446 + 2 * i), (uint16_t)(0x0100 + 0x0202 * i));
  wait_frames(1);
}

// $82:8342 whole: the mode's routine from the table at $82:8418 (three entries).
void race_wrapper(void) {
  race_wrapper_head();
  switch(rd16(0x03DC) & 3) {
  case 0: race_mode_one(); break;
  case 2: race_mode_vs(); break;
  case 1: race_mode_1(); break;  // (map-fw-29)
  default: tg3000_unported("$82:8418: the race wrapper's mode 3 (past its table)"); break;
  }
  race_wrapper_tail();
}

// TG3000_ROUTINE($82:83BB) race_wrapper_tail
// The race wrapper after the mode's routine, up to its PLB, PLD and RTL ($82:8415): the two
// players' places kept ($03AB, $03DA); a frame's wait; the race's counters and requests cleared;
// the menus' vectors (NMI $80:8934, IRQ $80:8807, its trampoline $80:89B2).
void race_wrapper_tail(void) {
  wr16(0x03AB, rd16(0x027C));
  wr16(0x03DA, rd16(0x032F));
  wait_frames(1);
  static const uint16_t zero[] = {0x0026, 0x0196, 0x0198, 0x019A, 0x002A, 0x0028, 0x01FB, 0x01FC, 0x02FB, 0x02FC,
                                  0x1B24, 0x1B26};
  for(unsigned i = 0; i < sizeof zero / sizeof zero[0]; i++) wr16(zero[i], 0);
  wr16(0x0008, 0x8934);
  wr16(0x0001, 0x8807);
  wr8(0x0003, 0x80);
  wr16(0x0005, 0x89B2);
  wr8(0x0007, 0x80);
}

// TG3000_ROUTINE($82:8428) race_load
// The race setup's first piece, entered from the race wrapper's mode table ($82:8418, mode 0), up to
// the test of $047C at $82:854B: the screen image; the race's interrupt vectors (NMI $83:838A,
// IRQ $85:8377, its trampoline $85:95BD); the fixed colour; the track's settings and tiles;
// race_state_reset; $7E:FAFA cleared and two bits of $7E:FB13; 13 bytes from $85:8AAE to
// $7E:4CCC; the track's segments; the graphics (the car's by $01E4) unpacked to VRAM and to
// $7F:0000; the track's sky row; the blocks, the backdrop, the HUD rows; 32 colours from
// $8D:8B70; the HUD's tiles. The rest of the setup waits on the sound loader (not ported).
void race_load(void) {
  video_load_screen_long(0x8396DD);
  wr16(0x0008, 0x838A);
  wr16(0x0005, 0x95BD);
  wr8(0x0007, 0x85);
  wr16(0x0001, 0x8377);
  wr8(0x0003, 0x85);
  video_set_fixed_color(0x25);
  video_set_fixed_color(0x4B);
  video_set_fixed_color(0x8A);
  track_settings_load();
  track_tiles_load(rd16(0x047B));
  race_state_reset();
  wr16(0xFAFA, 0);
  wr16(0xFB13, (uint16_t)(rd16(0xFB13) & 0xFF7D));
  for(int i = 0; i < 13; i++) wr8((uint16_t)(0x4CCC + i), bus_rd8(0x858AAE + (uint32_t)i));
  track_segments_load(DP);
  decompress_to_vram(DP, 0x8F, 0x85F5, 0x5AC0);
  const uint16_t car = rd16(0x01E4);
  if(car & 0x8000) decompress_to_vram(DP, 0x9D, 0x9F2A, 0x0000);
  else if(car != 0) decompress_to_vram(DP, 0x9C, 0xA04F, 0x0000);
  else decompress_to_vram(DP, 0x9C, 0x9093, 0x0000);
  uint16_t end;
  decompress(DP, 0x87, 0x8B3D, 0x7F, 0x0000, &end);
  wr16(0x10078, bus_rd16(0x83A484 + (uint32_t)(uint16_t)(rd16(0x1F06) << 1)));
  tile_block_5x5(0x30F4);
  wr16(DP + 0x14, 0x007F);  // (the uploads' bank, kept in D+$14 as the original does)
  upload_vram_now(0x7C00, 0x7F, 0x0000, 0x0700);
  track_backdrop_load(DP);
  track_block_triple(DP);
  wr16(DP + 0x14, 0x007E);
  upload_vram_now(0x57A0, 0x7E, 0x217C, 0x0190);
  wr16(DP + 0x14, 0x007E);
  upload_vram_now(0x5868, 0x7E, 0x217C, 0x0190);
  upload_cgram_now(0x00, 0x8D, 0x8B70, 0x0040);
  decompress_to_vram(DP, 0x99, 0xB3D5, 0x0EE0);
}

// TG3000_ROUTINE($82:854B) race_sound
void race_sound(void) {
  if(rd16(0x047C) & 0x8000) return;
  wait_03e0();
  sound_load_race(DP);
  wr8(SOUND_VOLUME, 0x7F);
  wr8(0x045F, (uint8_t)(((rd8(0x03DD) & 0x04) >> 2) ^ 1));
}

// TG3000_ROUTINE($82:856D) race_track_build
// The race setup's piece after the sound loader, up to its first wait ($82:85D6): the clocks and
// counters cleared (D = $0100: $3E and $013E both; the overlapping words at $005A-$0060 in the
// original's order); the map, the track and its objects, the HUD's markers.
void race_track_build(void) {
  wr16(0x002E, 0x0010);
  wr16(0x0030, 0x0000);
  wr16(0x0212, 0);
  wr16(0x02C5, 0);
  wr16(0x003E, 0);
  wr16(0x0040, 0);
  wr16(DP + 0x3E, 0);
  wr16(DP + 0x40, 0);
  wr16(0x005A, 0);
  wr16(0x005C, 0);
  wr16(0x005D, 0);
  wr16(0x005F, 0);
  wr16(0x0235, 0xFFFF);
  wr16(0x02E8, 0xFFFF);
  wr16(0x0060, 3);
  wr16(0x0062, 3);
  wr16(0x0142, 0x000C);
  wr16(0x0144, 0x000B);
  static const uint8_t dp_words[] = {0x5A, 0x0D, 0x4C, 0x4E, 0x50, 0x52, 0x54, 0x56, 0x58};
  for(unsigned i = 0; i < sizeof dp_words; i++) wr16((uint16_t)(DP + dp_words[i]), 0);
  uint16_t end;
  track_map_load(DP, &end);
  track_setup_load();
  track_rows_build();
  track_objects_stream();
  hud_markers_write();
}

// TG3000_ROUTINE($82:85D6) race_track_start
// The setup's rest, up to the race loop ($82:8645): a frame's wait; the sizes of DMA slots 1-3
// cleared; the race's vectors (NMI $83:83CE); the road's first frame; the fade in and the
// countdown's start; another frame's wait; the announcement; the interrupts on (CLI); the
// player's message (the demo's $43: never run, decoded from the ROM).
void race_track_start(void) {
  race_track_start_head();
  race_road_frame_alt();
  race_track_start_tail();
}

// (race_track_start's row runs this head alone, up to the JSL to race_road_frame_alt, $82:8608:
// dsp4-01t, the road's first frame on an unknown rounding)
void race_track_start_head(void) {
  wait_frames(1);
  dma_stream_size(1, 0);
  dma_stream_size(2, 0);
  dma_stream_size(3, 0);
  wr16(0x0008, 0x83CE);
  wr16(0x0001, 0x8377);
  wr16(0x0005, 0x95BD);
  wr8(0x0003, 0x85);
  wr8(0x0007, 0x85);
  road_rows_build_call();
}

// TG3000_ROUTINE($82:860C) race_track_start_tail
// After the road's first frame: the fade in and the countdown's start; a frame's wait; the
// announcement; the interrupts on (CLI); the player's message.
void race_track_start_tail(void) {
  wr16(0x0148, 0x0F00);
  wr16(0x0146, 0x0080);
  wr16(0x1ECE, 0x8001);
  wr16(0x00BA, 0);
  wr16(0x1E9E, 1);
  wait_frames(1);
  sound_request(0x0012, 0x4000);  // then CLI
  wr16(0x0233, (rd16(0x047C) & 0x8000) ? 0x0043 : 0x003D);
}

// The race setup's track piece whole ($82:856D up to the race loop).
void race_track(void) {
  race_track_build();
  race_track_start();
}

// TG3000_ROUTINE($82:8645) race_frame_head
// The race loop's head, up to its wait ($82:8656): the countdown, the player's frame, the other
// cars' frame, the speed and band words.
void race_frame_head(void) {
  race_countdown();
  player1_frame();
  race_cars_frame();
  engine_sound_update();
}

// TG3000_ROUTINE($82:8656) race_frame_wait
// The race loop's wait: until the NMI has taken the last frame ($00B8 bit 0 cleared).
void race_frame_wait(void) {
  while(rd16(0x00B8) & 0x0001) platform_wait_vblank();
}

// TG3000_ROUTINE($82:865B) race_frame_body
// The race loop's body after its wait, up to the frame drawn ($82:867B): the player's segment, the
// road's rows and shift, the places; the HUD's digits once per drawn frame; the frame drawn.
void race_frame_body(void) {
  player_segment_step();
  road_rows_build_call();
  road_shift_frame_call();
  race_positions_update();
  if(!(rd16(0x00B8) & 0x0004)) {
    race_hud_digits();
    wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0004));
  }
  race_frame_draw();
}

// TG3000_ROUTINE($82:867B) race_frame_rest
// The race loop's rest, up to the jump back ($82:8773): the frame flagged for the NMI; the frames
// it took kept ($1E9E); the demo's end on any button (never run),
// the Start button's pause, the Select button's way out (never run: a trap, $82:878A); after the
// race (bit 2 of $0244, or $1F08 at 10), the cars' places kept for the results and the fade out.
// Returns true when the loop ends (the fade done: $82:8776).
static bool raceQuit;  // two-race-33: the pause quit (L and R): the loop leaves at $82:877F

bool race_frame_rest(void) {
  wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0001));
  const uint16_t frames = rd16(0x00BA);
  if(rd16(0x047C) & 0x8000) {  // the demo: any button ends it (never run)
    if((rd16(0x000C) | rd16(0x0010) | rd16(0x0014) | rd16(0x0018)) & 0xFFF0) {
      wr16(0x047D, (uint16_t)(rd16(0x047D) & ~0x007F));
      wr16(0x0148, 0);
      wr16(0x0146, 0xFF80);
    }
  } else {
    const bool start = (rd16(0x000E) & 0x1000) != 0;
    wr16(0x000E, (uint16_t)(rd16(0x000E) & ~0x1000));
    // two-race-33: the pause's L and R quit pops its return address and jumps to $82:877F,
    // race_end past race_order_sort: the loop ends here
    if(start && rd16(0x014A) == 0x0F00 && race_pause()) {
      raceQuit = true;
      return true;
    }
  }
  if(rd16(0x03E2) & 0x0004) {
    const bool select = (rd16(0x000E) & 0x2000) != 0;
    wr16(0x000E, (uint16_t)(rd16(0x000E) & ~0x2000));
    if(select) {  // two-race-55: the debug track select, then the race again (race_mode_one)
      race_debug_select();
      raceRestart = true;
      return true;
    }
  }
  wr16(0x00BA, 0);
  wr16(0x1E9E, frames);
  if((rd16(0x0244) & 0x0004) || rd16(0x1F08) >= 0x000A) {  // the race over
    uint16_t t = rd16(0x1ED0);
    if(t == 0) {
      if(!(rd16(0x0244) & 0x0004)) wr16(0x0233, 0x003C);  // (never run)
      for(uint32_t y = 0, x = 0; y < 0x28; y += 2, x += 0x35) {
        wr16(0x6991 + y, rd16(0xFAB5 + x));
        wr16(0x69B9 + y, rd16(0xFAB7 + x));
        wr16(0x69E1 + y, rd16(0xFAD3 + x));
        wr16(0x6A09 + y, rd16(0xFADE + x));
      }
      wr16(0x6A31, rd16(0x1F08));
      t = 0x7F10;
      wr16(0x1ED0, t);
    }
    if(!(t & 0x8000)) {
      t = (uint16_t)(rd16(0x1ED0) + rd16(0x1E9E));
      wr16(0x1ED0, t);
      if(t & 0x8000) {
        wr16(0x0148, 0);
        wr16(0x0146, 0xFF80);
        if(!(rd16(0x047C) & 0x8000)) wr16(0x03E0, 0xFFFF);
      }
    }
  }
  platform_frame_overrun();  // (port request AI: the NMI that lands inside the frame on the console)
  return rd16(0x0146) == 0 && !(rd16(0x014A) & 0x0F00);
}

// TG3000_ROUTINE($82:8776) race_end
// The race loop's way out: the cars ordered for the results (not in the demo), HDMA off and the
// interrupts off (SEI), a frame's wait; the race setup returns.
void race_end(void) {
  const bool quit = raceQuit;  // (two-race-33: the pause quit enters at $82:877F: no results' order)
  raceQuit = false;
  if(!quit && !(rd16(0x047C) & 0x8000)) {
    uint16_t x, y;
    race_order_sort(&x, &y);
  }
  video_hdma_enable(0x00);  // (its 16-bit STZ $420B: no DMA kicked, and HDMA off)
  wait_frames(1);  // (after SEI)
}

// TG3000_ROUTINE($82:A28B) race_state_reset
void race_state_reset(void) {
  wr16(0x00B4, 0);
  wr16(0x00B6, 0);
  wr16(0x00B8, 0);
  wr16(0x028B, 0x0040);
  wr16(0x028D, 0xFFC0);
  if((rd16(0x03DC) & 0x0030) != 0x0030) {
    wr16(0x03C2, rd16(0x0393));
    wr16(0x03C4, rd16(0x0395));
    if((rd16(0x0393) & 0x00FF) != 0x0005) wr16(0x03C2, (uint16_t)(rd16(0x03C2) + 1));
  }
  wr16(0x1ED0, 0);
  wr16(0x025C, 0);
  wr16(0x030F, 0);
  wr16(0x027C, 0x001C);
  wr16(0x032F, 0x001C);
  wr16(0x1F18, 0xFFFF);
  wr16(0x1F1A, 0xFFFF);
  wr16(0x1F24, 0xFFFF);
  wr16(0x1F26, 0xFFFF);
  wr16(0x0216, 0);
  wr16(0x0218, 0);
  wr16(0x02C9, 0);
  wr16(0x02CB, 0);
  wr16(0x0278, 0);
  wr16(0x027A, 0);
  wr16(0x032B, 0);
  wr16(0x032D, 0);
  wr16(0x0253, 0);
  wr16(0x0306, 0);
  wr16(0x0223, 0);
  wr16(0x02D6, 0);
  wr16(0x0285, 0);
  wr16(0x0338, 0);
  wr16(0x1F08, 0);
  wr16(0x1F0A, 0);
  wr16(0x1F0C, 0);
  wr16(0x4E3D, 0x0000);
  wr16(0x4E3F, 0x0000);
  wr16(0x4E41, 0x0000);
  wr16(0x4E43, 0x0000);
  wr16(0x0233, 0x0001);
  wr16(0x02E6, 0x0001);
  wr16(0x0295, 0x0001);
  wr16(0x0348, 0x0001);
  wr16(0x1F0E, 0);
  wr16(0x1F10, 0);
  wr16(0x1F12, 0);
  wr16(0x1F14, 0);
  wr16(0x0231, 0);
  wr16(0x02E4, 0);
  wr16(0x0258, 0x0028);
  wr16(0x030B, 0x0028);
  wr16(0x0256, 0xFFFF);
  wr16(0x0309, 0xFFFF);
  wr16(0x025A, 0);
  wr16(0x030D, 0);
  wr16(0x1F32, (uint16_t)(rd16(0x1F32) & ~0x00FF));
  wr16(0x1E94, 0x8000);
  wr16(0x1ECE, 0);
  wr16(0x021F, 0);
  wr16(0x02D2, 0);
  wr16(0x0244, 0x0001);
  wr16(0x02F7, 0x0001);
  wr16(0x0221, 0);
  wr16(0x02D4, 0);
  wr16(0x021A, 0);
  wr16(0x02CD, 0);
  wr16(0x0212, 0);
  wr16(0x0214, 0);
  wr16(0x02C5, 0);
  wr16(0x02C7, 0);
  wr16(0x1E5E, 0);
  wr16(0x1E62, 0);
  wr16(0x1E60, 0);
  wr16(0x1E64, 0);
  wr16(0x1E54, 0);
  wr16(0x1E5A, 0);
  wr16(0x023A, 0x0300);
  wr16(0x02ED, 0x0300);
  wr16(0x00E8, 0x000C);
  wr16(0x00E6, 0x0008);
  wr16(0x00E4, 0x0004);
  wr16(0x00E0, 0x0000);
  wr16(0x1E2E, 0x06C2);
  wr16(0x1E32, 0x06E0);
  wr16(0x1E36, 0x06FE);
  wr16(0x1E3A, 0x071C);
  wr16(0x1E30, 0x073A);
  wr16(0x1E34, 0x0758);
  wr16(0x1E38, 0x0776);
  wr16(0x1E3C, 0x0794);
  wr16(0x00BE, 0);
  wr16(0x00C0, 0);
  wr16(0x00BC, 0);
  wr16(0x0486, 0);
  wr16(0x00C4, 0);
  wr16(0x00C6, 0);
  wr16(0x00C2, 0);
  wr16(0x050E, 0);
  wr16(0x0176, 0);
  wr16(0x017A, 0);
  wr16(0x0208, 0);
  wr16(0x02BB, 0);
  wr16(0x026A, 0);
  wr16(0x031D, 0);
  wr16(0x0200, 0);
  wr16(0x0202, 0);
  wr16(0x02B3, 0);
  wr16(0x02B5, 0);
  wr16(0x0262, 0);
  wr16(0x0264, 0);
  wr16(0x0315, 0);
  wr16(0x0317, 0);
  wr16(0x023E, 0);
  wr16(0x02F1, 0);
  wr16(0x0210, 0);
  wr16(0x02C3, 0);
  wr16(0x0272, 0);
  wr16(0x0325, 0);
  wr16(0x0225, 0);
  wr16(0x0227, 0);
  wr16(0x02D8, 0);
  wr16(0x02DA, 0);
  wr16(0x0242, 0);
  wr16(0x02F5, 0);
  wr16(0x027E, 0x8000);
  wr16(0x0331, 0x8000);
  // 8-bit stores
  wr8(0x024E, 0x04);
  wr8(0x0301, 0x04);
  wr8(0x024F, 0);
  wr8(0x0302, 0);
  wr8(0x0251, 0x04);
  wr8(0x0304, 0x04);
  wr8(0x0252, 0x04);
  wr8(0x0305, 0x04);
  wr8(0x0250, 0x96);
  wr8(0x0303, 0x96);
  wr8(0x0280, 0);
  wr8(0x0333, 0);
  wr16(0x014C, 0);
  wr16(0x014E, 0);
  wr16(0x025C, rd8(0x024E));
  wr16(0x030F, rd8(0x0301));
  wr16(0x0240, 0);
  wr16(0x02F3, 0);
  wr16(0x003E, 0);
  wr16(0x0040, 0);
  wr16(0x00FE, 0);
  wr16(0x0100, 0);
  wr16(0x01A0, 0);
  wr16(0x01A2, 0);
  wr16(0x01A4, 0);
  wr16(0x01A6, 0);
  wr16(0x1E02, 0);
  wr16(0x1E0A, 0);
  wr16(0x0204, 0);
  wr16(0x0206, 0);
  wr16(0x02B7, 0);
  wr16(0x02B9, 0);
  wr16(0x020A, 0);
  wr16(0x02BD, 0);
  wr16(0x020C, 0);
  wr16(0x02BF, 0);
  static const uint16_t tables[] = {0x272C, 0x282C, 0x2B2C, 0x2C2C, 0x292C, 0x2A2C, 0x2D2C, 0x2E2C};
  for(uint32_t x = 0; x < 8; x += 2)
    for(unsigned i = 0; i < sizeof tables / sizeof tables[0]; i++) wr16(tables[i] + x, 0x18A6);
  // the colour offsets: each 5-bit channel less 6, 7, 8
  uint16_t v = rd16(0x6A33);
  wr16(0x4E55, (uint16_t)(((v & 0x001F) - 6) | 0x0020));
  wr16(0x4E57, (uint16_t)((((v & 0x03E0) >> 5) - 7) | 0x0040));
  wr16(0x4E59, (uint16_t)((((v & 0x7C00) >> 10) - 8) | 0x0080));
  v = rd16(0x6B33);
  wr16(0x4E5B, (uint16_t)((v & 0x001F) - 6));
  wr16(0x4E5D, (uint16_t)(((v & 0x03E0) >> 5) - 7));
  wr16(0x4E5F, (uint16_t)(((v & 0x7C00) >> 10) - 8));
  for(uint32_t y = 0; y < 0x14; y++)  // the cars' order: their record offsets
    wr16(0x1E6A + 2 * y, (uint16_t)dsp4_multiply((int16_t)rd8(0x0446 + y), 0x0035));
  race_grid_setup();
  wr16(0x00EA, 0xA411);
  for(uint32_t i = 0; i < 0x11; i++) wr8(0x4CCC + i, bus_rd8(0x83A411 + i));
  uint16_t at = (uint16_t)((uint16_t)dsp4_multiply(0x001E, (int16_t)rd8(0x0392)) + 0xA118);
  for(uint32_t i = 0; i < 0x1E; i++) wr8(0x2140 + i, bus_rd8(0x850000 + (uint32_t)(uint16_t)(at + i)));
  at = (uint16_t)((uint16_t)dsp4_multiply(0x001E, (int16_t)rd8(0x03C1)) + 0xA118);
  for(uint32_t i = 0; i < 0x1E; i++) wr8(0x215E + i, bus_rd8(0x850000 + (uint32_t)(uint16_t)(at + i)));
  track_palettes_load(DP);
  wr16(0x1E66, 0);
  wr16(0x1E68, 0);
  for(uint32_t i = 0; i < 0x28; i++) {
    const uint16_t w = bus_rd16(0x97A2B8 + 2 * i);
    for(uint32_t k = 0; k < 8; k += 2) wr16(0x2000 + 8 * i + k, w);
  }
  wr16(DP + 0x14, 0);
  for(uint32_t x = 0x14; x != 0; x -= 2) wr16(0x0444 + x, 0xFFFF);
}

// Object `y`'s track event (kind: its +1 byte), by its handler in the table at $82:819E: the
// first road's track_event_set/_clear/_20c7/_place_only, the second road's track_event2_* (map-fw-19:
// $82:EA93, $82:EAFE and the second road's run in mode 1).
static void track_event_run(uint16_t kind, uint16_t y) {
  const uint16_t handler = bus_rd16(0x82819E + 2u * kind);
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
        if(bus_rd16(0x82E261 + (uint32_t)bus_rd16(0x84000A + seg)) == 0xE265) {  // a flat shape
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
static uint16_t road_object_spawn_view2(uint32_t x, uint16_t y, uint16_t kind2, uint32_t table, uint32_t field, uint16_t base) {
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

// TG3000_ROUTINE($82:E503) mode1_road_rows_view2
// road_rows_build for mode 1's bottom view: player 2's record ($02B3..), its tables ($406C..
// $45AC, the race's + $580), its cursors D+$A4/$A6, $1EE8/$1EE2/$1EE4 for $1EE6/$1EDE/$1EE0,
// $1E68 for $1E66, $1E20 for $1E1E, the handler table $82:826E (= $819E + 2 * $68); the road kind's $0A check absent.
void mode1_road_rows_view2(void) {
  // the road's sideways place $01D2 over the rows crossed ($7E:406E, by DSP-4 products)
  uint32_t x = (uint16_t)((uint16_t)(rd16(0x02F1) + rd16(0x1EE8)) << 1) & 0x003E;
  uint16_t crossed = (uint16_t)(rd16(0x02D9) - rd16(0x02F1));
  if(crossed != 0) {
    const uint16_t back = (uint16_t)(0 - rd16(0x02EF));
    uint32_t p = (uint32_t)dsp4_multiply((int16_t)((back >> 8) & 0x00FF), (int16_t)rd16(0x406E + x));
    wr16(DP + 0x14, (uint16_t)((p << 8) & 0xFF00));
    wr16(DP + 0x16, (uint16_t)((p >> 8) & 0x00FF));
    uint16_t a = (uint16_t)(p >> 8);
    wr16(0x01D2, a);
    x += 2;
    if(--crossed != 0) {
      uint32_t c = rd16(0x02EF) == 0;  // the carry of the SBC above
      do {
        const uint32_t sum = (uint32_t)a + rd16(0x406E + x) + c;
        a = (uint16_t)sum;
        c = sum >> 16;
        x += 2;
      } while(--crossed != 0);
      wr16(0x01D2, a);
    }
    p = (uint32_t)dsp4_multiply((int16_t)(uint16_t)((rd16(0x02D7) & 0xFF00) >> 1), (int16_t)(uint16_t)(rd16(0x406E + x) << 1));
    wr16(0x01D2, (uint16_t)((uint16_t)(p >> 16) + rd16(0x01D2)));
  } else {
    const uint32_t p = (uint32_t)dsp4_multiply((int16_t)(uint16_t)((uint16_t)((rd16(0x02D7) & 0xFF00) - rd16(0x02EF)) >> 1),
                                               (int16_t)(uint16_t)(rd16(0x406E + x) << 1));
    wr16(0x01D2, (uint16_t)(p >> 16));
  }
  uint16_t row = (uint16_t)(rd16(0x02F1) + 0x0020 + rd16(0x1EE8));
  if(row >= rd16(0x019A)) row = (uint16_t)(row - rd16(0x019A));
  wr16(DP + 0x16, row);
  wr16(0x02EF, (uint16_t)(rd16(0x02D7) & 0xFF00));
  const uint16_t rows = (uint16_t)(rd16(0x02D9) - rd16(0x02F1));
  if(rows != 0) {
    wr16(DP + 0x14, rows);
    wr16(0x02F3, (uint16_t)(rows + rd16(0x02F3)));
    wr16(DP + 0x22, rd16(0x1EE2));
    x = (uint16_t)(rd16(0x02F1) << 1) & 0x003E;
    wr16(0x1F02, (uint16_t)(rd16(0x43EE + x) - rd16(0x43EC + x)));
    wr16(0x1F04, (uint16_t)(rd16(0x436E + x) - rd16(0x436C + x)));
    // each new row of the road (D+$14 of them), at row D+$16
    do {
      if(rd16(DP + 0x16) >= rd16(DP + 0x22)) {  // the armed jump: the rows past it
        wr16(DP + 0x16, (uint16_t)(rd16(DP + 0x16) + rd16(0x1EE4)));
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
      wr16(0x406C + y, bus_rd16(0x850000 + at));
      wr16(0x40AC + y, bus_rd16(0x850000 + at));
      at = (uint16_t)(rd16(DP + 0x1C) + bus_rd16(0x840002 + entry));
      const uint16_t up = (uint16_t)(bus_rd16(0x850000 + at) - rd16(0x1E20));
      wr16(0x40EC + y, up);
      wr16(0x412C + y, up);
      if((y & 0x0006) == 0x0006) wr16(0x1E20, bus_rd16(0x850000 + at));
      uint16_t a = (y & 0x0002) ? (uint16_t)(rd16(DP + 0x1C) | 0x0001) : rd16(DP + 0x1C);
      a = (uint16_t)(a << 1);
      if(!(a & 0x0040)) at = (uint16_t)(a + bus_rd16(0x840006 + entry));
      else at = (uint16_t)((a & 0x003F) + bus_rd16(0x840008 + entry));
      wr16(0x426C + y, rd16(0x5391 + at));
      wr16(0x42AC + y, rd16(0x5391 + at));
      // the list at $85:(+4): pairs of (value, limit), the value of the first whose limit reaches
      // the row ($82:E6CE; two-race-16: its next pairs, $E6DB-$E6EF, incbin, decoded from its
      // bytes: two pairs a pass, X += 8, the 16-bit X wrapping)
      uint16_t list = bus_rd16(0x840004 + entry);
      uint16_t v;
      for(uint32_t pass = 0;; pass++) {
        if(pass == 0x2000) tg3000_unported("$82:E6EE: mode 1's road rows (view 2): a row list with no limit reaching the row (the original never ends)");
        v = bus_rd16(0x850000 + (uint32_t)list);
        if(bus_rd16(0x850002 + (uint32_t)list) >= rd16(DP + 0x1A)) break;
        v = bus_rd16(0x850004 + (uint32_t)list);
        if(bus_rd16(0x850006 + (uint32_t)list) >= rd16(DP + 0x1A)) break;
        list = (uint16_t)(list + 8);
      }
      wr16(0x416C + y, v);
      wr16(0x41AC + y, v);
      wr16(0x42EC + y, 0);
      wr16(0x432C + y, 0);
      uint32_t seg = (uint16_t)(rd16(DP + 0x9C) + rd16(DP + 0xA6));
      if(rd16(DP + 0x16) < bus_rd16(0x840000 + seg)) {  // before the segment
        if((uint16_t)(rd16(DP + 0x16) + 1) == rd16(DP + 0x22) && (rd16(0x1E68) & 0x8000)) {
          wr16(0x42EC + y, 0x8002);
          wr16(0x432C + y, 0x8002);
        }
        const uint16_t edge = (uint16_t)(((rd16(DP + 0x16) & 0x0007) << 3) + rd16(0x1F0C));
        wr16(0x456C + y, edge);
        wr16(0x45AC + y, edge);
        goto flat;
      }
      // a row in a segment (two-race-14: real play runs it, the 60k movie on the firmware; the listing
      // decodes it since map-fw-1, and this follows it; its shapes other than $E7CF and a negative
      // curve, $E7D4, are not in the listing: traps below)
      uint16_t diff = (uint16_t)(rd16(DP + 0x16) - bus_rd16(0x840000 + seg));
      while(diff >= 0x0040) {  // past the segment's end: the next ones
        const uint16_t f = (uint16_t)(0x0008 | rd16(0x42EC + y));
        wr16(0x42EC + y, f);
        wr16(0x432C + y, f);
        wr16(0x456C + y, rd16(0x426A + y));
        wr16(0x45AC + y, rd16(0x426A + y));
        wr16(DP + 0xA6, (uint16_t)(rd16(DP + 0xA6) + 0x0014));
        if(!(rd16(0x1E68) & 0x8000)) {
          wr16(0x1EE8, bus_rd16(0x840010 + seg));
          wr16(DP + 0x16, (uint16_t)(rd16(0x1EE8) + rd16(DP + 0x16)));
        }
        seg = (uint16_t)(rd16(DP + 0x9C) + rd16(DP + 0xA6));
        if(rd16(DP + 0x16) < bus_rd16(0x840000 + seg)) goto flat;
        diff = (uint16_t)(rd16(DP + 0x16) - bus_rd16(0x840000 + seg));
      }
      if(diff == 0x003E && (rd16(0x1E68) & 0x8000)) {
        wr16(0x42EC + y, 0x8001);
        wr16(0x432C + y, 0x8001);
      }
      {
        const uint16_t d1e = (uint16_t)(diff << 1);
        wr16(DP + 0x1E, d1e);
        wr16(DP + 0x20, (uint16_t)seg);
        at = (uint16_t)(d1e + bus_rd16(0x840004 + seg));
        wr16(0x436C + y, bus_rd16(0x850000 + at));
        wr16(0x43AC + y, bus_rd16(0x850000 + at));
        at = (uint16_t)(d1e + bus_rd16(0x840006 + seg));
        wr16(0x43EC + y, bus_rd16(0x850000 + at));
        wr16(0x442C + y, bus_rd16(0x850000 + at));
        // $E7B4: JMP ($E7B7,x), the shape's handler: $E7CF (the curve's sign) or (two-race-43, from its
        // bytes) $E7BB, a flat shape: $41EC/$422C = $FF00 and $44EC/$452C = $0100, then the join
        const uint16_t shape = bus_rd16(0x82E7B7 + (uint32_t)bus_rd16(0x84000A + seg));
        if(shape != 0xE7CF && shape != 0xE7BB)
          tg3000_unported("$82:E7B4: mode 1's road rows (view 2): a shape past its table");
        if(shape == 0xE7BB) {
          wr16(0x41EC + y, 0xFF00);
          wr16(0x422C + y, 0xFF00);
          wr16(0x44EC + y, 0x0100);
          wr16(0x452C + y, 0x0100);
        } else if(rd16(0x436C + y) & 0x8000) {  // port request AB: a negative curve ($82:E7D4; the title's mode 1 demo)
          const uint16_t e = (uint16_t)((rd16(0x436C + y) >> 1) | 0x8000);  // SEC, ROR: its half, signed
          wr16(0x41EC + y, e);
          wr16(0x422C + y, e);
          wr16(0x44EC + y, 0x3FFF);
          wr16(0x452C + y, 0x3FFF);
        } else {
          const uint16_t e = (uint16_t)(rd16(0x436C + y) >> 1);
          wr16(0x44EC + y, e);
          wr16(0x452C + y, e);
          wr16(0x41EC + y, 0xC001);
          wr16(0x422C + y, 0xC001);
        }
        uint32_t s2 = rd16(DP + 0x20);
        uint16_t b = d1e;
        if(b >= 0x0040) {
          b = (uint16_t)(b - 0x0040);
          s2 += 2;
        }
        at = (uint16_t)(b + bus_rd16(0x84000C + s2));
        wr16(0x456C + y, rd16(0x5391 + at));
        wr16(0x45AC + y, rd16(0x5391 + at));
        goto event;
      }
    flat:  // $E82B: no curve, the edges at the events' places
      wr16(0x436C + y, 0);
      wr16(0x43AC + y, 0);
      wr16(0x43EC + y, 0);
      wr16(0x442C + y, 0);
      wr16(0x41EC + y, rd16(0x1F12));
      wr16(0x422C + y, rd16(0x1F12));
      wr16(0x44EC + y, rd16(0x1F14));
      wr16(0x452C + y, rd16(0x1F14));
    event: {
        const uint16_t obj = (uint16_t)(rd16(DP + 0x16) << 2);
        const uint16_t kind = rd8(0x8CB4 + (uint32_t)obj);
        // JSR ($826E,x): $82:826E = $82:819E + 2 * $68, so track_event_run's table at kind + $68
        // (map-fw-15: mode 1's own table has kinds 0-$68; past it the original jumps through bytes
        // that are not a table: a trap)
        if(kind > 0x68) tg3000_unported("$82:E85D: mode 1's road rows (view 2): a track event kind past its table ($68)");
        if(kind != 0) track_event_run((uint16_t)(kind + 0x68), obj);
      }
      wr16(DP + 0x16, (uint16_t)(rd16(DP + 0x16) + 1));
      if(rd16(DP + 0x16) == rd16(0x019A)) {
        wr16(DP + 0x16, 0);
        wr16(DP + 0xA6, 0);
      }
      wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) - 1));
    } while(rd16(DP + 0x14) != 0);
    // the road objects whose place came up, and the lap's wrap
    for(;;) {
      uint32_t ox = rd16(DP + 0xA4);
      if(rd16(0x02D9) >= rd16(0x5B91 + ox)) {
        uint16_t slot = rd16(0x0100);
        do {
          const uint16_t v = rd16(0x5B94 + ox);
          if(v == 0) {
            // two-race-35: a lane-only entry ($82:E8FA's JMP to $E963, data in the listing:
            // road_rows_build's $E407 on $46C8)
            wr16(0x46C8, (uint16_t)(rd8(0x5B93 + ox) << 1));
          } else if(v & 0xFF00) {
            slot = road_object_spawn_view2(ox, slot, (uint16_t)(v << 1), 0x86AC36, 0x22, 0x4A38);
          } else {
            slot = road_object_spawn_view2(ox, slot, (uint16_t)(v << 1), 0x86AE36, 0x1E, 0x46C8);
          }
          ox += 5;
          wr16(DP + 0xA4, (uint16_t)ox);
        } while(rd16(0x02D9) >= rd16(0x5B91 + ox));
        wr16(0x0100, slot);
      }
      if(rd16(0x02D9) < rd16(0x019A)) break;
      wr16(0x02D9, (uint16_t)(rd16(0x02D9) - rd16(0x019A)));
      wr16(0x02F1, rd16(0x02D9));
      wr16(DP + 0xA4, 0);
      wr16(0x1E62, 0);
      wr16(0x1E64, 0);
      wr16(0x46C8, 0x0140);
    }
    wr16(0x02F1, rd16(0x02D9));
    // the road's kind at player 2 ($0313): the segment it is in (no $0A check, unlike the race)
    wr16(0x0313, 0);
    for(uint32_t s = rd16(DP + 0x9C);; s = (uint16_t)(s + 0x0014)) {
      const uint16_t ahead = (uint16_t)(rd16(0x02D9) + 2);
      const uint16_t start = bus_rd16(0x840000 + s);
      if(ahead < start) break;
      // the player in a segment (two-race-14: as the rows in one, $82:E9C0)
      const uint16_t into = (uint16_t)(ahead - start);
      if(into >= 0x0041) continue;
      wr16(0x0313, bus_rd16(0x840002 + s));
      break;
    }
    wr16(0x0144, (uint16_t)(rd16(0x0313) & 0x00FF));
  }
  // $E9DD: the road's tilt $02EA from the heights a row ahead and three behind
  uint16_t a = (uint16_t)(rd16(0x02D9) + 1);
  if(a >= rd16(0x019A)) a = (uint16_t)(a - rd16(0x019A));
  wr16(DP + 0x14, road_height_at(a));
  a = rd16(0x02D9);
  if(a < 3) a = (uint16_t)(a - 3 + rd16(0x019A));
  else a = (uint16_t)(a - 3);
  wr16(DP + 0x16, road_height_at(a));
  const uint16_t d16 = rd16(DP + 0x16);
  const uint32_t p = (uint32_t)dsp4_multiply((int16_t)(uint16_t)(rd16(DP + 0x14) - d16), (int16_t)(uint16_t)((rd16(0x02D8) + 0x0100) & 0x03FF));
  const uint16_t top = (d16 & 0x8000) ? 3 : 0;
  const uint16_t r = (uint16_t)((uint16_t)(d16 << 2) | top);
  uint16_t s = (uint16_t)(((r >> 8) | (r << 8)) & 0x03FF);
  if(s & 0x0080) s |= 0xFF00;
  wr16(0x02EA, (uint16_t)-(uint16_t)((uint16_t)(s + (uint16_t)(p >> 16)) + 9));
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

// the order list's i-th car (0: last place, 19: the leader)
static uint16_t cars_order(int i) { return rd16(ORDER_LIST + 2 * (uint32_t)i); }
static void cars_order_set(int i, uint16_t car) { wr16(ORDER_LIST + 2 * (uint32_t)i, car); }

// +$1A the car behind, +$18 the car ahead (round)
static void cars_order_link(void) {
  for(int i = 0; i < 20; i++) {
    const uint32_t x = cars_order(i);
    wr16(0xFACF + x, cars_order((i + 19) % 20));
    wr16(0xFACD + x, cars_order((i + 1) % 20));
  }
}

void cars_handler(uint16_t car) {
  const uint16_t kind = rd16(0xFAC5 + (uint32_t)car);
  switch(bus_rd16(0x81F876 + kind)) {
    case 0xF887: car_road_step(car); break;
    case 0xFA8F: (void)car_sync_player(car); break;
    case 0xFB20: (void)car_sync_player2(car); break;  // never run
    case 0xF886: break;  // an RTS
    case 0xFC72: car_sync_slot_0200(car); break;  // (the VS race's players)
    case 0xFCD1: car_sync_slot_02b3(car); break;
    case 0xFD30: car_sync_slot_0262(car); break;
    case 0xFD8F: car_sync_slot_0315(car); break;
    default: break;  // not a handler (no kind the game sets)
  }
}

// pair k (cars k and k+1, k+1 meant to be ahead) and on down: the original's unrolled
// insertion sort
static void cars_order_sort(void) {
  wr16(DP + 0x3C, 0);
  int k = 18;
  uint16_t x = cars_order(18);
  for(;;) {
    const uint16_t y = cars_order(k + 1);
    const uint32_t lo_y = rd16(0xFAB5 + (uint32_t)y), lo_x = rd16(0xFAB5 + (uint32_t)x);
    const uint32_t hi_y = rd16(0xFAB7 + (uint32_t)y), hi_x = rd16(0xFAB7 + (uint32_t)x);
    const uint32_t borrow = lo_y < lo_x ? 1 : 0;
    const uint16_t hi = (uint16_t)(hi_y - hi_x - borrow);
    bool swap = false;
    if(hi == 0) (void)car_contacts_chain(x, y);
    else {
      wr16(DP + 0x3C, 0);
      if(hi & 0x8000) {
        cars_order_nop();
        swap = hi_y < hi_x + borrow;  // the SBC's carry clear
      }
    }
    if(swap) {
      cars_order_set(k, y);
      cars_order_set(k + 1, x);
      (void)cars_order_relink();
      if(k != 18) {
        k++;  // the same car against the next one up
        continue;
      }
    }
    if(k == 0) return;
    k--;
    x = cars_order(k);
  }
}

// the leader and the cars after it past the lap's end; returns whether the leader was
static bool cars_wrap_forward(void) {
  const uint16_t lap = rd16(0x019A);
  static const int cars[] = {19, 18, 17, 16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 2, 1, 0};
  int n = 0;
  for(unsigned i = 0; i < sizeof cars / sizeof cars[0]; i++) {
    const uint32_t x = cars_order(cars[i]);
    const uint16_t at = rd16(0xFAB6 + x);
    if(at < lap) {
      if(i == 0) return false;
      break;
    }
    wr16(0xFAB6 + x, (uint16_t)(at - lap));
    if(cars[i] != 0) n++;  // the last one is not counted
  }
  while(n-- > 0) {
    const uint16_t x = cars_order(19);
    for(int i = 19; i > 0; i--) cars_order_set(i, cars_order(i - 1));
    cars_order_set(0, x);
    wr16(0xFAD3 + (uint32_t)x, (uint16_t)(rd16(0xFAD3 + (uint32_t)x) + 1));
    wr16(0xFADE + (uint32_t)x, (uint16_t)(rd16(0xFADE + (uint32_t)x) | 0x0001));
    wr16(0xFAE0 + (uint32_t)x, rd16(0x019C));
  }
  return true;
}

// the last car and the cars after it behind the line; returns whether the last car was
static bool cars_wrap_back(void) {
  const uint16_t lap = rd16(0x019A);
  int n = 0;
  for(int i = 0; i < 20; i++) {
    const uint32_t x = cars_order(i);
    const uint16_t at = rd16(0xFAB6 + x);
    if(!(at & 0x8000)) {
      if(i == 0) return false;
      break;
    }
    wr16(0xFAB6 + x, (uint16_t)(at + lap));
    if(i != 19) n++;  // the last one is not counted
  }
  while(n-- > 0) {
    const uint16_t x = cars_order(0);
    for(int i = 0; i < 19; i++) cars_order_set(i, cars_order(i + 1));
    cars_order_set(19, x);
    wr16(0xFAD3 + (uint32_t)x, (uint16_t)(rd16(0xFAD3 + (uint32_t)x) - 1));
    wr16(0xFADE + (uint32_t)x, (uint16_t)(rd16(0xFADE + (uint32_t)x) & 0xFFFE));
  }
  return true;
}

// TG3000_ROUTINE($81:E812) race_cars_frame
void race_cars_frame(void) {
  cars_order_link();
  for(uint32_t o = 0; o < 20 * 0x35; o += 0x35) {
    wr16(0xFAD5 + o, rd16(0xFABB + o));
    wr16(0xFAC1 + o, rd16(0xFAB5 + o));
    wr16(0xFAC3 + o, rd16(0xFAB7 + o));
    wr16(0xFAC7 + o, 0);
    cars_handler((uint16_t)o);
  }
  do cars_order_sort();
  while(cars_wrap_forward() || cars_wrap_back());
  for(int i = 0; i < 20; i++) {
    const uint32_t x = cars_order(i);
    const uint16_t f = rd16(0xFADE + x);
    if((f & 0x0001) && !(f & 0x0002) && rd16(0xFAD3 + x) == rd16(0x1F06)) {
      wr8(0xFADE + x, (uint8_t)(rd8(0xFADE + x) | 0x04));
      const uint16_t j = rd16(0x1F08);
      wr8(0x0446 + (uint32_t)j, rd8(0xFADD + x));
      wr16(0x1F08, (uint16_t)(j + 1));
    }
    wr16(0xFADE + x, (uint16_t)(rd16(0xFADE + x) & 0xFF7E));
  }
  cars_order_link();
}

// N of a 16-bit CMP
static bool cmp_n(uint16_t a, uint16_t b) { return ((uint16_t)(a - b) & 0x8000) != 0; }

// the product's high word, by the native multiply (dsp4-08g: no DSP-4 port on a race path)
static uint16_t road_product_hi(uint16_t a, uint16_t b) {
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
  if(e == 0xA422) e = 0xA411;
  wr16(0x00EA, e);
  return split;
}

// map-fw-10: mode 1's two views' window streams ($81:DBAC, $81:E0F8), drafted by a delegated agent
// from the listing and road_rows_stream; checked by the differential test
// ---- mode 1's two windows streams: $81:DBAC (top view, player 1) and $81:E0F8 (bottom view,
// player 2), road_rows_stream's ($81:8564) code on a half screen's buffers, tables and words.
// Draft for src/misc.c, after road_rows_stream (uses its statics cmp_n and road_product_hi).
typedef struct {
  uint16_t flag;                     // $00B4 / $00B6: which of the two buffers
  uint16_t buf_set, buf_clear;       // $2E2C / $2FDC (flag set), $318C / $333C (flag clear)
  uint16_t buf_save;                 // $1E4E / $1E50
  uint16_t seg, line;                // $0226 / $02D9 (the segment), $0225 / $02D8 (the row byte)
  uint16_t tab_r, tab_l, tab_bit;    // $3C6C / $41EC, $3F6C / $44EC, $3D6E / $42EE
  uint16_t p1, p2;                   // $0242 / $02F5, $1EF2 / $1EFC
  uint16_t w37, w39;                 // header words 37 and 39: $0202 / $02B5, $1EF6 / $1F00
  uint16_t w32;                      // header word 32: $2FC8 / $3178
  uint16_t row_h, row_x1, row_l1, row_x2, row_l2;  // $38EC, $35EC, $37EC, $366C, $386C (view 2: +$40)
  uint16_t rows_end, scan_end;       // $0190 / $0192, $0194 / $0196
  uint32_t far_dp, hdma_dp;          // D+$C8 / D+$CA, D+$B6..$BB / D+$C2..$C7
  uint16_t hdma_src;                 // $7E:4E55 / $7E:4E5B (three bytes, every other one)
  bool tail_ff;                      // view 2: the clear's last $20 bytes all $00FF ($81:E1A6)
  bool step_ea;                      // view 1: $00EA advanced at the end ($81:E08F); view 2 not
  const char *t_unequal, *t_neg1, *t_neg2, *t_fill, *t_lines, *t_far, *t_split;
} Mode1Window;

static const Mode1Window mode1_windows[2] = {
  {0x00B4, 0x2E2C, 0x318C, 0x1E4E, 0x0226, 0x0225, 0x3C6C, 0x3F6C, 0x3D6E, 0x0242, 0x1EF2, 0x0202, 0x1EF6,
   0x2FC8, 0x38EC, 0x35EC, 0x37EC, 0x366C, 0x386C, 0x0190, 0x0194, 0xC8, 0xB6, 0x4E55, false, true,
   "$81:DD22: mode 1's top window with $0242 and $1EF2 unequal (never run; unmeasured)",
   "$81:DD27: mode 1's top window with $0242 negative (never run; not disassembled)",
   "$81:DD4B: mode 1's top window with $1EF2 negative (never run; not disassembled)",
   "$81:DE18: mode 1's top window's fill above the camera (never run; not disassembled)",
   "$81:DE48: mode 1's top window with the two roads' lines unequal (never run; unmeasured)",
   "$81:DF79: mode 1's top window's far windows (never run; not disassembled)",
   "$81:DFCE: mode 1's top window's split fill (never run; not disassembled)"},
  {0x00B6, 0x2FDC, 0x333C, 0x1E50, 0x02D9, 0x02D8, 0x41EC, 0x44EC, 0x42EE, 0x02F5, 0x1EFC, 0x02B5, 0x1F00,
   0x3178, 0x392C, 0x362C, 0x382C, 0x36AC, 0x38AC, 0x0192, 0x0196, 0xCA, 0xC2, 0x4E5B, true, false,
   "$81:E26B: mode 1's bottom window with $02F5 and $1EFC unequal (never run; unmeasured)",
   "$81:E270: mode 1's bottom window with $02F5 negative (never run; not disassembled)",
   "$81:E294: mode 1's bottom window with $1EFC negative (never run; not disassembled)",
   "$81:E361: mode 1's bottom window's fill above the camera (never run; not disassembled)",
   "$81:E391: mode 1's bottom window with the two roads' lines unequal (never run; unmeasured)",
   "$81:E4C4: mode 1's bottom window's far windows (never run; not disassembled)",
   "$81:E519: mode 1's bottom window's split fill (never run; not disassembled)"},
};

// TG3000_ROUTINE($81:E0A3) and TG3000_ROUTINE($81:E5DC), byte-for-byte copies of
// dsp4_answers_store ($81:89F5), folded in as in the race: a row of the window command $08,
// its 9 words sent, each road's (address, word) answers stored in bank $7E
static void mode1_window_row(const Mode1Window* c, Dsp4Window* w, uint32_t row, uint32_t at) {
  const uint16_t words[9] = {rd16(c->row_h + row),  rd16(c->row_x1 + row), rd16(c->row_l1 + row),
                             rd16(c->row_x2 + row), rd16(c->row_l2 + row), rd16(c->tab_r + at),
                             rd16(c->tab_l + at),   rd16(c->tab_r + at),   rd16(c->tab_l + at)};
  if(words[2] != words[4]) tg3000_unported(c->t_lines);
  static uint16_t run0[512][2], run1[512][2];
  uint16_t (*runs[2])[2] = {run0, run1};
  unsigned n[2];
  dsp4_window_row(w, words, runs, n, 512);
  for(int k = 0; k < 2; k++)
    for(unsigned i = 0; i < n[k] && i < 512; i++) wr16(runs[k][i][0], runs[k][i][1]);
}

static bool mode1_window(const Mode1Window* c) {
  const uint16_t buffer = rd16(c->flag) ? c->buf_set : c->buf_clear;
  wr16(DP + 0x16, buffer);
  wr16(c->buf_save, buffer);
  wr16(DP + 0x1A, (uint16_t)((rd16(c->seg) << 1) & 0x003E));
  // the buffer's $1A0 bytes ($DBCD: 6 passes of $40, then $20 more): $00FF, $FF00 pairs; view
  // 2's last $20 bytes all $00FF (no LDA #$FF00 before $81:E1A6's stores)
  for(uint32_t x = buffer, n = 0; n < 0x0D; n++, x += 0x20)
    for(uint32_t k = 0; k < 0x20; k += 4) {
      wr16(x + k, 0x00FF);
      wr16(x + k + 2, (c->tail_ff && n == 0x0C) ? 0x00FF : 0xFF00);
    }
  uint32_t x = rd16(DP + 0x1A);
  const uint16_t row = (uint16_t)(((rd16(c->line) >> 1) & 0x007F) << 8);
  wr16(DP + 0x1E, row);
  wr16(DP + 0x1C, (uint16_t)(road_product_hi((uint16_t)((rd16(c->tab_r + 2 + x) - rd16(c->tab_r + x)) << 1), row) +
                             rd16(c->tab_r + x)));
  wr16(DP + 0x1E, (uint16_t)(road_product_hi((uint16_t)((rd16(c->tab_l + 2 + x) - rd16(c->tab_l + x)) << 1),
                                             rd16(DP + 0x1E)) + rd16(c->tab_l + x)));
  // the windows, DSP-4 command $08, native: its 45 header words
  static const uint16_t fixed[] = {0x00FF, 0x00FF, 0x00FF, 0x00FF, 0, 0, 0, 0, 0x00A6, 0x00A6, 0x00A6, 0x00A6,
                                   0x00A5, 0x00A5, 0x00A7, 0x00A7, 0x0081, 0x007F, 0x0081, 0x007F};
  uint16_t head[45];
  for(unsigned i = 0; i < sizeof fixed / sizeof fixed[0]; i++) head[i] = fixed[i];
  const uint16_t base = rd16(DP + 0x16), p1 = rd16(c->p1), p2 = rd16(c->p2);
  if(p1 != p2) tg3000_unported(c->t_unequal);
  if(p1 & 0x8000) tg3000_unported(c->t_neg1);  // ($DD27..$DD37: incbin)
  const uint16_t a = (uint16_t)(base + 0x019C);
  head[20] = head[21] = a;
  wr16(DP + 0x18, a);
  if(p2 & 0x8000) tg3000_unported(c->t_neg2);  // ($DD4B..$DD5D: incbin)
  head[22] = head[23] = (uint16_t)(base + 0x019E);
  head[24] = head[25] = 0x0033;  // (p1 negative: $DD6F, under the trap above)
  head[26] = head[27] = 0x0033;  // (p2 negative: $DD83, under the trap above)
  const uint16_t mid[] = {0xFFCB, 0xFFCB, 0xFFCB, 0xFFCB, c->w32, 0x0034, 0xFFCC, 0x0035, 0x7FFF};
  for(unsigned i = 0; i < sizeof mid / sizeof mid[0]; i++) head[28 + i] = mid[i];
  head[37] = rd16(c->w37);
  head[38] = (uint16_t)(p1 + 0x0033);
  head[39] = rd16(c->w39);
  head[40] = (uint16_t)(p2 + 0x0033);
  x = rd16(DP + 0x1A);
  if(rd16(c->tab_bit + x) & 1) {
    wr16(DP + 0x1C, rd16(c->tab_r + x));
    wr16(DP + 0x1E, rd16(c->tab_l + x));
  }
  for(int i = 0; i < 2; i++) {
    head[41 + 2 * i] = rd16(DP + 0x1C);
    head[42 + 2 * i] = rd16(DP + 0x1E);
  }
  Dsp4Window win;
  (void)dsp4_window_begin(&win, head);  // the first answer: only the fill's word
  const uint16_t fill = (uint16_t)(0 - p1);
  if(!(fill & 0x8000) && fill != 0) tg3000_unported(c->t_fill);  // (unreachable: p1 negative trapped)
  wr16(DP + 0x14, 2);
  do {
    x = rd16(DP + 0x1A);
    mode1_window_row(c, &win, rd16(DP + 0x14), (rd16(c->tab_bit + x) & 1) ? x : x + 2);
    if(rd16(c->tab_bit + (uint32_t)rd16(DP + 0x1A)) & 1)  // sent again: the answers may land anywhere
      mode1_window_row(c, &win, rd16(DP + 0x14), rd16(DP + 0x1A) + 2);
    wr16(DP + 0x1A, (uint16_t)(rd16(DP + 0x1A) + 2));
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 2));  // (view 2's extra LDX $14 at $E451: no effect)
  } while(rd16(DP + 0x14) != rd16(c->rows_end));
  if(dsp4_window_end(&win) != 0) tg3000_unported(c->t_far);  // $DF1D / $E468: db $D0,$5A, a BNE
  wr16(DP + c->far_dp, 0);  // STZ, 16-bit
  static const uint8_t hdma_near[] = {0xC2, 0xB0, 0xA1};
  for(int i = 0; i < 3; i++) wr8(DP + c->hdma_dp + (uint32_t)i, hdma_near[i]);
  for(int i = 0; i < 3; i++) wr8(DP + c->hdma_dp + 3 + (uint32_t)i, rd8(c->hdma_src + 2 * (uint32_t)i));
  wr16(DP + 0x14, 0x3FFF);
  wr16(DP + 0x16, 0x3FFF);
  for(uint32_t r = 2;; ) {
    uint16_t v = rd16(c->row_l2 + r);
    if(v == rd16(DP + 0x14) || cmp_n(v, rd16(DP + 0x14))) {
      wr16(DP + 0x14, v);
      wr16(DP + 0x18, (uint16_t)r);
    }
    v = rd16(c->row_l1 + r);
    if(v == rd16(DP + 0x16) || cmp_n(v, rd16(DP + 0x16))) {
      wr16(DP + 0x16, v);
      wr16(DP + 0x1A, (uint16_t)r);
    }
    r = (uint16_t)(r + 2);
    if(r == rd16(c->scan_end)) break;
  }
  if(cmp_n(rd16(DP + 0x16), rd16(DP + 0x14))) tg3000_unported(c->t_split);  // $DFC8 / $E513
  if(c->step_ea) {  // $81:E08F (view 2's JMP $E5DA goes straight to PLB / RTL)
    uint16_t e = (uint16_t)(rd16(0x00EA) + 0x0011);
    if(e == 0xA422) e = 0xA411;
    wr16(0x00EA, e);
  }
  return false;  // road_rows_stream's split, always false here: the split path is a trap
}

// TG3000_ROUTINE($81:DBAC) mode1_window_view1
bool mode1_window_view1(void) { return mode1_window(&mode1_windows[0]); }
// TG3000_ROUTINE($81:E0F8) mode1_window_view2
bool mode1_window_view2(void) { return mode1_window(&mode1_windows[1]); }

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

static uint16_t xba16(uint16_t v) { return (uint16_t)(v << 8 | v >> 8); }
static uint16_t sext8(uint8_t v) { return (uint16_t)(int16_t)(int8_t)v; }

// The same product by the native multiply (dsp4-00a, the port's request: no DSP-4 port on a race
// path): road_rows_project and road_rows_project2, and the VS road's passes (dsp4-0d-1).
static void road_product32(uint16_t a, uint16_t b, uint16_t* lo, uint16_t* hi) {
  const uint32_t p = (uint32_t)dsp4_multiply((int16_t)a, (int16_t)b);
  *lo = (uint16_t)p;
  *hi = (uint16_t)(p >> 16);
}

// The VS race's road projection ($85:A471), road_rows_project's counterpart for the four players
// (DSP-4 command $0D, with no track-event rows): each player's pass is the same code with its
// record, tables and constants (below; in the original's order: players 3, 1, 4, 2). Each pass
// is followed by its HDMA list's tail, of two kinds (A: the first of a pair, B: the second).
typedef struct {
  uint16_t rec, tab, sky, rows, bands, x_small, x_big, k1, k2, pairs;
  uint8_t save24;
  uint16_t at22, at18, list, sub, base_k, edge1, edge2, e0add, fin_at;
  bool a_type;
} VsProjView;

static const VsProjView vs_proj_views[4] = {
  {0x0262, 0x3DEC, 0x0178, 0x356C, 0x4D95, 0x2B2B, 0x2C2B, 0x00DC, 0x01C4, 0x0AF6, 0x94, 0x0166, 0x015E, 0x00D0, 0x74, 0x6C, 0xAB28, 0xA79C, 0x1546, 0x1548, true},
  {0x0200, 0x3AEC, 0x0174, 0x34EC, 0x4CFD, 0x272B, 0x282B, 0x006C, 0x01C4, 0x0796, 0x90, 0x0164, 0x015C, 0x00D0, 0x04, 0x68, 0xA968, 0xA5DC, 0x1536, 0x1538, false},
  {0x0315, 0x436C, 0x0180, 0x35AC, 0x4DE1, 0x2D2B, 0x2E2B, 0x00DC, 0x013C, 0x11B6, 0x96, 0x016A, 0x0162, 0x00D2, 0x74, 0x6C, 0xAB28, 0xA79C, 0x1566, 0x1568, true},
  {0x02B3, 0x406C, 0x017C, 0x352C, 0x4D49, 0x292B, 0x2A2B, 0x006C, 0x013C, 0x0E56, 0x92, 0x0168, 0x0160, 0x00D2, 0x04, 0x68, 0xA968, 0xA5DC, 0x1556, 0x1558, false},
};

static uint16_t vs_proj_ext(const VsProjView* c, uint8_t v) {  // BIT #$80 / BEQ / ORA #$FF00
  (void)c;
  return sext8(v);
}

static void vs_proj_pass(const VsProjView* c) {
  const bool small = rd16(0x00B4) != 0;
  const uint16_t band = small ? 0x0023 : 0x0045;
  wr16(DP + 0x18, small ? c->x_small : c->x_big);
  wr16(DP + 0x1A, small ? 0x019C : 0x033C);
  wr16(DP + 0x1C, small ? 0x0004 : 0x01A4);
  wr16(DP + 0x14, (uint16_t)(0x0080 - ((rd16(c->rec + 0x25) >> 1) & 0x007E)));
  wr16(DP + 0x16, (uint16_t)((rd16(c->rec + 0x26) << 1) & 0x003E));
  const uint32_t x = rd16(DP + 0x16);
  const uint16_t at = rd16(DP + 0x14);
  const uint16_t ahead = xba16((uint16_t)((uint16_t)(0x0080 - at) >> 1)), behind = xba16((uint16_t)(at >> 1));
  uint16_t lo, hi;
  road_product32(rd16(c->tab + x), 0xFC00, &lo, &hi);
  wr16(c->sky, (uint16_t)(hi + (lo >= 0x8000 ? 1 : 0)));
  road_product32(rd16(c->tab + 0x82 + x), ahead, &lo, &hi);
  wr16(DP + 0x1E, (uint16_t)(rd16(c->rec + 8) - (uint16_t)(hi << 2 | lo >> 14)));
  road_product32(rd16(DP + 0x1E), behind, &lo, &hi);  // (its answers dropped: $20 cleared)
  wr16(DP + 0x20, 0);
  road_product32(rd16(c->tab + 2 + x), ahead, &lo, &hi);
  wr16(DP + 0x26, (uint16_t)-(uint16_t)(hi << 2 | lo >> 14));
  road_product32(rd16(DP + 0x26), behind, &lo, &hi);
  wr16(DP + 0x28, (uint16_t)(hi << 2 | lo >> 14));
  wr16(c->bands + band, c->k1);
  // dsp4-0d-1: $0D is $01 (measured on the firmware, outputs only): its 15 header words as sent;
  // its first row's two words after the height, $20 and $28, are $01's three as $20, $28's low
  // byte << 8 and its high byte sign-extended. src/dsp4.c's road answers it, rounding and all.
  uint16_t head[15] = {0x0000, 0x0033, 0x0033, 0xFFCB, 0x00BF, c->k1, rd16(c->rec), rd16(c->rec + 2), c->k2,
                       rd16(DP + 0x1A), 0x00C0, 0, 0, 0, 0};
  wr16(DP + 0x22, (uint16_t)(band - 1));
  wr16(DP + 0x24, 2);
  head[11] = (uint16_t)(rd16(DP + 0x1D) & 0xFF00);
  head[12] = vs_proj_ext(c, rd8(DP + 0x1F));
  head[13] = (uint16_t)(rd16(DP + 0x25) & 0xFF00);
  head[14] = vs_proj_ext(c, rd8(DP + 0x27));
  Dsp4Road road;
  dsp4_road_start(&road, head);
  bool first = true;
  for(;;) {
    wr16(DP + 0x30, bus_rd16(0x83ACEC + rd16(DP + 0x14)));
    uint16_t firstWords[3];
    if(first) {
      const uint16_t w28 = rd16(DP + 0x28);
      firstWords[0] = rd16(DP + 0x20);
      firstWords[1] = (uint16_t)(w28 << 8);
      firstWords[2] = sext8((uint8_t)(w28 >> 8));
    }
    const uint32_t k = rd16(DP + 0x16);
    const uint16_t track[3] = {rd16(c->tab + 0x82 + k), rd16(c->tab + 2 + k), rd16(c->tab + 0x102 + k)};
    wr16(DP + 0x16, (uint16_t)(k + 2));
    uint16_t answer[4];
    static uint16_t lines[512][3];
    const uint16_t count = (uint16_t)dsp4_road_row(&road, rd16(DP + 0x30), first ? firstWords : NULL, track, answer, lines, 512);
    first = false;
    const uint32_t r = rd16(DP + 0x24);
    for(uint32_t col = 0; col < 4; col++) wr16(c->rows + 0x100 * col + r, answer[col]);
    wr16(c->rows + 0x400 + r, rd16(DP + 0x30));
    wr16(c->rows + 0x500 + r, rd16(DP + 0x14));
    wr16(DP + 0x24, (uint16_t)(r + 2));
    if(count != 0) {
      const uint32_t b = rd16(DP + 0x22);
      wr8(c->bands + b, (uint8_t)(rd8(c->bands + 1 + b) - (uint8_t)count));
      const uint16_t s = rd16(c->tab + 0x200 + (uint32_t)rd16(DP + 0x16));  // the object's bytes in bank $90
      const uint16_t y = rd16(DP + 0x18);
      for(uint16_t i = 0; i < 8; i++) wr8((uint16_t)(y - i), bus_rd8(0x900000 + (uint16_t)(s - i)));  // MVP, top down
      wr16(DP + 0x18, (uint16_t)(y - 8));
      uint16_t last = 0;
      for(uint16_t n = 0; n < count; n++) {
        last = lines[n][0];
        wr16(c->pairs + 2 + (uint32_t)last, lines[n][1]);  // in low WRAM (DB $30)
        wr16(c->pairs + (uint32_t)last, lines[n][2]);
      }
      wr16(DP + 0x22, (uint16_t)(rd16(DP + 0x22) - 1));
      if(cmp_n(last, rd16(DP + 0x1C))) return;  // CPX $1C / BMI: straight to the tail
    }
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 0x0080));
    if(rd16(DP + 0x14) >= 0x0E00) return;
  }
}

static void vs_proj_tail(const VsProjView* c) {
  // (the original ends the $0D stream with $8000 here; src/dsp4.c's road has no stream to end)
  wr16(DP + c->save24, rd16(DP + 0x24));
  wr16(c->bands + 0x23, 0);
  wr16(c->bands + 0x45, 0);
  wr16(c->at22, rd16(DP + 0x22));
  wr16(c->at18, (uint16_t)(rd16(DP + 0x18) + 1));
  uint16_t y = rd16(c->list);
  wr16(y, c->a_type ? 0x0000 : 0x0008);
  y = (uint16_t)(y - 3);
  uint16_t a = (uint16_t)(rd8(c->bands + 1 + (uint32_t)rd16(DP + 0x22)) - c->sub);
  if(a & 0x8000) a = 0;  // the last band's line below the limit: 0 (never run; decoded from the ROM)
  wr16(DP + 0x14, a);
  wr16(y, (uint16_t)((uint16_t)(c->base_k - a) | 0x0080));
  wr16((uint16_t)(y + 1), (uint16_t)(c->pairs + rd16(DP + 0x1A) - (uint16_t)((uint16_t)(0x0067 - a) << 2)));
  y = (uint16_t)(y - 3);
  const uint16_t r37 = rd16(c->rec + 0x37);
  a = (uint16_t)(r37 + 0x0040);
  if(a & 0x8000) {
    a = 0;
  }
  wr16(DP + 0x16, a);
  uint16_t d = (uint16_t)(a - rd16(DP + 0x14));
  if(d & 0x8000) {
    wr16(y, (uint16_t)((uint16_t)-d | 0x0080));
    wr16(DP + 0x14, a);
    wr16((uint16_t)(y + 1), (uint16_t)((uint16_t)(a << 2) + c->edge1));
    y = (uint16_t)(y - 3);
  }
  a = (r37 & 0x8000) ? 0 : r37;
  wr16(DP + 0x16, a);
  d = (uint16_t)(a - rd16(DP + 0x14));
  if(d & 0x8000) {
    wr16(y, (uint16_t)-d);
    wr16((uint16_t)(y + 1), (uint16_t)(rd16(0x00E0) + c->e0add));
    y = (uint16_t)(y - 3);
    wr16(DP + 0x14, a);
  }
  if(rd16(DP + 0x14) != 0) {
    wr16(y, (uint16_t)(rd16(DP + 0x14) | 0x0080));
    wr16((uint16_t)(y + 1), c->edge2);
    y = (uint16_t)(y - 3);
  }
  if(!c->a_type) wr16(y, 0x0004);
  wr16(c->list, y);
  wr16(c->fin_at + (uint32_t)rd16(0x00E0), (uint16_t)((c->a_type ? 0x004B : 0x00BB) - r37));
}

// TG3000_ROUTINE($85:A471) vs_road_project
uint16_t vs_road_project(void) {
  const bool small = rd16(0x00B4) != 0;
  wr16(0x00E0, small ? 4 : 0);
  wr16(0x00D0, small ? 0x06E0 : 0x06C2);
  for(int i = 0; i < 2; i++) {
    vs_proj_pass(&vs_proj_views[i]);
    vs_proj_tail(&vs_proj_views[i]);
  }
  wr16(0x00E0, small ? 4 : 0);
  wr16(0x00D2, small ? 0x0758 : 0x073A);
  for(int i = 2; i < 4; i++) {
    vs_proj_pass(&vs_proj_views[i]);
    vs_proj_tail(&vs_proj_views[i]);
  }
  wr16(0x016C, rd16(0x015C));
  wr16(0x016E, rd16(0x015E));
  wr16(0x0170, rd16(0x0160));
  wr16(0x0172, rd16(0x0162));
  return vs_bands_merge();
}

// The colour road ($0F, $10; port-req-U): with D+$E4 not negative (the Infra-Red item, $039C, chose
// the colour word D+$E4 from $83:95F1), each object's four colour words are sent to the chip with a
// weight (the first from $83:ACEC by the row D+$14, the others from $7E:6C33) and its answers, the
// colours blended toward D+$E4 (src/dsp4.c's dsp4_colour_blend, dsp4-0f-2), are stored instead of
// the copy: $7E:(D+$18 - 8) + 1, +3, +5, +7, and D+$18 goes down by 8 as the copy's.
// (two-race-13: mode 1's views blend toward their own words, D+$E4 with the weights at $7E:6C33 and
// D+$E6 with those at $7E:7C73)
static void road_colour_object_at(uint32_t src, uint16_t towardsAt, uint32_t weights) {
  const uint16_t y = (uint16_t)(rd16(DP + 0x18) - 8);
  wr16(DP + 0x18, y);
  const uint32_t row = rd16(DP + 0x14);
  const uint16_t towards = rd16((uint16_t)(DP + towardsAt));
  for(uint32_t j = 0; j < 4; j++) {
    const uint16_t w = j == 0 ? bus_rd16(0x83ACEC + row) : rd16(weights + row);
    bus_wr16(0x7E0001 + (uint32_t)y + 2 * j, dsp4_colour_blend(towards, (int16_t)w, bus_rd16(src + 2 * j)));
  }
}
static void road_colour_object(uint32_t src) { road_colour_object_at(src, 0xE4, 0x6C33); }

// two-race-12/-15: a road edge, when the row's word at the track table + $27E is negative: DSP-4
// $8001 and 3 words (the row's height at the rows' table + $3FE + D+$24, then two offsets from the
// track tables), src/dsp4.c's dsp4_road_edge. The race's ($85:B75D: tables $3AEC, rows $34EC) and
// mode 1's views' ($83:D547, the race's bytes; $83:D0F6: tables $406C, rows $352C).
static void road_edge_send(Dsp4Road* road, uint16_t tab, uint16_t rows, uint32_t k) {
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
    wr16(DP + 0x30, bus_rd16(0x83ACEC + row));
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

// map-fw-11: mode 1's two views' road projections ($83:D1C1, $83:CD70), drafted by a delegated agent
// from the listing and road_rows_project; checked by the differential test
// Mode 1's road projections ($83:D1C1 for the top view, player 1; $83:CD70 for the bottom view,
// player 2): road_rows_project's code ($85:B3D7) with each view's record, tables and constants
// (the table below). Both start PEA $8330 / PLB and end PLB / RTL, as the race's. The road is
// DSP-4 command $01, answered natively as in road_rows_project (dsp4-01t). Every branch whose
// target the listing leaves as incbin (never run, not disassembled) traps here.
typedef struct {
  uint16_t sel;               // the buffer selector: $00B4 / $00B6
  uint16_t x_small, x_big;    // D+$18's start (the objects' bytes, filled top down)
  uint16_t z_small, z_big;    // D+$1A (the lines' base, header word 9)
  uint16_t rec;               // the player's record: $0200 / $02B3 (+$08 +$0A +$0B +$0D +$25 +$26 +$42)
  uint16_t tab;               // the track tables: $3AEC / $406C (+$02 +$82 +$100 +$1FE +$27E)
  uint16_t sky;               // the first product's word: $0174 / $0178
  uint16_t bands;             // the band bytes: $4CFD / $4D95 (and +1)
  uint16_t k_band;            // the band start and header word 5: $006C / $00DC
  uint16_t dp_cmd;            // the road command's word: D+$E4 / D+$E6
  uint16_t rows;              // the row answers: $34EC / $352C (+$100 per column, +$400, +$500)
  uint16_t pairs;             // the lines' pairs in low WRAM: $0796 / $0AF6 (and +2)
  uint16_t dp_rows;           // D+$24's copy: D+$90 / D+$92
  uint16_t at22, at18, at1a;  // the tail: $0164/$015C/$1E3E / $0166/$015E/$1E42
  const char* trap_cmd;       // LDA #$000F (the colour command)
  const char* trap_in;        // the record's +$42 negative (incbin)
  const char* trap_edge;      // a road edge (DSP-4 $8001)
} Mode1Project;

static const Mode1Project mode1_proj_view1 = {
    0x00B4, 0x272B, 0x282B, 0x019C, 0x033C, 0x0200, 0x3AEC, 0x0174, 0x4CFD, 0x006C, 0xE4, 0x34EC, 0x0796, 0x90,
    0x0164, 0x015C, 0x1E3E,
    "$83:D31D: mode 1's road command $0F (the colour)",
    "$83:D335: mode 1's road with $0242 negative (never run; not disassembled)",
    "$83:D547: a road edge in mode 1's top view (DSP-4 $8001; never run, not disassembled)",
};

static const Mode1Project mode1_proj_view2 = {
    0x00B6, 0x2B2B, 0x2C2B, 0x019C, 0x033C, 0x02B3, 0x406C, 0x0178, 0x4D95, 0x00DC, 0xE6, 0x352C, 0x0AF6, 0x92,
    0x0166, 0x015E, 0x1E42,
    "$83:CECC: mode 1's road command $0F (the colour)",
    "$83:CEE4: mode 1's road with $02F5 negative (never run; not disassembled)",
    "$83:D0F6: a road edge in mode 1's bottom view (DSP-4 $8001; decoded, so run by some trace: not ported, src/dsp4.c's road has no edge)",
};

static void mode1_road_project(const Mode1Project* v) {
  const bool small = rd16(v->sel) != 0;
  const uint16_t band = small ? 0x0023 : 0x0045;
  wr16(DP + 0x18, small ? v->x_small : v->x_big);
  wr16(DP + 0x1A, small ? v->z_small : v->z_big);
  wr16(DP + 0x1C, small ? 0x0004 : 0x01A4);
  wr16(DP + 0x14, (uint16_t)(0x0080 - ((rd16(v->rec + 0x25) >> 1) & 0x007E)));
  wr16(DP + 0x16, (uint16_t)((rd16(v->rec + 0x26) << 1) & 0x003E));
  const uint32_t x = rd16(DP + 0x16);
  const uint16_t at = rd16(DP + 0x14);
  const uint16_t ahead = xba16((uint16_t)((uint16_t)(0x0080 - at) >> 1)), behind = xba16((uint16_t)(at >> 1));
  uint16_t lo, hi;
  road_product32(rd16(v->tab + x), 0xFC00, &lo, &hi);
  wr16(v->sky, (uint16_t)(hi + (lo >= 0x8000 ? 1 : 0)));
  road_product32(rd16(v->tab + 0x82 + x), ahead, &lo, &hi);
  wr16(DP + 0x1E, (uint16_t)(rd16(v->rec + 0x08) - (uint16_t)(hi << 2 | lo >> 14)));
  road_product32(rd16(v->rec + 0x08), behind, &lo, &hi);
  wr16(DP + 0x20, (uint16_t)(hi << 2 | lo >> 14));
  road_product32(rd16(v->tab + 2 + x), ahead, &lo, &hi);
  {
    const uint16_t d = (uint16_t)-(uint16_t)(hi << 2 | lo >> 14);
    const uint32_t c1 = (hi >> 14) & 1;  // the second ROL's carry, into the ADC
    const uint32_t s = (uint32_t)rd16(v->rec + 0x0B) + d + c1;
    wr16(DP + 0x26, (uint16_t)s);
    wr16(DP + 0x28, (uint16_t)(sext8(rd8(v->rec + 0x0D)) + ((d & 0x8000) ? 0xFFFF : 0) + (s >> 16)));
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
  wr16(v->bands + (uint32_t)band, 0);
  // the road, DSP-4 command $01, native (dsp4-01t); with the view's word not negative $0F, the colour
  // road (two-race-13: 1 PLAYER SPLIT after Infra-Red), road_colour_object_at on the view's words
  const bool colour = !(rd16(DP + v->dp_cmd) & 0x8000);
  const uint32_t weights = v->dp_cmd == 0xE4 ? 0x6C33 : 0x7C73;
  const uint16_t p = rd16(v->rec + 0x42);
  if(p & 0x8000) tg3000_unported(v->trap_in);  // (the listing's four other tests of it: the same)
  uint16_t head[15];
  head[0] = 0;
  head[1] = (uint16_t)(p + 0x0033);
  wr16(v->bands + (uint32_t)band, v->k_band);
  head[2] = 0x0033;
  head[3] = 0xFFCB;
  head[4] = 0x00BF;
  head[5] = v->k_band;
  head[6] = rd16(v->rec);
  uint16_t w = rd16(v->rec + 2);
  if(w != 0) {
    w = (uint16_t)(w - 1);
    if(w & 0x8000) w = (uint16_t)(w + 2);
  }
  head[7] = w;
  head[8] = 0x0180;
  head[9] = rd16(DP + 0x1A);
  head[10] = 0x00C0;
  wr16(DP + 0x22, (uint16_t)(band - 1));
  head[11] = (uint16_t)(rd16(DP + 0x1D) & 0xFF00);
  head[12] = sext8(rd8(DP + 0x1F));
  head[13] = (uint16_t)((rd16(DP + 0x25) & 0xFF00) | rd8(v->rec + 0x0A));
  head[14] = rd16(DP + 0x27);
  Dsp4Road road;
  dsp4_road_start(&road, head);
  wr16(DP + 0x24, 2);
  bool first = true;
  do {
    const uint32_t row = rd16(DP + 0x14);
    wr16(DP + 0x30, bus_rd16(0x83ACEC + row));
    uint16_t firstWords[3];
    if(first) {
      firstWords[0] = rd16(DP + 0x20);
      firstWords[1] = (uint16_t)(rd16(DP + 0x29) & 0xFF00);
      firstWords[2] = rd16(DP + 0x2B);
    }
    uint32_t k = rd16(DP + 0x16);
    const uint16_t track[3] = {rd16(v->tab + 0x82 + k), rd16(v->tab + 2 + k), rd16(v->tab + 0x100 + k)};
    wr16(DP + 0x16, (uint16_t)(k + 2));
    uint16_t answer[4];
    static uint16_t lines[512][3];
    const uint16_t count = (uint16_t)dsp4_road_row(&road, rd16(DP + 0x30), first ? firstWords : NULL, track, answer, lines, 512);
    first = false;
    k = rd16(DP + 0x24);
    for(uint32_t col = 0; col < 4; col++) wr16(v->rows + 0x100 * col + k, answer[col]);
    wr16(v->rows + 0x400 + k, rd16(DP + 0x30));
    wr16(v->rows + 0x500 + k, rd16(DP + 0x14));
    wr16(DP + 0x24, (uint16_t)(k + 2));
    if(count != 0) {
      const uint32_t b = rd16(DP + 0x22);
      wr8(v->bands + b, (uint8_t)(rd8(v->bands + 1 + b) - (uint8_t)count));
      const uint32_t s = rd16(v->tab + 0x1FE + (uint32_t)rd16(DP + 0x16));  // the object's bytes in bank $90
      if(colour) road_colour_object_at(0x900000 + (uint16_t)(s - 7), v->dp_cmd, weights);
      else {
        const uint16_t y = rd16(DP + 0x18);  // copied (MVP, top down)
        for(uint16_t i = 0; i < 8; i++) wr8((uint16_t)(y - i), bus_rd8(0x900000 + (uint16_t)(s - i)));
        wr16(DP + 0x18, (uint16_t)(y - 8));
      }
      for(uint16_t n = 0; n < count && n < 512; n++) {
        const uint32_t i = lines[n][0];
        wr16(v->pairs + 2 + i, lines[n][1]);  // in low WRAM (DB $30)
        wr16(v->pairs + i, lines[n][2]);
      }
      wr16(DP + 0x22, (uint16_t)(rd16(DP + 0x22) - 1));
    }
    k = rd16(DP + 0x16);
    road_edge_send(&road, v->tab, v->rows, k);  // (two-race-15: mode 1's edges, as the race's)
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 0x0080));
  } while(rd16(DP + 0x14) < 0x0E00);
  // (the original ends the $01 stream with $8000 here; src/dsp4.c's road has no stream to end)
  wr16(DP + v->dp_rows, rd16(DP + 0x24));
  wr16(v->bands + (uint32_t)band, 0);  // Y = 0: the record's +$42 negative trapped above
  wr16(v->at22, rd16(DP + 0x22));
  wr16(v->at18, (uint16_t)(rd16(DP + 0x18) + 1));
  wr16(v->at1a, rd16(DP + 0x1A));
}

// TG3000_ROUTINE($83:D1C1) mode1_road_project_view1
void mode1_road_project_view1(void) { mode1_road_project(&mode1_proj_view1); }

// TG3000_ROUTINE($83:CD70) mode1_road_project_view2
void mode1_road_project_view2(void) { mode1_road_project(&mode1_proj_view2); }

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
static uint8_t road_object_byte(bool rom, uint16_t at) { return rom ? bus_rd8(0x900000 + at) : rd8(at); }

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
    wr16(DP + 0x30, bus_rd16(0x83ACEC + (uint32_t)rd16(DP + 0x14)));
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

// map-fw-12: mode 1's two views' second roads ($83:DA0A, $83:D612), drafted by a delegated agent
// from the listing and road_rows_project2; checked by the differential test
// map-fw-12 (tag a placeholder): mode 1's two views' second road projections ($83:DA0A, $83:D612),
// drafted by a delegated agent from the listing and road_rows_project2; to be checked by the
// differential test
// Mode 1's second road projections ($83:DA0A for the top view, player 1; $83:D612 for the bottom
// view, player 2): road_rows_project2's code ($85:B828) with each view's record, tables and
// constants (the table below). Both start PEA $8330 / PLB and end PLB / RTL, as the race's. The
// road is DSP-4 command $07, answered natively as in road_rows_project2 (dsp4-07b). Every branch
// whose target the listing leaves as incbin (never run, not disassembled) traps here.
typedef struct {
  uint16_t sel;               // the buffer selector: $00B4 / $00B6
  uint16_t x_small, x_big;    // D+$18's start (the objects' bytes, filled top down)
  uint16_t z_small, z_big;    // D+$1A (the lines' base, header word 9)
  uint16_t rec;               // the player's record: $0200 / $02B3 (+$24 +$25 +$26 +$42)
  uint16_t q;                 // the second road's place: $1EF2 / $1EFC (and +2, +4: header words 6, 7)
  uint16_t e;                 // D+$1E's base: $1EDA / $1EDC
  uint16_t sky;               // the first product's word: $017C / $0180
  uint16_t tab;               // the track tables: $3AEC / $406C (+$02 +$82 +$100 +$300 +$302 +$380 +$382 +$500)
  uint16_t rows;              // the row words: $34EC / $352C (+$80 .. +$580)
  uint16_t bands;             // the band bytes: $4D49 / $4DE1 (and +1)
  uint16_t k_band;            // the band start and header word 5: $006C / $00DC
  uint16_t dp_cmd;            // the road command's word: D+$E4 / D+$E6
  uint16_t pairs;             // the lines' pairs in low WRAM: $0E56 / $11B6 (and +2)
  uint16_t dp_rows;           // D+$24's copy: D+$94 / D+$96
  uint16_t at22, at18, at1a;  // the tail: $0168/$0160/$1E40 / $016A/$0162/$1E44
  const char* trap_cmd;       // LDA #$0010 (the colour command)
  const char* trap_in;        // the second road's place negative (incbin)
} Mode1Project2;

static const Mode1Project2 mode1_proj2_view1 = {
    0x00B4, 0x292B, 0x2A2B, 0x019C, 0x033C, 0x0200, 0x1EF2, 0x1EDA, 0x017C, 0x3AEC, 0x34EC, 0x4D49, 0x006C,
    0xE4, 0x0E56, 0x94, 0x0168, 0x0160, 0x1E40,
    "$83:DB39: mode 1's road command $10 (the colour)",
    "$83:DB51: mode 1's second road with $1EF2 negative (never run; not disassembled)",
};

static const Mode1Project2 mode1_proj2_view2 = {
    0x00B6, 0x2D2B, 0x2E2B, 0x019C, 0x033C, 0x02B3, 0x1EFC, 0x1EDC, 0x0180, 0x406C, 0x352C, 0x4DE1, 0x00DC,
    0xE6, 0x11B6, 0x96, 0x016A, 0x0162, 0x1E44,
    "$83:D741: mode 1's road command $10 (the colour)",
    "$83:D759: mode 1's second road with $1EFC negative (never run; not disassembled)",
};

static void mode1_road_project2(const Mode1Project2* v) {
  const bool small = rd16(v->sel) != 0;
  const uint16_t band = small ? 0x0023 : 0x0045;
  wr16(DP + 0x18, small ? v->x_small : v->x_big);
  wr16(DP + 0x1A, small ? v->z_small : v->z_big);
  wr16(DP + 0x1C, small ? 0x0004 : 0x01A4);
  wr16(DP + 0x14, (uint16_t)(0x0080 - ((rd16(v->rec + 0x25) >> 1) & 0x007E)));
  wr16(DP + 0x16, (uint16_t)((rd16(v->rec + 0x26) << 1) & 0x003E));
  const uint32_t x = rd16(DP + 0x16);
  const uint16_t at = rd16(DP + 0x14);
  const uint16_t ahead = xba16((uint16_t)((uint16_t)(0x0080 - at) >> 1)), behind = xba16((uint16_t)(at >> 1));
  wr16(v->rows + 0x280, rd16(v->tab + 0x380 + x));
  wr16(v->rows + 0x080, rd16(v->tab + 0x300 + x));
  uint16_t lo, hi;
  road_product32((uint16_t)((rd16(v->tab + 0x382 + x) - rd16(v->tab + 0x380 + x)) << 1),
                 (uint16_t)((rd16(v->rec + 0x24) >> 1) & 0xFF00), &lo, &hi);
  wr16(v->q, (uint16_t)(rd16(v->rec + 0x42) + hi + rd16(v->tab + 0x380 + x)));
  road_product32(rd16(v->tab + x), 0xFC00, &lo, &hi);
  wr16(v->sky, (uint16_t)(hi + (lo >= 0x8000 ? 1 : 0)));
  road_product32(rd16(v->tab + 0x82 + x), ahead, &lo, &hi);
  wr16(DP + 0x1E, (uint16_t)(rd16(v->e) - (uint16_t)(hi << 2 | lo >> 14)));
  road_product32(rd16(v->tab + 2 + x), ahead, &lo, &hi);
  wr16(DP + 0x26, (uint16_t)-(uint16_t)(hi << 2 | lo >> 14));
  road_product32(rd16(DP + 0x26), behind, &lo, &hi);
  wr16(DP + 0x2A, (uint16_t)(hi << 2 | lo >> 14));
  wr16(v->bands + (uint32_t)band, 0);
  // the second road, DSP-4 command $07, native (dsp4-07b; $10, the colour, never ran)
  const bool colour = !(rd16(DP + v->dp_cmd) & 0x8000);  // $10: the colour road (two-race-13)
  const uint32_t weights = v->dp_cmd == 0xE4 ? 0x6C33 : 0x7C73;
  const uint16_t q = rd16(v->q);
  if(q & 0x8000) tg3000_unported(v->trap_in);  // (the listing's four other tests of it: the same)
  uint16_t head[11];
  head[0] = 0;
  head[1] = (uint16_t)(q + 0x0033);
  wr16(v->bands + (uint32_t)band, v->k_band);
  head[2] = 0x0033;
  head[3] = 0xFFCB;
  head[4] = 0x00BF;
  head[5] = v->k_band;
  head[6] = rd16(v->q + 2);
  head[7] = rd16(v->q + 4);
  head[8] = 0x0180;
  head[9] = rd16(DP + 0x1A);
  head[10] = 0x00C0;
  wr16(DP + 0x22, (uint16_t)(band - 1));
  wr16(DP + 0x24, 2);
  Dsp4Road road;
  dsp4_road2_start(&road, head);
  do {
    wr16(DP + 0x30, bus_rd16(0x83ACEC + (uint32_t)rd16(DP + 0x14)));
    uint32_t r = rd16(DP + 0x24), k = rd16(DP + 0x16);
    const uint16_t words[6] = {rd16(DP + 0x30),          rd16(v->rows + 0x300 + r), rd16(v->tab + 0x382 + k),
                               rd16(v->rows + 0x100 + r), rd16(v->tab + 0x302 + k), rd16(v->tab + 0x100 + k)};
    k += 2;
    wr16(DP + 0x16, (uint16_t)k);
    wr16(v->rows + 0x280 + r, (uint16_t)(rd16(v->tab + 0x380 + k) + rd16(v->rows + 0x200 + r)));
    wr16(v->rows + 0x080 + r, (uint16_t)(rd16(v->tab + 0x300 + k) + rd16(v->rows + r)));
    uint16_t answer[2];
    static uint16_t lines[512][3];
    const uint16_t count = (uint16_t)dsp4_road2_row(&road, words, answer, lines, 512);
    wr16(v->rows + 0x180 + r, answer[0]);
    wr16(v->rows + 0x380 + r, answer[1]);
    wr16(v->rows + 0x480 + r, rd16(DP + 0x30));
    wr16(v->rows + 0x580 + r, rd16(DP + 0x14));
    wr16(DP + 0x24, (uint16_t)(r + 2));
    if(count != 0) {
      const uint32_t b = rd16(DP + 0x22);
      wr8(v->bands + b, (uint8_t)(rd8(v->bands + 1 + b) - (uint8_t)count));
      const uint16_t s = rd16(v->tab + 0x500 + (uint32_t)rd16(DP + 0x16));  // the object's bytes
      if(colour) {  // from bank $90 or $7E by the sign of the object's first byte's address (s - 7)
        const uint16_t at = (uint16_t)(s - 7);
        road_colour_object_at(((at & 0x8000) ? 0x900000 : 0x7E0000) + at, v->dp_cmd, weights);
      } else {
        const bool rom = (s & 0x8000) != 0;  // copied (MVP, top down), from bank $90 or $7E by its sign
        const uint16_t y = rd16(DP + 0x18);
        for(uint16_t i = 0; i < 8; i++) wr8((uint16_t)(y - i), road_object_byte(rom, (uint16_t)(s - i)));
        wr16(DP + 0x18, (uint16_t)(y - 8));
      }
      for(uint16_t n = 0; n < count && n < 512; n++) {
        const uint32_t i = lines[n][0];
        wr16(v->pairs + 2 + i, lines[n][1]);  // in low WRAM (DB $30)
        wr16(v->pairs + i, lines[n][2]);
      }
      wr16(DP + 0x22, (uint16_t)(rd16(DP + 0x22) - 1));
    }
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 0x0080));
  } while(rd16(DP + 0x14) < 0x0E00);
  // (the original ends the $07 stream with $8000 here; src/dsp4.c's road has no stream to end)
  wr16(DP + v->dp_rows, rd16(DP + 0x24));
  wr16(v->bands + (uint32_t)band, 0);  // Y = 0: the place negative trapped above
  wr16(v->at22, rd16(DP + 0x22));
  wr16(v->at18, (uint16_t)(rd16(DP + 0x18) + 1));
  wr16(v->at1a, rd16(DP + 0x1A));
}

// map-fw-13: mode 1's HDMA lists after its four roads ($83:DE02). The four tails are the VS race's
// vs_proj_tail from the values the roads left in memory (their D+$22 at $0164-$016A, their D+$1A at
// $1E3E-$1E44): one kind of tail per view, two on each list ($00D0, $00D2).
typedef struct {
  uint16_t list, start, in, at22, bands1, sub, d1a, pairs, r37, edge1, e0add, edge2, end, fin, k;
  const char* trap;
} Mode1Tail;

static const Mode1Tail mode1_tails[4] = {
  {0x00D0, 0x0000, 0x02F5, 0x0166, 0x4D96, 0x74, 0x1E42, 0x0AF6, 0x02EA, 0xAB28, 0x1546, 0xA79C, 0x0000, 0x1548, 0x4B,
   "$83:DE66: mode 1's list tail (view 2's first road): a never-run case"},
  {0x00D0, 0x0008, 0x0242, 0x0164, 0x4CFE, 0x04, 0x1E3E, 0x0796, 0x0237, 0xA968, 0x1536, 0xA5DC, 0x0004, 0x1538, 0xBB,
   "$83:DF62: mode 1's list tail (view 1's first road): a never-run case"},
  {0x00D2, 0x0008, 0x1EFC, 0x016A, 0x4DE2, 0x74, 0x1E44, 0x11B6, 0x02EA, 0xAB28, 0x1566, 0xA79C, 0x0004, 0x1568, 0x4B,
   "$83:E05E: mode 1's list tail (view 2's second road): a never-run case"},
  {0x00D2, 0x0008, 0x1EF2, 0x0168, 0x4D4A, 0x04, 0x1E40, 0x0E56, 0x0237, 0xA968, 0x1556, 0xA5DC, 0x0004, 0x1558, 0xBB,
   "$83:E15A: mode 1's list tail (view 1's second road): a never-run case"},
};

static void mode1_tail(const Mode1Tail* c) {
  uint16_t y = rd16(c->list);
  wr16(y, c->start);
  y = (uint16_t)(y - 3);
  wr16(DP + 0x14, 0x0068);
  if(rd16(c->in) & 0x8000) tg3000_unported(c->trap);  // (the record's +$42 word negative: incbin)
  wr16(DP + 0x16, 0x0068);
  uint16_t a = rd8(c->bands1 + (uint32_t)rd16(c->at22));
  if(a == 0) tg3000_unported(c->trap);                 // (no band line: incbin)
  a = (uint16_t)(a - c->sub);
  if(a & 0x8000) tg3000_unported(c->trap);             // (above the view: incbin)
  if(cmp_n(a, rd16(DP + 0x14))) {
    wr16(DP + 0x14, a);
    const uint16_t t = (uint16_t)(rd16(DP + 0x16) - a);
    if(t != 0) {
      wr16(y, (uint16_t)(t | 0x0080));
      wr16((uint16_t)(y + 1), (uint16_t)(rd16(c->d1a) - (uint16_t)((uint16_t)(0x0067 - a) << 2) + c->pairs));
      y = (uint16_t)(y - 3);
    }
  }
  const uint16_t r37 = rd16(c->r37);
  a = (uint16_t)(r37 + 0x0040);
  if(a & 0x8000) a = 0;  // (LDA #0: $83:DED8 and the other tails', two-race-1)
  wr16(DP + 0x16, a);
  uint16_t d = (uint16_t)(a - rd16(DP + 0x14));
  if(d & 0x8000) {
    wr16(y, (uint16_t)((uint16_t)-d | 0x0080));
    wr16(DP + 0x14, a);
    wr16((uint16_t)(y + 1), (uint16_t)((uint16_t)(a << 2) + c->edge1));
    y = (uint16_t)(y - 3);
  }
  a = (r37 & 0x8000) ? 0 : r37;
  wr16(DP + 0x16, a);
  d = (uint16_t)(a - rd16(DP + 0x14));
  if(d & 0x8000) {
    wr16(y, (uint16_t)-d);
    wr16((uint16_t)(y + 1), (uint16_t)(rd16(0x00E0) + c->e0add));
    y = (uint16_t)(y - 3);
    wr16(DP + 0x14, a);
  }
  if(rd16(DP + 0x14) != 0) {
    wr16(y, (uint16_t)(rd16(DP + 0x14) | 0x0080));
    wr16((uint16_t)(y + 1), c->edge2);
    y = (uint16_t)(y - 3);
  }
  wr16(y, c->end);
  wr16(c->list, y);
  wr16(c->fin + (uint32_t)rd16(0x00E0), (uint16_t)(c->k - r37));
}

// TG3000_ROUTINE($83:DE02) mode1_road_lists
void mode1_road_lists(void) {
  uint16_t y = rd16(0x00E8);
  wr16(0x00E8, rd16(0x00E6));
  wr16(0x00E6, rd16(0x00E4));
  wr16(0x00E4, rd16(0x00E0));
  wr16(0x00E0, y);
  y = rd16(0x1E3A);
  wr16(0x1E3A, rd16(0x1E36));
  wr16(0x1E36, rd16(0x1E32));
  wr16(0x1E32, rd16(0x1E2E));
  wr16(0x1E2E, y);
  wr16(0x00D0, y);
  y = rd16(0x1E3C);
  wr16(0x1E3C, rd16(0x1E38));
  wr16(0x1E38, rd16(0x1E34));
  wr16(0x1E34, rd16(0x1E30));
  wr16(0x1E30, y);
  wr16(0x00D2, y);
  for(int i = 0; i < 4; i++) mode1_tail(&mode1_tails[i]);
}

// TG3000_ROUTINE($83:DA0A) mode1_road_project2_view1
void mode1_road_project2_view1(void) { mode1_road_project2(&mode1_proj2_view1); }

// TG3000_ROUTINE($83:D612) mode1_road_project2_view2
void mode1_road_project2_view2(void) { mode1_road_project2(&mode1_proj2_view2); }

/*
 * Differences applied (race road_rows_project2 $85:B828 -> view 1 $83:DA0A -> view 2 $83:D612;
 * all three are $3F8 bytes, paired by offset: a view 1 address is the race's low word + $21E2,
 * a view 2 address the race's + $1DEA):
 *  selector            $00B4 -> $00B4 ($DA1E, $DDCE) -> $00B6 ($D626, $D9D6)
 *  D+$18 small/big     $292B/$2A2B -> same ($DA11/$DA26) -> $2D2B/$2E2B ($D619/$D62E)
 *  D+$1A small/big     $035C/$050C -> $019C/$033C ($DA14/$DA29) -> $019C/$033C ($D61C/$D631)
 *  D+$1C small/big     $0004/$01A4 -> same -> same
 *  record              $0224/$0225/$0226/$0242 -> same -> $02D7/$02D8/$02D9/$02F5 (rec $02B3 + $24..$42)
 *  place               $1EF2 (+$1EF4/$1EF6, head 6/7) -> same -> $1EFC (+$1EFE/$1F00)
 *  D+$1E's base        $1EDA -> same -> $1EDC
 *  first word          $017C -> same -> $0180
 *  tables (+$580)      $3AEC/$3AEE/$3B6E/$3BEC/$3DEC/$3DEE/$3E6C/$3E6E/$3FEC -> same ->
 *                      $406C/$406E/$40EE/$416C/$436C/$436E/$43EC/$43EE/$456C
 *  row words (+$40)    $34EC/$356C/$35EC/$366C/$36EC/$376C/$37EC/$386C/$396C/$3A6C -> same ->
 *                      $352C/$35AC/$362C/$36AC/$372C/$37AC/$382C/$38AC/$39AC/$3AAC
 *  band bytes          $4D49/$4D4A -> same -> $4DE1/$4DE2
 *  band start, head 5  $00DC/$00DC -> $006C/$006C ($DB65, $DB95) -> $00DC/$00DC ($D76D, $D79D)
 *  head 3              $FF5B -> $FFCB ($DB7E) -> $FFCB ($D786)
 *  head 2, 4, 8, 10    $0033, $00BF, $0180, $00C0 -> same -> same
 *  command word        D+$E4 -> D+$E4 -> D+$E6 ($D73D, $D747, $D86F)
 *  object source       $7E6C33 (colour path only; the race's ported, port-req-U) -> same -> $7E7C73
 *                      (not used: mode 1's $10 traps)
 *  lines' pairs        $0E58/$0E56 -> same -> $11B8/$11B6
 *  D+$24's copy        D+$94 -> D+$94 ($DDC9) -> D+$96 ($D9D1)
 *  tail                $0168/$0160/$1E40 -> same -> $016A/$0162/$1E44
 *  jumps               JMP $BBCE/$BB7F/$BBA2/$B9EB -> $DDB0/$DD61/$DD84/$DBCD -> $D9B8/$D969/$D98C/$D7D5
 *                      (the same offsets: labels only)
 *  traps               $10: $85:B957 (ported: road_colour_object, port-req-U) -> $83:DB39 -> $83:D741
 *                      place negative: $85:B96F -> $83:DB51 -> $83:D759 (incbin in both views, $D
 *                      bytes as the race's static code; the later tests' incbins $DB72/$DB8F/$DBB2/
 *                      $DDDE and $D77A/$D797/$D7BA/$D9E6 are unreachable after it)
 *
 * Checked mechanically: a script pairing the three listings by offset from the entry found every
 * differing operand in the list above; the rest are the labels, and the five incbin per view sit
 * exactly where the race's static (never-run) code is ($D, 6, 6, 7, $D bytes).
 *
 * Unsure:
 *  - The colour path's per-row exchanges ($BA8C..$BB7F in the race; $83:DC6E..$DD61 and
 *    $83:D876..$D969, decoded rather than incbin in both views, as the race's, which its bench row
 *    holes as never run live) are not ported, as in the
 *    race C: D+$E4 / D+$E6 positive traps before the row loop. If a mode 1 movie ever sends $10,
 *    view 1 or 2 traps at its LDA #$0010.
 *  - head[3] $FFCB, as in the first road's views (src/dsp4.c's second road: whether it reads that
 *    word was not checked here; the race sends $FF5B).
 *  - The place negative arithmetic (head words 1, 2, 5, 9, the band start, the end clamp) is
 *    absent, not computed after the trap as in the race C: the listing has incbin there.
 *    tg3000_unported does not return, so the end's band store is always 0.
 *
 * Adapter (not written), as call_road_rows_project2 with the place non-negative; the existing
 * mode1_project_out fits as is:
 *   view 1: mode1_road_project2_view1(); mode1_project_out(out, 0x00B4, 0x0160);
 *   view 2: mode1_road_project2_view2(); mode1_project_out(out, 0x00B6, 0x0162);
 * i.e. RTL; A = D+$1A, X = the band ($23 when the selector is non-zero, else $45), Y = $0160 /
 * $0162 (D+$18 + 1), N set, Z clear (PLB of $83), C set (the rows' CMP #$0E00; the CMP #4 is in
 * the incbin), V clear, DB = $83. Row: entry $83DA0A end $83DE02 / entry $83D612 end $83DA0A,
 * .rtl, M16/X16, fixedD, .db = $83. Holes (the race row's, moved by offset):
 *   view 1: {83DB39,83DB41} {83DB51,83DB5E} {83DB72,83DB78} {83DB8F,83DB95} {83DBB2,83DBB9}
 *           {83DC6E,83DD61} {83DDDE,83DDEB}
 *   view 2: {83D741,83D749} {83D759,83D766} {83D77A,83D780} {83D797,83D79D} {83D7BA,83D7C1}
 *           {83D876,83D969} {83D9E6,83D9F3}
 * The race row has a fuzz (fuzz_road_rows_project2, D+$E4 negative, objects from bank $7E or $90);
 * the first road's views have none (.replays = 8). A fuzz for these would need the view's own
 * tables (tab + $500 for the object pointer, rows + $300/$100 for the row words) and D+$E6.
 */

// TG3000_ROUTINE($85:B36F) race_road_frame_alt
uint16_t race_road_frame_alt(void) {
  road_rows_project();
  road_rows_project2();
  wr16(0x1E46, rd16(0x00D0));
  wr16(0x1E4A, rd16(0x00D0));
  (void)scroll_tables_build();
  for(uint32_t i = 0; i < 8; i += 2) wr16(0x016C + i, rd16(0x015C + i));
  wr16(0x01DC, rd16(0x00E0));
  wr16(0x01DE, rd16(0x00E0));
  return race_bands_merge();
}

// map-fw-14: mode 1's road for one view's frame ($85:BF1C top, $85:BF4A bottom): race_road_frame's
// counterparts with mode 1's roads, their HDMA lists and a band merge. ($85:BED1, both views, runs
// once on demo_mode1, interrupted: not ported yet.)
// TG3000_ROUTINE($85:BF1C) mode1_road_frame_view1
uint16_t mode1_road_frame_view1(void) {
  mode1_road_project_view1();
  mode1_road_project2_view1();
  mode1_road_lists();
  wr16(0x1E46, rd16(0x00D0));
  wr16(0x1E48, rd16(0x00D2));
  wr16(0x016C, rd16(0x015C));
  wr16(0x0170, rd16(0x0160));
  wr16(0x01DC, rd16(0x00E0));
  return race_bands_merge();
}

// TG3000_ROUTINE($85:BF4A) mode1_road_frame_view2
uint16_t mode1_road_frame_view2(void) {
  mode1_road_project_view2();
  mode1_road_project2_view2();
  mode1_road_lists();
  wr16(0x1E4A, rd16(0x00D0));
  wr16(0x1E4C, rd16(0x00D2));
  wr16(0x016E, rd16(0x015E));
  wr16(0x0172, rd16(0x0162));
  wr16(0x01DE, rd16(0x00E0));
  return race_bands_merge2();
}

// TG3000_ROUTINE($85:B3A9) race_road_frame
uint16_t race_road_frame(void) {
  road_rows_project();
  road_rows_project2();
  (void)scroll_tables_build();
  wr16(0x1E46, rd16(0x00D0));
  wr16(0x1E48, rd16(0x00D2));
  wr16(0x016C, rd16(0x015C));
  wr16(0x0170, rd16(0x0160));
  wr16(0x01DC, rd16(0x00E0));
  return race_bands_merge();
}

// TG3000_ROUTINE($8A:84B9) objects_scatter_init
void objects_scatter_init(void) {
  uint16_t y = 0xFE84;
  for(uint32_t x = 0; x != 0x20; x += 2) {
    wr16(0x0510 + x, 0xFFFF);
    wr16(0x054C + x, 0xFFFF);
    wr16(0x0588 + x, 0xFFFF);
    wr16(0x0810 + x, 0x0402);
    wr16(0x084C + x, 0x0403);
    wr16(0x0888 + x, 0x0403);
    wr16(0x0710 + x, y);
    wr16(0x074C + x, y);
    wr16(0x0788 + x, y);
    wr16(0x0610 + x, rng_next(DP + 0x10, 0));
    wr16(0x064C + x, rng_next(DP + 0x10, 0));
    const uint16_t r = rng_next(DP + 0x10, 0);
    wr16(0x0688 + x, r);
    wr16(DP + 0x88, r);
    y = (uint16_t)(y + 0x000F);
  }
}

static uint16_t adc16(uint16_t a, uint16_t b, uint32_t* carry) {
  const uint32_t s = (uint32_t)a + b + *carry;
  *carry = s >> 16;
  return (uint16_t)s;
}

// TG3000_ROUTINE($8A:898F) screen_objects_place
uint16_t screen_objects_place(void) {
  if(rd16(DP + 0x5E) != 0) return rd16(DP + 0x5E);  // never run
  const uint16_t x0 = rd16(DP + 0x3C);
  wr16(DP + 0x3C, (uint16_t)((x0 >> 2) - 0x0100));
  if(!((uint16_t)(rd16(DP + 0x3C) - 0x0120) & 0x8000)) {  // never run
    wr16(DP + 0x3C, x0);
    wr16(DP + 0x5E, (uint16_t)(rd16(DP + 0x5E) + 1));
    objects_scatter_init();
    return (uint16_t)(0xFE84 + 16 * 0x000F);
  }
  uint16_t v = (uint16_t)(rd16(DP + 0x3C) + 0x0030);
  wr16(0x0602, v);
  wr16(0x0606, v);
  v = (uint16_t)(v + 0x0010);
  wr16(0x0604, v);
  wr16(0x0608, v);
  const uint16_t y0 = rd16(DP + 0x3E);
  wr16(DP + 0x3E, (uint16_t)(y0 >> 2));
  v = (uint16_t)(rd16(DP + 0x3E) + 0x0008);
  wr16(0x0702, v);
  wr16(0x0704, v);
  v = (uint16_t)(v + 0x0010);
  wr16(0x0706, v);
  wr16(0x0708, v);
  for(uint16_t x = 0, n = 6; n != 0; n--, x = (uint16_t)(x + 24)) {
    table_062a_fill(x);
    wr16(DP + 0x3E, (uint16_t)(rd16(DP + 0x3E) + 0x0010));
  }
  for(uint32_t x = 0, y = 0x48; y != 0; x += 2, y--) {
    uint16_t kind = rd16(0x8152 + x);  // bank $7E
    if(kind == 4) continue;
    if(y < 0x32) kind |= 0x3000;
    wr16(0x082A + x, kind);
    wr16(0x052A + x, 1);
  }
  wr16(DP + 0x3E, y0);
  wr16(DP + 0x3C, x0);
  uint32_t c = 0;
  v = rd16(0x072A);
  for(int col = 0; col < 3; col++) {
    v = adc16(v, col == 0 ? 0x0010 : 0x0008, &c);
    for(uint32_t k = 0; k < 8; k += 2) wr16(0x0712 + 8 * (uint32_t)col + k, v);
  }
  v = rd16(0x062A);
  for(int row = 0; row < 4; row++) {
    v = adc16(v, row == 0 ? 0x0050 : 0x0008, &c);
    for(uint32_t k = 0; k < 0x18; k += 8) wr16(0x0612 + 2 * (uint32_t)row + k, v);
  }
  return v;
}

#define SCENE(o) (DP + (o))
static void scene_inc(uint32_t a) { wr16(a, (uint16_t)(rd16(a) + 1)); }
static bool scene_dec(uint32_t a) {  // DEC: true when it reaches 0
  wr16(a, (uint16_t)(rd16(a) - 1));
  return rd16(a) == 0;
}

// $8A:83BA: the 12-word row at $7E:BDF2 + D+$78 into $0812, $0512 = $FFFF
static void scene_row_copy(void) {
  for(uint32_t y = 0, x = rd16(SCENE(0x78)); y != 0x18; y += 2, x += 2) {
    wr16(0x0812 + y, rd16(0xBDF2 + (uint32_t)(uint16_t)x));
    wr16(0x0512 + y, 0xFFFF);
  }
}

// $8A:8524: the 16 objects' three bytes stepped by D+$8A, D+$8A - 1, D+$8A - 2
static void scene_objects_jitter(void) {
  for(int32_t x = 0x1E; x >= 0; x -= 2) {
    const uint16_t j = rd16(SCENE(0x8A));
    wr16(0x0610 + (uint32_t)x, (uint16_t)((rd16(0x0610 + (uint32_t)x) + j) & 0x00FF));
    wr16(0x064C + (uint32_t)x, (uint16_t)((rd16(0x064C + (uint32_t)x) + (uint16_t)(j - 1)) & 0x00FF));
    wr16(0x0688 + (uint32_t)x, (uint16_t)((rd16(0x0688 + (uint32_t)x) + (uint16_t)(j - 2)) & 0x00FF));
  }
}

// $8A:855A: D+$7E = by; 112 words from $0710 moved by it
static void scene_rows_move(uint16_t by) {
  wr16(SCENE(0x7E), by);
  for(int32_t x = 0xDE; x >= 0; x -= 2) wr16(0x0710 + (uint32_t)x, (uint16_t)(rd16(0x0710 + (uint32_t)x) + by));
}

static void scene_slide(void) {
  wr16(SCENE(0x54), 0);
  wr16(SCENE(0x3C), (uint16_t)(rd16(SCENE(0x3C)) + rd16(SCENE(0x56))));
  wr16(SCENE(0x36), (uint16_t)(rd16(SCENE(0x36)) - rd16(SCENE(0x56))));
}

// TG3000_ROUTINE($8A:82C0) scene_step
void scene_step(void) {
  if(rd16(SCENE(0x48)) != 0) {
    wr16(SCENE(0x48), (uint16_t)(rd16(SCENE(0x48)) - 1));
    return;
  }
  switch(rd16(SCENE(0x44))) {
    case 0x82CA:
      scene_slide();
      if(scene_dec(SCENE(0x46))) {
        wr16(SCENE(0x46), 0x0040);
        wr16(SCENE(0x44), 0x82EC);
      }
      (void)scene_lead_sprite_place();
      break;
    case 0x82EC:
      scene_slide();
      scene_inc(SCENE(0x60));
      if(!(rd16(SCENE(0x60)) & 1) && rd16(SCENE(0x56)) != 0) wr16(SCENE(0x56), (uint16_t)(rd16(SCENE(0x56)) - 1));
      (void)scene_lead_sprite_place();
      if(scene_dec(SCENE(0x46))) {
        wr16(SCENE(0x48), 0x0008);
        wr16(SCENE(0x46), 0x0036);
        wr16(SCENE(0x44), 0x833D);
      }
      break;
    case 0x8322:  // never run, from here on
      scene_inc(SCENE(0x58));
      break;
    case 0x833D:
      scene_inc(0x0600);
      if(rd16(0x0600) == 0x006C) wr16(SCENE(0x42), 1);
      if(scene_dec(SCENE(0x46))) {
        wr16(SCENE(0x48), 0x0008);
        wr16(SCENE(0x46), 0);
        wr16(SCENE(0x44), 0x8361);
      }
      break;
    case 0x8361: {
      wr16(SCENE(0x48), 0x0006);
      uint16_t x = rd16(SCENE(0x46));
      wr16(0x0800, rd16(0x8096 + (uint32_t)x));  // bank $7E
      x = (uint16_t)(x + 2);
      if(x == 0x0024) {
        wr16(0x0500, 0);
        wr16(SCENE(0x48), 0x0020);
        wr16(SCENE(0x44), 0x8393);
        wr16(SCENE(0x46), 0x000E);
        wr16(SCENE(0x5A), 1);
        scene_inc(SCENE(0x5C));
      } else wr16(SCENE(0x46), x);
      break;
    }
    case 0x8393:
      scene_inc(SCENE(0x4E));
      if(rd16(SCENE(0x4E)) & 0x0007) break;
      scene_inc(SCENE(0x5C));
      if(scene_dec(SCENE(0x46))) {
        wr16(SCENE(0x44), 0x83D6);
        wr16(SCENE(0x46), 0x005A);
        wr16(SCENE(0x56), 0);
        wr16(SCENE(0x5A), 2);
        wr16(SCENE(0x78), 0);
        scene_row_copy();
      }
      break;
    case 0x83D6: {
      wr16(SCENE(0x38), (uint16_t)(rd16(SCENE(0x38)) + rd16(SCENE(0x56))));
      scene_inc(SCENE(0x60));
      if(!(rd16(SCENE(0x60)) & 0x000F)) scene_inc(SCENE(0x56));
      if(scene_dec(SCENE(0x46))) {
        wr16(SCENE(0x44), 0x8412);
        wr16(SCENE(0x46), 0x0010);
        scene_inc(SCENE(0x54));
      }
      const uint16_t a = (uint16_t)(rd16(SCENE(0x4C)) + 0x0049);  // - $FFB7
      if(!((uint16_t)(a - 0x0015) & 0x8000)) break;
      wr16(SCENE(0x4E), (uint16_t)(a << 3));
      wr16(SCENE(0x78), (uint16_t)((uint16_t)(a << 4) + rd16(SCENE(0x4E))));
      scene_row_copy();
      break;
    }
    case 0x8412:
      scene_inc(0x0160);
      if(rd16(0x0160) & 0x0003) break;
      scene_inc(SCENE(0x74));
      wr16(SCENE(0x76), (uint16_t)(rd16(SCENE(0x76)) - 1));
      if(scene_dec(SCENE(0x46))) {
        wr16(SCENE(0x44), 0x843D);
        wr16(SCENE(0x46), 0x0370);
        wr16(SCENE(0x48), 0x0006);
        wr16(SCENE(0x56), 0);
        wr16(0x050A, 0);
        wr16(0x050C, 0);
      }
      break;
    case 0x843D:
      scene_objects_jitter();
      wr16(SCENE(0x42), 2);
      wr16(SCENE(0x3C), (uint16_t)(rd16(SCENE(0x3C)) + rd16(SCENE(0x56)) + rd16(SCENE(0x56))));
      scene_inc(SCENE(0x60));
      if(!(rd16(SCENE(0x60)) & 1)) {
        uint16_t a = rd16(SCENE(0x56));
        if(a == 0x0063) {
          wr16(SCENE(0x5A), 3);
          scene_inc(SCENE(0x56));
          a = 3;  // the LDA #3 is what the next CMP sees
        }
        if(!((uint16_t)(a - 0x0064) & 0x8000)) {
          wr16(SCENE(0x62), (uint16_t)(rd16(SCENE(0x62)) - 1));
          if(!((uint16_t)(rd16(SCENE(0x34)) - 0x0100) & 0x8000)) wr16(SCENE(0x62), (uint16_t)(rd16(SCENE(0x62)) - 1));
          scene_rows_move(1);
          const uint16_t w = (uint16_t)(rd16(0x2C01) - 4);  // bank $7E
          wr16(0x2C01, w);
          wr16(0x2C04, (uint16_t)(w + 0x0200));
          if((uint16_t)(rd16(SCENE(0x34)) - 0x01E0) & 0x8000) wr16(SCENE(0x34), (uint16_t)(rd16(SCENE(0x34)) + 8));
        }
        if(rd16(SCENE(0x56)) != 0x00AA) scene_inc(SCENE(0x56));
      }
      if(scene_dec(SCENE(0x46))) {
        wr16(SCENE(0x46), 0x0046);
        wr16(SCENE(0x44), 0x856D);
      }
      break;
    case 0x856D: {
      scene_objects_jitter();
      const uint16_t a = rd16(SCENE(0x34));
      if(a == 0 || (a & 0x8000)) {
        wr16(SCENE(0x34), 0);
        wr16(SCENE(0x42), 1);
      } else {
        wr16(SCENE(0x38), (uint16_t)(rd16(SCENE(0x38)) + 2));
        wr16(SCENE(0x36), (uint16_t)(rd16(SCENE(0x36)) + 2));
        scene_rows_move(1);
      }
      if(scene_dec(SCENE(0x46))) wr16(SCENE(0x44), 0x8322);
      else if(rd16(SCENE(0x46)) == 0x0032) {
        wr16(SCENE(0x98), 0);
        wr16(SCENE(0x96), 0xFFC0);
      }
      break;
    }
    default:  // no state the game sets
      break;
  }
}

// TG3000_ROUTINE($80:B7E7) split_screen_setup
void split_screen_setup(uint16_t ret, uint8_t db) {
  for(uint32_t i = 0; i < 0x2C; i++) {
    wr8(0x0196 + i, bus_rd8(0x84A2EF + i));
    wr8(0x0296 + i, bus_rd8(0x84A2EF + i));
  }
  static const uint16_t cleared[] = {0x01C2, 0x02C2, 0x0164, 0x0264, 0x0196, 0x0296, 0x019A, 0x029A, 0x0176, 0x0276};
  for(unsigned i = 0; i < sizeof cleared / sizeof cleared[0]; i++) wr16(cleared[i], 0);
  const uint16_t mode = rd16(0x03DC);
  if(!(mode & 0x000F) || (mode & 0x0030) == 0x0010) wr16(0x0276, (uint16_t)(rd16(0x0276) | 0x0020));  // the $10 test: never run
  static const uint16_t words[][2] = {
    {0x01C4, 0x0500}, {0x02C4, 0x0700}, {0x015C, 0}, {0x025C, 0x4000}, {0x015E, 0}, {0x025E, 0x8000},
    {0x0170, 0}, {0x0172, 0x0400}, {0x0174, 0x0400}, {0x016E, 0x0900}, {0x016C, 0x0D00}, {0x0270, 0x0800},
    {0x0272, 0x0C00}, {0x0274, 0x0C00}, {0x026E, 0x1100}, {0x026C, 0x1500}, {0x01E7, 0}, {0x01E8, 0},
    {0x02E7, 0x7400}, {0x02E8, 0x0074}, {0x018A, 0}, {0x018C, 0}, {0x018E, 0}, {0x028A, 0x0100},
    {0x028C, 0x0100}, {0x028E, 0x0100}, {0x01EC, 0xB94F}, {0x02EC, 0xB94F}, {0x0192, 0}, {0x0292, 0x001B},
    {0x0194, 0}, {0x0294, 0x002F}};
  for(unsigned i = 0; i < sizeof words / sizeof words[0]; i++) wr16(words[i][0], words[i][1]);
  for(uint32_t x = 0x0200; x != 0; x -= 2) {
    wr16(0x08FE + x, 0xE0E0);
    wr16(0x0CFE + x, 0xE0E0);
    wr16(0x10FE + x, 0xE0E0);
    wr16(0x14FE + x, 0xE0E0);
    wr16(0x0AFE + x, 0);
    wr16(0x0EFE + x, 0);
    wr16(0x12FE + x, 0);
    wr16(0x16FE + x, 0);
  }
  (void)wait_frames(1);
  wr16(0x0278, 0x1D8C);
  wr16(0x1D8D, 0x0200);
  wr16(0x1D8F, 0);
  wr16(0x1D91, 0);
  wr16(0x1D93, 0);
  wr8(0x1D95, db);
  wr8(0x1D96, 0);
  wr16(0x1D97, 0xB94E);
  wr8(0x1D99, 0x80);
  wr16(0x1D9A, ret);
  wr16(0x0008, 0xB97B);
  platform_set_irq_v(0x006C);
  platform_set_irq_h(0x0010);
  platform_set_interrupts(0xB1);
  wr16(0x0005, 0xBC9B);  // then CLI
}

// TG3000_ROUTINE($8A:891C) title_scene_load
void title_scene_load(void) {
  (void)decompress_to_vram(DP, 0x7E, 0x8256, 0x2000);
  (void)decompress_to_vram(DP, 0x7E, 0xB385, 0x2A00);
  (void)decompress_to_vram(DP, 0x7E, 0x9F07, 0x3000);
  wr16(DP + 0x14, 0x007E);
  upload_vram_now(0x3600, 0x7E, 0xA071, 0x0800);
  wr16(DP + 0x5A, 0);
  wr16(DP + 0x3C, 0);
  wr16(DP + 0x3E, 0x0200);
  (void)screen_objects_place();
  wr16(DP + 0x36, 3);
  wr16(DP + 0x4A, 0);  // 3 / 4
  wr16(DP + 0x38, 0);
  wr16(DP + 0x4C, 0);
  wr16(0x0600, 0xFF36);
  wr16(0x0700, 0x009B);
  wr16(0x0800, 0x0100);
  wr16(0x0500, 1);
}

// TG3000_ROUTINE($8A:8768) track_preview_maybe
bool track_preview_maybe(void) {
  const uint16_t track = rd16(0x1536);
  if(!(bus_rd16(0x8A9351 + (uint32_t)(uint16_t)(track << 3)) & 0x0002)) return false;
  track_tiles_preview(track);
  return true;
}

// The HUD's set markers and badge at a player's places ($82:8961; mode 1's two copies at $82:B234,
// two-race-31): four marker words at `vram` (a set marker's word is stepped over: the original
// reads VMDATA, the value unused), then the badge's four words at `badgeVram` when `badge` is set.
static void hud_markers_at(uint16_t vram, uint16_t flags, uint16_t badge, uint16_t badgeVram) {
  bool written = false;
  for(uint16_t i = 0; i < 4; i++)
    if(rd8(flags + i) == 0) {
      video_write_vram_word((uint16_t)(vram + i), 0x0157);
      written = true;
    }
  if(rd8(badge) != 0) {
    for(uint16_t i = 0; i < 4; i++) video_write_vram_word((uint16_t)(badgeVram + i), bus_rd16(0x83A4FC + 2 * (uint32_t)i));
    written = true;
  }
  if(!written) video_set_vram_address(vram);  // all four set, no badge: the address stays set
}

void hud_markers_put(void) {
  video_note_hud_run(HUD_RUN_MARKERS, 0x7C57);  // (port request T)
  if(rd8(0x03A7) != 0) video_note_hud_run(HUD_RUN_BADGE, 0x7F45);
  hud_markers_at(0x7C57, 0x0398, 0x03A7, 0x7F45);
}

// TG3000_ROUTINE($82:8961) hud_markers_write
void hud_markers_write(void) {
  hud_markers_put();
  race_hud_digits();
}

// D = dp ($0200); DB = $30 inside (chip at $8000), $83 on return; all DSP-4 use is command 0

static uint16_t xba16b(uint16_t v) { return (uint16_t)(v << 8 | v >> 8); }
static void mul32(uint16_t a, uint16_t b, uint16_t* lo, uint16_t* hi) {
  const uint32_t p = (uint32_t)dsp4_multiply((int16_t)a, (int16_t)b);
  *lo = (uint16_t)p;
  *hi = (uint16_t)(p >> 16);
}
// (hi:lo at dp+o) += (h:l), 32-bit
static void add32(uint32_t lo_at, uint32_t hi_at, uint16_t l, uint16_t h) {
  const uint32_t s = (uint32_t)rd16(lo_at) + l;
  wr16(lo_at, (uint16_t)s);
  wr16(hi_at, (uint16_t)(rd16(hi_at) + h + (s >> 16)));
}

// $83:F6E1 (never run): ($011E:$011C) * $1E9E -> $0114/$0116/$0118
static void car_step_product(void) {
  uint16_t lo, hi;
  mul32(rd16(0x011C), rd16(0x1E9E), &lo, &hi);
  wr16(0x0118, 0);
  wr16(0x0114, lo);
  wr16(0x0116, hi);
  if(hi & 0x8000) wr16(0x0118, 0xFFFF);
  uint16_t a = rd16(0x011E);
  if(rd16(0x011C) & 0x8000) a++;
  mul32(a, rd16(0x1E9E), &lo, &hi);
  const uint32_t s = (uint32_t)rd16(0x0116) + lo;
  wr16(0x0116, (uint16_t)s);
  wr16(0x0118, (uint16_t)(rd16(0x0118) + hi + (s >> 16)));
}

// $83:F590 / $83:F5EA: D+$4C counts the frames down; at 0, with no sound request queued
// ($0463), D+$4C = $10 and sound_request_cooldown(message)
static void scene_timer_ping(uint16_t dp, uint16_t message) {
  const uint32_t at = (uint32_t)dp + 0x4C;
  const uint16_t t = (uint16_t)(rd16(at) - rd16(0x1E9E));
  wr16(at, t);
  if(!(t & 0x8000)) return;
  wr16(at, 0);
  if(rd16(0x0463) & 0x00FF) return;
  wr16(at, 0x0010);
  (void)sound_request_cooldown(dp, message, rd16(0x1EBE), 0);
}

// TG3000_ROUTINE($83:EAC6) player_car_frame
void player_car_frame(uint16_t dp) {
  #define P(o) ((uint32_t)dp + (o))
  uint16_t lo, hi;
  const uint16_t steps = rd16(0x1E9E);
  if(rd16(0x1ECE) != 0) {  // following: only the view's distance
    if(rd16(0x1ECE) & 0x8000) follow_car_step(dp);
    if(rd16(0x1E9C) & 0x0001) {
      mul32(0x0060, xba16b(steps), &lo, &hi);
      add32(P(0x12), P(0x14), lo, hi);
      if(rd16(P(0x14)) >= 0x0009) {
        wr16(P(0x14), 0x0009);
        wr16(P(0x12), 0xFFFF);
      }
    }
    mul32(0xFFE0, xba16b(steps), &lo, &hi);
    add32(P(0x12), P(0x14), lo, hi);
    if(rd16(P(0x14)) & 0x8000) {
      wr16(P(0x12), 0);
      wr16(P(0x14), 0);
    }
    return;
  }
  wr16(0x013A, 0);
  wr16(0x013C, 0);
  if((rd16(0x1E9C) & 0x0010) && rd16(P(0x31)) == 0) {
    if(rd8(P(0x4E)) != 0) {
      wr16(P(0x4E), (uint16_t)(rd16(P(0x4E)) - 1));
      wr16(P(0x31), rd16(0x1EB6));
      (void)sound_request_cooldown(dp, 0xFF1B, rd16(0x1EBE), 0x003C);
    } else (void)sound_request_cooldown(dp, 0xFF1C, rd16(0x1EBE), 0);
  }
  {
    const uint16_t a = (uint16_t)(rd16(P(0x31)) - rd16(0x1E9E));
    wr16(P(0x31), (a & 0x8000) ? 0 : a);
  }
  if(rd16(0x1E9C) & 0x0080) {
    wr16(0x1E9C, (uint16_t)(rd16(0x1E9C) & ~0x0080));
    if(rd16(P(0x1A)) == 0 && rd8(P(0x51)) != 0) {
      wr16(P(0x51), (uint16_t)(rd16(P(0x51)) - 1));
      if(!(rd16(P(0x44)) & 0x0020)) {
        wr16(P(0x44), (uint16_t)(rd16(P(0x44)) | 0x0120));
        wr16(P(0x1A), 5);
        (void)sound_request_cooldown(dp, 0xFF29, rd16(0x1EBE), 0);
        const uint32_t car = rd16(0x1EBA);
        wr16(0xFADE + car, (uint16_t)(rd16(0xFADE + car) | 0x0008));
        wr16(P(0x5E), 0x0020);
        wr16(P(0x70), rd16(P(0x10)));
        wr16(P(0x72), rd16(P(0x10)));
      }
    }
  }
  if(rd16(0x1E9C) & 0x0020) {
    wr16(0x1E9C, (uint16_t)(rd16(0x1E9C) & ~0x0020));
    if(rd16(P(0x1A)) == 0) {  // (its AND #$7FFF / DEC / CMP #5 tests see A = 0)
      wr16(P(0x7E), 0);
      wr16(P(0x1A), 1);
      (void)sound_request_cooldown(dp, 0xFF1D, rd16(0x1EBE), 0);
    }
  }
  if(!(rd16(0x1F31) & 0x8000) && !(rd16(P(0x7E)) & 0x8000)) {
    const uint16_t x = rd16(P(0x7E)), a = (uint16_t)(x + rd16(0x1E9E));
    wr16(P(0x7E), a);
    if((x < 0x0054 && a >= 0x0054) || (x >= 0x0054 && x < 0x0058 && a >= 0x0058))
      (void)sound_request_cooldown(dp, 0x7F21, rd16(0x1EBE), 0);
  }
  if((rd16(0x1E9C) & 0x0040) && (rd16(P(0x50)) & 0x007F) && !(rd16(P(0x81)) & 0x8000)) {  // (EC33)
    const uint8_t s = (uint8_t)(rd8(0x1E9E) << 3);
    const uint16_t t = (uint16_t)(rd8(P(0x80)) + (uint8_t)~s + 1);
    wr8(P(0x80), (uint8_t)t);
    wr8(P(0x50), (uint8_t)(rd8(P(0x50)) - ((t >> 8) ? 0 : 1)));
    uint16_t x = rd16(P(0x81));
    bool record = x == 0;  // the player's record (ECAA) with X = 0
    if(!record && (rd16(0x03DC) & 0x000F) && x == 0x0035) {  // never run
      x = 0x00B3;
      record = true;
    }
    if(!record) {  // a car's (EC68)
      const uint32_t c = x;
      wr16(0x011C, rd16(0xFAC9 + c));
      wr16(0x011E, rd16(0xFACB + c));
      car_step_product();
      const uint32_t s1 = (uint32_t)rd16(0xFAC9 + c) - rd16(0x0115);
      wr16(0xFAC9 + c, (uint16_t)s1);
      const uint16_t h = (uint16_t)(rd16(0xFACB + c) - rd16(0x0117) - ((s1 >> 16) ? 1 : 0));
      wr16(0xFACB + c, h);
      if(h & 0x8000) {
        wr16(0xFAC9 + c, 0);
        wr16(0xFACB + c, 0);
      }
      wr16(0x013C, (uint16_t)(rd16(0x013C) - rd16(0x0116)));
    } else {  // never run (ECAA)
      const uint32_t r = x;
      wr16(0x011C, rd16(0x020E + r));
      wr16(0x011E, rd16(0x0210 + r));
      car_step_product();
      mul32(rd16(0x0116), rd16(0x0295 + r), &lo, &hi);
      const uint32_t s1 = (uint32_t)rd16(0x0216 + r) - lo;
      wr16(0x0216 + r, (uint16_t)s1);
      uint16_t h = (uint16_t)(rd16(0x0218 + r) - hi - ((s1 >> 16) ? 1 : 0));
      if(h & 0x8000) {
        wr16(0x0216, 0);  // the original's STZ is not indexed
        h = 0;
      }
      wr16(0x0218 + r, h);
      wr16(0x013C, (uint16_t)(rd16(0x013C) - rd16(0x0117)));
    }
  }
  // ECF6
  mul32(rd16(P(0x16)), rd16(0x1E9E), &lo, &hi);
  wr16(0x0136, lo);
  wr16(0x0138, hi);
  {
    uint16_t a = rd16(P(0x18));
    if(rd16(P(0x16)) & 0x8000) a++;
    mul32(a, rd16(0x1E9E), &lo, &hi);
    wr16(0x0138, (uint16_t)(rd16(0x0138) + lo));
  }
  if(!(rd16(0x1F31) & 0x8000) && rd16(P(0x58)) != 0) {
    mul32(rd16(P(0x17)), 0x3000, &lo, &hi);
    mul32(rd16(0x1E9E), hi, &lo, &hi);  // the answer's second word is skipped by a write
    const uint32_t s1 = (uint32_t)rd16(P(0x56)) - lo;
    wr16(P(0x56), (uint16_t)s1);
    const uint16_t h = (uint16_t)(rd16(P(0x58)) - ((s1 >> 16) ? 1 : 0));
    wr16(P(0x58), (h & 0x8000) ? 0 : h);
  }
  wr16(0x0134, rd16(0x1E9E));
  do {  // ED8A: one step per frame counted in $1E9E
    if(rd16(0x1E9C) & 0x0001) {
      uint16_t a = rd16(P(0x48)) ? 0x2400 : 0;
      if(rd16(P(0x31))) a = (uint16_t)(a + rd16(0x1EB4));
      a = (uint16_t)(a + rd16(0x1EA8));
      if(!(rd16(P(0x44)) & 0x0010)) a = (uint16_t)(a >> 1);
      mul32(a, rd16(0x1EA6), &lo, &hi);
      wr16(0x0114, (uint16_t)((lo >> 8) & 0x00FF));
      uint16_t h = hi;
      if(h & 0xFF80) h = 0x007F;
      const uint16_t v = (uint16_t)(((h << 8) & 0xFF00) | rd16(0x0114));
      mul32(v, 1, &lo, &hi);
      add32(P(0x16), P(0x18), lo, hi);
    }
    // EDF9
    const uint16_t d = (uint16_t)(rd16(0x1EA4) - rd16(0x1EC0));
    mul32(rd16(P(0x17)), rd16(P(0x17)), &lo, &hi);
    const uint16_t sq_lo = lo;
    uint16_t sq_hi = hi;
    if(sq_lo & 0x8000) sq_hi++;
    mul32(sq_lo, d, &lo, &hi);
    wr16(0x0114, lo);
    wr16(0x0116, hi);
    wr16(0x0118, (hi & 0x8000) ? 0xFFFF : 0);
    mul32(sq_hi, d, &lo, &hi);
    add32(0x0116, 0x0118, lo, hi);
    wr16(0x011A, 0);
    {
      const uint32_t s1 = (uint32_t)rd16(P(0x16)) - rd16(0x0117);
      wr16(P(0x16), (uint16_t)s1);
      wr16(P(0x18), (uint16_t)(rd16(P(0x18)) - rd16(0x0119) - ((s1 >> 16) ? 1 : 0)));
    }
    mul32(d, 1, &lo, &hi);
    {
      const uint32_t s1 = (uint32_t)rd16(P(0x16)) - lo;
      wr16(P(0x16), (uint16_t)s1);
      const uint16_t h = (uint16_t)(rd16(P(0x18)) - hi - ((s1 >> 16) ? 1 : 0));
      wr16(P(0x18), h);
      if(h & 0x8000) {
        wr16(P(0x16), 0);
        wr16(P(0x18), 0);
      }
    }
    wr16(0x0134, (uint16_t)(rd16(0x0134) - 1));
  } while(rd16(0x0134) != 0);
  // EEA0
  if(!(rd16(P(0x44)) & 0x0010)) {
    const uint16_t x = (rd16(0x1E9C) & 0x0001) ? 0xFFF0 : 0xFFC0;
    mul32(x, xba16b(rd16(0x1E9E)), &lo, &hi);
    add32(P(0x12), P(0x14), lo, hi);
    uint16_t a = rd16(P(0x14));
    if(a & 0x8000) {
      wr16(P(0x14), 0);
      wr16(P(0x12), 0);
      a = 0;
    }
    if(a <= rd16(P(0x18))) {
      wr16(P(0x44), (uint16_t)(rd16(P(0x44)) | 0x0010));
      wr16(P(0x12), rd16(P(0x16)));
      wr16(P(0x14), rd16(P(0x18)));
    }
  } else {
    wr16(P(0x12), rd16(P(0x16)));
    wr16(P(0x14), rd16(P(0x18)));
  }
  // EEEF
  mul32(rd16(P(0x17)), (uint16_t)(rd16(0x1EA0) >> 1), &lo, &hi);
  wr16(P(0x0E), (uint16_t)(lo << 1));
  wr16(P(0x10), (uint16_t)(hi << 1 | lo >> 15));
  {
    const uint16_t a = rd16(P(0x17));
    bool step = true;
    if(a >= rd16(0x1EAA)) wr16(P(0x1F), (uint16_t)(rd16(P(0x1F)) + 1));
    else if(a >= rd16(0x1EAC)) step = false;  // -> EF6E
    else wr16(P(0x1F), (uint16_t)(rd16(P(0x1F)) - 1));
    if(step) {
      const uint32_t x = (uint32_t)((rd16(0x1EB2) & 0x007F) << 1);
      wr16(P(0x2B), car_handling_load((uint16_t)((uint16_t)(rd16(P(0x1F)) << 1) + bus_rd16(0x86DAD9 + x))));
      if(!(rd16(0x1F31) & 0x8000)) wr16(P(0x95), rd16(0x1EA2));
      // EF3F: (D+$10:D+$0E) * 2 divided by $1EA0, bit by bit (40 steps) -> D+$16/D+$18
      uint16_t q0 = (uint16_t)(rd16(P(0x0E)) << 1), q1 = (uint16_t)(rd16(P(0x10)) << 1 | rd16(P(0x0E)) >> 15);
      uint16_t rem = (uint16_t)(rd16(P(0x10)) >> 15);
      const uint16_t div = rd16(0x1EA0);
      for(int n = 0; n < 0x28; n++) {
        bool c = rem >= div;
        if(c) rem = (uint16_t)(rem - div);
        const bool c0 = (q0 >> 15) != 0;
        q0 = (uint16_t)(q0 << 1 | (c ? 1 : 0));
        const bool c1 = (q1 >> 15) != 0;
        q1 = (uint16_t)(q1 << 1 | (c0 ? 1 : 0));
        rem = (uint16_t)(rem << 1 | (c1 ? 1 : 0));
      }
      wr16(0x0114, q0);
      wr16(0x0116, q1);
      wr16(P(0x16), q0);
      wr16(P(0x18), q1);
    }
  }
  // EF6E
  {
    mul32(rd16(P(0x10)), rd16(P(0x10)), &lo, &hi);
    wr16(0x0114, (uint16_t)(lo >> 8));
    uint16_t x = 0x7FFF;
    if(hi < 0x0100) x = (uint16_t)(((hi & 0x00FF) << 8) | rd16(0x0114));
    mul32(0, x, &lo, &hi);  // (the original multiplies by 0 here)
    add32(0x013A, 0x013C, lo, hi);
  }
  if(rd16(P(0x10)) >= 0x0010) {
    mul32(rd16(P(0x37)), rd16(0x1E9E), &lo, &hi);
    wr16(0x013C, (uint16_t)(rd16(0x013C) + lo));
  }
  if(!(rd16(0x1F31) & 0x8000) && rd16(P(0x58)) == 0 && rd16(P(0x10)) >= 0x0010) {
    mul32(rd16(0x1E9E), 0x0080, &lo, &hi);
    wr16(0x013C, (uint16_t)(rd16(0x013C) + lo));
  }
  if(!(rd16(0x1F31) & 0x8000)) {  // F004: the road's slope at the player's row
    const uint32_t x = rd16(0x1EBC);
    uint16_t a = 0;
    if(!(rd16(0x3D6E + x) & 0x0008)) {
      mul32((uint16_t)((rd16(0x3DEE + x) - rd16(0x3DEC + x)) << 1), (uint16_t)((rd16(0x0224) & 0xFF00) >> 1), &lo, &hi);
      a = (uint16_t)-(uint16_t)(rd16(0x3DEC + x) + hi);  // a write takes the answer's first word
    }
    wr16(P(0x9E), a);
    wr16(P(0x9C), 0);
    if(rd16(0x1F2C) & 0x8001) wr16(P(0x9C), rd16(P(0x9E)));
  }
  {  // F05B
    const uint32_t x = rd16(0x1EBC);
    const uint32_t y = rd16(0x3BEC + x) ? 2 : 0;
    uint16_t a = rd16(P(0x06));
    if(a & 0x8000) a = (uint16_t)-a;
    bool skip = a < rd16(0x1F28 + y);
    if(!skip && !(rd16(0x1F31) & 0x8000)) {
      uint16_t b = (uint16_t)(rd16(P(0x06)) - rd16(P(0x9E)));
      if(b & 0x8000) b = (uint16_t)-b;
      if(b < rd16(0x1F28 + y)) skip = true;
      else wr16(P(0x7C), (uint16_t)(rd16(P(0x7C)) & ~0x0010));
    }
    if(!skip && rd16(P(0x10)) >= 0x0010) {
      mul32(rd16(0x1E9E), 0x0080, &lo, &hi);
      wr16(0x013C, (uint16_t)(rd16(0x013C) + lo));
    }
  }
  if(!(rd16(0x1F31) & 0x8000) && rd16(P(0x10)) >= 0x0010) {  // F0C5
    mul32(rd16(0x1E9E), (uint16_t)(rd8(P(0x5B)) >> 2), &lo, &hi);
    wr16(0x013C, (uint16_t)(rd16(0x013C) + lo));
  }
  if(rd16(0x1E9C) & 0x0002) {  // F0F1
    mul32(rd16(0x1E9E), 0x0100, &lo, &hi);
    wr16(0x013C, (uint16_t)(rd16(0x013C) + lo));
  }
  {  // F115: the drag
    mul32(rd16(0x013C), rd16(0x1EA2), &lo, &hi);
    const uint32_t s1 = (uint32_t)rd16(P(0x16)) - lo;
    wr16(P(0x16), (uint16_t)s1);
    const uint16_t h = (uint16_t)(rd16(P(0x18)) - hi - ((s1 >> 16) ? 1 : 0));
    if(h & 0x8000) {
      wr16(P(0x16), 0);
      wr16(P(0x18), 0);
    } else wr16(P(0x18), h);
  }
  // the second operand of the side steps: D+$0F, or $7FFF from $80 on
  const uint16_t side = rd16(P(0x10)) >= 0x0080 ? 0x7FFF : rd16(P(0x0F));
  if(rd16(P(0x21)) != 0) {  // F13B: the side speed D+$21 eases back to 0
    const uint16_t was = rd16(P(0x21));
    wr16(0x0114, was);
    mul32(rd16(0x1E9E), (was & 0x8000) ? 0x000C : 0xFFF4, &lo, &hi);
    mul32(side, lo, &lo, &hi);
    const uint16_t a = (uint16_t)(rd16(P(0x21)) + hi);
    wr16(P(0x21), a);
    if((a ^ rd16(0x0114)) & 0x8000) wr16(P(0x21), 0);
  }
  wr16(0x013C, 0);  // F186
  if(rd16(0x1E9C) & 0x000C) {  // steering: $18 right ($1E9C bit 3) or $FFE8 left (bit 2)
    const uint16_t by = (rd16(0x1E9C) & 0x0008) ? 0x0018 : 0xFFE8;
    mul32(rd16(0x1E9E), by, &lo, &hi);
    mul32(side, lo, &lo, &hi);
    uint16_t a = (uint16_t)(rd16(P(0x21)) + hi);
    if(!((uint16_t)(a - 0x0080) & 0x8000)) {
      a = 0x0080;
      wr16(0x013C, a);
    }
    if((uint16_t)(a - 0xFF80) & 0x8000) {
      a = 0xFF80;
      wr16(0x013C, a);
    }
    wr16(P(0x21), a);
  }
  if(rd16(P(0x1C)) != 0) {  // F1EC: a push across D+$1C, slowing by $A0 a frame
    mul32(rd16(P(0x1C)), xba16b(rd16(0x1E9E)), &lo, &hi);
    add32(P(0x04), P(0x06), lo, hi);
    mul32(0x00A0, rd16(0x1E9E), &lo, &hi);  // its second word is skipped by a write
    if(rd16(P(0x1C)) & 0x8000) {
      const uint16_t a = (uint16_t)(rd16(P(0x1C)) + lo);
      wr16(P(0x1C), (a & 0x8000) ? a : 0);
    } else {
      const uint16_t a = (uint16_t)(rd16(P(0x1C)) - lo);
      wr16(P(0x1C), (a & 0x8000) ? 0 : a);
    }
  }
  if(!(rd16(P(0x44)) & 0x0021)) {  // F250 (bit 5 or bit 0 set: F35C)
    mul32(rd16(P(0x0E)), rd16(0x1EB8), &lo, &hi);
    wr16(0x0114, lo);
    wr16(0x0116, hi);
    wr16(0x0118, (hi & 0x8000) ? 0xFFFF : 0);
    uint16_t a = rd16(P(0x10));
    if(rd16(P(0x0E)) & 0x8000) a++;
    mul32(a, rd16(0x1EB8), &lo, &hi);
    add32(0x0116, 0x0118, lo, hi);
    a = rd16(P(0x21));
    if(a & 0x8000) {
      a = (uint16_t)(a + rd16(0x0117));
      if(!(a & 0x8000)) a = 0;
    } else {
      a = (uint16_t)(a - rd16(0x0117));
      if(a & 0x8000) a = 0;
    }
    mul32(a, rd16(0x1E9E), &lo, &hi);
    const uint16_t xs = lo;  // F2C0 (its second word read by a BIT)
    mul32((uint16_t)(rd16(P(0x0F)) >> 2), xs, &lo, &hi);
    wr16(0x0114, lo);
    wr16(0x0116, hi);
    add32(P(0x04), P(0x06), rd16(0x0114), rd16(0x0116));
    if(rd16(P(0x1C)) == 0) {  // F2EF: the side's drift
      wr16(0x0118, (uint16_t)(rd16(P(0x28)) & 0xFF00));
      wr16(0x011A, sext8(rd8(P(0x2A))));
      add32(P(0x04), P(0x06), rd16(0x0118), rd16(0x011A));
    }
    bool clear = false;  // F314
    if(rd16(P(0x44)) & 0x0010) {
      if(rd16(P(0x29)) == 0 || !((rd16(0x013C) ^ rd16(P(0x29))) & 0x8000) ||
         ((uint16_t)(rd16(0x0115) + rd16(0x0119)) & 0x8000))
        clear = true;
    }
    if(!clear) {  // F32F
      const uint16_t k = (uint16_t)((rd16(P(0x1A)) & 0x7FFF) - 1);
      if(k == 0 || k == 5) clear = true;
      else {
        const uint16_t t = (uint16_t)(rd16(P(0x46)) - rd16(0x1E9E));
        wr16(P(0x46), t);
        if(t & 0x8000) {
          wr16(P(0x46), (uint16_t)(t + 4));
          (void)sound_request_cooldown(dp, 0x4F21, rd16(0x1EBE), 0);
        }
      }
    }
    if(clear) wr16(P(0x46), 0);
  }
  // F35C: the side kept within $280 of the road's middle (or of D+$9E)
  if(rd16(0x1F31) & 0x8000) {  // F407 (decoded by hand: $83:F403-$F422 holds data the bench read)
    uint16_t a = rd16(P(0x06));
    if(a & 0x8000) a = (uint16_t)-a;
    if(a >= 0x0280) wr16(P(0x06), (rd16(P(0x06)) & 0x8000) ? 0xFD80 : 0x0280);
  } else {
    uint16_t a = rd16(P(0x06));
    if(a & 0x8000) a = (uint16_t)-a;
    if(a >= 0x0280) {
      uint16_t b = (uint16_t)(rd16(P(0x06)) - rd16(P(0x9E)));
      if(b & 0x8000) b = (uint16_t)-b;
      if(b >= 0x0280) {
        if(!(rd16(0x1F2C) & 0x8001)) wr16(P(0x06), (rd16(P(0x06)) & 0x8000) ? 0xFD80 : 0x0280);
        else if((uint16_t)(rd16(P(0x06)) - rd16(P(0x9E))) & 0x8000) wr16(P(0x06), (uint16_t)(rd16(P(0x9E)) + 0xFD80));
        else wr16(P(0x06), (uint16_t)(rd16(P(0x9E)) + 0x0280));
      }
    }
    // F3B0: by D+$60's byte, the table at $83:F3B9: 6 runs F3C5, 0/2/4/8/10 go on
    if(rd8(P(0x60)) == 6) {
      const uint16_t t = (uint16_t)(rd16(P(0x26)) & 0x003F);
      if(t < 0x0038 && t >= 0x0018) {
        uint16_t h = rd16(P(0x9E));
        const bool neg = (h & 0x8000) != 0;
        h = neg ? (uint16_t)(h >> 1 | 0x8000) : (uint16_t)(h >> 1);
        const bool below = ((uint16_t)(h - rd16(P(0x06))) & 0x8000) != 0;
        // $1F2C negative: kept to the right of half D+$9E's side; else to the left
        const bool take = (rd16(0x1F2C) & 0x8000) ? (neg ? below : !below) : (neg ? !below : below);
        if(take) wr16(P(0x06), h);
      }
    }
  }
  // F423: the engine's state D+$1A (its gear table at $86:DCF7/DD03/DD0F/DD1B) or the side
  // speed's band
  bool band = (rd16(0x03DC) & 0x0003) == 2 || rd16(P(0x1A)) == 0;
  if(!band) {
    if(!(rd16(P(0x1A)) & 0x8000)) {
      wr16(P(0x1A), (uint16_t)(rd16(P(0x1A)) | 0x8000));
      const uint32_t x = (uint16_t)(rd16(P(0x1A)) << 1);
      wr16(P(0x44), (uint16_t)(rd16(P(0x44)) & ~0x0040));
      wr16(P(0x3A), bus_rd16(0x86DCF7 + x));
    } else {
      const uint32_t x = (uint16_t)(rd16(P(0x1A)) << 1);
      if(!(rd16(P(0x44)) & 0x0040)) {
        mul32(rd16(0x1E9E), bus_rd16(0x86DD1B + x), &lo, &hi);
        const uint16_t a = (uint16_t)(rd16(P(0x3A)) + lo);
        wr16(P(0x3A), a);
        if(a >= bus_rd16(0x86DD03 + x)) {
          if(bus_rd16(0x86DD0F + x) & 1) {
            wr16(P(0x44), (uint16_t)(rd16(P(0x44)) | 0x0040));
            wr16(P(0x3A), bus_rd16(0x86DD03 + x));
          } else {
            wr16(P(0x1A), 0);
            band = true;
          }
        }
      }
    }
  }
  if(band) {  // F48E
    const uint16_t a = rd16(P(0x21));
    static const uint16_t steps[] = {0xFFA0, 0xFFC0, 0xFFE8, 0x0018, 0x0040, 0x0060};
    uint16_t x = 6;
    for(unsigned i = 0; i < 6; i++, x--)
      if((uint16_t)(a - steps[i]) & 0x8000) break;
    wr16(P(0x3A), (uint16_t)(x << 8));
  }
  {  // F4BB
    const uint32_t x = (uint32_t)(rd8(P(0x3B)) << 1);
    wr16(0xFABF + (uint32_t)rd16(0x1EBA), bus_rd16(0x86CB54 + x));
    mul32(rd16(0x1E9E), 0x001E, &lo, &hi);  // its second word is skipped by a write
    const uint16_t a = (uint16_t)(rd16(P(0x48)) - lo);
    wr16(P(0x48), (a & 0x8000) ? 0 : a);
  }
  bool items = !(rd16(0x1F31) & 0x8000);  // F4F6: the road items under the car (D+$53, by $83:F54B)
  if(items) {
    const uint16_t k = (uint16_t)((rd16(P(0x1A)) & 0x7FFF) - 1);
    if(k == 0 || k == 5 || rd8(P(0x53)) == 0) items = false;
  }
  if(items) {
    uint16_t a = (uint16_t)(rd8(P(0xB1)) << 4);
    if(a & 0x0800) a |= 0xF000;
    wr16(0x0114, a);
    wr16(0x0116, (uint16_t)(rd8(P(0xB2)) + 0x0020));
    uint16_t d = (uint16_t)(rd16(P(0x06)) - rd16(0x0114));
    if(d & 0x8000) d = (uint16_t)-d;
    if(!((uint16_t)(d - rd16(0x0116)) & 0x8000)) items = false;
  }
  if(!items) wr16(P(0x4C), 0);  // F645
  else switch(rd8(P(0x53))) {
    case 1:  // F555
      car_message_request(dp, 0x003A);
      mul32(0x2000, rd16(0x1E9E), &lo, &hi);
      add32(P(0x56), P(0x58), lo, hi);
      if(rd16(P(0x58)) >= 0x0028) {
        wr16(P(0x58), 0x0028);
        wr16(P(0x56), 0xFFFF);
      }
      scene_timer_ping(dp, 0xFF20);
      break;
    case 2:  // F5B8
      car_message_request(dp, 0x003B);
      if(!(rd16(0x1F31) & 0x8000)) {
        mul32(0x0200, rd16(0x1E9E), &lo, &hi);
        wr16(P(0x5A), rd16(P(0x5A)) >= lo ? (uint16_t)(rd16(P(0x5A)) - lo) : 0);
      }
      scene_timer_ping(dp, 0xFF14);
      break;
    case 3:  // F611
      wr16(P(0x48), 0x0258);
      break;
    case 4:  // F618
      if(!(rd16(P(0x44)) & 0x0020)) {
        wr16(P(0x44), (uint16_t)(rd16(P(0x44)) | 0x0020));
        wr16(P(0x1A), 5);
        const uint32_t car = rd16(0x1EBA);
        wr16(0xFADE + car, (uint16_t)(rd16(0xFADE + car) | 0x0008));
        (void)sound_request_cooldown(dp, 0xFF29, rd16(0x1EBE), 0);
      }
      break;
    default:  // no item the game places
      break;
  }
  if(!(rd16(0x1F31) & 0x8000)) {  // F647: D+$97 counts up by $800 a frame; its carry plays a sound
    mul32(rd16(0x1E9E), 0x0800, &lo, &hi);
    const uint32_t t = (uint32_t)rd16(P(0x97)) + lo;
    wr16(P(0x97), (uint16_t)t);
    if((t >> 16) && rd16(P(0x58)) != 0 && rd16(P(0x58)) < 0x0009 && !(rd16(P(0x44)) & 0x0004))
      (void)sound_request_cooldown(dp, 0xFF26, rd16(0x1EBE), 0);
  }
  {  // F68D: D+$1E's byte moves on by the speed, at most $80
    mul32(rd16(P(0x10)), 0x0100, &lo, &hi);
    wr16(0x0114, lo);
    wr16(0x0116, hi);
    mul32(rd16(0x0115), rd16(0x1E9E), &lo, &hi);
    const uint16_t a = lo >= 0x0080 ? 0x0080 : lo;
    wr8(P(0x1E), (uint8_t)(rd8(P(0x1E)) + (uint8_t)a));
  }
  #undef P
}

// map-fw-21: player_frame_setup for mode 1's second player: its record ($02B3: $02D2, $02D9, $02DE,
// $02F7), its car's tables ($03C2-$03C6), $1E68; car 1 ($1ECA), $1ECC = $2F, $1EBA = $35, its rows
// at +$580. Its controls by hand ($83:E4E3, two-race-1: the two-player race's second player) are
// player_frame_setup's with the second pad's words (player_controls).
// TG3000_ROUTINE($83:E431) mode1_player2_frame_setup
void mode1_player2_frame_setup(void) {
  wr16(0x1EBE, 0x2000);
  const uint16_t t = rd8(0x03C4);
  wr16(0x1EB2, t);
  wr16(0x02DE, car_handling_load((uint16_t)((rd16(0x02D2) << 1) + bus_rd16(0x86DAD9 + (uint32_t)((t & 0x7F) << 1)))));
  uint32_t x = (uint32_t)rd8(0x03C2) << 1;
  wr16(0x1EA8, bus_rd16(0x86DCE1 + x));
  wr16(0x1EC0, bus_rd16(0x86DCED + x));
  x = (uint32_t)rd8(0x03C6) << 1;
  wr16(0x1EB4, bus_rd16(0x86DD29 + x));
  wr16(0x1EB6, bus_rd16(0x86DD35 + x));
  wr16(0x1EB8, bus_rd16(0x86DD41 + ((uint32_t)rd8(0x03C3) << 1)));
  wr16(0x1F30, bus_rd16(0x86DD4D + ((uint32_t)rd8(0x03C5) << 1)));
  wr16(0x1ECA, 0x0001);
  wr16(0x1ECC, 0x002F);
  wr16(0x1F2C, rd16(0x1E68));
  wr16(0x1EBA, 0x0035);
  wr16(0x1EBC, (uint16_t)(((rd16(0x02D9) << 1) & 0x003E) + 0x0580));
  wr16(0x1E9C, 0);
  if(!(rd16(0x02F7) & 0x0004) && (rd16(0x03DC) & 0x0020)) {
    player_controls(&player2_keys);
    return;
  }
  player_road_limits(0x02B3);
}

// map-fw-21: player1_frame for mode 1's two cars
// TG3000_ROUTINE($83:E25F) mode1_cars_frame
void mode1_cars_frame(void) {
  const uint32_t at = 0x4CDD + (uint32_t)(uint16_t)(rd16(0x1E9E) << 1);  // bank $7E
  wr16(at, (uint16_t)(rd16(at) + 1));
  player_frame_setup();
  player_car_frame(0x0200);
  car_track_step(0x0200);
  mode1_player2_frame_setup();
  player_car_frame(0x02B3);
  car_track_step(0x02B3);
}

// TG3000_ROUTINE($83:E241) player1_frame
void player1_frame(void) {
  const uint32_t at = 0x4CDD + (uint32_t)(uint16_t)(rd16(0x1E9E) << 1);  // bank $7E
  wr16(at, (uint16_t)(rd16(at) + 1));
  player_frame_setup();
  player_car_frame(0x0200);
  car_track_step(0x0200);
}


// $82:DAAF (ran in the TAS only): a track object's sprite, its height from the table less
// $40; sprite_put_rows_a either way (the original branches on bit 4 of the +2 byte to the
// same JMP)
// TG3000_ROUTINE($82:DAAF) object_sprite_hover
bool object_sprite_hover(uint16_t x) {
  wr16(DP + 0x24, bus_rd16(0x86AF06 + (uint32_t)x));
  const uint32_t o = rd16(DP + 0x1C);
  uint16_t place = (uint16_t)((rd16(0x8CB3 + o) & 0x00FF) << 4);
  if(place & 0x0800) place |= 0xF000;
  wr16(DP + 0x20, place);
  wr16(DP + 0x26, (uint16_t)(((rd16(0x8CB4 + o) & 0x0700) << 1) | rd16(DP + 0x26)));
  const uint32_t h = (uint16_t)((rd16(0x0024) - rd16(0x8CB6 + o)) & 0x003E);
  wr16(DP + 0x22, (uint16_t)(bus_rd16(0x84A200 + h) + 0xFFC0));
  return sprite_put_rows_a();
}

// the object table's handler by kind ($82:80CE + kind * 2); carry_in: the original's carry
// at its JSR, which the empty handler ($82:EA80, an RTS) hands back
static bool object_handler(uint16_t kind2, bool carry_in) {
  switch(bus_rd16(0x8280CE + kind2)) {
    case 0xDA48: return object_sprite_shadowed(kind2);
    case 0xDB87: return object_sprite_group(kind2);
    case 0xDB4D: return object_sprite_flat(kind2);
    case 0xDAFD: return object_sprite_raised(kind2);
    case 0xDAAF: return object_sprite_hover(kind2);
    case 0xDA46: clc_82DA46(); return false;
    case 0xEA80: track_event_none(); return carry_in;
    case 0xDCEC: return object_sprite_kind0(kind2);  // kind 0: no movie or the TAS runs it
    default:  // kind 9: its entry is $0000. The original's JSR ($80CE,X) would run low WRAM
              // ($82:0000) as code; no track places kind 9, and there is no routine to port
      return carry_in;
  }
}


// CF30-D05F: the player's car (offset 0) on row `xrow`: its shadow car (when $021A is 0 and
// $1F18 is not negative), its marker ($021D negative), its body, its bar (sprite_bar_put)
// and the item ($014C = 2). The parts' results are not looked at; never fills.
static bool player_car_sprites(uint16_t xrow) {
  const uint16_t k8 = (uint16_t)(((rd16(0x023A) >> 8) & 0x00FF));
  if(rd16(0x021A) == 0) {
    wr16(0x1F24, rd16(0x1F18));
    if(!(rd16(0x1F18) & 0x8000)) {
      wr16(DP + 0x32, rd16(0x1F1C));
      wr16(DP + 0x34, rd16(0x1F20));
      (void)car_sprite_head(xrow, 0);
      dsp4_objects_car_tail(rd16(0xFABF), (uint16_t)(rd16(DP + 0x3C) + rd16(0x1F34) + 0x0138));
      wr16(0x1F24, (uint16_t)(rd16(0x1F18) & 0xFFF8));
      (void)sprite_parts_stream_rom(bus_rd16(0x86C8B2 + (uint32_t)rd16(0x1F24)));
    }
  }
  if(rd16(0x021D) & 0x8000) {
    wr16(DP + 0x32, 0);
    wr16(DP + 0x34, 0);
    (void)car_sprite_head(xrow, 0);
    dsp4_objects_car_tail(rd16(0xFABF), (uint16_t)(rd16(DP + 0x3C) + 0x0F00));
    (void)sprite_parts_stream_rom(bus_rd16(0x86CBEC + 2 * (uint32_t)k8));
  }
  wr16(DP + 0x32, 0);
  wr16(DP + 0x34, 0);
  (void)car_sprite_head(xrow, 0);
  dsp4_objects_car_tail(rd16(0xFABF), (uint16_t)(rd16(DP + 0x3C) + 0x0F00));
  (void)sprite_parts_stream_rom(bus_rd16(0x86C97A + 8 * (uint32_t)k8));
  (void)car_sprite_head(xrow, 0);
  dsp4_objects_car_tail(0, rd16(DP + 0x3C));
  {
    // If the sprite buffer filled inside the bar, the original's full exit ($81:8508) would
    // return with two words left on the stack and crash; the C goes on. No live frame comes
    // near it: at least $168 bytes free when the bar starts, at most $20 used (measured).
    const uint32_t t = 8 * (uint32_t)k8;
    (void)sprite_bar_put(bus_rd16(0x86CC64 + t), bus_rd16(0x86CC66 + t), bus_rd16(0x86CC68 + t));
  }
  if(rd16(0x014C) == 0x0002) {  // the item
    const uint16_t head[9] = {rd16(0x386A + (uint32_t)rd16(DP + 0x14)), 0x9000, 0, 0x0033, 0x0033, 0, 0, 0x7FFF,
                              rd16(0x028B)};
    (void)dsp4_objects_car(head);
    dsp4_objects_car_tail(rd16(0x028D), rd16(DP + 0x3C));
    (void)sprite_parts_stream_rom(0xAD4A);
  }
  wr16(0x0281, 0xFFFF);
  return false;
}

// D062-D1B2: a rival car `car` on row `xrow`; returns whether the buffer filled
static bool rival_car_sprites(uint16_t xrow, uint16_t car) {
  const uint32_t c = car;
  uint16_t x = xrow;
  if(rd16(0x0281) & 0x8000) {  // the first rival drawn: its frame for later
    wr16(0x0281, car);
    wr16(0x0283, x);
    const uint32_t v = (uint16_t)(((rd16(0xFAB5 + c) >> 1) & 0x007E) + rd16(0x39EC + (uint32_t)rd16(DP + 0x14)));
    wr16(0x0293, bus_rd16(0x83ACEC + v));
    x = rd16(0x0283);
  }
  const uint16_t line = rd16(0x386A + (uint32_t)x), dist = rd16(0xFAB4 + c);
  const uint32_t r = rd16(DP + 0x14);
  const uint32_t frame = (uint16_t)(((rd16(0xFAB5 + c) >> 1) & 0x007E) + rd16(0x39EC + r));
  uint16_t d;
  if((rd16(0xFADE + c) & 0x0022) == 0x0020) {  // on the branch road
    const uint16_t head[9] = {line, 0x9000, dist, rd16(0x376E + r), rd16(0x376C + r), rd16(0x356E + r),
                              rd16(0x356C + r), bus_rd16(0x83ACEC + frame), rd16(0xFABB + c)};
    wr16(DP + 0x2A, dsp4_objects_car(head));
    dsp4_objects_car_tail(rd16(0xFABF + c), (uint16_t)(0x1000 | rd16(0xFAD1 + c)));
    d = (uint16_t)(rd16(0x356C + r) - rd16(0x356E + r));
  } else {
    const uint16_t head[9] = {line, 0x9000, dist, rd16(0x36EE + r), rd16(0x36EC + r), rd16(0x34EE + r),
                              rd16(0x34EC + r), bus_rd16(0x83ACEC + frame), rd16(0xFABB + c)};
    wr16(DP + 0x2A, dsp4_objects_car(head));
    dsp4_objects_car_tail(rd16(0xFABF + c), (uint16_t)(rd16(DP + 0x3C) | rd16(0xFAD1 + c)));
    d = (uint16_t)(rd16(0x34EC + r) - rd16(0x34EE + r));
  }
  // D16E: the car's turn against the road's: its band (0-12, by the steps of $82:F48E's kind)
  const uint16_t a = (uint16_t)(rd16(DP + 0x2A) - (uint16_t)(d << 1));
  static const uint16_t steps[] = {0xFFA0, 0xFFC0, 0xFFE8, 0x0018, 0x0040, 0x0060};
  uint32_t band = 0;
  for(unsigned i = 0; i < 6; i++, band += 2)
    if((uint16_t)(a - steps[i]) & 0x8000) break;
  const uint32_t parts = (uint16_t)(rd16(0x10000 + band) + bus_rd16(0x849180 + frame));  // bank $7F
  return sprite_parts_stream_rom(rd16(0x10000 + parts));
}

// object_sprites_stream's prologue and body ($82:CBD4 and mode 1's view 1, $82:CCC7: the same bytes
// but for the stream's centre y and bottom, map-fw-8)
static void object_sprites_stream_at(uint16_t centre_y, uint16_t bottom) {
  wr16(0x0184, rd16(0x0186));
  dsp4_list_open();   // $0003, native (dsp4-09o: the chip's sprite list)
  dsp4_list_sizes();  // $0005
  wr16(DP + 0x1A, (uint16_t)(rd16(DP + 0x8E) + 0x0200));
  wr16(DP + 0x3C, rd16(DP + 0xC8) ? 0 : 0x1000);
  {  // the player's place in the race order: D+$28
    uint16_t y = 0x0028;
    const uint32_t me = rd16(0x0225) | (uint32_t)rd16(0x0227) << 16;
    uint32_t x = rd16(0x1E90);
    if(me < (rd16(0xFAB5 + x) | (uint32_t)rd16(0xFAB7 + x) << 16)) {
      for(y = 0x0026; y != 0; y = (uint16_t)(y - 2)) {
        x = rd16(0x1E68 + (uint32_t)y);
        if(me >= (rd16(0xFAB5 + x) | (uint32_t)rd16(0xFAB7 + x) << 16)) break;
      }
    }
    wr16(DP + 0x28, y);
  }
  wr16(DP + 0x2C, rd16(0x0226));
  {  // the two players' dots on the mini-map
    uint16_t at = (uint16_t)((rd16(0x0226) >> 2) & 0xFFFC);
    if(rd16(0x1E66) & 0x8000) at = (uint16_t)(at + 2);
    wr16(DP + 0x14, rd16(0x0235));
    minimap_car(0x001E, at, (uint16_t)(rd16(0xFAD1) | 0x30FD));
    at = (uint16_t)((rd16(0x02D9) >> 2) & 0xFFFC);
    if(rd16(0x1E68) & 0x8000) at = (uint16_t)(at + 2);
    wr16(DP + 0x14, rd16(0x02E8));
    minimap_car(0x001E, at, (uint16_t)(rd16(0xFAD1 + 0x35) | 0x30FD));
  }
  {  // the $09 stream, native
    const uint16_t pre[7] = {0x0080, centre_y, 0, 0, 0x0100, 0x0004,
                             (rd16(0x1EF2) & 0x8000) ? (uint16_t)(rd16(0x1EF2) + bottom) : bottom};
    dsp4_objects_begin(pre);
  }
  // CDB7
  wr16(DP + 0x14, 0);
  wr16(DP + 0x16, (uint16_t)(rd16(0x0226) << 2));
  wr16(DP + 0x18, (uint16_t)(rd16(0x019A) << 2));
  wr16(DP + 0x30, (uint16_t)(rd16(0x1EDE) << 2));
  {
    const uint32_t seg = (uint16_t)(rd16(0x019C) + rd16(0x1E5E));
    wr16(DP + 0x2E, (uint16_t)((uint16_t)(bus_rd16(0x840000 + seg) + 0x003F) << 2));
    uint16_t a = (uint16_t)(bus_rd16(0x840010 + seg) << 2);
    if(rd16(0x1E66) & 0x8000) a = 0;
    wr16(DP + 0x36, a);
  }
  wr16(0x1DF6, 0);
  wr16(0x1DF8, 0);
  wr16(0x34EC, (uint16_t)(rd16(0x34EE) - rd16(0x020C)));
  wr16(0x36EC, (uint16_t)(rd16(0x36EE) - sext8(rd8(0x0209))));
  wr16(0x356C, (uint16_t)(rd16(0x356C) + rd16(0x34EC)));
  wr16(0x376C, (uint16_t)(rd16(0x376C) + rd16(0x36EC)));
  wr16(0x386C, 0x0033);
  wr16(0x39EC, (uint16_t)(rd16(0x39EE) - 0x0080));
  goto cars;           // the first row's cars (the original jumps to CEFD)
objects:               // CE4E: the row D+$14's object, if any
  {
    const uint16_t x = rd16(DP + 0x16);
    uint16_t a = (uint16_t)(x + 4);
    if(a >= rd16(DP + 0x18)) a = (uint16_t)(a - rd16(DP + 0x18));
    if(a == rd16(DP + 0x30)) {  // the armed jump
      wr16(DP + 0x16, a);
      wr16(DP + 0x2C, (uint16_t)(rd16(0x1EE0) + rd16(DP + 0x2C)));
      const uint16_t j = rd16(0x1EE0);
      a = (uint16_t)((uint16_t)(j << 2) + rd16(DP + 0x16) + ((j >> 14) & 1));  // the second ASL's carry
    }
    if(a == rd16(DP + 0x2E)) {  // the segment's end: its length
      a = (uint16_t)(a + rd16(DP + 0x36));
      wr16(DP + 0x2C, (uint16_t)((rd16(DP + 0x36) >> 2) + rd16(DP + 0x2C)));
    }
    wr16(DP + 0x16, a);
    const uint16_t w = rd16(0x8CB3 + (uint32_t)x);
    if(w == 0) {  // CEEE: an empty entry
      dsp4_objects_slot(rd16(0x386C + (uint32_t)rd16(DP + 0x14)));
    } else {
      wr16(DP + 0x1C, x);
      const uint16_t kind2 = (uint16_t)(((w >> 8) & 0x007F) << 1);
      wr16(DP + 0x1E, kind2);
      wr16(DP + 0x3A, rd16(DP + 0x3C));
      const uint16_t row = rd16(0x39EC + (uint32_t)rd16(DP + 0x14));
      bool c;
      if(row < 0x0082) {  // CEDA: near (the original's TAX of the row is dropped)
        wr16(DP + 0x26, rd16(0x45EC));
        wr16(0x1DF6, kind2);
        c = object_handler(kind2, false);
      } else if(row >= 0x0442) {  // CEC1: far
        wr16(DP + 0x26, rd16(0x495C + (uint32_t)bus_rd16(0x86AD66 + kind2)));
        c = object_handler(kind2, true);
      } else {
        wr16(DP + 0x26, rd16(0x45EC + (uint32_t)bus_rd16(0x86AD66 + kind2)));
        c = object_handler(kind2, false);
      }
      if(c) goto done;  // the OAM buffer filled: the stream ends early (D1E7)
    }
  }
cars:  // CEFD: the race order from D+$28 on, to the cars on this row (D+$2C)
  for(;;) {
    const uint16_t car = rd16(0x1E6A + (uint32_t)rd16(DP + 0x28));
    const uint16_t at = rd16(0xFAB6 + (uint32_t)car);
    if(at == rd16(DP + 0x2C)) {
      uint16_t c2 = car;
      for(;;) {  // CF1A: car c2 on this row
        const uint16_t xrow = (uint16_t)(rd16(DP + 0x14) + 2);
        if(xrow == rd16(DP + 0x90)) goto next_row;
        bool c;
        if(c2 == 0 && !(rd16(0x0244) & 0x0001)) c = player_car_sprites(xrow);
        else c = rival_car_sprites(xrow, c2);
        if(c) goto done;
        wr16(DP + 0x28, (uint16_t)(rd16(DP + 0x28) + 2));  // D1B7
        c2 = rd16(0x1E6A + (uint32_t)rd16(DP + 0x28));
        if(rd16(0xFAB6 + (uint32_t)c2) != rd16(DP + 0x2C)) goto next_row;
      }
    }
    if(!((uint16_t)(at - rd16(DP + 0x2C)) & 0x8000)) goto next_row;  // past this row
    wr16(DP + 0x28, (uint16_t)(rd16(DP + 0x28) + 2));
  }
next_row:  // D1CD
  wr16(DP + 0x2C, (uint16_t)(rd16(DP + 0x2C) + 1));
  if(rd16(DP + 0x2C) == rd16(0x019A)) {
    wr16(DP + 0x2C, 0);
    wr16(DP + 0x28, 0);
  }
  wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 2));
  if(rd16(DP + 0x14) != rd16(DP + 0x90)) goto objects;
done:  // D1E7: the stream's end (0, $8000)
  dsp4_objects_end();
  wr16(0x1E02, 0);
  {  // the near object's highlight
    const uint32_t k = rd16(0x1DF6);
    const uint16_t v = k ? bus_rd16(0x86AE36 + k) : 0;
    if(v != 0) {
      wr16(DP + 0x14, v);
      wr16(0x1E04, 0x007F);
      const uint16_t t = bus_rd16(0x848000 + (uint32_t)rd16(0x39EE));
      const uint32_t idx = (uint16_t)((uint16_t)(t << 1) + v + (t >> 15));  // the ASL's carry
      wr16(0x1DFE, bus_rd16(0x860006 + idx));
      wr16(0x1E02, bus_rd16(0x860008 + idx));
      wr16(0x1DFE, (uint16_t)(rd16(0x6591 + (uint32_t)bus_rd16(0x860000 + (uint32_t)v)) + rd16(0x1DFE)));
      wr16(0x1E00, (uint16_t)(rd16(0x45EC) << 4));
    }
  }
  wr16(0x0186, rd16(0x0184));
  {
    const uint32_t t = (uint32_t)(((rd16(0x023A) >> 8) & 0x00FF) << 3);
    wr16(0x1E52, bus_rd16(0x86C974 + t));
    wr16(0x1E54, bus_rd16(0x86C976 + t));
    wr16(0x1E56, bus_rd16(0x86C978 + t));
  }
}

// TG3000_ROUTINE($82:CBD4) object_sprites_stream
void object_sprites_stream(void) { object_sprites_stream_at(0x00A9, 0x00DC); }

// TG3000_ROUTINE($82:CCC7) mode1_view1_sprites
// object_sprites_stream for the race wrapper's mode 1, its top view: the stream's centre y $39 and
// bottom $6C (the race's $A9 and $DC), its own entry joining the body at $82:CDB7.
void mode1_view1_sprites(void) { object_sprites_stream_at(0x0039, 0x006C); }

// TG3000_ROUTINE($82:D2CC) mode1_view2_sprites (map-fw-9: drafted by a delegated agent from the
// listing and object_sprites_stream_at; checked by the differential test)
// ---- draft: mode 1's second view's sprites ($82:D2CC) ----
// To go into src/misc.c after mode1_view1_sprites (it uses object_handler, car_sprite_head2,
// minimap_car, sprite_parts_stream_rom, sprite_bar_put and the dsp4_* list calls, all there).

// D508-D64B: the second player's car (car $35) on row `xrow`, player_car_sprites' code on record
// $02B3: $02CD/$1F1A/$1F26 for $021A/$1F18/$1F24, $02D0 for $021D, $02ED for $023A, $014E for
// $014C, car_sprite_head2 on car $35, $0334 for $0281. Its shadow car runs in the two-player race
// (two-race-6); its item is not in the listing (incbin: never run). The parts' results are not looked at; never fills.
static bool player_car_sprites_view2(uint16_t xrow) {
  const uint16_t k8 = (uint16_t)(((rd16(0x02ED) >> 8) & 0x00FF));
  const uint32_t me = 0x0035;
  if(rd16(0x02CD) == 0) {
    wr16(0x1F26, rd16(0x1F1A));
    if(!(rd16(0x1F1A) & 0x8000)) {  // its shadow car while it shakes (two-race-6: player 1's, $82:D52B)
      wr16(DP + 0x32, rd16(0x1F1E));
      wr16(DP + 0x34, rd16(0x1F22));
      (void)car_sprite_head2(xrow, (uint16_t)me);
      dsp4_objects_car_tail(rd16(0xFABF + me), (uint16_t)(rd16(DP + 0x3C) + rd16(0x1F34) + 0x0138));
      wr16(0x1F26, (uint16_t)(rd16(0x1F1A) & 0xFFF8));
      (void)sprite_parts_stream_rom(bus_rd16(0x86C8B2 + (uint32_t)rd16(0x1F26)));
    }
  }
  if(rd16(0x02D0) & 0x8000) {  // D567: its marker
    wr16(DP + 0x32, 0);
    wr16(DP + 0x34, 0);
    (void)car_sprite_head2(xrow, (uint16_t)me);
    dsp4_objects_car_tail(rd16(0xFABF + me), (uint16_t)(rd16(DP + 0x3C) + 0x0F00));
    (void)sprite_parts_stream_rom(bus_rd16(0x86CBEC + 2 * (uint32_t)k8));
  }
  wr16(DP + 0x32, 0);  // D593: its body
  wr16(DP + 0x34, 0);
  (void)car_sprite_head2(xrow, (uint16_t)me);
  dsp4_objects_car_tail(rd16(0xFABF + me), (uint16_t)(rd16(DP + 0x3C) + 0x0F00));
  (void)sprite_parts_stream_rom(bus_rd16(0x86C97A + 8 * (uint32_t)k8));
  (void)car_sprite_head2(xrow, (uint16_t)me);  // D5C1: its bar
  dsp4_objects_car_tail(0, rd16(DP + 0x3C));
  {
    const uint32_t t = 8 * (uint32_t)k8;  // (the same full-buffer note as player_car_sprites')
    (void)sprite_bar_put(bus_rd16(0x86CC64 + t), bus_rd16(0x86CC66 + t), bus_rd16(0x86CC68 + t));
  }
  if(rd16(0x014E) == 0x0002) {  // the item (two-race-36: player_car_sprites' code on $033E/$0340,
                                // incbin, from its bytes; two extra NOPs: timing only)
    const uint16_t head[9] = {rd16(0x386A + (uint32_t)rd16(DP + 0x14)), 0x9000, 0, 0x0033, 0x0033, 0, 0, 0x7FFF,
                              rd16(0x033E)};
    (void)dsp4_objects_car(head);
    dsp4_objects_car_tail(rd16(0x0340), rd16(DP + 0x3C));
    (void)sprite_parts_stream_rom(0xAD4A);
  }
  wr16(0x0334, 0xFFFF);
  return false;  // D64A: CLC
}

// D64E-D79E: a rival car `car` on row `xrow` in view 2; returns whether the buffer filled.
// rival_car_sprites' code with $0334/$0336/$0346 for $0281/$0283/$0293, but the branch road's
// case reads the same rows as the main road's ($36EE/$36EC/$34EE/$34EC) and ORs D+$3C, not
// $1000 (D6E3): both cases are the same, so the test of $FADE+car's bits is dropped.
static bool rival_car_sprites_view2(uint16_t xrow, uint16_t car) {
  const uint32_t c = car;
  uint16_t x = xrow;
  if(rd16(0x0334) & 0x8000) {  // the first rival drawn: its frame for later
    wr16(0x0334, car);
    wr16(0x0336, x);
    const uint32_t v = (uint16_t)(((rd16(0xFAB5 + c) >> 1) & 0x007E) + rd16(0x39EC + (uint32_t)rd16(DP + 0x14)));
    wr16(0x0346, bus_rd16(0x83ACEC + v));
    x = rd16(0x0336);
  }
  const uint16_t line = rd16(0x386A + (uint32_t)x), dist = rd16(0xFAB4 + c);
  const uint32_t r = rd16(DP + 0x14);
  const uint32_t frame = (uint16_t)(((rd16(0xFAB5 + c) >> 1) & 0x007E) + rd16(0x39EC + r));
  const uint16_t head[9] = {line, 0x9000, dist, rd16(0x36EE + r), rd16(0x36EC + r), rd16(0x34EE + r),
                            rd16(0x34EC + r), bus_rd16(0x83ACEC + frame), rd16(0xFABB + c)};
  wr16(DP + 0x2A, dsp4_objects_car(head));
  dsp4_objects_car_tail(rd16(0xFABF + c), (uint16_t)(rd16(DP + 0x3C) | rd16(0xFAD1 + c)));
  const uint16_t d = (uint16_t)(rd16(0x34EC + r) - rd16(0x34EE + r));
  // D75A: the car's turn against the road's: its band (0-12)
  const uint16_t a = (uint16_t)(rd16(DP + 0x2A) - (uint16_t)(d << 1));
  static const uint16_t steps[] = {0xFFA0, 0xFFC0, 0xFFE8, 0x0018, 0x0040, 0x0060};
  uint32_t band = 0;
  for(unsigned i = 0; i < 6; i++, band += 2)
    if((uint16_t)(a - steps[i]) & 0x8000) break;
  const uint32_t parts = (uint16_t)(rd16(0x10000 + band) + bus_rd16(0x849180 + frame));  // bank $7F
  return sprite_parts_stream_rom(rd16(0x10000 + parts));
}

// TG3000_ROUTINE($82:D2CC) mode1_view2_sprites
// object_sprites_stream for the race wrapper's mode 1, its second view: the road's rows from
// D+$14 = $40 to D+$92 (+$40 for the run), player 2's record ($02B3: $02D8/$02D9/$02DA,
// $1E68), the list's words at $0188 + $440, the jump/segment words $1EE2/$1EE4/$1E62, the
// object heights $46C8/$4A38, the near object at $1DF8 and its highlight at $1E06-$1E0C, the
// car's colours at $1E58-$1E5C.
void mode1_view2_sprites(void) {
  wr16(0x0184, (uint16_t)(rd16(0x0188) + 0x0440));
  dsp4_list_open();   // $0003
  wr16(DP + 0x1A, (uint16_t)(rd16(DP + 0x8E) + 0x0200 + 0x0440));
  wr16(DP + 0x3C, rd16(DP + 0xCA) ? 0 : 0x1000);
  dsp4_list_sizes();  // $0005
  {  // player 2's place in the race order: D+$28
    uint16_t y = 0x0028;
    const uint32_t me = rd16(0x02D8) | (uint32_t)rd16(0x02DA) << 16;
    uint32_t x = rd16(0x1E90);
    if(me < (rd16(0xFAB5 + x) | (uint32_t)rd16(0xFAB7 + x) << 16)) {
      for(y = 0x0026; y != 0; y = (uint16_t)(y - 2)) {
        x = rd16(0x1E68 + (uint32_t)y);
        if(me >= (rd16(0xFAB5 + x) | (uint32_t)rd16(0xFAB7 + x) << 16)) break;
      }
    }
    wr16(DP + 0x28, y);
  }
  wr16(DP + 0x2C, rd16(0x02D9));
  {  // the two players' dots on the mini-map: player 2's first (but D+$14 = $0235 as view 1's first)
    uint16_t at = (uint16_t)((rd16(0x02D9) >> 2) & 0xFFFC);
    if(rd16(0x1E68) & 0x8000) at = (uint16_t)(at + 2);
    wr16(DP + 0x14, rd16(0x0235));
    minimap_car(0x008E, at, (uint16_t)(rd16(0xFAD1 + 0x35) | 0x30FD));
    at = (uint16_t)((rd16(0x0226) >> 2) & 0xFFFC);
    if(rd16(0x1E66) & 0x8000) at = (uint16_t)(at + 2);
    wr16(DP + 0x14, rd16(0x02E8));
    minimap_car(0x008E, at, (uint16_t)(rd16(0xFAD1) | 0x30FD));
  }
  {  // the $09 stream, native
    // (two-race-36: $1EFC negative moves the bottom, as view 1's $1EF2: $82:D3B8, incbin, from its bytes)
    const uint16_t pre[7] = {0x0080, 0x00A9, 0, 0, 0x0100, 0x0074,
                             (rd16(0x1EFC) & 0x8000) ? (uint16_t)(rd16(0x1EFC) + 0x00DC) : 0x00DC};
    dsp4_objects_begin(pre);
  }
  // D3C4
  wr16(DP + 0x14, 0x0040);
  wr16(DP + 0x92, (uint16_t)(rd16(DP + 0x92) + 0x0040));
  wr16(DP + 0x16, (uint16_t)(rd16(0x02D9) << 2));
  wr16(DP + 0x18, (uint16_t)(rd16(0x019A) << 2));
  wr16(DP + 0x30, (uint16_t)(rd16(0x1EE2) << 2));
  {
    const uint32_t seg = (uint16_t)(rd16(0x019C) + rd16(0x1E62));
    wr16(DP + 0x2E, (uint16_t)((uint16_t)(bus_rd16(0x840000 + seg) + 0x003F) << 2));
    uint16_t a = (uint16_t)(bus_rd16(0x840010 + seg) << 2);
    if(rd16(0x1E68) & 0x8000) a = 0;
    wr16(DP + 0x36, a);
  }
  wr16(0x1DF8, 0);
  wr16(0x1DFA, 0);
  wr16(0x352C, (uint16_t)(rd16(0x352E) - rd16(0x02BF)));  // D410: row $40's
  wr16(0x372C, (uint16_t)(rd16(0x372E) - rd16(0x02BB)));  // (a word: view 1 sign-extends $0209's byte)
  wr16(0x38AC, 0x0033);
  wr16(0x3A2C, (uint16_t)(rd16(0x3A2E) - 0x0080));
  goto cars;           // the first row's cars (the original jumps to D4EB)
objects:               // D43E: the row D+$14's object, if any
  {
    const uint16_t x = rd16(DP + 0x16);
    uint16_t a = (uint16_t)(x + 4);
    if(a >= rd16(DP + 0x18)) a = (uint16_t)(a - rd16(DP + 0x18));
    if(a == rd16(DP + 0x30)) {  // the armed jump
      wr16(DP + 0x16, a);
      wr16(DP + 0x2C, (uint16_t)(rd16(0x1EE4) + rd16(DP + 0x2C)));
      const uint16_t j = rd16(0x1EE4);
      a = (uint16_t)((uint16_t)(j << 2) + rd16(DP + 0x16) + ((j >> 14) & 1));  // the second ASL's carry
    }
    if(a == rd16(DP + 0x2E)) {  // the segment's end: its length
      a = (uint16_t)(a + rd16(DP + 0x36));
      wr16(DP + 0x2C, (uint16_t)((rd16(DP + 0x36) >> 2) + rd16(DP + 0x2C)));
    }
    wr16(DP + 0x16, a);
    const uint16_t w = rd16(0x8CB3 + (uint32_t)x);
    if(w == 0) {  // D4DE: an empty entry
      dsp4_objects_slot(rd16(0x386C + (uint32_t)rd16(DP + 0x14)));
    } else {
      wr16(DP + 0x1C, x);
      const uint16_t kind2 = (uint16_t)(((w >> 8) & 0x007F) << 1);
      wr16(DP + 0x1E, kind2);
      wr16(DP + 0x3A, rd16(DP + 0x3C));
      const uint16_t row = rd16(0x39EC + (uint32_t)rd16(DP + 0x14));
      bool c;
      if(row < 0x0082) {  // D4CA: near
        wr16(DP + 0x26, rd16(0x46C8));
        wr16(0x1DF8, kind2);
        c = object_handler(kind2, false);
      } else if(row >= 0x0442) {  // D4B1: far
        wr16(DP + 0x26, rd16(0x4A38 + (uint32_t)bus_rd16(0x86AD66 + kind2)));
        c = object_handler(kind2, true);
      } else {
        wr16(DP + 0x26, rd16(0x46C8 + (uint32_t)bus_rd16(0x86AD66 + kind2)));
        c = object_handler(kind2, false);
      }
      if(c) goto done;  // the OAM buffer filled: the stream ends early (D7D3)
    }
  }
cars:  // D4EB: the race order from D+$28 on, to the cars on this row (D+$2C)
  for(;;) {
    const uint16_t car = rd16(0x1E6A + (uint32_t)rd16(DP + 0x28));
    const uint16_t at = rd16(0xFAB6 + (uint32_t)car);
    if(at == rd16(DP + 0x2C)) {
      uint16_t c2 = car;
      for(;;) {  // D508: car c2 on this row
        const uint16_t xrow = (uint16_t)(rd16(DP + 0x14) + 2);
        if(xrow == rd16(DP + 0x92)) goto next_row;
        bool c;
        if(c2 == 0x0035 && !(rd16(0x02F7) & 0x0001)) c = player_car_sprites_view2(xrow);
        else c = rival_car_sprites_view2(xrow, c2);
        if(c) goto done;
        wr16(DP + 0x28, (uint16_t)(rd16(DP + 0x28) + 2));  // D7A3
        c2 = rd16(0x1E6A + (uint32_t)rd16(DP + 0x28));
        if(rd16(0xFAB6 + (uint32_t)c2) != rd16(DP + 0x2C)) goto next_row;
      }
    }
    if(!((uint16_t)(at - rd16(DP + 0x2C)) & 0x8000)) goto next_row;  // past this row
    wr16(DP + 0x28, (uint16_t)(rd16(DP + 0x28) + 2));
  }
next_row:  // D7B9
  wr16(DP + 0x2C, (uint16_t)(rd16(DP + 0x2C) + 1));
  if(rd16(DP + 0x2C) == rd16(0x019A)) {
    wr16(DP + 0x2C, 0);
    wr16(DP + 0x28, 0);
  }
  wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 2));
  if(rd16(DP + 0x14) != rd16(DP + 0x92)) goto objects;
done:  // D7D3: the stream's end (0, $8000)
  dsp4_objects_end();
  wr16(0x1E0A, 0);
  {  // the near object's highlight
    const uint32_t k = rd16(0x1DF8);
    const uint16_t v = k ? bus_rd16(0x86AE36 + k) : 0;
    if(v != 0) {
      wr16(DP + 0x14, v);
      wr16(0x1E0C, 0x007F);
      const uint16_t t = bus_rd16(0x848000 + (uint32_t)rd16(0x3A2E));
      const uint32_t idx = (uint16_t)((uint16_t)(t << 1) + v + (t >> 15));  // the ASL's carry
      wr16(0x1E06, bus_rd16(0x860006 + idx));
      wr16(0x1E0A, bus_rd16(0x860008 + idx));
      wr16(0x1E06, (uint16_t)(rd16(0x6591 + (uint32_t)bus_rd16(0x860000 + (uint32_t)v)) + rd16(0x1E06)));
      wr16(0x1E08, (uint16_t)((uint16_t)(rd16(0x46C8) << 4) + 0x1000));
    }
  }
  wr16(0x0188, (uint16_t)(rd16(0x0184) - 0x0440));  // D82F
  wr16(DP + 0x92, (uint16_t)(rd16(DP + 0x92) - 0x0040));
  {
    const uint32_t t = (uint32_t)(((rd16(0x02ED) >> 8) & 0x00FF) << 3);
    wr16(0x1E58, bus_rd16(0x86C974 + t));
    wr16(0x1E5A, bus_rd16(0x86C976 + t));
    wr16(0x1E5C, bus_rd16(0x86C978 + t));
  }
}

/*
 * Differences applied against mode1_view1_sprites / object_sprites_stream_at (view 1 -> view 2),
 * each checked in asm/bank_02.asm lines 7823-8406:
 *
 * Prologue
 *   D2D0  $0184 = $0186                      -> $0188 + $0440
 *   D2E0  D+$1A = D+$8E + $200               -> D+$8E + $200 + $440
 *   D2EE  D+$3C test on D+$C8                -> D+$CA
 *   D30A..D32D  race order: $0225/$0227      -> $02D8/$02DA (tables $1E90/$1E68 unchanged)
 *   D339  D+$2C = $0226                      -> $02D9
 *   D343..D389  mini-map: view 1 = (at from $0226/$1E66, D+$14=$0235, attr $FAD1) then
 *         ($02D9/$1E68, $02E8, $FAD1+$35), both y $1E;
 *         view 2 = ($02D9/$1E68, D+$14=$0235, attr $FAD1+$35) then ($0226/$1E66, $02E8, $FAD1),
 *         both y $8E. (Only the at/attr pairs swap; the D+$14 values keep their order.)
 *   D392..D3C1  $09 words: centre $39 -> $A9; word 6 $0004 -> $0074; bottom $6C -> $DC;
 *         test $1EF2 -> $1EFC, its negative case incbin: the same bytes (two-race-36).
 * Body setup
 *   D3C4  D+$14 = 0                          -> $0040; D3C9 D+$92 += $0040 (new)
 *   D3D1  D+$16 = $0226 << 2                 -> $02D9 << 2
 *   D3DF  D+$30 = $1EDE << 2                 -> $1EE2 << 2
 *   D3E6  segment $019C + $1E5E              -> $019C + $1E62
 *   D400  D+$36's test $1E66                 -> $1E68
 *   D40A  clear $1DF6, $1DF8                 -> $1DF8, $1DFA
 *   D410  $34EC = $34EE - $020C              -> $352C = $352E - $02BF
 *   D41C  $36EC = $36EE - sext8($0209)       -> $372C = $372E - $02BB (a 16-bit SBC, no sign extension)
 *         $356C += $34EC, $376C += $36EC     -> (absent)
 *   D428  $386C = $33                        -> $38AC = $33
 *   D42F  $39EC = $39EE - $80                -> $3A2C = $3A2E - $80
 *   D43B  JMP $CEFD                          -> JMP $D4EB
 * Objects
 *   D451/D459  jump length $1EE0             -> $1EE4
 *   D49F/D4CB  heights $45EC                 -> $46C8; D4B8 $495C -> $4A38
 *   D4D3  near object $1DF6                  -> $1DF8
 *   D4C7  view 1's far-case JMP $D1E7 (static) -> incbin; unreachable (the far case's BCS goes to
 *         D4AE's JMP $D7D3), so no trap.
 *   D4E7  empty slot: two NOPs fewer (timing only)
 * Cars loop
 *   D50D  row end D+$90                      -> D+$92; D7CC the same
 *   D511  own car $0000                      -> $0035; D516 its flag $0244 -> $02F7
 * Player car (player_car_sprites_view2)
 *   D51E  $021A -> $02CD; D523 $1F18/$1F24 -> $1F1A/$1F26; the shadow car's code (D52B..D561)
 *         is incbin -> tg3000_unported("$82:D52B ...") after the store to $1F26.
 *   D562  marker test $021D                  -> $02D0
 *   car_sprite_head(xrow, 0)                 -> car_sprite_head2(xrow, $35) (Y = $35 from TXY)
 *   tails' $FABF (X = Y = 0)                 -> $FABF + $35 (X = Y = $35 after car_sprite_head2's TYX)
 *   $023A (k8)                               -> $02ED
 *   view 1's dead LDA $86CC6A,X              -> absent (no effect)
 *   D5ED  item test $014C                    -> $014E; the item's code (D5F5..D643) incbin: the
 *         same bytes on $033E/$0340 for $028B/$028D (two-race-36)
 *   D647  $0281 = $FFFF                      -> $0334 = $FFFF
 * Rival (rival_car_sprites_view2)
 *   $0281/$0283/$0293                        -> $0334/$0336/$0346
 *   branch road: $376E/$376C/$356E/$356C     -> $36EE/$36EC/$34EE/$34EC; attr $1000 | $FAD1 -> D+$3C | $FAD1
 *         (D6E3); its d $356C - $356E -> $34EC - $34EE. So both cases are the same and the
 *         $FADE test is dropped (no side effect: a read only).
 *   D67B  one extra NOP (timing only)
 * End
 *   D7DC  $1E02 = 0                          -> $1E0A = 0
 *   D7DF  near object $1DF6                  -> $1DF8
 *   D7F0  $1E04 = $7F                        -> $1E0C
 *   D7F3  $39EE                              -> $3A2E
 *   D804/D80B/D81D  $1DFE/$1E02/$1DFE        -> $1E06/$1E0A/$1E06
 *   D820  $1E00 = $45EC << 4                 -> $1E08 = ($46C8 << 4) + $1000
 *   D82F  $0186 = $0184                      -> $0188 = $0184 - $0440
 *   D839  (new) D+$92 -= $0040 (on both the normal and the early (full-buffer) exit)
 *   D841  $023A, $1E52/$1E54/$1E56           -> $02ED, $1E58/$1E5A/$1E5C
 *
 * Unsure / to check in the harness:
 *   - The mini-map order: the listing pairs D+$14 = $0235 with player 2's dot ($02D9, car $35)
 *     and $02E8 with player 1's ($0226, car 0). Transcribed as written; it matters only when
 *     $82:DC68[$047B] is negative (minimap_car's D+$14 test).
 *   - $372C = $372E - $02BB reads a word at $02BB (record + 8), not view 1's sign-extended byte
 *     at record + 9: a real difference in the bytes, transcribed as is.
 *   - The dsp4_list_sizes call is placed after D+$1A/D+$3C (listing order); view 1's C calls it
 *     before them. Neither dsp4_list_open nor dsp4_list_sizes touches WRAM (checked in
 *     src/dsp4.c: they set dsp4_sp only), so the order makes no difference.
 *   - Three traps depend on entry state ($1EFC negative; $02CD == 0 with $1F1A not negative;
 *     $014E == 2). If the fuzz phase hits one, that is never-run code being reached, not a
 *     transcription error.
 *   - The $1EFC-negative trap is raised before dsp4_objects_begin (the original would have sent
 *     6 of the 7 words first); it stops the program either way.
 *   - The player car's shadow trap fires after $1F26 = $1F1A, like the original's STA before
 *     its BMI.
 *   - The incbin at D4C7 (3 bytes, after the far case's BRA) is unreachable, so it has no trap.
 *   - Not declared in misc.h / map/symbols.txt / routines.c yet (a draft only).
 */

// ---- the VS race's four views' sprites ($82:BE18, $C170, $C489, $C7BA) ----
// object_sprites_stream's per-player counterparts: one body, each view's slice of the road's rows
// (D+$14 from `first` to D+`end`) and its player's record `rec`. Commands $0E, $05 (views 0 and 2)
// and $09 go on the tape. Against the one-player's: no mini-map (command $03), no segment jumps,
// no branch-road rival, a short own-car path, the VS object handlers ($82:7FFE + kind * 2). The
// carry at the end is the original's. One never-run path stays a trap: view 0's highlight tail
// ($1DF6, which nothing in the VS race sets). The own car shaking (+$31) is port request AH's.
// $82:CB39 (port request AH, incbin until now, decoded through map/static_code.txt): a shaking own
// car's extra sprites, after its row's line was sent ($82:BFB1 and its copies): D+$36 = its record's
// +$3B byte * 2, D+$38 = the next random word (rng_next_long), then a car object run ($9000, the
// car's $FAB4, $33, $33, $FABB twice, D+$34, D+$39's bits 0-1 + the word at $82:CBB8 + D+$36 +
// $FABB; its answer dead), its tail (D+$39's bits 2-3 + $82:CBC6's word + $FABF, D+$3C) and the
// parts at $86:CE44 + 2 * (the random word mod 3, the CPU divider)
static void vs_car_shake_sprites(uint16_t line, uint32_t c, uint16_t shake) {
  wr16(DP + 0x36, (uint16_t)((shake & 0x00FF) << 1));
  const uint16_t r = rng_next_long(NULL);
  wr16(DP + 0x38, r);
  const uint32_t d36 = rd16(DP + 0x36);
  const uint16_t b39 = rd16(DP + 0x39);
  const uint16_t head[9] = {line, 0x9000, rd16(0xFAB4 + c), 0x0033, 0x0033, rd16(0xFABB + c), rd16(0xFABB + c),
                            rd16(DP + 0x34),
                            (uint16_t)((b39 & 0x0003) + bus_rd16(0x82CBB8 + d36) + rd16(0xFABB + c))};
  (void)dsp4_objects_car(head);
  dsp4_objects_car_tail((uint16_t)(((b39 >> 2) & 0x0003) + bus_rd16(0x82CBC6 + d36) + rd16(0xFABF + c)),
                        rd16(DP + 0x3C));
  (void)sprite_parts_stream(bus_rd16(0x86CE44 + 2 * (uint32_t)(r % 3)));
}

typedef struct {
  uint16_t rec, first, end, car, nearT, farT, buf, bias, limit, bump, clr;
  bool five;  // command $05 after $0E (views 0 and 2)
  uint16_t head[8];
} VsSprites;
static const VsSprites vs_sprites_tab[4] = {
  {0x0200, 0x00, 0x90, 0x00, 0x45EC, 0x495C, 0x0186, 0x0000, 0x0100, 0x0000, 0x1DF6, true,
   {0x0009, 0x003C, 0x0039, 0, 0x0000, 0x0078, 0x0004, 0x006C}},
  {0x02B3, 0x40, 0x92, 0x35, 0x46C8, 0x4A38, 0x0186, 0x0000, 0x0200, 0x0192, 0x1DF8, false,
   {0x0009, 0x00C4, 0x0039, 0, 0x0088, 0x0100, 0x0004, 0x006C}},
  {0x0262, 0x80, 0x94, 0x6A, 0x47A4, 0x4B14, 0x0188, 0x0440, 0x0540, 0x0194, 0x1DFA, true,
   {0x0009, 0x003C, 0x00A9, 0, 0x0000, 0x0078, 0x0074, 0x00DC}},
  {0x0315, 0xC0, 0x96, 0x9F, 0x4880, 0x4BF0, 0x0188, 0x0440, 0x0640, 0x0196, 0x1DFC, false,
   {0x0009, 0x00C4, 0x00A9, 0, 0x0088, 0x0100, 0x0074, 0x00DC}},
};

// TG3000_ROUTINE($82:DD3B) vs_object_flat
// The VS race's flat object: object_sprite_flat with the third rows' shape (sprite_put_rows_c).
bool vs_object_flat(uint16_t x) {
  object_sprite_setup(x);
  wr16(DP + 0x22, 0);
  return sprite_put_rows_c();
}

// TG3000_ROUTINE($82:DD69) vs_object_group
// The VS race's group of four: at p, -p, -p - $80 and p + $80 (object_sprite_group's way, rows c).
bool vs_object_group(uint16_t x) {
  object_sprite_setup(x);
  wr16(DP + 0x22, 0);
  if(sprite_put_rows_c()) return true;
  sprite_place_negate();
  if(sprite_put_rows_c()) return true;
  sprite_place_back();
  if(sprite_put_rows_c()) return true;
  sprite_place_negate();
  return sprite_put_rows_c();
}

// The VS object handlers by the table at $82:7FFE + kind * 2 (kind 0 reads below the table).
static bool vs_object_handler(uint16_t kind2) {
  if(kind2 == 0) tg3000_unported("$82:BF3D: kind 0 (JSR ($7FFE,X) below the table)");
  switch(bus_rd16(0x827FFE + (uint32_t)kind2)) {
    case 0xDD3B: return vs_object_flat(kind2);
    case 0xDD69: return vs_object_group(kind2);
    case 0xDCEC: return object_sprite_kind0(kind2);
    case 0xDA46: clc_82DA46(); return false;
    default: tg3000_unported("$82:7FFE: a VS object handler of no kind"); return false;
  }
}

static uint32_t vs_car_pos(uint32_t car) { return rd16(0xFAB5 + car) | (uint32_t)rd16(0xFAB7 + car) << 16; }

static bool vs_sprites(const VsSprites* v) {
  const uint32_t R = v->rec, k = v->first;
  wr16(0x0184, (uint16_t)(rd16(v->buf) + v->bias));
  dsp4_list_view();  // $000E (dsp4-0e-1: the view, 16 slivers a line)
  wr16(DP + 0x1A, (uint16_t)(rd16(DP + 0x8E) + v->limit));
  wr16(DP + 0x3C, 0x1000);
  if(v->five) dsp4_list_sizes();
  {  // the player's place in the race order: D+$28 (0-8)
    uint16_t y = 8;
    const uint32_t me = rd16(R + 0x25) | (uint32_t)rd16(R + 0x27) << 16;
    if(me < vs_car_pos(rd16(0x1E70))) {
      for(y = 6; y != 0; y = (uint16_t)(y - 2))
        if(me >= vs_car_pos(rd16(0x1E68 + (uint32_t)y))) break;
    }
    wr16(DP + 0x28, y);
  }
  wr16(DP + 0x2C, rd16(R + 0x26));
  dsp4_objects_begin(&v->head[1]);  // the $09 stream (head[0] its command word)
  wr16(DP + 0x14, v->first);
  if(v->bump) wr16(v->bump, (uint16_t)(rd16(v->bump) + v->first));
  wr16(DP + 0x16, (uint16_t)(rd16(R + 0x26) << 2));
  wr16(DP + 0x18, (uint16_t)(rd16(0x019A) << 2));
  wr16(v->clr, 0);
  wr16((uint16_t)(v->clr + 2), 0);
  wr16(0x34EC + k, (uint16_t)(rd16(0x34EE + k) - rd16(R + 0x0C)));
  wr16(0x37EC + k, 0x006C);
  wr16(0x36EC + k, (uint16_t)(rd16(0x36EE + k) - sext8(rd8(R + 9))));  // (its sign extension: never run)
  wr16(0x39EC + k, (uint16_t)(rd16(0x39EE + k) - 0x0080));
  goto cars;
objects:  // the row D+$14's object, if any
  {
    const uint16_t x = rd16(DP + 0x16);
    uint16_t a = (uint16_t)(x + 4);
    if(a >= rd16(DP + 0x18)) a = (uint16_t)(a - rd16(DP + 0x18));
    wr16(DP + 0x16, a);
    const uint16_t w = rd16(0x8CB3 + (uint32_t)x);
    if(w == 0) {
      dsp4_objects_slot(rd16(0x37EC + (uint32_t)rd16(DP + 0x14)));
    } else {
      wr16(DP + 0x1C, x);
      const uint16_t kind2 = (uint16_t)(((w >> 8) & 0x007F) << 1);
      wr16(DP + 0x1E, kind2);
      wr16(DP + 0x3A, rd16(DP + 0x3C));
      const bool near = rd16(0x39EC + (uint32_t)rd16(DP + 0x14)) < 0x03C2;
      wr16(DP + 0x26, rd16((near ? v->nearT : v->farT) + (uint32_t)bus_rd16(0x86AD66 + kind2)));
      if(vs_object_handler(kind2)) goto done;  // the buffer full (a JMP to the end: never run)
    }
  }
cars:  // the cars on this row (D+$2C), from the race order at D+$28
  {
    uint16_t car = rd16(0x1E6A + (uint32_t)rd16(DP + 0x28));
    if(rd16(0xFAB6 + (uint32_t)car) != rd16(DP + 0x2C)) goto next_row;
    for(;;) {
      const uint32_t c = car, r14 = rd16(DP + 0x14);
      if((uint16_t)(r14 + 2) == rd16(DP + v->end)) goto next_row;
      const uint32_t frame = (uint16_t)(((rd16(0xFAB5 + c) >> 1) & 0x007E) + rd16(0x39EC + r14));
      wr16(DP + 0x34, bus_rd16(0x83ACEC + frame));
      bool full;
      if(!(rd16(R + 0x44) & 1) && car == v->car) {  // the player's own car
        // port request AH: shaking (+$31 set), its extra sprites first ($82:BFB1 and its copies)
        if(rd16(R + 0x31) != 0) vs_car_shake_sprites(rd16(0x37EC + r14), c, rd16(R + 0x3B));
        const uint16_t head[9] = {rd16(0x37EC + r14), 0x9000, rd16(0xFAB4 + c), 0x0033, 0x0033, rd16(R + 2), rd16(R + 2),
                                  rd16(DP + 0x34), rd16(R + 2)};
        wr16(DP + 0x2A, dsp4_objects_car(head));
        dsp4_objects_car_tail(rd16(0xFABF + c), (uint16_t)(rd16(DP + 0x3C) | rd16(0xFAD1 + c)));
        full = sprite_parts_stream(bus_rd16(0x86C89E + (uint32_t)((rd16(R + 0x3B) << 1) & 0x00FE)));
      } else {  // a rival's way
        const uint16_t head[9] = {rd16(0x37EC + r14), 0x9000, rd16(0xFAB4 + c), rd16(0x36EE + r14), rd16(0x36EC + r14),
                                  rd16(0x34EE + r14), rd16(0x34EC + r14), bus_rd16(0x83ACEC + frame), rd16(0xFABB + c)};
        wr16(DP + 0x2A, dsp4_objects_car(head));
        dsp4_objects_car_tail(rd16(0xFABF + c), (uint16_t)(rd16(DP + 0x3C) | rd16(0xFAD1 + c)));
        const uint16_t d = (uint16_t)(rd16(0x34EC + r14) - rd16(0x34EE + r14));
        const uint16_t a = (uint16_t)(rd16(DP + 0x2A) - (uint16_t)(d << 1));
        static const uint16_t steps[] = {0xFFA0, 0xFFC0, 0xFFE8, 0x0018, 0x0040, 0x0060};
        uint32_t band = 0;
        for(unsigned i = 0; i < 6; i++, band += 2)
          if((uint16_t)(a - steps[i]) & 0x8000) break;
        const uint16_t parts = (uint16_t)(bus_rd16(0x86AFD8 + band) + bus_rd16(0x849180 + frame));
        full = sprite_parts_stream(bus_rd16(0x860000 + (uint32_t)parts));
      }
      if(full) goto done;
      wr16(DP + 0x28, (uint16_t)(rd16(DP + 0x28) + 2));
      car = rd16(0x1E6A + (uint32_t)rd16(DP + 0x28));
      if(rd16(0xFAB6 + (uint32_t)car) != rd16(DP + 0x2C)) break;
    }
  }
next_row:
  wr16(DP + 0x2C, (uint16_t)(rd16(DP + 0x2C) + 1));
  if(rd16(DP + 0x2C) == rd16(0x019A)) {
    wr16(DP + 0x2C, 0);
    wr16(DP + 0x28, 0);
  }
  wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 2));
  if(rd16(DP + 0x14) != rd16(DP + v->end)) goto objects;
done:
  dsp4_objects_end();  // (0, $8000)
  bool c = true;  // the carry at the original's exits
  if(v->first == 0) {
    wr16(0x1E02, 0);
    // the near object's highlight ($82:C123-$C167; two-race-54, from its bytes; dead in the VS race:
    // view 0's head clears $1DF6 ($82:BEBE) and no VS code sets it). Player 1's copy ($82:D1F8)
    // with two differences: no stop on a zero table word, and the row table at $84:8100
    if(rd16(0x1DF6) != 0) {
      const uint16_t v = bus_rd16(0x86AE36 + (uint32_t)rd16(0x1DF6));
      wr16(DP + 0x14, v);
      wr16(0x1E04, 0x007F);
      const uint16_t t = bus_rd16(0x848100 + (uint32_t)rd16(0x39EE));
      const uint32_t idx = (uint16_t)((uint16_t)(t << 1) + v + (t >> 15));  // the ASL's carry
      wr16(0x1DFE, bus_rd16(0x860006 + idx));
      wr16(0x1E02, bus_rd16(0x860008 + idx));
      wr16(0x1DFE, (uint16_t)(rd16(0x6591 + (uint32_t)bus_rd16(0x860000 + (uint32_t)v)) + rd16(0x1DFE)));
      wr16(0x1E00, (uint16_t)(rd16(0x45EC) << 4));
      c = (rd16(0x45EC) & 0x1000) != 0;  // the exit's carry: the fourth ASL's (view 0 has no bump or bias)
    }
  }
  if(v->bump) {
    const uint16_t b = rd16(v->bump);
    c = b >= v->first;
    wr16(v->bump, (uint16_t)(b - v->first));
  }
  const uint16_t b4 = rd16(0x0184);
  if(v->bias) c = b4 >= v->bias;
  wr16(v->buf, (uint16_t)(b4 - v->bias));
  return c;
}

// TG3000_ROUTINE($82:BE18) vs_sprites_view0
bool vs_sprites_view0(void) { return vs_sprites(&vs_sprites_tab[0]); }
// TG3000_ROUTINE($82:C170) vs_sprites_view1
bool vs_sprites_view1(void) { return vs_sprites(&vs_sprites_tab[1]); }
// TG3000_ROUTINE($82:C489) vs_sprites_view2
bool vs_sprites_view2(void) { return vs_sprites(&vs_sprites_tab[2]); }
// TG3000_ROUTINE($82:C7BA) vs_sprites_view3
bool vs_sprites_view3(void) { return vs_sprites(&vs_sprites_tab[3]); }

void race_frame_draw_body(void) {
  wr16(DP + 0x86, 0);
  wr16(DP + 0x8E, 0);
  if(rd16(0x00B4) != 0) {
    wr16(DP + 0x86, 0x0220);
    wr16(DP + 0x8E, 0x0220);
  }
  (void)race_road_frame();
  (void)road_rows_stream();
  shake_step();
  object_sprites_stream();
  (void)target_marker_track();
}

// map-fw-17: race_frame_draw for mode 1's two views ($82:8F47 top, $82:8F6B bottom): each view's
// road, windows, shake, sprites and targets, then its high table (their tail jumps)
void mode1_frame_draw_view1_body(void) {
  wr16(DP + 0x86, 0);
  wr16(DP + 0x8E, 0);
  if(rd16(0x00B4) != 0) {
    wr16(DP + 0x86, 0x0220);
    wr16(DP + 0x8E, 0x0220);
  }
  (void)mode1_road_frame_view1();
  (void)mode1_window_view1();
  shake_step();
  mode1_view1_sprites();
  (void)target_marker_track();
}

// TG3000_ROUTINE($82:8F47) mode1_frame_draw_view1
void mode1_frame_draw_view1(void) {
  mode1_frame_draw_view1_body();
  oam_high_load();
}

void mode1_frame_draw_view2_body(void) {
  wr16(DP + 0x88, 0);
  wr16(DP + 0x8E, 0);
  if(rd16(0x00B6) != 0) {
    wr16(DP + 0x88, 0x0220);
    wr16(DP + 0x8E, 0x0220);
  }
  (void)mode1_road_frame_view2();
  (void)mode1_window_view2();
  shake_step2();
  mode1_view2_sprites();
  (void)target_marker_track_view2();
}

// TG3000_ROUTINE($82:8F6B) mode1_frame_draw_view2
void mode1_frame_draw_view2(void) {
  mode1_frame_draw_view2_body();
  oam_high_load2();
}

// TG3000_ROUTINE($82:8923) race_frame_draw
void race_frame_draw(void) {
  race_frame_draw_body();
  oam_high_load();
}

// TG3000_ROUTINE($8A:800B) title_screen (long)
//
// The title screen in three parts, cut at its first two waits (as results_screen): the
// load, the scene (each with a long decompression or two that NMIs land in), the show.
void title_screen(void) {
  title_screen_load();
  title_screen_scene();
  title_screen_show();
}

// (the part up to the first wait: its row is title_screen's entry with endAt $8A:8042)
void title_screen_load(void) {
  wr16(0x0196, 0);
  wr16(0x0198, 0);
  wr16(0x019A, 0);
  video_hdma_enable(0x00);  // (and $420B = 0: no DMA started)
  video_load_screen_long(0x8A9307);
  wr16(0x0008, 0xFBD1);  // the NMI hook
  clear_dp_scratch();
  clear_vram();
  wr16(DP + 0x8C, 0);
  for(int x = 0x1E; x >= 0; x -= 2) wr16((uint16_t)(0x1516 + x), 0);
}

// TG3000_ROUTINE($8A:8042) title_screen_scene
//
// From the first wait: the scene, the mode 7 view, the sprites, the HDMA and the palettes.
void title_screen_scene(void) {
  wait_frames(1);
  track_preview_maybe();
  hdma_gradients_init();
  clear_dp_scratch();
  objects_clear_all();
  vram_planes_build();
  title_scene_load();
  mode7_view(DP);
  oam_from_objects();
  hdma_title_setup();
  wr16(DP + 0x46, 0x0087);
  wr16(DP + 0x44, 0x82CA);
  wr16(DP + 0x56, 0x0008);
  wr16(DP + 0x62, 0xFFFF);
  wr16(0x050A, 0x0001);
  wr16(0x050C, 0x0001);
  scene_step();
  title_view_line_a();
  title_view_line_b();
  title_bob_step();
  title_sprites_place();
  rotation_from_angle();
  title_bg2_scroll();
  scene_objects_place();
  screen_objects_place();
  oam_from_objects();
  wr16(DP + 0x8A, 0x0004);
  dma_hdma_setup(6, 0x43, 0x21, 0x7E2C00);
  dma_hdma_set_indirect_bank(6, 0x7E);
  palettes_load_8a();
}

// TG3000_ROUTINE($8A:80C8) title_screen_show
//
// From the second wait: the screen on, then a frame at a time until D+$58 is set, or D+$8C
// is set with D+$9A at 0. D+$5A (never set in the movies) asks for one of three graphics
// uploads first.
void title_screen_show(void) {
  wait_frames(1);
  video_hdma_enable(0xFE);
  platform_set_interrupts(0x81);
  wr16(DP + 0x98, 0x0F00);
  wr16(DP + 0x96, 0x0080);
  for(;;) {
    fade_out_on_confirm_once();
    wait_frames(1);
    mode7_view(DP);
    const uint16_t ask = rd16(DP + 0x5A);
    if(ask != 0) {
      wr16(DP + 0x14, 0x007E);
      if(ask == 2) upload_vram_now(0x3000, 0x7E, 0xB5D2, 0x0520);
      else if(ask == 3) upload_vram_now(0x2000, 0x7E, 0xBAF2, 0x0280);
      else upload_vram_now(0x3000, 0x7E, 0xA071, 0x1300);
      wr16(DP + 0x5A, 0);
    }
    tile_anim_step();
    wr16(0x0026, (uint16_t)(rd16(0x0026) | 0x0002));
    scene_step();
    title_view_line_a();
    title_view_line_b();
    title_bob_step();
    title_sprites_place();
    rotation_from_angle();
    scene_objects_place();
    screen_objects_place();
    title_bg2_scroll();
    oam_from_objects();
    if(rd16(DP + 0x58) != 0) break;
    if(rd16(DP + 0x8C) != 0 && rd16(DP + 0x9A) == 0) break;
  }
  wait_frames(8);
}

// The ticker screen's two camera tracks: D+$26 and D+$28 index ($81) tables of (time, step)
// pairs at `t22` and `t24`, moving on when D+$86 reaches the next time; each step is added
// to D+$22 and D+$24.
static void ticker_track(uint16_t dp, uint16_t t22, uint16_t t24) {
  uint16_t x = rd16(dp + 0x26);
  if(rd16(dp + 0x86) >= bus_rd16(0x810000 + (uint32_t)(uint16_t)(t22 + 2 + x))) {
    x = (uint16_t)(x + 4);
    wr16(dp + 0x26, x);
  }
  wr16(dp + 0x22, (uint16_t)(bus_rd16(0x810000 + (uint32_t)(uint16_t)(t22 + x)) + rd16(dp + 0x22)));
  x = rd16(dp + 0x28);
  if(rd16(dp + 0x86) >= bus_rd16(0x810000 + (uint32_t)(uint16_t)(t24 + 2 + x))) {
    x = (uint16_t)(x + 4);
    wr16(dp + 0x28, x);
  }
  wr16(dp + 0x24, (uint16_t)(bus_rd16(0x810000 + (uint32_t)(uint16_t)(t24 + x)) + rd16(dp + 0x24)));
}

// TG3000_ROUTINE($80:E4E6) ticker_screen
//
// The scrolling-text (ticker) screen, in two parts around its first wait (the one inside
// split_screen_setup, as results_screen): the load, split_screen_setup, then the show.
static void ticker_task2(uint16_t dp) { ticker_screen_show(dp, false); }

void ticker_screen(void) {
  ticker_screen_load();
  split_screen_setup(0xE5F9, 0x81);  // (its return address as the JSR pushed it, and DB)
  platform_task_split(ticker_task2);  // player 2's half (port request D)
  ticker_screen_show(DP, false);
  platform_task_join();
}

// (the part up to split_screen_setup: its row is ticker_screen's entry with endAt $80:E5F7)
void ticker_screen_load(void) {
  uint16_t end;
  video_load_screen(0x81CB74);
  decompress_to_vram(DP, 0x88, 0x8601, 0x4000);
  // a graphic's high bytes, then its low bytes filled from $81:CBF8 (VMAIN 0: a step after
  // the low byte), each from VRAM word 0
  const uint16_t len = decompress_near(DP, 0x88, 0x8C7D, 0x7F, 0x0000, &end);
  video_set_vram_address(0x0000);
  dma_stream_setup(0, 0x00, 0x19, 0x7F0000);
  dma_stream_size(0, len ? len : 0x10000);
  dma_stream_kick(0x01);
  video_set_vram_address(0x0000);
  video_set_vram_increment(0x00);
  dma_stream_setup(0, 0x08, 0x18, 0x81CBF8);
  dma_stream_size(0, 0x4000);
  dma_stream_kick(0x01);
  // seven rows of $11 bytes into the low bytes of VRAM words $0000, $0080, ... $0300
  decompress_near(DP, 0x95, 0x8000, 0x7F, 0x0000, &end);
  for(uint16_t i = 0; i < 7; i++) {
    dma_stream_setup(0, 0x00, 0x18, 0x7F0000 + 0x11u * i);  // (the channel's source moves on)
    dma_stream_size(0, 0x0011);
    video_set_vram_address((uint16_t)(0x0080 * i));
    dma_stream_kick(0x01);
  }
  video_set_vram_increment(0x80);
  // four indirect HDMA channels from bank $81 (their data in bank $00)
  static const struct { uint8_t target; uint16_t table; } hdma[4] = {
    {0x1B, 0xCBF9}, {0x1D, 0xCC00}, {0x1F, 0xCC07}, {0x0D, 0xCC0E},
  };
  for(int c = 0; c < 4; c++) {
    dma_hdma_setup(c + 1, 0x43, hdma[c].target, 0x810000 | hdma[c].table);
    dma_hdma_set_indirect_bank(c + 1, 0x00);
  }
  video_hdma_enable(0x1E);
  wr16(0x0148, rd16(0x03AB));
  wr16(0x0248, rd16(0x03DA));
}

// TG3000_ROUTINE($80:E5FA) ticker_screen_show
//
// After split_screen_setup: the sprites and the record the ticker reads, the player's
// name and car blocks at $7F:2000, then a frame at a time until D+$9A's low 15 bits are 0:
// the zoom in ($03A8 = 0), the pass ($03A8 below 10) or a still view (never run). Returns
// the carry the original leaves: the last ticker step's, else `carry` (the caller's).
bool ticker_screen_show(uint16_t dp, bool carry) {
  wr16(dp + 0x4A, 0xFFFE);
  const uint16_t rec = rd16(dp + 0x92);
  wr16(dp + 0xB8, bus_rd16(0x818B40 + (uint32_t)rec));
  wr16(dp + 0xB4, (uint16_t)(bus_rd16(0x818B43 + (uint32_t)rec) + 4));
  wr16(dp + 0x5C, bus_rd16(0x818B45 + (uint32_t)rec));
  wr8(dp + 0xAD, bus_rd8(0x818B42 + (uint32_t)rec));
  wr8(dp + 0xBC, 0x11);
  wr8(dp + 0xA8, 0x07);
  queue_7f_init(dp);
  wr16(dp + 0x7A, 0);
  wr16(dp + 0x7C, 0);
  wr16(dp + 0x7E, 0);
  ticker_sprite_draw(dp);
  oam_finish_near(dp);
  // three MVNs into bank $81: $20 bytes from $9C:9073, the car's $1E bytes from $89 (after
  // a word from $9D:9F0A), $20 bytes from $9F:8BFB
  const uint16_t c4 = rd16(dp + 0xC4);
  for(uint16_t i = 0; i < 0x20; i++) wr8((uint16_t)(c4 + 0x0100 + i), bus_rd8(0x9C9073 + i));
  const uint16_t car = rd16((uint16_t)(0x0392 + rd16(dp + 0x94))) & 0x00FF;
  wr16(dp + 0x7A, car);
  const uint16_t from = (uint16_t)((uint16_t)(car * 15) * 2 + 0x8380);
  wr16(c4, bus_rd16(0x9D9F0A));
  for(uint16_t i = 0; i < 0x1E; i++) wr8((uint16_t)(c4 + 2 + i), bus_rd8(0x890000 + (uint16_t)(from + i)));
  for(uint16_t i = 0; i < 0x20; i++) wr8((uint16_t)(c4 + 0x0120 + i), bus_rd8(0x9F8BFB + i));
  for(uint16_t x = 0, y = c4; x < 0x0E; x += 2, y = (uint16_t)(y + 0x20)) {
    wr16((uint16_t)(y + 0x0122), bus_rd16(0x81D2A9 + x));
    wr16((uint16_t)(y + 0x0124), bus_rd16(0x81D2B7 + x));
    wr16((uint16_t)(y + 0x0126), 0);
  }
  if(!(rd16(dp + 0x76) & 0x0020)) {
    wr16(dp + 0x98, 0x0F00);
    wr16(dp + 0x96, 0x0080);
    static const uint8_t zeroed[] = {0x80, 0x82, 0x84, 0x86, 0x22, 0x24, 0x26, 0x28, 0x2A};
    for(unsigned i = 0; i < sizeof zeroed; i++) wr16(dp + zeroed[i], 0);
    wr16(dp + 0x2C, 0x0040);
    wr16(dp + 0x80, 0xF400);
    uint16_t x = rd16(dp + 0x5E), y = rd16(dp + 0x94);
    const uint16_t kind = rd16((uint16_t)(0x03A8 + rd16(dp + 0x94)));
    if(kind < 3) {
      y = bus_rd16(0x81D3C3 + (uint32_t)(kind * 2));
      block_copy_7f2000(dp, &x, &y);
      name_copy_7f2000(dp, &x, &y);
      car_blocks_7f2000(dp, &x, &y);
      car_block_7f2000(dp, &x, &y);
    } else if(kind < 0x0A) {
      name_copy_7f2000(dp, &x, &y);
      y = 0x018D;
      block_copy_7f2000(dp, &x, &y);
      car_blocks_7f2000(dp, &x, &y);
      car_block_7f2000(dp, &x, &y);
    } else {  // never run
      name_copy_7f2000(dp, &x, &y);
      car_blocks_7f2000(dp, &x, &y);
      y = 0x019F;
      block_copy_7f2000(dp, &x, &y);
      car_block_7f2000(dp, &x, &y);
    }
    wr16(0x7F2000 + (uint32_t)x, 0);
    wr16(dp + 0x46, 0x0110);
    const uint16_t view = rd16((uint16_t)(0x03A8 + rd16(dp + 0x94)));
    if(view == 0) {  // the zoom in
      for(uint16_t i = 0, at = rd16(dp + 0x5E); i < 0x20; i++, at = (uint16_t)(at + 4)) wr16(0x7F1000 + (uint32_t)at, 0);
      wr16(dp + 0x3E, 0);
      do {
        wait_frames(1);
        ticker_track(dp, 0xCC15, 0xCC31);
        const uint16_t t = rd16(dp + 0x86);
        if(t >= 0x0060) {
          if(t < 0x0080) wr16(dp + 0x82, (uint16_t)(rd16(dp + 0x82) + 0x0018));
          uint16_t a = rd16(dp + 0x80);
          if(a & 0x8000) {
            a = (uint16_t)(a + 0x0020);
            if(!(a & 0x8000)) a = 0;
          } else {
            a = (uint16_t)(a - 0x0020);
            if(a & 0x8000) a = 0;
          }
          wr16(dp + 0x80, a);
          if(rd16(dp + 0x2A) != 0x0040) wr16(dp + 0x2A, (uint16_t)(rd16(dp + 0x2A) + 0x0010));
          if(rd16(dp + 0x2C) < 0x0066) wr16(dp + 0x2C, (uint16_t)(rd16(dp + 0x2C) + 0x0002));
          a = (uint16_t)(rd16(dp + 0x84) - 0xFE3E);
          if(a & 0x8000) a = 0;  // (never run)
          if(!((uint16_t)(a - 0x0040) & 0x8000)) a = rd16(dp + 0x2A);
          wr16(dp + 0x84, (uint16_t)(rd16(dp + 0x84) - (a >> 2)));
        }
        carry = ticker_scene_step(dp);
      } while(rd16(dp + 0x9A) & 0x7FFF);
    } else if(view < 0x0A) {  // the pass
      wr16(dp + 0x80, 0xF000);
      do {
        wait_frames(1);
        ticker_track(dp, 0xCC71, 0xCC91);
        const uint16_t t = rd16(dp + 0x86);
        if(t >= 0x0018) {
          uint16_t a = rd16(dp + 0x80);
          if(t >= 0x00A0) {
            if((uint16_t)(a - 0xFF01) & 0x8000) a = 0xFF01;
            a = (uint16_t)(rd16(dp + 0x80) - (uint16_t)(a - 1));
            if(!(a & 0x8000)) {
              a = 0;
              wr16(dp + 0x20, 0);
            }
          } else {
            a = (uint16_t)(a - 0x0080);
            if((uint16_t)(a - 0xE800) & 0x8000) a = 0xE800;
          }
          wr16(dp + 0x80, a);
        }
        carry = ticker_scene_step(dp);
      } while(rd16(dp + 0x9A) & 0x7FFF);
    } else {  // a still view (never run)
      do {
        wait_frames(1);
        wr16(dp + 0x80, 0);
        wr16(dp + 0x7C, 0xF870);
        wr16(dp + 0x7E, 0);
        wr16(dp + 0x84, 0);
        carry = ticker_scene_step(dp);
      } while(rd16(dp + 0x9A) & 0x7FFF);
    }
  }
  wait_flag_76(dp);
  // (SEI: interrupts masked until the caller's CLI; as with the CLIs elsewhere, the I flag
  // is not a platform call)
  wr16(0x0008, 0x8934);
  wr16(0x0005, 0x89B2);
  video_hdma_enable(0x00);  // (a 16-bit store at $420B: no DMA, and $420C = 0)
  return carry;
}

// TG3000_ROUTINE($80:EE56) intro_screen
//
// The intro (the mode 7 zoom to the title), in two parts cut at its first wait: the load,
// then the show.
void intro_screen(void) {
  intro_screen_load();
  intro_screen_show();
}

// (the part up to the first wait: its row is intro_screen's entry with endAt $80:F115)
void intro_screen_load(void) {
  uint16_t end;
  wr16(0x0196, 0);
  wr16(0x0198, 0);
  wr16(0x019A, 0);
  video_load_screen(0x80FB5C);
  decompress_to_vram(DP, 0x8D, 0x8000, 0x5010);
  decompress_to_vram(DP, 0x91, 0xAADF, 0x7400);
  decompress_near(DP, 0x91, 0xAB17, 0x7E, 0x2000, &end);
  // the mode 7 graphics: a map's high bytes (the characters) to VRAM from word 0
  const uint16_t len = decompress_near(DP, 0x94, 0x8020, 0x7F, 0x0000, &end);
  video_set_vram_address(0x0000);
  dma_stream_setup(0, 0x02, 0x19, 0x7F0000);
  dma_stream_size(0, len ? len : 0x10000);
  dma_stream_kick(0x01);
  for(uint32_t x = 0; x < 0x8000; x += 2) wr16(0x7F0000 + x, 0);
  // the mode 7 map: eight rows of ten tiles from $7F:4000 (20 bytes a row, one tile in two
  // bytes' low half) into the cleared $7F:0000 map at $7F:050B, a row every 128 bytes; each
  // 16-bit store overlaps the next (DB = $7F)
  decompress_near(DP, 0x90, 0xC343, 0x7F, 0x4000, &end);
  for(uint16_t r = 0, x = 0x050B, y = 0x4000; r < 8; r++, x = (uint16_t)(x + 0x80), y = (uint16_t)(y + 0x14)) {
    for(uint16_t k = 0; k < 10; k++) wr16(0x7F0000 + (uint16_t)(x + k), rd16(0x7F0000 + (uint16_t)(y + 2 * k)));
  }
  wr16(DP + 0x14, 0);  // (its row count)
  video_set_vram_address(0x0000);
  video_set_vram_increment(0x00);
  dma_stream_setup(0, 0x02, 0x18, 0x7F0000);
  dma_stream_size(0, 0x4000);
  dma_stream_kick(0x01);
  video_set_vram_increment(0x80);
  for(uint16_t i = 0; i < 0x0140; i++) video_write_vram_word((uint16_t)(0x4400 + i), 0x00A8);
  for(uint16_t i = 0; i < 0x0008; i++) video_write_vram_word((uint16_t)(0x4540 + i), 0x00FF);
  for(uint16_t x = 0; x < 0x0800; x += 2) wr16(0x7F0000 + x, 0);
  for(uint16_t i = 0; i < 0x0010; i++) video_write_vram_word((uint16_t)(0x5000 + i), 0x0000);
  oam_clear();
  // seven MVNs into bank $81 (the palettes and sprite records at $0500-$05DF)
  static const struct { uint32_t src; uint16_t dst, n; } moves[7] = {
    {0x8C95C3, 0x0600, 0x20}, {0x8984F2, 0x0502, 0x20}, {0x9D9ECA, 0x0540, 0x40}, {0x8F84AE, 0x0520, 0x20},
    {0x8F84CE, 0x0580, 0x20}, {0x8F84EE, 0x05A0, 0x20}, {0x8F850E, 0x05C0, 0x20},
  };
  for(int m = 0; m < 7; m++)
    for(uint16_t i = 0; i < moves[m].n; i++) wr8((uint16_t)(moves[m].dst + i), bus_rd8(moves[m].src + i));
  wr16(0x0500, 0x17E5);
  stars_scatter_8a();  // (the bank $80 copy, stars_scatter)
  type_text_start(0x81, 0xD750, 0x05C4);
  wr16(DP + 0xE5, 0x0080);
  wr16(DP + 0xF9, 0x001C);
  video_set_bg_mode(0x07);
  video_set_m7a(0x0100);
  video_set_m7b(0);
  video_set_m7c(0);
  video_set_m7d(0x0100);
  video_set_m7_select(0xC0);
  stars_draw(0x0000, 0x0040);
  oam_finish_0b00_near(DP);
  wr16(0x0026, (uint16_t)(rd16(0x0026) | 0x0003));
  // six HDMA channels from bank $81: 1-4 by tables, 4 indirect (bank $81), 6 and 7 from the
  // WRAM lists at $0D40 and $0D00 (each first count cleared)
  dma_hdma_setup(1, 0x00, 0x05, 0x81D712);
  dma_hdma_setup(2, 0x01, 0x2C, 0x81D72E);
  dma_hdma_setup(3, 0x00, 0x0B, 0x81D720);
  dma_hdma_setup(4, 0x42, 0x10, 0x81D738);
  dma_hdma_set_indirect_bank(4, 0x81);
  dma_hdma_setup(7, 0x01, 0x26, 0x810D00);
  wr16(0x0D00, 0);
  dma_hdma_setup(6, 0x01, 0x28, 0x810D40);
  wr16(0x0D40, 0);
  video_hdma_enable(0xDE);
  wr16(DP + 0x3E, 0);
  wr16(DP + 0x7A, 0x27FF);
  wr16(DP + 0x7C, 0);
  wr16(DP + 0x80, 0);
  wr16(DP + 0x82, 0);
  wr16(DP + 0x86, 0x4000);
  wr16(DP + 0x7E, 0x001B);
  wr16(DP + 0x3C, 0xC000);
  wr16(DP + 0x3A, 0x1C00);
  wr16(DP + 0x38, 0x0800);
  wr16(DP + 0x36, 0x0100);
  wr16(DP + 0x34, 0);
  wr16(DP + 0x32, 0);
  zoom_line_tables_build();
  wr16(DP + 0x30, 0);
  wr16(0x0198, 0x0F00);
  wr16(0x0196, 0x0080);
  wr16(0x000E, 0);
  wr16(0x0012, 0);
  wr16(DP + 0x40, 0);
  wr16(DP + 0x7C, 0x0200);
  wr16(DP + 0x86, 0);
  wr16(DP + 0x3A, 0);
  wr16(0x0026, (uint16_t)(rd16(0x0026) | 0x0004));
}

// One step of the intro, by D+$3E ($80:F1E3's table): the zoom, the stars, the slices of
// the title graphic, the title frames and the fade. Returns its carry (set: no stars this
// frame). `carry` is the one before the call (the ASL of D+$3E), which the empty steps leave.
static bool intro_step(uint16_t step, bool carry) {
  bool done;
  if(step >= 8 && step <= 23) {
    upload_slice(step - 8);
    return false;
  }
  switch(step) {
    case 0: mode7_zoom_step(DP); return false;
    case 1: title_stars_spread(carry); return false;
    case 2: title_zoom_pan(&done); return false;
    case 3: title_zoom_cycle(); return false;
    case 4: title_zoom_settle(); return false;
    case 5: intro_upload_part_a(); return false;
    case 6: intro_upload_part_b(); return false;
    case 7: title_mode7_setup(); return false;
    case 24: title_zoom_drop(); return false;
    case 26: title_zoom_count(); return false;
    case 27: title_frame_begin(); return true;
    case 28: title_frame_step(); return true;
    case 29: title_fade_step(); return true;
    case 31: title_scroll_start(); return carry;
    default: return carry;  // 25, 30, 32: empty_80F225 (past 32: never run)
  }
}

// TG3000_ROUTINE($80:F115) intro_screen_show
//
// From the first wait: a frame at a time, the mode 7 map to VRAM $4000, the background
// colour by D+$30, the BG2 scroll, the HDMA lists by D+$36, one intro step, the stars, the
// typed text; a button (B, Y, A or X on either pad) starts the fade out; until the fade is
// done. Returns whether $0026 bit 2 was still set at the end (the TRB's Z clear).
bool intro_screen_show(void) {
  for(;;) {
    wait_frames(1);
    video_upload_vram(0x4000, 0x7F0000, 0x0800);
    video_set_color(0x00, bus_rd16(0x81D9AC + (uint32_t)(uint16_t)(rd16(DP + 0x30) * 2)));
    video_set_bg2_vofs(rd16(DP + 0x82));
    const uint16_t lists = (uint16_t)(rd16(DP + 0x36) + 0x0D00);
    dma_hdma_set_table(7, lists);
    dma_hdma_set_table(6, (uint16_t)(lists + 0x0040));
    wr16(DP + 0x84, rd16(DP + 0x82));
    const uint16_t step = rd16(DP + 0x3E);
    if(!intro_step(step, (step & 0x8000) != 0)) {
      stars_draw(rd16(DP + 0x7C), (uint16_t)(rd16(DP + 0x86) >> 8));
      oam_finish_0b00_near(DP);
      wr16(0x0026, (uint16_t)(rd16(0x0026) | 0x0002));
    }
    text_type_step(DP);
    uint16_t a = (uint16_t)(rd16(DP + 0xF6) - 3);
    if(a & 0x8000) a = 0;
    wr16(DP + 0x82, (uint16_t)((uint16_t)(a << 3) + 0xFFFF));
    if(rd16(DP + 0xF8) & 0x0001) {
      wr16(DP + 0xF8, (uint16_t)(rd16(DP + 0xF8) & ~0x0001));
      wr16(DP + 0x3E, (uint16_t)(rd16(DP + 0x3E) + 1));
    }
    bool press = (rd16(0x000E) & 0xC0C0) != 0;
    wr16(0x000E, (uint16_t)(rd16(0x000E) & ~0xC0C0));
    if(!press) {
      press = (rd16(0x0012) & 0xC0C0) != 0;
      wr16(0x0012, (uint16_t)(rd16(0x0012) & ~0xC0C0));
    }
    if(press) {
      wr16(0x0198, 0);
      wr16(0x0196, 0xFF80);
      sfx_confirm();
    }
    pads_read_long();  // (with D = 0)
    if(rd16(0x019A) == 0) break;
  }
  const bool set = (rd16(0x0026) & 0x0004) != 0;
  wr16(0x0026, (uint16_t)(rd16(0x0026) & ~0x0004));
  return set;
}

// TG3000_ROUTINE($80:FBA5) title_screen_run (long)
//
// The title screen from bank $80: the track in $1536, the title graphics decompressed from
// $9A:EB44 to $7E:8000 (with DB = $8A, D = $0100), the screen, then HDMA off. Its prologue
// and epilogue are rows of their own around the JSL.
void title_screen_run(uint16_t track) {
  title_screen_run_open(track);
  title_screen();
  title_screen_run_close();
}
void title_screen_run_open(uint16_t track) {
  wr16(0x1536, track);
  uint16_t end;
  decompress(DP, 0x9A, 0xEB44, 0x7E, 0x8000, &end);
}
// TG3000_ROUTINE($80:FBC5) title_screen_run_close
void title_screen_run_close(void) {
  video_hdma_enable(0x00);  // (and $420B = 0: no DMA)
}

// TG3000_ROUTINE($80:FBDC) results_screen_run (long)
//
// The results screen from bank $80 (DB = $8A, D = $0100), then HDMA off.
void results_screen_run(void) {
  results_screen();
  results_screen_run_close();
}
// TG3000_ROUTINE($80:FBEC) results_screen_run_close
void results_screen_run_close(void) {
  video_hdma_enable(0x00);  // (and $420B = 0)
}

// The menu bar's line window ($80:C5E0, the menu task's per-frame callback at D+$EC, called
// from the menus' NMI with either player's D): the HDMA lines at $1B00 + D+$F2 open and
// close by D+$4C (0 to $20 in steps of 4), the step chosen by D+$4E through $80:C636.

// TG3000_ROUTINE($80:C5E0) menu_bar_lines
// The window's middle lines (to the dispatch): $1B03-$1B08 + D+$F2 from D+$4C and D+$E8.
// Returns the step's table offset (D+$4E * 2).
uint16_t menu_bar_lines(uint16_t dp) {
  const uint16_t x = rd16((uint16_t)(dp + 0xF2));
  const uint8_t l = rd8((uint16_t)(dp + 0x4C));
  const uint16_t e8 = rd16((uint16_t)(dp + 0xE8)), l16 = rd16((uint16_t)(dp + 0x4C));
  // SEC, two SBCs: the second borrows the first's carry
  const uint8_t once = (uint8_t)(0x40 - l);
  const uint8_t twice = (uint8_t)(once - l - (l > 0x40 ? 1 : 0));
  const uint16_t top = (uint16_t)(0xFFFF - e8 + l16);
  if(twice == 0) {
    wr8((uint16_t)(0x1B03 + x), 0x01);
    wr8((uint16_t)(0x1B06 + x), (uint8_t)(0x13 + l));
    wr16((uint16_t)(0x1B07 + x), top);
    wr16((uint16_t)(0x1B04 + x), top);
  } else {
    wr8((uint16_t)(0x1B03 + x), twice);
    wr8((uint16_t)(0x1B06 + x), (uint8_t)(0x14 + l));
    wr16((uint16_t)(0x1B07 + x), top);
    wr16((uint16_t)(0x1B04 + x), (uint16_t)(0xFFFF - e8));
  }
  return (uint16_t)(rd16((uint16_t)(dp + 0x4E)) << 1);
}

// TG3000_ROUTINE($80:C642) menu_bar_open_step
// Step 1: the window opens by 4 lines a frame; at $20, the step back to 0.
void menu_bar_open_step(uint16_t dp) {
  if(rd16((uint16_t)(dp + 0x4C)) == 0x0020) wr16((uint16_t)(dp + 0x4E), 0);
  else wr16((uint16_t)(dp + 0x4C), (uint16_t)(rd16((uint16_t)(dp + 0x4C)) + 4));
}

// TG3000_ROUTINE($80:C651) menu_bar_close_step
// Step 2: the window closes by 4 lines a frame; at 0, the step back to 0.
void menu_bar_close_step(uint16_t dp) {
  if(rd16((uint16_t)(dp + 0x4C)) == 0) wr16((uint16_t)(dp + 0x4E), 0);
  else wr16((uint16_t)(dp + 0x4C), (uint16_t)(rd16((uint16_t)(dp + 0x4C)) - 4));
}

// Steps 3-5 open the window by 4 lines a frame (at $20, the step back to 0) and draw into it.
static bool menu_bar_open_more(uint16_t dp) {
  if(rd16((uint16_t)(dp + 0x4C)) == 0x0020) {
    wr16((uint16_t)(dp + 0x4E), 0);
    return false;
  }
  wr16((uint16_t)(dp + 0x4C), (uint16_t)(rd16((uint16_t)(dp + 0x4C)) + 4));
  return true;
}

// TG3000_ROUTINE($80:C65D) menu_bar_open_colours_step
// Step 3: with the window's four colour words at D+$C4 + $18 by its height ($81:C0DC...).
void menu_bar_open_colours_step(uint16_t dp) {
  if(!menu_bar_open_more(dp)) return;
  const uint32_t k = (uint32_t)((rd16((uint16_t)(dp + 0x4C)) >> 1) & 0xFFFE);
  const uint16_t c4 = rd16((uint16_t)(dp + 0xC4));
  wr16((uint16_t)(c4 + 0x0018), rom16(0x81C0DC + k));
  wr16((uint16_t)(c4 + 0x001A), rom16(0x81C0EE + k));
  wr16((uint16_t)(c4 + 0x001C), rom16(0x81C100 + k));
  wr16((uint16_t)(c4 + 0x001E), rom16(0x81C112 + k));
}

// TG3000_ROUTINE($80:C68D) menu_bar_open_controls_step
// Step 4: with the controls menu's sprites.
void menu_bar_open_controls_step(uint16_t dp) {
  if(!menu_bar_open_more(dp)) return;
  menu_controls_sprites(dp);
  oam_finish_near(dp);
}

// TG3000_ROUTINE($80:C6A2) menu_bar_open_panel_step
// Step 5: with the menu panel's sprites.
void menu_bar_open_panel_step(uint16_t dp) {
  if(!menu_bar_open_more(dp)) return;
  menu_panel_sprites(dp);
  oam_finish_near(dp);
}

// TG3000_ROUTINE($80:C6B9) menu_bar_lines_end
// Every step's end (step 0 is it alone): the window's first lines, $1B00-$1B02 + D+$F2.
// Returns the last word written ($FFFF - D+$E8 - D+$4C).
uint16_t menu_bar_lines_end(uint16_t dp) {
  const uint16_t x = rd16((uint16_t)(dp + 0xF2));
  wr8((uint16_t)(0x1B00 + x), (uint8_t)(0x18 + rd8((uint16_t)(dp + 0x4C))));
  const uint16_t v = (uint16_t)(0xFFFF - rd16((uint16_t)(dp + 0xE8)) - rd16((uint16_t)(dp + 0x4C)));
  wr16((uint16_t)(0x1B01 + x), v);
  return v;
}

// TG3000_ROUTINE($80:CE7F) menu_bit_word
//
// The word of $80:CE96 for the lowest set bit of `bits` (its SEC / ROR loop: Y = twice the
// bit's number; no bit set: 16, the word past the table's 16).
uint16_t menu_bit_word(uint16_t bits) {
  uint16_t y = 0;
  while(!(bits & 1) && y < 32) {
    bits = (uint16_t)(bits >> 1);
    y = (uint16_t)(y + 2);
  }
  return rom16(0x80CE96 + (uint32_t)y);
}

// TG3000_ROUTINE($80:CA97) menu_frame_sprites
//
// A menu frame's sprites at $0900 + D+$74: four corners (tiles $150, flipped three ways)
// around a box D+$4A wide, centred on (D+$7A, D+$7C) + $1E19 + D+$E7; then its top and
// bottom edges, two tiles $151 every 8 pixels while the width allows; then the group of
// $81:BF40 at (D+$E8 + $18, $11). Returns the group's end (sprite_group).
uint32_t menu_frame_sprites(uint16_t dp) {
  const uint16_t w = rd16(dp + 0x4A);
  wr16(dp + 0x14, (uint16_t)(w >> 1));
  uint16_t x = rd16(dp + 0x74);
  const uint16_t at = (uint16_t)(((rd8(dp + 0x7C) << 8) | rd8(dp + 0x7A)) + 0x1E19 + rd16(dp + 0xE7) - rd16(dp + 0x14));
  wr16(dp + 0x14, at);
  wr16((uint16_t)(0x0900 + x), at);
  wr16((uint16_t)(0x0904 + x), (uint16_t)(at + w));
  wr16((uint16_t)(0x0908 + x), (uint16_t)(at + w + 0x0400));
  wr16((uint16_t)(0x090C + x), (uint16_t)(at + 0x0400));
  wr16((uint16_t)(0x0902 + x), 0x2150);
  wr16((uint16_t)(0x0906 + x), 0x6150);
  wr16((uint16_t)(0x090A + x), 0xE150);
  wr16((uint16_t)(0x090E + x), 0xA150);
  for(uint16_t k = 1; k < 0x10; k += 4) wr16((uint16_t)(0x0B00 + k + x), 0);
  x = (uint16_t)(x + 0x10);
  for(uint16_t left = w; left >= 8; ) {
    left = (uint16_t)(left - 8);
    wr16(dp + 0x16, left);
    wr16(dp + 0x14, (uint16_t)(rd16(dp + 0x14) + 8));
    wr16((uint16_t)(0x0900 + x), rd16(dp + 0x14));
    wr16((uint16_t)(0x0904 + x), (uint16_t)(rd16(dp + 0x14) + 0x0400));
    wr16((uint16_t)(0x0902 + x), 0x2151);
    wr16((uint16_t)(0x0906 + x), 0xA151);
    wr16((uint16_t)(0x0B01 + x), 0);
    wr16((uint16_t)(0x0B05 + x), 0);
    x = (uint16_t)(x + 8);
  }
  wr16(dp + 0x74, x);
  wr16(dp + 0x14, 0x0011);
  wr16(dp + 0x16, (uint16_t)(rd16(dp + 0xE8) + 0x0018));
  wr16(dp + 0x18, 0);
  return sprite_group(dp, 0x81BF40);
}

// TG3000_ROUTINE($80:D026) menu_panel_sprites
//
// A menu panel by D+$7C (the choice): two sprite groups ($81:BE5A at the choice's x from
// $81:C216, $81:BEFE at x $80; the choices from $0E on use $BEAC and $BF14, never run), the
// choice's colour word ($81:C254 at D+$C4 + $150); D+$7C and D+$7E step one toward the
// targets the car's $03A7 picks ($81:C20E, $81:C212); then a frame D+$7E high: six corner and
// side tiles ($2550-$2552) and its edges every 8 pixels (tile $2551).
void menu_panel_sprites(uint16_t dp) {
  const uint16_t choice = rd16(dp + 0x7C);
  wr16(dp + 0x14, rom16(0x81C216 + (uint32_t)(uint16_t)(choice << 1)));
  wr16(dp + 0x16, (uint16_t)(rd16(dp + 0xE8) + 0x0024));
  wr16(dp + 0x18, 0x00D0);
  sprite_group(dp, choice < 0x000E ? 0x81BE5A : 0x81BEAC);
  wr16(dp + 0x14, 0x0080);
  wr16(dp + 0x16, (uint16_t)(rd16(dp + 0xE8) + 0x0025));
  wr16(dp + 0x18, 0x00D0);
  sprite_group(dp, rd16(dp + 0x7C) < 0x000E ? 0x81BEFE : 0x81BF14);
  wr16((uint16_t)(rd16(dp + 0xC4) + 0x0150), rom16(0x81C254 + (uint32_t)(rd16(dp + 0x7C) & 0xFFFE)));
  const uint32_t t = (uint32_t)((rd16((uint16_t)(0x03A7 + rd16(dp + 0x94))) & 0x00FF) << 1);
  for(int k = 0; k < 2; k++) {  // D+$7C toward $81:C20E, D+$7E toward $81:C212 (never off)
    const uint16_t adr = k ? (uint16_t)(dp + 0x7E) : (uint16_t)(dp + 0x7C);
    const uint16_t v = rd16(adr), target = rom16((k ? 0x81C212 : 0x81C20E) + t);
    if(v != target) wr16(adr, (uint16_t)((uint16_t)(v - target) & 0x8000 ? v + 1 : v - 1));
  }
  const uint16_t h = rd16(dp + 0x7E);
  wr16(dp + 0x16, (uint16_t)(h >> 1));
  wr16(dp + 0x14, (uint16_t)(h >> 2));
  const uint16_t at = (uint16_t)(((rd16(dp + 0x7C) << 8) & 0xFF00) + rd16(dp + 0xE7) + 0x1CC2 - rd16(dp + 0x14));
  wr16(dp + 0x14, at);
  uint16_t x = rd16(dp + 0x74);
  static const uint16_t tiles[6][2] = {
    {0x0902, 0x2550}, {0x0906, 0xA550}, {0x090A, 0xE550}, {0x090E, 0x6550}, {0x0912, 0x2552}, {0x0916, 0x6552},
  };
  for(int i = 0; i < 6; i++) wr16((uint16_t)(tiles[i][0] + x), tiles[i][1]);
  const uint16_t half = rd16(dp + 0x16);
  wr16((uint16_t)(0x0900 + x), at);
  wr16((uint16_t)(0x0910 + x), (uint16_t)(at + 0x0700));
  wr16((uint16_t)(0x0904 + x), (uint16_t)(at + 0x0F00));
  wr16((uint16_t)(0x0908 + x), (uint16_t)(at + 0x0F00 + half));
  wr16((uint16_t)(0x0914 + x), (uint16_t)(at + 0x0700 + half));
  wr16((uint16_t)(0x090C + x), (uint16_t)(at + half));
  for(uint16_t k = 1; k < 0x18; k += 4) wr16((uint16_t)(0x0B00 + k + x), 0);
  x = (uint16_t)(x + 0x18);
  if((h >> 1) >= 8) {
    uint16_t left = (uint16_t)((h >> 1) - 8);
    for(;;) {
      wr16(dp + 0x80, left);
      wr16((uint16_t)(0x0902 + x), 0x2551);
      wr16((uint16_t)(0x0906 + x), 0x2551);
      wr16(dp + 0x14, (uint16_t)(rd16(dp + 0x14) + 8));
      wr16((uint16_t)(0x0900 + x), rd16(dp + 0x14));
      wr16((uint16_t)(0x0904 + x), (uint16_t)(rd16(dp + 0x14) + 0x1400));
      wr16((uint16_t)(0x0B01 + x), 0);
      wr16((uint16_t)(0x0B05 + x), 0);
      x = (uint16_t)(x + 8);
      const bool more = rd16(dp + 0x80) >= 8;
      wr16(dp + 0x80, (uint16_t)(rd16(dp + 0x80) - 8));
      if(!more) break;
      left = rd16(dp + 0x80);
    }
  }
  wr16(dp + 0x74, x);
}

// TG3000_ROUTINE($80:CC7E) menu_button_assign
//
// The controls menu: `button` (the pad bits just pressed) given to line D+$48 of the
// player's five ($039D + D+$94, a word each). One button only (none or two: ignored). The
// line that held it gets the line's old button. On line 5 (EXIT) a B/Y/A/X press sets
// D+$4E = 4 and leaves the caller too (its PLA, RTS): returns true then.
bool menu_button_assign(uint16_t dp, uint16_t button) {
  if(rd16(dp + 0x48) == 0x0005) {
    if(!(button & 0xC0C0)) return false;
    if(rd16(dp + 0x4C) != 0) {  // never run
      sfx_confirm_at(dp);
      return false;
    }
    wr16(dp + 0x4E, 0x0004);
    return true;
  }
  sfx_click_at(dp);
  uint16_t a = button, n = 16;
  for(;;) {  // the lowest set bit ...
    const bool bit = a & 1;
    a = (uint16_t)(a >> 1);
    if(bit) break;
    if(--n == 0) return false;  // (never run: no bit)
  }
  for(;;) {  // ... and no other above it
    const bool bit = a & 1;
    a = (uint16_t)(a >> 1);
    if(bit) return false;
    if(--n == 0) break;
  }
  const uint16_t mine = (uint16_t)((rd16(dp + 0x48) << 1) + rd16(dp + 0x94));
  for(uint16_t y = rd16(dp + 0x94); y != 0x000A; y = (uint16_t)(y + 2)) {
    if(bus_rd16(0x810000 | (uint16_t)(0x039D + y)) == button) {  // held by line y: swapped
      const uint16_t old = rd16((uint16_t)(0x039D + mine));
      wr16((uint16_t)(0x039D + mine), button);
      wr16((uint16_t)(0x039D + y), old);
      return false;
    }
  }
  wr16((uint16_t)(0x039D + mine), button);
  return false;
}

// TG3000_ROUTINE($80:CCE1) menu_controls_sprites
//
// The controls menu's sprites: its frame (corners $3350, edges $3351 every 8 pixels) D+$7A
// wide at height D+$4A - D+$4C; D+$4A stepped 2 and D+$7A 8 toward line D+$48's targets
// ($81:C189, $81:C195); the title ($80:CE91) and each line's button name
// (menu_bit_word of $039D-$03A5 + D+$94); the cursor's colours by D+$4C ($81:C1A1...).
void menu_controls_sprites(uint16_t dp) {
  const uint16_t w = rd16(dp + 0x7A);
  wr16(dp + 0x14, (uint16_t)(w >> 1));
  const uint16_t rise = (uint16_t)(rd16(dp + 0x4A) - rd16(dp + 0x4C));
  const uint16_t at = (uint16_t)(((rise << 8) & 0xFF00) + rd16(dp + 0xE7) + 0x1C7C - rd16(dp + 0x14));
  wr16(dp + 0x14, at);
  uint16_t x = rd16(dp + 0x74);
  wr16((uint16_t)(0x0902 + x), 0x3350);
  wr16((uint16_t)(0x0906 + x), 0xB350);
  wr16((uint16_t)(0x090A + x), 0xF350);
  wr16((uint16_t)(0x090E + x), 0x7350);
  wr16((uint16_t)(0x0900 + x), at);
  wr16((uint16_t)(0x0904 + x), (uint16_t)(at + 0x0400));
  wr16((uint16_t)(0x0908 + x), (uint16_t)(at + 0x0400 + w));
  wr16((uint16_t)(0x090C + x), (uint16_t)(at + w));
  for(uint16_t k = 1; k < 0x10; k += 4) wr16((uint16_t)(0x0B00 + k + x), 0);
  x = (uint16_t)(x + 0x10);
  if(w >= 8) {
    wr16(dp + 0x7C, (uint16_t)(w - 8));
    for(;;) {
      wr16((uint16_t)(0x0902 + x), 0x3351);
      wr16((uint16_t)(0x0906 + x), 0x3351);
      wr16(dp + 0x14, (uint16_t)(rd16(dp + 0x14) + 8));
      wr16((uint16_t)(0x0900 + x), rd16(dp + 0x14));
      wr16((uint16_t)(0x0904 + x), (uint16_t)(rd16(dp + 0x14) + 0x0900));
      wr16((uint16_t)(0x0B01 + x), 0);
      wr16((uint16_t)(0x0B05 + x), 0);
      x = (uint16_t)(x + 8);
      const bool more = rd16(dp + 0x7C) >= 8;
      wr16(dp + 0x7C, (uint16_t)(rd16(dp + 0x7C) - 8));
      if(!more) break;
    }
  }
  wr16(dp + 0x74, x);
  const uint32_t line = (uint32_t)(rd16(dp + 0x48) << 1);
  uint16_t h = rd16(dp + 0x4A), target = rom16(0x81C189 + line);
  if(h != target) wr16(dp + 0x4A, (uint16_t)((uint16_t)(h - target) & 0x8000 ? h + 2 : h - 2));
  uint16_t v = rd16(dp + 0x7A);
  target = rom16(0x81C195 + line);
  if(v != target) {
    if(!((uint16_t)(v - target) & 0x8000)) {
      v = (uint16_t)(v - 8);
      if((uint16_t)(v - target) & 0x8000) v = target;
    } else {
      v = (uint16_t)(v + 8);
      wr16(dp + 0x7A, v);
      if(!((uint16_t)(v - target) & 0x8000)) v = target;
    }
    wr16(dp + 0x7A, v);
  }
  wr16(dp + 0x14, 0x3354);
  const uint16_t t = (uint16_t)(0x735B - rd16(dp + 0x4C));
  sprite_text_menu(dp, 0x80CE91, (uint16_t)((uint16_t)(t << 8 | t >> 8) + rd16(dp + 0xE7)));
  static const uint16_t rows[5] = {0x1DAE, 0x27AE, 0x31AE, 0x3BAE, 0x45AE};
  for(int i = 0; i < 5; i++) {
    const uint16_t name = menu_bit_word(rd16((uint16_t)(0x039D + 2 * i + rd16(dp + 0x94))));
    wr16(dp + 0x14, 0x2154);
    sprite_text_menu(dp, 0x800000 | name, (uint16_t)(rows[i] + rd16(dp + 0xE7)));
  }
  const uint16_t c4 = rd16(dp + 0xC4), k = (uint16_t)((rd16(dp + 0x4C) >> 1) & 0xFFFE);
  wr16((uint16_t)(c4 + 0x0122), rom16(0x81C1A1 + (uint32_t)k));
  wr16((uint16_t)(c4 + 0x0124), rom16(0x81C1C5 + (uint32_t)k));
  wr16((uint16_t)(c4 + 0x0126), rom16(0x81C1D7 + (uint32_t)k));
  wr16((uint16_t)(c4 + 0x0128), rom16(0x81C1B3 + (uint32_t)k));
}

// TG3000_ROUTINE($80:C9A6) name_entry_key
//
// The name entry's key D+$48 pressed: a letter ($81:C16C) typed at D+$40 into the name at
// $037E (13 at most, the cursor `_` after it), $1D/$1E delete, $1F/$20 end. The first key
// after a fresh start ($03A9 + D+$94 bit 15) clears the name. Ending (with D+$4C at 0):
// the frame and the name redrawn a frame at a time while its colours run through $81:C124...
// (from D+$3E), then D+$4E = 3, the cursor taken off; it leaves the caller too (PLA, RTS):
// returns true then. A full name or an empty delete: sound $12 (sfx_error, $80:E4D0; never run).
bool name_entry_key(uint16_t dp) {
  const uint16_t key = rd16(dp + 0x48);
  if(key == 0x001F || key == 0x0020) {
    if(rd16(dp + 0x4C) != 0) return false;
    sfx_confirm_at(dp);
    for(uint16_t x = rd16(dp + 0x3E);;) {
      wait_frames(1);
      menu_frame_sprites(dp);
      wr16(dp + 0x14, 0x3354);
      const uint16_t at = (uint16_t)(0x495C + rd16(dp + 0xE8) - rd16(dp + 0x4C));
      uint16_t y = sprite_text_menu(dp, (uint16_t)(0x037E + rd16(dp + 0x94)), (uint16_t)(at << 8 | at >> 8));
      if(rd16(dp + 0x74) < rd16(dp + 0x72)) y = 0;  // (oam_finish_near's Y: 0 when it clears)
      oam_finish_near(dp);
      x = (uint16_t)(x + 2);
      // the colours go where Y points, through DB = $81 (as the original: Y is not reloaded;
      // past $1FFF that is no memory, and the writes are lost)
      bus_wr16(0x810000 | (uint16_t)(0x0122 + y), rom16(0x81C124 + (uint32_t)x));
      bus_wr16(0x810000 | (uint16_t)(0x0124 + y), rom16(0x81C136 + (uint32_t)x));
      bus_wr16(0x810000 | (uint16_t)(0x0126 + y), rom16(0x81C148 + (uint32_t)x));
      bus_wr16(0x810000 | (uint16_t)(0x0128 + y), rom16(0x81C112 + (uint32_t)x));
      if(x == 0x000E) break;
    }
    menu_frame_sprites(dp);
    oam_finish_near(dp);
    wr16(dp + 0x4E, 0x0003);
    wr16((uint16_t)(0x037E + rd16(dp + 0x40)), 0);
    return true;
  }
  const uint16_t me = rd16(dp + 0x94), fresh = rd16((uint16_t)(0x03A9 + me));
  if(fresh & 0x8000) {
    wr16((uint16_t)(0x03A9 + me), (uint16_t)(fresh & 0x7FFF));
    wr16(dp + 0x42, 0);
    wr16(dp + 0x40, me);
    wr16((uint16_t)(0x037E + me), 0x005F);
    wr16(dp + 0x44, 0x0020);
  }
  if(key == 0x001D || key == 0x001E) {
    if(rd16(dp + 0x42) == 0) {  // never run
      sfx_error(dp);
      return false;
    }
    sfx_click_at(dp);
    const uint16_t x = (uint16_t)(rd16(dp + 0x40) - 1);
    wr8((uint16_t)(0x037E + x), 0x5F);
    wr8((uint16_t)(0x037F + x), 0x00);
    wr16(dp + 0x40, x);
    wr16(dp + 0x42, (uint16_t)(rd16(dp + 0x42) - 1));
    wr16(dp + 0x44, 0x0020);
    return false;
  }
  if(rd16(dp + 0x42) == 0x000D) {  // never run
    sfx_error(dp);
    return false;
  }
  wr16(dp + 0x42, (uint16_t)(rd16(dp + 0x42) + 1));
  sfx_click_at(dp);
  uint16_t x = rd16(dp + 0x40);
  wr8((uint16_t)(0x037E + x), rom8(0x81C16C + (uint32_t)key));
  x = (uint16_t)(x + 1);
  wr8((uint16_t)(0x037E + x), 0x5F);
  wr16(dp + 0x40, x);
  wr8((uint16_t)(0x037F + x), 0x00);
  wr16(dp + 0x44, 0x0020);
  return false;
}

// The controls menu ($80:CB4A, the menu's second choice) in parts, the waits between them
// still the original's: its opening, its setup (in two, around a PLA), its frame.

// TG3000_ROUTINE($80:CB4A) menu_controls_open
// The bar's window opening (D+$4E = 1, the callback $C5E0), two graphics to $7F (D+$5E +
// $1000 and + $2000), the rows copied. Returns the second one's length (the original keeps it
// on the stack for the setup). `x`, `y`: rows_7f_copy8's registers after it.
uint16_t menu_controls_open(uint16_t dp, uint16_t* x, uint16_t* y) {
  uint16_t end;
  wr16(dp + 0x4C, 0);
  wr16(dp + 0x4E, 0x0001);
  wr16(dp + 0xEC, 0xC5E0);
  decompress_near(dp, 0x8C, 0x8A95, 0x7F, (uint16_t)(rd16(dp + 0x5E) + 0x1000), &end);
  const uint16_t len = decompress_near(dp, 0x9F, 0x8000, 0x7F, (uint16_t)(rd16(dp + 0x5E) + 0x2000), &end);
  *x = (uint16_t)(rd16(dp + 0x5E) + 0x1000);
  *y = (uint16_t)(rd16(dp + 0x5E) + 0x08C4);
  rows_7f_copy8(x, y);
  return len;
}

// TG3000_ROUTINE($80:CB8D) menu_controls_lines
// Once the window is open: the cursor on line 5 (EXIT), the frame's height and width
// ($81:C193, $81:C19F).
void menu_controls_lines(uint16_t dp) {
  wr16(dp + 0x48, 0x0005);
  wr16(dp + 0x4A, rom16(0x81C193));
  wr16(dp + 0x7A, rom16(0x81C19F));
  wr16(dp + 0x14, 0x007F);
}

// TG3000_ROUTINE($80:CBB0) menu_controls_setup
// The three panels (`len` bytes from D+$5E + $2000, then two of $200), the palette's $20
// bytes from $98:9FCB (MVN into bank $81), the sprites, the colours.
void menu_controls_setup(uint16_t dp, uint16_t len) {
  vram_queue_push_dp(dp, len, (uint16_t)(rd16(dp + 0x5E) + 0x2000), (uint16_t)(rd16(dp + 0x5C) + 0x1200));
  wr16(dp + 0x14, 0x007F);
  vram_queue_push_dp(dp, 0x0200, (uint16_t)(rd16(dp + 0x5E) + 0x08C4), (uint16_t)(rd16(dp + 0x5C) + 0x0462));
  wr16(dp + 0x14, 0x007F);
  vram_queue_push_dp(dp, 0x0200, (uint16_t)(rd16(dp + 0x5E) + 0x11C0), (uint16_t)(rd16(dp + 0x5C) + 0x0060));
  wr16(dp + 0xBC, 0x0013);
  const uint16_t c4 = rd16(dp + 0xC4);
  for(uint16_t i = 0; i < 0x20; i++) wr8((uint16_t)(c4 + 0x0020 + i), rom8(0x989FCB + i));
  menu_controls_sprites(dp);
  oam_finish_near(dp);
  static const uint16_t words[4][2] = {{0x0102, 0x0FFF}, {0x0104, 0x0042}, {0x0106, 0x14BF}, {0x0108, 0x0000}};
  for(int i = 0; i < 4; i++) wr16((uint16_t)(c4 + words[i][0]), words[i][1]);
  wr16((uint16_t)(c4 + 0x0122), rom16(0x81C1B1));
  wr16((uint16_t)(c4 + 0x0124), rom16(0x81C1D5));
  wr16((uint16_t)(c4 + 0x0126), rom16(0x81C1E7));
  wr16((uint16_t)(c4 + 0x0128), rom16(0x81C1C3));
}

// TG3000_ROUTINE($80:CC45) menu_controls_frame
// A frame (after its wait): up/down move the cursor (0-5), a button press goes to the line
// (menu_button_assign); the sprites. True when EXIT was chosen: the controls menu returns
// (menu_button_assign's PLA, RTS).
bool menu_controls_frame(uint16_t dp) {
  uint16_t p = rd16(dp + 0x0E);
  wr16(dp + 0x0E, (uint16_t)(p & ~0x0800));
  if((p & 0x0800) && rd16(dp + 0x48) != 0) {
    wr16(dp + 0x48, (uint16_t)(rd16(dp + 0x48) - 1));
    sfx_click_at(dp);
  }
  p = rd16(dp + 0x0E);
  wr16(dp + 0x0E, (uint16_t)(p & ~0x0400));
  if((p & 0x0400) && rd16(dp + 0x48) != 0x0005) {
    wr16(dp + 0x48, (uint16_t)(rd16(dp + 0x48) + 1));
    sfx_click_at(dp);
  }
  p = rd16(dp + 0x0E);
  wr16(dp + 0x0E, (uint16_t)(p & ~0xC0F0));
  if((p & 0xC0F0) && menu_button_assign(dp, p)) return true;
  menu_controls_sprites(dp);
  oam_finish_near(dp);
  return false;
}

// The name entry ($80:C6D4, the menu's first choice) in parts between its waits, as the
// controls menu: its opening, its lines, its setups, and its frame in two around the key
// handler (name_entry_key waits, and a row around it would hide its samples).

// TG3000_ROUTINE($80:C6D4) name_entry_open
// The window opening, two graphics to $7F, the rows copied; returns the second's length (the
// original keeps it on the stack). `x`, `y`: rows_7f_copy8's registers after it.
uint16_t name_entry_open(uint16_t dp, uint16_t* x, uint16_t* y) {
  uint16_t end;
  wr16(dp + 0x4C, 0);
  wr16(dp + 0x4E, 0x0001);
  wr16(dp + 0xEC, 0xC5E0);
  decompress_near(dp, 0x9E, 0x8D11, 0x7F, (uint16_t)(rd16(dp + 0x5E) + 0x1000), &end);
  const uint16_t len = decompress_near(dp, 0x8C, 0x8000, 0x7F, (uint16_t)(rd16(dp + 0x5E) + 0x2000), &end);
  *x = (uint16_t)(rd16(dp + 0x5E) + 0x1000);
  *y = (uint16_t)(rd16(dp + 0x5E) + 0x08C4);
  rows_7f_copy8(x, y);
  return len;
}

// TG3000_ROUTINE($80:C717) name_entry_lines
void name_entry_lines(uint16_t dp) { wr16(dp + 0x14, 0x007F); }

// TG3000_ROUTINE($80:C72B) name_entry_setup
// Two panels (`len` bytes, $200), the palette's $20 bytes from $96:8000 (MVN into bank $81),
// the cursor on END ($1F) with the frame's place and size ($81:C054, C096, C0D8), the sprites,
// four colour words; D+$40/D+$42 at the name's end (the cursor, the length).
void name_entry_setup(uint16_t dp, uint16_t len) {
  vram_queue_push_dp(dp, len, (uint16_t)(rd16(dp + 0x5E) + 0x2000), (uint16_t)(rd16(dp + 0x5C) + 0x1200));
  wr16(dp + 0x14, 0x007F);
  vram_queue_push_dp(dp, 0x0200, (uint16_t)(rd16(dp + 0x5E) + 0x08C4), (uint16_t)(rd16(dp + 0x5C) + 0x0462));
  wr16(dp + 0xBC, 0x0012);
  const uint16_t c4 = rd16(dp + 0xC4);
  for(uint16_t i = 0; i < 0x20; i++) wr8((uint16_t)(c4 + 0x0020 + i), rom8(0x968000 + i));
  wr16(dp + 0x48, 0x001F);
  wr16(dp + 0x7A, rom16(0x81C054));
  wr16(dp + 0x7C, rom16(0x81C096));
  wr16(dp + 0x4A, rom16(0x81C0D8));
  menu_frame_sprites(dp);
  oam_finish_near(dp);
  wr16((uint16_t)(c4 + 0x0102), 0x0FFF);
  wr16((uint16_t)(c4 + 0x0104), 0x018C);
  wr16((uint16_t)(c4 + 0x0122), 0x0FFF);
  wr16((uint16_t)(c4 + 0x0124), 0x018C);
  uint16_t x = rd16(dp + 0x94), n = 0;
  while(rd8((uint16_t)(0x037E + x)) != 0) {
    x = (uint16_t)(x + 1);
    n = (uint16_t)(n + 1);
  }
  wr16(dp + 0x40, x);
  wr16(dp + 0x42, n);
}

// TG3000_ROUTINE($80:C7AE) name_entry_ready
// Once the text is typed: the bar's step 2, the key repeats cleared, the colour run from
// $0E, four colour words, the cursor's blink.
void name_entry_ready(uint16_t dp) {
  wr16(dp + 0x4E, 0x0002);
  wr16(dp + 0x7E, 0);
  wr16(dp + 0x80, 0);
  wr16(dp + 0x82, 0);
  wr16(dp + 0x84, 0);
  const uint16_t c4 = rd16(dp + 0xC4);
  wr16(dp + 0x3E, 0x000E);
  wr16((uint16_t)(c4 + 0x0122), rom16(0x81C132));
  wr16((uint16_t)(c4 + 0x0124), rom16(0x81C144));
  wr16((uint16_t)(c4 + 0x0126), rom16(0x81C156));
  wr16((uint16_t)(c4 + 0x0128), rom16(0x81C120));
  wr16(dp + 0x44, 0x0020);
}

// A step of `adr` toward `target` by 2 (no clamp).
static void name_entry_step(uint16_t adr, uint16_t target) {
  const uint16_t v = rd16(adr);
  if(v != target) wr16(adr, (uint16_t)((uint16_t)(v - target) & 0x8000 ? v + 2 : v - 2));
}

// TG3000_ROUTINE($80:C7E8) name_entry_frame
// A frame's first part (after its wait): the window's colours by its height; the cursor `_`
// blinking at D+$40 (D+$44 counting); once open, the colour run; the cursor on the 13-wide
// key grid moved by the pad's up/down/left/right with their repeats (D+$7E, $80, $82, $84);
// the frame's place and height stepped toward the key's ($81:C016, C058, C09A).
void name_entry_frame(uint16_t dp) {
  const uint16_t c4 = rd16(dp + 0xC4);
  uint32_t k = (uint32_t)((rd16(dp + 0x4C) >> 1) & 0xFFFE);
  wr16((uint16_t)(c4 + 0x0018), rom16(0x81C0DC + k));
  wr16((uint16_t)(c4 + 0x001A), rom16(0x81C0EE + k));
  wr16((uint16_t)(c4 + 0x001C), rom16(0x81C100 + k));
  wr16((uint16_t)(c4 + 0x001E), rom16(0x81C112 + k));
  wr16(dp + 0x44, (uint16_t)(rd16(dp + 0x44) - 1));
  if(rd16(dp + 0x44) == 0xFFE0) wr16(dp + 0x44, 0x0020);
  wr8((uint16_t)(0x037E + rd16(dp + 0x40)), (rd16(dp + 0x44) & 0x8000) ? 0x00 : 0x5F);
  if(rd16(dp + 0x4C) == 0 && !(rd16(dp + 0x3E) & 0x8000)) {
    k = rd16(dp + 0x3E);
    wr16((uint16_t)(c4 + 0x0122), rom16(0x81C124 + k));
    wr16((uint16_t)(c4 + 0x0124), rom16(0x81C136 + k));
    wr16((uint16_t)(c4 + 0x0126), rom16(0x81C148 + k));
    wr16((uint16_t)(c4 + 0x0128), rom16(0x81C112 + k));
    wr16(dp + 0x3E, (uint16_t)(rd16(dp + 0x3E) - 2));
  }
  const uint16_t pad = rd16(dp + 0x0C);
  // up: a row back (13 keys)
  bool look = true;
  if(rd16(dp + 0x7E) != 0) {
    wr16(dp + 0x7E, (uint16_t)(rd16(dp + 0x7E) - 1));
    look = rd16(dp + 0x7E) == 0;
  }
  if(look && (pad & 0x0800) && rd16(dp + 0x48) >= 0x000D) {
    wr16(dp + 0x48, (uint16_t)(rd16(dp + 0x48) - 0x000D));
    wr16(dp + 0x7E, (uint16_t)(8 - rd16(dp + 0x80)));
    wr16(dp + 0x80, 0);
  }
  // down
  look = true;
  if(rd16(dp + 0x80) != 0) {
    wr16(dp + 0x80, (uint16_t)(rd16(dp + 0x80) - 1));
    look = rd16(dp + 0x80) == 0;
  }
  if(look && (pad & 0x0400) && rd16(dp + 0x48) < 0x0014) {
    wr16(dp + 0x48, (uint16_t)(rd16(dp + 0x48) + 0x000D));
    wr16(dp + 0x80, (uint16_t)(8 - rd16(dp + 0x7E)));
    wr16(dp + 0x7E, 0);
  }
  // left: not past a row's first key; the wide keys ($1E, $20: never run) step two
  look = true;
  if(rd16(dp + 0x82) != 0) {
    wr16(dp + 0x82, (uint16_t)(rd16(dp + 0x82) - 1));
    look = rd16(dp + 0x82) == 0;
  }
  if(look && (pad & 0x0200)) {
    const uint16_t key = rd16(dp + 0x48);
    if(key != 0 && key != 0x000D && key != 0x001A) {
      wr16(dp + 0x48, (uint16_t)(key - ((key == 0x001E || key == 0x0020) ? 2 : 1)));
      wr16(dp + 0x82, (uint16_t)((rd16(dp + 0x48) == 0x001E ? 0x0010 : 0x0008) - rd16(dp + 0x84)));
      wr16(dp + 0x84, 0);
    }
  }
  // right: not past a row's last key; the wide key $1D (never run) steps two
  look = true;
  if(rd16(dp + 0x84) != 0) {
    wr16(dp + 0x84, (uint16_t)(rd16(dp + 0x84) - 1));
    look = rd16(dp + 0x84) == 0;
  }
  if(look && (pad & 0x0100)) {
    const uint16_t key = rd16(dp + 0x48);
    if(key != 0x000C && key != 0x0019 && key != 0x001F && key != 0x0020) {
      wr16(dp + 0x48, (uint16_t)(key + (key == 0x001D ? 2 : 1)));
      wr16(dp + 0x84, (uint16_t)((rd16(dp + 0x48) == 0x001F ? 0x0010 : 0x0008) - rd16(dp + 0x82)));
      wr16(dp + 0x82, 0);
    }
  }
  const uint32_t line = (uint32_t)(rd16(dp + 0x48) << 1);
  name_entry_step(dp + 0x7A, rom16(0x81C016 + line));
  name_entry_step(dp + 0x7C, rom16(0x81C058 + line));
  const uint16_t h = rd16(dp + 0x4A), target = rom16(0x81C09A + line);
  if(h != target) {
    uint16_t v;
    if((uint16_t)(h - target) & 0x8000) {
      v = (uint16_t)(h + 2);
      if(!((uint16_t)(v - target) & 0x8000)) v = target;
    } else {
      v = (uint16_t)(h - 2);
      if((uint16_t)(v - target) & 0x8000) v = target;
    }
    wr16(dp + 0x4A, v);
  }
}

// TG3000_ROUTINE($80:C97C) name_entry_draw
// The frame's end: its sprites, and once open the name (sprite_text_menu at $037E + D+$94).
void name_entry_draw(uint16_t dp) {
  menu_frame_sprites(dp);
  if(rd16(dp + 0x4C) == 0) {
    const uint16_t at = (uint16_t)(0x495C + rd16(dp + 0xE8) - rd16(dp + 0x4C));
    wr16(dp + 0x14, 0x3354);
    sprite_text_menu(dp, (uint16_t)(0x037E + rd16(dp + 0x94)), (uint16_t)(at << 8 | at >> 8));
  }
  oam_finish_near(dp);
}

// The menu's third choice ($80:CEE2, the car's transmission: D+$7C/$7E by the player's
// $03A7) in parts between its waits, as the controls menu.

// TG3000_ROUTINE($80:CEE2) menu_gears_open
// The window opening, three graphics to $7F (D+$5E + $1000, + $4000, + $2000), the rows copied.
// Returns the second and third lengths (the original pushes both). `x`, `y`: rows_7f_copy8's.
void menu_gears_open(uint16_t dp, uint16_t* len4000, uint16_t* len2000, uint16_t* x, uint16_t* y) {
  uint16_t end;
  wr16(dp + 0x4C, 0);
  wr16(dp + 0x4E, 0x0001);
  wr16(dp + 0xEC, 0xC5E0);
  decompress_near(dp, 0x9E, 0x8D6B, 0x7F, (uint16_t)(rd16(dp + 0x5E) + 0x1000), &end);
  *len4000 = decompress_near(dp, 0x87, 0x898E, 0x7F, (uint16_t)(rd16(dp + 0x5E) + 0x4000), &end);
  *len2000 = decompress_near(dp, 0x8C, 0x8B54, 0x7F, (uint16_t)(rd16(dp + 0x5E) + 0x2000), &end);
  *x = (uint16_t)(rd16(dp + 0x5E) + 0x1000);
  *y = (uint16_t)(rd16(dp + 0x5E) + 0x08C4);
  rows_7f_copy8(x, y);
}

// TG3000_ROUTINE($80:CF36) menu_gears_lines
void menu_gears_lines(uint16_t dp) {
  wr16(dp + 0x7A, 0);
  wr16(dp + 0x14, 0x007F);
}

// TG3000_ROUTINE($80:CF4C) menu_gears_panel
// The first panel (`len` bytes from D+$5E + $2000).
void menu_gears_panel(uint16_t dp, uint16_t len) {
  vram_queue_push_dp(dp, len, (uint16_t)(rd16(dp + 0x5E) + 0x2000), (uint16_t)(rd16(dp + 0x5C) + 0x1200));
  wr16(dp + 0x14, 0x007F);
}

// TG3000_ROUTINE($80:CF63) menu_gears_setup
// The second panel (`len` bytes from D+$5E + $4000) and a third of $200, the palette's $20 bytes
// from $9B:8060 twice (MVN into bank $81, at D+$C4 + $20 and + $120), two colour words, the
// panel's targets for the player's choice ($81:C20E, $81:C212), its sprites.
void menu_gears_setup(uint16_t dp, uint16_t len) {
  vram_queue_push_dp(dp, len, (uint16_t)(rd16(dp + 0x5E) + 0x4000), (uint16_t)(rd16(dp + 0x5C) + 0x2D00));
  wr16(dp + 0x14, 0x007F);
  vram_queue_push_dp(dp, 0x0200, (uint16_t)(rd16(dp + 0x5E) + 0x08C4), (uint16_t)(rd16(dp + 0x5C) + 0x0462));
  wr16(dp + 0xBC, 0x0012);
  const uint16_t c4 = rd16(dp + 0xC4);
  for(uint16_t i = 0; i < 0x20; i++) wr8((uint16_t)(c4 + 0x0020 + i), rom8(0x9B8060 + i));
  for(uint16_t i = 0; i < 0x20; i++) wr8((uint16_t)(c4 + 0x0120 + i), rom8(0x9B8060 + i));
  wr16((uint16_t)(c4 + 0x0146), 0x14BF);
  wr16((uint16_t)(c4 + 0x0148), 0x0000);
  const uint32_t k = (uint32_t)((rd16((uint16_t)(0x03A7 + rd16(dp + 0x94))) & 0x00FF) << 1);
  wr16(dp + 0x7C, rom16(0x81C20E + k));
  wr16(dp + 0x7E, rom16(0x81C212 + k));
  menu_panel_sprites(dp);
  oam_finish_near(dp);
}

// TG3000_ROUTINE($80:CFDF) menu_gears_frame
// A frame (after its wait): the panel; down/up pick the choice ($03A7 + D+$94 = 1, 0); B/Y/A/X
// with the window open leave (D+$4E = 5): true then, the screen returns.
bool menu_gears_frame(uint16_t dp) {
  menu_panel_sprites(dp);
  oam_finish_near(dp);
  const uint16_t me = rd16(dp + 0x94);
  uint16_t p = rd16(dp + 0x0E);
  wr16(dp + 0x0E, (uint16_t)(p & ~0x0400));
  if(p & 0x0400) {
    wr8((uint16_t)(0x03A7 + me), 0x01);
    sfx_click_at(dp);
  }
  p = rd16(dp + 0x0E);
  wr16(dp + 0x0E, (uint16_t)(p & ~0x0800));
  if(p & 0x0800) {
    wr8((uint16_t)(0x03A7 + me), 0x00);
    sfx_click_at(dp);
  }
  p = rd16(dp + 0x0E);
  wr16(dp + 0x0E, (uint16_t)(p & ~0xC0C0));
  if((p & 0xC0C0) && rd16(dp + 0x4C) == 0) {
    wr16(dp + 0x4E, 0x0005);
    sfx_confirm_at(dp);
    return true;
  }
  return false;
}

// The menu's choice ($80:C4F9): D+$48's screen through $80:C5D5 (name entry, controls, the
// third choice, the race), then (for the first three, which return) the menu again. In parts
// between its waits and its PLAs.

// TG3000_ROUTINE($80:C4F9) menu_choice_begin
// Returns the table offset of the choice (D+$48 * 2); the original pushes D+$48 and D+$4A.
uint16_t menu_choice_begin(uint16_t dp) { return (uint16_t)(rd16(dp + 0x48) << 1); }

// TG3000_ROUTINE($80:C506) menu_choice_back
// Back from a choice: the menu's graphics (`$98:8000` to D+$5E + $2800, `$87:8404` to + $1000),
// the rows copied, eight rows of 12 words cleared in the map at $7F:08D4 + D+$5E. Returns the
// first length (the original pushes it). `x`, `y`: rows_7f_copy8's.
uint16_t menu_choice_back(uint16_t dp, uint16_t* x, uint16_t* y) {
  uint16_t end;
  const uint16_t len = decompress_near(dp, 0x98, 0x8000, 0x7F, (uint16_t)(rd16(dp + 0x5E) + 0x2800), &end);
  decompress_near(dp, 0x87, 0x8404, 0x7F, (uint16_t)(rd16(dp + 0x5E) + 0x1000), &end);
  *x = (uint16_t)(rd16(dp + 0x5E) + 0x1000);
  *y = (uint16_t)(rd16(dp + 0x5E) + 0x08C4);
  rows_7f_copy8(x, y);
  for(uint16_t i = 0, at = rd16(dp + 0x5E); i < 12; i++, at = (uint16_t)(at + 2))
    for(uint16_t r = 0; r < 8; r++) wr16(0x7F08D4 + (uint32_t)(uint16_t)(at + 0x40 * r), 0);
  return len;
}

// TG3000_ROUTINE($80:C56A) menu_choice_lines
void menu_choice_lines(uint16_t dp) { wr16(dp + 0x14, 0x007F); }

// TG3000_ROUTINE($80:C57E) menu_choice_panels
// Two of the menu's panels (`len` bytes from D+$5E + $2800, then $200); its third is the
// vram_queue_push_dp call that follows (with D+$14 = $7F).
void menu_choice_panels(uint16_t dp, uint16_t len) {
  vram_queue_push_dp(dp, len, (uint16_t)(rd16(dp + 0x5E) + 0x2800), (uint16_t)(rd16(dp + 0x5C) + 0x1200));
  wr16(dp + 0x14, 0x007F);
  vram_queue_push_dp(dp, 0x0200, (uint16_t)(rd16(dp + 0x5E) + 0x08C4), (uint16_t)(rd16(dp + 0x5C) + 0x0462));
  wr16(dp + 0x14, 0x007F);
}

// TG3000_ROUTINE($80:C5B9) menu_choice_redraw
// After D+$4A and D+$48 are pulled back: the bar's block, the bar, the sprites.
void menu_choice_redraw(uint16_t dp) {
  wr16(dp + 0xBC, 0x0013);
  block_c4_build(dp);
  menu_bar_draw(dp);
  oam_finish_near(dp);
}

// TG3000_ROUTINE($80:C5CD) menu_choice_done
void menu_choice_done(uint16_t dp) {
  wr16(dp + 0x1E, 0);
  wr16(dp + 0x4E, 0x0002);
}

// The race choice ($80:D168): the menu task leaves (its four PLAs drop two returns), the
// menu bar closes, and the pre-race screen loads. In parts between its waits, its hardware
// polls ($4212, the HDMA line counter $431A, written too) and its PLA.

// TG3000_ROUTINE($80:D16C) race_start_close
// The bar's window closing (either player's D: the $80:BE32 screen jumps here too).
void race_start_close(uint16_t dp) {
  wr16((uint16_t)(dp + 0x4C), 0);
  wr16((uint16_t)(dp + 0x4E), 0x0001);
  wr16((uint16_t)(dp + 0xEC), 0xC5E0);
}

// TG3000_ROUTINE($80:D17F) race_start_bar
// After the bar is closed: $036A's low byte cleared, the window's HDMA lines ($81:C1E9, 30
// bytes) to $1B00, BG2's vertical scroll $FFDB.
void race_start_bar(void) {
  wr16(0x036A, (uint16_t)(rd16(0x036A) & 0xFF00));
  for(uint16_t i = 0; i < 30; i++) wr8((uint16_t)(0x1B00 + i), rom8(0x81C1E9 + i));
  video_set_bg2_vofs(0xFFDB);
}

// TG3000_ROUTINE($80:D1B4) race_start_load
// The race's NMI and IRQ targets back ($8934, $89B2; interrupts masked: SEI, a comment), the
// scroll step D+$14 (8, or $3A for $0176 bit 6), the pre-race NMI target ($E175), three
// graphics to $7F ($0000, $1000, $2700), the map at $7F:2000 filled with $0048, eight
// columns at $7F:C410... cleared, the scenery, the star layers, the sprites cleared. Returns
// the second graphic's length (the original pushes it).
uint16_t race_start_load(uint16_t dp) {
  uint16_t end;
  wr16(0x0008, 0x8934);
  wr16(0x0005, 0x89B2);
  wr16(dp + 0x14, (rd16(0x0176) & 0x0040) ? 0x003A : 0x0008);
  wr16(dp + 0x16, 0);
  wr16(0x0008, 0xE175);
  decompress_near(dp, 0x9C, 0x8FC3, 0x7F, 0x0000, &end);
  const uint16_t len = decompress_near(dp, 0x87, 0x8190, 0x7F, 0x1000, &end);
  decompress_near(dp, 0x92, 0x80B2, 0x7F, 0x2700, &end);
  for(uint32_t x = 0x0700; x != 0; x -= 2) wr16(0x7F1FFE + x, 0x0048);
  static const uint32_t cols[8] = {0x7FC40E, 0x7FC68E, 0x7FC90E, 0x7FCB8E, 0x7FCE0E, 0x7FD08E, 0x7FD30E, 0x7FD58E};
  for(uint32_t x = 0x0280; x != 0; x -= 2)
    for(int c = 0; c < 8; c++) wr16(cols[c] + x, 0);
  scenery_build(dp);
  star_layers_init();
  oam_clear();
  return len;
}

// TG3000_ROUTINE($80:D269) race_start_setup
// The pre-race screen: the sprite records at $0500, five HDMA channels (2, 3 from $7F:0000 and
// $7F:0100; 6, 5 from the lists at $0D28 and $0D00; 4 from $95:0D14), the windows (edges $FF,
// $00; logic $AA, $0A), two colours, the palettes ($89:8452...; MVN into bank $81), seven
// graphics queued for VRAM.
void race_start_setup(void) {
  wr16(0x0504, 0);
  wr16(0x0502, 0x2D6B);
  wr16(0x0500, 0x1BE6);
  wr16(0x7F0000, 0);
  dma_hdma_setup(2, 0x01, 0x26, 0x7F0000);
  dma_hdma_setup(3, 0x01, 0x28, 0x7F0100);
  dma_hdma_setup(6, 0x01, 0x2E, 0x810D28);
  dma_hdma_setup(5, 0x01, 0x05, 0x810D00);
  wr16(0x0D00, 0);
  wr16(0x0D14, 0);
  dma_hdma_setup(4, 0x02, 0x0F, 0x950D14);
  video_hdma_enable(0x7E);
  video_set_window_position(0, 0xFF);
  video_set_window_position(1, 0x00);
  video_set_window_logic_bg(0xAA);
  video_set_window_logic_obj(0x0A);
  wr16(0x0622, 0x17FF);
  wr16(0x0624, 0x00C6);
  for(uint16_t i = 0; i < 0x60; i++) wr8((uint16_t)(0x0520 + i), rom8(0x898452 + i));
  for(uint16_t i = 0; i < 0x20; i++) wr8((uint16_t)(0x0600 + i), rom8(0x8984B2 + i));
  for(uint16_t i = 0; i < 0x20; i++) wr8((uint16_t)(0x0640 + i), rom8(0x8984D2 + i));
  wr16(0x0026, (uint16_t)(rd16(0x0026) | 0x0001));
  static const uint16_t q[7][3] = {  // size, VRAM word, $7F source
    {0x0700, 0x5000, 0xAE50}, {0x0700, 0x5400, 0xCB10}, {0x0700, 0x0000, 0xB550}, {0x0700, 0x5800, 0xBD10},
    {0x0700, 0x5C00, 0xC410}, {0x0600, 0x3010, 0xD210}, {0x0700, 0x0400, 0x2000},
  };
  for(int i = 0; i < 7; i++) {
    wr16(DP + 0x14, 0x007F);
    vram_queue_push(q[i][0], q[i][1], q[i][2], 0x007F);
  }
  wr16(DP + 0x14, 0x007F);
}

// TG3000_ROUTINE($80:D3BA) race_start_setup_end
// Four more graphics queued (the first `len` bytes, from the load), the steering state, the
// meter, the HUD's sprites, the race's music choice ($0368: by $84:A240 + the track; first
// velocity_toward_target with the old one's $81:CB14 word).
void race_start_setup_end(uint16_t len) {
  static const uint16_t q[4][3] = {{0, 0x6000, 0x1000}, {0x24E0, 0x1400, 0x2700}, {0x1A40, 0x7000, 0x4BE0}, {0x0020, 0x3000, 0x6620}};
  for(int i = 0; i < 4; i++) {
    if(i > 0) wr16(DP + 0x14, 0x007F);
    vram_queue_push(i == 0 ? len : q[i][0], q[i][1], q[i][2], 0x007F);
  }
  wr16(DP + 0x7A, 0x0072);
  steer_state_init();
  draw_meter(DP);
  race_hud_sprites(DP);
  oam_finish_0b00_near(DP);
  wr16(0x0026, (uint16_t)(rd16(0x0026) | 0x0002));
  velocity_toward_target(rom16(0x81CB14 + (uint32_t)(uint16_t)(rd16(0x0368) << 1)));
  wr16(0x0368, rom8(0x84A240 + (uint32_t)rd16(0x0444)));
}

// $80:DAAE (never run): the star layers' positions moved by their speeds, wrapping at $8800
// (star_layers_move's sibling, called when the screen scrolls back).
static void star_layers_add(void) {
  for(uint16_t x = 0; x != 0x0200; x = (uint16_t)(x + 8)) {
    uint16_t v = (uint16_t)(rd16((uint16_t)(0x0F06 + x)) + rd16((uint16_t)(0x0F00 + x)));
    if(v >= 0x8800) v = (uint16_t)(v - 0x8800);
    wr16((uint16_t)(0x0F06 + x), v);
  }
}

// A frame of the pre-race screen, and its end when the fade is done.
bool race_start_frame(uint16_t dp) {
  race_start_frame_draw(dp);
  if(rd16(0x019A) & 0x0F00) return false;
  race_start_end(dp);
  return true;
}

// TG3000_ROUTINE($80:D475) race_start_frame_draw
//
// A frame of the pre-race screen (after its wait; interrupts on: CLI, a comment): the meter;
// the animated tiles' high bytes to VRAM $3010 (a list at $0700 + 10n: step, phase; each
// phase's $80 bytes from $7E:8000 + n * $800); the big animation's frame to VRAM $2DC0
// ($480 bytes at $7F:6640 + its frame * $480, by the PPU multiplier); the camera D+$2A eased
// toward the track's place (its record by $81:C7B8 and the track), the stars moved when the
// view rises; the text colour D+$1E between the course's markers (by the CPU divider and the
// PPU multiplier); a button starts the fade out; the course's slide (D+$34/D+$36); the HUD's
// sprites; D+$30 counting the colour cycle ($81:CAFA).
void race_start_frame_draw(uint16_t dp) {
  draw_meter(dp);
  wr16(dp + 0x20, rd16(dp + 0x22));
  wr16(dp + 0x2E, rd16(dp + 0x2A));
  wr16(dp + 0x14, 0x8000);
  video_set_vram_address(0x3010);
  for(uint16_t x = 0x000A; rd16((uint16_t)(0x0700 + x)) != 0; x = (uint16_t)(x + 0x000A)) {
    const uint16_t phase = (uint16_t)(rd16((uint16_t)(0x0700 + x)) + rd16((uint16_t)(0x0702 + x)));
    wr16((uint16_t)(0x0702 + x), phase);
    dma_stream_setup(0, 0x02, 0x19, 0x7E0000 | (uint16_t)(((phase & 0x0F00) >> 1) + rd16(dp + 0x14)));
    dma_stream_size(0, 0x0080);
    dma_stream_kick(0x01);
    wr16(dp + 0x14, (uint16_t)(rd16(dp + 0x14) + 0x0800));
  }
  if(rd16(0x0700) != 0) {
    wr16(0x0702, (uint16_t)(rd16(0x0700) + rd16(0x0702)));
    const uint8_t frame = (uint8_t)(rd8(0x0703) & 0x0F);
    video_set_m7a(0x0480);
    video_set_m7b((int16_t)(frame << 8 | 0x04));
    // (port-req-R: a plain VRAM upload, word steps; the shop_infrared movie's track $2A has these
    // animated tiles, and the raw DMA the C wrote here was not one)
    video_upload_vram(0x2DC0, 0x7F0000 | (uint16_t)(0x0480 * frame + 0x6640), 0x0480);
  }
  const uint16_t rec = rom8(0x81C7B8 + (uint32_t)rd16(0x0444));
  wr16(dp + 0x2C, rec);
  wr16(dp + 0x32, rom16(0x81C7E8 + (uint32_t)rd16((uint16_t)(0x0806 + rec))));
  uint16_t d = (uint16_t)(rd16((uint16_t)(0x0804 + rec)) - rd16(dp + 0x2A));
  if(!((uint16_t)(d - 0x0008) & 0x8000)) d = 0x0008;
  else if((uint16_t)(d - 0xFFF8) & 0x8000) d = 0xFFF8;  // (never run)
  const bool odd = d & 1;
  d = (uint16_t)((d >> 1) | (d & 0x8000));  // (CMP #$8000 / ROR: halved, rounded up when positive)
  if(!(d & 0x8000)) d = (uint16_t)(d + odd);
  wr16(dp + 0x2A, (uint16_t)(d + rd16(dp + 0x2A)));
  const uint16_t rise = (uint16_t)(rd16(dp + 0x2A) - rd16(dp + 0x20) - 0x0080);
  if(!(rise & 0x8000)) {
    if(!((uint16_t)(rise - 0x0003) & 0x8000) && rd16(dp + 0x22) != 0x00FF) {
      wr16(dp + 0x22, (uint16_t)(rd16(dp + 0x22) + 3));
      star_layers_move();
    }
  } else if((uint16_t)(rise - 0xFFFD) & 0x8000 && rd16(dp + 0x22) != 0) {  // never run
    wr16(dp + 0x22, (uint16_t)(rd16(dp + 0x22) - 3));
    star_layers_add();
  }
  for(uint16_t x = 0;; x = (uint16_t)(x + 4)) {
    const uint16_t at = rd16(dp + 0x2E), mark = rd16((uint16_t)(0x0884 + x));
    if(at == mark) {
      wr16(dp + 0x1E, rom16(0x81CAEE + (uint32_t)rd16((uint16_t)(0x0882 + x))));
      break;
    }
    if(at < mark) {  // between two markers: the colour interpolated
      const uint16_t prev = rd16((uint16_t)(0x0880 + x));
      const uint16_t num = (uint16_t)(at - prev), dividend = (uint16_t)(num << 8 | num >> 8);
      const uint8_t divisor = (uint8_t)(mark - prev);
      const uint16_t q = divisor ? (uint16_t)(dividend / divisor) : 0xFFFF;
      const uint16_t y1 = rd16((uint16_t)(0x0882 + x)), y0 = rd16((uint16_t)(0x087E + x));
      const uint8_t b = (uint8_t)(rom8(0x81CAEE + (uint32_t)y1) - rom8(0x81CAEE + (uint32_t)y0));
      video_set_m7a((int16_t)q);
      video_set_m7b((int16_t)(b << 8 | q >> 8));
      const uint32_t p = (uint32_t)((int32_t)(int16_t)q * (int8_t)b);
      wr16(dp + 0x1E, (uint16_t)(rom16(0x81CAEE + (uint32_t)y0) + (uint16_t)(p >> 8)));
      break;
    }
    if((uint16_t)(x + 4) == rd16(0x0880)) break;  // (never run: past the last marker)
  }
  bool press = (rd16(0x0012) & 0xC0C0) != 0;
  wr16(0x0012, (uint16_t)(rd16(0x0012) & ~0xC0C0));
  if(!press) {
    press = (rd16(0x000E) & 0xC0C0) != 0;
    wr16(0x000E, (uint16_t)(rd16(0x000E) & ~0xC0C0));
  }
  if(press) {
    wr16(0x0198, 0);
    wr16(0x0196, 0xFF80);
    sfx_confirm_at(dp);
  }
  if(rd16(dp + 0x30) < 0x000D && rd16(dp + 0x26) != 0) {
    wr16(dp + 0x34, (uint16_t)(rd16(dp + 0x34) + rd16(dp + 0x38)));
    wr16(dp + 0x36, (uint16_t)(rd16(dp + 0x36) + rd16(dp + 0x3A)));
    wr16(dp + 0x26, (uint16_t)(rd16(dp + 0x26) - 1));
  }
  race_hud_sprites(dp);
  oam_finish_0b00_near(dp);
  wr16(0x0026, (uint16_t)(rd16(0x0026) | 0x0002));
  wr16(dp + 0x30, (uint16_t)(rd16(dp + 0x30) - 1));
  if(rd16(dp + 0x30) & 0x8000) {
    wr16(dp + 0x30, 0x000C);
    wr16(dp + 0x24, (uint16_t)(rd8(dp + 0x37) << 8 | rd8(dp + 0x35)));
  }
  const uint16_t k = rd16(dp + 0x30) < 0x000C ? rd16(dp + 0x30) : 0;
  wr16(dp + 0x7C, rom16(0x81CAFA + (uint32_t)(uint16_t)(k << 1)));
}

// TG3000_ROUTINE($80:D668) race_start_end
// The pre-race screen's end (its fade done): the race's NMI and IRQ targets back (SEI: a
// comment), HDMA off, the track's bit in $036A and its number in $036B.
void race_start_end(uint16_t dp) {
  wr16(0x019A, 0);
  wr16(0x0005, 0x89B2);
  video_hdma_enable(0x00);  // (a 16-bit store at $420B)
  wr16(0x0008, 0x8934);
  wr16(0x0196, 0);
  const uint16_t bits = rd16((uint16_t)(0x0808 + rd16(dp + 0x2C)));
  wr16(0x036A, (uint16_t)(bits | rd16(0x036A)));
  uint16_t a = 1, n = 0;
  while(!(bits & a)) {
    a = (uint16_t)(a << 1);
    n++;
  }
  wr8(0x036B, (uint8_t)n);
}

// The championship menu screen ($80:BE32, and $80:BEC6 without the clears), its setup in parts
// between its waits and its queued uploads (queue_unpacked_upload waits, a row of its own).

// TG3000_ROUTINE($80:BE32) champ_begin
// (also $80:BEC6) The fade level cleared, the screen's image.
void champ_begin(void) {
  wr16(0x019A, 0);
  video_load_screen(0x84A26F);
}

// TG3000_ROUTINE($80:BED8) champ_setup
// After a frame: the window's HDMA list ($81:BF2A, 22 bytes) at $1B00, HDMA channel 1 on it
// (mode 2 to $2110), the two tasks' $F2 offsets.
void champ_setup(void) {
  for(uint16_t i = 0; i < 22; i++) wr8((uint16_t)(0x1B00 + i), rom8(0x81BF2A + i));
  dma_hdma_setup(1, 0x02, 0x10, 0x811B00);
  dma_hdma_set_indirect_bank(1, 0x81);
  video_hdma_enable(0x02);
  wr16(0x01F2, 0);
  wr16(0x02F2, 0x000C);
}

// TG3000_ROUTINE($80:BE44) champ_setup_fresh
// As champ_setup, and both tasks' records cleared ($013E-$014F, $0112-$013B and theirs at
// $02xx).
void champ_setup_fresh(void) {
  champ_setup();
  static const uint16_t cleared[] = {0x013E, 0x0140, 0x0142, 0x0144, 0x0146, 0x023E, 0x0240, 0x0242, 0x0244,
                                     0x0246, 0x0148, 0x014A, 0x014C, 0x014E, 0x0248, 0x024A, 0x024C, 0x024E};
  for(unsigned i = 0; i < sizeof cleared / sizeof cleared[0]; i++) wr16(cleared[i], 0);
  for(uint16_t x = 0x002A; x != 0; x = (uint16_t)(x - 2)) {
    wr16((uint16_t)(0x0112 + x), 0);
    wr16((uint16_t)(0x0212 + x), 0);
  }
}

// The championship screen whole (port request D), composed of its rows; the glue between them
// is the original's ($80:BE32-$80:D668).

// Wait until the task's VRAM queue is drained ($80:C13E, $80:C227: D+$8E reaches D+$8C).
static void champ_queue_wait(uint16_t dp) {
  const uint16_t head = rd16((uint16_t)(dp + 0x8C));
  while(rd16((uint16_t)(dp + 0x8E)) != head) platform_wait_vblank();
}

// Wait until the task's upload slot is free ($80:BF7E, $80:BFE9, $80:BFFF).
static void champ_slot_wait(uint16_t dp) {
  while(rd16((uint16_t)(dp + 0x64)) != 0) platform_wait_vblank();
}

// $80:C053-$80:C2B9: the opening (the slide, the panels cleared, the static until D+$16 counts
// down to 0, the menu ready).
static void champ_opening(uint16_t dp) {
  uint16_t x = 0;
  do {
    wait_frames(1);
    x = champ_slide_step(dp, x);
  } while(x != 0x0010);
  champ_clear_panels(dp);
  champ_queue_wait(dp);
  for(;;) {
    champ_noise(dp);
    champ_queue_wait(dp);
    champ_noise_panels(dp);
    wr16((uint16_t)(dp + 0x16), (uint16_t)(rd16((uint16_t)(dp + 0x16)) - 1));
    if(rd16((uint16_t)(dp + 0x16)) == 0) break;
  }
  champ_menu_ready(dp);
  wait_frames(1);
  wr16((uint16_t)(dp + 0x1E), 0);
  wr16((uint16_t)(dp + 0x4C), 0);
}

// Wait until the menu bar's step D+$4E is over ($80:C566, $80:C713, $80:CB89, $80:CF32).
static void champ_bar_wait(uint16_t dp) {
  while(rd16((uint16_t)(dp + 0x4E)) != 0) platform_wait_vblank();
}

// $80:C6D4: the name entry, until its key leaves.
static void champ_name_entry(uint16_t dp) {
  uint16_t x, y;
  const uint16_t len = name_entry_open(dp, &x, &y);
  champ_bar_wait(dp);
  name_entry_lines(dp);
  name_entry_setup(dp, len);
  champ_queue_wait(dp);
  name_entry_ready(dp);
  for(;;) {  // $80:C7E2
    wait_frames(1);
    name_entry_frame(dp);
    const uint16_t press = rd16((uint16_t)(dp + 0x0E));
    wr16((uint16_t)(dp + 0x0E), (uint16_t)(press & ~0xC0C0));
    if((press & 0xC0C0) && name_entry_key(dp)) return;
    name_entry_draw(dp);
  }
}

// $80:CB4A: the controls menu, until EXIT.
static void champ_controls(uint16_t dp) {
  uint16_t x, y;
  const uint16_t len = menu_controls_open(dp, &x, &y);
  champ_bar_wait(dp);
  menu_controls_lines(dp);
  menu_controls_setup(dp, len);
  champ_queue_wait(dp);
  wr16((uint16_t)(dp + 0x4E), 0x0002);
  do {  // $80:CC3F
    wait_frames(1);
  } while(!menu_controls_frame(dp));
}

// $80:CEE2: the gears, until a press leaves (its two lengths pushed: the panel pulls the
// second, the setup the first).
static void champ_gears(uint16_t dp) {
  uint16_t len4000, len2000, x, y;
  menu_gears_open(dp, &len4000, &len2000, &x, &y);
  champ_bar_wait(dp);
  menu_gears_lines(dp);
  menu_gears_panel(dp, len2000);
  menu_gears_setup(dp, len4000);
  champ_queue_wait(dp);
  wr16((uint16_t)(dp + 0x4E), 0x0002);
  do {  // $80:CFD9
    wait_frames(1);
  } while(!menu_gears_frame(dp));
}

// $80:C506-$80:C5D4: back from a choice: the menu reloaded, its three panels, D+$4A and D+$48
// as the dispatch pushed them, the redraw, the queue drained, the bar's step 2.
static void champ_menu_back(uint16_t dp, uint16_t at48, uint16_t at4a) {
  uint16_t x, y;
  const uint16_t len = menu_choice_back(dp, &x, &y);
  champ_bar_wait(dp);
  menu_choice_lines(dp);
  menu_choice_panels(dp, len);
  vram_queue_push_dp(dp, 0x0200, (uint16_t)(rd16((uint16_t)(dp + 0x5E)) + rom16(0x81BE08)), (uint16_t)(rd16((uint16_t)(dp + 0x5C)) + 0x0060));
  wr16((uint16_t)(dp + 0x4A), at4a);
  wr16((uint16_t)(dp + 0x48), at48);
  menu_choice_redraw(dp);
  champ_queue_wait(dp);
  menu_choice_done(dp);
}

// $80:C2BB-$80:C318: the menu's loop, until the race is chosen. The original loops without a
// wait: its task is switched out by the interrupts, so the number of passes a frame is what the
// CPU time left allows. A pass moves the cursor's colour and slide (D+$1E += $20), so the pace
// shows. Port request Y: the C makes the original's measured pace per task, a fixed fraction of
// passes a frame (an accumulator), measured on the bench with --pc-count 80:C2BB:
//   task 1 (D = $0100, also the one-player menu): 162/53 = 3.057 a frame (race1, shop_infrared,
//     two_players: running error at most 3 passes);
//   task 2 (D = $0200): 104/31 = 3.355 (two_players: running error at most 2 passes).
// Not frame-exact: the original's count jitters with the interrupts (tools/menu_passes_check.py).
#define CHAMP_PASSES_TASK1_P 162
#define CHAMP_PASSES_TASK1_Q 53
#define CHAMP_PASSES_TASK2_P 104
#define CHAMP_PASSES_TASK2_Q 31
static uint16_t champ_passes_acc[2];
static uint16_t champ_passes_next(uint16_t dp) {  // the passes this frame
  const int t = dp == 0x0100 ? 0 : 1;
  const uint16_t p = t ? CHAMP_PASSES_TASK2_P : CHAMP_PASSES_TASK1_P, q = t ? CHAMP_PASSES_TASK2_Q : CHAMP_PASSES_TASK1_Q;
  const uint16_t sum = (uint16_t)(champ_passes_acc[t] + p);
  champ_passes_acc[t] = (uint16_t)(sum % q);
  return (uint16_t)(sum / q);
}
static void champ_menu(uint16_t dp) {
  champ_passes_acc[dp == 0x0100 ? 0 : 1] = 0;
  uint16_t left = champ_passes_next(dp);
  for(;;) {
    champ_menu_draw(dp);
    champ_menu_pads(dp);
    const uint16_t press = rd16((uint16_t)(dp + 0x0E));
    wr16((uint16_t)(dp + 0x0E), (uint16_t)(press & ~0xC0C0));
    if((press & 0xC0C0) && rd16((uint16_t)(dp + 0x4C)) == 0) {
      sfx_confirm_at(dp);
      const uint16_t at48 = rd16((uint16_t)(dp + 0x48)), at4a = rd16((uint16_t)(dp + 0x4A));  // its two PHAs
      switch(menu_choice_begin(dp)) {  // through $80:C5D5
      case 0: champ_name_entry(dp); break;
      case 2: champ_controls(dp); break;
      case 4: champ_gears(dp); break;
      case 6: return;  // the race ($80:D168: the pushes dropped)
      default: tg3000_unported("$80:C5D5: a championship menu choice past its table"); break;
      }
      champ_menu_back(dp, at48, at4a);
      continue;  // (its RTS: the loop's BRA)
    }
    if(--left == 0) {  // (port request Y: the frame's passes made)
      platform_wait_vblank();
      left = champ_passes_next(dp);
    }
  }
}

// $80:D17F-$80:D668: the race's start screen, task 1 alone (its NMI is its own from the load on).
static void race_start_screen(void) {
  race_start_bar();
  // ($80:D1A1-$80:D1B3: past hblank, the HDMA's line counter for channel 1 awaited at $10 and set
  // to $14, a raster detail with no state in WRAM: a port has no HDMA to adjust)
  const uint16_t len = race_start_load(DP);
  while(rd16(DP + 0x16) == 0) platform_wait_vblank();
  wait_frames(1);
  while(rd16(DP + 0x2A) != rd16(DP + 0x28)) platform_wait_vblank();
  wr16(0x0008, 0xD784);
  wait_frames(1);
  wr16(0x0008, 0x8934);
  wait_frames(1);
  race_start_setup();
  race_start_setup_end(len);
  const uint16_t queued = rd16(0x0028);
  while(rd16(0x002A) != queued) platform_wait_vblank();
  video_set_main_screen(0x17);
  video_set_sub_screen(0x10);
  video_set_main_window_mask(0x17);
  video_set_sub_window_mask(0x00);
  wr16(DP + 0x7C, 0x5FA6);
  wr16(0x0008, 0xE28C);
  wr16(DP + 0x16, 0);
  if(rd16(0x0176) & 0x0040) {
    video_set_bg3_vofs(0xFFFF);
    video_set_bg1_vofs(0xFFFF);
    video_set_bg2_vofs(0xFFFF);
    wr16(0x0198, 0x0F00);
    wr16(0x0196, 0x0100);
    wr16(0x019A, 0x0100);
  }
  do {
    wait_frames(1);
  } while(!race_start_frame(DP));
}

// $80:BF0F on: a player's half. Returns in task 2 once both are released at $80:D17C; task 1
// then runs the race's start alone.
static void champ_task(uint16_t dp) {
  uint16_t end;
  champ_records(dp);
  const uint16_t at = rd16((uint16_t)(dp + 0x5C));
  queue_unpacked_upload(dp, 0x87, 0x8190, (uint16_t)(at + 0x3000), &end);
  queue_unpacked_upload(dp, 0x90, 0xC320, (uint16_t)(at + 0x3500), &end);
  queue_unpacked_upload(dp, 0x87, 0x86BE, (uint16_t)(at + 0x3540), &end);
  queue_unpacked_upload(dp, 0x8F, 0x83CC, (uint16_t)(at + 0x1000), &end);
  queue_unpacked_upload(dp, 0x98, 0x8000, (uint16_t)(at + 0x1200), &end);
  champ_slot_wait(dp);
  champ_load(dp);
  champ_slot_wait(dp);
  champ_queue_map(dp);
  champ_slot_wait(dp);
  champ_panel(dp);
  if(!(rd16((uint16_t)(dp + 0x76)) & 0x0040)) {
    champ_fade_in(dp);
    wait_frames(0x0010);
    if(!(rd16((uint16_t)(dp + 0x76)) & 0x0020)) {
      champ_opening(dp);
      champ_menu(dp);
    }
    race_start_close(dp);
    while(rd16((uint16_t)(dp + 0x4E)) != 0) platform_wait_vblank();
  }
  wait_flag_76(dp);
  if(dp != DP) return;
  platform_task_join();
  race_start_screen();
}

// ($80:BEBE: after a fresh setup, both tasks mark their start fresh)
static void champ_task_fresh(uint16_t dp) {
  wr16((uint16_t)(dp + 0x76), (uint16_t)(rd16((uint16_t)(dp + 0x76)) | 0x0040));
  champ_task(dp);
}

void champ_screen(bool first) {
  champ_begin();
  wait_frames(1);
  if(first) {  // $80:BEC6
    champ_setup();
    split_screen_setup(0xBF0E, 0x81);
    platform_task_split(champ_task);
    champ_task(DP);
  } else {  // $80:BE32
    champ_setup_fresh();
    split_screen_setup(0xBEBD, 0x81);
    platform_task_split(champ_task_fresh);
    champ_task_fresh(DP);
  }
}

// TG3000_ROUTINE($80:BF0F) champ_records
// After split_screen_setup: the car's record by D+$92 ($81:8B2C). These parts run in both
// players' tasks (`dp`: the task's D).
void champ_records(uint16_t dp) {
  const uint32_t rec = 0x818B2C + (uint32_t)rd16((uint16_t)(dp + 0x92));
  wr16((uint16_t)(dp + 0xB8), rom16(rec));
  wr16((uint16_t)(dp + 0xB4), rom16(rec + 3));
  wr16((uint16_t)(dp + 0xB6), rom16(rec + 5));
  wr16((uint16_t)(dp + 0x5C), rom16(rec + 7));
  wr8((uint16_t)(dp + 0xAD), rom8(rec + 2));
}

// TG3000_ROUTINE($80:BF82) champ_load
// After the queued uploads: two graphics to $7F (D+$5E + $800, + $1000), the rows copied, the
// bar's block, the queue set for $800 bytes from $7F:(D+$5E + $800) to D+$5C + $400, and $800
// bytes at $7F:(D+$5E) cleared (a word, then an overlapping MVN).
void champ_load(uint16_t dp) {
  uint16_t end;
  decompress_near(dp, 0x92, 0x8000, 0x7F, (uint16_t)(rd16((uint16_t)(dp + 0x5E)) + 0x0800), &end);
  decompress_near(dp, 0x87, 0x8404, 0x7F, (uint16_t)(rd16((uint16_t)(dp + 0x5E)) + 0x1000), &end);
  uint16_t x = (uint16_t)(rd16((uint16_t)(dp + 0x5E)) + 0x1000), y = (uint16_t)(rd16((uint16_t)(dp + 0x5E)) + 0x08C4);
  rows_7f_copy8(&x, &y);
  block_c4_build(dp);
  wr16((uint16_t)(dp + 0x6A), (uint16_t)(rd16((uint16_t)(dp + 0x5C)) + 0x0400));
  wr16((uint16_t)(dp + 0x66), (uint16_t)(rd16((uint16_t)(dp + 0x5E)) + 0x0800));
  wr16((uint16_t)(dp + 0x68), 0x007F);
  wr16((uint16_t)(dp + 0x64), 0x0800);
  const uint16_t at = rd16((uint16_t)(dp + 0x5E));
  wr16(0x7F0000 + (uint32_t)at, 0);
  for(uint16_t i = 0; i < 0x07FE; i++) wr8(0x7F0000 + (uint32_t)(uint16_t)(at + 2 + i), rd8(0x7F0000 + (uint32_t)(uint16_t)(at + i)));
}

// TG3000_ROUTINE($80:BFED) champ_queue_map
// The cleared $7F map queued for VRAM D+$5C ($800 bytes).
void champ_queue_map(uint16_t dp) {
  wr16((uint16_t)(dp + 0x6A), rd16((uint16_t)(dp + 0x5C)));
  wr16((uint16_t)(dp + 0x66), rd16((uint16_t)(dp + 0x5E)));
  wr16((uint16_t)(dp + 0x68), 0x007F);
  wr16((uint16_t)(dp + 0x64), 0x0800);
}

// TG3000_ROUTINE($80:C003) champ_panel
// The menu's words (D+$9E, $18 = $27; D+$16 = 0; D+$1A = $10) and its panel ($200 bytes from
// D+$5E + $81:BDF8's to D+$5C + $60).
void champ_panel(uint16_t dp) {
  wr16((uint16_t)(dp + 0x9E), 0x0027);
  wr16((uint16_t)(dp + 0x18), 0x0027);
  wr16((uint16_t)(dp + 0x16), 0);
  wr16((uint16_t)(dp + 0x1A), 0x0010);
  wr16((uint16_t)(dp + 0x14), 0x007F);
  vram_queue_push_dp(dp, 0x0200, (uint16_t)(rd16((uint16_t)(dp + 0x5E)) + rom16(0x81BDF8)), (uint16_t)(rd16((uint16_t)(dp + 0x5C)) + 0x0060));
  wr16((uint16_t)(dp + 0xBC), 0x0013);
}

// TG3000_ROUTINE($80:C039) champ_fade_in
void champ_fade_in(uint16_t dp) {
  wr16((uint16_t)(dp + 0x98), 0x0F00);
  wr16((uint16_t)(dp + 0x96), 0x0100);
}

// The championship screen's opening animation, between its waits (either player's task):

// TG3000_ROUTINE($80:C05C) champ_slide_step
// One frame of the bar's slide: every 4 frames the next panel ($81:BDF8 + x, `x` the step's
// offset, advanced and returned); D+$18 and D+$9E rise by 2 a frame until $FFFF.
uint16_t champ_slide_step(uint16_t dp, uint16_t x) {
  wr16((uint16_t)(dp + 0x1A), (uint16_t)(rd16((uint16_t)(dp + 0x1A)) - 1));
  if(rd16((uint16_t)(dp + 0x1A)) == 0) {
    wr16((uint16_t)(dp + 0x14), 0x007F);
    vram_queue_push_dp(dp, 0x0200, (uint16_t)(rd16((uint16_t)(dp + 0x5E)) + rom16(0x81BDF8 + (uint32_t)x)),
                (uint16_t)(rd16((uint16_t)(dp + 0x5C)) + 0x0060));
    x = (uint16_t)(x + 2);
    wr16((uint16_t)(dp + 0x1A), 0x0004);
  }
  if(rd16((uint16_t)(dp + 0x18)) != 0xFFFF) {
    wr16((uint16_t)(dp + 0x18), (uint16_t)(rd16((uint16_t)(dp + 0x18)) - 2));
    wr16((uint16_t)(dp + 0x9E), rd16((uint16_t)(dp + 0x18)));
  }
  return x;
}

// The map's eight rows of 12 words at $7F:08D4 + D+$5E cleared.
static void champ_clear_rows(uint16_t dp) {
  for(uint16_t i = 0, at = rd16((uint16_t)(dp + 0x5E)); i < 12; i++, at = (uint16_t)(at + 2))
    for(uint16_t r = 0; r < 8; r++) wr16(0x7F08D4 + (uint32_t)(uint16_t)(at + 0x40 * r), 0);
}

// The panel at D+$5E + $800 ($380 bytes) to D+$5C + $400.
static void champ_big_panel(uint16_t dp) {
  wr16((uint16_t)(dp + 0x14), 0x007F);
  vram_queue_push_dp(dp, 0x0380, (uint16_t)(rd16((uint16_t)(dp + 0x5E)) + 0x0800), (uint16_t)(rd16((uint16_t)(dp + 0x5C)) + 0x0400));
}

// TG3000_ROUTINE($80:C096) champ_clear_panels
// After the slide: the map's rows cleared, the big panel and the last slide panel
// ($81:BE08), a $10-row block of $FFFF words at $7F:(D+$5E) (8 columns), D+$16 = 8.
void champ_clear_panels(uint16_t dp) {
  champ_clear_rows(dp);
  champ_big_panel(dp);
  wr16((uint16_t)(dp + 0x14), 0x007F);
  vram_queue_push_dp(dp, 0x0200, (uint16_t)(rd16((uint16_t)(dp + 0x5E)) + rom16(0x81BE08)), (uint16_t)(rd16((uint16_t)(dp + 0x5C)) + 0x0060));
  for(uint16_t i = 0, at = rd16((uint16_t)(dp + 0x5E)); i < 8; i++, at = (uint16_t)(at + 2))
    for(uint16_t r = 0; r < 16; r++) wr16(0x7F0000 + (uint32_t)(uint16_t)(at + 0x20 * r), 0xFFFF);
  wr16((uint16_t)(dp + 0x16), 0x0008);
}

// TG3000_ROUTINE($80:C144) champ_noise
// One frame of static: the map's eight rows of 12 words random ((r & $C00F) + $0D60), and
// the $10-row block's other half random words (rng_next on the task's state, D+$10).
void champ_noise(uint16_t dp) {
  const uint16_t state = (uint16_t)(dp + 0x10);
  for(uint16_t i = 0, at = rd16((uint16_t)(dp + 0x5E)); i < 12; i++, at = (uint16_t)(at + 2))
    for(uint16_t r = 0; r < 8; r++)
      wr16(0x7F08D4 + (uint32_t)(uint16_t)(at + 0x40 * r), (uint16_t)((rng_next(state, NULL) & 0xC00F) + 0x0D60));
  for(uint16_t i = 0, at = rd16((uint16_t)(dp + 0x5E)); i < 8; i++, at = (uint16_t)(at + 2))
    for(uint16_t r = 0; r < 16; r++) wr16(0x7F0010 + (uint32_t)(uint16_t)(at + 0x20 * r), rng_next(state, NULL));
}

// TG3000_ROUTINE($80:C22D) champ_noise_panels
// The static shown: the big panel, and the block at D+$5E to D+$5C + $2600.
void champ_noise_panels(uint16_t dp) {
  champ_big_panel(dp);
  wr16((uint16_t)(dp + 0x14), 0x007F);
  vram_queue_push_dp(dp, 0x0200, rd16((uint16_t)(dp + 0x5E)), (uint16_t)(rd16((uint16_t)(dp + 0x5C)) + 0x2600));
}

// TG3000_ROUTINE($80:C261) champ_menu_ready
// The static over: the rows cleared, the cursor at the top (D+$48, D+$4A), the menu bar, the
// sprites, the big panel.
void champ_menu_ready(uint16_t dp) {
  champ_clear_rows(dp);
  wr16((uint16_t)(dp + 0x48), 0);
  wr16((uint16_t)(dp + 0x4A), 0);
  menu_bar_draw(dp);
  oam_finish_near(dp);
  champ_big_panel(dp);
}

// TG3000_ROUTINE($80:C2BB) champ_menu_frame
//
// A pass of the championship menu's loop (it has no wait: the task runs while the other
// one's frames switch to it): the cursor's colours by D+$1F ($81:BE1A, $81:BE3A), D+$1E
// counting, the menu bar and the sprites, up/down moving the cursor (0-3; up never run).
// A/B/X/Y then opens the choice (menu_choice_begin, not in this part). Its drawing up to $80:C2DD,
// then its up/down test (champ_menu_pads).
void champ_menu_draw(uint16_t dp) {
  const uint32_t k = (uint32_t)(rd16(dp + 0x1F) & 0x001E);
  const uint16_t c4 = rd16(dp + 0xC4);
  wr16((uint16_t)(c4 + 0x0122), rom16(0x81BE1A + k));
  wr16((uint16_t)(c4 + 0x0124), rom16(0x81BE3A + k));
  wr16(dp + 0x1E, (uint16_t)(rd16(dp + 0x1E) + 0x0020));
  menu_bar_draw(dp);
  oam_finish_near(dp);
}

// The championship menu's pass whole ($80:C2BB up to $80:C306).
void champ_menu_frame(uint16_t dp) {
  champ_menu_draw(dp);
  champ_menu_pads(dp);
}

// TG3000_ROUTINE($80:C2DD) champ_menu_pads
// The championship menu pass's up/down test (up never run): the cursor moved, D+$1E reset, the
// move's sound (sfx_click).
void champ_menu_pads(uint16_t dp) {
  uint16_t p = rd16(dp + 0x0E);
  wr16(dp + 0x0E, (uint16_t)(p & ~0x0800));
  if((p & 0x0800) && rd16(dp + 0x48) != 0) {  // never run
    wr16(dp + 0x48, (uint16_t)(rd16(dp + 0x48) - 1));
    wr16(dp + 0x1E, 0);
    sfx_click_at(dp);
  }
  p = rd16(dp + 0x0E);
  wr16(dp + 0x0E, (uint16_t)(p & ~0x0400));
  if((p & 0x0400) && rd16(dp + 0x48) != 0x0003) {
    wr16(dp + 0x48, (uint16_t)(rd16(dp + 0x48) + 1));
    wr16(dp + 0x1E, 0);
    sfx_click_at(dp);
  }
}

// The options menus' interpreter ($8A:A2AF): a menu is a list of 8-byte items at $8A:(D+$4A)
// (after a 4-byte head: its first line in D+$3C): a string list, an action, the item's flags'
// index (X: its $1516 word). Each item is printed centred a line apart; the focused one
// ($1516 bit 0) takes the cursor, and unless its bit 7 is set, the selection's test
// (menu_select, $8A:A419). Drawn in parts around that test.

// The items from the current one (D+$4A): 1 when one stops at the selection's test, 0 at
// the list's end.
static int menu_items(void) {
  for(;;) {
    const uint16_t item = rd16(DP + 0x4A);
    const uint16_t x = bus_rd16(0x8A0000 | (uint16_t)(item + 4));
    const uint16_t list = bus_rd16(0x8A0000 | item);
    if(list == 0) return 0;
    menu_item_colour_set(x);
    // (bit 1 with D+$66 bit 0 prints the item in the other colour, D+$68 = 1: never run)
    wr16(DP + 0x68, ((rd16((uint16_t)(0x1516 + x)) & 0x0002) && (rd16(DP + 0x66) & 0x0001)) ? 1 : 0);
    const uint16_t n = (uint16_t)((rd16((uint16_t)(0x1516 + x)) & 0x003C) >> 2);
    text_print_centered(0x8A0000 | string_list_nth(0x8A0000 | list, n));
    text_cursor_down3();
    if(rd16((uint16_t)(0x1516 + x)) & 0x0001) {
      menu_frame_target_set();
      menu_focus_updown(x);
      if(!(rd16((uint16_t)(0x1516 + x)) & 0x0080)) return 1;
    }
    wr16(DP + 0x4A, (uint16_t)(rd16(DP + 0x4A) + 8));
  }
}

// TG3000_ROUTINE($8A:A2AF) menu_draw
// The menu at $8A:`menu`: the sprites cleared and its frame, its first line, its items up to
// the focused one's selection test (returns 1) or to the end (0).
int menu_draw(uint16_t menu) {
  wr16(DP + 0x4A, menu);
  clear_object_slots();
  sprite_frame(0);
  wr16(DP + 0x3C, bus_rd16(0x8A0000 | menu));
  wr16(DP + 0x4A, (uint16_t)(menu + 4));
  return menu_items();
}

// TG3000_ROUTINE($8A:A31D) menu_draw_rest
// After the selection's test: done if it chose (`chose`, its carry), else the items after the
// focused one.
int menu_draw_rest(bool chose) {
  if(chose) return 0;
  wr16(DP + 0x4A, (uint16_t)(rd16(DP + 0x4A) + 8));
  return menu_items();
}

// TG3000_ROUTINE($8A:A419) menu_select
// With the cursor on the item (`$0D90` = `$0D68`) and a B/Y/A/X press on any pad: the item's
// action ready (D+$5E cleared, its word in D+$5C, menu_sfx_confirm: the action in $015C); returns
// true then (the original saves D+$62, D+$4A, X and Y and jumps to the action).
bool menu_select(void) {
  if(rd16(0x0D90) != rd16(0x0D68)) return false;
  static const uint16_t pads[4] = {0x000E, 0x0012, 0x0016, 0x001A};
  bool press = false;
  for(int i = 0; i < 4 && !press; i++) {
    press = (rd16(pads[i]) & 0xC0C0) != 0;
    wr16(pads[i], (uint16_t)(rd16(pads[i]) & ~0xC0C0));
  }
  if(!press) return false;
  wr16(DP + 0x5E, 0);
  wr16(DP + 0x5C, bus_rd16(0x8A0000 | (uint16_t)(rd16(DP + 0x4A) + 2)));
  menu_sfx_confirm();
  return true;
}

// TG3000_ROUTINE($8A:B174) menu_action_rookie
// An action: $03DC = $10 (a byte), and the menu left (D+$6C counted).
void menu_action_rookie(void) {
  wr8(0x03DC, 0x10);
  wr16(DP + 0x6C, (uint16_t)(rd16(DP + 0x6C) + 1));
}

// The options menus' actions: the item's word, which the original jumps through ($015C,
// $8A:A466). Three open a submenu; the others set an option, choose the game's mode, leave
// the menu, or open the password entry.

// TG3000_ROUTINE($8A:A4FB) menu_action_submenu
// TG3000_ROUTINE($8A:B0D3) menu_action_options (the same, for OPTIONS)
// TG3000_ROUTINE($8A:A502) menu_action_vs (the same, for VS MODE)
// The submenu an action opens (0: none): CHAMPIONSHIP the options ($8A:CBD2), VS MODE the
// players ($8A:CCEB), OPTIONS the difficulty and music ($8A:CC83).
uint16_t menu_action_submenu(uint16_t word) {
  switch(word) {
    case 0xA4FB: return 0xCBD2;
    case 0xA502: return 0xCCEB;
    case 0xB0D3: return 0xCC83;
    default: return 0;
  }
}

// TG3000_ROUTINE($8A:B08C) menu_action_difficulty
// DIFFICULTY: $1526 bits 2-5 step 0, 1, 2, 0 (D+$6A the new field). Returns the new $1526.
uint16_t menu_action_difficulty(void) {
  uint16_t v = (uint16_t)((rd16(0x1526) >> 2) & 0x000F);
  v = (v == 2) ? 0 : (uint16_t)(v + 1);
  wr16(DP + 0x6A, (uint16_t)(v << 2));
  wr16(0x1526, (uint16_t)((rd16(0x1526) & 0xFFC3) | (v << 2)));
  return rd16(0x1526);
}

// TG3000_ROUTINE($8A:B0AD) menu_action_music
// MUSIC: $1528 bits 2-5 step 0, 1, 0 (D+$6A the new field).
void menu_action_music(void) {
  uint16_t v = (uint16_t)((rd16(0x1528) >> 2) & 0x000F);
  v = (v == 1) ? 0 : (uint16_t)((v + 1) << 2);
  wr16(DP + 0x6A, v);
  wr16(0x1528, (uint16_t)((rd16(0x1528) & 0xFFC3) | v));
}

// TG3000_ROUTINE($8A:B0D0) menu_action_exit
// EXIT: the submenu left (D+$5E counted).
void menu_action_exit(void) { wr16(DP + 0x5E, (uint16_t)(rd16(DP + 0x5E) + 1)); }

// TG3000_ROUTINE($8A:B11A) menu_options_apply
// After the OPTIONS submenu: $03DC bits 8-10 from the music ($1528 bit 2: bit 10) and the
// difficulty ($1526 bits 2-3: bits 8-9). Returns the last shift's carry.
bool menu_options_apply(void) {
  bool carry;
  wr16(0x03DC, (uint16_t)(rd16(0x03DC) & 0xF8FF));
  wr16(0x03DC, (uint16_t)(rd16(0x03DC) | asl_n((uint16_t)((rd16(0x1528) >> 2) & 1), 10, &carry)));
  wr16(0x03DC, (uint16_t)(rd16(0x03DC) | asl_n((uint16_t)((rd16(0x1526) >> 2) & 3), 8, &carry)));
  return carry;
}

// $8A:B168 and $8A:B180 (never run): 1 PLAYER SPLIT and 2 PLAYERS, as menu_action_rookie.
static void menu_action_mode(uint8_t mode) {
  wr8(0x03DC, mode);
  wr16(DP + 0x6C, (uint16_t)(rd16(DP + 0x6C) + 1));
}

// TG3000_ROUTINE($8A:B225) menu_password_back
// After the password entry: true (the usual way, $0D7C set) when the password screen closes
// back to the menu; else (a star's name: shop_infrared's KRAZ) the columns are wiped.
bool menu_password_back(void) { return rd16(0x0D7C) != 0; }

// PASSWORD ($8A:B21C).
static void menu_action_password(void) {
  wipe_columns();
  password_screen_open();
  bool carry;
  password_entry(&carry);
  if(menu_password_back()) password_screen_close();
  else wipe_columns();
}

// $8A:B30C (never run): CANCEL PASSWORD: the track chosen by a star name dropped.
static void menu_action_cancel_password(void) {
  wr16(DP + 0x5E, (uint16_t)(rd16(DP + 0x5E) + 1));
  wr16(0x0444, 0);
  wr16(0x047B, rd16(0x0444));
}

// VS MODE's player counts ($8A:A53C, $8A:A543, $8A:A54A, $8A:A551: 1 to 4 PLAYERS).

// TG3000_ROUTINE($8A:A53C) menu_action_players
// The player count an action chooses (0: none).
uint16_t menu_action_players(uint16_t word) {
  switch(word) {
    case 0xA53C: return 1;
    case 0xA543: return 2;
    case 0xA54A: return 3;
    case 0xA551: return 4;
    default: return 0;
  }
}

// TG3000_ROUTINE($8A:A509) vs_players_mask
// The pads of the first `players` (1-4) VS players: D+$56's bits from the lowest, up to its
// `players`-th set bit (a pad present), each go into the top of D+$42; then down so that the
// first four pads' bits land at bits 12-15 (X counts the bits taken from 4, and past 0 wraps:
// then nothing is left), returned shifted down to bits 4-7 (*carry the last bit shifted out).
// (D+$56 must hold that many set bits; the original loops forever otherwise.)
uint16_t vs_players_mask(uint16_t players, bool* carry) {
  uint16_t a = rd16(DP + 0x56);
  uint16_t x = 4;
  wr16(DP + 0x42, 0);
  for(;;) {
    const bool bit = (a & 1) != 0;
    a = (uint16_t)(a >> 1);
    wr16(DP + 0x42, (uint16_t)((rd16(DP + 0x42) >> 1) | (bit ? 0x8000 : 0)));
    x--;
    if(bit && --players == 0) break;
  }
  a = rd16(DP + 0x42);
  for(; x != 0; x--) a = (uint16_t)(a >> 1);
  return lsr_n(a, 8, carry);
}

// TG3000_ROUTINE($8A:A558) vs_players_set
// $03DC: the players' pads (vs_players_mask) and mode 2, VS. Returns it.
uint16_t vs_players_set(uint16_t players, bool* carry) {
  wr16(0x03DC, (uint16_t)(rd16(0x03DC) & 0xFFF8));
  const uint16_t v = (uint16_t)(vs_players_mask(players, carry) | 0x0002);
  wr16(0x03DC, v);
  return v;
}

// TG3000_ROUTINE($8A:A570) vs_players_done
// After the VS screen's setup: the menus left (D+$6C counted).
void vs_players_done(void) { wr16(DP + 0x6C, (uint16_t)(rd16(DP + 0x6C) + 1)); }

// A player count chosen: $03DC set, the VS screen ($8A:A573), the menus left.
static void menu_action_vs_players(uint16_t players) {
  bool carry;
  vs_players_set(players, &carry);
  vs_screen();
  vs_players_done();
}

// The action `word` ($8A:A466: JMP ($015C)).
void menu_action(uint16_t word) {
  const uint16_t sub = menu_action_submenu(word);
  switch(word) {
    case 0xA4FB:  // CHAMPIONSHIP
    case 0xA502:  // VS MODE
      menu_submenu(sub);
      return;
    case 0xB0D3:  // OPTIONS
      menu_submenu(sub);
      menu_options_apply();
      save_data_seal();
      return;
    case 0xB08C: menu_action_difficulty(); return;
    case 0xB0AD: menu_action_music(); return;
    case 0xB0D0: menu_action_exit(); return;
    case 0xB168: menu_action_mode(0x11); return;
    case 0xB174: menu_action_rookie(); return;
    case 0xB180: menu_action_mode(0x31); return;
    case 0xB21C: menu_action_password(); return;
    case 0xB30C: menu_action_cancel_password(); return;
    case 0xA53C:
    case 0xA543:
    case 0xA54A:
    case 0xA551: menu_action_vs_players(menu_action_players(word)); return;
    default: tg3000_unported("an options action the menus do not have"); return;
  }
}

// The options menu `menu` drawn for a frame ($8A:A2AF whole): its items, and the focused one's
// action when chosen (D+$62 and D+$4A kept around it: a submenu draws its own menu).
void menu_run(uint16_t menu) {
  int more = menu_draw(menu);
  while(more) {
    const bool chose = menu_select();
    if(chose) {
      const uint16_t s62 = rd16(DP + 0x62), s4A = rd16(DP + 0x4A);
      menu_action(rd16(DP + 0x5C));
      wr16(DP + 0x4A, s4A);
      wr16(DP + 0x62, s62);
    }
    more = menu_draw_rest(chose);
  }
}

// TG3000_ROUTINE($8A:B659) menu_submenu_open
void menu_submenu_open(uint16_t menu) { wr16(DP + 0x62, menu); }

// TG3000_ROUTINE($8A:B65E) menu_submenu_tick
// A frame's timer; true when the menus are left (D+$6C).
bool menu_submenu_tick(void) {
  timer_0d7e_tick(0);
  return rd16(DP + 0x6C) != 0;
}

// TG3000_ROUTINE($8A:B674) menu_submenu_chosen
// After a frame's menu: true when an item left the submenu (D+$5E, cleared with D+$6E).
bool menu_submenu_chosen(void) {
  if(rd16(DP + 0x5E) == 0) return false;
  wr16(DP + 0x5E, 0);
  wr16(DP + 0x6E, 0);
  return true;
}

// A submenu ($8A:B659): the columns wiped, then a frame at a time ($8A:B66C: menu_items_mask_apply)
// its menu, until an item leaves it (the columns wiped again) or the menus are left.
void menu_submenu(uint16_t menu) {
  menu_submenu_open(menu);
  wipe_columns();
  for(;;) {
    if(menu_submenu_tick()) return;
    wait_frames(1);
    menu_items_mask_apply();
    menu_run(rd16(DP + 0x62));
    if(menu_submenu_chosen()) {
      wipe_columns();
      return;
    }
  }
}

// TG3000_ROUTINE($8A:9E5B) options_state_clear
void options_state_clear(void) {
  for(int x = 0xFE; x >= 0; x -= 2) wr16((uint16_t)(0x0D00 + x), 0);
}

// TG3000_ROUTINE($8A:9E82) options_screen_open
uint16_t options_screen_open(void) {
  const uint16_t handler = rd16(0x0008);
  wr16(0x0196, 0);
  wr16(0x0198, 0);
  wr16(0x019A, 0);
  clear_dp_scratch();
  options_state_clear();
  wr16(0x03DC, (uint16_t)(rd16(0x03DC) & 0xDFFF));
  wr16(DP + 0x8E, 0);
  video_load_screen_long(0x8AC4B0);
  hdma_window_setup();
  clear_vram();
  menu_gfx_load(DP);
  menu_bg_gfx_load(DP);
  text_tiles_put_0();
  return handler;
}

// TG3000_ROUTINE($8A:9EC5) options_screen_setup
void options_screen_setup(void) {
  objects_clear_all();
  wr16(0x0008, 0xFC5F);
  video_hdma_enable(0x82);
  platform_set_interrupts(0x81);
  wr16(DP + 0x3A, 0);
  wr16(DP + 0x3C, 0);
  wr16(0x0D88, 0);  // ($0D88,X with X 0, objects_clear_all's)
  wr16(DP + 0x7A, 0x0004);
  wr16(DP + 0x7C, 0x0004);
  wr16(DP + 0x7E, 0x0007);
  wr16(DP + 0x8E, (uint16_t)(rd16(DP + 0x8E) + 1));
  wr16(0x0198, 0x0F00);
  wr16(0x0196, 0x0080);
  wr16(DP + 0x3A, 0x000A);
  wr16(DP + 0x3C, 0x0010);
  wr16(DP + 0x3E, 0x0000);
  wr16(DP + 0x40, 0x001F);
  wr16(0x0D60, 0x007C);
  wr16(0x0D68, 0x007C);
  wr16(0x0D78, 0x0040);
  wr16(DP + 0x4C, 0x0008);
  menus_flags_init(0x8ACAB0);
  wr16(DP + 0x6C, 0);
  variant_flags_apply();
  wr16(0x0D7E, 0x0A8C);
}

// TG3000_ROUTINE($8A:9F47) options_screen_tick
bool options_screen_tick(void) {
  timer_0d7e_tick(0);
  if(rd16(DP + 0x6C) == 0) return false;
  flag_03dc_from_52();
  wr16(0x0198, 0);
  wr16(0x0196, 0xFFC0);
  return true;
}

// The main options menu whole ($8A:9E82): a frame at a time the main menu ($8A:CBA7, its
// submenus and actions), until a choice leaves the menus; then the fade out, and the NMI
// handler back.
void options_screen(void) {
  const uint16_t handler = options_screen_open();
  wipe_columns();
  options_screen_setup();
  do {
    wait_frames(1);
    menu_run(0xCBA7);
  } while(!options_screen_tick());
  while(rd16(0x019A) != 0) platform_wait_vblank();
  wr16(0x0008, handler);
}

// TG3000_ROUTINE($8A:C379) qualify_failed_screen
// The championship lost (top_after_title: not in the first five at a system's end; options_screens
// with X = 3; two-race-69, race_lost.txt runs it): the NMI's hook kept; the screen ($8A:C4B0), the
// direct page and VRAM cleared, the text's tiles and the text map; the NMI to $80:FC5F; "FAILED TO
// QUALIFY" and, three rows down, "FOR NEXT SYSTEM" centred from row $0E; 8 frames; a fade-in; then A, B,
// X or Y newly pressed on any pad (each pad's bits cleared in turn, TRB; the original polls); a
// fade-out to its end; the hook back.
void qualify_failed_screen(void) {
  const uint16_t hook = rd16(0x0008);
  wr16(0x0196, 0);
  wr16(0x0198, 0);
  wr16(0x019A, 0);
  clear_dp_scratch();
  wr16(DP + 0x8E, 0);
  video_load_screen_long(0x8AC4B0);
  clear_vram();
  menu_gfx_load(DP);
  (void)menu_bg_gfx_load(DP);
  objects_clear_all();
  clear_tilemap_7f();
  wr16(0x0008, 0xFC5F);
  wr16(DP + 0x8E, (uint16_t)(rd16(DP + 0x8E) + 1));
  wr16(DP + 0x3E, 0x0000);
  wr16(DP + 0x40, 0x001F);
  wr16(DP + 0x3C, 0x000E);
  wr16(DP + 0x68, 0);
  wr16(DP + 0x86, 0x0001);
  text_print_centered(0x8AC421);
  wr16(DP + 0x3C, (uint16_t)(rd16(DP + 0x3C) + 3));
  text_print_centered(0x8AC433);
  (void)wait_frames(8);
  wr16(0x0198, 0x0F00);
  wr16(0x0196, 0x0080);
  static const uint16_t pads[4] = {0x000E, 0x0012, 0x0016, 0x001A};
  for(bool pressed = false; !pressed;) {
    for(int i = 0; i < 4 && !pressed; i++) {
      const uint16_t p = rd16(pads[i]);
      wr16(pads[i], (uint16_t)(p & ~0xC0C0));
      pressed = (p & 0xC0C0) != 0;
    }
    if(!pressed) platform_wait_vblank();
  }
  wr16(0x0198, 0);
  wr16(0x0196, 0xFFC0);
  while(rd16(0x019A) != 0) platform_wait_vblank();
  wr16(0x0008, hook);
}

// The long entry ($8A:9E5B).
void options_screens(uint16_t x) {
  options_state_clear();
  if(x == 0) options_screen();
  else if(x == 2) title_card_show();
  else if(x == 3) qualify_failed_screen();  // (two-race-69)
  else password_show();
}
