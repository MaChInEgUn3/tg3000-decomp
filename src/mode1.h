// SPDX-License-Identifier: GPL-3.0-or-later
// src/mode1.c: mode 1, the two-view race (two-race-90: split from misc.h; misc.h includes it).
#ifndef TG3000_MODE1_H
#define TG3000_MODE1_H

#include <stdbool.h>
#include <stdint.h>

// $82:AD99: a 5x5 block of tile numbers, `first` up (kept in D+$16), column by column
// into the 32-wide map at $7F:0130 (rows $40 bytes apart).
void tile_block_5x5(uint16_t first);
// $85:B1F9: the VS race's two band merges in turn; returns the second's final Y.
uint16_t vs_bands_merge(void);
void mode1_track_objects_stream2(void);  // $82:B026: track_objects_stream for mode 1's second player
// $82:F772 (two-race-16/-17): road_shift_settle's copy for mode 1's player 2, on its record
// ($02BD-$02BF, $436C rows, $42EC flags, $1EFE:$1F00, $1EC6:$1EC8, $1E68, $01D2, $02B3-$02B9).
void mode1_road_shift_settle2(void);
// $82:F95D (port request AC): road_shift_apply's copy for mode 1's player 2, on its record.
void mode1_road_shift_apply2(void);
void mode1_hud_numbers(void);  // $82:B234: mode 1's HUD numbers (both markers, race_hud_digits, player 2's numbers and messages)
// map-fw-29: mode 1's setup and loop and their pieces
void mode1_road_rows_build_call(void);   // $82:DFA2
void mode1_road_shift_frame_call(void);  // $82:EC2B
void mode1_hud_digits(void);             // $82:B2D6
void mode1_hud_markers(void);            // $82:B234 up to $82:B2D6
uint16_t mode1_track_map_load2(uint16_t dp, uint16_t* end);  // $85:9DAD
uint16_t mode1_road_frame(void);         // $85:BED1
void mode1_load_head(void);
void mode1_load(void);
void mode1_track_build(void);
void mode1_track_start_head(void);
void mode1_track_start_tail(void);
void mode1_first_frame(void);
void mode1_track_start(void);
void mode1_frame_head(void);
void mode1_frame_wait(void);
void mode1_frame_view1(void);
void mode1_frame_wait2(void);
bool mode1_frame_rest(void);
uint16_t mode1_frame_start(void);  // (two-race-7: the rest in two parts)
bool mode1_frame_rest_at(uint16_t frames);
bool mode1_pause(void);  // (two-race-32: true when L and R quit)
void mode1_end(void);
void mode1_road_shift_frame2(void);  // $82:F3D4: road_shift_frame for mode 1's second player
void mode1_sound(void);
void mode1_debug_select(void);  // $82:8D78 (two-race-56): mode 1's copy
void mode1_road_rows_view2(void);  // $82:E503: road_rows_build for mode 1's second player (view 2)
bool mode1_window_view1(void);  // $81:DBAC: road_rows_stream for mode 1's top view ($08 native)
bool mode1_window_view2(void);  // $81:E0F8: the same for its bottom view
void mode1_road_project_view1(void);  // $83:D1C1: road_rows_project for mode 1's top view ($01; $0F a trap)
void mode1_road_lists(void);  // $83:DE02: mode 1's HDMA lists after its four roads (the VS tails)
void mode1_road_project2_view1(void);  // $83:DA0A: road_rows_project2 for mode 1's top view ($07; $10 a trap)
void mode1_road_project2_view2(void);  // $83:D612: the same for its bottom view (player 2)
void mode1_road_project_view2(void);  // $83:CD70: the same for its bottom view (player 2)
uint16_t mode1_road_frame_view1(void);  // $85:BF1C: the top view's alone
uint16_t mode1_road_frame_view2(void);  // $85:BF4A: the bottom view's alone
void mode1_cars_frame(void);           // $83:E25F: player1_frame for mode 1's two cars (RTL)
void mode1_player2_frame_setup(void);  // $83:E431: player_frame_setup for mode 1's second player
void mode1_view1_sprites(void);  // $82:CCC7: mode 1's top view (centre y $39, bottom $6C)
void mode1_view2_sprites(void);  // $82:D2CC: mode 1's bottom view (player 2's record, rows from $40)
void mode1_frame_draw_view1(void);       // $82:8F47: race_frame_draw for mode 1's top view
void mode1_frame_draw_view1_body(void);  // (up to its tail jump to oam_high_load)
void mode1_frame_draw_view2(void);       // $82:8F6B: the same for its bottom view
void mode1_frame_draw_view2_body(void);  // (up to its tail jump to oam_high_load2)

#endif
