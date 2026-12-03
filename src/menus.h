// SPDX-License-Identifier: GPL-3.0-or-later
// src/menus.c: the menus, the championship and the options (two-race-90: split from misc.h; misc.h includes it).
#ifndef TG3000_MENUS_H
#define TG3000_MENUS_H

#include <stdbool.h>
#include <stdint.h>

// If $013C >= 10: set the word at $0D04 + ($013C - 10) to 4 when $015A is odd, else 0.
// (With $013C < 10 the original returns with Y still on the stack, i.e. through a bogus
// return address; no movie reaches that, and this C does nothing then.)
void text_odd_half_shift(void);

// Append byte `b` to the buffer at $7F:7D00 (index $0158, then +1) and count it in the
// byte $0160.
void byte_buffer_push(uint8_t b);

// byte_buffer_push of a space ($20).
void byte_buffer_space(void);

// Push spaces until the byte count $0160 (as a word, with $0161) equals `count`.
void byte_buffer_pad(uint16_t count);

// Push the end marker $80 and reset the count word $0160.
void byte_buffer_end(void);

// Push `value` in decimal as ASCII digits, without leading zeros ("0" for zero). Leaves
// $015A = 1 (a digit was pushed; untouched for zero) and $015C = 0 (the remainder).
void byte_buffer_decimal(uint16_t value);

// $01FB = $11 / $13.
void sfx_click(void);
void sfx_click_at(uint16_t dp);  // (two-race-2: on the caller's direct page)
void sfx_confirm(void);
void sfx_confirm_at(uint16_t dp);  // (two-race-2: on the caller's direct page)

// $01CC = x, byte $01CE = a, $01E3 = 0, $01E1 = 9.
void type_text_switch(uint8_t a, uint16_t x);
void type_text_switch_at(uint16_t dp, uint8_t a, uint16_t x);  // (two-race-2: on the caller's direct page)

// Shift the 48-bit number D+$46 : D+$44 : `low` right by 4 (D+$44 and D+$46 keep the
// result) and return its low word shifted right by 12 more (lsr_n; *carry = the last bit
// out): bits 16-19 of the original number.
uint16_t bcd_digit_take(uint16_t low, bool* carry);

// $0142 = the five BCD digits of $0144 (four nibbles, low first) and $0146 (its low
// nibble) as a binary number (weights 1, 10, 100, 1000, 10000 at $8A:CABA), taking the
// digits off with bcd_digit_take (which shifts $0144-$0146 right by 4 each time). Returns
// the A it leaves: the last sum, or 0 if the last digit was 0.
uint16_t bcd_to_binary(uint16_t a);

// If the byte `b` is not zero: store it at $1B30 + x (an 8-byte ring) and return
// (x + 1) & 7; else return x.
uint16_t sfx_queue_push(uint8_t b, uint16_t x);

// Shift the inverse of bit 0 of `a` into the word $0156 (from the right) and add it to
// the word $0158. Returns the new $0158.
uint16_t pad_present_bit(uint16_t a);

// Set to $FFFF each of the seven words $01CF-$01DB that equals $01DD.
void type_cells_unmark_cursor(void);
void type_cells_unmark_cursor_at(uint16_t dp);  // (two-race-2: on the caller's direct page)

// byte_buffer_decimal of $015E, after a space if it is below 10 (signed): two columns.
void byte_buffer_decimal2(void);

// Queue the request bytes $01FB, $01FC, $02FB, $02FC (non-zero ones; sfx_queue_push into the
// ring at $1B30, write index $1B24) and clear them; then, if the ring is not empty, take
// one (read index $1B26): $0463 = it | $FF00, $0465 = $FF00, $0467 = 0 (byte).
void sfx_queue_send(void);

// The 8 decimal digits of `value` as BCD, ones in the low nibble, by dividing by 10 on
// the CPU divider; left in D+$16 (low word) and D+$18 (high word). Returns it.
uint32_t binary_to_bcd(uint16_t dp, uint16_t value);

// $0156 = $0158 = 0, then pad_present_bit of the words $0018, $0014, $0010, $000C in turn.
// Returns the final $0158.
uint16_t pads_present_count(void);

// For each non-zero word p of the zero-terminated table at `table` (24-bit; the original
// reads it through DB), menu_flags_init of the list at p + 4 in the same bank. D+$4A = the
// table's address.
void menus_flags_init(uint32_t table);

// $0142 in BCD into $0144 (four digits, ones lowest) and $0146 (the ten-thousands), by
// repeated subtraction of the weights at $8A:CABA; $0142 ends as 0.
void binary_to_bcd5(void);

// Shift the 32-bit numbers $0390:$038E and $03BF:$03BD left (money_shift_up12) or right
// (money_shift_down12) by 12 bits, one bit at a time. Return the last bit shifted out of the
// second number.
bool money_shift_up12(void);
bool money_shift_down12(void);

// Set the byte $0D23 + i, i = the byte at $8A:C599 + (D+$3C - 10), from the flags byte
// $1516 + x: bit 7 set -> $E0; else bit 6 clear -> $E7; else its low 5 bits from the
// byte at $8A:C5B7 + (D+$6E & $1F) (D+$6E then counts up, as a byte). Returns the byte.
uint8_t menu_item_colour_set(uint16_t x);

// The first of the words $000E, $0012, $0016, $001A with bit 11 set (else, the first with
// bit 10) has that bit cleared, and then, for the object x: on bit 11, unless the word
// before D+$4A in bank $8A is $FFFF; on bit 10, if the word 8 bytes after D+$4A is not
// zero: clear bits 0 and 6 of $1516 + x, set bits 0 and 6 of $1514 + x (bit 11) or
// $1518 + x (bit 10), zero D+$64, D+$66, D+$6E, and menu_sfx_click. Returns 11, 10 or 0
// (no bit found).
int menu_focus_updown(uint16_t x);

// $8A:A050 (long; D = $0100): when D+$8E is not 0, upload_7f_to_3000, oam_from_objects
// and count $0164 (every 8th count also $0166); then pads_present_count. Returns its result.
uint16_t menu_vblank(void);

// $8A:BF2A: copy the zero-ended string at $0D40 to $0D60, a space after every 4 bytes
// (counted from the start, the zero included).
void string_space_fours(void);

// $8A:9F64: bit 12 of $03DC set while D+$52 is not 0, else cleared.
void flag_03dc_from_52(void);

// $8A:9AC9: D+$56 lines of text from $8A:9DEE (zero-ended strings, one after another)
// into the text map at $7F:7918 + D+$54, each with its zero; D+$54 moves on by 16 a line.
void text_lines_copy(void);

// $8A:9F76: $0D7E counts down; at 0 (never run): $03DC = $2000 | a random 0-2 (rng_next's
// copy at $8A:AE9B, its low two bits, 3 taken as 2) and D+$6C + 1. Returns A as the
// original leaves it (the caller's A while counting).
uint16_t timer_0d7e_tick(uint16_t a);

// $8A:99E2: line `x` / 2 (16 bytes a line) of the text map at $7F:7918 pushed to the byte
// buffer (byte_buffer_push), up to its zero.
void text_line_push(uint16_t x);

// $8A:99D0: D+$66 = $28.
void slot_end_default(void);
// $8A:96C2: D+$40 + 1, returned.
uint16_t results_frame_count(void);

// Reset a block of direct-page state: $01CC = x, byte $01CE = a, $01C8 = y, $01CA = 0,
// the eight words $01CF-$01DD = $FFFF, $01C6 = $01E3 = 0, $01E5 = $0100, $01E1 = 9,
// $01F6 = $01F8 = 0, $01F9 = $19.
void type_text_start(uint8_t a, uint16_t x, uint16_t y);
void type_text_start_at(uint16_t dp, uint8_t a, uint16_t x, uint16_t y);  // (two-race-2: on the caller's direct page)

// binary_to_bcd5 of the words $038E and $03BD, each result back in place as 32 bits
// ($038E:$0390, $03BD:$03BF), then money_shift_up12. Returns its carry.
bool money_to_bcd(void);

// The inverse: money_shift_down12, then bcd_to_binary of $038E:$0390 into $038E and of
// $03BD:$03BF into $03BD. Returns the second result.
uint16_t money_from_bcd(void);
void results_nmi_none(void);

// Append the words (a, x, y, D+$14) to the four tables $1900, $1940, $19C0, $1980 at
// index D+$8C, then advance it: D+$8C = ((index + 2) & $3F) + D+$8A (32 entries in a
// ring, D+$8A choosing the ring). Returns the new index.
uint16_t vram_queue_push_dp(uint16_t dp, uint16_t a, uint16_t x, uint16_t y);

// Clear the object tables' first column ($0500-$05F7) and the slot counter $018C.
void clear_object_slots(void);

// $0D90 = $013C * 8 - $1C and $0D78 = $015A * 8 (targets for step_toward_0d68/0d70).
void menu_frame_target_set(void);

// Skip `n` zero-terminated strings starting at bus address `list`, returning the
// address of the next one (also left in $0144). The original steps over each terminator
// with an 8-bit increment of the pointer's low byte, so a terminator at $xxFF wraps
// within the page; that quirk is kept.
uint16_t string_list_nth(uint32_t list, uint16_t n);

// Shift the 32-bit value at $0118 (high word) : $011A (low word) left by 4 and return
// the 4 bits shifted out (a nibble reader).
uint16_t take_nibble(uint16_t dp);

// Show or hide seven objects by the mask word for $0158 (table $8A:9FF9): object i
// (offsets at $8A:9FE9) gets bit 7 of its $1516 flags cleared when mask bit i is set,
// set otherwise. $0158 is 0-5 in the game.
void menu_items_mask_apply(void);

// Fill the 32x64 map of words at $7F:0000 with tile $003D (a blank).
void clear_tilemap_7f(void);

// $0192 += $0DCA.
void password_checksum_add(void);

// Clear the 16 words $0DAC-$0DCB.
void password_bits_clear(void);

// $01FB = $11 (or $13 for menu_sfx_confirm) and $0D7E = $0A8C.
void menu_sfx_click(void);
void menu_sfx_confirm(void);
// $8A:A4AF: the same with $12 (the password screen's refusal), A not kept.
void menu_sfx_error(void);

// The 16 words $0DAC-$0DCB are a 256-bit number, $0DAC the most significant word.
// password_bits_pull shifts it right `count` times (1-65536; 0 means 65536): the first bit in at
// the top is *carry, the next ones are taken from the top of $0146 (which fills with 1s);
// returns the bits shifted out at the bottom (last one in bit 0) and leaves the last
// $0146 bit taken in *carry.
uint16_t password_bits_pull(uint16_t count, bool* carry);

// The password text at $0D40: (bits / 5) + 1 characters of 5 bits each, shifted out of
// the big number (password_bits_pull), then two characters from $0192 (its bits 0-4 and 5-9),
// then a 0 word; characters from the 32-entry table at $8A:BC5F. Returns the last
// character word; *x the offset of the terminating word, *y the last table index.
uint16_t password_encode(uint16_t bits, uint16_t* x, uint16_t* y);

// $8A:BB99: the password's bits. The 256-bit number is cleared (password_bits_clear), then each
// field of the table at $8A:CF61 (6 bytes: a 24-bit address, a shift, a width; a zero
// word ends it) goes in: the word at the address shifted right, XOR the width's mask
// ($8A:BC3D), pushed in with password_bits_push. D+$48, D+$92 and the bit count D+$84 start at 0;
// returns the bit count.
uint16_t password_pack(void);

// Shift the 256-bit number left `count` times (0 means 65536), feeding in the bits of
// `bits` from bit 0 up; after each shift $0184 += 1 and password_checksum_add ($0192 += $0DCA).
void password_bits_push(uint16_t bits, uint16_t count);

// The 16-bit sibling of take_nibble: A = the top 4 bits of $011A, which is shifted left 4.
uint16_t take_nibble16(uint16_t dp);

// Take a free slot (word 0 in $7F:7FBC + slot, slots 0..$0166 step 2) whose kind
// ($041C + slot) is $0168; if there is none, lower $0168 and look again, down to kind 0.
// The slot taken is marked $FFFF and stored in *slot. Returns false when even kind 0 has
// no free slot (*slot = $0166 then).
bool slot_take_best(uint16_t* slot);

// $0154 += $10, $0156 -= 1.
void text_line_next(void);

// $8A:9B85: the zero-ended string at bank `bank` : `at` (kept in D+$62/$64) copied, its zero
// included, into the map at $7F:7918 + D+$54; then text_line_next (next line). Returns the
// string's length.
uint16_t text_line_put(uint16_t at, uint16_t bank);

// $0168 = the largest of the 20 slot kinds at $041C (largest by the sign of the
// difference, as the original's BMI does), starting from 0. Returns it.
uint16_t slot_kind_max(void);

// For each 8-byte record of the list at bus address `list` (the original's A + 4, bank DB)
// until a zero first word: the word at $1516 + (word 4) = word 6. $0160 follows the
// record pointer.
void menu_flags_init(uint32_t list);

// $86:CE4A: eight rows of $38 bytes copied within bank $7F (MVN) from `*x` to `*y`, the
// destination rows 8 bytes further apart ($40). Both indices move on.
void rows_7f_copy8(uint16_t* x, uint16_t* y);

// $80:C31A: the block at [D+$C4] (low WRAM): $60 bytes from $9B:8000, then $20 from
// $80:B2D2, then the words $0E03, $40, $109F, 0 at +$102 and $0E03, $40 at +$122.
void block_c4_build(uint16_t dp);

// $80:EBCE: a queue reset (D = `dp`): D+$CC, D+$C6, D+$D1 = 0, D+$E5 = $80, D+$E1 = $40, and
// the list at $7F:(D+$5E) = 28 words $FFFF then $FFFE.
void queue_7f_init(uint16_t dp);

// $8A:9BF6: the text map cleared: D+$60, D+$14, D+$58 = 0, the words $7F:7918-$7A59 and
// $7F:7FBC-$7FE3 = 0.
void text_map_clear(void);

// The results by variant (bits 8-9 of $03DC: 0, $100, else): the byte at $85:D501,
// $85:D530 or $85:D55F + $0444 (variant 0 never runs in the movies).
// $84:A31B: when that byte is set, $036C moves on by 4.
void result_slot_step(void);
// $84:A34B: when it is set, the word $036E + (the word at $85:D590 + (0, $1C or $44 by
// variant) + $036C) counts up.
void result_tally(void);
// $84:A31E / $84:A34E: the same for track `track` (their second entries, past the LDX $0444:
// the password's tally of the tracks before $0444, $80:8AA4).
void result_slot_step_at(uint16_t track);
void result_tally_at(uint16_t track);

// $80:E8CE: the player's name (bytes at $037E + D+$94, up to its zero) to $7F:2000 + `*x`,
// then the words $0100 and $1400. `*x` moves past them, `*y` ends at the zero.
void name_copy_7f2000(uint16_t dp, uint16_t* x, uint16_t* y);

// $84:A4ED: the results reset. $0444 = 0; $16 bytes from $83:85AB to $0368, $0F from
// $83:85D1 to $038E and from $83:8600 to $03BD (MVN); the ten words at $0446 = $0100,
// $0302, ... (+$202 each); $036C = 0. With bit 1 of $03E2 (never run): the bytes $0398,
// $0399, $039A, $039C, $03C7, $03C8, $03C9, $03CB = 1.
void results_init(void);

// $8A:9CF8: the slots' order. The 20 slot words at $7F:7FBC = 0; slot_kind_max (the largest
// kind) and slot_end_default (20 slots); then each slot slot_take_best takes (largest kind first)
// goes to $0D00 + Y as its index (slot / 2), Y moving on by 2, until none is left.
// Returns the final Y.
uint16_t slot_order_fill(void);

// $8A:9AA5: the results text: D+$54 = 0, then variant_lines, player_names_put and
// text_lines_copy.
void results_text_build(void);

// $80:8199: the saved data sealed: $0366 = the sum of the $78 bytes at $0368 ^ $7645,
// then the $7A bytes from $0366 copied to $7E:FA3B (MVN).
void save_data_seal(void);

// $8A:C355: with bit 12 of $03DC, both players' money = player 1's + 75,000 (decimal: the
// low word + $5000, the high word + 7 and the carry). Never run in the movies. *overflow
// becomes the V of its last decimal add (kept without bit 12).
void money_skip_bonus(bool* overflow);

// $8A:C1C6: a text screen (D = $0100). $0D7C counts up; the text box is columns 0-$1F
// (D+$3E, D+$40), D+$68 = 0, D+$86 = 1, D+$3C = 3; 97 words from $8A:C8E4 go to VRAM $1000
// on; 28 tiles $0502 to $7F:0184 on; the string at $8A:`str` is printed centred
// (text_print_centered); then the 128 tiles at $7F:0080 lose bits 10-12 (their palette).
void text_screen_init(uint16_t str);

// $8A:BACB: 97 words from $8A:C8E4 to VRAM 0 on (word writes).
void text_tiles_put_0(void);

// $8A:C24B: CGRAM colours $20-$4F cleared (direct writes), then 16 colours from $8A:C964
// to CGRAM $80 and 32 from $8A:C984 to $60 (upload_cgram_now).
void text_palettes_load(void);

// $80:EBF7: a line of scrolling text drawn as sprites (D = $0100), from `text` in `bank`
// (its DB), starting at screen x `x` (D+$C8, D+$CA).
// - D+$C6 gains D+$E5; the 28-word queue at $7F:D+$5E moves up a word and its new last
//   word is $FFFF, or D+$CC (counting up) for each $100 D+$C6 loses. D+$CF = the first
//   queued word not $FFFF (0 if none).
// - Then, until D+$DF (from 0) reaches D+$CC, it reads the text: a character draws a
//   2-tile sprite at D+$CA (OAM at $0900 + D+$74; digits and capitals from the tile pairs
//   at $81:CCD9, a few marks from the table at $80:EDE7 (never run), a space draws
//   nothing), in palette D+$16 ($3200, or a band once D+$DF reaches the queued word);
//   D+$CA moves on by 8. While D+$D3 is set and D+$DF + 1 is below the queued word, the
//   text's next two bytes are replaced by a 1-tile sprite from $81:D2E3 + D+$D3.
// - A 0 byte starts a control code: 0 ends the text (D+$C6 = 0; the rest is padding), 1
//   sets the x (D+$C8 + a word), 2 repeats (a count in D+$D1; never run), 3 sets bit 15
//   of D+$E1 (never run), 4 sets D+$D3, 5 clears it.
// - Last, unless D+$E1 is negative: D+$E1 = $3B while the queue's 14th word is set; from
//   $1E on it draws an end marker ($81:CDA1) in a fading palette; it counts down, $3B
//   after 0.
void ticker_draw(uint16_t dp, uint8_t bank, uint16_t x, uint16_t text);

// $8A:C15D: the text buffer at $7F:7D00 printed as tiles (D = $0100), up to its 0 byte:
// $80 starts a new row (D+$3C, from column 2 in D+$3A; from row $0C on, D+$90 = 0, and
// row $0C itself is skipped), any other byte is text_put_tile_char's. Then
// text_screen_init with the string $8A:C224 ($C238 when $1B37 bit 15 is set: never run).
void text_buffer_screen(void);

// $80:E925: one frame of the scrolling-text scene (D = $0100).
// - D+$82 decays toward 0 by $12 (from below: never run); the 24-bit D+$7B gains the
//   sign-extended D+$80, D+$7E gains D+$82; $0026 gets bit 1.
// - The view: D+$2E = D+$7C / 8 (signed) + $88 + the signed high byte of D+$22; D+$30 = the
//   9-bit row from D+$7E's high byte (rounded by bit 7; sign-extended: never run) - $2E -
//   D+$E8 + the signed high byte of D+$24; D+$32 = D+$38 and D+$34 = -D+$36 from $81:CEA9 /
//   $81:CDA9 by D+$84 & $3FE; D+$3A = D+$2C, D+$3C = $1C.
// - The text (ticker_draw at x $0A10 + D+$E7): with D+$46 not negative, the line at
//   $7F:2000 + D+$5E. Else the list $81:D5CF by D+$4A: on an even D+$46, D+$48 = 0 starts a
//   fade ($98 = 0, $96 = $FF80), or else D+$4A moves on past D+$48's lowest set bit, D+$46
//   counts up, the queue restarts and D+$4C = $A0; D+$4C counts the line's frames, D+$46
//   counting up at 0.
// - spark_step unless the car's $03A8 is set, ticker_sprite_draw, oam_finish_near; D+$86 counts.
// - D+$46 not negative counts down; at 0, unless D+$48 is set and the car's $03A8 is not
//   negative (then D+$46 = $8000), it counts back up and a fade starts. At $FFFF a fade
//   starts.
// Returns the carry it leaves (D+$46 = $FFFF when negative, else oam_finish_near's).
bool ticker_scene_step(uint16_t dp);

// $80:C35E: a four-item menu with a sliding bar (D = $0100). The bar's position
// D+$4A & $FF00 is placed between the keys at $81:BE0A (0, $B00, $1600, $2100): at a key,
// D+$14 = its value at $81:BE12; between two, the value less (key - position) / (the keys'
// high bytes' step, the CPU divider) times the values' step (bits 8-23, the PPU
// multiplier). Two 8-sprite bars at D+$4A + $1D80 + D+$E7 (sprite_bar8, $1A = 0 and
// $8000; D+$74 after them); the four labels $81:BDE0/$BDE5/$BDED/$BDF3 centred at $2080 +
// D+$E7 and $B00 apart, item D+$48 in attribute $300 (the others $100). Last, D+$4B moves
// one step toward item D+$48's key.
void menu_bar_draw(uint16_t dp);

// $8A:99FC: line `x` of the text map at $7F:7918 (as text_line_push) centred in $1C
// columns: ($1C - its length) / 2 spaces first (none counted as 65536), then the line.
void text_line_centered(uint16_t x);

// $8A:9908: the results text (D = $0100, DB = $8A). results_text_build, slot_kind_max (the
// largest kind), D+$5E = 0, variant_66; then for each slot slot_take_best takes, D+$5E + 1:
// its rank (byte_buffer_decimal2), a space, its name (text_line_push), padding to $16, three
// spaces, its value ($041C + slot, byte_buffer_decimal) and the line's end. With bit 15 of
// $1B37 (never run): two line ends, the string at $8A:9DBF, the slots restarted (slot_kind_max,
// D+$66 = 8, the first four cleared), one taken and its name centred between two pairs of
// line ends, and the string at $8A:9DD5. Last the string at $8A:9DBD (to $FF).
void results_text(void);
// $8A:94C3 (long): the results screen. Its text (text_map_clear, variant_offsets_add,
// results_text), the screen image $8A:9D31, the NMI hook $80:8934, its graphics and
// palettes, the $7F:0800 tilemap cleared, 16 words of 0 at VRAM $5000, the stars, BG2's
// vertical scroll 8, the colour HDMA; then the text typed into the $7F tilemap and uploaded,
// a fade in (HDMA channel 2). Then a frame at a time: the tilemap to VRAM $4000, the stars,
// the sprites; A or Start begins the fade out (fade_out_on_confirm, unless $1B37 bit 15 is
// set and the fade is not at full: never run); it returns when the fade reaches 0.
void results_screen(void);
// Its two parts: the load (up to the first wait), and the frames from that wait on ($8A:95EB).
void results_screen_load(void);
void results_screen_show(void);

// $80:8119: the saved data checked at boot ($03E2 = 0). The $78 bytes at $7E:FA3D summed
// (8-bit bytes into a word) ^ $7645 equal to $7E:FA3B: that copy is restored to $0368 ($7A
// bytes) and $045A loses its low byte (never run). Else the same over $0368 against $0366:
// $045A loses its low byte (never run). Else the defaults ($7A bytes from $83:85A9) go to
// $0366, save_data_seal, and $045A's low byte is set. Returns whether the defaults were
// loaded (the original's carry).
bool save_data_check(void);

// $80:B7E7: the two players' views set up for a split screen (D = $0100). Both view records
// ($0196 and $0296) from $84:A2EF ($2C bytes), their counters cleared, their scroll and
// buffer words (player 2's at $4000/$8000 and the $0800-$1500 buffers), $0276 bit 5 unless
// $03DC's low nibble is set without (its $30 bits) $10; the four sprite buffers ($0900-
// $17FF) cleared to $E0E0/0; one frame waited; then the IRQ chain at $1D8C (its bank `db`
// and the caller's return address `ret`, as the original reads them off its stack), the
// NMI target $B97B (at $0008), the line interrupt at line $6C, dot $10, the IRQ target
// $BC9B (at $0005).
void split_screen_setup(uint16_t ret, uint8_t db);

// The ticker screen ($80:E4E6): its load (up to split_screen_setup, the first wait) and its
// show (after it, $80:E5FA): a frame at a time while D+$9A's low 15 bits are set; it returns the
// carry the original leaves (the last ticker_scene_step's, else `carry`).
void ticker_screen(void);
void ticker_screen_load(void);
bool ticker_screen_show(uint16_t dp, bool carry);
void results_screen_run(void);
void results_screen_run_close(void);

// The menu bar's line window ($80:C5E0, either player's D): its middle lines up to the
// dispatch by D+$4E (returns D+$4E * 2), step 1 ($80:C642, opening) and the end every step
// shares ($80:C6B9; returns its last word); steps 2 ($80:C651, closing) and 3-5 (opening
// with the colours, $80:C65D; the controls, $80:C68D; the panel, $80:C6A2).
uint16_t menu_bar_lines(uint16_t dp);
void menu_bar_open_step(uint16_t dp);
void menu_bar_close_step(uint16_t dp);
void menu_bar_open_colours_step(uint16_t dp);
void menu_bar_open_controls_step(uint16_t dp);
void menu_bar_open_panel_step(uint16_t dp);
uint16_t menu_bar_lines_end(uint16_t dp);

// $80:CE7F: the word of $80:CE96 for the lowest set bit of `bits`.
uint16_t menu_bit_word(uint16_t bits);

// $80:CA97: a menu frame's corner and edge sprites, and the group of $81:BF40 (returns the
// group's end).
uint32_t menu_frame_sprites(uint16_t dp);

// $80:D026: a menu panel by D+$7C: two sprite groups, its colour, D+$7C/D+$7E stepped toward
// their targets, a frame D+$7E high.
void menu_panel_sprites(uint16_t dp);

// $80:CC7E: the controls menu's button for line D+$48 (swapped with the line that held it);
// on line 5 a B/Y/A/X press leaves (returns true: the caller returns too).
bool menu_button_assign(uint16_t dp, uint16_t button);

// $80:CCE1: the controls menu's sprites: frame, steps toward the line's targets, title, the
// five button names, the cursor's colours.
void menu_controls_sprites(uint16_t dp);

// $80:C9A6: the name entry's key D+$48: a letter typed, a delete, or the end (a few frames,
// then it leaves the caller too: returns true).
bool name_entry_key(uint16_t dp);

// The controls menu ($80:CB4A) in parts: its opening (returns the length the setup uses;
// `x`, `y`: the registers rows_7f_copy8 leaves), its lines ($80:CB8D), its setup ($80:CBB0)
// and a frame ($80:CC45; true: EXIT chosen, the menu returns).
uint16_t menu_controls_open(uint16_t dp, uint16_t* x, uint16_t* y);
void menu_controls_lines(uint16_t dp);
void menu_controls_setup(uint16_t dp, uint16_t len);
bool menu_controls_frame(uint16_t dp);

// The name entry ($80:C6D4) in parts: its opening (returns the length the setup uses),
// lines ($80:C717), setup ($80:C72B), ready ($80:C7AE), frame ($80:C7E8: the cursor on the
// key grid) and drawing ($80:C97C).
uint16_t name_entry_open(uint16_t dp, uint16_t* x, uint16_t* y);
void name_entry_lines(uint16_t dp);
void name_entry_setup(uint16_t dp, uint16_t len);
void name_entry_ready(uint16_t dp);
void name_entry_frame(uint16_t dp);
void name_entry_draw(uint16_t dp);

// The menu's third choice ($80:CEE2) in parts: its opening (the two lengths the panels use),
// lines ($80:CF36), first panel ($80:CF4C), setup ($80:CF63) and a frame ($80:CFDF; true: it
// leaves, the screen returns).
void menu_gears_open(uint16_t dp, uint16_t* len4000, uint16_t* len2000, uint16_t* x, uint16_t* y);
void menu_gears_lines(uint16_t dp);
void menu_gears_panel(uint16_t dp, uint16_t len);
void menu_gears_setup(uint16_t dp, uint16_t len);
bool menu_gears_frame(uint16_t dp);

// The menu's choice ($80:C4F9) in parts: the dispatch's offset, the menu reloaded after a
// choice ($80:C506; returns the length the panels use), lines ($80:C56A), panels ($80:C57E),
// redraw ($80:C5B9) and the end ($80:C5CD).
uint16_t menu_choice_begin(uint16_t dp);
uint16_t menu_choice_back(uint16_t dp, uint16_t* x, uint16_t* y);
void menu_choice_lines(uint16_t dp);
void menu_choice_panels(uint16_t dp, uint16_t len);
void menu_choice_redraw(uint16_t dp);
void menu_choice_done(uint16_t dp);

// The championship menu screen ($80:BE32 / $80:BEC6) in parts: its start, its setup
// ($80:BED8; fresh, with the clears, $80:BE44), the records ($80:BF0F), the load ($80:BF82),
// the map's queue ($80:BFED), the panel ($80:C003) and the fade in ($80:C039); from the records
// on, either player's task (`dp`).
void champ_begin(void);
void champ_setup(void);
void champ_setup_fresh(void);
void champ_records(uint16_t dp);
void champ_load(uint16_t dp);
void champ_queue_map(uint16_t dp);
void champ_panel(uint16_t dp);
void champ_fade_in(uint16_t dp);

// The championship screen's opening animation (either player's task, `dp`): a slide step
// ($80:C05C; `x` its offset, returned advanced), the panels cleared ($80:C096), a frame of
// static ($80:C144) and its panels ($80:C22D), the menu ready ($80:C261).
uint16_t champ_slide_step(uint16_t dp, uint16_t x);
void champ_clear_panels(uint16_t dp);
void champ_noise(uint16_t dp);
void champ_noise_panels(uint16_t dp);
void champ_menu_ready(uint16_t dp);

// $80:C2BB: a pass of the championship menu's loop (colours, bar, sprites, the cursor).
void champ_menu_frame(uint16_t dp);
// $80:C2DD: its up/down test (a cut of its own: the pads' presses reach it through the NMI).
void champ_menu_pads(uint16_t dp);
// $80:C2BB up to $80:C2DD: its drawing.
void champ_menu_draw(uint16_t dp);
// The championship screen whole (port request D): $80:BEC6 the first time (`first`: its menu),
// $80:BE32 after (straight to the race). Both players' tasks from the records on; the race's
// start alone. Returns to the top loop. The menu's choices other than the race are traps.
void champ_screen(bool first);

// The options menus' interpreter: the menu drawn up to the focused item's selection test
// ($8A:A2AF: 1 there, 0 at the end), the rest after it ($8A:A31D), the selection's test
// ($8A:A419: true when an action is chosen) and one action ($8A:B174).
int menu_draw(uint16_t menu);
int menu_draw_rest(bool chose);
bool menu_select(void);
void menu_action_rookie(void);

// The options menus' actions ($8A:A466 dispatches the item's word): the submenu an action
// opens, DIFFICULTY, EXIT, the options applied after OPTIONS, the password's way back, the
// action itself; a menu drawn for a frame ($8A:A2AF whole); a submenu ($8A:B659) and its
// parts.
uint16_t menu_action_submenu(uint16_t word);
uint16_t menu_action_difficulty(void);
void menu_action_music(void);
void menu_action_exit(void);
bool menu_options_apply(void);
bool menu_password_back(void);
void menu_action(uint16_t word);
// VS MODE's player counts: the count an action chooses ($8A:A53C), the players' pads
// ($8A:A509), $03DC set ($8A:A558), the menus left after the VS screen ($8A:A570).
uint16_t menu_action_players(uint16_t word);
uint16_t vs_players_mask(uint16_t players, bool* carry);
uint16_t vs_players_set(uint16_t players, bool* carry);
void vs_players_done(void);
void menu_run(uint16_t menu);
void menu_submenu_open(uint16_t menu);
bool menu_submenu_tick(void);
bool menu_submenu_chosen(void);
void menu_submenu(uint16_t menu);

// The options screens' long entry ($8A:9E5B): $0D00-$0DFF cleared, then by X the main
// options menu (0), the title card (2), $8A:C379 (3, never run), else the password shown.
// The main options menu ($8A:9E82) in parts between its waits: its opening (returns the
// NMI handler $0008 it keeps), its setup up to the first frame, the end of a frame after
// the menu (true once the menus are left: the fade out started).
void options_state_clear(void);
uint16_t options_screen_open(void);
void options_screen_setup(void);
bool options_screen_tick(void);
void options_screen(void);
void qualify_failed_screen(void);  // $8A:C379 (two-race-69): FAILED TO QUALIFY FOR NEXT SYSTEM
void options_screens(uint16_t x);

#endif
