// SPDX-License-Identifier: GPL-3.0-or-later
// The game's ending ($8A:D017 and what it calls; two-race-61 on): docs/DECISIONS.md.
#ifndef TG3000_ENDING_H
#define TG3000_ENDING_H

#include <stdint.h>

void ending_column_draw(void);             // $8A:D12E: once D+$74 = $20, a column of 17 tiles at $298C
void ending_sprites_place(void);           // $8A:D454: 24 sprite slots: visible, tiles from $8A:F6FA
void ending_bg1_scroll(void);              // $8A:D6A0 (and $8A:D6BB): BG1's scroll from D+$3E, the fixed colour
void ending_bg1_scroll_clear(void);        // $8A:D6D6: BG1's scroll 0, the fixed colour from D+$88
uint16_t ending_shift_right(uint16_t a, uint16_t y);  // $8A:D799: A >> Y
uint16_t ending_text_at(void);             // $8A:D873: D+$3A doubled; X = D+$3C * 64 + D+$3A
void ending_text_box(void);                // $8A:D884: the text's box sprite from D+$36 / D+$38
uint16_t ending_blink(void);               // $8A:D89C: every 8 frames, D+$4C steps; $0500 = 0
void ending_rows_shift(void);              // $8A:DB30: 16 three-byte rows at $0D01 up by one
void ending_text_column_a(void);           // $8A:D327: a text column at D+$64 from the pointer D+$66
void ending_text_column_b(void);           // $8A:D368: the same at D+$68 from D+$6A
void ending_sprites_xy(void);              // $8A:D46F: the 24 slots' places from D+$5A / D+$5C
void ending_stars_move(void);              // $8A:D809: three tables of 30 stars moved by D+$34
void ending_screen_setup(void);            // $8A:DA73: the credits' screen registers
uint16_t ending_text_char(uint16_t a, uint16_t x);  // $8A:DA9C: one character at D+$76; returns X
void ending_rows_init(void);               // $8A:DAF1: the row table at $0D00
uint16_t ending_rows_rotate(void);         // $8A:D240: every 4th frame, the 16 words at $0D00 rotate
uint16_t ending_ship_setup(void);          // $8A:D3A9: the ship's sprite rows and text columns' places
void ending_block_draw(uint16_t at);       // $8A:D52D: 4 x 8 tiles at the VRAM word `at`
void ending_state_step(void);              // $8A:D63A: a pause (D+$40) or the state's handler (D+$44)

#endif
