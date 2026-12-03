// SPDX-License-Identifier: GPL-3.0-or-later
// src/title.c: the title, its scenes and the intro (two-race-90: split from misc.h; misc.h includes it).
#ifndef TG3000_TITLE_H
#define TG3000_TITLE_H

#include <stdbool.h>
#include <stdint.h>

// Clear the direct-page scratch area $0114-$0193 (64 words).
void clear_dp_scratch(void);

// A 2-tile sprite at byte offset `slot` of the tables $05C0/$06C0/$07C0/$08C0: x from
// $017A (and x + 16), y from $017C, tiles $04A0/$04A2. Returns slot + 4.
uint16_t scene_object_small(uint16_t slot);

// $014A = ($0136 >> 2) + $0108.
uint16_t title_view_line_a(void);

// If D+$54 is not zero, count D+$52 up; every 8th count, D+$64 = the next word of the
// cycle 1, 2, 3, 4, 3, 2 at $8A:82B4 (index D+$50, in bytes, wrapping at 12). Returns the
// value the original leaves in A (0; the count's low 3 bits; or the word).
uint16_t title_bob_step(void);

// Start a fade up to full brightness: target $0F00, step $0080 (the NMI moves $019A).
void fade_in_start(void);

// The fade to black: target $0198 = 0, step $0196 = -$80.
// - fade_out_wait ($8A:BAE3): start it, then wait until the NMI has finished it;
// - fade_out_on_confirm ($8A:9675): if controller 1 or the first multitap pad has a new
//   A, B, X or Y press ($C0C0 of $000E, then of $0012: those bits are taken), start it;
//   true if it started;
// - fade_out_on_confirm_once ($8A:8181): as fade_out_on_confirm while D+$8C is 0, which
//   then counts up.
void fade_out_wait(void);
bool fade_out_on_confirm(void);
void fade_out_on_confirm_once(void);

// $8A:9C86: the HDMA table at $0D00: $36 lines of $FF, then 21 entries of 8 lines of
// $FF, then the end (0).
void hdma_table_0d00_init(void);

// $8A:8AE7: 12 words from index `x`: $062A + x = D+$3C + 16 * n, $072A + x = D+$3E.
void table_062a_fill(uint16_t x);

// $8A:9C27: every fourth call (D+$6C counts), the next word of the HDMA table at $0D01
// (D+$6E, up to $2A) steps down by one unless it is $E0.
void hdma_table_0d00_step(void);

// $8A:9C48: hdma_table_0d00_step, then every entry's byte of the HDMA table at $0D01
// (21 of them, a word apart) steps down by one unless it is $FF or $E0.
void hdma_table_0d00_settle(void);

// $8A:8FA4 (long): a 256-line colour gradient for HDMA, from the colours D+$34 to D+$36
// (lines 0-127) and D+$36 to D+$38 (lines 128-255). Each channel (red, green, blue: its
// state at $1516, $1520, $152A) steps by 2 * (its next colour's value - its current) in
// 1/256ths a line; when a step crosses a whole value, the line pattern D+$3A (first half)
// or D+$3C (second) picks, a line at a time, the new value or the one before (a dither).
// Each line writes (0, the colour) at [D+$68] + D+$6C, which moves on by 4.
void hdma_gradient_build(void);

// $8A:824B: two sprites of the title placed at D+$74/$76 less D+$4A/$4C (tiles $A4 and $A6,
// x $404D + ..., y $53 + ..., the second $10 to the right); only while D+$62 is $FFFF
// (else nothing, never run).
void title_sprites_place(void);

// $8A:867C: the Mode 7 rotation for the angle D+$34 (bits 4-12): D+$14 = D+$1A = cos,
// D+$16 = sin, D+$18 = -sin, from the tables at $81:CEA9 / $81:CDA9.
void rotation_from_angle(void);
// The two window HDMA tables at $0D00 and $0D20: 7 bands of 24 lines (the second with
// $E0 words), each table ending in 0.
void hdma_window_tables_init(void);

// $013A = $2A - ($013C >> 4).
uint16_t title_bg2_scroll(void);
// $014C = ($0138 >> 2) - $49 + $0164.
uint16_t title_view_line_b(void);
// $0600 = ($013C >> 2) - $CA, $0700 = ($013E >> 2) + $1B. Returns the second.
uint16_t scene_lead_sprite_place(void);

// Ten entries at the word index x of the tables $06C0, $07C0, $05C0, $08C0 (two rows of
// five): $06C0 = D+$7A, +$10, ... per row (the original chains its ADCs, so a carry out of
// one row's sums adds 1 to the next sum), $07C0 = D+$7C (first row) and D+$7C + $10
// (second), $05C0 = 1, $08C0 = the tiles $04AA, $04AC, $04AE, $04C0 ... $04CC. Returns
// x + $14.
uint16_t scene_object_large(uint16_t x);

// Two empty long routines (a lone RTL each).
void title_nmi_none(void);

// One step of a two-column wipe: through the long pointer at $0170 (+ $0172 bank), set
// the word at columns $0176 and $0174 of 28 rows ($40 bytes apart) to tile $3D, counting
// changed cells in $0178; then the columns move apart ($0176 += 2, $0174 -= 2).
void wipe_columns_step(void);

// Wipe the map at $7F:0000 with tile $3D from both edges inwards: 16 steps of
// wipe_columns_step, waiting a frame after each step that changed a cell. Returns the frame
// the last wait ended on, or 0 when the last step changed nothing (the original's A).
uint16_t wipe_columns(void);

// $8A:81BA: five palettes into CGRAM (upload_cgram_now) from bank $7E: $81E2 to $80,
// $8202 to $90, $8222 to $A0, $8114 ($1E bytes) to $01, and the one $8A:934F + 8 * $1536
// points at to $A0.
void palettes_load_8a(void);

// $8A:8CB7: graphic `x` (an even index) at $7F:(the word at $83:84B1 + x + `offset`, kept
// in D+$38), (the word at $83:851B + x) bytes of packed pixels (two 4-bit pixels a byte,
// eight a row, eight rows a tile), turned into the SNES's 4-bit planar tiles in place: per
// row, bit 0 of each pixel to plane 0, bit 1 to plane 1 (bytes 0-15, the planes of a row
// together), bits 2 and 3 to planes 2 and 3 (bytes 16-31). D+$14..$33 hold the tile
// being built. Then the whole graphic goes to VRAM word $6FE0 (upload_vram_now).
void tiles_planar_upload(uint16_t offset, uint16_t x);
// $85:817B: the same, byte for byte but its own loop's address, to VRAM word $5FE0.
void tiles_planar_upload_5fe0(uint16_t offset, uint16_t x);

// $8A:8F18: the HDMA gradient tables. Their headers at $7E:2C00 ($FF and $7E:2800, $FF and
// $7E:2A00, then 0); then three hdma_gradient_build runs into $7E:2000 + D+$6C (from 0):
// all zero colours with patterns 0; colours 0, 0 and the word at $8A:934B + 8 * $1536; and
// with patterns 1, the words at $8A:934B and $8A:934D + 8 * $1536 and D+$72.
void hdma_gradients_init(void);

// $8A:86AB: the scene's objects, when bit 0 of the word at $8A:9351 + 8 * $1536 is set
// (else it returns X = 8 * $1536). D+$7E = D+$3C >> 6, D+$80 = D+$82 = D+$7E >> 1,
// D+$84/$86/$88 = -D+$62; then eight objects, each at (D+$7A, D+$7C), through
// scene_object_large (two) and scene_object_small (six), X their running slot from 0. Each D+$7A takes
// the carry of its D+$7C sum (no CLC between); the last D+$7C is D+$84 - $0B (a CLC then
// SBC #$0A). Returns the final X.
uint16_t scene_objects_place(void);

// $80:F6FD: $0198 = 0, $0196 = $FF80, D+$3E counts up.
void title_scroll_start(void);

// $8A:8600: a 5x3 block of tiles from $7E:8000 + `x` (words, row by row) written straight
// to VRAM at $0496, $0516 and $0596 (video_write_vram_word). Never run in the movies.
void anim_tiles_put(uint16_t x);

// $8A:85AF: a tile animation by D+$42 (0, the movies' only case: nothing). 1: D+$40 counts
// 0-7 and frames $5A, $78, $3C show at 1, 3, 5; else: D+$40 counts 0-15 and the frame is 0
// or $1E by its bit 1 (anim_tiles_put).
void tile_anim_step(void);

// $80:FAEE: 16 colours faded by step `level`: s = the low 5 bits of $81:D9AC + 2 * level.
// Each colour's red, green and blue words ($81:DB4C, $DB6C, $DB8C) less s (0 below)
// make the BGR555 word at $0500 + 2 * i (green and blue placed by byte swaps and shifts),
// sent to CGRAM colours $60-$6F by DMA.
void palette_fade_60(uint16_t level);

// $8A:9C69: hdma_table_0d00_init, then HDMA channel 2 set up on the fixed colour ($2132,
// one byte a line) from the table at $81:0D00 (not enabled here).
void hdma_coldata_setup(void);

// $8A:8787: six HDMA channels set up (not enabled): 1 on the BG mode ($2105), 2 on the main
// screen ($212C), 4 on the BG1/BG2 tile addresses ($210B), 3 on BG1's tilemap ($2107), from
// tables at $8A:88DE, $88E7, $88F0, $88F9 (one byte a line); 5 and 7 on BG1's vertical
// and horizontal scroll (two bytes a line) from $0D00 and $0D20, whose 13 bytes are copied
// from $8A:8902 and $890F (MVN). Channels 5 and 7 also get an indirect bank ($81, $A1).
void hdma_title_setup(void);

// $8A:8DBF: palette `pick` (D = $0100): p = the word at $83:84B1 + pick; colour 0 and D+$72
// take the word at $7F:p, and 16 colours from $7F:p go to CGRAM $70 (upload_cgram_now).
void palette_load_70(uint16_t pick);

// $8A:A06D: hdma_window_tables_init, then HDMA channel 7 on BG2's horizontal scroll ($210F,
// two bytes a line) from $81:0D00 and channel 1 on the fixed colour ($2132) from $81:0D20
// (not enabled here).
void hdma_window_setup(void);

// $80:F5DE: a title step by its frame D+$40 (D = $0100). At frames $13A-$140 (even), $614
// bytes from $7E:9180 / $9768 / $9D50 / $A338 go to VRAM 0 / $2F4 / $5E8 / $8DC. Then
// D+$7E = $FFFF; window 1 at 255-0 and window 2 likewise, BG1/BG2 masked by window 1
// ($2123 = $0A, then $02), the HDMA line tables at $0D00/$0D40/$0E00/$0E40 cleared. From
// $80:F670 on (also the tail of $80:F5CD): from frame $15C on D+$42 counts, D+$30 = D+$42 /
// 2 + $40, D+$36 = $800 and window_curve_build; the frame's picture unpacks from $7E:(the
// word at $7E:A920 + the frame) to $7F:0000; D+$40 moves on by 2 (D+$3E counting at
// $17C). Returns the unpacked length (the original also returns with C set).
uint16_t title_frame_step(void);

// $80:F5CD: the title frames restarted: D+$40 = 0, D+$3E counts, D+$42 = 1, D+$1E = $3C;
// then $80:F670 on, as title_frame_step (frame 0's picture unpacked, D+$40 = 2). Returns
// the unpacked length.
uint16_t title_frame_begin(void);

// $80:F6AD: a title fade step (D = $0100): D+$42 counts (D+$3E counting at $7F); the
// level D+$30 = D+$42 / 2 + $40 below $20, else (D+$42 - $3F, 0 below) / 2 + $20, at most
// $3F; palette_fade_60 of it, D+$36 = $800, window_curve_build; at D+$42 = $3F the picture
// $7E:C730 unpacks to $7F:0000. Returns that length, or 0 (the original returns with C
// set).
uint16_t title_fade_step(void);

// $8A:C056: a title card shown for three seconds (D = $0100). The fade state ($0196-$019A)
// and the direct page scratch are cleared; the screen is loaded ($8A:C4B0), VRAM cleared,
// tiles unpacked ($8A:BA55, $87:F861 to VRAM $0800, $87:F5BC to 0) with the text
// palettes; sprites and the $7F tilemap cleared; the frame handler $0008 set to $FC5F
// (the old one put back at the end); BG1's vertical scroll $FFBF; six sprite slots at
// ($58, $14) and five lines of tile text. It fades in ($0198 = $0F00, $0196 = $80), waits
// 180 frames one at a time, fades out ($0196 = $FFC0) and waits until the fade ends
// ($019A = 0). Returns the frame its last one-frame wait ended on.
uint16_t title_card_show(void);

// $8A:8828: VRAM built byte by byte with DMA channel 0 (one register a time). The high
// bytes of words 0-$8FF from $7E:8633 and of $1200-$155F from $7E:9833 (VMAIN as found);
// then, with VMAIN = 0 (step after the low byte), the low bytes of words 0-$3FFF filled with
// the byte at $8A:88DD; then six rows of 15 low bytes from $7E:80BA on (the source going
// on) at $0308, $0388, ... $0588; VMAIN = $80 at the end.
void vram_planes_build(void);

// $8A:898F: a screen's objects placed from D+$3C/D+$3E (D = $0100). Nothing when D+$5E is
// set. D+$3C / 4 - $100 is the left edge: at $120 or more (never run), D+$5E counts up and
// objects_scatter_init runs instead. Else four corners at $0602-$0608/$0702-$0708 (+$30 and
// +$40 across, D+$3E / 4 + 8 and +$18 down), six rows of 12 by table_062a_fill ($10 apart),
// the $7E:8152 kinds (4 skipped) to $082A (with $3000 below the 23rd) and $052A = 1, and the
// right column ($0612-$0628, $0712-$0728) stepped from the first row by $50 and $10 across,
// 8 apart, in one ADC chain. D+$3C/D+$3E as they were. Returns A (the chain's last value,
// or D+$5E).
uint16_t screen_objects_place(void);

// $8A:82C0: a screen's scene, one step a frame (D = $0100). D+$48 counts the frames to wait;
// then the state at D+$44 (the original's JMP ($0144)) runs:
// - $82CA / $82EC: the car slides (D+$3C += D+$56, D+$36 -= D+$56; in $82EC D+$56 slows by
//   one every other frame), its sprite placed (scene_lead_sprite_place), for $40 / D+$46 frames;
// - (never run from here on) $833D: the sprite moves right to $6C (then D+$42 = 1);
//   $8361: 18 words of $7E:8096 into $0800, 6 frames apart; $8393: D+$5C counts up every 8
//   frames; $83D6: D+$38 accelerates, and the 12-word row from $7E:BDF2 + D+$78 (by D+$4C)
//   goes to $0812 ($0512 = $FFFF); $8412: D+$74/D+$76 step every 4 frames ($0160);
//   $843D / $856D: the objects jitter ($8A:8524), the car speeds up and the rows move down
//   ($8A:855A), $7E:2C01/$2C04 scroll; $8322: D+$58 counts up.
void scene_step(void);

// $8A:891C: the title scene's tiles and starting state (D = $0100). Three tile sets unpacked
// to VRAM ($7E:8256 at $2000, $7E:B385 at $2A00, $7E:9F07 at $3000), $0800 bytes of
// $7E:A071 uploaded to $3600; D+$5A = 0; the objects placed from (0, $200)
// (screen_objects_place); D+$36 = 3, D+$4A = 0, D+$38 = 0, D+$4C = 0; the car's sprite at
// ($FF36, $9B), tile $0100, shown ($0500 = 1).
void title_scene_load(void);

// The title screen ($8A:800B, long): its load (up to the first wait), its scene (from that
// wait, $8A:8042) and its show (from the second, $8A:80C8): a frame at a time until D+$58 is
// set, or D+$8C with D+$9A at 0; then 8 frames.
void title_screen(void);
void title_screen_load(void);
void title_screen_scene(void);
void title_screen_show(void);

// The intro ($80:EE56): its load (up to the first wait) and its show ($80:F115), a frame at a
// time through D+$3E's steps until the fade is done (returns whether $0026 bit 2 was set).
void intro_screen(void);
void intro_screen_load(void);
bool intro_screen_show(void);

// The title and results screens called from bank $80 ($80:FBA5 with the track in A,
// $80:FBDC): their prologues (the rows end at the JSL) and epilogues (HDMA off, the DB they
// pushed pulled back).
void title_screen_run(uint16_t track);
void title_screen_run_open(uint16_t track);
void title_screen_run_close(void);

#endif
