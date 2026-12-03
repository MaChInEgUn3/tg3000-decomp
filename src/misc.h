// SPDX-License-Identifier: GPL-3.0-or-later
// Routines whose purpose is not known yet are named func_<address> until it is.
#ifndef TG3000_MISC_H
#define TG3000_MISC_H

#include <stdbool.h>
#include <stdint.h>

// Offset of a cell in a 32-column map of words: row ($0138) * 64 + column ($0136) * 2.
// The original doubles the column in place ($0136 <<= 1). Returns the offset.
uint16_t tilemap_offset(void);

// Two sprites at the slot D+$74 (then advanced by 8): tile $3892 at (D+$EE + D+$E7 + $5A,
// $08) and tile $3890 at (D+$E7 + $5C, $0A), both with $0100 in the extra table at $0B01;
// D+$EE counts down to 0 first. Returns the new D+$74.
uint16_t shop_level_marks_return(void);
uint16_t shop_level_marks_return_at(uint16_t dp);  // (two-race-2: on the caller's direct page)

// An empty routine (RTS).
void func_82F380(void);
// Another one.
void func_82FB1C(void);

// $80:F225: a lone RTS (a step that does nothing).
void empty_80F225(void);

// $80:B94F: a lone RTS (the shop's idle frame hook).
void empty_80B94F(void);
// $85:A471 (RTL): the VS race's road projection for the four players (DSP-4 command $0D; rows
// $7E:34EC-$3AAC, bands, HDMA lists $D0/$D2), then vs_bands_merge (its Y returned).
uint16_t vs_road_project(void);
// $82:BE18, $C170, $C489, $C7BA: the VS race's four views' sprites streamed to the DSP-4
// (object_sprites_stream's counterparts); each returns the carry the original leaves.
bool vs_sprites_view0(void);
// $82:DD3B, $82:DD69: the VS race's flat object and group of four (sprite_put_rows_c's shape;
// x the kind * 2); true when the sprite buffer filled.
bool vs_object_flat(uint16_t x);
bool vs_object_group(uint16_t x);
bool vs_sprites_view1(void);
bool vs_sprites_view2(void);
bool vs_sprites_view3(void);
void demo_track_pick(void);  // $84:A553

// $84:A388: the prize money, in decimal (BCD, eight digits: low word, high word), for both
// players (place $03A8, money $038E/$0390, bonus bits $03AB; player 2: $03D7, $03BD/$03BF,
// $03DA). A player with a place (not negative) gets the pair at $84:A2B3 + 4 * place,
// then, for each bit of the bonus word shifted out (LSR until it is 0, at least once),
// the pair at $84:A2DB + 4 * bit when the bit is set. Returns the carry the original
// leaves: that of the last bonus step, or `carry` when neither player has a place;
// *overflow likewise becomes the V of the last decimal add (kept when there is none).
bool prize_money_award(bool carry, bool* overflow);
// $8A:96AD (two-race-52): the two-player game's last screen: results_screen with $1B38's low byte set.
void two_player_last_screen(void);
void two_player_last_screen_load(void);  // (its part up to the first wait, for its row)

// two-race-90: the parts split from misc.c, each with its header
#include "race.h"
#include "menus.h"
#include "road.h"
#include "mode1.h"
#include "title.h"

#endif
