// SPDX-License-Identifier: GPL-3.0-or-later
// The game's ending: $8A:D017, run after the last track of the last system (top_after_title's
// $0444 = $FF), and the routines it calls. Its first pieces (two-race-61): the small routines that
// call nothing. The ending itself is still a trap (src/boot.c, game_ending).
#include "ending.h"

#include <stddef.h>

#include "decompress.h"
#include "frame.h"
#include "misc.h"
#include "platform.h"
#include "sound.h"
#include "rng.h"
#include "sprites.h"
#include "video_dma.h"
#include "util.h"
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
    video_write_vram_word(rd16(DP + 0x70), (uint16_t)(rom16(tg3000_rom(0x8AF5E6) + (uint32_t)y) | 0x0A00));
    y = (uint16_t)(y + 2);
    wr16(DP + 0x70, (uint16_t)(rd16(DP + 0x70) + 0x0020));
  }
}

// TG3000_ROUTINE($8A:D454) ending_sprites_place
// 24 sprite slots from the first: $0502 + 2n = 1, $0802 + 2n = $8A:F6FA's word n with $0F00.
void ending_sprites_place(void) {
  for(uint32_t x = 0; x < 2 * 0x18; x += 2) {
    wr16(0x0502 + x, 0x0001);
    wr16(0x0802 + x, (uint16_t)(rom16(tg3000_rom(0x8AF6FA) + x) | 0x0F00));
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

// $8A:D327 / $8A:D368 (two-race-62): a text column at the VRAM word D+`at` (kept): 8 blank tiles down
// the column (32 words apart), then 17 tiles from the long pointer DB:D+`ptr`, every $1C bytes.
static void ending_text_column(uint16_t at, uint16_t ptr) {
  const uint16_t saved = rd16(DP + at);
  for(int i = 0; i < 8; i++) {
    video_write_vram_word(rd16(DP + at), 0);
    wr16(DP + at, (uint16_t)(rd16(DP + at) + 0x0020));
  }
  uint16_t y = 0;
  for(int i = 0; i < 17; i++) {
    video_write_vram_word(rd16(DP + at), bus_rd16(0x8A0000 + (uint32_t)rd16(DP + ptr) + y));  // (LDA (dp),Y: DB $8A)
    y = (uint16_t)(y + 0x001C);
    wr16(DP + at, (uint16_t)(rd16(DP + at) + 0x0020));
  }
  wr16(DP + at, saved);
}
// TG3000_ROUTINE($8A:D327) ending_text_column_a
void ending_text_column_a(void) { ending_text_column(0x64, 0x66); }
// TG3000_ROUTINE($8A:D368) ending_text_column_b
void ending_text_column_b(void) { ending_text_column(0x68, 0x6A); }

// TG3000_ROUTINE($8A:D46F) ending_sprites_xy
// The 24 slots' places, three rows of 8: x = D+$5A, +$10 per slot, the same for the three rows
// ($0602/$0612/$0622 + 2n); y = D+$5C >> 4 for the first row, +$10 and +$20 for the next two.
void ending_sprites_xy(void) {
  uint16_t a = rd16(DP + 0x5A);
  for(uint32_t x = 0; x < 16; x += 2) {
    wr16(0x0602 + x, a);
    wr16(0x0612 + x, a);
    wr16(0x0622 + x, a);
    a = (uint16_t)(a + 0x0010);
  }
  for(uint32_t x = 0; x < 16; x += 2) {
    const uint16_t y = (uint16_t)(rd16(DP + 0x5C) >> 4);
    wr16(0x0702 + x, y);
    wr16(0x0712 + x, (uint16_t)(y + 0x0010));
    wr16(0x0722 + x, (uint16_t)(y + 0x0020));
  }
}

// TG3000_ROUTINE($8A:D809) ending_stars_move
// 30 stars in each of three tables ($0632, $066E, $06AA + 2n, from the last), each moved by D+$34,
// D+$34 - 1 and D+$34 - 2 (a byte: & $FF); D+$34 is the same after.
void ending_stars_move(void) {
  for(int32_t x = 0x3A; x >= 0; x -= 2) {
    const uint16_t step = rd16(DP + 0x34);
    wr16(0x0632 + (uint32_t)x, (uint16_t)((rd16(0x0632 + (uint32_t)x) + step) & 0x00FF));
    wr16(0x066E + (uint32_t)x, (uint16_t)((rd16(0x066E + (uint32_t)x) + (uint16_t)(step - 1)) & 0x00FF));
    wr16(0x06AA + (uint32_t)x, (uint16_t)((rd16(0x06AA + (uint32_t)x) + (uint16_t)(step - 2)) & 0x00FF));
  }
}

// TG3000_ROUTINE($8A:DA73) ending_screen_setup
// The credits' screen: BG mode 3, the screen settings 0, BG1's map at $1000 and BG2's at $1800 (VRAM
// words), the tiles ($210B = $02: BG1's at $2000, BG2's at 0), BG1 and BG2 on the main screen, nothing
// on the sub screen, no colour math.
void ending_screen_setup(void) {
  video_set_bg_mode(0x03);
  video_set_screen_init(0x00);
  video_set_bg_map(1, 0x10);
  video_set_bg_map(2, 0x18);
  video_set_bg_tiles(0, 0x02);
  video_set_main_screen(0x03);
  video_set_sub_screen(0x00);
  video_set_color_math(0x00);
}

// TG3000_ROUTINE($8A:DA9C) ending_text_char
// One character (A's low byte) of the credits at the VRAM word D+$76, then D+$76 + 1. A space ($20)
// draws nothing; a letter draws two tiles one above the other, from $81:CCD9 + (c - 'A') * 4 (a
// 16-bit index: other characters reach below the table), with D+$86 and $2000 (priority). Returns X.
uint16_t ending_text_char(uint16_t a, uint16_t x) {
  const uint16_t c = (uint16_t)(a & 0x00FF);
  if(c != 0x0020) {
    x = (uint16_t)((uint16_t)(c - 0x0041) << 2);
    video_write_vram_word(rd16(DP + 0x76), (uint16_t)(bus_rd16(tg3000_rom(0x81CCD9) + (uint32_t)x) | rd16(DP + 0x86) | 0x2000));
    video_write_vram_word((uint16_t)(rd16(DP + 0x76) + 0x0020),
                          (uint16_t)(bus_rd16(tg3000_rom(0x81CCDB) + (uint32_t)x) | rd16(DP + 0x86) | 0x2000));
  }
  wr16(DP + 0x76, (uint16_t)(rd16(DP + 0x76) + 1));
  return x;
}

// TG3000_ROUTINE($8A:DAF1) ending_rows_init
// The row table at $0D00 (three bytes a row): $0D00 = 1, sixteen rows' first byte ($0D03 + 3n) = $10,
// $0D33 = 0.
void ending_rows_init(void) {
  wr8(0x0D00, 0x01);
  for(uint32_t n = 0; n < 16; n++) wr8(0x0D03 + 3 * n, 0x10);
  wr8(0x0D33, 0x00);
}

// TG3000_ROUTINE($8A:D240) ending_rows_rotate
// Every fourth frame (D+$6E counts them): the 16 words at $0D00 move up one ($0D1E, the last, comes
// round to $0D00). Returns A as the original leaves it.
uint16_t ending_rows_rotate(void) {
  wr16(DP + 0x6E, (uint16_t)(rd16(DP + 0x6E) + 1));
  const uint16_t q = (uint16_t)(rd16(DP + 0x6E) & 0x0003);
  if(q != 0) return q;
  const uint16_t last = rd16(0x0D1E);
  for(int32_t x = 0x1C; x >= 0; x -= 2) wr16(0x0D02 + (uint32_t)x, rd16(0x0D00 + (uint32_t)x));
  wr16(0x0D00, last);
  return last;
}

// TG3000_ROUTINE($8A:D3A9) ending_ship_setup
// The two sprite rows of 14 and 13 slots ($0502 and $051E + 2n): visible, tiles $2004 and $6004 (the
// second flipped); x = D+$60 >> 2 and D+$62 >> 2; y from 0 by $10, the first slot of each $B8. Then the
// two text columns' places from D+$60 and D+$62 (>> 5 after - $100 and - $210): VRAM words D+$64 =
// $200A + t, D+$68 = $2011 + u, and their text pointers D+$66 = $F74A + 2t, D+$6A = $F758 + 2u.
// Returns A (the last sum) for the caller's flags.
uint16_t ending_ship_setup(void) {
  for(int32_t x = 0x18; x >= 0; x -= 2) {
    wr16(0x0502 + (uint32_t)x, 0x0001);
    wr16(0x051E + (uint32_t)x, 0x0001);
    wr16(0x0802 + (uint32_t)x, 0x2004);
    wr16(0x081E + (uint32_t)x, 0x6004);
  }
  const uint16_t xa = (uint16_t)(rd16(DP + 0x60) >> 2);
  for(int32_t x = 0x1A; x >= 0; x -= 2) wr16(0x0602 + (uint32_t)x, xa);
  const uint16_t xb = (uint16_t)(rd16(DP + 0x62) >> 2);
  for(int32_t x = 0x18; x >= 0; x -= 2) wr16(0x061E + (uint32_t)x, xb);
  uint16_t y = 0;
  for(int32_t x = 0x18; x >= 0; x -= 2) {
    wr16(0x0702 + (uint32_t)x, y);
    wr16(0x071E + (uint32_t)x, y);
    y = (uint16_t)(y + 0x0010);
  }
  wr16(0x0702, (uint16_t)(y - 0x0018));
  wr16(0x071E, (uint16_t)(y - 0x0018));
  const uint16_t t = (uint16_t)((uint16_t)(rd16(DP + 0x60) - 0x0100) >> 5);
  wr16(DP + 0x64, (uint16_t)(t + 0x200A));
  wr16(DP + 0x66, (uint16_t)((uint16_t)(t << 1) + tg3000_rom16(0x8AF74A)));
  const uint16_t u = (uint16_t)((uint16_t)(rd16(DP + 0x62) - 0x0210) >> 5);
  wr16(DP + 0x68, (uint16_t)(u + 0x2011));
  wr16(DP + 0x6A, (uint16_t)((uint16_t)(u << 1) + tg3000_rom16(0x8AF758)));
  return rd16(DP + 0x6A);
}

// TG3000_ROUTINE($8A:D52D) ending_block_draw
// A block of 4 rows of 8 tiles at the VRAM word `at` (kept in D+$70), rows 32 words apart, the tiles
// $8A:F5E6's 32 words in order with $0A00.
void ending_block_draw(uint16_t at) {
  wr16(DP + 0x70, at);
  uint32_t x = 0;
  for(uint16_t row = 0; row < 4; row++)
    for(uint16_t i = 0; i < 8; i++, x += 2)
      video_write_vram_word((uint16_t)(at + 0x20 * row + i), (uint16_t)(rom16(tg3000_rom(0x8AF5E6) + x) | 0x0A00));
}

// TG3000_ROUTINE($8A:D63A) ending_state_step
// The ending's state, one step a frame: a pause while D+$40 counts down, else the state's handler
// (JMP (D+$44)). The handlers are the ending's, in its own code:
// - $D644: the scene scrolls (D+$3E + D+$48); past $1B00, every 8th frame D+$48 slows by 1, and at 0
//   the next state, $D67D, with sprite 4 placed at ($128, $F0), hidden, tile 1;
// - $D67D: D+$74 counts; sprite 4 glides to x $60 and, every other frame, to y $64;
// - $D260 (in $8A:D240's code): D+$5C - 8;
// - $D436 (in $8A:D3A9's): the two ship rows apart by 2 (D+$60 - 2, D+$62 + 2), D+$88 - 1; after
//   D+$46 frames, $D44A;
// - $D44A: D+$88's low byte down to 0.
void ending_state_step(void) {
  if(rd16(DP + 0x40) != 0) {
    wr16(DP + 0x40, (uint16_t)(rd16(DP + 0x40) - 1));
    return;
  }
  switch((uint16_t)tg3000_rom_us(0x8A0000 | rd16(DP + 0x44))) {  // (the word is the release's)
  case 0xD644:
    wr16(DP + 0x3E, (uint16_t)(rd16(DP + 0x3E) + rd16(DP + 0x48)));
    if((uint16_t)(rd16(DP + 0x3E) - 0x1B00) & 0x8000) return;  // (CMP, BMI)
    wr16(DP + 0x4A, (uint16_t)(rd16(DP + 0x4A) + 1));
    if(rd16(DP + 0x4A) & 0x0007) return;
    wr16(DP + 0x48, (uint16_t)(rd16(DP + 0x48) - 1));
    if(rd16(DP + 0x48) != 0) return;
    wr16(DP + 0x44, tg3000_rom16(0x8AD67D));
    wr16(0x0610, 0x0128);
    wr16(0x0710, 0x00F0);
    wr16(0x0510, 0xFFFF);
    wr16(0x0810, 0x0001);
    return;
  case 0xD67D:
    wr16(DP + 0x74, (uint16_t)(rd16(DP + 0x74) + 1));
    if(rd16(0x0610) != 0x0060) wr16(0x0610, (uint16_t)(rd16(0x0610) - 1));
    wr16(DP + 0x4A, (uint16_t)(rd16(DP + 0x4A) + 1));
    if(rd16(DP + 0x4A) & 0x0001) return;
    if(rd16(0x0710) != 0x0064) wr16(0x0710, (uint16_t)(rd16(0x0710) - 1));
    return;
  case 0xD260:
    wr16(DP + 0x5C, (uint16_t)(rd16(DP + 0x5C) - 8));
    return;
  case 0xD436:
    wr16(DP + 0x60, (uint16_t)(rd16(DP + 0x60) - 2));
    wr16(DP + 0x62, (uint16_t)(rd16(DP + 0x62) + 2));
    wr16(DP + 0x88, (uint16_t)(rd16(DP + 0x88) - 1));
    wr16(DP + 0x46, (uint16_t)(rd16(DP + 0x46) - 1));
    if(rd16(DP + 0x46) == 0) wr16(DP + 0x44, tg3000_rom16(0x8AD44A));
    return;
  case 0xD44A:
    if(rd16(DP + 0x88) & 0x00FF) wr16(DP + 0x88, (uint16_t)(rd16(DP + 0x88) - 1));
    return;
  default:
    tg3000_unported("$8A:D641: the ending's state, a handler past the five it has");
    return;
  }
}

// TG3000_ROUTINE($8A:D120) ending_difficulty
// The difficulty ($03DC bits 8-9) as 0-2 (through ending_shift_right, Y = 8).
uint16_t ending_difficulty(void) { return ending_shift_right((uint16_t)(rd16(0x03DC) & 0x0300), 8); }

// TG3000_ROUTINE($8A:D232) ending_palette_upload
// The 32 bytes at $0D00 (bank $81: low WRAM) to CGRAM from colour $20.
void ending_palette_upload(void) { upload_cgram_now(0x20, 0x81, 0x0D00, 0x0020); }

// TG3000_ROUTINE($8A:D4AC) ending_scene2_setup
// The second scene: D+$3E = 0, BG mode $39; VRAM $2800 ($400 words) and $2000 ($200) filled with
// $0026; three rows of 16 tiles from $8A:F4E6 at $2000, $2020 and $2040; then three blocks
// (ending_block_draw) at $2865, $28E5 and $2965.
void ending_scene2_setup(void) {
  wr16(DP + 0x3E, 0);
  video_set_bg_mode(0x39);
  for(uint16_t i = 0; i < 0x0400; i++) video_write_vram_word((uint16_t)(0x2800 + i), 0x0026);
  for(uint16_t i = 0; i < 0x0200; i++) video_write_vram_word((uint16_t)(0x2000 + i), 0x0026);
  uint32_t x = 0;
  for(uint16_t row = 0; row < 3; row++)
    for(uint16_t i = 0; i < 16; i++, x += 2) video_write_vram_word((uint16_t)(0x2000 + 0x20 * row + i), rom16(tg3000_rom(0x8AF4E6) + x));
  ending_block_draw(0x2865);
  ending_block_draw(0x28E5);
  ending_block_draw(0x2965);
}

// TG3000_ROUTINE($8A:D7A3) ending_stars_init
// The 31 stars of each of the three tables ($0632, $066E, $06AA + 2n): hidden ($0532 + .. = $FFFF),
// tile 0 ($0832 + ..), y = 7n ($0732 + ..), x from rng_next (D+$10), one draw per table in turn.
void ending_stars_init(void) {
  uint16_t y = 0;
  for(uint32_t x = 0; x != 0x3E; x += 2) {
    wr16(0x0532 + x, 0xFFFF);
    wr16(0x056E + x, 0xFFFF);
    wr16(0x05AA + x, 0xFFFF);
    wr16(0x0832 + x, 0);
    wr16(0x086E + x, 0);
    wr16(0x08AA + x, 0);
    wr16(0x0732 + x, y);
    wr16(0x076E + x, y);
    wr16(0x07AA + x, y);
    wr16(0x0632 + x, rng_next(DP + 0x10, NULL));
    wr16(0x066E + x, rng_next(DP + 0x10, NULL));
    wr16(0x06AA + x, rng_next(DP + 0x10, NULL));
    y = (uint16_t)(y + 7);
  }
}

// TG3000_ROUTINE($8A:D83F) ending_text_put
// One character (A's low byte) into the text map at $7F:0000: at the text position (D+$36, D+$38,
// through ending_text_at), the tile $8A:CB31's word (c - $20) with $3100; then the position steps
// right, D+$50 = 0, $0500 = 0, and the box sprite follows (ending_text_box). X, Y and P are kept.
void ending_text_put(uint16_t a) {
  const uint16_t c = (uint16_t)(a & 0x00FF);
  wr16(DP + 0x3A, rd16(DP + 0x36));
  wr16(DP + 0x3C, rd16(DP + 0x38));
  const uint16_t x = ending_text_at();
  const uint16_t y = (uint16_t)((uint16_t)(c - 0x0020) << 1);
  // jp-13: the USA's $8A:CB31 is also vs_put_char's table; the Japanese release has two, the ending's
  // (its own font's tiles) at $8A:C7D2 (JP $8A:D688) and vs_put_char's at $8A:C992, so no map gives this one
  const uint32_t tiles = g_release == TG3000_JAPAN ? 0x8AC7D2 : tg3000_rom(0x8ACB31);
  wr16(0x10000 + (uint32_t)x, (uint16_t)(rom16(tiles + (uint32_t)y) | 0x3100));
  wr16(DP + 0x36, (uint16_t)(rd16(DP + 0x36) + 1));
  wr16(DP + 0x50, 0);
  wr16(0x0500, 0);
  ending_text_box();
}

// TG3000_ROUTINE($8A:D9FD) ending_text_line
// One line of the credits from the text pointer D+$80 (bank $8A), centred on 32 columns from D+$76:
// its letters are counted, "*" and a digit set the palette (D+$86 = digit << 10) and "!" sets D+$84 =
// $40 (never run); both move the pointer on past them. Odd lengths set $0D2E = 0, even $FFFC (a half
// column). D+$7A = 16 - length / 2 moves D+$76 on; then each letter is drawn (ending_text_char) and
// the pointer ends past the line's 0. Returns X (the last letter's).
uint16_t ending_text_line(uint16_t x) {
  wr16(DP + 0x7A, 0x0010);
  uint16_t y = 0;
  for(;;) {
    const uint16_t c = bus_rd8(0x8A0000 + (uint32_t)rd16(DP + 0x80) + y);  // (past $FFFF: bank $8B)
    if(c == 0) break;
    if(c == 0x0021) {  // (never run)
      wr16(DP + 0x84, 0x0040);
      wr16(DP + 0x80, (uint16_t)(rd16(DP + 0x80) + 1));
      continue;
    }
    if(c == 0x002A) {
      wr16(DP + 0x80, (uint16_t)(rd16(DP + 0x80) + 1));
      const uint16_t d = bus_rd8(0x8A0000 + (uint32_t)rd16(DP + 0x80) + y);
      wr16(DP + 0x86, (uint16_t)((uint16_t)(d - 0x0030) << 10));
      wr16(DP + 0x80, (uint16_t)(rd16(DP + 0x80) + 1));
      continue;
    }
    y++;
  }
  wr16(0x0D2E, (y & 1) ? 0x0000 : 0xFFFC);
  wr16(DP + 0x7E, (uint16_t)(y >> 1));
  wr16(DP + 0x7A, (uint16_t)(rd16(DP + 0x7A) - rd16(DP + 0x7E)));
  wr16(DP + 0x76, (uint16_t)(rd16(DP + 0x7A) + rd16(DP + 0x76)));
  for(;;) {
    const uint16_t c = bus_rd8(0x8A0000 + (uint32_t)rd16(DP + 0x80));
    if(c == 0) break;
    x = ending_text_char(c, x);
    wr16(DP + 0x80, (uint16_t)(rd16(DP + 0x80) + 1));
  }
  wr16(DP + 0x80, (uint16_t)(rd16(DP + 0x80) + 1));
  return x;
}

// TG3000_ROUTINE($8A:DAD4) ending_hdma_setup
// The row table (ending_rows_init), then HDMA channel 7 on it: mode 2 (a word, written twice) into
// $210F (BG2's horizontal scroll), from $81:0D00.
void ending_hdma_setup(void) {
  ending_rows_init();
  dma_hdma_setup(7, 0x02, 0x0F, 0x810D00);
}

// The ending's per-frame work, called from its NMI targets ($80:FCAD, $80:FCCB, $80:FCE9; D = $0100,
// DB $8A). The first scene's, the second's (the ship's sprites placed), the third's (the text columns).
// TG3000_ROUTINE($8A:D0CC) ending_frame_a (long)
void ending_frame_a(void) {
  ending_bg1_scroll();
  upload_7f_to_3000();
  ending_palette_upload();
  ending_column_draw();
  (void)oam_from_objects();
  (void)ending_blink();
  ending_stars_move();
  ending_state_step();
  (void)ending_rows_rotate();
}
// TG3000_ROUTINE($8A:D0E9) ending_frame_b (long)
void ending_frame_b(void) {
  ending_bg1_scroll();  // ($8A:D6BB: the same bytes as $8A:D6A0)
  upload_7f_to_3000();
  ending_palette_upload();
  (void)ending_blink();
  ending_stars_move();
  ending_state_step();
  ending_sprites_xy();
  (void)oam_from_objects();
  (void)ending_rows_rotate();
}
// TG3000_ROUTINE($8A:D106) ending_frame_c (long)
void ending_frame_c(void) {
  ending_bg1_scroll_clear();
  upload_7f_to_3000();
  ending_text_column_a();
  ending_text_column_b();
  (void)ending_blink();
  ending_state_step();
  (void)oam_from_objects();
  (void)ending_ship_setup();
}

// TG3000_ROUTINE($84:A4D4) sound_load_waiting
// (two-race-66, from its bytes) A sound set loaded with the $03E0 handshake: $03E0 = $FFFF and its
// wait, the set (sound_load_menu), $03E0 = 1. (The ending's and the top loop's credits.)
void sound_load_waiting(uint16_t set) {
  wr16(0x03E0, 0xFFFF);
  (void)wait_03e0();
  sound_load_menu(DP, set);
  wr16(0x03E0, 0x0001);
}

// TG3000_ROUTINE($8A:D161) ending_script_choose
// The text script by the difficulty (ending_difficulty): 0 $FC75, 1 $FD69, 2 $FEC7 (bank $8A) into
// D+$52; 3 leaves it. (0 and 1 were incbin: the TAS plays the hard level.)
// jp-13: the Japanese scripts are other text, of other lengths: their places ($FAA5, $FB7C, $FC80, JP
// $8A:CFA4-$8A:CFB2) are taken as they are, since no decoded code names the first two to map them.
void ending_script_choose(void) {
  static const uint16_t scripts[3] = {0xFC75, 0xFD69, 0xFEC7};
  static const uint16_t scripts_jp[3] = {0xFAA5, 0xFB7C, 0xFC80};
  const uint16_t d = ending_difficulty();
  if(d < 3) wr16(DP + 0x52, g_release == TG3000_JAPAN ? scripts_jp[d] : tg3000_rom16(0x8A0000 | scripts[d]));
}

// TG3000_ROUTINE($8A:D186) ending_scene1
// The first scene (the script's $ to $D186): a fade-out; BG1, BG3 and sprites on the main screen;
// colour math ($2130 = 2, $2131 = $30); the row palette $8A:F5C6 to $0D00; a pause of $C8 frames
// (D+$40), then the state $D260 (D+$44); the sprites' place ($52, $AA0); the NMI back to nmi_tail
// ($8934) for 2 frames; the text at (2, $14); the graphics ($8A:F1E8 to VRAM $4000, $89:FAA9 to $1000,
// $9F:F422 to $6000) and two palettes; the second scene's tiles (ending_scene2_setup) and sprites
// (ending_sprites_place); the text map cleared; the NMI to $80:FCCB; a frame; a fade-in.
void ending_scene1(void) {
  fade_out_wait();
  video_set_main_screen(0x15);
  video_set_color_math_control(0x02);
  video_set_color_math(0x30);
  for(uint32_t x = 0; x < 0x20; x += 2) wr16(0x0D00 + x, rom16(tg3000_rom(0x8AF5C6) + x));
  wr16(DP + 0x40, 0x00C8);
  wr16(DP + 0x44, tg3000_rom16(0x8AD260));
  wr16(DP + 0x5A, 0x0052);
  wr16(DP + 0x5C, 0x0AA0);
  wr16(0x0008, tg3000_rom16(0x808934));
  (void)wait_frames(2);
  wr16(DP + 0x36, 0x0002);
  wr16(DP + 0x38, 0x0014);
  const uint32_t gfx0 = tg3000_rom(0x8AF1E8), gfx1 = tg3000_rom(0x89FAA9), pal0 = tg3000_rom(0x8AF5A6), pal1 = tg3000_rom(0x8AF626);
  (void)decompress_to_vram(DP, (uint8_t)(gfx0 >> 16), (uint16_t)gfx0, 0x4000);
  (void)decompress_to_vram(DP, (uint8_t)(gfx1 >> 16), (uint16_t)gfx1, 0x1000);
  upload_cgram_now(0x00, (uint8_t)(pal0 >> 16), (uint16_t)pal0, 0x0020);
  (void)decompress_to_vram(DP, 0x9F, 0xF422, 0x6000);
  upload_cgram_now(0xF0, (uint8_t)(pal1 >> 16), (uint16_t)pal1, 0x0020);
  ending_scene2_setup();
  ending_sprites_place();
  clear_tilemap_7f();
  wr16(0x0008, tg3000_rom16(0x80FCCB));
  (void)wait_frames(1);
  fade_in_start();
}

// TG3000_ROUTINE($8A:D269) ending_scene2
// The second scene (the script's $ to $D269; the hard level only, never run on the bench): a
// fade-out; the NMI to nmi_tail for 2 frames; objects_clear_all; the ship's graphics ($8A:E7F0 to VRAM
// $4000, twice, and $8A:F3F0 to $0040) and its palette (colours 0 and $80); BG1, BG3 and sprites on
// the main screen, none on the sub screen, BG mode 9, colour math ($2130 = 0, $2131 = 1, fixed colour
// $EF); VRAM $2000 ($400 words) = $0180; the ship apart at ($1D8, $210) (ending_ship_setup); the state
// $D436 for $6C frames after a pause of $20; D+$88 = $7C; the NMI to $80:FCE9; the text map cleared; 2
// frames; a fade-in.
void ending_scene2(void) {
  fade_out_wait();
  wr16(0x0008, tg3000_rom16(0x808934));
  (void)wait_frames(2);
  objects_clear_all();
  const uint32_t ship = tg3000_rom(0x8AE7F0), pal = tg3000_rom(0x8AF72A), gfx = tg3000_rom(0x8AF3F0);
  (void)decompress_to_vram(DP, (uint8_t)(ship >> 16), (uint16_t)ship, 0x4000);
  upload_cgram_now(0x00, (uint8_t)(pal >> 16), (uint16_t)pal, 0x0020);
  upload_cgram_now(0x80, (uint8_t)(pal >> 16), (uint16_t)pal, 0x0020);
  (void)decompress_to_vram(DP, (uint8_t)(ship >> 16), (uint16_t)ship, 0x4000);
  (void)decompress_to_vram(DP, (uint8_t)(gfx >> 16), (uint16_t)gfx, 0x0040);
  video_set_main_screen(0x15);
  video_set_sub_screen(0x00);
  video_set_bg_mode(0x09);
  video_set_color_math_control(0x00);
  video_set_color_math(0x01);
  video_set_fixed_color(0xEF);
  for(uint16_t i = 0; i < 0x0400; i++) video_write_vram_word((uint16_t)(0x2000 + i), 0x0180);
  wr16(DP + 0x60, 0x01D8);
  wr16(DP + 0x62, 0x0210);
  (void)ending_ship_setup();
  wr16(DP + 0x44, tg3000_rom16(0x8AD436));
  wr16(DP + 0x46, 0x006C);
  wr16(DP + 0x40, 0x0020);
  wr16(DP + 0x88, 0x007C);
  wr16(0x0008, tg3000_rom16(0x80FCE9));
  clear_tilemap_7f();
  (void)wait_frames(2);
  fade_in_start();
}

// TG3000_ROUTINE($8A:D6EC) ending_graphics_load
// The ending's graphics: $88:FEC3 unpacked to $7F:0000, then of each 32 bytes the first 16 to VRAM
// from $0800 on (length >> 5 groups, counted down in D+$72: a length under 32 gives 65536, as the
// original's DEC before its test); $8A:DBFF to VRAM $4000, $8A:F662 to $2000, $9F:F422 to $6000; the row palette
// $8A:F5C6 to $0D00; three palettes (colours 0, $80 and $10); the tilemap's first 81 words from
// $8A:DB47.
void ending_graphics_load(void) {
  uint16_t end;
  // jp-13: the USA's $88:FEC3 is also menu_bg_gfx_load's; the Japanese ending's graphics are at $9E:8000
  // (JP $8A:D51C), menu_bg_gfx_load's at $88:F9D0, so no map gives this one
  const uint32_t packed = g_release == TG3000_JAPAN ? 0x9E8000 : tg3000_rom(0x88FEC3);
  const uint16_t len = decompress(DP, (uint8_t)(packed >> 16), (uint16_t)packed, 0x7F, 0x0000, &end);
  uint16_t groups = ending_shift_right(len, 5);
  uint16_t vram = 0x0800;
  uint32_t x = 0;
  do {
    for(int i = 0; i < 8; i++, x += 2) video_write_vram_word(vram++, rd16(0x10000 + (x & 0xFFFF)));
    x += 0x10;
    groups = (uint16_t)(groups - 1);
  } while(groups != 0);
  wr16(DP + 0x72, 0);
  const uint32_t gfx0 = tg3000_rom(0x8ADBFF), gfx1 = tg3000_rom(0x8AF662);
  (void)decompress_to_vram(DP, (uint8_t)(gfx0 >> 16), (uint16_t)gfx0, 0x4000);
  (void)decompress_to_vram(DP, (uint8_t)(gfx1 >> 16), (uint16_t)gfx1, 0x2000);
  (void)decompress_to_vram(DP, 0x9F, 0xF422, 0x6000);
  for(uint32_t i = 0; i < 0x20; i += 2) wr16(0x0D00 + i, rom16(tg3000_rom(0x8AF5C6) + i));
  const uint32_t pal0 = tg3000_rom(0x8AF586), pal1 = tg3000_rom(0x8AF546), pal2 = tg3000_rom(0x8AF646);
  upload_cgram_now(0x00, (uint8_t)(pal0 >> 16), (uint16_t)pal0, 0x0020);
  upload_cgram_now(0x80, (uint8_t)(pal1 >> 16), (uint16_t)pal1, 0x0080);
  upload_cgram_now(0x10, (uint8_t)(pal2 >> 16), (uint16_t)pal2, 0x0020);
  for(uint32_t y = 0; y <= 2 * 0x50; y += 2) video_write_vram_word((uint16_t)(y >> 1), rom16(tg3000_rom(0x8ADB47) + y));
}

// TG3000_ROUTINE($8A:D8C5) ending_credits
// The credits: the NMI to nmi_tail for 2 frames; the screen ($8A:DBA7), the direct page and VRAM
// cleared, objects_clear_all; the screen's registers (ending_screen_setup) and its HDMA (ending_hdma_setup);
// the font ($94:C36A to VRAM $2000, $87:F367 to $1000), $100 bytes of palette ($8A:F926), $88:8601 to
// VRAM 0; VRAM 0-$1F and the text map $1800-$1BFF cleared; the sprites; HDMA channel 7 on; a fade-in
// ($0198 = $0F00, $0196 = $40); the text from $8A:FA26 (D+$80). Then every 2 frames BG2 scrolls one
// line (D+$78; the row table's first byte follows it, rotated every 16 lines), and every 16 lines two
// rows ahead are cleared and the next line drawn (ending_text_line), until a line's first byte is
// $FF; D+$84 (the text's "!") pauses the scroll that many frames. Then a fade-out, the NMI back to
// nmi_tail and HDMA off.
void ending_credits(void) {
  wr16(0x0008, tg3000_rom16(0x808934));
  (void)wait_frames(2);
  video_load_screen_long(tg3000_rom(0x8ADBA7));
  clear_dp_scratch();
  clear_vram();
  objects_clear_all();
  ending_screen_setup();
  ending_hdma_setup();
  (void)decompress_to_vram(DP, 0x94, 0xC36A, 0x2000);
  const uint32_t font = tg3000_rom(0x87F367), pal = tg3000_rom(0x8AF926), gfx = tg3000_rom(0x888601);
  (void)decompress_to_vram(DP, (uint8_t)(font >> 16), (uint16_t)font, 0x1000);
  upload_cgram_now(0x00, (uint8_t)(pal >> 16), (uint16_t)pal, 0x0100);
  (void)decompress_to_vram(DP, (uint8_t)(gfx >> 16), (uint16_t)gfx, 0x0000);
  for(uint16_t i = 0; i < 0x20; i++) video_write_vram_word(i, 0);
  for(uint16_t i = 0; i < 0x0400; i++) video_write_vram_word((uint16_t)(0x1800 + i), 0);
  (void)oam_from_objects();
  video_hdma_enable(0x80);
  wr16(0x0198, 0x0F00);
  wr16(0x0196, 0x0040);
  wr16(DP + 0x80, tg3000_rom16(0x8AFA26));
  for(;;) {
    (void)wait_frames(2);
    if(rd16(DP + 0x84) != 0) {  // (the text's "!": never run)
      wr16(DP + 0x84, (uint16_t)(rd16(DP + 0x84) - 1));
      continue;
    }
    uint16_t a = (uint16_t)(((uint16_t)~rd16(DP + 0x78) + 1) & 0x000F);
    if(a == 0x000F) ending_rows_shift();
    a = (uint16_t)(a + 1);
    wr8(0x0D00, (uint8_t)a);
    video_set_bg2_vofs((uint16_t)(rd16(DP + 0x78) - 2));
    wr16(DP + 0x78, (uint16_t)(rd16(DP + 0x78) + 1));
    if(rd16(DP + 0x78) & 0x000F) continue;
    const uint16_t at = (uint16_t)((((uint16_t)(rd16(DP + 0x78) << 2) - 0x0080) & 0x03FF) + 0x1800);
    wr16(DP + 0x76, at);
    for(uint16_t i = 0; i < 0x20; i++) video_write_vram_word((uint16_t)(at + i), 0);
    for(uint16_t i = 0; i < 0x20; i++) video_write_vram_word((uint16_t)(at + 0x20 + i), 0);
    (void)ending_text_line(0);
    if(bus_rd8(0x8A0000 + (uint32_t)rd16(DP + 0x80)) == 0xFF) break;
  }
  fade_out_wait();
  wr16(0x0008, tg3000_rom16(0x808934));
  video_hdma_enable(0x00);
}

// TG3000_ROUTINE($8A:D608) ending_wait_button
// (two-race-68, from its bytes: the easy and medium scripts run it; the TAS's hard one does not) Wait
// for A, B, X or Y newly pressed on any of the four pads ($C0C0 of $000E, $0012, $0016, $001A, each
// tested in turn and its bits cleared, TRB); while none is, the state machine stays paused (D+$40 =
// $20). The original polls; the pads change at the NMI.
void ending_wait_button(void) {
  static const uint16_t pads[4] = {0x000E, 0x0012, 0x0016, 0x001A};
  for(;;) {
    for(int i = 0; i < 4; i++) {
      const uint16_t p = rd16(pads[i]);
      wr16(pads[i], (uint16_t)(p & ~0xC0C0));
      if(p & 0xC0C0) return;
    }
    wr16(DP + 0x40, 0x0020);
    platform_wait_vblank();
  }
}

// $8A:D5F1 (the script's $ to it): the credits' end: a fade-out, sound set 2, the credits, sound set
// 0, D+$6C + 1 (ending the ending's loop).
static void ending_credits_end(void) {
  fade_out_wait();
  sound_load_waiting(2);
  ending_credits();
  sound_load_waiting(0);
  wr16(DP + 0x6C, (uint16_t)(rd16(DP + 0x6C) + 1));
}

// TG3000_ROUTINE($8A:D595) ending_text_step
// The text script (bank $8A, from D+$52), a character a call (the ending's loop calls it every other
// frame), after a pause of D+$54 calls. "^": a new line (column 2, the next row); "#": a pause of $20;
// "%": the text map cleared, back to (2, 1); "$" and a word: a jump to that word, the script's
// commands ($D186 the first scene, $D269 the second, $D5F1 the credits' end, $D5EE the same after a
// button, ending_wait_button); any other character is written (ending_text_put). The box sprite
// follows the position (ending_text_box).
void ending_text_step(void) {
  if(rd16(DP + 0x54) != 0) {
    wr16(DP + 0x54, (uint16_t)(rd16(DP + 0x54) - 1));
    return;
  }
  const uint16_t c = bus_rd8(0x8A0000 + (uint32_t)rd16(DP + 0x52));
  wr16(DP + 0x52, (uint16_t)(rd16(DP + 0x52) + 1));
  switch(c) {
  case 0x5E:  // ^
    ending_text_box();
    wr16(DP + 0x36, 0x0002);
    wr16(DP + 0x38, (uint16_t)(rd16(DP + 0x38) + 1));
    return;
  case 0x23:  // #
    ending_text_box();
    wr16(DP + 0x54, 0x0020);
    return;
  case 0x25:  // %
    clear_tilemap_7f();
    wr16(DP + 0x36, 0x0002);
    wr16(DP + 0x38, 0x0001);
    ending_text_box();
    return;
  case 0x24: {  // $
    wr16(DP + 0x58, bus_rd16(0x8A0000 + (uint32_t)rd16(DP + 0x52)));
    wr16(DP + 0x52, (uint16_t)(rd16(DP + 0x52) + 2));
    switch((uint16_t)tg3000_rom_us(0x8A0000 | rd16(DP + 0x58))) {  // (the word is the release's)
    case 0xD186: ending_scene1(); return;
    case 0xD269: ending_scene2(); return;
    case 0xD5EE: ending_wait_button(); ending_credits_end(); return;  // (the easy and medium scripts': a button first)
    case 0xD5F1: ending_credits_end(); return;
    default: tg3000_unported("$8A:D5C6: the ending's script, a jump past its commands"); return;
    }
  }
  default:
    ending_text_put(c);
    return;
  }
}

// TG3000_ROUTINE($8A:D017) ending_run (long)
// The game's ending (from $80:FC82, after the last track of the last system; D = $0100, DB $8A).
// X = 0 (the only caller's): the NMI's hook kept; the screen ($8A:DBA7), the direct page and VRAM
// cleared; the graphics (ending_graphics_load), objects_clear_all, the stars (ending_stars_init), the text
// map and VRAM $2800-$2BFF cleared; the NMI to $80:FCAD (ending_frame_a); a fade-in; the first
// scene's state ($D644: the scroll from $1390 by $10) and text at (2, $14); the script by the
// difficulty. Then a frame at a time (D+$56 counts them), the script a character every other frame,
// until it sets D+$6C (the credits' end); the NMI's hook back.
// X != 0 ($8A:D01C, from its bytes; never run): the fade words cleared, then only the credits between
// sound sets 2 and 0.
void ending_run(uint16_t x) {
  if(x != 0) {
    wr16(0x0196, 0);
    wr16(0x0198, 0);
    wr16(0x019A, 0);
    sound_load_waiting(2);
    ending_credits();
    sound_load_waiting(0);
    return;
  }
  const uint16_t hook = rd16(0x0008);
  wr16(0x0008, tg3000_rom16(0x808934));
  wr16(0x0196, 0);
  wr16(0x0198, 0);
  wr16(0x019A, 0);
  clear_dp_scratch();
  video_load_screen_long(tg3000_rom(0x8ADBA7));
  clear_vram();
  ending_graphics_load();
  objects_clear_all();
  ending_stars_init();
  clear_tilemap_7f();
  for(uint16_t i = 0; i < 0x0400; i++) video_write_vram_word((uint16_t)(0x2800 + i), 0);
  wr16(0x0008, tg3000_rom16(0x80FCAD));
  wr16(0x0198, 0x0F00);
  wr16(0x0196, 0x0080);
  wr16(DP + 0x44, tg3000_rom16(0x8AD644));
  wr16(DP + 0x48, 0x0010);
  wr16(DP + 0x4A, 0);
  wr16(DP + 0x3E, 0x1390);
  wr16(DP + 0x34, 0x0003);
  wr16(DP + 0x36, 0x0002);
  wr16(DP + 0x38, 0x0014);
  ending_script_choose();
  do {
    (void)wait_frames(1);
    wr16(DP + 0x56, (uint16_t)(rd16(DP + 0x56) + 1));
    if(!(rd16(DP + 0x56) & 0x0001)) ending_text_step();
  } while(rd16(DP + 0x6C) == 0);
  wr16(0x0008, hook);
}
