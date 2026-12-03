// SPDX-License-Identifier: GPL-3.0-or-later
// two-race-89: what misc.c's parts share after its split: the constants, the shared types, and
// the helpers and records more than one part calls (each defined once, in its part).
#ifndef TG3000_MISC_INTERNAL_H
#define TG3000_MISC_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>


#define ORDER_LIST 0x1E6A   // 20 words
#define ORDER_LAST 0x1E90
#define ORDER_NEXT 0xFACD   // in bank $7E

#define MASK_OBJECTS 0x8A9FE9  // object offsets into $1516, $FFFF-terminated
#define MASK_TABLE   0x8A9FF9  // one mask word per value of $0158

#define BIG_NUMBER 0x0DAC  // 16 words, $0DAC the most significant: a 256-bit number
#define BIG_WORDS 16

#define BLOCK_MAP 0x230C      // bank $7E: blocks of 2 rows x 5 words, rows $50 bytes apart
#define BLOCK_SOURCE 0x217C   // bank $7E: the same layout, copied in by track_map_block_restore
#define BLOCK_ROW 0x50
#define BLOCK_COLUMN 0x0156   // set by track_map_dot_position
#define BLOCK_ROW_INDEX 0x0158

#define SLOT_USED 0x17FBC   // $7F:7FBC, one word per slot: 0 free, $FFFF taken
#define SLOT_KIND 0x81041C  // the slots' kinds (low WRAM $041C through bank $81)

#define DECIMAL_POWERS 0x8A9D83  // 10000, 1000, 100, 10, 1

#define BCD_WEIGHTS 0x8ACABA  // 1, 10, 100, 1000, 10000

#define RACE_ORDER 0x4CFD  // $7E: 20 car indices (words)

#define WINDOW_BANK 0x10000  // $7F:0000

#define SPARKS 0x11000  // $7F:1000

// A player's controls by hand, when its car is not the computer's: player_frame_setup's ($83:E383)
// and mode1_player2_frame_setup's ($83:E4E3, two-race-1). Both skip player_road_limits.
typedef struct {
  uint16_t pad;     // the held buttons ($000C, $0010); the new presses at +2
  uint16_t keys;    // the five key words: accelerate, brake, item, next, previous ($039D, $03CC)
  uint16_t item;    // the item chosen ($014C, $014E)
  uint16_t items;   // the items carried, a byte each ($0397, $03C6)
  uint16_t parts;   // the item's byte to show ($024E, $0301) and where it goes ($025C, $030F)
  uint16_t shown;
  uint16_t view;    // the brake's view word ($2142, $2160)
  bool last_guard;  // the second player's "next" first tests the item for 5 ($83:E572)
} PlayerKeys;

// The road shift's player record (two-race-16): player 1's ($82:EFDA, $82:F1C1) or mode 1's
// player 2's copy ($82:F772). `mid` is the middle word of the 32-bit `out` ($020A:$020C).
typedef struct {
  uint16_t mid, rows, flags, bytes, out, car, base, shiftFlags, steer, at, at0, place;
} RoadShift;

// One player's words for the segment step ($82:F2B3 and $82:FA4F differ only in these). The
// handlers sit at fixed places after their table: +$0C nothing, +$0D kinds 6/10, +$5C kind 8.
typedef struct {
  uint16_t place, place2, jumpAt, jumpBy, cursor, cursor2, rows, rows2;
  uint16_t at0, at2, at4, at6, atA, atC, shiftLo, shiftHi, flags, pending;
  uint32_t handlers;
} SegmentPlayer;

// TG3000_ROUTINE($82:ED27) road_edges_side
// The road's edges against the car (never run): D+$1C and D+$1E = $1EF6 less the rows
// $3C6C and $3F6C at t; unless -$0202 lies below the first and at or above the second,
// $0242, $0208 and D+$3C are cleared. Else $0242 = -(row $3E6C at t), D+$18 = its slope * 2,
// D+$1A:$1C = $1EF8 * 4 * ($8000 - t) / 2 plus that slope * t (DSP-4 multiplies), $0208 =
// -(its bits 8-23) and D+$3C = 1.
// two-race-30: the player's words the edge routines use: player 1's, or mode 1's player 2's copies
// ($82:F4C5, $82:F5C8: the same code on these addresses, byte for byte otherwise).
typedef struct {
  uint16_t car, rowsL, rowsR, rowsMid, rows, at, side, sideOut, width, width2, out, atLo, at0, carLo, clr1, clr2;
} RoadEdgeRec;

#define SCENE(o) (DP + (o))

// $80:C2BB-$80:C318: the menu's loop, until the race is chosen. The original loops without a
// wait: its task is switched out by the interrupts, so the number of passes a frame is what the
// CPU time left allows. A pass moves the cursor's colour and slide (D+$1E += $20), so the pace
// shows. Port request Y: the C makes the original's measured pace per task, a fixed fraction of
// passes a frame (an accumulator), measured on the bench with --pc-count 80:C2BB:
//   task 1 (D = $0100, also the one-player menu): 162/53 = 3.057 a frame (race1, shop_infrared,
//     two_players: running error at most 3 passes);
//   task 2 (D = $0200): 104/31 = 3.355 (two_players: running error at most 2 passes).
// Not frame-exact: the original's count jitters with the interrupts (tools/menu_passes_check.py).
#define CHAMP_PASSES_TASK1_P 162
#define CHAMP_PASSES_TASK1_Q 53
#define CHAMP_PASSES_TASK2_P 104
#define CHAMP_PASSES_TASK2_Q 31

void object_flags_41(uint16_t x, uint16_t set_at);
bool take_confirm(uint32_t pressed);
uint16_t bcd_add4(uint16_t a, uint16_t b, bool* carry);
bool pressed_take_at(uint16_t at, uint16_t mask);
void player_controls(const PlayerKeys* k);
extern const PlayerKeys player2_keys;
void results_screen_load_rest(void);
uint16_t adc_decimal16(uint16_t a, uint16_t b, bool* carry, bool* overflow);
void palette_row(uint16_t* from, uint16_t* pick, uint32_t to);
void road_shift_apply_for(const RoadShift* r);
void road_shift_settle_for(const RoadShift* r);
void hud_digit(uint16_t d, uint32_t lo, uint32_t hi);
void hud_bar_cell_at(uint32_t rows, uint16_t n, uint16_t first);
void hud_markers_at(uint16_t vram, uint16_t flags, uint16_t badge, uint16_t badgeVram);
extern bool mode1Restart;
void car_object_mark(uint16_t dp);
void track_object_run(uint16_t dp, uint16_t kind);
uint16_t segment_gap(uint32_t seg);
void segment_step(const SegmentPlayer* p);
extern const RoadEdgeRec road_edge_rec1;
extern const RoadEdgeRec road_edge_rec2;
void road_edges_side_for(const RoadEdgeRec* e);
void road_edge_shift_for(const RoadEdgeRec* e);
uint32_t object_sprite_setup(uint16_t x);
void sprite_place_negate(void);
void sprite_place_back(void);
bool pad_take(uint16_t bit);
void track_event_run(uint16_t kind, uint16_t y);
uint16_t road_object_spawn_view2(uint32_t x, uint16_t y, uint16_t kind2, uint32_t table, uint32_t field, uint16_t base);
bool cmp_n(uint16_t a, uint16_t b);
uint16_t road_product_hi(uint16_t a, uint16_t b);
uint16_t xba16(uint16_t v);
uint16_t sext8(uint8_t v);
void road_product32(uint16_t a, uint16_t b, uint16_t* lo, uint16_t* hi);
void road_colour_object_at(uint32_t src, uint16_t towardsAt, uint32_t weights);
void road_edge_send(Dsp4Road* road, uint16_t tab, uint16_t rows, uint32_t k);
uint8_t road_object_byte(bool rom, uint16_t at);
void scene_timer_ping(uint16_t dp, uint16_t message);
bool object_handler(uint16_t kind2, bool carry_in);
void object_sprites_stream_at(uint16_t centre_y, uint16_t bottom);
bool player_car_sprites_view2(uint16_t xrow);
void race_start_screen(void);

#endif
