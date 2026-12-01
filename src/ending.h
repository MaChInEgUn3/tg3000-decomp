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

#endif
