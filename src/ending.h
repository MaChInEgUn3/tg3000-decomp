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
uint16_t ending_difficulty(void);          // $8A:D120: $03DC bits 8-9 as 0-2
void ending_palette_upload(void);          // $8A:D232: $0D00's 32 bytes to CGRAM $20
void ending_scene2_setup(void);            // $8A:D4AC: the second scene's tilemaps and blocks
void ending_stars_init(void);              // $8A:D7A3: the three star tables, x from rng_next
void ending_text_put(uint16_t a);          // $8A:D83F: a character into the text map at $7F:0000
uint16_t ending_text_line(uint16_t x);     // $8A:D9FD: a credits line from D+$80, centred; returns X
void ending_hdma_setup(void);              // $8A:DAD4: the row table and HDMA channel 7 on it
void ending_frame_a(void);                 // $8A:D0CC: the first scene's per-frame work (NMI $80:FCAD)
void ending_frame_b(void);                 // $8A:D0E9: the second's (NMI $80:FCCB)
void ending_frame_c(void);                 // $8A:D106: the third's (NMI $80:FCE9)
void ending_script_choose(void);           // $8A:D161: the text script (D+$52) by the difficulty
void ending_scene1(void);                  // $8A:D186: the first scene (the script's $ to $D186)
void ending_scene2(void);                  // $8A:D269: the second scene (the hard level's)
void ending_graphics_load(void);           // $8A:D6EC: the ending's graphics, palettes and tilemap
void ending_credits(void);                 // $8A:D8C5: the scrolling credits, to the text's $FF
void ending_text_step(void);               // $8A:D595: the text script, a character a call
void ending_wait_button(void);             // $8A:D608: wait for A, B, X or Y on any pad (D+$40 held at $20)
void ending_run(uint16_t x);               // $8A:D017: the game's ending (X = 0; X != 0: the credits only)
void sound_load_waiting(uint16_t set);     // $84:A4D4: a sound set with the $03E0 handshake

#endif
