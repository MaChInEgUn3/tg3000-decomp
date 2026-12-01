// SPDX-License-Identifier: GPL-3.0-or-later
// The game's ending: $8A:D017, run after the last track of the last system (top_after_title's
// $0444 = $FF), and the routines it calls. Its first pieces (two-race-61): the small routines that
// call nothing. The ending itself is still a trap (src/boot.c, game_ending).
#include "ending.h"

#include "platform.h"
#include "tg3000.h"

// TG3000_ROUTINE($8A:D12E) ending_column_draw
// Once D+$74 is $20: D+$74 = $21, then 17 tilemap words down a column from VRAM $298C (32 words
// apart: D+$70 steps by $20), each $8A:F5E6's next word with $0A00 (palette 2).
void ending_column_draw(void) {
  if(rd16(DP + 0x74) != 0x0020) return;
  wr16(DP + 0x74, 0x0021);
  wr16(DP + 0x70, 0x298C);
  uint16_t y = 0;
  for(int i = 0; i < 17; i++) {  // X from $10 down to -1 (BPL)
    video_write_vram_word(rd16(DP + 0x70), (uint16_t)(rom16(0x8AF5E6 + (uint32_t)y) | 0x0A00));
    y = (uint16_t)(y + 2);
    wr16(DP + 0x70, (uint16_t)(rd16(DP + 0x70) + 0x0020));
  }
}

// TG3000_ROUTINE($8A:D454) ending_sprites_place
// 24 sprite slots from the first: $0502 + 2n = 1, $0802 + 2n = $8A:F6FA's word n with $0F00.
void ending_sprites_place(void) {
  for(uint32_t x = 0; x < 2 * 0x18; x += 2) {
    wr16(0x0502 + x, 0x0001);
    wr16(0x0802 + x, (uint16_t)(rom16(0x8AF6FA + x) | 0x0F00));
  }
}

// TG3000_ROUTINE($8A:D6A0) ending_bg1_scroll
// (TG3000_ROUTINE($8A:D6BB) is the same bytes.) BG1's horizontal scroll = D+$3E >> 4 (two byte
// writes, low then high); the fixed colour ($2132) = $E0 | D+$5E's low 5 bits (all three colours).
void ending_bg1_scroll(void) {
  video_set_bg1_hofs((uint16_t)(rd16(DP + 0x3E) >> 4));
  video_set_fixed_color((uint8_t)((rd8(DP + 0x5E) & 0x1F) | 0xE0));
}

// TG3000_ROUTINE($8A:D6D6) ending_bg1_scroll_clear
// BG1's horizontal scroll 0; the fixed colour = $E0 | (D+$88's low byte >> 2, 5 bits).
void ending_bg1_scroll_clear(void) {
  video_set_bg1_hofs(0);
  video_set_fixed_color((uint8_t)(((rd8(DP + 0x88) >> 2) & 0x1F) | 0xE0));
}

// TG3000_ROUTINE($8A:D799) ending_shift_right
// A shifted right Y times (Y = 0: A as it is).
uint16_t ending_shift_right(uint16_t a, uint16_t y) {
  for(; y != 0; y--) a = (uint16_t)(a >> 1);
  return a;
}

// TG3000_ROUTINE($8A:D873) ending_text_at
// The text's tilemap offset: D+$3A is doubled in place (ASL), then X = D+$3C * 64 + D+$3A.
uint16_t ending_text_at(void) {
  wr16(DP + 0x3A, (uint16_t)(rd16(DP + 0x3A) << 1));
  return (uint16_t)((uint16_t)(rd16(DP + 0x3C) << 6) + rd16(DP + 0x3A));
}

// TG3000_ROUTINE($8A:D884) ending_text_box
// Sprite 0 of the box: x = D+$36 * 8 ($0600), y = D+$38 * 8 - 1 ($0700), tile $3202 ($0800).
void ending_text_box(void) {
  wr16(0x0600, (uint16_t)(rd16(DP + 0x36) << 3));
  wr16(0x0700, (uint16_t)((uint16_t)(rd16(DP + 0x38) << 3) - 1));
  wr16(0x0800, 0x3202);
}

// TG3000_ROUTINE($8A:D89C) ending_blink
// D+$50 counts frames; every eighth D+$4C steps and $0500 = 0 (both of the original's branches
// clear it). Returns A as the original leaves it.
uint16_t ending_blink(void) {
  wr16(DP + 0x50, (uint16_t)(rd16(DP + 0x50) + 1));
  const uint16_t f = (uint16_t)(rd16(DP + 0x50) & 0x0007);
  if(f != 0) return f;
  wr16(DP + 0x4C, (uint16_t)(rd16(DP + 0x4C) + 1));
  const uint16_t odd = (uint16_t)(rd16(DP + 0x4C) & 0x0001);
  wr16(0x0500, 0);
  return odd;  // (odd: STZ, A the AND's 1; even: LDA #0)
}

// TG3000_ROUTINE($8A:DB30) ending_rows_shift
// 16 rows of three bytes at $0D01: each takes the next row's first word ($0D04 + 3n to $0D01 + 3n,
// a 16-bit copy, rows in order).
void ending_rows_shift(void) {
  for(uint32_t x = 0; x < 3 * 16; x += 3) wr16(0x0D01 + x, rd16(0x0D04 + x));
}
