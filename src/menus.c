// SPDX-License-Identifier: GPL-3.0-or-later
// The menus, the championship and the options; the results, the ticker, the password's numbers and the money (split from misc.c, two-race-89).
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

// TG3000_ROUTINE($8A:B700) text_odd_half_shift
void text_odd_half_shift(void) {
  int16_t i = (int16_t)(rd16(DP + 0x3C) - 10);
  if(i < 0) return;
  wr16(0x0D04 + (uint16_t)i, (rd16(DP + 0x5A) & 1) ? 4 : 0);
}

// TG3000_ROUTINE($8A:9C19) byte_buffer_push (8-bit A)
void byte_buffer_push(uint8_t b) {
  uint16_t i = rd16(DP + 0x58);
  wr8(0x17D00 + i, b);
  wr16(DP + 0x58, (uint16_t)(i + 1));
  wr8(DP + 0x60, (uint8_t)(rd8(DP + 0x60) + 1));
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

// TG3000_ROUTINE($8A:9FA1) menu_items_mask_apply
void menu_items_mask_apply(void) {
  uint16_t mask = rom16(tg3000_rom(MASK_TABLE) + 2 * rd16(DP + 0x58));
  for(uint16_t i = 0;; i += 2, mask >>= 1) {
    uint16_t object = rom16(tg3000_rom(MASK_OBJECTS) + i);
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

// TG3000_ROUTINE($8A:9A33) byte_buffer_decimal
void byte_buffer_decimal(uint16_t value) {
  if(value == 0) {
    byte_buffer_push('0');
    return;
  }
  wr16(DP + 0x5A, 0);  // 0 while only leading zeros have been met
  uint16_t rest = value;
  for(uint16_t i = 0; i != 10; i = (uint16_t)(i + 2)) {
    uint16_t power = rom16(tg3000_rom(DECIMAL_POWERS) + i);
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

// TG3000_ROUTINE($8A:BF9E) bcd_to_binary
uint16_t bcd_to_binary(uint16_t a) {
  uint16_t sum = 0;
  wr16(DP + 0x42, 0);
  for(uint16_t i = 0; i != 10; i = (uint16_t)(i + 2)) {
    bool carry;
    uint16_t digit = bcd_digit_take(a, &carry);
    a = digit;
    for(; digit != 0; digit--) {
      sum = (uint16_t)(sum + rom16(tg3000_rom(BCD_WEIGHTS) + i));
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

// TG3000_ROUTINE($8A:BFD0) binary_to_bcd5
void binary_to_bcd5(void) {
  uint16_t v = rd16(DP + 0x42), lo = 0, hi = 0;
  for(int x = 8; x >= 0; x -= 2) {
    uint16_t w = rom16(tg3000_rom(BCD_WEIGHTS) + (uint32_t)x);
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
  uint8_t i = rom8(tg3000_rom(0x8AC599) + (uint8_t)(rd8(DP + 0x3C) - 10));
  uint8_t flags = rd8((uint16_t)(0x1516 + x)), v;
  if(flags & 0x80) {
    v = 0xE0;
  } else if(!(flags & 0x40)) {
    v = 0xE7;
  } else {
    uint8_t k = rom8(tg3000_rom(0x8AC5B7) + (rd8(DP + 0x6E) & 0x1F));
    v = (uint8_t)((rd8(0x0D23 + i) & 0xE0) | k);
    wr8(DP + 0x6E, (uint8_t)(rd8(DP + 0x6E) + 1));
  }
  wr8(0x0D23 + i, v);
  return v;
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

// TG3000_ROUTINE($8A:987F) results_nmi_none
void results_nmi_none(void) {}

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
    wr8((uint32_t)(0x0D40 + at), rom8(tg3000_rom(0x8ABC5F) + index));
    at++;
    left = (uint16_t)(rd16(DP + 0x42) - 1);
    wr16(DP + 0x42, left);
  } while(!(left & 0x8000));
  wr8((uint32_t)(0x0D40 + at), 0);
  wr8((uint32_t)(0x0D41 + at), 0);
  uint16_t index = rd16(DP + 0x92) & 0x001F;
  wr16((uint32_t)(0x0D40 + at), (uint16_t)(rom8(tg3000_rom(0x8ABC5F) + index) | rd16((uint32_t)(0x0D40 + at))));
  at++;
  index = (uint16_t)((rd16(DP + 0x92) & 0x03E0) >> 5);
  uint16_t last = (uint16_t)(rom8(tg3000_rom(0x8ABC5F) + index) | rd16((uint32_t)(0x0D40 + at)));
  wr16((uint32_t)(0x0D40 + at), last);
  at++;
  wr16((uint32_t)(0x0D40 + at), 0);
  *x = at;
  *y = index;
  return last;
}

// a new A, B, X or Y press of the pad pair at `pressed`, taken
bool take_confirm(uint32_t pressed) {
  uint16_t bits = rd16(pressed);
  wr16(pressed, (uint16_t)(bits & ~0xC0C0));
  return (bits & 0xC0C0) != 0;
}

// TG3000_ROUTINE($8A:99D0) slot_end_default
void slot_end_default(void) { wr16(DP + 0x66, 0x0028); }

// TG3000_ROUTINE($8A:96C2) results_frame_count
uint16_t results_frame_count(void) {
  wr16(DP + 0x40, (uint16_t)(rd16(DP + 0x40) + 1));
  return rd16(DP + 0x40);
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

// TG3000_ROUTINE($8A:BB99) password_pack
uint16_t password_pack(void) {
  password_bits_clear();
  wr16(DP + 0x48, 0);
  wr16(DP + 0x92, 0);
  wr16(DP + 0x84, 0);
  for(uint32_t x = 0;; x += 6) {
    uint16_t at = rom16(tg3000_rom(0x8ACF61) + x);
    if(at == 0) break;
    wr16(DP + 0x42, at);
    wr16(DP + 0x44, rom16(tg3000_rom(0x8ACF63) + x));
    uint16_t shape = rom16(tg3000_rom(0x8ACF65) + x), width = (uint16_t)(shape >> 8);
    uint32_t field = ((uint32_t)rd8(DP + 0x44) << 16 | rd16(DP + 0x42));
    uint16_t value = bus_rd16(field);
    bool carry;
    value = lsr_n(value, (uint16_t)(shape & 0x00FF), &carry);
    password_bits_push((uint16_t)(value ^ rom16(tg3000_rom(0x8ABC3D) + (uint32_t)width)), width);
  }
  return rd16(DP + 0x84);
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

// TG3000_ROUTINE($8A:99E2) text_line_push
void text_line_push(uint16_t x) {
  for(uint16_t at = (uint16_t)((x >> 1) << 4);; at = (uint16_t)(at + 1)) {
    uint8_t c = rd8(0x17918 + (uint32_t)at);
    if(c == 0) break;
    byte_buffer_push(c);
  }
}

// One BCD digit group add (the 65816's ADC in decimal mode, for valid BCD): the four
// digits of a + b + carry, and the carry out.
uint16_t bcd_add4(uint16_t a, uint16_t b, bool* carry) {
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

// TG3000_ROUTINE($8A:9AC9) text_lines_copy
void text_lines_copy(void) {
  if(rd16(DP + 0x56) == 0) return;
  uint16_t y = 0;
  do {
    uint16_t x = rd16(DP + 0x54);
    uint8_t c;
    do {
      c = rom8(tg3000_rom(0x8A9DEE) + (uint32_t)y);
      wr8(0x17918 + (uint32_t)x, c);
      x = (uint16_t)(x + 1);
      y = (uint16_t)(y + 1);
    } while(c != 0);
    wr16(DP + 0x54, (uint16_t)(rd16(DP + 0x54) + 0x0010));
    wr16(DP + 0x56, (uint16_t)(rd16(DP + 0x56) - 1));
  } while(rd16(DP + 0x56) != 0);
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
  const uint32_t block = tg3000_rom(0x9B8000), tail = tg3000_rom(0x80B2D2);
  for(uint16_t i = 0; i < 0x60; i++) wr8((uint16_t)(at + i), rom8(block + i));
  for(uint16_t i = 0; i < 0x20; i++) wr8((uint16_t)(at + 0x60 + i), rom8(tail + i));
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
void results_screen_load_rest(void);
void results_screen_load(void) {
  wr16(0x1B38, (uint16_t)(rd16(0x1B38) & ~0x00FF));
  results_screen_load_rest();
}

void results_screen_load_rest(void) {
  text_map_clear();
  variant_offsets_add();
  results_text();
  clear_vram();
  wr16(0x0196, 0);
  wr16(0x0198, 0);
  wr16(0x019A, 0);
  video_load_screen_long(tg3000_rom(0x8A9D31));
  wr16(0x0008, tg3000_rom16(0x808934));  // the NMI hook: nmi_tail
  if(g_release == TG3000_JAPAN) {  // jp-7: the Japanese background ($88:F9D0, menu_bg_gfx_load's)
    decompress_to_vram(DP, 0x88, 0xF9D0, 0x1000);
  } else {
    const uint32_t bg = tg3000_rom(0x888601);
    decompress_to_vram(DP, (uint8_t)(bg >> 16), (uint16_t)bg, 0x1000);
  }
  const uint32_t pal0 = tg3000_rom(0x86F40B);
  upload_cgram_now(0x60, (uint8_t)(pal0 >> 16), (uint16_t)pal0, 0x0040);
  upload_cgram_now(0x10, 0x8A, 0x9D2D, 0x0020);
  decompress_to_vram(DP, 0x91, 0xAADF, 0x7400);
  for(uint32_t x = 0; x < 0x7000; x += 2) wr16(0x10800 + x, 0);  // $7F:0800
  for(uint16_t i = 0; i < 0x10; i++) video_write_vram_word((uint16_t)(0x5000 + i), 0);
  oam_clear_long();
  const uint32_t pal1 = tg3000_rom(0x8C95C3), pal2 = tg3000_rom(0x86F44B), gfx = tg3000_rom(0x87F861);
  upload_cgram_now(0x80, (uint8_t)(pal1 >> 16), (uint16_t)pal1, 0x0020);
  upload_cgram_now(0x00, (uint8_t)(pal2 >> 16), (uint16_t)pal2, 0x0020);
  decompress_to_vram(DP, (uint8_t)(gfx >> 16), (uint16_t)gfx, 0x0800);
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
  wr16(0x0008, tg3000_rom16(0x80FC14));  // the NMI hook: $80:FC14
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

// TG3000_ROUTINE($80:E8CE) name_copy_7f2000
void name_copy_7f2000(uint16_t dp, uint16_t* x, uint16_t* y) {
  *y = rd16(dp + 0x94);
  for(uint8_t c; (c = rd8(0x037E + (uint32_t)*y)) != 0; *x = (uint16_t)(*x + 1), *y = (uint16_t)(*y + 1))
    wr8(0x12000 + (uint32_t)*x, c);
  wr16(0x12000 + (uint32_t)*x, 0x0100);
  wr16(0x12002 + (uint32_t)*x, 0x1400);
  *x = (uint16_t)(*x + 4);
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

// The 65816's 16-bit ADC in decimal mode, a digit at a time as the CPU does it (also for
// digits above 9, as in the unused $FFFF bonus entries); *carry in and out; *overflow =
// its V (taken before the last digit's adjustment, as the CPU does).
uint16_t adc_decimal16(uint16_t a, uint16_t b, bool* carry, bool* overflow) {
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

// TG3000_ROUTINE($8A:9AA5) results_text_build
void results_text_build(void) {
  wr16(DP + 0x54, 0);
  variant_lines();
  player_names_put();
  text_lines_copy();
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

// TG3000_ROUTINE($8A:C1C6) text_screen_init
void text_screen_init(uint16_t str) {
  // jp-5: the Japanese release (JP $8A:C1CA) clears $0D7C, uploads only the font's words $20-$30
  // to VRAM $2020 and fills the line with tile $0602
  const bool japan = g_release == TG3000_JAPAN;
  wr16(0x0D7C, japan ? 0 : (uint16_t)(rd16(0x0D7C) + 1));
  wr16(DP + 0x3E, 0x0000);
  wr16(DP + 0x40, 0x001F);
  wr16(DP + 0x68, 0);
  wr16(DP + 0x86, 0x0001);
  wr16(DP + 0x3C, 0x0003);
  if(japan)
    for(uint16_t i = 0; i <= 0x10; i++) video_write_vram_word((uint16_t)(0x2020 + i), bus_rd16(tg3000_rom(0x8AC8E4) + 0x40 + 2u * i));
  else
    for(uint16_t i = 0; i <= 0x60; i++) video_write_vram_word((uint16_t)(0x1000 + i), bus_rd16(tg3000_rom(0x8AC8E4) + 2u * i));
  for(uint32_t i = 0; i < 0x1C; i++) wr16(0x10184 + 2 * i, japan ? 0x0602 : 0x0502);
  text_print_centered(0x8A0000 | str);
  for(uint32_t i = 0; i < 0x80; i++) wr16(0x10080 + 2 * i, (uint16_t)(rd16(0x10080 + 2 * i) & 0xE3FF));
}

// TG3000_ROUTINE($8A:BACB) text_tiles_put_0
void text_tiles_put_0(void) {
  for(uint16_t i = 0; i <= 0x60; i++) video_write_vram_word(i, bus_rd16(tg3000_rom(0x8AC8E4) + 2u * i));
}

// TG3000_ROUTINE($8A:C24B) text_palettes_load
void text_palettes_load(void) {
  for(uint8_t i = 0; i < 0x30; i++) video_set_color((uint8_t)(0x20 + i), 0);
  const uint32_t pal0 = tg3000_rom(0x8AC964), pal1 = tg3000_rom(0x8AC984);
  upload_cgram_now(0x80, (uint8_t)(pal0 >> 16), (uint16_t)pal0, 0x0020);
  upload_cgram_now(0x60, (uint8_t)(pal1 >> 16), (uint16_t)pal1, 0x0040);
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
    wr16(0x0902 + o, (uint16_t)(rd16(dp + 0x16) + bus_rd16(tg3000_rom(0x81CDA1))));
    wr16(0x0906 + o, (uint16_t)(bus_rd16(tg3000_rom(0x81CDA3)) + rd16(dp + 0x16)));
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
      const uint16_t tile = bus_rd16(tg3000_rom(0x81D2E3) + (uint32_t)d3);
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
      const uint16_t last = g_release == TG3000_JAPAN ? 0x35 : 0x33;  // (jp-3: two more marks)
      while(t != last && bus_rd8(tg3000_rom(0x80EDC3) + (uint32_t)t) != c) t++;
    }
    wr16(dp + 0x14, (uint16_t)(t << 2));
    ticker_sprite(dp, bus_rd16(tg3000_rom(0x81CCD9) + (uint32_t)(uint16_t)(t << 2)), bus_rd16(tg3000_rom(0x81CCDB) + (uint32_t)(uint16_t)(t << 2)));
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
  text_screen_init(tg3000_rom16((rd16(0x1B37) & 0x8000) ? 0x8AC238 : 0x8AC224));  // the first: never run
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
  wr16(dp + 0x32, bus_rd16(tg3000_rom(0x81CEA9) + (uint32_t)x));
  wr16(dp + 0x38, bus_rd16(tg3000_rom(0x81CEA9) + (uint32_t)x));
  wr16(dp + 0x34, bus_rd16(tg3000_rom(0x81CDA9) + (uint32_t)x));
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
    ticker_draw(dp, 0x81, at, bus_rd16(tg3000_rom(0x81D5CF) + (uint32_t)rd16(dp + 0x4A)));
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

// TG3000_ROUTINE($80:C35E) menu_bar_draw
void menu_bar_draw(uint16_t dp) {
  const uint16_t at = (uint16_t)(rd16(dp + 0x4A) & 0xFF00);
  for(uint16_t x = 0;; x = (uint16_t)(x + 2)) {
    const uint16_t key = bus_rd16(tg3000_rom(0x81BE0A) + (uint32_t)x), d = (uint16_t)(at - key);
    if(d & 0x8000) {
      const uint8_t step = (uint8_t)(bus_rd8(tg3000_rom(0x81BE0B) + (uint32_t)x) - bus_rd8(tg3000_rom(0x81BE09) + (uint32_t)x));
      const uint16_t q = step ? (uint16_t)((uint16_t)(key - at) / step) : 0xFFFF;  // the CPU divider
      const uint8_t m = (uint8_t)(bus_rd8(tg3000_rom(0x81BE12) + (uint32_t)x) - bus_rd8(tg3000_rom(0x81BE10) + (uint32_t)x));
      video_set_m7a((int16_t)q);
      video_set_m7b((int16_t)(m << 8 | q >> 8));
      const uint16_t mid = (uint16_t)((uint32_t)((int32_t)(int16_t)q * (int8_t)m) >> 8);
      wr16(dp + 0x14, (uint16_t)(bus_rd16(tg3000_rom(0x81BE12) + (uint32_t)x) - mid));
      break;
    }
    if(d == 0) {
      wr16(dp + 0x14, bus_rd16(tg3000_rom(0x81BE12) + (uint32_t)x));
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
    sprite_text_centered_at(dp, tg3000_rom(0x810000 | label[i]), (uint16_t)(rd16(dp + 0x18) + 0x0B00 * i));
  }
  const uint16_t key = bus_rd16(tg3000_rom(0x81BE0A) + (uint32_t)(uint16_t)(rd16(dp + 0x48) << 1));
  const uint16_t d = (uint16_t)(at - key);
  if(d != 0) wr16(dp + 0x4B, (uint16_t)(rd16(dp + 0x4B) + ((d & 0x8000) ? 1 : (uint16_t)-1)));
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
    byte_buffer_string(tg3000_rom16(0x8A9DBF), 0x00);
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
    byte_buffer_string(tg3000_rom16(0x8A9DD5), 0x00);
  }
  byte_buffer_string(tg3000_rom16(0x8A9DBD), 0xFF);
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

// TG3000_ROUTINE($82:878A) race_debug_select
// The race left on Select with the INFODATA code on ($03E2 bit 2; two-race-55, from its bytes): a
// track select. $1E94 starts at the track ($047B); each frame the HUD's digits (once $00B8 bit 2 is
// clear, which then sets it); R the next track (past $2E: 0), L the one before (below 0: $2E), X
// shows the number (sound_request, $1E94 | $FF00 at $1000); Select takes it: $047B, a fade-out and
// its wait, the frame's flags' wait, a frame; the race's vectors (NMI $83:838A, IRQ trampoline
// $83:8B8E), $0446-$0458 = $0100, $0302, ... ; a frame. Then the original JMPs to race_load.
bool pad_take(uint16_t bit) {  // LDA #bit; TRB $000E; BEQ
  const uint16_t p = rd16(0x000E);
  wr16(0x000E, (uint16_t)(p & ~bit));
  return (p & bit) != 0;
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
  const uint16_t hook = tg3000_rom16(0x80B94F);
  const uint16_t words[][2] = {
    {0x01C4, 0x0500}, {0x02C4, 0x0700}, {0x015C, 0}, {0x025C, 0x4000}, {0x015E, 0}, {0x025E, 0x8000},
    {0x0170, 0}, {0x0172, 0x0400}, {0x0174, 0x0400}, {0x016E, 0x0900}, {0x016C, 0x0D00}, {0x0270, 0x0800},
    {0x0272, 0x0C00}, {0x0274, 0x0C00}, {0x026E, 0x1100}, {0x026C, 0x1500}, {0x01E7, 0}, {0x01E8, 0},
    {0x02E7, 0x7400}, {0x02E8, 0x0074}, {0x018A, 0}, {0x018C, 0}, {0x018E, 0}, {0x028A, 0x0100},
    {0x028C, 0x0100}, {0x028E, 0x0100}, {0x01EC, hook}, {0x02EC, hook}, {0x0192, 0}, {0x0292, 0x001B},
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
  wr16(0x1D97, tg3000_rom16(0x80B94E));
  wr8(0x1D99, 0x80);
  wr16(0x1D9A, ret);
  wr16(0x0008, tg3000_rom16(0x80B97B));
  platform_set_irq_v(0x006C);
  platform_set_irq_h(0x0010);
  platform_set_interrupts(0xB1);
  wr16(0x0005, tg3000_rom16(0x80BC9B));  // then CLI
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
  split_screen_setup((uint16_t)(tg3000_rom16(0x80E5F7) + 2), 0x81);  // (its return address as the JSR pushed it, and DB)
  platform_task_split(ticker_task2);  // player 2's half (port request D)
  ticker_screen_show(DP, false);
  platform_task_join();
}

// (the part up to split_screen_setup: its row is ticker_screen's entry with endAt $80:E5F7)
void ticker_screen_load(void) {
  uint16_t end;
  video_load_screen(tg3000_rom(0x81CB74));
  const uint32_t font = tg3000_rom(0x888601), high = tg3000_rom(0x888C7D);
  decompress_to_vram(DP, (uint8_t)(font >> 16), (uint16_t)font, 0x4000);
  // a graphic's high bytes, then its low bytes filled from $81:CBF8 (VMAIN 0: a step after
  // the low byte), each from VRAM word 0
  const uint16_t len = decompress_near(DP, (uint8_t)(high >> 16), (uint16_t)high, 0x7F, 0x0000, &end);
  video_set_vram_address(0x0000);
  dma_stream_setup(0, 0x00, 0x19, 0x7F0000);
  dma_stream_size(0, len ? len : 0x10000);
  dma_stream_kick(0x01);
  video_set_vram_address(0x0000);
  video_set_vram_increment(0x00);
  dma_stream_setup(0, 0x08, 0x18, tg3000_rom(0x81CBF8));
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
    dma_hdma_setup(c + 1, 0x43, hdma[c].target, tg3000_rom(0x810000 | hdma[c].table));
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
  const uint32_t pal0 = tg3000_rom(0x9C9073), cars = tg3000_rom(0x898380), pal1 = tg3000_rom(0x9F8BFB);
  for(uint16_t i = 0; i < 0x20; i++) wr8((uint16_t)(c4 + 0x0100 + i), bus_rd8(pal0 + i));
  const uint16_t car = rd16((uint16_t)(0x0392 + rd16(dp + 0x94))) & 0x00FF;
  wr16(dp + 0x7A, car);
  const uint16_t from = (uint16_t)((uint16_t)(car * 15) * 2 + (uint16_t)cars);
  wr16(c4, bus_rd16(tg3000_rom(0x9D9F0A)));
  for(uint16_t i = 0; i < 0x1E; i++) wr8((uint16_t)(c4 + 2 + i), bus_rd8((cars & 0xFF0000) + (uint16_t)(from + i)));
  for(uint16_t i = 0; i < 0x20; i++) wr8((uint16_t)(c4 + 0x0120 + i), bus_rd8(pal1 + i));
  for(uint16_t x = 0, y = c4; x < 0x0E; x += 2, y = (uint16_t)(y + 0x20)) {
    wr16((uint16_t)(y + 0x0122), bus_rd16(tg3000_rom(0x81D2A9) + x));
    wr16((uint16_t)(y + 0x0124), bus_rd16(tg3000_rom(0x81D2B7) + x));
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
      y = bus_rd16(tg3000_rom(0x81D3C3) + (uint32_t)(kind * 2));
      block_copy_7f2000(dp, &x, &y);
      name_copy_7f2000(dp, &x, &y);
      car_blocks_7f2000(dp, &x, &y);
      car_block_7f2000(dp, &x, &y);
    } else if(kind < 0x0A) {
      name_copy_7f2000(dp, &x, &y);
      y = g_release == TG3000_JAPAN ? 0x014E : 0x018D;  // (jp-3: the release's own text block)
      block_copy_7f2000(dp, &x, &y);
      car_blocks_7f2000(dp, &x, &y);
      car_block_7f2000(dp, &x, &y);
    } else {  // never run
      name_copy_7f2000(dp, &x, &y);
      car_blocks_7f2000(dp, &x, &y);
      y = g_release == TG3000_JAPAN ? 0x0160 : 0x019F;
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
        ticker_track(dp, tg3000_rom16(0x81CC15), tg3000_rom16(0x81CC31));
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
        ticker_track(dp, tg3000_rom16(0x81CC71), tg3000_rom16(0x81CC91));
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
  wr16((uint16_t)(c4 + 0x0018), rom16(tg3000_rom(0x81C0DC) + k));
  wr16((uint16_t)(c4 + 0x001A), rom16(tg3000_rom(0x81C0EE) + k));
  wr16((uint16_t)(c4 + 0x001C), rom16(tg3000_rom(0x81C100) + k));
  wr16((uint16_t)(c4 + 0x001E), rom16(tg3000_rom(0x81C112) + k));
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
  return rom16(tg3000_rom(0x80CE96) + (uint32_t)y);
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
  return sprite_group(dp, tg3000_rom(0x81BF40));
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
  wr16(dp + 0x14, rom16(tg3000_rom(0x81C216) + (uint32_t)(uint16_t)(choice << 1)));
  wr16(dp + 0x16, (uint16_t)(rd16(dp + 0xE8) + 0x0024));
  wr16(dp + 0x18, 0x00D0);
  sprite_group(dp, tg3000_rom(choice < 0x000E ? 0x81BE5A : 0x81BEAC));
  wr16(dp + 0x14, 0x0080);
  wr16(dp + 0x16, (uint16_t)(rd16(dp + 0xE8) + 0x0025));
  wr16(dp + 0x18, 0x00D0);
  sprite_group(dp, tg3000_rom(rd16(dp + 0x7C) < 0x000E ? 0x81BEFE : 0x81BF14));
  wr16((uint16_t)(rd16(dp + 0xC4) + 0x0150), rom16(tg3000_rom(0x81C254) + (uint32_t)(rd16(dp + 0x7C) & 0xFFFE)));
  const uint32_t t = (uint32_t)((rd16((uint16_t)(0x03A7 + rd16(dp + 0x94))) & 0x00FF) << 1);
  for(int k = 0; k < 2; k++) {  // D+$7C toward $81:C20E, D+$7E toward $81:C212 (never off)
    const uint16_t adr = k ? (uint16_t)(dp + 0x7E) : (uint16_t)(dp + 0x7C);
    const uint16_t v = rd16(adr), target = rom16(tg3000_rom(k ? 0x81C212 : 0x81C20E) + t);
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
  uint16_t h = rd16(dp + 0x4A), target = rom16(tg3000_rom(0x81C189) + line);
  if(h != target) wr16(dp + 0x4A, (uint16_t)((uint16_t)(h - target) & 0x8000 ? h + 2 : h - 2));
  uint16_t v = rd16(dp + 0x7A);
  target = rom16(tg3000_rom(0x81C195) + line);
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
  sprite_text_menu(dp, tg3000_rom(0x80CE91), (uint16_t)((uint16_t)(t << 8 | t >> 8) + rd16(dp + 0xE7)));
  static const uint16_t rows[5] = {0x1DAE, 0x27AE, 0x31AE, 0x3BAE, 0x45AE};
  const uint16_t right = g_release == TG3000_JAPAN ? 0x0010 : 0;  // (jp-3: its names 16 pixels to the right)
  for(int i = 0; i < 5; i++) {
    const uint16_t name = menu_bit_word(rd16((uint16_t)(0x039D + 2 * i + rd16(dp + 0x94))));
    wr16(dp + 0x14, 0x2154);
    sprite_text_menu(dp, 0x800000 | name, (uint16_t)(rows[i] + right + rd16(dp + 0xE7)));
  }
  const uint16_t c4 = rd16(dp + 0xC4), k = (uint16_t)((rd16(dp + 0x4C) >> 1) & 0xFFFE);
  wr16((uint16_t)(c4 + 0x0122), rom16(tg3000_rom(0x81C1A1) + (uint32_t)k));
  wr16((uint16_t)(c4 + 0x0124), rom16(tg3000_rom(0x81C1C5) + (uint32_t)k));
  wr16((uint16_t)(c4 + 0x0126), rom16(tg3000_rom(0x81C1D7) + (uint32_t)k));
  wr16((uint16_t)(c4 + 0x0128), rom16(tg3000_rom(0x81C1B3) + (uint32_t)k));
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
      bus_wr16(0x810000 | (uint16_t)(0x0122 + y), rom16(tg3000_rom(0x81C124) + (uint32_t)x));
      bus_wr16(0x810000 | (uint16_t)(0x0124 + y), rom16(tg3000_rom(0x81C136) + (uint32_t)x));
      bus_wr16(0x810000 | (uint16_t)(0x0126 + y), rom16(tg3000_rom(0x81C148) + (uint32_t)x));
      bus_wr16(0x810000 | (uint16_t)(0x0128 + y), rom16(tg3000_rom(0x81C112) + (uint32_t)x));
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
  wr8((uint16_t)(0x037E + x), rom8(tg3000_rom(0x81C16C) + (uint32_t)key));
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
  wr16(dp + 0xEC, tg3000_rom16(0x80C5E0));
  const uint32_t frame = tg3000_rom(0x8C8A95);
  decompress_near(dp, (uint8_t)(frame >> 16), (uint16_t)frame, 0x7F, (uint16_t)(rd16(dp + 0x5E) + 0x1000), &end);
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
  wr16(dp + 0x4A, rom16(tg3000_rom(0x81C193)));
  wr16(dp + 0x7A, rom16(tg3000_rom(0x81C19F)));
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
  for(uint16_t i = 0; i < 0x20; i++) wr8((uint16_t)(c4 + 0x0020 + i), rom8(tg3000_rom(0x989FCB) + i));
  menu_controls_sprites(dp);
  oam_finish_near(dp);
  static const uint16_t words[4][2] = {{0x0102, 0x0FFF}, {0x0104, 0x0042}, {0x0106, 0x14BF}, {0x0108, 0x0000}};
  for(int i = 0; i < 4; i++) wr16((uint16_t)(c4 + words[i][0]), words[i][1]);
  wr16((uint16_t)(c4 + 0x0122), rom16(tg3000_rom(0x81C1B1)));
  wr16((uint16_t)(c4 + 0x0124), rom16(tg3000_rom(0x81C1D5)));
  wr16((uint16_t)(c4 + 0x0126), rom16(tg3000_rom(0x81C1E7)));
  wr16((uint16_t)(c4 + 0x0128), rom16(tg3000_rom(0x81C1C3)));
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
  wr16(dp + 0xEC, tg3000_rom16(0x80C5E0));
  const uint32_t frame = tg3000_rom(0x9E8D11);
  decompress_near(dp, (uint8_t)(frame >> 16), (uint16_t)frame, 0x7F, (uint16_t)(rd16(dp + 0x5E) + 0x1000), &end);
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
  for(uint16_t i = 0; i < 0x20; i++) wr8((uint16_t)(c4 + 0x0020 + i), rom8(tg3000_rom(0x968000) + i));
  wr16(dp + 0x48, 0x001F);
  wr16(dp + 0x7A, rom16(tg3000_rom(0x81C054)));
  wr16(dp + 0x7C, rom16(tg3000_rom(0x81C096)));
  wr16(dp + 0x4A, rom16(tg3000_rom(0x81C0D8)));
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
  wr16((uint16_t)(c4 + 0x0122), rom16(tg3000_rom(0x81C132)));
  wr16((uint16_t)(c4 + 0x0124), rom16(tg3000_rom(0x81C144)));
  wr16((uint16_t)(c4 + 0x0126), rom16(tg3000_rom(0x81C156)));
  wr16((uint16_t)(c4 + 0x0128), rom16(tg3000_rom(0x81C120)));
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
  wr16((uint16_t)(c4 + 0x0018), rom16(tg3000_rom(0x81C0DC) + k));
  wr16((uint16_t)(c4 + 0x001A), rom16(tg3000_rom(0x81C0EE) + k));
  wr16((uint16_t)(c4 + 0x001C), rom16(tg3000_rom(0x81C100) + k));
  wr16((uint16_t)(c4 + 0x001E), rom16(tg3000_rom(0x81C112) + k));
  wr16(dp + 0x44, (uint16_t)(rd16(dp + 0x44) - 1));
  if(rd16(dp + 0x44) == 0xFFE0) wr16(dp + 0x44, 0x0020);
  wr8((uint16_t)(0x037E + rd16(dp + 0x40)), (rd16(dp + 0x44) & 0x8000) ? 0x00 : 0x5F);
  if(rd16(dp + 0x4C) == 0 && !(rd16(dp + 0x3E) & 0x8000)) {
    k = rd16(dp + 0x3E);
    wr16((uint16_t)(c4 + 0x0122), rom16(tg3000_rom(0x81C124) + k));
    wr16((uint16_t)(c4 + 0x0124), rom16(tg3000_rom(0x81C136) + k));
    wr16((uint16_t)(c4 + 0x0126), rom16(tg3000_rom(0x81C148) + k));
    wr16((uint16_t)(c4 + 0x0128), rom16(tg3000_rom(0x81C112) + k));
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
  name_entry_step(dp + 0x7A, rom16(tg3000_rom(0x81C016) + line));
  name_entry_step(dp + 0x7C, rom16(tg3000_rom(0x81C058) + line));
  const uint16_t h = rd16(dp + 0x4A), target = rom16(tg3000_rom(0x81C09A) + line);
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
  wr16(dp + 0xEC, tg3000_rom16(0x80C5E0));
  const uint32_t frame = tg3000_rom(0x9E8D6B), panel = tg3000_rom(0x8C8B54);
  decompress_near(dp, (uint8_t)(frame >> 16), (uint16_t)frame, 0x7F, (uint16_t)(rd16(dp + 0x5E) + 0x1000), &end);
  *len4000 = decompress_near(dp, 0x87, 0x898E, 0x7F, (uint16_t)(rd16(dp + 0x5E) + 0x4000), &end);
  *len2000 = decompress_near(dp, (uint8_t)(panel >> 16), (uint16_t)panel, 0x7F, (uint16_t)(rd16(dp + 0x5E) + 0x2000), &end);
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
  const uint32_t pal = tg3000_rom(0x9B8060);
  for(uint16_t i = 0; i < 0x20; i++) wr8((uint16_t)(c4 + 0x0020 + i), rom8(pal + i));
  for(uint16_t i = 0; i < 0x20; i++) wr8((uint16_t)(c4 + 0x0120 + i), rom8(pal + i));
  wr16((uint16_t)(c4 + 0x0146), 0x14BF);
  wr16((uint16_t)(c4 + 0x0148), 0x0000);
  const uint32_t k = (uint32_t)((rd16((uint16_t)(0x03A7 + rd16(dp + 0x94))) & 0x00FF) << 1);
  wr16(dp + 0x7C, rom16(tg3000_rom(0x81C20E) + k));
  wr16(dp + 0x7E, rom16(tg3000_rom(0x81C212) + k));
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
  for(uint16_t i = 0; i < 22; i++) wr8((uint16_t)(0x1B00 + i), rom8(tg3000_rom(0x81BF2A) + i));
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
  vram_queue_push_dp(dp, 0x0200, (uint16_t)(rd16((uint16_t)(dp + 0x5E)) + rom16(tg3000_rom(0x81BE08))), (uint16_t)(rd16((uint16_t)(dp + 0x5C)) + 0x0060));
  wr16((uint16_t)(dp + 0x4A), at4a);
  wr16((uint16_t)(dp + 0x48), at48);
  menu_choice_redraw(dp);
  champ_queue_wait(dp);
  menu_choice_done(dp);
}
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

// $80:BF0F on: a player's half. Returns in task 2 once both are released at $80:D17C; task 1
// then runs the race's start alone.
static void champ_task(uint16_t dp) {
  uint16_t end;
  champ_records(dp);
  const uint16_t at = rd16((uint16_t)(dp + 0x5C));
  queue_unpacked_upload(dp, 0x87, 0x8190, (uint16_t)(at + 0x3000), &end);
  queue_unpacked_upload(dp, 0x90, 0xC320, (uint16_t)(at + 0x3500), &end);
  queue_unpacked_upload(dp, 0x87, 0x86BE, (uint16_t)(at + 0x3540), &end);
  const uint32_t gfx = tg3000_rom(0x8F83CC);
  queue_unpacked_upload(dp, (uint8_t)(gfx >> 16), (uint16_t)gfx, (uint16_t)(at + 0x1000), &end);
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
    split_screen_setup((uint16_t)(tg3000_rom16(0x80BF0C) + 2), 0x81);  // (the JSR's return)
    platform_task_split(champ_task);
    champ_task(DP);
  } else {  // $80:BE32
    champ_setup_fresh();
    split_screen_setup((uint16_t)(tg3000_rom16(0x80BEBB) + 2), 0x81);  // (the JSR's return)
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
  vram_queue_push_dp(dp, 0x0200, (uint16_t)(rd16((uint16_t)(dp + 0x5E)) + rom16(tg3000_rom(0x81BDF8))), (uint16_t)(rd16((uint16_t)(dp + 0x5C)) + 0x0060));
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
    vram_queue_push_dp(dp, 0x0200, (uint16_t)(rd16((uint16_t)(dp + 0x5E)) + rom16(tg3000_rom(0x81BDF8) + (uint32_t)x)),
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
  vram_queue_push_dp(dp, 0x0200, (uint16_t)(rd16((uint16_t)(dp + 0x5E)) + rom16(tg3000_rom(0x81BE08))), (uint16_t)(rd16((uint16_t)(dp + 0x5C)) + 0x0060));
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
  if(g_release == TG3000_JAPAN) {  // jp-3: the cursor on the fourth line, the bar at its key
    wr16((uint16_t)(dp + 0x48), 0x0003);
    wr16((uint16_t)(dp + 0x4A), rom16(tg3000_rom(0x81BE10)));
  } else {
    wr16((uint16_t)(dp + 0x48), 0);
    wr16((uint16_t)(dp + 0x4A), 0);
  }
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
  wr16((uint16_t)(c4 + 0x0122), rom16(tg3000_rom(0x81BE1A) + k));
  wr16((uint16_t)(c4 + 0x0124), rom16(tg3000_rom(0x81BE3A) + k));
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
  switch((uint16_t)tg3000_rom_us(0x8A0000 | word)) {  // (the word is the release's)
    case 0xA4FB: return tg3000_rom16(0x8ACBD2);
    case 0xA502: return tg3000_rom16(0x8ACCEB);
    case 0xB0D3: return tg3000_rom16(0x8ACC83);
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
  // jp-3: the Japanese release (JP $8A:B219) types the password on the menu's own screen: no
  // password screen opened, nor closed after
  const bool japan = g_release == TG3000_JAPAN;
  wipe_columns();
  if(!japan) password_screen_open();
  bool carry;
  password_entry(&carry);
  if(menu_password_back()) {
    if(!japan) password_screen_close();
  } else {
    wipe_columns();
  }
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
  switch((uint16_t)tg3000_rom_us(0x8A0000 | word)) {  // (the word is the release's)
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
  switch((uint16_t)tg3000_rom_us(0x8A0000 | word)) {  // (the word is the release's)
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
  video_load_screen_long(tg3000_rom(0x8AC4B0));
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
  wr16(0x0008, tg3000_rom16(0x80FC5F));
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
  menus_flags_init(tg3000_rom(0x8ACAB0));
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
    menu_run(tg3000_rom16(0x8ACBA7));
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
  video_load_screen_long(tg3000_rom(0x8AC4B0));
  clear_vram();
  menu_gfx_load(DP);
  (void)menu_bg_gfx_load(DP);
  objects_clear_all();
  clear_tilemap_7f();
  wr16(0x0008, tg3000_rom16(0x80FC5F));
  wr16(DP + 0x8E, (uint16_t)(rd16(DP + 0x8E) + 1));
  wr16(DP + 0x3E, 0x0000);
  wr16(DP + 0x40, 0x001F);
  wr16(DP + 0x3C, 0x000E);
  wr16(DP + 0x68, 0);
  wr16(DP + 0x86, 0x0001);
  text_print_centered(tg3000_rom(0x8AC421));
  wr16(DP + 0x3C, (uint16_t)(rd16(DP + 0x3C) + 3));
  text_print_centered(tg3000_rom(0x8AC433));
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
