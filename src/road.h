// SPDX-License-Identifier: GPL-3.0-or-later
// src/road.c: the road and the track (two-race-90: split from misc.h; misc.h includes it).
#ifndef TG3000_ROAD_H
#define TG3000_ROAD_H

#include <stdbool.h>
#include <stdint.h>

// 2a + $B990 when 2a < $40, else 2a + $2400.
uint16_t scenery_column_address(uint16_t a);

// Three settings by the variant in the low nibble of $03DC (a random 0-2, $8A:9F76): with
// variant 2, the second value (never run in the movies).
// $8A:9AB1: D+$56 = $14, or 4.
void variant_lines(void);
// $8A:98F0: D+$5A = $0A, or 4.
void variant_5a(void);
// $8A:99BE: D+$66 = $28 (slot_end_default, its tail), or 8.
void variant_66(void);

// $81:E7DA: the bounds of track entry D+$14: its x (the byte at $7E:8CB3 + entry, the top
// of a signed 12-bit value) in D+$28; D+$24 = D+$2C and D+$26 = D+$2E = that plus the pair
// at $83:80D0 + 4 * (the byte at $7E:8CB4 + entry).
void track_entry_bounds(void);

// $82:EADA (DB = $7E): a track event's state cleared: $1F0E, $1F10 and, at D+$1A, the
// words at $7E:3C6C, $3CAC, $3F6C, $3FAC; bit 0 of $3D6C set, and $3DAC set to the same.
// Returns that word.
uint16_t track_event_clear(void);

// A track event set (DB = $7E): its pattern goes to $1F0A; track_entry_span for entry `y` gives
// a position, written to $1F0E and, at D+$1A, $7E:3C6C/$3CAC; that plus D+$1E to $1F10 and
// $3F6C/$3FAC; bit 0 of $3D6C set, and $3DAC set to the same. Returns that word. Five
// entries load the pattern and jump to the shared body at $82:EB1A: $82:EA81 ($2007),
// $82:EA87 ($2047), $82:EA8D ($2087), $82:EACE ($2107), $82:EAD4 ($C2E7).
uint16_t track_event_set(uint16_t pattern, uint16_t y);
uint16_t track_event_20c7(uint16_t y);                  // $82:EA93 (map-fw-19)
uint16_t track_event_place_only(uint16_t y);            // $82:EAFE
uint16_t track_event2_set(uint16_t pattern, uint16_t y);  // $82:EBDE (entries $EB45, $EB4B, $EB51, $EB57, $EB98)
uint16_t track_event2_20c7(uint16_t y);                 // $82:EB5D
uint16_t track_event2_clear(void);                      // $82:EB9E
uint16_t track_event2_place_only(uint16_t y);           // $82:EBC2

// $81:E7CE: D+$24, $26, $2C and $2E = $7FFF.
void far_7fff_4(void);
void clc_83FA32(void);

// $80:EA77: the sparks. 32 of them at $7F:1000 + (D+$3E + D+$5E) (4 bytes each: life,
// position; the index wraps within $7F, the buffer bit $8000 kept): each alive one
// (bits 1-4 of its life / 2 not 0) loses a point and draws a sprite, tile $81:D2C3 by its
// life, at its position + D+$E7. Then, while D+$86 - $64 is below $1E, new sparks are
// laid at D+$3E (life $1C): two (positions $81:D2E3 by that value, and $808 less), and
// when D+$86 is a multiple of 4 two more ($81:D323 with life $1C, $81:D367 with life $3C).
void spark_step(uint16_t dp);

// Mark the earlier copies of entry `y` in the pair of word tables $7E:F533 / $7E:F733:
// walking from the index $00FE (in bytes, wrapping at $100) up to `y`, every entry equal
// to entry y in both tables gets bit 15 set in its $F733 word. D+$14 = y, D+$16/D+$18 =
// the entry. Returns whether the walk ran (the index $00FE was not already y).
bool road_objects_mark_dupes(uint16_t y);

// A request ($0463 = a, $0465 = x, $0467 = 0) that is refused while the word at $047C has
// bit 15 set (returns false, nothing stored) or while a cooldown runs: with the direct
// page `dp`'s word $23 non-zero, it is reduced by $1E9E; if still >= 0 the request is
// refused (returns true), else the cooldown restarts from y and the request is stored.
// Returns true when refused by the cooldown, where the original's carry is set too; on the
// other paths the original leaves the caller's carry, so false there is not a carry.
bool sound_request_cooldown(uint16_t dp, uint16_t a, uint16_t x, uint16_t y);

// For entry `x`: the byte at $7E:8CB3 + x as the top 8 bits of a signed 12-bit value
// (sign-extended, times 16) minus the byte at $7E:8CB5 + x; that byte, doubled, is left
// in $011E. Returns the difference.
uint16_t track_entry_span(uint16_t x);

// Blocks of 2 rows x 5 words in a map at $7E:230C (rows $50 bytes apart).
// track_map_dot_position: from the entry at $7E:4F31 + ((A >> 2) & ~3) (two bytes), $0156 = byte 0
// - 2 and $0158 = byte 1 - 2 (both 8-bit). Returns $0158.
uint16_t track_map_dot_position(uint16_t a);
// $82:B769: A as given, or (when the $82:DC68 entry for $047B is negative and Y is not 0)
// $019A - 1 for a positive Y, 0 for a negative one; then track_map_dot_position and track_map_dot_draw.
void track_map_dot_put(uint16_t a, uint16_t y);
// track_map_dot_draw: AND the block at row $0158, column $0156 (offset 2 * $0158 + the word at
// $83:8C65 + ($0156 & ~1)) with one of 8 ten-word masks in bank $83 (pointer table at
// $83:8C55, chosen by $0156 & 7).
void track_map_dot_draw(void);
// track_map_block_restore: copy the block at byte offset `at` from $7E:217C to $7E:230C. Returns the
// last word copied.
uint16_t track_map_block_restore(uint16_t at);

// Write a small HDMA-style table at bus address `table` (DB:X in the original; bank $7F in
// the game): 3-byte entries (line count, word) — $31 lines of $00FF; if A's high byte H
// is not 0, H lines of (L | L << 8) with L = A's low byte + $69; 1 line of (L << 8 | $69);
// $4D - H lines of $00FF; then the byte $B4. Also leaves A in $0114, L in $0116 and H in
// $0118. Returns the address of the final byte.
uint32_t window_table_head(uint32_t table, uint16_t a);

// $80:DB7D / $80:DBCB (DB = $7F within): a window table for HDMA at $7F:x. window_table_head
// writes its head (from `a`); then, from $33 bytes past its end, a line pair per entry:
// right edge = width / 2 + D+$2E - D+$20 and left edge = right - width + 1 (bytes), the
// widths from $81:C872 (first) or $81:C9AA (second) at the row $81:C852 + (D+$1E & ~1)
// names, for D+$1E / 2 + $0C lines; the rest of $1A lines are empty ($00FF), then the end
// ($00FF, 0). The $19 lines above the start mirror those below it (one more when D+$1E is
// odd). D+$14 and D+$16 count the lines.
void window_shape_a(uint16_t dp, uint16_t a, uint16_t x);
void window_shape_b(uint16_t dp, uint16_t a, uint16_t x);

// Overlap test for the entry at $011A of the $7E:8CB3 table (D = `dp`, $0200 in the
// game): its 12-bit signed value (the byte at $8CB3, times 16) goes to $0128 and, minus
// D+$06, must lie within the kind's limits ($83:80CC below, $83:80CE above; kind offset
// $011C); then -(high nibble of the byte at $8CB5) * 8 minus $012C must lie within
// $83:826C/$83:826E. "Within" is judged by the sign of each difference, as the original's
// BPL/BMI do. Returns true when both hold (the original's carry).
bool track_object_in_reach(uint16_t dp);

// The object hit test with the position in `a` (D = `dp`, $0200 in the game): unless $0120
// has bit 15 set, a - D+$06 and $012A - $012C must lie within the kind's limits (as in
// track_object_in_reach). On a hit: clears bit 3 of D+$7C, requests effect $FF23 for $1EBE through
// sound_request_cooldown, adds (D+$0F / 2) * $1F30 / 32768 to D+$5A (DSP-4 multiply; saturating;
// skipped when $1F31 has bit 15 set), sets D+$1A to 2 (behind, $0128 < 0) or 3 if it was 0
// and D+$10 >= $60, D+$1C to $1000 or $F000, and halves the signed 32-bit D+$18:D+$16.
// Returns whether it hit.
bool track_object_hit(uint16_t dp, uint16_t a);

// $83:FDCD: always "no hit" (its test was disabled: a BRA skips it).
bool track_object_hit_none(void);

// Three of the track objects' handlers (D = `dp`, $0200 in the game; the object is entry
// $011A of $7E:8CB3, kind $011C). Each first sets $012A = 0 and, but the money one,
// $0128 = the entry's x (the byte at $8CB3, the top of a signed 12-bit value).
// $83:FA34: the hit test track_object_hit at that x, or track_object_hit_none when bits 4-5 of the byte
// at $8CB5 are set. Returns its carry (a hit).
bool track_object_test(uint16_t dp);
// $83:FA6A: a side bump. When x - D+$06 lies within the kind's limits ($83:80CC below,
// $83:80CE above, judged by sign) and D+$1A is 0: D+$7E = 8, D+$1A = 6 and effect $FF1D
// requested for $1EBE (sound_request_cooldown).
void track_object_bump(uint16_t dp);
// $83:FAD7: money. On a hit (track_object_in_reach): the entry's word is cleared, 4000 (BCD) added
// to the money of car $1ECC ($038E low four digits, $0390 high), effect $FF19 requested
// for $1EBE, D+$4A = $801E and D+$33 = message $47. Returns the carry it leaves: false on
// a miss, sound_request_cooldown's on a hit.
bool track_object_money(uint16_t dp);
// $83:FB15: a counted pickup. On a hit (track_object_in_reach), unless the low byte of D+$4E is
// already 10: D+$4E counts up, the entry's word is cleared, effect $FF19 requested for
// $1EBE, D+$4A = $801E and D+$33 = message $4C. Returns the carry it leaves: false on a
// miss, true when the count is full, sound_request_cooldown's otherwise.
bool track_object_count(uint16_t dp);

// $85:82D8 and $85:82FA: 16 words from $7F:(`a` + the word at $83:84B1 + `x`), one after
// another, to $7E:6A33 ($85:82D8) or $7E:6B33 ($85:82FA).
void row_copy_6a33(uint16_t a, uint16_t x);
void row_copy_6b33(uint16_t a, uint16_t x);

// The word in bank $85 for A: row (A >> 6) & $FF times 10 (DSP-4 multiply) plus $0198 (also
// left in $0118) picks an entry of a table at $84:0002; that entry plus (A & $3E) (and the
// first add's carry) is the offset in bank $85.
uint16_t road_height_at(uint16_t a);

// $85:831C: the track's settings by $047B: D+$98/$9A (the pair at $84:A590 + 4 * track),
// D+$9C ($84:FF59 + 2 * track), $1F06 ($83:9515), $01E4 and $01E6 ($83:9583, or $83:95F1
// when the byte $039C, resp. $03CB, is set; the second never runs), $1F34 ($83:965F).
void track_settings_load(void);

// $8A:98B4: D+$5A (variant_5a: $0A, or 4 with variant 2) entries: the word at $041C +
// 2 * (the byte at $0446 + entry) gains the entry's word of $8A:9D8D (variant 2:
// $8A:9DB5, never run).
void variant_offsets_add(void);

// $85:9D7B: the map at $7E:6C33. On a track whose word at $85:A439 + $047B has bit 15
// set, with the byte $039C set: $820 words of $3FFF. Otherwise unpacked (decompress, D =
// `dp`) from $8C:95E3; returns its length and leaves the source's end in `*end` (0 and
// `*end` untouched when filled).
uint16_t track_map_load(uint16_t dp, uint16_t* end);

// $82:A954: the track's segments. Unpacks $9A:8000 to $7F:0000 (decompress, D = `dp`), copies
// the track's part of it (start $85:9FAA, length $85:A008, by 2 * $047B) to $7E:4F31 (MVN),
// then turns both words of each 4-byte entry into running sums.
void track_segments_load(uint16_t dp);

// $8A:B0E1: bits 2-5 of $1528 = bit 10 of $03DC moved to bit 2; bits 2-5 of $1526 =
// bits 8-9 of $03DC moved to bits 2-3 (lsr_n). Returns the carry of the last shift.
bool variant_flags_apply(void);

// $82:A1D3: the track's backdrop (D = `dp`). Unpacks $98:9FEB to $7F:0000 (decompress);
// with k = 4 * (the byte at $84:A66C + $047B): $1F28/$1F2A = the pair at $85:A33A + k;
// with x = 2 * k, uploads from bank $7F (upload_vram_now, D+$14 = $7F each time): the
// graphics ($85:A346 + x, size $85:A348 + x) to VRAM $3800, the maps ($85:A34A + x and
// $85:A34C + x, $600 bytes each) to $3000 and $3400; then the first map's $600 words
// get bit 13 cleared and $400 added (palette and tile base), and both maps go to
// $7400 and $7800.
void track_backdrop_load(uint16_t dp);

// $84:A41B: the next track ($0444) in the variant's order (bits 8-9 of $03DC: $100 the
// list at $8A:CADE, $200 at $8A:CB01, else at $8A:CAC4, never run): the byte after the
// first one equal to $0444. Returns the index of that byte.
uint16_t track_next(void);

// $82:AF33: the track objects' graphics, streamed as the car ($0226) passes their entries:
// 5-byte records at $7E:5B91 + D+$A0 (a word, where it starts; a byte, its tile slot; a
// word, the object kind). $7E:45EC = $140; then for each record reached (its word at most
// $0226; the first one not reached ends it, a JMP to the RTS that never runs for the
// first): kind 0 sets $7E:45EC = 2 * slot; else the kind's entry ($86:AE36 + 2 * kind, or
// $86:AC36 when its high byte is set) gives the source (its offset at $86:001E/$86:0022 +
// the word at $7E:6591 + its first word's) and size ($86:0020/$86:0024), the VRAM word
// (slot * 32) and $7E:45EC (high kinds: $7E:495C) + 2 * (the kind's low byte) = 2 * slot,
// and the graphics go up. An empty entry leaves X = 2 * kind, from which the next record
// is counted (the original's quirk; the game's kinds have entries)
// (upload_vram_now from bank $7F). D+$A0 moves on by 5 a record.
void track_objects_stream(void);

// $8A:C2DD: $0444 moved to the first track of the variant's list (as track_next's) at
// or above it (by the sign of the difference, BEQ/BPL); each track skipped calls
// money_skip_bonus (never run in the movies). Returns the index of that track.
uint16_t track_snap(bool* overflow);

// $81:E631: the track's row words at $7E:D1B1 + 2 * row, rows $019A down to 1. The track
// table index starts at D+$98 + (high byte of 4 * $019A, less 1) * 10 (a DSP-4 multiply)
// and steps back 10 every $40 rows. Per row: the limits D+$20/$22 ($1F28, or $1F2A where the
// table's word at +4 is $F8F3), the four edges D+$16, $18, $1A, $1C moved toward them,
// clipped by the row's track object (its kind, the byte at $7E:8CB4 + D+$14, picks
// far_7fff_4 or track_entry_bounds), then the DSP-4's command $11 makes the row word, each
// negative nibble moved up by one (a negative word first gains $1000). At the end the
// first 16 bytes are copied past the last row (MVN).
void track_rows_build(void);

// $82:ADC2: the track's $190-byte block (D = `dp` for decompress). Unpacks $99:97E4 to
// $7F:0000, then copies the block at $7F:($047B * $190, the DSP-4 product's low word; the
// original writes the chip instead of reading the high word) to $7E:217C, and that to
// $7E:230C and $7E:249C (MVN).
void track_block_triple(uint16_t dp);

// $82:A672: both players' palette rows (D = `dp` for decompress). Unpacks $88:929A to
// $7F:0000. The rows start at $7F:($047B * $E0, the DSP-4 product's low word) for both
// players (D+$16, D+$1A) and at $85:A1EC + (0, or $70 when $01E4 is above 0) (D+$18,
// D+$1C). On a track whose word at $83:9583 is 0, a player whose byte ($039C, $03CB: never
// run) is set takes the next rows ($70 on, and $E0). Then 7 rows ($20 apart): 8 words from
// $7F to $7E:6A59 / $6B59, and 7 from bank $85 to $6A55, $6A57, $6A69-$6A71 / $6B55... .
void track_palettes_load(uint16_t dp);

// $83:FC65: a track object tested on both sides (D = `dp`; a handler of $83:F7F9's table,
// like track_object_test). $012A = 0 and $0128 = the entry's x; then, by bits 4-5 of the
// byte at $8CB5 (a jump table at $83:FC90), up to four tests at $0128 = x, -x, -x - $80
// and x + $80, stopping at the first hit:
// - 0 and 3: track_object_hit at each;
// - 1: track_object_hit then track_object_hit_none at x, the same at -x;
// - 2: track_object_hit_none at each (never a hit).
// Returns whether one hit.
bool track_object_test_sides(uint16_t dp);

// $80:DCBB: the track's scenery built (D = $0100), from its list of 14-byte records at
// $81:C3E8 (start: the word at $81:C3D0 by the byte at $84:A240 + $0444). Per record (+0
// its kind word, +2 its column; 0 ends the list): an entry (+0 & $7FFF, +2 * 8 plus the
// kind's x at $81:CAE2) appended to the list at $0882 (D+$86); a negative kind also
// appends one to $0802 (D+$82: with +$0C and the bit D+$88) unless that bit is set in
// $036A, and D+$88 moves to the next bit. Then by the kind ($8000 also ends the list):
// - 2: a 6x6 block of map words $11DC on at $7F:CED0 + 2 * column (never run: $B250 +),
//   the record's +8 at $0700, 32 + 16 bytes of palette from bank $86 to $0580/$0680;
// - 4, 6, 8, 10: a 4x4, 4x4, 4x3 or 2x2 block copied from $7F (by the kind and the parity
//   of D+$7A) to the map at scenery_column_address(column), each word plus D+$84 (the band of D+$7A)
//   with the carry of the add before; two 16-byte palette rows from bank $86 to $0500 +
//   D+$7A * 16 and $100 on; tiles unpacked from $91:(+6) to $7E:D+$7C (moving on); a 4x4
//   block of map words D+$7E on at $7F:AE40 + $1310 / $19D0 + 2 * column; an entry at
//   $0700 + D+$80 (10 bytes); D+$7A counts down.
// At the end $0800 = D+$82 and $0880 = D+$86.
void scenery_build(uint16_t dp);

// $85:8000: the track's tiles (long; D = $0100, DB = $83). The kind k = the byte at $83:8410
// + `track`; its picture (the word at $83:8447 + k, doubled, picks the bank and address at
// $83:8597 / $83:8585) unpacks to $7F:0000. Then by the layout of $047B (a table at
// $85:8025: four layouts), $1F33 bit 7 cleared (first and third) or set, and the uploads
// (each with k): tiles_planar_upload_5fe0 and the four upload_tiles_* at the layout's
// offsets; row_copy_6a33 / row_copy_6b33 at 0, or in the third and fourth layouts at $20
// for a player whose flag ($039C, $03CB) is set (player 2's, and the fourth layout's:
// never run).
void track_tiles_load(uint16_t track);

// $8A:8BC2: the track's tiles for a preview (D = $0100, DB = $83): the kind k and its
// picture as track_tiles_load; then by the layout of $0444 (a table at $8A:8BED: four
// layouts) tiles_planar_upload, upload_tiles_c280 and upload_tiles_c680 at the layout's
// offsets, and palette_load_70 (all with k).
void track_tiles_preview(uint16_t track);

// $82:F1C1: the player car's shift along the road (D = $0100, DB = $30). Row x = D+$16 of
// the tables at $7E:3DEC/$3DEE/$3DF0: the 32-bit sum of (+$3DEE - +$3DEC) * 4 times ($8000
// - D+$14) / 2 and of the next step's width times 2 times D+$14 (two DSP-4 multiplies; the
// width is +$3DF0 - +$3DEE, or, for a row flagged at $3D6C (bit 15 set, bit 1 clear),
// +$3DEE less its signed byte at $3AEF less +$3DEC), negated into $020A:$020C (the word at
// $020B is read first into D+$22). Then the car's offset D+$1E:$20 ($1EF4:$1EF6 less
// $1EC2:$1EC4, or 0 with $020C = 0 while $1E66 is not negative); $01CE gains D+$22 less the
// new $020B; $0204:$0206 lose the offset and are copied to $0200:$0202, and added to
// $1EF4:$1EF6. D+$24 = -$1EF6 (the old).
void road_shift_apply(void);

// $82:EFDA: road_shift_apply's front and tail with the offset settled (D = $0100, DB = $30):
// $0206 and D+$24 (-$1EF6) of opposite signs zero it ($020C = 0, $1E66 bit 15 cleared);
// $0206 past D+$24 snaps it to $1EF4 - $1EC2 ($1E66 bit 15 set); else the factor v (from
// the gap and |D+$24|: a fraction on the CPU divider below $100, else the gap less half
// of it, plus $80, zeroed or snapped out of range) scales $020C and $1EF6 - $1EC4 (DSP-4
// multiplies: $020C = the product >> 8, the offset = the product << 8).
void road_shift_settle(void);

// $83:FB4A: the random pickup (object kind 24; never run in a movie, reached through
// car_track_step). On track_object_in_reach's hit: the entry at $7E:8CB3 + $011A cleared, effect
// $FF19 for $1EBE (sound_request_cooldown), D+$4A = $801E, and one of 16 prizes by rng_next_long's
// bits 1-4 (the table at $83:FB76): money + 4000, + 1000 or + 10000 (BCD, car $1ECC;
// D+$33 = $47, $48, $4D); D+$4E + 1 unless its low byte is 10 ($4C); D+$58 = $28 and
// D+$56 = $FFFF ($4A); D+$5A = 0 ($4B); D+$48 = $300 ($4E). The value in parentheses
// goes to D+$33.
void track_object_random(uint16_t dp);

// $82:EEB7: one of the road-shift handlers (the table at $82:ED17), by bit 5 of $0226. Set:
// road_shift_apply with $1E66's bit 0 moved to bit 15 (the rest shifted right), then $1E66
// as it was. Clear: road_shift_settle, then $1E66 keeps its bits 15-1 from before and takes
// bit 0 from the bit 15 the settle left.
void road_shift_by_place(void);

// $82:EC36: the road shift's frame step (D = $0100; DB = $30 inside, $83 after). D+$3C = 0,
// D+$16 = the row offset ($0226 * 2, & $3E), D+$14 = t ($0224 / 2, & $FF80); $1EF4:$1EF6 =
// the road's place at t ($7E:3DEC row and its slope times t, a DSP-4 multiply; the high
// word less 1 when positive). Then a handler by $0261 (the table at $82:ED23: clear $0242
// and $0208, or the road's edges from rows $3C6C/$3F6C/$3E6C, never run) and one by $0260
// (the table at $82:ED17: race_scroll_commit, the edge shift from $1EFA (never run),
// road_shift_by_place, by row (never run), race_scroll_commit, road_shift_apply);
// $1EC2:$1EC4 = $1EF4:$1EF6 from between the two; $0229 = $01CE; $01CE = |$01CE| / the
// low byte of $1E9E (the CPU divider) with the opposite sign (a DSP-4 multiply by -1 or 1).
void road_shift_frame(void);
// $82:EC32: JSR road_shift_frame.
void road_shift_frame_call(void);

// $82:EA80: the track-event table's empty handler (RTS).
void track_event_none(void);

// $82:DFA9: JSR road_rows_build; RTS (the race frame's call).
void road_rows_build_call(void);

// $82:A7F9: the track's setup load (D = $0100), for track $047B (tables in bank $84):
// its header unpacked to $7E:5391 (from bank $9B), its object table to $7E:8CB3, a block
// from bank $8B copied to $7E:5B91; the scenery unpacked to $7F:0000 by the variant
// ($03DC & 3 = 2: $89:8512, never run) or $01E4 (negative $96:8020, zero $96:8097,
// positive $97:A24D); $003A and $0038 from the bank-$85 tables ($85:A3CC with $039C /
// $03CB set, the latter never run; else $85:A35E), a negative entry replaced by the word
// at $90:8000 + the header's $5395 - $8007. Then each object kind on the track (from the
// last entry down) unpacks its graphics once into $7F, from D+$14 = $D2 ($0612 for
// variant 2, never run) on: its slot in the table at $7E:6591 ($FFFF, cleared first)
// takes the place.
void track_setup_load(void);

// $82:DFAD: the road's rows built as the player crosses them (D = $0100; DB = $7E inside,
// $83 after). The road's sideways place $01CE from the rows crossed ($7E:3AEE; DSP-4 bits
// 8-23 of products, then the high word). For each new row (row D+$16, D+$14 of them; the
// armed jump $1EDE moving the rows on by $1EE0): its entry in the track's row table (D+$98
// + row / 64 * 10, DSP-4), the heights and widths of $7E:3AEC-$3D2C from banks $84/$85 and
// the header at $7E:5391, its segment's curve and edges ($3DEC-$402C; the shape table at
// $82:E261, the segment cursor D+$A2 moving on past each segment's end with $1EE6 its
// length), or before a segment the events' edges ($1F0A/$1F0E/$1F10); flags at $3D6C;
// then its object's track event (the table at $82:819E). Then the road objects whose place
// came up (the stream at $7E:5B91, slots $F433-$F933; road_objects_mark_dupes), the lap's wrap, the
// road kind $0260/$0142 at the player, and the road's tilt $0237 (road_height_at a row ahead
// and three behind; DSP-4).
void road_rows_build(void);

// $81:8564: the road's rows streamed to the DSP-4 (D = $0100; DB = $30 inside, $83 on return;
// RTL). The row buffer at $7E:2E2C ($00B4 set) or $7E:318C (D+$16, $1E4E) is cleared to
// $00FF/$FF00 pairs; two products (the native multiply) of the player's row pair's differences
// ($7E:3C6E-$3C6C, $3F6E-$3F6C at ($0226 * 2) & $3E, D+$1A) by $0225's row give D+$1C/D+$1E;
// command $08 gets its constants, the buffer's two ends (moved in by $0242 / $1EF2 when
// negative), the players' values and the row pair; when $0242 is negative the first answer
// fills -$0242 (at most $D8) entries of the buffer every 4 bytes. Then each row (D+$14 from
// 2 to $0190) sends its heights and widths and the pair (the row's own pair when bit 0 of
// $7E:3D6E is set, again with the next pair) and stores the chip's answers ($81:89F5,
// folded in). The windows are the native $08 (dsp4-08g; traps where it is unmeasured). Last a $8000 word: its answer picks the HDMA bytes $01B6-$01BB and
// D+$C8, and the lowest $7E:386C and the lowest (answer 0) or highest $7E:37EC up to
// $0194; when that one lies below the other, two more products fill the rows between with
// the edge bytes (never run). $00EA steps by $11 ($A422 back to $A411). Returns whether that
// fill ran.
bool road_rows_stream(void);

// $85:B3D7: the road's rows projected by the DSP-4 (D = $0100; DB = $30 inside, $83 on
// return; RTL). Six products (by the port) of the player's row pair ($7E:3AEC/$3B6E/$3AEE at
// ($0226 * 2) & $3E) and its sides ($0208, $020B/$020D) by $0225's place in its row give
// $0174 and the view's offsets; command $01 (or $0F with D+$E4) gets them, the screen
// constants (the buffer $00B4 picks, moved in by $0242 when negative) and $0200/$0202. Then
// each row (D+$14 from $80 - ($0225 / 2 & $7E) by $80 to $0E00) sends its ROM height
// ($83:ACEC) and pair and stores the chip's four answers at $7E:34EC-$37EC (+ the height
// and place at $38EC/$39EC). A row with an object (a nonzero answer) counts down its band
// at $7E:4CFD, gets the object's 8 bytes (from the chip, or copied from bank $90 when D+$E4
// is negative) below D+$18, and stores the chip's (index, two words) pairs at $0796/$0798;
// a row flagged at $7E:3D6A sends its edges. Last the bands' ends, $0164, $015C (D+$18 + 1)
// and $1E3E (D+$1A).
void road_rows_project(void);

// $85:B828: road_rows_project for the second view (D = $0100; DB = $30 inside, $83 on return;
// RTL). Its own bands ($7E:4D49), buffer ends ($00B4: $292B/$2A2B) and outputs ($017C,
// $0160, $0168, $1E40). A first product (by the port) of the row pair's $7E:3E6E-$3E6C by
// $0224's row, plus $0242 and $3E6C, gives $1EF2, which then plays $0242's part; four more
// give $017C and the offsets (from $1EDA). Command $07 (or $10 with D+$E4) gets the
// constants and $1EF4/$1EF6. Each row (as road_rows_project's) sends its height, the first
// view's widths ($7E:37EC/$35EC) and its pair, stores the sums at $376C/$356C and the chip's
// two answers at $366C/$386C (+ height and place at $396C/$3A6C); an object's 8 bytes come
// from the chip or are copied (D+$E4 negative), from bank $90 or $7E by the pointer's
// sign ($7E:3FEC), and its entries go to $0E56/$0E58. No edges.
void road_rows_project2(void);

// $8A:8768: the track $1536's preview tiles (track_tiles_preview, with DB = $83) when bit 1
// of its entry in the 8-byte table at $8A:9351 is set. Returns whether it ran.
bool track_preview_maybe(void);

#endif
