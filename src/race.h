// SPDX-License-Identifier: GPL-3.0-or-later
// src/race.c: the one-player race (two-race-90: split from misc.h; misc.h includes it).
#ifndef TG3000_RACE_H
#define TG3000_RACE_H

#include <stdbool.h>
#include <stdint.h>

// $81:F251: an empty routine (a lone RTS) that 19 places call.
void cars_order_nop(void);

// Link the 20-entry order list into "next" pointers: starting from the index in the
// first entry, each entry's value is stored at $FACD + the previous value, and the list
// is closed by storing the first entry at $FACD + the index in $1E90. Most likely the
// race order (20 cars). Returns the first entry.
uint16_t cars_order_relink(void);

// Two objects from the table entry at byte offset `entry` ($0D60 x, $0D68 y): slots come
// from take_slot; the second sits 2 * $014C lower. Advances the entry's x by 8.
void sprite_frame_column(uint16_t entry);

// Move the word at `value` one step towards the word at `target`, up to `steps` times
// (the original's Y), stopping early once they are equal. Returns the steps left;
// `last_diff` receives the last target - value the original computed (its A).
uint16_t step_toward(uint16_t value, uint16_t target, uint16_t steps, uint16_t* last_diff);

// Hide every sprite: fill the 512-byte table at $0900 with $E0 and reset the slot
// indices $0172 and $0174.
void oam_clear(void);

// oam_clear, by a long call.
void oam_clear_long(void);

// Unless bit 15 of $047C is set: $0463 = a, $0465 = x, $0467 = 0 (byte; $0466 is then
// overwritten by x's high byte).
void sound_request(uint16_t a, uint16_t x);

// $85:A066 (long): the race order. The 20 cars (word indices 0-38 at $7E:4CFD) are bubble
// sorted by their 48-bit totals ($7E:6991 low, $7E:69B9, $7E:69E1 high), highest first;
// then each car without bit 2 of $7E:6A09 is listed, car number = index / 2, at $0446 +
// $7E:6A31 (which counts on). $03A8 and $03D7 become the places of cars 0 and 1 in the
// first ten of $0446 (or $FFFF). It leaves DB = $83 (its PEA $837E). Returns A = $03A8 |
// $03D7, *x the place after the last one read, *y the places left.
uint16_t race_order_sort(uint16_t* x, uint16_t* y);

// $80:D6A0: the steering state starts over: D+$28, $34, $36, $24, $1E, $2C, $38, $3A
// cleared; D+$30 = $28, D+$32 = $4B0, D+$3C = $50; D+$2A = D+$2E = $0804; D+$22 = D+$20 =
// ($0804 - $80, within 0-$100) rounded down to a multiple of 3 (the CPU divider).
void steer_state_init(void);

// $82:ECEA: $0242 and $0208 cleared.
void race_clear_0242_0208(void);

// $82:AB9D: the start countdown. While $1ECE is positive it falls by $1E9E (to 0 at
// least); as it passes $D2, $8C and $46 the light becomes 2, 3, 4 and, past 2, 5 (GO:
// $1ECE = 1, bit 3 of $0244, $02F7, $02A6 and $0359 set, and the sound's volume $22
// instead of $1E). The light goes to $0233, $02E6, $0295 and $0348, and a light not 0
// is announced through sound_request ($FF00 | volume, $2000). A negative $1ECE (unless
// $047C is negative) sets $0233 = $3D and $02E6 = $3E, or $45 when $03DC's bits 4-7 are
// not 3.
void race_countdown(void);

// $82:ECF1: $1EEE and $1EF0 cleared; $0200 = $0204 and $0202 = $0206, which also add into
// the 32-bit $1EF6:$1EF4; $020A and $020C cleared. Returns the new $1EF6.
uint16_t race_scroll_commit(void);

// $83:F9D1, a car's lap (its direct page `dp`: $0200 for the player). Once the frame
// counter $019A has reached dp+$26: dp+$35 counts on (a word at an odd address); when it
// equals $1F06 the car has finished: bit 0 of dp+$7C if dp+$31 is set, bit 2 of
// $7E:FADE + $1EBA, dp+$44 bits 0 and 2 set and 3 cleared, dp+$25 = 0, dp+$26 = $019A,
// its place $1ECA written at $0446 + $1F08 (which counts on), dp+$33 = $12 + that place;
// otherwise dp+$33 = $1F06 - dp+$35 + 9.
void car_lap_check(uint16_t dp);

// $83:FEBD: a car's message request (its direct page `dp`): `message` replaces dp+$33 when
// its priority ($83:A0A4 + 2 * message) is at least the current one's.
void car_message_request(uint16_t dp, uint16_t message);
// The same request for the race's two message slots: $82:9BC9 for $0233, $82:9BE5 for $02E6.
void race_message_request_0233(uint16_t message);
void race_message_request_02e6(uint16_t message);
void race_message_request_0295(uint16_t message);
void race_message_request_0348(uint16_t message);

// $82:DA46 and $83:FA32: CLC, RTS (a step that always says no).
void clc_82DA46(void);

// $83:FD3C: the byte dp+$53 = 0 (a car's direct page `dp`).
void car_clear_53(uint16_t dp);

// $83:FD26 (`value` 1) and $83:FD31 (`value` 2): the byte dp+$53 = `value`, then (their
// shared tail at $83:FD45) dp+$B1 = track object $011A's bytes at $7E:8CB3 (low) and
// $8CB5 (high).
void car_set_53(uint16_t dp, uint8_t value);
void car_object_stop(uint16_t dp);  // $83:FD68: a stop marker (mode 1 runs it)

// $80:E8B5: a block from $81:D419 + `*y` (DB = $81) copied to $7F:2000 + `*x`: its length
// (the low byte of the word there; 0 = 256, kept in D+$14) then that many bytes. Both
// indices move on.
void block_copy_7f2000(uint16_t dp, uint16_t* x, uint16_t* y);

// A step toward the target (x, y) = (low byte, high byte of `target`) from the 8.8
// position D+$34 / D+$36: d = (x << 8) - D+$34 and (y << 8) - D+$36 (kept in D+$16 / D+$18),
// and the step (D+$38, D+$3A) is $0100 along the longer axis and |shorter| / (|longer| >>
// 8) along the other (the CPU divider: a zero divisor gives $FFFF), each with the sign of
// its d. The low bytes of D+$34 and D+$36 are then set to the value it leaves in A (d_y, or
// the negated D+$3A when d_y is negative). D+$14 = |d_x|, D+$26 = the divisor. The longer
// axis is chosen by the sign of |d_y| - |d_x|. Returns A.
uint16_t velocity_toward_target(uint16_t target);

// Draw the sprite frame of the table entry at byte offset `entry`: first its width
// ($0D70), y ($0D68) and x offset ($0D80) each step towards their targets ($0D78, $0D90,
// $0D88) by up to $017E, $017C and $017A steps. The frame is three rows $014C apart,
// centred on x ($0D60) + the offset: a left column (tiles $3000/$3001/$B000), one
// sprite_frame_column column per 8 pixels of width, and a right column (the left one flipped,
// $7000/$7001/$F000). $0148 = width / 2; x, y and width are left as they were.
void sprite_frame(uint16_t entry);

// Set the first word of each of the 128 entries of $0900 (4 bytes each) to $E000.
void clear_sprites(void);

// Load entry `i` (a byte offset) of six parallel word tables in bank $86 ($DAF5, $DB47,
// $DB99, $DBEB, $DC3D, $DC8F; 41 entries each) into $1EA0, $1EA2, $1EA4, $1EA6, $1EAA and
// $1EAC. Returns the $1EA0 value.
uint16_t car_handling_load(uint16_t i);

// $0130 = 0, the 128 words at $0500 cleared, then clear_sprites.
void objects_clear_all(void);

// $85:9D39 (player 1: $023E, D+$A2) and $85:9D5A (player 2: $02F1, D+$A6): while the
// position is at least $40 past the word at $84:(D+$9C + the offset), the offset moves
// on by $14 (one entry).
void race_section_seek_1(void);
void race_section_seek_2(void);

// Two linear interpolations at the fraction $FAB5,x / 256 ($0114): between the words at
// $34EC,y and $34EE,y (minus $FABB,x, into $0116) and between $36EC,y and $36EE,y (minus
// $0C, into $0118; returned). Bank $7E; each uses a DSP-4 multiply's high word.
uint16_t car_screen_xy(uint16_t x, uint16_t y);

// Targets for $028B/$028D: unless $0281 is negative (then $0118 = -$30, $0116 = 0),
// car_screen_xy at ($0281, $0283), then $0116 = -(2 * $0116 * $0293 >> 16) and $0118 =
// (2 * $0118 * $0293 >> 16) - $33 (DSP-4 multiplies). $028B and $028D then move towards
// $0116 and $0118 by at most $1E9E * 4 (judged by sign, as the original). Returns $028D.
uint16_t target_marker_track(void);
uint16_t target_marker_track_view2(void);  // $82:AA7B: target_marker_track for mode 1's second car ($0334-$0346)

// $7E:4E2D = (bits 8-23 of $0213 * $300, a DSP-4 multiply) - $B00, at most $3000 (by
// sign). If $0244 bit 0: $7E:4E35 = ($B0 - 2 * the high word of the 32-bit distance
// $7E:FAB4 - $0224, both at least 0) & $F8. If also bit 2: $7E:4E2D = ((its value + $B00,
// at least 0) / (high word of $FAB6 - $0226, at least 0, + $10, at most $D0)) * 16 - $B00,
// at most $3000 (the division on the CPU's divider). $0114 is left as scratch.
void engine_sound_update(void);

// $8A:C19C: six sprite slots (X = 0, 2, ... $0A): $0800 = the word at $8A:C443 | $2000,
// $0600 = D+$42 (which moves on by $10), $0700 = D+$44, $0500 = 1.
void sprite_slots_six(void);

// $82:AD2C: the two players' race positions. Each of the 20 cars ($35 bytes apart from
// $7E:FAB5; player 1 is car 0, player 2 car 1) has a 48-bit progress (words at +0, +2,
// +$1E, low to high). $0142 (player 1) and $0144 (player 2) count the cars whose progress
// is at least the player's (a subtraction whose sign decides, as the original's CMP, SBC,
// SBC and BMI), the player included. A position that differs from the last one shown
// ($1ED2, $1ED4) is kept there and its message ($25 + position) requested.
void race_positions_update(void);
// a car's handler from the table at $81:F876 by its kind ($FAC5 + car): JSR ($F876,X), Y = car
void cars_handler(uint16_t car);

// $85:B1FF: the race's band table from the two players' line lists (zero-ended, ascending;
// player 1's at $7E:4CFE + $0164, player 2's at $7E:4D4A + $0168, the indices kept in D+$14
// and D+$16 and moved on by an 8-bit INC). Merged into $0486 + Y (Y from 2, or $34 when
// $00B4 is 0; kept in $00C0), each line's flags in $0596 + Y: $02 player 1's, $0C player
// 2's, $0E both, | $80 on each list's first (D+$18, D+$19). The first marks go to $047E +
// X (X = 2, or 0): $39 when the lists start on the same line, else $19 or $29 then $39.
// Ends at the zero both lists end with (stored). Returns the final Y.
uint16_t race_bands_merge(void);
// $85:B2B7: race_bands_merge for the VS race's second pair of views: the lists at $7E:4D96 +
// $0166 and $7E:4DE2 + $016A, by $00B6, the start kept in $00C6, the marks at $0482, merged
// into $050E + Y with the flags at $061E + Y.
uint16_t race_bands_merge2(void);
// $82:AEA4: oam_high_load for the VS race's second sprite table ($1BB6, from D+$88; a tape row).
void oam_high_load2(void);

// $83:E2D7: player 1's car, each frame. $1EBE = $8000; $1EB2 = the byte $0395; $022B =
// car_handling_load(2 * $021F + the word at $86:DAD9 + 2 * ($0395 & $7F)); the car's settings
// from bank $86 by the bytes $0393 ($1EA8, $1EC0), $0397 ($1EB4, $1EB6), $0394 ($1EB8),
// $0396 ($1F30); $1ECA, $1EBA, $1ECC, $1E9C = 0, $1F2C = $1E66, $1EBC = 2 * $0226 & $3E.
// Then, unless the controls are read ($0244 bit 2 clear and $03DC bit 4 set),
// player_road_limits (D = $0200). With the controls ($000C held, $000E pressed, the
// masks at $039D-$03A5): flags in $1E9C (1, 2, 4, 8 and the item's two table bits),
// $7E:2142 = $58 or $109F, and the item in $014C stepped down ($03A5) or up ($03A3) to
// the next one carried (bytes $0397 + item, up to 4); $025C = the byte at $024E + item,
// $1F2E = the item.
void player_frame_setup(void);

// $82:884B: the race paused (Start, from $82:86BB). $0026 bit 4 is set and $03E0 = -4 while
// it lasts; the line word at $7E:4E4D is saved and cleared. "PAUSE" (string $88) and a blank
// (string $8C) take turns every $40 frames in the window (text_centred_line_at, palette
// $4E61; D+$B8 bit 2 asks for the upload) until Start is pressed again (the press taken off
// the pad); then the line string $0233 * 2 is put back and the rest restored ($03E0 = 4).
// L and R held together quit the race instead: returns true there (never run in a movie;
// the ROM waits for $0146 to clear, sets $0446 = $FFFF and leaves its caller for $82:877F).
// With $03E2 bit 2 (never run) it first sets $1E94 to $8000, or to $047B while $1E94 is
// negative.
bool race_pause(void);

// $8A:9D1E: the 20 words at $041C = 0.
void clear_041c(void);

// $80:E8F4: the player's car's blocks (the car is the word $03A8 + D+$94) to $7F:2000 +
// `*x` (block_copy_7f2000): the one $81:D3C9 + 2 * car points at, then block $BE; with no
// car (negative), block $A8 alone (never run).
void car_blocks_7f2000(uint16_t dp, uint16_t* x, uint16_t* y);

// $80:E911: the one block $81:D3F1 + 2 * car points at (car $13 when negative, never run).
void car_block_7f2000(uint16_t dp, uint16_t* x, uint16_t* y);

// $8A:9AF1: the players' names as text lines (text_line_put, bank $81), by the variant (the
// low nibble of $03DC): 0, player 1's ($037E); 2, four names ($03E4, $03F1, $03FE, $040B);
// 1, by bits 4-5: $10 alone, player 1's and the string "PLAYER2" ($8A:9B7D), else player
// 1's when bit 4 is set and player 2's ($03AD) when bit 5 is. Only variant 0 runs in the
// movies.
void player_names_put(void);

// $82:8F8F: the shake ($1F18, with its offsets $1F1C/$1F20), each race frame. With $0231
// clear: $1F18 = $8000. A negative $1F18 starts it: 0, or $30 when the byte $0397 is at
// least 4. Below $98 it runs: offsets -3, 2; $1F18 += 2 * $1E9E; at $98 and up (by its
// multiple of 8) it becomes $B0, and from below $30 to $30 and up it jumps to $98. At $98
// and up it ends (never run in the movies): offsets (rng / 2) * -10 and * 10 (the DSP-4's
// high words), then $1F18 from $82:9139 (below $B0) or $82:913F by a random 0, 2 or 4.
void shake_step(void);
void shake_step2(void);  // $82:9064: shake_step for mode 1's second player (never on)

// $8A:9CB0: slot_order_fill, then whether the player's slot (0; with two players shown,
// 0 or 1: a variant other than 0 whose bits 4-5 are not $10) is among the first five of
// $0D00; clear_041c. Returns the carry it leaves: set when it is not (never run).
bool player_in_top5(void);

// $81:F48B: sound_request_cooldown for player 1's car (its cooldown at $0223: D = $0200), with A, X, Y
// as given. The cooldown path never runs in the movies.
bool effect_request_p1(uint16_t a, uint16_t x, uint16_t y);

// $81:F252: contact between two race objects `x` and `y` (offsets into the object tables
// at $7E:FAB5 on; D = $0100). No contact (returns false) when either has bit 3 or 7 of its
// +$29 flags set, their +$0A words are $18 or more apart, or their +$06 words $40 or more
// apart (each as the sign of the difference, not a true signed compare). Else (after the
// original's PHX/PHY; returns true, the original's carry, only for the swap below):
// - each object's car slot (D+$18 for x, D+$1A for y): object 0 is slot 0, any other none
//   ($FFFF); in modes where $03DC & 3 is set, the table at $81:FE16 by object number (x /
//   $35, the CPU divider; never run);
// - when y's position (+$0C, 32 bits) is less than $60 ahead of x's, x is pushed beside
//   y: x's +$06 = y's +$06 plus $40 (y's +$20 below x's) or minus $40, and x's car (if
//   any, not flagged 4 at $0244) gets that plus $029C in $0206;
// - else the two swap speeds (+$14, 32 bits) and x drops to $60 behind y (+$00, 32 bits;
//   not below its own +$0C: never run). Each car slot recomputes its $0216 (32 bits) as
//   the other's speed * 2 over its own $022B (a 40-step shift-and-subtract division, as
//   written); x's car loses bit 2 of $027C (not flagged 4) and, not flagged 1, its $0225
//   (32 bits) by the drop. When neither car is flagged 4, effect_request_p1($FF24, $8000).
bool car_pair_contact(uint16_t x, uint16_t y);

// $81:F21E: object `x`'s contacts down a chain (D = $0100). Unless object `y` is $60 or
// more ahead of x (+$00, unsigned), D+$3C counts up and, from y along the links at +$18
// ($7E:FACD), car_pair_contact(x, y) runs for each object less than $60 ahead, until one
// hits, the chain leaves that range, or D+$3C (counting down) reaches 0. D+$3C is put back
// to its counted-up value. Returns the original's carry: set when y is $60 or more ahead
// (nothing done) or on a hit (a swap), clear otherwise.
bool car_contacts_chain(uint16_t x, uint16_t y);

// $83:F73E: the view follows car $1EBA (D = `dp`, $0200 in the game; DB = $30), while bit 0
// of D+$44 is set (else nothing: never run). The gap ($7E:FAB5 of the car, 32 bits, less
// D+$25:$27, less $40) / 16 + 8, at most $80, times $1E9E (a DSP-4 multiply) moves D+$25:$27
// on; the new gap is left in $0114:$0116. Reaching or passing it (the gap 0 or below $40
// before the $40) snaps D+$25:$27 to the car's position less $40, clears bit 0 of D+$44 and
// counts $1ECE down ($8000 becomes $118).
void follow_car_step(uint16_t dp);

// $82:B4ED: the race HUD's numbers (D = $0100, DB = $83), unless $0244 has bit 2:
// - $003E = the high word of $0213 * $160 (a DSP-4 multiply), at most $0C (its absolute
//   value: never run);
// - the speed: the high word of $0210 (made positive: never run) * 8 times $3000 ($4D3B
//   when $03A7 is set) on the chip, or $1E94 + 1 while $1E94 is not negative (never run);
//   its digits as tile pairs from $83:A4AC (4 bytes a digit): thousands to $1E96/$1E98
//   (never run), hundreds to $0042/$0044, tens to $0046/$0048, ones to $004A/$004C
//   (blank ones, $0157, where none);
// - $0064/$0066: D+$42 as a tens tile ($83:A486/$A488 from 10/20) and a ones tile
//   ($83:A484 + 2n);
// - a bar of 8 cells from $0258 (0 below 9 while $0297 is negative): $0074, $006C-$0072
//   ($2959 empty, $295A full, $295C partial) and the partial cell's 8 rows at $0080-$008E;
// - $00A0 from $83:8C35 by $025B, $00A4-$00AA from $83:A4D4 by D+$4C.
// Then the car's map block: track_map_block_restore at D+$50, track_map_dot_put with $0226/$0235, D+$50 = the
// block's offset (two players' blocks: never run); and race_message_update on the
// messages at $7E:4E3D/$0233/$7E:4E45/$7E:4E4D (written back after).
void race_hud_digits(void);
void race_mode_1(void);

// $83:F7F9: the player's car moves on (D = `dp`, $0200 in the game; DB = $30 inside, $83
// after). By D+$44: bit 5 clear: position D+$25:$27 += $1E9E * D+$10 (unless bit 0); bit 5
// set, bit 0 clear: bit 8 set: D+$5E counts down by $1E9E, else (D+$5E 0) D+$70 drops by
// 4 * $1E9E, ending at D+$72 (the end below); bit 8 clear: D+$70 rises by 4 * $1E9E to at
// most $100 and the position moves by $1E9E * D+$70, ending when D+$26 reaches D+$5E. The
// end: D+$44 loses bits 5 and 8, gains bit 7, D+$1A = 4, effect $FF2A for $1EBE. Bit 7 of
// D+$44 on entry clears bit 3 of the car's flags ($7E:FADE + $1EBA). Then car_lap_check,
// and every track segment (256 position units) crossed runs its object (the entry at
// $7E:8CB3 + 4 * the segment, wrapping at 4 * $019A) through its kind's handler (the
// table at $83:7FFE, kinds 1-104: the hit tests and pickups, D+$53 markers, a stop
// marker setting D+$5E), with $011E summing the road's curve ($7E:3DEC) less D+$0C. D+$2D:$2F
// = the position's change.
void car_track_step(uint16_t dp);

// $82:D8C6: one car's dot on the mini-map (DB = $30). Its place in the map table at
// $7E:4F31 is `at` (4 bytes a step), or, when the $82:DC68 entry for $047B is negative and
// D+$14 is not 0, the start (D+$14 negative) or the end (($019A - 1) / 4, a multiple of 4)
// of the track. A DSP-4 sprite entry (dsp4_sprite) gets x = the table's byte 0 + $BE, y =
// (`y` + its byte 1) & $FF and the attribute `attr`; a shown entry's two words go to
// $1576/$1578 + $0184, which moves on by 4.
void minimap_car(uint16_t y, uint16_t at, uint16_t attr);

// $82:F2B3: the player's position $0226 crosses the track's segments (the 20-byte entries
// at $84:0000 + $019C; D = $0100). An armed jump ($0226 at or past $1EDE) first moves
// $0226 and $023E by $1EE0, rebuilds the road's curve at $7E:3DEC/$3E2C for row $1EDE
// (moving $0206/$0202 and setting $020C, $1EC2:$1EC4), and disarms ($1EE0 = 0, $1EDE =
// $7FFF). Then each segment whose start is $3F or more behind $0226 + 1 (the cursor $1E5E)
// runs its kind's handler (byte +2: the table at $82:F374): nothing; with bit 15 of $1E66,
// $0204:$0206 += $1EC2:$1EC4 and the segment's jump is armed ($1EDE = start + $3F + its
// +$10, $1EE0 = its +$12, $020A = $020C = 0), else $0226 and $023E move by $1EE6 (then 0);
// or $1E66 = 0 (never run). A second cursor ($1E60) follows each start $0226 + 1 reaches,
// setting bit 1 of D+$2A (cleared first).
void player_segment_step(void);

// $82:FA4F: player_segment_step for the second player: its place $02D9 (and $02F1), its
// jump $1EE2/$1EE4, its cursors $1E62/$1E64, its road rows at $7E:436C/$43AC, its words
// $02B5-$02BF (as $0202-$020C), $1EC6/$1EC8, $1E68 and $1EE8; the same segment table
// ($019C) and handler kinds (the table at $82:FB10).
void player2_segment_step(void);

// $82:A9AF / $82:A9B3: JSR player_segment_step / player2_segment_step; RTL (reached by JSL
// from bank $85).
void player_segment_step_long(void);
void player2_segment_step_long(void);

// $82:AE15: the sprites' high table from the DSP-4 (D = $0100): command $0006, native
// (dsp4_high_table), its 16 words (the chip's high bits of the sprites the earlier commands
// placed) to $1776 + D+$8E; then the sprites left unused, from
// D+$86 to D+$8E + $200, moved off screen ($E0E0 every 4 bytes from $1576 + D+$86; a
// count below 4 bytes is taken as 65536).
void oam_high_load(void);  // (the VS race's too, dsp4-0e-2)

// $82:D934 / $82:D988: one object's sprite streamed to the DSP-4 (D = $0100; a $09 sprite
// stream is open): seven words, native (dsp4_objects_scenery; the object's rows $386C, $38EC, then $35EC
// and $37EC, or $366C and $386C, at D+$14; D+$20, D+$22; D+$26 | D+$3A, or | $1000), then
// its parts from the list at $7F:0000 + the object's graphics place ($7E:6591 slot of
// $86:0000 + D+$24, plus $86:0002 + the part set's offset): $82:DDBF. Two lists, each
// 6-byte parts (a nonzero word, two more), ended by a 0 word; each part's answer is pairs
// of OAM words (to $1574 + Y, Y from D+$84 on, 4 bytes a pair) while the chip's flag is
// not 0. Y reaching D+$1A fills the buffer: the part's other answers are dropped, the open
// lists ended (a 0 word each) and the result is true. D+$84 = Y. (The VS race's too: dsp4-0e-2.)
bool sprite_put_rows_a(void);
bool sprite_put_rows_b(void);
// $82:CAE5: as sprite_put_rows_a with the rows $37EC, $38EC, $35EC, $37EC, and the part set
// looked up at $84:8080 (not $84:8000).
bool sprite_put_rows_c(void);
// $82:DCEC: object kind 0's handler: as object_sprite_shadowed up to D+$22, then
// sprite_put_rows_c, and, unless that filled the buffer, D+$22 = 0, D+$24 = $BC30 and
// sprite_put_rows_c again. No movie or the TAS runs it.
bool object_sprite_kind0(uint16_t x);

// $82:DEA8: sprite_parts_stream for a parts list in ROM, at $86:0000 + `x` (D = $0100; a
// $09 sprite stream open). Returns whether the OAM buffer filled (the original's carry).
bool sprite_parts_stream_rom(uint16_t x);
// $82:DDBF: an object's two parts lists at $7F:0000 + x streamed (DSP-4); true when the sprite
// buffer filled.
bool sprite_parts_stream(uint16_t x);

// $82:D267: a car's sprite head to the DSP-4, native (dsp4_objects_car; a sprite stream open):
// the row $7E:386A + `x`, $9000, the car's word $7E:FAB4 + `y`, twice its height ($0243's
// byte, signed (never run when negative), + $33 + D+$34), 0, D+$32, its frame (the word at
// $83:ACEC + (its $FAB5 / 2 & $7E) + the row $39EC at D+$14), 0; the chip's answer word to
// D+$2A, which it returns.
uint16_t car_sprite_head(uint16_t x, uint16_t y);
uint16_t car_sprite_head2(uint16_t x, uint16_t y);  // $82:D863: mode 1's second player's ($02F6)

// $82:DAFD / $82:DB4D: a track object's sprite (D = $0100): D+$24 = the graphics word at
// $86:AF06 + `x`; for the object at $7E:8CB3 + D+$1C: D+$20 = its place (its byte * 16, a
// signed 12-bit value), D+$26 gains its bits 8-10 (of the word at +1) moved up one. The
// first: D+$22 = the height at $84:A200 + (($0024 - its word at +3) & $3E) less (its +2
// byte's high nibble * 8) and $20; then sprite_put_rows_a. The second: D+$22 = 0, then
// sprite_put_rows_b when its +2 byte has bit 4, else sprite_put_rows_a. Return their result.
bool object_sprite_raised(uint16_t x);
bool object_sprite_flat(uint16_t x);

// $82:DB87: a track object drawn as a group of four sprites (D = $0100): D+$24 = the graphics
// word at $86:AF06 + `x`, D+$26 gains the object's bits 8-10 moved up one, D+$22 = 0, D+$20 =
// its place p; then by bits 4-5 of its +2 byte (the table at $82:DBAA): sprite_put_rows_a
// at p, -p, -p - $80, p + $80 (kinds 0, 3); _a and _b at p, then at -p (kind 1); or _b at
// the four places (kind 2). It stops at the first that fills the buffer; returns its result.
bool object_sprite_group(uint16_t x);

// $82:DA48: a track object with a shadow (D = $0100): D+$24 = the graphics word at $86:AF06
// + `x`; for the object at $7E:8CB3 + D+$1C: D+$20 = its place, D+$26 gains its bits 8-10
// moved up one, D+$22 = the height at $84:A200 + r less $40 (r = ($0024 - its word at +3) &
// $3E); sprite_put_rows_a; then, unless that filled the buffer, D+$22 = 0, D+$24 = $BC30
// and sprite_put_rows_b when bit 4 of the word at $7E:8CB5 + r is set, else _a (the
// original tests the word at r, not at the object). Returns the last one's result.
bool object_sprite_shadowed(uint16_t x);

// $81:8527: one sprite part streamed to the DSP-4 (D = $0100; a sprite stream open): `x`,
// D+$32 - 8 and D+$16, native (dsp4_objects_part); then its entries, OAM word
// pairs to $1574 + *y (*y moving on by 4 a pair). *y reaching D+$1A ends it at once: the
// result is true (the buffer filled; never run). Returns false otherwise.
bool sprite_part_put(uint16_t x, uint16_t* y);

// $81:8487: a bar of sprites `length` pixels long centred on `at` (D = $0100; a sprite
// stream open; RTL). 0: two 0 words, nothing else. Else D+$32 = `d32`, D+$14 = length | 1,
// D+$16 = at - D+$14 / 2; a 0 word, then sprite_part_put of the first part ($20F6) and the
// middle ones ($20F7) every 8 pixels while D+$14 (8 less each) stays positive, and the end
// ($60F6, mirrored) moved back by the rest; D+$14 and D+$16 as they were, a 0 word, D+$84 =
// the OAM place (native: each 0 word a dsp4_objects_list_end). The buffer filling up (never
// run): the part's other answers dropped, a 0 word,
// D+$84 set, D+$14/D+$16 not put back (the original returns with them still on its stack).
// Returns whether it filled.
bool sprite_bar_put(uint16_t length, uint16_t at, uint16_t d32);

// $85:9ADB: the race's starting grid (D = $0100; RTL). The 20 cars' records at $7E:FAB5
// ($35 bytes each) cleared and numbered (+$28 = 0, 1, ...; +$1E = $FFFF, +$2B = $019C, +$2D
// = $7000, +$1C = the lane D+$1A, which moves on by $200 a car up to $C00 and past the two
// players' lanes (($0391 / $03C0 & $FF00) * 2)); each car's forward offset +$22 = its
// $85:9DDF entry less a random 0-$1F less D+$1E (the variant's $85:9FA7 byte plus the
// track's entry in $85:9E2F, $85:9E8D or (variant 0, never run) $85:9EEB) and +$24 = its
// $85:9E07 entry less the track's $85:9F49 one; a random drift +$26 (redrawn while it lies
// in -$10..$0F; 9 bits, signed). The players' lanes written to their cars; each car in the
// order at $1E6A placed from $019A - $14 on (one apart, side $40 / -$41 alternating) and
// staggered (+$31 by $600, +$33 by $300 a place); then the players' places ($0225 / $02D8
// = their cars' 32-bit place less $4040), the section seeks and segment steps, and their
// sides ($0204/$0206, $02B7/$02B9) from their cars.
void race_grid_setup(void);

// $82:A28B: the race's state reset before a race (D = $0100): the players' and the race's
// words cleared or set to their start (the second player copies the first's car $0393/
// $0395 unless the variant's bits 4-5 are both set, moved on one unless its car is 5); 8
// tables of 4 words at $7E:272C on = $18A6; the two players' colour offsets ($4E55-$4E5F)
// from their palettes' $6A33/$6B33 (5-bit channels less 6, 7, 8; the first player's with
// bits $20/$40/$80); the cars' order $1E6A = $0446's byte * $35 (DSP-4); race_grid_setup;
// $11 bytes from $83:A411 to $7E:4CCC; the players' $1E-byte car records from $85:A118 +
// $1E * their car ($0392, $03C1; DSP-4) to $7E:2140 / $215E; track_palettes_load; $1E66 =
// $1E68 = 0; 40 entries from $97:A2B8 each to four words at $7E:2000 + 8n; $0446-$0458 =
// $FFFF.
void race_state_reset(void);
// $82:8428: the race setup's first piece (screen, vectors, track, reset, graphics), up to the
// $047C test before the sound loader.
void race_load(void);
// $82:854B: the race setup's sound piece, unless $047C's bit 15 (a demo): wait for the fade
// (wait_03e0), the race's sound set, master volume $7F, $045F = 1 unless bit 2 of $03DD.
void race_sound(void);
// $82:8342 up to the mode's call; $82:83BB after it, up to the RTL (the race wrapper's two halves).
void race_wrapper_head(void);
void race_wrapper_tail(void);
// $82:8342 whole (port request C): a race, by the mode in $03DC's low two bits (0: the one-player
// race; 2: the VS race; 1, $82:89B5, never ran). Composed of verified rows joined at their cuts.
void race_wrapper(void);
// $82:8428 (mode 0): the one-player race whole, from its setup to race_end.
void race_mode_one(void);
void race_debug_select(void);  // $82:878A (two-race-55): the debug track select (INFODATA, Select in a race)
// $82:856D: the race setup's track piece (counters, the track, a frame's waits, the vectors, the
// road's first frame, CLI), up to the race loop at $82:8645.
void race_track(void);
// $82:856D up to the first wait; $82:85D6 from that wait up to the race loop.
void race_track_build(void);
void race_track_start(void);
void race_track_start_head(void);  // $82:85D6 up to the road's first frame
void race_track_start_tail(void);  // $82:860C
// The race loop ($82:8645): its head up to the wait, the wait ($82:8656), the body after it up to
// the jump back ($82:865B; true when the loop ends).
void race_frame_head(void);
void race_frame_wait(void);
void race_frame_body(void);
// $82:867B: the race loop's rest after the frame drawn (flags, buttons, the race's end; true when the
// loop ends).
bool race_frame_rest(void);
// $82:8776: the race loop's way out (the cars ordered, DMA and interrupts off, a frame's wait).
void race_end(void);

// $81:E812: the 20 cars' frame (D = $0100; DB = $7E inside, $83 on return; RTL). The race
// order $1E6A (20 car offsets, last place first) linked both ways (+$1A back, +$18 on,
// round). Each car (+$35 apart from $7E:FAB5) keeps its place (+$0C/+$0E = +$00/+$02) and
// side (+$20 = +$06), +$12 = 0, and runs its handler (+$10, the table at $81:F876: the road,
// a player, the second player, nothing, or one of four records). Then, until nothing wraps:
// the order sorted by place (a car moved up past each car whose place's high word is
// lower, the links rebuilt at each swap; equal high words run car_contacts_chain; a
// difference of $8000 or more counts as in order); the cars past the lap's end
// ($019A, on the middle word +$01) from the leader down put back by a lap, rotated to the
// end of the order, +$1E counted up, flag bit 0 set and +$2B = $019C; or, when the leader
// has not wrapped, the cars behind the line (+$01 negative) from the last up put forward by
// a lap and rotated to the front, +$1E counted down and bit 0 cleared. The original's
// forward wrap skips the 15th to 17th cars (a branch over their code), and does not count
// the last car it wraps. Last, each car that wrapped forward (bit 0 without bit 1) with +$1E
// = $1F06 gets bit 2 and its number (+$28) at $0446 + $1F08 ($1F08 counted up); bits 0 and 7
// cleared; the links rebuilt.
void race_cars_frame(void);

// $85:B3A9 (every race frame) / $85:B36F (5 entries on the 60k movie): the race's road for
// the frame (RTL): road_rows_project, road_rows_project2, the scroll tables, the bands
// merged (race_bands_merge's result is returned). $85:B3A9: then $1E46 = $00D0, $1E48 =
// $00D2, $016C/$0170 = $015C/$0160, $01DC = $00E0. $85:B36F: $1E46 and $1E4A = $00D0 before
// the scroll tables, then $016C-$0172 = $015C-$0162, $01DC and $01DE = $00E0.
uint16_t race_road_frame(void);
uint16_t race_road_frame_alt(void);

// $8A:84B9 (never run): 16 objects (2 bytes apart) in four tables: $0510/$054C/$0588 =
// $FFFF, $0810 = $0402 and $084C/$0888 = $0403, $0710/$074C/$0788 = $FE84 + 15 each, and
// three rng_next words ($8A:8506, a fourth copy, on D+$10) at $0610/$064C/$0688 (the
// last also in D+$88).
void objects_scatter_init(void);

// $82:8961: the HUD's four markers and its badge, then race_hud_digits (a tail jump). Word
// $7C57 + i of VRAM gets tile $0157 where byte i of $81:0398 is 0 (the original steps over
// the others by reading $2139); with $03A7's low byte set, four words of $83:A4FC go to
// $7F45-$7F48. hud_markers_put is that part alone (up to the tail jump).
void hud_markers_put(void);
void hud_markers_write(void);

// $83:EAC6: the player's car for the frame (D = `dp`, the player's record: $0200; DB = $30
// inside, $83 on return). All its DSP-4 use is command 0 (products); a write that skips an
// unread answer word is the original's idiom. With $1ECE set (the car follows another,
// follow_car_step) only the view's distance D+$12/D+$14 moves. Else: the race's warnings
// (sound_request_cooldown), the speed D+$16/D+$18 stepped $1E9E times (the throttle $1EA6/$1EA8, the
// drag by its square), the view's distance, the engine's pitch and gear (D+$1F, D+$3A by the
// tables at $86:DAD9 and $86:DCF7-$DD1B), the drags into $013A/$013C, the road's slope
// D+$9E, the side speed D+$21 (eased back, the steering), the side D+$04/D+$06 (kept within
// $280), the items under the car (D+$53, by the table at $83:F54B), the counters D+$48/D+$4C/
// D+$97, and D+$1E's byte. $83:F6E1 (car_step_product, never run) is a 32 x 16 product.
void player_car_frame(uint16_t dp);

// $83:E241: player 1's car for the race frame (RTL): the frame counted at $7E:4CDD + $1E9E * 2
// (by how many steps it took), player_frame_setup, then with D = $0200 (player 1's record)
// player_car_frame and car_track_step.
void player1_frame(void);

// $82:DAAF: a track object's sprite (D = $0100), as object_sprite_raised but its height the
// table's less $40; sprite_put_rows_a on either side of its +2 byte's bit 4 (the original's
// two JMPs go to the same place). Ran in the TAS only.
bool object_sprite_hover(uint16_t x);

// $82:CBD4: the race's sprites streamed to the DSP-4 (D = $0100; DB = $30 inside, $83 on
// return; a tape row). All native (the chip's sprite list): first command $03 and the two
// players' mini-map dots (minimap_car); the player's place in the race order (D+$28). Then
// command $09 and, row by
// row (D+$14 by 2 up to D+$90): the row's track object ($7E:8CB3 at D+$16, moved on by the
// armed jump and the segment's end; drawn by its kind's handler at $82:80CE, or an empty
// entry), then each car whose place ($FAB6) is this row (D+$2C, from the race order): the
// player's car (its shadow car, marker, body, bar and item) or a rival (its head, the road's
// edges, a band by its turn against the road's, its parts). It ends when the OAM buffer
// fills or the rows run out: a 0 word and $8000, the near object's highlight
// ($1DFE-$1E04), $0186 = $0184, and $1E52-$1E56 from $023A. Kind 0 (object_sprite_kind0)
// runs in no movie or the TAS; kind 9's handler entry is $0000 (no routine: the original
// would run WRAM as code), and no track places it.
void object_sprites_stream(void);

// $82:8923: the race frame's drawing (D = $0100). The sprite pointers D+$86 and D+$8E start
// at 0, or at $220 with the second buffer ($00B4 set); then the road (race_road_frame), its
// rows (road_rows_stream), the shake (shake_step), the objects' and cars' sprites
// (object_sprites_stream), the view's targets (target_marker_track), and the sprites' high table
// (oam_high_load, its JMP). race_frame_draw_body is that part alone (up to the tail jump).
void race_frame_draw(void);
void race_frame_draw_body(void);

// The race choice ($80:D168) in parts: the bar's closing ($80:D16C), the bar's lines and
// scroll ($80:D17F), the pre-race load ($80:D1B4; returns the length the setup's end uses),
// the setup ($80:D269) and its end ($80:D3BA).
void race_start_close(uint16_t dp);
void race_start_bar(void);
uint16_t race_start_load(uint16_t dp);
void race_start_setup(void);
void race_start_setup_end(uint16_t len);

// A frame of the pre-race screen ($80:D475, race_start_frame_draw; true when its fade is done
// and it ends with race_start_end, $80:D668).
bool race_start_frame(uint16_t dp);
void race_start_frame_draw(uint16_t dp);
void race_start_end(uint16_t dp);

#endif
