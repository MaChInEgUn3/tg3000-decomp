// SPDX-License-Identifier: GPL-3.0-or-later
// The race wrapper's mode 1, the two-view race (1 PLAYER SPLIT): its loop, views, road and sprites (split from misc.c, two-race-89).
#include "misc.h"
#include <stddef.h>

#include "decompress.h"
#include "dsp4.h"
#include "frame.h"
#include "line_tables.h"
#include "pads.h"
#include "rng.h"
#include "scale.h"
#include "sound.h"
#include "platform.h"
#include "scroll_tables.h"
#include "shop.h"
#include "sprites.h"
#include "stars.h"
#include "text.h"
#include "video_dma.h"
#include "vram_queue.h"
#include "vs.h"
#include "hud.h"
#include "password.h"
#include "tg3000.h"
#include "track.h"
#include "util.h"
#include "misc_internal.h"

// TG3000_ROUTINE($82:AD99) tile_block_5x5
void tile_block_5x5(uint16_t first) {
  wr16(DP + 0x16, first);
  uint16_t x = 0;
  wr16(DP + 0x14, 0x0005);
  do {
    for(int row = 0; row < 5; row++) {
      wr16(0x10130 + (uint32_t)x, rd16(DP + 0x16));
      wr16(DP + 0x16, (uint16_t)(rd16(DP + 0x16) + 1));
      x = (uint16_t)(x + 0x0040);
    }
    x = (uint16_t)(x - 0x013E);  // back to the top, one column on
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) - 1));
  } while(rd16(DP + 0x14) != 0);
}

// TG3000_ROUTINE($85:B1F9) vs_bands_merge
uint16_t vs_bands_merge(void) {
  (void)race_bands_merge();
  return race_bands_merge2();
}

// The original's TRB of `mask` from `at` (the pad's new presses: $000E, or $0012 for the second pad):
// true when any of its bits were set.
bool pressed_take_at(uint16_t at, uint16_t mask) {
  uint16_t m = rd16(at);
  wr16(at, (uint16_t)(m & ~mask));
  return (m & mask) != 0;
}

// map-fw-22: track_objects_stream for mode 1's second player: $46C8, D+$A4, $02D9, the high kinds'
// slots in $4A38, the VRAM slot + $1000. two-race-34: its early return, kind 0 (a lane-only entry)
// and a low kind's empty entry, data in the listing, are track_objects_stream's in its bytes (the
// same code on these addresses): as there.
// TG3000_ROUTINE($82:B026) mode1_track_objects_stream2
void mode1_track_objects_stream2(void) {
  wr16(0x46C8, 0x0140);
  uint16_t x = rd16(DP + 0xA4);
  if(rd16(0x02D9) < rd16(0x5B91 + (uint32_t)x)) return;  // (no movie)
  for(;;) {
    const uint16_t kind = rd16(0x5B94 + (uint32_t)x), slot = rd8(0x5B93 + (uint32_t)x);
    const bool high = (kind & 0xFF00) != 0;
    const uint16_t t = kind ? bus_rd16((high ? 0x86AC36 : 0x86AE36) + (uint32_t)(uint16_t)(kind << 1)) : 0;
    if(kind == 0) {  // a lane-only entry (no movie)
      wr16(0x46C8, (uint16_t)(slot << 1));
    } else if(!t) {
      x = (uint16_t)(kind << 1);  // the quirk, as in track_objects_stream (a low kind's: no movie)
    } else {
      wr16(DP + 0x14, bus_rd16((high ? 0x860022 : 0x86001E) + (uint32_t)t));
      wr16(DP + 0x16, bus_rd16((high ? 0x860024 : 0x860020) + (uint32_t)t));
      const uint16_t base = bus_rd16(0x860000 + (uint32_t)t);
      wr16(DP + 0x14, (uint16_t)(rd16(0x6591 + (uint32_t)base) + rd16(DP + 0x14)));
      wr16(DP + 0x18, (uint16_t)((slot << 5) + 0x1000));
      wr16(DP + 0x1A, (uint16_t)(slot << 1));
      wr16((high ? 0x4A38 : 0x46C8) + (uint32_t)(uint16_t)((kind & 0x00FF) << 1), rd16(DP + 0x1A));
      const uint16_t src = rd16(DP + 0x14);
      wr16(DP + 0x14, 0x007F);
      upload_vram_now(rd16(DP + 0x18), 0x7F, src, rd16(DP + 0x16));
    }
    x = (uint16_t)(x + 5);
    wr16(DP + 0xA4, x);
    if(rd16(0x02D9) < rd16(0x5B91 + (uint32_t)x)) return;
  }
}
static const RoadShift shift2 = {
  .mid = 0x02BE, .rows = 0x436C, .flags = 0x42EC, .bytes = 0x406F, .out = 0x02BD, .car = 0x1EFE,
  .base = 0x1EC6, .shiftFlags = 0x1E68, .steer = 0x01D2, .at = 0x02B7, .at0 = 0x02B3, .place = 0x02B9,
  // (port request AE: its settle's negative row flag, $82:F7A8-$F7CA, incbin, decoded from its
  // bytes: player 1's, BIT #2 then the byte at $406F, sign-extended)
};

// TG3000_ROUTINE($82:F772) mode1_road_shift_settle2
void mode1_road_shift_settle2(void) { road_shift_settle_for(&shift2); }

// TG3000_ROUTINE($82:F95D) mode1_road_shift_apply2
void mode1_road_shift_apply2(void) { road_shift_apply_for(&shift2); }

// map-fw-29: mode 1, the two-view race: its setup and frame loop, drafted by a delegated agent from
// the listing and the race's pieces; checked by the differential test
// TG3000_ROUTINE($82:DFA2) mode1_road_rows_build_call
// JSR road_rows_build; JSR mode1_road_rows_view2; RTS (mode 1's call: both players' road rows).
void mode1_road_rows_build_call(void) {
  road_rows_build();
  mode1_road_rows_view2();
}

// TG3000_ROUTINE($82:EC2B) mode1_road_shift_frame_call
// JSR road_shift_frame; JSR mode1_road_shift_frame2; RTS (mode 1's call: both players' shifts).
void mode1_road_shift_frame_call(void) {
  road_shift_frame();
  mode1_road_shift_frame2();
}

// mode1_hud_numbers ($82:B234) cut at $82:B2D6, its JSR to race_hud_digits, where mode 1's loop
// enters it ($82:8C25), as the race's loop calls race_hud_digits without hud_markers_write's
// markers. On integration mode1_hud_numbers (src/misc.c) becomes the markers below and a call to
// mode1_hud_digits; the body after the markers moves here unchanged.
// TG3000_ROUTINE($82:B234) mode1_hud_numbers
void mode1_hud_numbers(void) {
  mode1_hud_markers();
  mode1_hud_digits();
}

// (mode1_hud_numbers up to $82:B2D6: its row's C if that row is cut there, .endAt = 0x82B2D6)
void mode1_hud_markers(void) {
  // the markers: hud_markers_put's for both players (two-race-31: its code byte for byte on mode 1's
  // places; a set marker or a badge never ran, the bytes are incbin): player 1's at $7C57 (its
  // badge at $7D85), player 2's at $7E17 from $03C7 (its badge $03D6 at $7F45)
  // (port request AJ: the runs noted for the port, as hud_markers_put's, at mode 1's own first words)
  video_note_hud_run(HUD_RUN_MARKERS, 0x7C57);
  if(rd8(0x03A7) != 0) video_note_hud_run(HUD_RUN_BADGE, 0x7D85);
  hud_markers_at(0x7C57, 0x0398, 0x03A7, 0x7D85);
  video_note_hud_run(HUD_RUN_MARKERS, 0x7E17);
  if(rd8(0x03D6) != 0) video_note_hud_run(HUD_RUN_BADGE, 0x7F45);
  hud_markers_at(0x7E17, 0x03C7, 0x03D6, 0x7F45);
}

// TG3000_ROUTINE($82:B2D6) mode1_hud_digits
// mode1_hud_numbers after its markers: race_hud_digits, then player 2's numbers and messages.
void mode1_hud_digits(void) {
  race_hud_digits();
  // player 2's numbers: race_hud_digits' first half on the record at $02B3 (two-race-31: its
  // incbin sides byte for byte race_hud_digits': bit 2 of $02F7 skips the numbers, to the message
  // line at $82:B4B1; a negative product or speed is made positive; the badge's speed scale)
  if(!(rd16(0x02F7) & 0x0004)) {
  uint16_t a = (uint16_t)((uint32_t)dsp4_multiply((int16_t)rd16(0x02C6), 0x0160) >> 16);
  if(a & 0x8000) a = (uint16_t)-a;
  if(a >= 0x000C) a = 0x000C;
  wr16(0x0040, a);
  for(uint32_t at = 0x004E; at <= 0x0054; at += 2) wr16(at, 0x0157);
  uint16_t s = rd16(0x02C3);
  if(s & 0x8000) s = (uint16_t)-s;
  a = (uint16_t)((uint32_t)dsp4_multiply((int16_t)(uint16_t)(s << 3), (int16_t)(rd8(0x03D6) ? 0x4D3B : 0x3000)) >> 16);
  if(a >= 10) {
    if(a >= 100) {  // the CPU divider (the quotient unclamped: no thousands here)
      hud_digit((uint16_t)(a / 100), 0x004E, 0x0050);
      a = (uint16_t)(a % 100);
    }
    hud_digit((uint16_t)(a / 10), 0x0052, 0x0054);
    a = (uint16_t)(a % 10);
  }
  hud_digit(a, 0x0056, 0x0058);
  wr16(0x0068, 0x0157);
  a = rd16(DP + 0x44);
  if(a >= 10) {
    if(a >= 20) {
      wr16(0x0068, bus_rd16(tg3000_rom(0x83A488)));
      a = (uint16_t)(a - 20);
    } else {
      wr16(0x0068, bus_rd16(tg3000_rom(0x83A486)));
      a = (uint16_t)(a - 10);
    }
  }
  wr16(0x006A, bus_rd16(tg3000_rom(0x83A484) + (uint32_t)(uint16_t)(a << 1)));
  a = rd16(0x030B);
  if(a < 9 && (rd16(0x034A) & 0x8000)) a = 0;
  wr16(0x007E, 0x295B);
  if(a < 8) {
    wr16(0x007E, 0x295D);
    hud_bar_cell_at(0x0090, (uint16_t)(a + 1), 0x1C3E);
    wr16(0x009E, 0x003E);
    for(int x = 6; x >= 0; x -= 2) wr16(0x0076 + (uint32_t)x, 0x2959);
  } else {
    for(int x = 6; x >= 0; x -= 2) {
      a = (uint16_t)(a - 8);
      if(a >= 8) {
        wr16(0x0076 + (uint32_t)x, 0x295A);
        continue;
      }
      wr16(0x0076 + (uint32_t)x, 0x295D);
      hud_bar_cell_at(0x0090, (uint16_t)(a + 1), 0x1C22);
      for(x -= 2; x >= 0; x -= 2) wr16(0x0076 + (uint32_t)x, 0x2959);
      break;
    }
  }
  wr16(0x00A2, bus_rd16(0x838C35 + (uint32_t)((rd16(0x030E) >> 3) & 0x001E)));
  const uint32_t row = (uint16_t)(rd16(DP + 0x4E) << 3);
  for(uint32_t i = 0; i < 8; i += 2) wr16(0x00AC + i, bus_rd16(tg3000_rom(0x83A4D4) + row + i));
  }
  // player 2's message line ($82:B4B1)
  wr16(DP + 0x14, rd16(0x4E3F));
  wr16(DP + 0x16, rd16(0x02E6));
  wr16(DP + 0x18, 0x4E95);
  wr16(DP + 0x1A, rd16(0x4E47));
  wr16(DP + 0x1C, rd16(0x4E4F));
  wr16(DP + 0x3A, 0x0C00);
  race_message_update();
  wr16(0x4E3F, rd16(DP + 0x14));
  wr16(0x02E6, rd16(DP + 0x16));
  wr16(0x4E47, rd16(DP + 0x1A));
  wr16(0x4E4F, rd16(DP + 0x1C));
}

// TG3000_ROUTINE($85:9DAD) mode1_track_map_load2
// track_map_load's second half for mode 1 (RTL), right after it: the track's map unpacked again,
// from $8C:95E3 to $7E:7C73 (the second view's copy, $1040 bytes after the first). two-race-41: a
// track whose $85:A439 word is negative, with player 2's $03CB set, fills it with $3FFF instead,
// track_map_load's fill on $03CB ($85:9DB6, incbin, from its bytes). (The trap was there before,
// on every such track: several are, so a mode 1 race on one of them stopped.)
uint16_t mode1_track_map_load2(uint16_t dp, uint16_t* end) {
  if((bus_rd16(0x85A439 + (uint32_t)rd16(0x047B)) & 0x8000) && rd8(0x03CB)) {
    for(uint32_t x = 0; x < 0x1040; x += 2) wr16(0x7C73 + x, 0x3FFF);
    return 0;
  }
  const uint32_t map = tg3000_rom(0x8C95E3);
  return decompress(dp, (uint8_t)(map >> 16), (uint16_t)map, 0x7E, 0x7C73, end);
}

// TG3000_ROUTINE($85:BED1) mode1_road_frame
// Mode 1's road for both views at once (RTL; its setup's first road frame, race_road_frame_alt's
// counterpart): the two views' projections, $1E46/$1E4A = $00D0 and $1E48/$1E4C = $00D2, the HDMA
// lists, $016C-$0172 = $015C-$0162, $01DC/$01DE = $00E0; then both band merges (vs_bands_merge,
// its result returned).
uint16_t mode1_road_frame(void) {
  mode1_road_project_view1();
  mode1_road_project2_view1();
  mode1_road_project_view2();
  mode1_road_project2_view2();
  wr16(0x1E46, rd16(0x00D0));
  wr16(0x1E4A, rd16(0x00D0));
  wr16(0x1E48, rd16(0x00D2));
  wr16(0x1E4C, rd16(0x00D2));
  mode1_road_lists();
  wr16(0x016C, rd16(0x015C));
  wr16(0x016E, rd16(0x015E));
  wr16(0x0170, rd16(0x0160));
  wr16(0x0172, rd16(0x0162));
  wr16(0x01DC, rd16(0x00E0));
  wr16(0x01DE, rd16(0x00E0));
  return vs_bands_merge();
}

// TG3000_ROUTINE($82:89B5) mode1_load_head
// Mode 1's setup's head, entered from the race wrapper's mode table ($82:8418, mode 1), up to
// $82:89C5: the screen image (race_load's), then a frame's wait (the race has none here).
void mode1_load_head(void) {
  video_load_screen_long(0x8396DD);
  wait_frames(1);
}

// TG3000_ROUTINE($82:89C5) mode1_load
// Mode 1's setup after its first wait, up to the track's piece ($82:8AFB): race_load's with
// mode 1's interrupt vectors (the NMI's entry $85:8AF2, nmi_mode1_prologue; its dispatch $0008 =
// $8B05, nmi_mode1_tail; the IRQ $85:95BD, irq_ack_only); the fixed colour; the track's settings; race_state_reset; the track's segments; the graphics (the car's
// by $01E4) unpacked to VRAM and to $7F:0000 (from $8F:852E); the track's sky row; the blocks
// twice (VRAM $7C00 and $7DC0, $380 bytes each: one a view), the backdrop, the HUD rows; 32
// colours from $8D:8B70; the HUD's tiles; then the track's tiles (race_load loads them first).
// The sound loader runs outside the demo only: mode1_sound (two-race-1).
void mode1_load(void) {
  // (LDA $4210: the NMI flag read, its value unused; the platform acknowledges for itself)
  wr16(0x0008, 0x8B05);
  wr16(0x0005, 0x95BD);
  wr8(0x0007, 0x85);
  wr16(0x0001, 0x8AF2);
  wr8(0x0003, 0x85);
  video_set_fixed_color(0x25);
  video_set_fixed_color(0x4B);
  video_set_fixed_color(0x8A);
  track_settings_load();
  race_state_reset();
  track_segments_load(DP);
  const uint32_t gfx = tg3000_rom(0x8F85F5);
  decompress_to_vram(DP, (uint8_t)(gfx >> 16), (uint16_t)gfx, 0x5AC0);
  const uint16_t car = rd16(0x01E4);
  if(car & 0x8000) decompress_to_vram(DP, 0x9D, 0x9F2A, 0x0000);
  else if(car != 0) decompress_to_vram(DP, 0x9C, 0xA04F, 0x0000);
  else decompress_to_vram(DP, 0x9C, 0x9093, 0x0000);  // (two-race-40: $82:8A19, incbin, from its bytes;
                                                       // the port saw race_load's same pick)
  uint16_t end;
  const uint32_t blocks = tg3000_rom(0x8F852E);
  decompress(DP, (uint8_t)(blocks >> 16), (uint16_t)blocks, 0x7F, 0x0000, &end);
  wr16(0x10078, bus_rd16(tg3000_rom(0x83A484) + (uint32_t)(uint16_t)(rd16(0x1F06) << 1)));
  tile_block_5x5(0x30F4);
  wr16(DP + 0x14, 0x007F);  // (the uploads' bank, kept in D+$14 as the original does)
  upload_vram_now(0x7C00, 0x7F, 0x0000, 0x0380);
  tile_block_5x5(0x30F4);
  wr16(DP + 0x14, 0x007F);
  upload_vram_now(0x7DC0, 0x7F, 0x0000, 0x0380);
  track_backdrop_load(DP);
  track_block_triple(DP);
  wr16(DP + 0x14, 0x007E);
  upload_vram_now(0x57A0, 0x7E, 0x217C, 0x0190);
  wr16(DP + 0x14, 0x007E);
  upload_vram_now(0x5868, 0x7E, 0x217C, 0x0190);
  const uint32_t colours = tg3000_rom(0x8D8B70);
  upload_cgram_now(0x00, (uint8_t)(colours >> 16), (uint16_t)colours, 0x0040);
  decompress_to_vram(DP, 0x99, 0xB3D5, 0x0EE0);
  track_tiles_load(rd16(0x047B));
}

// TG3000_ROUTINE($82:8ADE) mode1_sound
// (two-race-1) Outside the demo, after mode1_load's test of $047C: the race's sound, race_sound's
// code inline (wait_03e0, sound_load_race, the volume $7F, $045F from $03DD bit 2).
void mode1_sound(void) { race_sound(); }

// TG3000_ROUTINE($82:8AFB) mode1_track_build
// Mode 1's track piece, up to its first wait ($82:8B6C): race_track_build's clears (of the direct
// page words, D+$50-$58 alone); the map (track_map_load, then mode 1's second copy), the track,
// both players' objects, the HUD's numbers (mode1_hud_numbers: hud_markers_write's place); then
// the sizes of DMA slots 1-3 cleared (the race clears them after its wait).
void mode1_track_build(void) {
  wr16(0x002E, 0x0010);
  wr16(0x0030, 0x0000);
  wr16(0x0212, 0);
  wr16(0x02C5, 0);
  wr16(0x003E, 0);
  wr16(0x0040, 0);
  wr16(DP + 0x3E, 0);
  wr16(DP + 0x40, 0);
  wr16(0x005A, 0);
  wr16(0x005C, 0);
  wr16(0x005D, 0);
  wr16(0x005F, 0);
  wr16(0x0235, 0xFFFF);
  wr16(0x02E8, 0xFFFF);
  wr16(0x0060, 3);
  wr16(0x0062, 3);
  wr16(0x0142, 0x000C);
  wr16(0x0144, 0x000B);
  static const uint8_t dp_words[] = {0x50, 0x52, 0x54, 0x56, 0x58};
  for(unsigned i = 0; i < sizeof dp_words; i++) wr16((uint16_t)(DP + dp_words[i]), 0);
  uint16_t end;
  track_map_load(DP, &end);
  mode1_track_map_load2(DP, &end);
  track_setup_load();
  track_rows_build();
  track_objects_stream();
  mode1_track_objects_stream2();
  mode1_hud_numbers();
  dma_stream_size(1, 0);
  dma_stream_size(2, 0);
  dma_stream_size(3, 0);
}

// TG3000_ROUTINE($82:8B6C) mode1_track_start_head
// After the track's piece, up to the JSL to mode1_road_frame ($82:8B98; race_track_start's cut,
// dsp4-01t): a frame's wait; mode 1's race vectors (the NMI's dispatch $0008 = $8B49,
// nmi_mode1_full; its entry $85:8AF2 and the IRQ $85:95BD again); both players' road rows.
void mode1_track_start_head(void) {
  wait_frames(1);
  // (LDA $4210: the NMI flag read; the platform acknowledges for itself)
  wr16(0x0008, 0x8B49);
  wr16(0x0005, 0x95BD);
  wr8(0x0007, 0x85);
  wr16(0x0001, 0x8AF2);
  wr8(0x0003, 0x85);
  mode1_road_rows_build_call();
}

// TG3000_ROUTINE($82:8B9C) mode1_track_start_tail
// After the road's first frame, up to the first frame drawn ($82:8BD5): the fade in and the
// countdown's start ($1ECE = $8002); a frame's wait; the race's frame counts; the announcement
// ($11, $1000); a frame's wait; the announcement ($11, $4000).
void mode1_track_start_tail(void) {
  wr16(0x0148, 0x0F00);
  wr16(0x0146, 0x0080);
  wr16(0x1ECE, 0x8002);
  wait_frames(1);
  wr16(0x00BA, 0);
  wr16(0x1E9E, 1);
  sound_request(0x0011, 0x1000);
  wait_frames(1);
  sound_request(0x0011, 0x4000);
}

// TG3000_ROUTINE($82:8BD5) mode1_first_frame
// The setup's last piece, up to the loop ($82:8C00): the bottom view drawn and flagged for the
// NMI ($00B8 bit 1), its wait; the top view drawn and flagged (bit 0), its wait; the interrupts
// on (CLI); in the demo, both players' message $43.
void mode1_first_frame(void) {
  mode1_frame_draw_view2();
  wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0002));
  while(rd16(0x00B8) & 0x0002) platform_wait_vblank();
  mode1_frame_draw_view1();
  wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0001));
  while(rd16(0x00B8) & 0x0001) platform_wait_vblank();
  // (CLI)
  if(rd16(0x047C) & 0x8000) {
    wr16(0x0233, 0x0043);
    wr16(0x02E6, 0x0043);
  }
}

// Mode 1's setup from its track's first wait up to the loop ($82:8B6C-$82:8C00).
void mode1_track_start(void) {
  mode1_track_start_head();
  mode1_road_frame();
  mode1_track_start_tail();
  mode1_first_frame();
}

// TG3000_ROUTINE($82:8C00) mode1_frame_head
// Mode 1's loop, from its head up to its first wait ($82:8C3A): the countdown, both cars' frames,
// the other cars', both players' bands, segments, road rows and shifts, the places; the HUD's
// numbers once per drawn frame (mode1_hud_digits); the bottom view drawn and flagged ($00B8 bit 1).
void mode1_frame_head(void) {
  race_countdown();
  mode1_cars_frame();
  race_cars_frame();
  mode1_car_bands();
  player_segment_step();
  player2_segment_step();
  mode1_road_rows_build_call();
  mode1_road_shift_frame_call();
  race_positions_update();
  if(!(rd16(0x00B8) & 0x0004)) {
    mode1_hud_digits();
    wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0004));
  }
  mode1_frame_draw_view2();
  wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0002));
  platform_view_flagged(0x0002);  // (port request AM)
}

// TG3000_ROUTINE($82:8C3A) mode1_frame_wait
// The loop's first wait: until the NMI has taken the last top view ($00B8 bit 0 cleared; A = 1).
void mode1_frame_wait(void) {
  while(rd16(0x00B8) & 0x0001) platform_wait_vblank();
}

// TG3000_ROUTINE($82:8C3F) mode1_frame_view1
// The top view drawn and flagged for the NMI ($00B8 bit 0), up to the second wait ($82:8C4B).
void mode1_frame_view1(void) {
  mode1_frame_draw_view1();
  wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0001));
  platform_view_flagged(0x0001);  // (port request AM)
}

// TG3000_ROUTINE($82:8C4B) mode1_frame_wait2
// The loop's second wait: until the NMI has taken the bottom view ($00B8 bit 1 cleared; A = 2).
void mode1_frame_wait2(void) {
  while(rd16(0x00B8) & 0x0002) platform_wait_vblank();
}

// TG3000_ROUTINE($82:8E33) mode1_pause
// (two-race-7) Mode 1's pause, race_pause's for two views: "PAUSE" ($88) and a blank ($8C) by turns
// on both views' lines ($7E:4E61 and $7E:4E95, their words $4E4D/$4E4F saved and cleared), $40
// frames each; Start on either pad resumes (the two players' lines put back from $0233 and $02E6).
// two-race-32: L and R held on either pad quits ($82:8EFC, incbin, from its bytes: race_pause's
// quit, the fade, $0446 = $FFFF, then four PLAs, its return address among them, and JMP $8D6D, mode
// 1's way out without the results' order): true. $03E2 bit 2's way ($82:8E48, incbin) is race_pause's.
bool mode1_pause(void) {
  wr16(0x0026, (uint16_t)(rd16(0x0026) | 0x0010));
  wr16(0x03E0, 0xFFFC);
  if(rd16(0x03E2) & 0x0004) wr16(0x1E94, (rd16(0x1E94) & 0x8000) ? rd16(0x047B) : 0x8000);
  const uint16_t saved1 = rd16(0x4E4D), saved2 = rd16(0x4E4F);  // $7E:4E4D, $7E:4E4F
  wr16(0x4E4D, 0);
  wr16(0x4E4F, 0);
  for(;;) {
    for(int shown = 1; shown >= 0; shown--) {
      text_centred_line_at(0x4E61, shown ? 0x0088 : 0x008C);
      text_centred_line_at(0x4E95, shown ? 0x0088 : 0x008C);
      wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0004));
      for(uint16_t x = 0x0040; x != 0; x--) {
        if(pressed_take_at(0x0012, 0x1000) || pressed_take_at(0x000E, 0x1000)) {
          text_centred_line_at(0x4E61, (uint16_t)(rd16(0x0233) << 1));
          text_centred_line_at(0x4E95, (uint16_t)(rd16(0x02E6) << 1));
          wr16(0x4E4F, saved2);
          wr16(0x4E4D, saved1);
          wr16(0x03E0, 0x0004);
          wr16(0x0026, (uint16_t)(rd16(0x0026) & ~0x0010));
          return false;
        }
        if((rd16(0x000C) & 0x0030) == 0x0030 || (rd16(0x0010) & 0x0030) == 0x0030) {  // L and R: quit
          wr16(0x0148, 0);
          wr16(0x0146, 0xFF00);
          while(rd16(0x0146) != 0) platform_wait_vblank();  // (the fade, done by the NMI)
          wr16(0x0446, 0xFFFF);
          return true;
        }
        wait_frames(1);
      }
    }
  }
}

// TG3000_ROUTINE($82:8C50) mode1_frame_rest
// The loop's rest, up to the jump back ($82:8D61): the frames the NMI took kept ($1E9E); the
// demo's end on any button; outside the demo, Start on either pad pauses (mode1_pause); the race's
// end (both players' bit 2 of $0244/$02F7, or $1F08 at 10: $82:8CC7) as race_frame_rest's, with
// player 2's $02E6 (two-race-7). The $03E2 bit 2 test ($82:8C9A) never runs (a trap). True when
// the loop ends (the fade done: $82:8D64).
// two-race-7: in two rows, split where the pause returns ($82:8C92): mode1_frame_start, the frames
// read and the pad tests (with the pause), and mode1_frame_rest_at, the rest, on those frames (X)
static bool mode1Quit;  // two-race-32: the pause quit (L and R): the loop leaves at $82:8D6D

uint16_t mode1_frame_start(void) {
  const uint16_t frames = rd16(0x00BA);
  if(!(rd16(0x047C) & 0x8000)) {  // outside the demo: Start on either pad pauses (two-race-1, -7)
    if((pressed_take_at(0x000E, 0x1000) || pressed_take_at(0x0012, 0x1000)) && rd16(0x014A) == 0x0F00)
      mode1Quit = mode1_pause();
  } else if((rd16(0x000C) | rd16(0x0010) | rd16(0x0014) | rd16(0x0018)) & 0xFFF0) {  // the demo's end
    wr16(0x047D, (uint16_t)(rd16(0x047D) & ~0x007F));
    wr16(0x0148, 0);
    wr16(0x0146, 0xFF80);
  }
  return frames;
}

bool mode1Restart;  // (two-race-56: the debug track select's JMP back to mode1_load_head)

// TG3000_ROUTINE($82:8C92) mode1_frame_rest2
bool mode1_frame_rest_at(uint16_t frames) {
  if(rd16(0x03E2) & 0x0004) {  // INFODATA: Select opens the debug track select (two-race-56)
    const uint16_t p = rd16(0x000E);
    wr16(0x000E, (uint16_t)(p & ~0x2000));
    if(p & 0x2000) {
      mode1_debug_select();
      mode1Restart = true;
      return true;
    }
  }
  wr16(0x00BA, 0);
  wr16(0x1E9E, frames);
  const uint16_t done = (uint16_t)((rd16(0x0244) ^ rd16(0x02F7) ^ 0x0004) & rd16(0x0244));
  if((done & 0x0004) || rd16(0x1F08) >= 0x000A) {  // the race over (two-race-7): race_frame_rest's
    uint16_t t = rd16(0x1ED0);
    if(t == 0) {
      // port request AA: player 1 not done when the race ends (player 2 finished, or $1F08 at 10):
      // its line "3C" as player 2's (ported from the ROM's bytes, $82:8CD4: LDA #$3C, STA $0233;
      // no movie runs it yet)
      if(!(rd16(0x0244) & 0x0004)) wr16(0x0233, 0x003C);
      if(!(rd16(0x02F7) & 0x0004)) wr16(0x02E6, 0x003C);  // player 2's line: "3C" as the race's $0233
      for(uint32_t y = 0, x = 0; y < 0x28; y += 2, x += 0x35) {
        wr16(0x6991 + y, rd16(0xFAB5 + x));
        wr16(0x69B9 + y, rd16(0xFAB7 + x));
        wr16(0x69E1 + y, rd16(0xFAD3 + x));
        wr16(0x6A09 + y, rd16(0xFADE + x));
      }
      wr16(0x6A31, rd16(0x1F08));
      t = 0x7F10;
      wr16(0x1ED0, t);
    }
    if(!(t & 0x8000)) {
      t = (uint16_t)(rd16(0x1ED0) + rd16(0x1E9E));
      wr16(0x1ED0, t);
      if(t & 0x8000) {
        wr16(0x0148, 0);
        wr16(0x0146, 0xFF80);
        if(!(rd16(0x047C) & 0x8000)) wr16(0x03E0, 0xFFFF);
      }
    }
  }
  platform_frame_overrun();  // (port request AI: the NMI that lands inside the frame on the console)
  return rd16(0x0146) == 0 && !(rd16(0x014A) & 0x0F00);
}

bool mode1_frame_rest(void) {
  const uint16_t frames = mode1_frame_start();
  if(mode1Quit) return true;  // (the pause quit: straight to $82:8D6D)
  return mode1_frame_rest_at(frames);
}

// TG3000_ROUTINE($82:8D64) mode1_end
// The loop's way out, race_end's: outside the demo the cars ordered for the results
// (race_order_sort, $82:8D69: two-race-7); HDMA off and the interrupts off (SEI), a frame's wait;
// the setup returns (race_wrapper).
void mode1_end(void) {
  const bool quit = mode1Quit;  // (the pause quit enters at $82:8D6D: no results' order)
  mode1Quit = false;
  if(!quit && !(rd16(0x047C) & 0x8000)) {
    uint16_t x, y;
    race_order_sort(&x, &y);
  }
  video_hdma_enable(0x00);  // (its 16-bit STZ $420B: no DMA kicked, and HDMA off)
  wait_frames(1);  // (after SEI)
}
const RoadEdgeRec road_edge_rec2 = {
  .car = 0x1F00, .rowsL = 0x41EC, .rowsR = 0x44EC, .rowsMid = 0x43EC, .rows = 0x436C, .at = 0x02B5, .side = 0x02F5,
  .sideOut = 0x02BB, .width = 0x1F02, .width2 = 0x1F04, .out = 0x02BD, .atLo = 0x02B7, .at0 = 0x02B3, .carLo = 0x1EFE,
  .clr1 = 0x1EEA, .clr2 = 0x1EEC,
};

// map-fw-27: road_shift_frame for mode 1's second player: its record ($02D7, $02D9, $0313/$0314,
// $02B3-$02BF, $02DC), its rows ($436C/$436E), $1EFE/$1F00, $1EC6/$1EC8, $01D2, its own handler
// tables ($82:F4C1, $82:F4B5). demo_mode1 runs the clear ($F488) and the commit ($F48F); race1 on
// into the title's second mode 1 demo (race1_demos.txt) runs the by place ($F655, two-race-16/-18),
// by the row ($F764) and the apply ($F95D, port request AD). Its copies of road_edges_side ($F4C5)
// and road_edge_shift ($F5C8, incbin) stay traps.
// TG3000_ROUTINE($82:F3D4) mode1_road_shift_frame2
void mode1_road_shift_frame2(void) {
  wr16(DP + 0x3C, 0);
  const uint32_t x = (uint16_t)(rd16(0x02D9) << 1) & 0x003E;
  wr16(DP + 0x16, (uint16_t)x);
  const uint16_t t = (uint16_t)((rd16(0x02D7) >> 1) & 0xFF80);
  const uint32_t p = (uint32_t)dsp4_multiply((int16_t)(uint16_t)((uint16_t)(rd16(0x436E + x) - rd16(0x436C + x)) << 1), (int16_t)t);
  wr16(DP + 0x14, t);
  wr16(0x1EFE, (uint16_t)p);
  uint16_t at = (uint16_t)((uint16_t)(p >> 16) + rd16(0x436C + x));
  if(at != 0 && !(at & 0x8000)) at--;
  wr16(0x1F00, at);
  if(code_us(0x82, bus_rd16(tg3000_rom(0x82F4C1) + (uint32_t)rd8(0x0314))) == 0xF4C5) {
    road_edges_side_for(&road_edge_rec2);  // two-race-30: road_edges_side's copy ($F4C5, from its bytes)
  } else {
    if(code_us(0x82, bus_rd16(tg3000_rom(0x82F4C1) + (uint32_t)rd8(0x0314))) != 0xF488)
      tg3000_unported("$82:F41D: mode 1's second road shift, a first handler past its table");
    wr16(0x02F5, 0);  // $F488: the clear
    wr16(0x02BB, 0);
  }
  const uint16_t lo = rd16(0x1EFE), hi = rd16(0x1F00);
  const uint16_t handler = code_us(0x82, bus_rd16(tg3000_rom(0x82F4B5) + (uint32_t)rd8(0x0313)));
  if(handler == 0xF655) {  // two-race-16: road_shift_by_place's copy (the title's mode 1 demo)
    const uint16_t flags = rd16(0x1E68);
    if(rd16(0x02D9) & 0x0040) {  // port request AC: the apply's side ($82:F65D, incbin: from its bytes)
      wr16(0x1E68, (uint16_t)(((flags & 0x7FFF) >> 1) | ((flags & 0x0001) ? 0x8000 : 0)));
      mode1_road_shift_apply2();
      wr16(0x1E68, flags);
    } else {
      mode1_road_shift_settle2();
      wr16(0x1E68, (uint16_t)((flags & 0xFFFE) | (rd16(0x1E68) >> 15)));
    }
  } else if(handler == 0xF764) {  // port request AD: by the row (race1 on, the title's mode 1 demo)
    if((rd16(0x02D9) & 0x003E) < 0x0018) mode1_road_shift_settle2();
    else mode1_road_shift_apply2();
  } else if(handler == 0xF95D) {  // port request AD: the apply
    mode1_road_shift_apply2();
  } else if(handler == 0xF5C8) {  // two-race-30: road_edge_shift's copy (from its bytes)
    road_edge_shift_for(&road_edge_rec2);
  } else if(handler != 0xF48F) {
    tg3000_unported("$82:F42F: mode 1's second road shift, a handler past its table");
  } else {  // $F48F: race_scroll_commit's, with player 2's record
    wr16(0x1EEA, 0);
    wr16(0x1EEC, 0);
    const uint32_t total = ((uint32_t)rd16(0x1F00) << 16 | rd16(0x1EFE)) + ((uint32_t)rd16(0x02B9) << 16 | rd16(0x02B7));
    wr16(0x02B3, rd16(0x02B7));
    wr16(0x02B5, rd16(0x02B9));
    wr16(0x1EFE, (uint16_t)total);
    wr16(0x1F00, (uint16_t)(total >> 16));
    wr16(0x02BD, 0);
    wr16(0x02BF, 0);
  }
  wr16(0x1EC8, hi);
  wr16(0x1EC6, lo);
  const uint16_t v = rd16(0x01D2);
  wr16(0x02DC, v);
  const uint16_t n = (v & 0x8000) ? (uint16_t)-v : v;
  const uint8_t d = rd8(0x1E9E);
  const uint16_t q = d ? (uint16_t)(n / d) : 0xFFFF;  // the CPU divider
  wr16(0x01D2, (uint16_t)dsp4_multiply((v & 0x8000) ? 1 : -1, (int16_t)q));
}
// TG3000_ROUTINE($82:8D78) mode1_debug_select
// Mode 1's copy of race_debug_select (two-race-56, from its bytes): mode1_hud_digits; R and L, no X;
// no $03E0 write; after the $0446 table (8-bit, SEP #$30) the bytes $0446 and $0450 swapped, then
// $0447 and $0454; the vectors $0005 = $95BD, $0008 = $8B05; a frame; then the original JMPs to
// mode1_load_head.
static void mode1_debug_select_hud(void) {
  if(!(rd16(0x00B8) & 0x0004)) {
    mode1_hud_digits();
    wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0004));
  }
}
void mode1_debug_select(void) {
  wr16(0x1E94, rd16(0x047B));
  mode1_debug_select_hud();
  for(;;) {
    if(pad_take(0x0010)) {
      wr16(0x1E94, (uint16_t)(rd16(0x1E94) + 1));
      if(!((uint16_t)(rd16(0x1E94) - 0x002F) & 0x8000)) wr16(0x1E94, 0);
    }
    if(pad_take(0x0020)) {
      wr16(0x1E94, (uint16_t)(rd16(0x1E94) - 1));
      if(rd16(0x1E94) & 0x8000) wr16(0x1E94, 0x002E);
    }
    if(pad_take(0x2000)) break;
    mode1_debug_select_hud();  // the next pass's head (as race_debug_select)
    platform_wait_vblank();
  }
  wr16(0x047B, rd16(0x1E94));
  wr16(0x1E94, 0xFFFF);
  wr16(0x0148, 0);
  wr16(0x0146, 0xFF00);
  while(rd16(0x0146) != 0) platform_wait_vblank();
  while(rd16(0x00B8) & 0x0003) platform_wait_vblank();
  wait_frames(1);
  for(uint16_t i = 0; i < 10; i++) wr16((uint16_t)(0x0446 + 2 * i), (uint16_t)(0x0100 + 0x0202 * i));
  uint8_t a = rd8(0x0446), x = rd8(0x0450);
  wr8(0x0450, a);
  wr8(0x0446, x);
  a = rd8(0x0447), x = rd8(0x0454);
  wr8(0x0454, a);
  wr8(0x0447, x);
  wr16(0x0005, 0x95BD);  // (after SEI)
  wr16(0x0008, 0x8B05);
  wait_frames(1);
}

// TG3000_ROUTINE($82:E503) mode1_road_rows_view2
// road_rows_build for mode 1's bottom view: player 2's record ($02B3..), its tables ($406C..
// $45AC, the race's + $580), its cursors D+$A4/$A6, $1EE8/$1EE2/$1EE4 for $1EE6/$1EDE/$1EE0,
// $1E68 for $1E66, $1E20 for $1E1E, the handler table $82:826E (= $819E + 2 * $68); the road kind's $0A check absent.
void mode1_road_rows_view2(void) {
  // the road's sideways place $01D2 over the rows crossed ($7E:406E, by DSP-4 products)
  uint32_t x = (uint16_t)((uint16_t)(rd16(0x02F1) + rd16(0x1EE8)) << 1) & 0x003E;
  uint16_t crossed = (uint16_t)(rd16(0x02D9) - rd16(0x02F1));
  if(crossed != 0) {
    const uint16_t back = (uint16_t)(0 - rd16(0x02EF));
    uint32_t p = (uint32_t)dsp4_multiply((int16_t)((back >> 8) & 0x00FF), (int16_t)rd16(0x406E + x));
    wr16(DP + 0x14, (uint16_t)((p << 8) & 0xFF00));
    wr16(DP + 0x16, (uint16_t)((p >> 8) & 0x00FF));
    uint16_t a = (uint16_t)(p >> 8);
    wr16(0x01D2, a);
    x += 2;
    if(--crossed != 0) {
      uint32_t c = rd16(0x02EF) == 0;  // the carry of the SBC above
      do {
        const uint32_t sum = (uint32_t)a + rd16(0x406E + x) + c;
        a = (uint16_t)sum;
        c = sum >> 16;
        x += 2;
      } while(--crossed != 0);
      wr16(0x01D2, a);
    }
    p = (uint32_t)dsp4_multiply((int16_t)(uint16_t)((rd16(0x02D7) & 0xFF00) >> 1), (int16_t)(uint16_t)(rd16(0x406E + x) << 1));
    wr16(0x01D2, (uint16_t)((uint16_t)(p >> 16) + rd16(0x01D2)));
  } else {
    const uint32_t p = (uint32_t)dsp4_multiply((int16_t)(uint16_t)((uint16_t)((rd16(0x02D7) & 0xFF00) - rd16(0x02EF)) >> 1),
                                               (int16_t)(uint16_t)(rd16(0x406E + x) << 1));
    wr16(0x01D2, (uint16_t)(p >> 16));
  }
  uint16_t row = (uint16_t)(rd16(0x02F1) + 0x0020 + rd16(0x1EE8));
  if(row >= rd16(0x019A)) row = (uint16_t)(row - rd16(0x019A));
  wr16(DP + 0x16, row);
  wr16(0x02EF, (uint16_t)(rd16(0x02D7) & 0xFF00));
  const uint16_t rows = (uint16_t)(rd16(0x02D9) - rd16(0x02F1));
  if(rows != 0) {
    wr16(DP + 0x14, rows);
    wr16(0x02F3, (uint16_t)(rows + rd16(0x02F3)));
    wr16(DP + 0x22, rd16(0x1EE2));
    x = (uint16_t)(rd16(0x02F1) << 1) & 0x003E;
    wr16(0x1F02, (uint16_t)(rd16(0x43EE + x) - rd16(0x43EC + x)));
    wr16(0x1F04, (uint16_t)(rd16(0x436E + x) - rd16(0x436C + x)));
    // each new row of the road (D+$14 of them), at row D+$16
    do {
      if(rd16(DP + 0x16) >= rd16(DP + 0x22)) {  // the armed jump: the rows past it
        wr16(DP + 0x16, (uint16_t)(rd16(DP + 0x16) + rd16(0x1EE4)));
        wr16(DP + 0x22, 0x7FFF);
      }
      const uint16_t d16 = rd16(DP + 0x16);
      wr16(DP + 0x18, (uint16_t)((uint16_t)dsp4_multiply((int16_t)((uint16_t)(d16 << 2) >> 8), 0x000A) + rd16(DP + 0x98)));
      const uint32_t entry = rd16(DP + 0x18);
      const uint32_t y = (uint16_t)(d16 << 1) & 0x003E;
      wr16(DP + 0x1A, (uint16_t)y);
      wr16(DP + 0x1C, (uint16_t)(d16 & 0x003E));
      const uint32_t c16 = d16 >> 15;  // the ASL's carry
      uint32_t at = (uint16_t)(rd16(DP + 0x1C) + bus_rd16(0x840000 + entry) + c16);
      wr16(0x406C + y, bus_rd16(0x850000 + at));
      wr16(0x40AC + y, bus_rd16(0x850000 + at));
      at = (uint16_t)(rd16(DP + 0x1C) + bus_rd16(0x840002 + entry));
      const uint16_t up = (uint16_t)(bus_rd16(0x850000 + at) - rd16(0x1E20));
      wr16(0x40EC + y, up);
      wr16(0x412C + y, up);
      if((y & 0x0006) == 0x0006) wr16(0x1E20, bus_rd16(0x850000 + at));
      uint16_t a = (y & 0x0002) ? (uint16_t)(rd16(DP + 0x1C) | 0x0001) : rd16(DP + 0x1C);
      a = (uint16_t)(a << 1);
      if(!(a & 0x0040)) at = (uint16_t)(a + bus_rd16(0x840006 + entry));
      else at = (uint16_t)((a & 0x003F) + bus_rd16(0x840008 + entry));
      wr16(0x426C + y, rd16(0x5391 + at));
      wr16(0x42AC + y, rd16(0x5391 + at));
      // the list at $85:(+4): pairs of (value, limit), the value of the first whose limit reaches
      // the row ($82:E6CE; two-race-16: its next pairs, $E6DB-$E6EF, incbin, decoded from its
      // bytes: two pairs a pass, X += 8, the 16-bit X wrapping)
      uint16_t list = bus_rd16(0x840004 + entry);
      uint16_t v;
      for(uint32_t pass = 0;; pass++) {
        if(pass == 0x2000) tg3000_unported("$82:E6EE: mode 1's road rows (view 2): a row list with no limit reaching the row (the original never ends)");
        v = bus_rd16(0x850000 + (uint32_t)list);
        if(bus_rd16(0x850002 + (uint32_t)list) >= rd16(DP + 0x1A)) break;
        v = bus_rd16(0x850004 + (uint32_t)list);
        if(bus_rd16(0x850006 + (uint32_t)list) >= rd16(DP + 0x1A)) break;
        list = (uint16_t)(list + 8);
      }
      wr16(0x416C + y, v);
      wr16(0x41AC + y, v);
      wr16(0x42EC + y, 0);
      wr16(0x432C + y, 0);
      uint32_t seg = (uint16_t)(rd16(DP + 0x9C) + rd16(DP + 0xA6));
      if(rd16(DP + 0x16) < bus_rd16(0x840000 + seg)) {  // before the segment
        if((uint16_t)(rd16(DP + 0x16) + 1) == rd16(DP + 0x22) && (rd16(0x1E68) & 0x8000)) {
          wr16(0x42EC + y, 0x8002);
          wr16(0x432C + y, 0x8002);
        }
        const uint16_t edge = (uint16_t)(((rd16(DP + 0x16) & 0x0007) << 3) + rd16(0x1F0C));
        wr16(0x456C + y, edge);
        wr16(0x45AC + y, edge);
        goto flat;
      }
      // a row in a segment (two-race-14: real play runs it, the 60k movie on the firmware; the listing
      // decodes it since map-fw-1, and this follows it; its shapes other than $E7CF and a negative
      // curve, $E7D4, are not in the listing: traps below)
      uint16_t diff = (uint16_t)(rd16(DP + 0x16) - bus_rd16(0x840000 + seg));
      while(diff >= 0x0040) {  // past the segment's end: the next ones
        const uint16_t f = (uint16_t)(0x0008 | rd16(0x42EC + y));
        wr16(0x42EC + y, f);
        wr16(0x432C + y, f);
        wr16(0x456C + y, rd16(0x426A + y));
        wr16(0x45AC + y, rd16(0x426A + y));
        wr16(DP + 0xA6, (uint16_t)(rd16(DP + 0xA6) + 0x0014));
        if(!(rd16(0x1E68) & 0x8000)) {
          wr16(0x1EE8, bus_rd16(0x840010 + seg));
          wr16(DP + 0x16, (uint16_t)(rd16(0x1EE8) + rd16(DP + 0x16)));
        }
        seg = (uint16_t)(rd16(DP + 0x9C) + rd16(DP + 0xA6));
        if(rd16(DP + 0x16) < bus_rd16(0x840000 + seg)) goto flat;
        diff = (uint16_t)(rd16(DP + 0x16) - bus_rd16(0x840000 + seg));
      }
      if(diff == 0x003E && (rd16(0x1E68) & 0x8000)) {
        wr16(0x42EC + y, 0x8001);
        wr16(0x432C + y, 0x8001);
      }
      {
        const uint16_t d1e = (uint16_t)(diff << 1);
        wr16(DP + 0x1E, d1e);
        wr16(DP + 0x20, (uint16_t)seg);
        at = (uint16_t)(d1e + bus_rd16(0x840004 + seg));
        wr16(0x436C + y, bus_rd16(0x850000 + at));
        wr16(0x43AC + y, bus_rd16(0x850000 + at));
        at = (uint16_t)(d1e + bus_rd16(0x840006 + seg));
        wr16(0x43EC + y, bus_rd16(0x850000 + at));
        wr16(0x442C + y, bus_rd16(0x850000 + at));
        // $E7B4: JMP ($E7B7,x), the shape's handler: $E7CF (the curve's sign) or (two-race-43, from its
        // bytes) $E7BB, a flat shape: $41EC/$422C = $FF00 and $44EC/$452C = $0100, then the join
        const uint16_t shape = code_us(0x82, bus_rd16(tg3000_rom(0x82E7B7) + (uint32_t)bus_rd16(0x84000A + seg)));
        if(shape != 0xE7CF && shape != 0xE7BB)
          tg3000_unported("$82:E7B4: mode 1's road rows (view 2): a shape past its table");
        if(shape == 0xE7BB) {
          wr16(0x41EC + y, 0xFF00);
          wr16(0x422C + y, 0xFF00);
          wr16(0x44EC + y, 0x0100);
          wr16(0x452C + y, 0x0100);
        } else if(rd16(0x436C + y) & 0x8000) {  // port request AB: a negative curve ($82:E7D4; the title's mode 1 demo)
          const uint16_t e = (uint16_t)((rd16(0x436C + y) >> 1) | 0x8000);  // SEC, ROR: its half, signed
          wr16(0x41EC + y, e);
          wr16(0x422C + y, e);
          wr16(0x44EC + y, 0x3FFF);
          wr16(0x452C + y, 0x3FFF);
        } else {
          const uint16_t e = (uint16_t)(rd16(0x436C + y) >> 1);
          wr16(0x44EC + y, e);
          wr16(0x452C + y, e);
          wr16(0x41EC + y, 0xC001);
          wr16(0x422C + y, 0xC001);
        }
        uint32_t s2 = rd16(DP + 0x20);
        uint16_t b = d1e;
        if(b >= 0x0040) {
          b = (uint16_t)(b - 0x0040);
          s2 += 2;
        }
        at = (uint16_t)(b + bus_rd16(0x84000C + s2));
        wr16(0x456C + y, rd16(0x5391 + at));
        wr16(0x45AC + y, rd16(0x5391 + at));
        goto event;
      }
    flat:  // $E82B: no curve, the edges at the events' places
      wr16(0x436C + y, 0);
      wr16(0x43AC + y, 0);
      wr16(0x43EC + y, 0);
      wr16(0x442C + y, 0);
      wr16(0x41EC + y, rd16(0x1F12));
      wr16(0x422C + y, rd16(0x1F12));
      wr16(0x44EC + y, rd16(0x1F14));
      wr16(0x452C + y, rd16(0x1F14));
    event: {
        const uint16_t obj = (uint16_t)(rd16(DP + 0x16) << 2);
        const uint16_t kind = rd8(0x8CB4 + (uint32_t)obj);
        // JSR ($826E,x): $82:826E = $82:819E + 2 * $68, so track_event_run's table at kind + $68
        // (map-fw-15: mode 1's own table has kinds 0-$68; past it the original jumps through bytes
        // that are not a table: a trap)
        if(kind > 0x68) tg3000_unported("$82:E85D: mode 1's road rows (view 2): a track event kind past its table ($68)");
        if(kind != 0) track_event_run((uint16_t)(kind + 0x68), obj);
      }
      wr16(DP + 0x16, (uint16_t)(rd16(DP + 0x16) + 1));
      if(rd16(DP + 0x16) == rd16(0x019A)) {
        wr16(DP + 0x16, 0);
        wr16(DP + 0xA6, 0);
      }
      wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) - 1));
    } while(rd16(DP + 0x14) != 0);
    // the road objects whose place came up, and the lap's wrap
    for(;;) {
      uint32_t ox = rd16(DP + 0xA4);
      if(rd16(0x02D9) >= rd16(0x5B91 + ox)) {
        uint16_t slot = rd16(0x0100);
        do {
          const uint16_t v = rd16(0x5B94 + ox);
          if(v == 0) {
            // two-race-35: a lane-only entry ($82:E8FA's JMP to $E963, data in the listing:
            // road_rows_build's $E407 on $46C8)
            wr16(0x46C8, (uint16_t)(rd8(0x5B93 + ox) << 1));
          } else if(v & 0xFF00) {
            slot = road_object_spawn_view2(ox, slot, (uint16_t)(v << 1), 0x86AC36, 0x22, 0x4A38);
          } else {
            slot = road_object_spawn_view2(ox, slot, (uint16_t)(v << 1), 0x86AE36, 0x1E, 0x46C8);
          }
          ox += 5;
          wr16(DP + 0xA4, (uint16_t)ox);
        } while(rd16(0x02D9) >= rd16(0x5B91 + ox));
        wr16(0x0100, slot);
      }
      if(rd16(0x02D9) < rd16(0x019A)) break;
      wr16(0x02D9, (uint16_t)(rd16(0x02D9) - rd16(0x019A)));
      wr16(0x02F1, rd16(0x02D9));
      wr16(DP + 0xA4, 0);
      wr16(0x1E62, 0);
      wr16(0x1E64, 0);
      wr16(0x46C8, 0x0140);
    }
    wr16(0x02F1, rd16(0x02D9));
    // the road's kind at player 2 ($0313): the segment it is in (no $0A check, unlike the race)
    wr16(0x0313, 0);
    for(uint32_t s = rd16(DP + 0x9C);; s = (uint16_t)(s + 0x0014)) {
      const uint16_t ahead = (uint16_t)(rd16(0x02D9) + 2);
      const uint16_t start = bus_rd16(0x840000 + s);
      if(ahead < start) break;
      // the player in a segment (two-race-14: as the rows in one, $82:E9C0)
      const uint16_t into = (uint16_t)(ahead - start);
      if(into >= 0x0041) continue;
      wr16(0x0313, bus_rd16(0x840002 + s));
      break;
    }
    wr16(0x0144, (uint16_t)(rd16(0x0313) & 0x00FF));
  }
  // $E9DD: the road's tilt $02EA from the heights a row ahead and three behind
  uint16_t a = (uint16_t)(rd16(0x02D9) + 1);
  if(a >= rd16(0x019A)) a = (uint16_t)(a - rd16(0x019A));
  wr16(DP + 0x14, road_height_at(a));
  a = rd16(0x02D9);
  if(a < 3) a = (uint16_t)(a - 3 + rd16(0x019A));
  else a = (uint16_t)(a - 3);
  wr16(DP + 0x16, road_height_at(a));
  const uint16_t d16 = rd16(DP + 0x16);
  const uint32_t p = (uint32_t)dsp4_multiply((int16_t)(uint16_t)(rd16(DP + 0x14) - d16), (int16_t)(uint16_t)((rd16(0x02D8) + 0x0100) & 0x03FF));
  const uint16_t top = (d16 & 0x8000) ? 3 : 0;
  const uint16_t r = (uint16_t)((uint16_t)(d16 << 2) | top);
  uint16_t s = (uint16_t)(((r >> 8) | (r << 8)) & 0x03FF);
  if(s & 0x0080) s |= 0xFF00;
  wr16(0x02EA, (uint16_t)-(uint16_t)((uint16_t)(s + (uint16_t)(p >> 16)) + 9));
}

// N of a 16-bit CMP
bool cmp_n(uint16_t a, uint16_t b) { return ((uint16_t)(a - b) & 0x8000) != 0; }

// map-fw-10: mode 1's two views' window streams ($81:DBAC, $81:E0F8), drafted by a delegated agent
// from the listing and road_rows_stream; checked by the differential test
// ---- mode 1's two windows streams: $81:DBAC (top view, player 1) and $81:E0F8 (bottom view,
// player 2), road_rows_stream's ($81:8564) code on a half screen's buffers, tables and words.
// Draft for src/misc.c, after road_rows_stream (uses its statics cmp_n and road_product_hi).
typedef struct {
  uint16_t flag;                     // $00B4 / $00B6: which of the two buffers
  uint16_t buf_set, buf_clear;       // $2E2C / $2FDC (flag set), $318C / $333C (flag clear)
  uint16_t buf_save;                 // $1E4E / $1E50
  uint16_t seg, line;                // $0226 / $02D9 (the segment), $0225 / $02D8 (the row byte)
  uint16_t tab_r, tab_l, tab_bit;    // $3C6C / $41EC, $3F6C / $44EC, $3D6E / $42EE
  uint16_t p1, p2;                   // $0242 / $02F5, $1EF2 / $1EFC
  uint16_t w37, w39;                 // header words 37 and 39: $0202 / $02B5, $1EF6 / $1F00
  uint16_t w32;                      // header word 32: $2FC8 / $3178
  uint16_t row_h, row_x1, row_l1, row_x2, row_l2;  // $38EC, $35EC, $37EC, $366C, $386C (view 2: +$40)
  uint16_t rows_end, scan_end;       // $0190 / $0192, $0194 / $0196
  uint32_t far_dp, hdma_dp;          // D+$C8 / D+$CA, D+$B6..$BB / D+$C2..$C7
  uint16_t hdma_src;                 // $7E:4E55 / $7E:4E5B (three bytes, every other one)
  bool tail_ff;                      // view 2: the clear's last $20 bytes all $00FF ($81:E1A6)
  bool step_ea;                      // view 1: $00EA advanced at the end ($81:E08F); view 2 not
  const char *t_unequal, *t_neg1, *t_neg2, *t_fill, *t_lines, *t_far, *t_split;
} Mode1Window;

static const Mode1Window mode1_windows[2] = {
  {0x00B4, 0x2E2C, 0x318C, 0x1E4E, 0x0226, 0x0225, 0x3C6C, 0x3F6C, 0x3D6E, 0x0242, 0x1EF2, 0x0202, 0x1EF6,
   0x2FC8, 0x38EC, 0x35EC, 0x37EC, 0x366C, 0x386C, 0x0190, 0x0194, 0xC8, 0xB6, 0x4E55, false, true,
   "$81:DD22: mode 1's top window with $0242 and $1EF2 unequal (never run; unmeasured)",
   "$81:DD27: mode 1's top window with $0242 negative (never run; not disassembled)",
   "$81:DD4B: mode 1's top window with $1EF2 negative (never run; not disassembled)",
   "$81:DE18: mode 1's top window's fill above the camera (never run; not disassembled)",
   "$81:DE48: mode 1's top window with the two roads' lines unequal (never run; unmeasured)",
   "$81:DF79: mode 1's top window's far windows (never run; not disassembled)",
   "$81:DFCE: mode 1's top window's split fill (never run; not disassembled)"},
  {0x00B6, 0x2FDC, 0x333C, 0x1E50, 0x02D9, 0x02D8, 0x41EC, 0x44EC, 0x42EE, 0x02F5, 0x1EFC, 0x02B5, 0x1F00,
   0x3178, 0x392C, 0x362C, 0x382C, 0x36AC, 0x38AC, 0x0192, 0x0196, 0xCA, 0xC2, 0x4E5B, true, false,
   "$81:E26B: mode 1's bottom window with $02F5 and $1EFC unequal (never run; unmeasured)",
   "$81:E270: mode 1's bottom window with $02F5 negative (never run; not disassembled)",
   "$81:E294: mode 1's bottom window with $1EFC negative (never run; not disassembled)",
   "$81:E361: mode 1's bottom window's fill above the camera (never run; not disassembled)",
   "$81:E391: mode 1's bottom window with the two roads' lines unequal (never run; unmeasured)",
   "$81:E4C4: mode 1's bottom window's far windows (never run; not disassembled)",
   "$81:E519: mode 1's bottom window's split fill (never run; not disassembled)"},
};

// TG3000_ROUTINE($81:E0A3) and TG3000_ROUTINE($81:E5DC), byte-for-byte copies of
// dsp4_answers_store ($81:89F5), folded in as in the race: a row of the window command $08,
// its 9 words sent, each road's (address, word) answers stored in bank $7E
static void mode1_window_row(const Mode1Window* c, Dsp4Window* w, uint32_t row, uint32_t at) {
  const uint16_t words[9] = {rd16(c->row_h + row),  rd16(c->row_x1 + row), rd16(c->row_l1 + row),
                             rd16(c->row_x2 + row), rd16(c->row_l2 + row), rd16(c->tab_r + at),
                             rd16(c->tab_l + at),   rd16(c->tab_r + at),   rd16(c->tab_l + at)};
  if(words[2] != words[4]) tg3000_unported(c->t_lines);
  static uint16_t run0[512][2], run1[512][2];
  uint16_t (*runs[2])[2] = {run0, run1};
  unsigned n[2];
  dsp4_window_row(w, words, runs, n, 512);
  for(int k = 0; k < 2; k++)
    for(unsigned i = 0; i < n[k] && i < 512; i++) wr16(runs[k][i][0], runs[k][i][1]);
}

static bool mode1_window(const Mode1Window* c) {
  const uint16_t buffer = rd16(c->flag) ? c->buf_set : c->buf_clear;
  wr16(DP + 0x16, buffer);
  wr16(c->buf_save, buffer);
  wr16(DP + 0x1A, (uint16_t)((rd16(c->seg) << 1) & 0x003E));
  // the buffer's $1A0 bytes ($DBCD: 6 passes of $40, then $20 more): $00FF, $FF00 pairs; view
  // 2's last $20 bytes all $00FF (no LDA #$FF00 before $81:E1A6's stores)
  for(uint32_t x = buffer, n = 0; n < 0x0D; n++, x += 0x20)
    for(uint32_t k = 0; k < 0x20; k += 4) {
      wr16(x + k, 0x00FF);
      wr16(x + k + 2, (c->tail_ff && n == 0x0C) ? 0x00FF : 0xFF00);
    }
  uint32_t x = rd16(DP + 0x1A);
  const uint16_t row = (uint16_t)(((rd16(c->line) >> 1) & 0x007F) << 8);
  wr16(DP + 0x1E, row);
  wr16(DP + 0x1C, (uint16_t)(road_product_hi((uint16_t)((rd16(c->tab_r + 2 + x) - rd16(c->tab_r + x)) << 1), row) +
                             rd16(c->tab_r + x)));
  wr16(DP + 0x1E, (uint16_t)(road_product_hi((uint16_t)((rd16(c->tab_l + 2 + x) - rd16(c->tab_l + x)) << 1),
                                             rd16(DP + 0x1E)) + rd16(c->tab_l + x)));
  // the windows, DSP-4 command $08, native: its 45 header words
  static const uint16_t fixed[] = {0x00FF, 0x00FF, 0x00FF, 0x00FF, 0, 0, 0, 0, 0x00A6, 0x00A6, 0x00A6, 0x00A6,
                                   0x00A5, 0x00A5, 0x00A7, 0x00A7, 0x0081, 0x007F, 0x0081, 0x007F};
  uint16_t head[45];
  for(unsigned i = 0; i < sizeof fixed / sizeof fixed[0]; i++) head[i] = fixed[i];
  const uint16_t base = rd16(DP + 0x16), p1 = rd16(c->p1), p2 = rd16(c->p2);
  if(p1 != p2) tg3000_unported(c->t_unequal);
  if(p1 & 0x8000) tg3000_unported(c->t_neg1);  // ($DD27..$DD37: incbin)
  const uint16_t a = (uint16_t)(base + 0x019C);
  head[20] = head[21] = a;
  wr16(DP + 0x18, a);
  if(p2 & 0x8000) tg3000_unported(c->t_neg2);  // ($DD4B..$DD5D: incbin)
  head[22] = head[23] = (uint16_t)(base + 0x019E);
  head[24] = head[25] = 0x0033;  // (p1 negative: $DD6F, under the trap above)
  head[26] = head[27] = 0x0033;  // (p2 negative: $DD83, under the trap above)
  const uint16_t mid[] = {0xFFCB, 0xFFCB, 0xFFCB, 0xFFCB, c->w32, 0x0034, 0xFFCC, 0x0035, 0x7FFF};
  for(unsigned i = 0; i < sizeof mid / sizeof mid[0]; i++) head[28 + i] = mid[i];
  head[37] = rd16(c->w37);
  head[38] = (uint16_t)(p1 + 0x0033);
  head[39] = rd16(c->w39);
  head[40] = (uint16_t)(p2 + 0x0033);
  x = rd16(DP + 0x1A);
  if(rd16(c->tab_bit + x) & 1) {
    wr16(DP + 0x1C, rd16(c->tab_r + x));
    wr16(DP + 0x1E, rd16(c->tab_l + x));
  }
  for(int i = 0; i < 2; i++) {
    head[41 + 2 * i] = rd16(DP + 0x1C);
    head[42 + 2 * i] = rd16(DP + 0x1E);
  }
  Dsp4Window win;
  (void)dsp4_window_begin(&win, head);  // the first answer: only the fill's word
  const uint16_t fill = (uint16_t)(0 - p1);
  if(!(fill & 0x8000) && fill != 0) tg3000_unported(c->t_fill);  // (unreachable: p1 negative trapped)
  wr16(DP + 0x14, 2);
  do {
    x = rd16(DP + 0x1A);
    mode1_window_row(c, &win, rd16(DP + 0x14), (rd16(c->tab_bit + x) & 1) ? x : x + 2);
    if(rd16(c->tab_bit + (uint32_t)rd16(DP + 0x1A)) & 1)  // sent again: the answers may land anywhere
      mode1_window_row(c, &win, rd16(DP + 0x14), rd16(DP + 0x1A) + 2);
    wr16(DP + 0x1A, (uint16_t)(rd16(DP + 0x1A) + 2));
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 2));  // (view 2's extra LDX $14 at $E451: no effect)
  } while(rd16(DP + 0x14) != rd16(c->rows_end));
  if(dsp4_window_end(&win) != 0) tg3000_unported(c->t_far);  // $DF1D / $E468: db $D0,$5A, a BNE
  wr16(DP + c->far_dp, 0);  // STZ, 16-bit
  static const uint8_t hdma_near[] = {0xC2, 0xB0, 0xA1};
  for(int i = 0; i < 3; i++) wr8(DP + c->hdma_dp + (uint32_t)i, hdma_near[i]);
  for(int i = 0; i < 3; i++) wr8(DP + c->hdma_dp + 3 + (uint32_t)i, rd8(c->hdma_src + 2 * (uint32_t)i));
  wr16(DP + 0x14, 0x3FFF);
  wr16(DP + 0x16, 0x3FFF);
  for(uint32_t r = 2;; ) {
    uint16_t v = rd16(c->row_l2 + r);
    if(v == rd16(DP + 0x14) || cmp_n(v, rd16(DP + 0x14))) {
      wr16(DP + 0x14, v);
      wr16(DP + 0x18, (uint16_t)r);
    }
    v = rd16(c->row_l1 + r);
    if(v == rd16(DP + 0x16) || cmp_n(v, rd16(DP + 0x16))) {
      wr16(DP + 0x16, v);
      wr16(DP + 0x1A, (uint16_t)r);
    }
    r = (uint16_t)(r + 2);
    if(r == rd16(c->scan_end)) break;
  }
  if(cmp_n(rd16(DP + 0x16), rd16(DP + 0x14))) tg3000_unported(c->t_split);  // $DFC8 / $E513
  if(c->step_ea) {  // $81:E08F (view 2's JMP $E5DA goes straight to PLB / RTL)
    uint16_t e = (uint16_t)(rd16(0x00EA) + 0x0011);
    if(e == tg3000_rom16(0x83A422)) e = tg3000_rom16(0x83A411);
    wr16(0x00EA, e);
  }
  return false;  // road_rows_stream's split, always false here: the split path is a trap
}

// TG3000_ROUTINE($81:DBAC) mode1_window_view1
bool mode1_window_view1(void) { return mode1_window(&mode1_windows[0]); }
// TG3000_ROUTINE($81:E0F8) mode1_window_view2
bool mode1_window_view2(void) { return mode1_window(&mode1_windows[1]); }

// map-fw-11: mode 1's two views' road projections ($83:D1C1, $83:CD70), drafted by a delegated agent
// from the listing and road_rows_project; checked by the differential test
// Mode 1's road projections ($83:D1C1 for the top view, player 1; $83:CD70 for the bottom view,
// player 2): road_rows_project's code ($85:B3D7) with each view's record, tables and constants
// (the table below). Both start PEA $8330 / PLB and end PLB / RTL, as the race's. The road is
// DSP-4 command $01, answered natively as in road_rows_project (dsp4-01t). Every branch whose
// target the listing leaves as incbin (never run, not disassembled) traps here.
typedef struct {
  uint16_t sel;               // the buffer selector: $00B4 / $00B6
  uint16_t x_small, x_big;    // D+$18's start (the objects' bytes, filled top down)
  uint16_t z_small, z_big;    // D+$1A (the lines' base, header word 9)
  uint16_t rec;               // the player's record: $0200 / $02B3 (+$08 +$0A +$0B +$0D +$25 +$26 +$42)
  uint16_t tab;               // the track tables: $3AEC / $406C (+$02 +$82 +$100 +$1FE +$27E)
  uint16_t sky;               // the first product's word: $0174 / $0178
  uint16_t bands;             // the band bytes: $4CFD / $4D95 (and +1)
  uint16_t k_band;            // the band start and header word 5: $006C / $00DC
  uint16_t dp_cmd;            // the road command's word: D+$E4 / D+$E6
  uint16_t rows;              // the row answers: $34EC / $352C (+$100 per column, +$400, +$500)
  uint16_t pairs;             // the lines' pairs in low WRAM: $0796 / $0AF6 (and +2)
  uint16_t dp_rows;           // D+$24's copy: D+$90 / D+$92
  uint16_t at22, at18, at1a;  // the tail: $0164/$015C/$1E3E / $0166/$015E/$1E42
  const char* trap_cmd;       // LDA #$000F (the colour command)
  const char* trap_in;        // the record's +$42 negative (incbin)
  const char* trap_edge;      // a road edge (DSP-4 $8001)
} Mode1Project;

static const Mode1Project mode1_proj_view1 = {
    0x00B4, 0x272B, 0x282B, 0x019C, 0x033C, 0x0200, 0x3AEC, 0x0174, 0x4CFD, 0x006C, 0xE4, 0x34EC, 0x0796, 0x90,
    0x0164, 0x015C, 0x1E3E,
    "$83:D31D: mode 1's road command $0F (the colour)",
    "$83:D335: mode 1's road with $0242 negative (never run; not disassembled)",
    "$83:D547: a road edge in mode 1's top view (DSP-4 $8001; never run, not disassembled)",
};

static const Mode1Project mode1_proj_view2 = {
    0x00B6, 0x2B2B, 0x2C2B, 0x019C, 0x033C, 0x02B3, 0x406C, 0x0178, 0x4D95, 0x00DC, 0xE6, 0x352C, 0x0AF6, 0x92,
    0x0166, 0x015E, 0x1E42,
    "$83:CECC: mode 1's road command $0F (the colour)",
    "$83:CEE4: mode 1's road with $02F5 negative (never run; not disassembled)",
    "$83:D0F6: a road edge in mode 1's bottom view (DSP-4 $8001; decoded, so run by some trace: not ported, src/dsp4.c's road has no edge)",
};

static void mode1_road_project(const Mode1Project* v) {
  const bool small = rd16(v->sel) != 0;
  const uint16_t band = small ? 0x0023 : 0x0045;
  wr16(DP + 0x18, small ? v->x_small : v->x_big);
  wr16(DP + 0x1A, small ? v->z_small : v->z_big);
  wr16(DP + 0x1C, small ? 0x0004 : 0x01A4);
  wr16(DP + 0x14, (uint16_t)(0x0080 - ((rd16(v->rec + 0x25) >> 1) & 0x007E)));
  wr16(DP + 0x16, (uint16_t)((rd16(v->rec + 0x26) << 1) & 0x003E));
  const uint32_t x = rd16(DP + 0x16);
  const uint16_t at = rd16(DP + 0x14);
  const uint16_t ahead = xba16((uint16_t)((uint16_t)(0x0080 - at) >> 1)), behind = xba16((uint16_t)(at >> 1));
  uint16_t lo, hi;
  road_product32(rd16(v->tab + x), 0xFC00, &lo, &hi);
  wr16(v->sky, (uint16_t)(hi + (lo >= 0x8000 ? 1 : 0)));
  road_product32(rd16(v->tab + 0x82 + x), ahead, &lo, &hi);
  wr16(DP + 0x1E, (uint16_t)(rd16(v->rec + 0x08) - (uint16_t)(hi << 2 | lo >> 14)));
  road_product32(rd16(v->rec + 0x08), behind, &lo, &hi);
  wr16(DP + 0x20, (uint16_t)(hi << 2 | lo >> 14));
  road_product32(rd16(v->tab + 2 + x), ahead, &lo, &hi);
  {
    const uint16_t d = (uint16_t)-(uint16_t)(hi << 2 | lo >> 14);
    const uint32_t c1 = (hi >> 14) & 1;  // the second ROL's carry, into the ADC
    const uint32_t s = (uint32_t)rd16(v->rec + 0x0B) + d + c1;
    wr16(DP + 0x26, (uint16_t)s);
    wr16(DP + 0x28, (uint16_t)(sext8(rd8(v->rec + 0x0D)) + ((d & 0x8000) ? 0xFFFF : 0) + (s >> 16)));
  }
  road_product32(rd16(DP + 0x26), behind, &lo, &hi);
  wr16(DP + 0x2A, hi);
  wr16(DP + 0x2C, (hi & 0x8000) ? 0xFFFF : 0);
  {
    const uint16_t top = (uint16_t)(rd16(DP + 0x28) + ((rd16(DP + 0x26) & 0x8000) ? 1 : 0));
    road_product32(top, behind, &lo, &hi);
    const uint32_t s = (uint32_t)lo + rd16(DP + 0x2A);
    const uint16_t h = (uint16_t)(hi + rd16(DP + 0x2C) + (s >> 16));
    wr16(DP + 0x2A, (uint16_t)(s << 2));
    wr16(DP + 0x2C, (uint16_t)(h << 2 | (uint16_t)s >> 14));
  }
  wr16(v->bands + (uint32_t)band, 0);
  // the road, DSP-4 command $01, native (dsp4-01t); with the view's word not negative $0F, the colour
  // road (two-race-13: 1 PLAYER SPLIT after Infra-Red), road_colour_object_at on the view's words
  const bool colour = !(rd16(DP + v->dp_cmd) & 0x8000);
  const uint32_t weights = v->dp_cmd == 0xE4 ? 0x6C33 : 0x7C73;
  const uint16_t p = rd16(v->rec + 0x42);
  if(p & 0x8000) tg3000_unported(v->trap_in);  // (the listing's four other tests of it: the same)
  uint16_t head[15];
  head[0] = 0;
  head[1] = (uint16_t)(p + 0x0033);
  wr16(v->bands + (uint32_t)band, v->k_band);
  head[2] = 0x0033;
  head[3] = 0xFFCB;
  head[4] = 0x00BF;
  head[5] = v->k_band;
  head[6] = rd16(v->rec);
  uint16_t w = rd16(v->rec + 2);
  if(w != 0) {
    w = (uint16_t)(w - 1);
    if(w & 0x8000) w = (uint16_t)(w + 2);
  }
  head[7] = w;
  head[8] = 0x0180;
  head[9] = rd16(DP + 0x1A);
  head[10] = 0x00C0;
  wr16(DP + 0x22, (uint16_t)(band - 1));
  head[11] = (uint16_t)(rd16(DP + 0x1D) & 0xFF00);
  head[12] = sext8(rd8(DP + 0x1F));
  head[13] = (uint16_t)((rd16(DP + 0x25) & 0xFF00) | rd8(v->rec + 0x0A));
  head[14] = rd16(DP + 0x27);
  Dsp4Road road;
  dsp4_road_start(&road, head);
  wr16(DP + 0x24, 2);
  bool first = true;
  do {
    const uint32_t row = rd16(DP + 0x14);
    wr16(DP + 0x30, bus_rd16(tg3000_rom(0x83ACEC) + row));
    uint16_t firstWords[3];
    if(first) {
      firstWords[0] = rd16(DP + 0x20);
      firstWords[1] = (uint16_t)(rd16(DP + 0x29) & 0xFF00);
      firstWords[2] = rd16(DP + 0x2B);
    }
    uint32_t k = rd16(DP + 0x16);
    const uint16_t track[3] = {rd16(v->tab + 0x82 + k), rd16(v->tab + 2 + k), rd16(v->tab + 0x100 + k)};
    wr16(DP + 0x16, (uint16_t)(k + 2));
    uint16_t answer[4];
    static uint16_t lines[512][3];
    const uint16_t count = (uint16_t)dsp4_road_row(&road, rd16(DP + 0x30), first ? firstWords : NULL, track, answer, lines, 512);
    first = false;
    k = rd16(DP + 0x24);
    for(uint32_t col = 0; col < 4; col++) wr16(v->rows + 0x100 * col + k, answer[col]);
    wr16(v->rows + 0x400 + k, rd16(DP + 0x30));
    wr16(v->rows + 0x500 + k, rd16(DP + 0x14));
    wr16(DP + 0x24, (uint16_t)(k + 2));
    if(count != 0) {
      const uint32_t b = rd16(DP + 0x22);
      wr8(v->bands + b, (uint8_t)(rd8(v->bands + 1 + b) - (uint8_t)count));
      const uint32_t s = rd16(v->tab + 0x1FE + (uint32_t)rd16(DP + 0x16));  // the object's bytes in bank $90
      if(colour) road_colour_object_at(0x900000 + (uint16_t)(s - 7), v->dp_cmd, weights);
      else {
        const uint16_t y = rd16(DP + 0x18);  // copied (MVP, top down)
        for(uint16_t i = 0; i < 8; i++) wr8((uint16_t)(y - i), bus_rd8(0x900000 + (uint16_t)(s - i)));
        wr16(DP + 0x18, (uint16_t)(y - 8));
      }
      for(uint16_t n = 0; n < count && n < 512; n++) {
        const uint32_t i = lines[n][0];
        wr16(v->pairs + 2 + i, lines[n][1]);  // in low WRAM (DB $30)
        wr16(v->pairs + i, lines[n][2]);
      }
      wr16(DP + 0x22, (uint16_t)(rd16(DP + 0x22) - 1));
    }
    k = rd16(DP + 0x16);
    road_edge_send(&road, v->tab, v->rows, k);  // (two-race-15: mode 1's edges, as the race's)
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 0x0080));
  } while(rd16(DP + 0x14) < 0x0E00);
  // (the original ends the $01 stream with $8000 here; src/dsp4.c's road has no stream to end)
  wr16(DP + v->dp_rows, rd16(DP + 0x24));
  wr16(v->bands + (uint32_t)band, 0);  // Y = 0: the record's +$42 negative trapped above
  wr16(v->at22, rd16(DP + 0x22));
  wr16(v->at18, (uint16_t)(rd16(DP + 0x18) + 1));
  wr16(v->at1a, rd16(DP + 0x1A));
}

// TG3000_ROUTINE($83:D1C1) mode1_road_project_view1
void mode1_road_project_view1(void) { mode1_road_project(&mode1_proj_view1); }

// TG3000_ROUTINE($83:CD70) mode1_road_project_view2
void mode1_road_project_view2(void) { mode1_road_project(&mode1_proj_view2); }

// map-fw-12: mode 1's two views' second roads ($83:DA0A, $83:D612), drafted by a delegated agent
// from the listing and road_rows_project2; checked by the differential test
// map-fw-12 (tag a placeholder): mode 1's two views' second road projections ($83:DA0A, $83:D612),
// drafted by a delegated agent from the listing and road_rows_project2; to be checked by the
// differential test
// Mode 1's second road projections ($83:DA0A for the top view, player 1; $83:D612 for the bottom
// view, player 2): road_rows_project2's code ($85:B828) with each view's record, tables and
// constants (the table below). Both start PEA $8330 / PLB and end PLB / RTL, as the race's. The
// road is DSP-4 command $07, answered natively as in road_rows_project2 (dsp4-07b). Every branch
// whose target the listing leaves as incbin (never run, not disassembled) traps here.
typedef struct {
  uint16_t sel;               // the buffer selector: $00B4 / $00B6
  uint16_t x_small, x_big;    // D+$18's start (the objects' bytes, filled top down)
  uint16_t z_small, z_big;    // D+$1A (the lines' base, header word 9)
  uint16_t rec;               // the player's record: $0200 / $02B3 (+$24 +$25 +$26 +$42)
  uint16_t q;                 // the second road's place: $1EF2 / $1EFC (and +2, +4: header words 6, 7)
  uint16_t e;                 // D+$1E's base: $1EDA / $1EDC
  uint16_t sky;               // the first product's word: $017C / $0180
  uint16_t tab;               // the track tables: $3AEC / $406C (+$02 +$82 +$100 +$300 +$302 +$380 +$382 +$500)
  uint16_t rows;              // the row words: $34EC / $352C (+$80 .. +$580)
  uint16_t bands;             // the band bytes: $4D49 / $4DE1 (and +1)
  uint16_t k_band;            // the band start and header word 5: $006C / $00DC
  uint16_t dp_cmd;            // the road command's word: D+$E4 / D+$E6
  uint16_t pairs;             // the lines' pairs in low WRAM: $0E56 / $11B6 (and +2)
  uint16_t dp_rows;           // D+$24's copy: D+$94 / D+$96
  uint16_t at22, at18, at1a;  // the tail: $0168/$0160/$1E40 / $016A/$0162/$1E44
  const char* trap_cmd;       // LDA #$0010 (the colour command)
  const char* trap_in;        // the second road's place negative (incbin)
} Mode1Project2;

static const Mode1Project2 mode1_proj2_view1 = {
    0x00B4, 0x292B, 0x2A2B, 0x019C, 0x033C, 0x0200, 0x1EF2, 0x1EDA, 0x017C, 0x3AEC, 0x34EC, 0x4D49, 0x006C,
    0xE4, 0x0E56, 0x94, 0x0168, 0x0160, 0x1E40,
    "$83:DB39: mode 1's road command $10 (the colour)",
    "$83:DB51: mode 1's second road with $1EF2 negative (never run; not disassembled)",
};

static const Mode1Project2 mode1_proj2_view2 = {
    0x00B6, 0x2D2B, 0x2E2B, 0x019C, 0x033C, 0x02B3, 0x1EFC, 0x1EDC, 0x0180, 0x406C, 0x352C, 0x4DE1, 0x00DC,
    0xE6, 0x11B6, 0x96, 0x016A, 0x0162, 0x1E44,
    "$83:D741: mode 1's road command $10 (the colour)",
    "$83:D759: mode 1's second road with $1EFC negative (never run; not disassembled)",
};

static void mode1_road_project2(const Mode1Project2* v) {
  const bool small = rd16(v->sel) != 0;
  const uint16_t band = small ? 0x0023 : 0x0045;
  wr16(DP + 0x18, small ? v->x_small : v->x_big);
  wr16(DP + 0x1A, small ? v->z_small : v->z_big);
  wr16(DP + 0x1C, small ? 0x0004 : 0x01A4);
  wr16(DP + 0x14, (uint16_t)(0x0080 - ((rd16(v->rec + 0x25) >> 1) & 0x007E)));
  wr16(DP + 0x16, (uint16_t)((rd16(v->rec + 0x26) << 1) & 0x003E));
  const uint32_t x = rd16(DP + 0x16);
  const uint16_t at = rd16(DP + 0x14);
  const uint16_t ahead = xba16((uint16_t)((uint16_t)(0x0080 - at) >> 1)), behind = xba16((uint16_t)(at >> 1));
  wr16(v->rows + 0x280, rd16(v->tab + 0x380 + x));
  wr16(v->rows + 0x080, rd16(v->tab + 0x300 + x));
  uint16_t lo, hi;
  road_product32((uint16_t)((rd16(v->tab + 0x382 + x) - rd16(v->tab + 0x380 + x)) << 1),
                 (uint16_t)((rd16(v->rec + 0x24) >> 1) & 0xFF00), &lo, &hi);
  wr16(v->q, (uint16_t)(rd16(v->rec + 0x42) + hi + rd16(v->tab + 0x380 + x)));
  road_product32(rd16(v->tab + x), 0xFC00, &lo, &hi);
  wr16(v->sky, (uint16_t)(hi + (lo >= 0x8000 ? 1 : 0)));
  road_product32(rd16(v->tab + 0x82 + x), ahead, &lo, &hi);
  wr16(DP + 0x1E, (uint16_t)(rd16(v->e) - (uint16_t)(hi << 2 | lo >> 14)));
  road_product32(rd16(v->tab + 2 + x), ahead, &lo, &hi);
  wr16(DP + 0x26, (uint16_t)-(uint16_t)(hi << 2 | lo >> 14));
  road_product32(rd16(DP + 0x26), behind, &lo, &hi);
  wr16(DP + 0x2A, (uint16_t)(hi << 2 | lo >> 14));
  wr16(v->bands + (uint32_t)band, 0);
  // the second road, DSP-4 command $07, native (dsp4-07b; $10, the colour, never ran)
  const bool colour = !(rd16(DP + v->dp_cmd) & 0x8000);  // $10: the colour road (two-race-13)
  const uint32_t weights = v->dp_cmd == 0xE4 ? 0x6C33 : 0x7C73;
  const uint16_t q = rd16(v->q);
  if(q & 0x8000) tg3000_unported(v->trap_in);  // (the listing's four other tests of it: the same)
  uint16_t head[11];
  head[0] = 0;
  head[1] = (uint16_t)(q + 0x0033);
  wr16(v->bands + (uint32_t)band, v->k_band);
  head[2] = 0x0033;
  head[3] = 0xFFCB;
  head[4] = 0x00BF;
  head[5] = v->k_band;
  head[6] = rd16(v->q + 2);
  head[7] = rd16(v->q + 4);
  head[8] = 0x0180;
  head[9] = rd16(DP + 0x1A);
  head[10] = 0x00C0;
  wr16(DP + 0x22, (uint16_t)(band - 1));
  wr16(DP + 0x24, 2);
  Dsp4Road road;
  dsp4_road2_start(&road, head);
  do {
    wr16(DP + 0x30, bus_rd16(tg3000_rom(0x83ACEC) + (uint32_t)rd16(DP + 0x14)));
    uint32_t r = rd16(DP + 0x24), k = rd16(DP + 0x16);
    const uint16_t words[6] = {rd16(DP + 0x30),          rd16(v->rows + 0x300 + r), rd16(v->tab + 0x382 + k),
                               rd16(v->rows + 0x100 + r), rd16(v->tab + 0x302 + k), rd16(v->tab + 0x100 + k)};
    k += 2;
    wr16(DP + 0x16, (uint16_t)k);
    wr16(v->rows + 0x280 + r, (uint16_t)(rd16(v->tab + 0x380 + k) + rd16(v->rows + 0x200 + r)));
    wr16(v->rows + 0x080 + r, (uint16_t)(rd16(v->tab + 0x300 + k) + rd16(v->rows + r)));
    uint16_t answer[2];
    static uint16_t lines[512][3];
    const uint16_t count = (uint16_t)dsp4_road2_row(&road, words, answer, lines, 512);
    wr16(v->rows + 0x180 + r, answer[0]);
    wr16(v->rows + 0x380 + r, answer[1]);
    wr16(v->rows + 0x480 + r, rd16(DP + 0x30));
    wr16(v->rows + 0x580 + r, rd16(DP + 0x14));
    wr16(DP + 0x24, (uint16_t)(r + 2));
    if(count != 0) {
      const uint32_t b = rd16(DP + 0x22);
      wr8(v->bands + b, (uint8_t)(rd8(v->bands + 1 + b) - (uint8_t)count));
      const uint16_t s = rd16(v->tab + 0x500 + (uint32_t)rd16(DP + 0x16));  // the object's bytes
      if(colour) {  // from bank $90 or $7E by the sign of the object's first byte's address (s - 7)
        const uint16_t at = (uint16_t)(s - 7);
        road_colour_object_at(((at & 0x8000) ? 0x900000 : 0x7E0000) + at, v->dp_cmd, weights);
      } else {
        const bool rom = (s & 0x8000) != 0;  // copied (MVP, top down), from bank $90 or $7E by its sign
        const uint16_t y = rd16(DP + 0x18);
        for(uint16_t i = 0; i < 8; i++) wr8((uint16_t)(y - i), road_object_byte(rom, (uint16_t)(s - i)));
        wr16(DP + 0x18, (uint16_t)(y - 8));
      }
      for(uint16_t n = 0; n < count && n < 512; n++) {
        const uint32_t i = lines[n][0];
        wr16(v->pairs + 2 + i, lines[n][1]);  // in low WRAM (DB $30)
        wr16(v->pairs + i, lines[n][2]);
      }
      wr16(DP + 0x22, (uint16_t)(rd16(DP + 0x22) - 1));
    }
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 0x0080));
  } while(rd16(DP + 0x14) < 0x0E00);
  // (the original ends the $07 stream with $8000 here; src/dsp4.c's road has no stream to end)
  wr16(DP + v->dp_rows, rd16(DP + 0x24));
  wr16(v->bands + (uint32_t)band, 0);  // Y = 0: the place negative trapped above
  wr16(v->at22, rd16(DP + 0x22));
  wr16(v->at18, (uint16_t)(rd16(DP + 0x18) + 1));
  wr16(v->at1a, rd16(DP + 0x1A));
}

// map-fw-13: mode 1's HDMA lists after its four roads ($83:DE02). The four tails are the VS race's
// vs_proj_tail from the values the roads left in memory (their D+$22 at $0164-$016A, their D+$1A at
// $1E3E-$1E44): one kind of tail per view, two on each list ($00D0, $00D2).
typedef struct {
  uint16_t list, start, in, at22, bands1, sub, d1a, pairs, r37, edge1, e0add, edge2, end, fin, k;
  const char* trap;
} Mode1Tail;  // (edge1, edge2: the USA's tables in bank $83)

static const Mode1Tail mode1_tails[4] = {
  {0x00D0, 0x0000, 0x02F5, 0x0166, 0x4D96, 0x74, 0x1E42, 0x0AF6, 0x02EA, 0xAB28, 0x1546, 0xA79C, 0x0000, 0x1548, 0x4B,
   "$83:DE66: mode 1's list tail (view 2's first road): a never-run case"},
  {0x00D0, 0x0008, 0x0242, 0x0164, 0x4CFE, 0x04, 0x1E3E, 0x0796, 0x0237, 0xA968, 0x1536, 0xA5DC, 0x0004, 0x1538, 0xBB,
   "$83:DF62: mode 1's list tail (view 1's first road): a never-run case"},
  {0x00D2, 0x0008, 0x1EFC, 0x016A, 0x4DE2, 0x74, 0x1E44, 0x11B6, 0x02EA, 0xAB28, 0x1566, 0xA79C, 0x0004, 0x1568, 0x4B,
   "$83:E05E: mode 1's list tail (view 2's second road): a never-run case"},
  {0x00D2, 0x0008, 0x1EF2, 0x0168, 0x4D4A, 0x04, 0x1E40, 0x0E56, 0x0237, 0xA968, 0x1556, 0xA5DC, 0x0004, 0x1558, 0xBB,
   "$83:E15A: mode 1's list tail (view 1's second road): a never-run case"},
};

static void mode1_tail(const Mode1Tail* c) {
  uint16_t y = rd16(c->list);
  wr16(y, c->start);
  y = (uint16_t)(y - 3);
  wr16(DP + 0x14, 0x0068);
  if(rd16(c->in) & 0x8000) tg3000_unported(c->trap);  // (the record's +$42 word negative: incbin)
  wr16(DP + 0x16, 0x0068);
  uint16_t a = rd8(c->bands1 + (uint32_t)rd16(c->at22));
  if(a == 0) tg3000_unported(c->trap);                 // (no band line: incbin)
  a = (uint16_t)(a - c->sub);
  if(a & 0x8000) tg3000_unported(c->trap);             // (above the view: incbin)
  if(cmp_n(a, rd16(DP + 0x14))) {
    wr16(DP + 0x14, a);
    const uint16_t t = (uint16_t)(rd16(DP + 0x16) - a);
    if(t != 0) {
      wr16(y, (uint16_t)(t | 0x0080));
      wr16((uint16_t)(y + 1), (uint16_t)(rd16(c->d1a) - (uint16_t)((uint16_t)(0x0067 - a) << 2) + c->pairs));
      y = (uint16_t)(y - 3);
    }
  }
  const uint16_t r37 = rd16(c->r37);
  a = (uint16_t)(r37 + 0x0040);
  if(a & 0x8000) a = 0;  // (LDA #0: $83:DED8 and the other tails', two-race-1)
  wr16(DP + 0x16, a);
  uint16_t d = (uint16_t)(a - rd16(DP + 0x14));
  if(d & 0x8000) {
    wr16(y, (uint16_t)((uint16_t)-d | 0x0080));
    wr16(DP + 0x14, a);
    wr16((uint16_t)(y + 1), (uint16_t)((uint16_t)(a << 2) + tg3000_rom16(0x830000 | c->edge1)));
    y = (uint16_t)(y - 3);
  }
  a = (r37 & 0x8000) ? 0 : r37;
  wr16(DP + 0x16, a);
  d = (uint16_t)(a - rd16(DP + 0x14));
  if(d & 0x8000) {
    wr16(y, (uint16_t)-d);
    wr16((uint16_t)(y + 1), (uint16_t)(rd16(0x00E0) + c->e0add));
    y = (uint16_t)(y - 3);
    wr16(DP + 0x14, a);
  }
  if(rd16(DP + 0x14) != 0) {
    wr16(y, (uint16_t)(rd16(DP + 0x14) | 0x0080));
    wr16((uint16_t)(y + 1), tg3000_rom16(0x830000 | c->edge2));
    y = (uint16_t)(y - 3);
  }
  wr16(y, c->end);
  wr16(c->list, y);
  wr16(c->fin + (uint32_t)rd16(0x00E0), (uint16_t)(c->k - r37));
}

// TG3000_ROUTINE($83:DE02) mode1_road_lists
void mode1_road_lists(void) {
  uint16_t y = rd16(0x00E8);
  wr16(0x00E8, rd16(0x00E6));
  wr16(0x00E6, rd16(0x00E4));
  wr16(0x00E4, rd16(0x00E0));
  wr16(0x00E0, y);
  y = rd16(0x1E3A);
  wr16(0x1E3A, rd16(0x1E36));
  wr16(0x1E36, rd16(0x1E32));
  wr16(0x1E32, rd16(0x1E2E));
  wr16(0x1E2E, y);
  wr16(0x00D0, y);
  y = rd16(0x1E3C);
  wr16(0x1E3C, rd16(0x1E38));
  wr16(0x1E38, rd16(0x1E34));
  wr16(0x1E34, rd16(0x1E30));
  wr16(0x1E30, y);
  wr16(0x00D2, y);
  for(int i = 0; i < 4; i++) mode1_tail(&mode1_tails[i]);
}

// TG3000_ROUTINE($83:DA0A) mode1_road_project2_view1
void mode1_road_project2_view1(void) { mode1_road_project2(&mode1_proj2_view1); }

// TG3000_ROUTINE($83:D612) mode1_road_project2_view2
void mode1_road_project2_view2(void) { mode1_road_project2(&mode1_proj2_view2); }

// map-fw-14: mode 1's road for one view's frame ($85:BF1C top, $85:BF4A bottom): race_road_frame's
// counterparts with mode 1's roads, their HDMA lists and a band merge. ($85:BED1, both views, runs
// once on demo_mode1, interrupted: not ported yet.)
// TG3000_ROUTINE($85:BF1C) mode1_road_frame_view1
uint16_t mode1_road_frame_view1(void) {
  mode1_road_project_view1();
  mode1_road_project2_view1();
  mode1_road_lists();
  wr16(0x1E46, rd16(0x00D0));
  wr16(0x1E48, rd16(0x00D2));
  wr16(0x016C, rd16(0x015C));
  wr16(0x0170, rd16(0x0160));
  wr16(0x01DC, rd16(0x00E0));
  return race_bands_merge();
}

// TG3000_ROUTINE($85:BF4A) mode1_road_frame_view2
uint16_t mode1_road_frame_view2(void) {
  mode1_road_project_view2();
  mode1_road_project2_view2();
  mode1_road_lists();
  wr16(0x1E4A, rd16(0x00D0));
  wr16(0x1E4C, rd16(0x00D2));
  wr16(0x016E, rd16(0x015E));
  wr16(0x0172, rd16(0x0162));
  wr16(0x01DE, rd16(0x00E0));
  return race_bands_merge2();
}

// map-fw-21: player_frame_setup for mode 1's second player: its record ($02B3: $02D2, $02D9, $02DE,
// $02F7), its car's tables ($03C2-$03C6), $1E68; car 1 ($1ECA), $1ECC = $2F, $1EBA = $35, its rows
// at +$580. Its controls by hand ($83:E4E3, two-race-1: the two-player race's second player) are
// player_frame_setup's with the second pad's words (player_controls).
// TG3000_ROUTINE($83:E431) mode1_player2_frame_setup
void mode1_player2_frame_setup(void) {
  wr16(0x1EBE, 0x2000);
  const uint16_t t = rd8(0x03C4);
  wr16(0x1EB2, t);
  wr16(0x02DE, car_handling_load((uint16_t)((rd16(0x02D2) << 1) + bus_rd16(tg3000_rom(0x86DAD9) + (uint32_t)((t & 0x7F) << 1)))));
  uint32_t x = (uint32_t)rd8(0x03C2) << 1;
  wr16(0x1EA8, bus_rd16(tg3000_rom(0x86DCE1) + x));
  wr16(0x1EC0, bus_rd16(tg3000_rom(0x86DCED) + x));
  x = (uint32_t)rd8(0x03C6) << 1;
  wr16(0x1EB4, bus_rd16(tg3000_rom(0x86DD29) + x));
  wr16(0x1EB6, bus_rd16(tg3000_rom(0x86DD35) + x));
  wr16(0x1EB8, bus_rd16(tg3000_rom(0x86DD41) + ((uint32_t)rd8(0x03C3) << 1)));
  wr16(0x1F30, bus_rd16(tg3000_rom(0x86DD4D) + ((uint32_t)rd8(0x03C5) << 1)));
  wr16(0x1ECA, 0x0001);
  wr16(0x1ECC, 0x002F);
  wr16(0x1F2C, rd16(0x1E68));
  wr16(0x1EBA, 0x0035);
  wr16(0x1EBC, (uint16_t)(((rd16(0x02D9) << 1) & 0x003E) + 0x0580));
  wr16(0x1E9C, 0);
  if(!(rd16(0x02F7) & 0x0004) && (rd16(0x03DC) & 0x0020)) {
    player_controls(&player2_keys);
    return;
  }
  player_road_limits(0x02B3);
}

// map-fw-21: player1_frame for mode 1's two cars
// TG3000_ROUTINE($83:E25F) mode1_cars_frame
void mode1_cars_frame(void) {
  const uint32_t at = 0x4CDD + (uint32_t)(uint16_t)(rd16(0x1E9E) << 1);  // bank $7E
  wr16(at, (uint16_t)(rd16(at) + 1));
  player_frame_setup();
  player_car_frame(0x0200);
  car_track_step(0x0200);
  mode1_player2_frame_setup();
  player_car_frame(0x02B3);
  car_track_step(0x02B3);
}

// TG3000_ROUTINE($82:CCC7) mode1_view1_sprites
// object_sprites_stream for the race wrapper's mode 1, its top view: the stream's centre y $39 and
// bottom $6C (the race's $A9 and $DC), its own entry joining the body at $82:CDB7.
void mode1_view1_sprites(void) { object_sprites_stream_at(0x0039, 0x006C); }

// D64E-D79E: a rival car `car` on row `xrow` in view 2; returns whether the buffer filled.
// rival_car_sprites' code with $0334/$0336/$0346 for $0281/$0283/$0293, but the branch road's
// case reads the same rows as the main road's ($36EE/$36EC/$34EE/$34EC) and ORs D+$3C, not
// $1000 (D6E3): both cases are the same, so the test of $FADE+car's bits is dropped.
static bool rival_car_sprites_view2(uint16_t xrow, uint16_t car) {
  const uint32_t c = car;
  uint16_t x = xrow;
  if(rd16(0x0334) & 0x8000) {  // the first rival drawn: its frame for later
    wr16(0x0334, car);
    wr16(0x0336, x);
    const uint32_t v = (uint16_t)(((rd16(0xFAB5 + c) >> 1) & 0x007E) + rd16(0x39EC + (uint32_t)rd16(DP + 0x14)));
    wr16(0x0346, bus_rd16(tg3000_rom(0x83ACEC) + v));
    x = rd16(0x0336);
  }
  const uint16_t line = rd16(0x386A + (uint32_t)x), dist = rd16(0xFAB4 + c);
  const uint32_t r = rd16(DP + 0x14);
  const uint32_t frame = (uint16_t)(((rd16(0xFAB5 + c) >> 1) & 0x007E) + rd16(0x39EC + r));
  const uint16_t head[9] = {line, 0x9000, dist, rd16(0x36EE + r), rd16(0x36EC + r), rd16(0x34EE + r),
                            rd16(0x34EC + r), bus_rd16(tg3000_rom(0x83ACEC) + frame), rd16(0xFABB + c)};
  wr16(DP + 0x2A, dsp4_objects_car(head));
  dsp4_objects_car_tail(rd16(0xFABF + c), (uint16_t)(rd16(DP + 0x3C) | rd16(0xFAD1 + c)));
  const uint16_t d = (uint16_t)(rd16(0x34EC + r) - rd16(0x34EE + r));
  // D75A: the car's turn against the road's: its band (0-12)
  const uint16_t a = (uint16_t)(rd16(DP + 0x2A) - (uint16_t)(d << 1));
  static const uint16_t steps[] = {0xFFA0, 0xFFC0, 0xFFE8, 0x0018, 0x0040, 0x0060};
  uint32_t band = 0;
  for(unsigned i = 0; i < 6; i++, band += 2)
    if((uint16_t)(a - steps[i]) & 0x8000) break;
  const uint32_t parts = (uint16_t)(rd16(0x10000 + band) + bus_rd16(0x849180 + frame));  // bank $7F
  return sprite_parts_stream_rom(rd16(0x10000 + parts));
}

// TG3000_ROUTINE($82:D2CC) mode1_view2_sprites
// object_sprites_stream for the race wrapper's mode 1, its second view: the road's rows from
// D+$14 = $40 to D+$92 (+$40 for the run), player 2's record ($02B3: $02D8/$02D9/$02DA,
// $1E68), the list's words at $0188 + $440, the jump/segment words $1EE2/$1EE4/$1E62, the
// object heights $46C8/$4A38, the near object at $1DF8 and its highlight at $1E06-$1E0C, the
// car's colours at $1E58-$1E5C.
void mode1_view2_sprites(void) {
  wr16(0x0184, (uint16_t)(rd16(0x0188) + 0x0440));
  dsp4_list_open();   // $0003
  wr16(DP + 0x1A, (uint16_t)(rd16(DP + 0x8E) + 0x0200 + 0x0440));
  wr16(DP + 0x3C, rd16(DP + 0xCA) ? 0 : 0x1000);
  dsp4_list_sizes();  // $0005
  {  // player 2's place in the race order: D+$28
    uint16_t y = 0x0028;
    const uint32_t me = rd16(0x02D8) | (uint32_t)rd16(0x02DA) << 16;
    uint32_t x = rd16(0x1E90);
    if(me < (rd16(0xFAB5 + x) | (uint32_t)rd16(0xFAB7 + x) << 16)) {
      for(y = 0x0026; y != 0; y = (uint16_t)(y - 2)) {
        x = rd16(0x1E68 + (uint32_t)y);
        if(me >= (rd16(0xFAB5 + x) | (uint32_t)rd16(0xFAB7 + x) << 16)) break;
      }
    }
    wr16(DP + 0x28, y);
  }
  wr16(DP + 0x2C, rd16(0x02D9));
  {  // the two players' dots on the mini-map: player 2's first (but D+$14 = $0235 as view 1's first)
    uint16_t at = (uint16_t)((rd16(0x02D9) >> 2) & 0xFFFC);
    if(rd16(0x1E68) & 0x8000) at = (uint16_t)(at + 2);
    wr16(DP + 0x14, rd16(0x0235));
    minimap_car(0x008E, at, (uint16_t)(rd16(0xFAD1 + 0x35) | 0x30FD));
    at = (uint16_t)((rd16(0x0226) >> 2) & 0xFFFC);
    if(rd16(0x1E66) & 0x8000) at = (uint16_t)(at + 2);
    wr16(DP + 0x14, rd16(0x02E8));
    minimap_car(0x008E, at, (uint16_t)(rd16(0xFAD1) | 0x30FD));
  }
  {  // the $09 stream, native
    // (two-race-36: $1EFC negative moves the bottom, as view 1's $1EF2: $82:D3B8, incbin, from its bytes)
    const uint16_t pre[7] = {0x0080, 0x00A9, 0, 0, 0x0100, 0x0074,
                             (rd16(0x1EFC) & 0x8000) ? (uint16_t)(rd16(0x1EFC) + 0x00DC) : 0x00DC};
    dsp4_objects_begin(pre);
  }
  // D3C4
  wr16(DP + 0x14, 0x0040);
  wr16(DP + 0x92, (uint16_t)(rd16(DP + 0x92) + 0x0040));
  wr16(DP + 0x16, (uint16_t)(rd16(0x02D9) << 2));
  wr16(DP + 0x18, (uint16_t)(rd16(0x019A) << 2));
  wr16(DP + 0x30, (uint16_t)(rd16(0x1EE2) << 2));
  {
    const uint32_t seg = (uint16_t)(rd16(0x019C) + rd16(0x1E62));
    wr16(DP + 0x2E, (uint16_t)((uint16_t)(bus_rd16(0x840000 + seg) + 0x003F) << 2));
    uint16_t a = (uint16_t)(bus_rd16(0x840010 + seg) << 2);
    if(rd16(0x1E68) & 0x8000) a = 0;
    wr16(DP + 0x36, a);
  }
  wr16(0x1DF8, 0);
  wr16(0x1DFA, 0);
  wr16(0x352C, (uint16_t)(rd16(0x352E) - rd16(0x02BF)));  // D410: row $40's
  wr16(0x372C, (uint16_t)(rd16(0x372E) - rd16(0x02BB)));  // (a word: view 1 sign-extends $0209's byte)
  wr16(0x38AC, 0x0033);
  wr16(0x3A2C, (uint16_t)(rd16(0x3A2E) - 0x0080));
  goto cars;           // the first row's cars (the original jumps to D4EB)
objects:               // D43E: the row D+$14's object, if any
  {
    const uint16_t x = rd16(DP + 0x16);
    uint16_t a = (uint16_t)(x + 4);
    if(a >= rd16(DP + 0x18)) a = (uint16_t)(a - rd16(DP + 0x18));
    if(a == rd16(DP + 0x30)) {  // the armed jump
      wr16(DP + 0x16, a);
      wr16(DP + 0x2C, (uint16_t)(rd16(0x1EE4) + rd16(DP + 0x2C)));
      const uint16_t j = rd16(0x1EE4);
      a = (uint16_t)((uint16_t)(j << 2) + rd16(DP + 0x16) + ((j >> 14) & 1));  // the second ASL's carry
    }
    if(a == rd16(DP + 0x2E)) {  // the segment's end: its length
      a = (uint16_t)(a + rd16(DP + 0x36));
      wr16(DP + 0x2C, (uint16_t)((rd16(DP + 0x36) >> 2) + rd16(DP + 0x2C)));
    }
    wr16(DP + 0x16, a);
    const uint16_t w = rd16(0x8CB3 + (uint32_t)x);
    if(w == 0) {  // D4DE: an empty entry
      dsp4_objects_slot(rd16(0x386C + (uint32_t)rd16(DP + 0x14)));
    } else {
      wr16(DP + 0x1C, x);
      const uint16_t kind2 = (uint16_t)(((w >> 8) & 0x007F) << 1);
      wr16(DP + 0x1E, kind2);
      wr16(DP + 0x3A, rd16(DP + 0x3C));
      const uint16_t row = rd16(0x39EC + (uint32_t)rd16(DP + 0x14));
      bool c;
      if(row < 0x0082) {  // D4CA: near
        wr16(DP + 0x26, rd16(0x46C8));
        wr16(0x1DF8, kind2);
        c = object_handler(kind2, false);
      } else if(row >= 0x0442) {  // D4B1: far
        wr16(DP + 0x26, rd16(0x4A38 + (uint32_t)bus_rd16(0x86AD66 + kind2)));
        c = object_handler(kind2, true);
      } else {
        wr16(DP + 0x26, rd16(0x46C8 + (uint32_t)bus_rd16(0x86AD66 + kind2)));
        c = object_handler(kind2, false);
      }
      if(c) goto done;  // the OAM buffer filled: the stream ends early (D7D3)
    }
  }
cars:  // D4EB: the race order from D+$28 on, to the cars on this row (D+$2C)
  for(;;) {
    const uint16_t car = rd16(0x1E6A + (uint32_t)rd16(DP + 0x28));
    const uint16_t at = rd16(0xFAB6 + (uint32_t)car);
    if(at == rd16(DP + 0x2C)) {
      uint16_t c2 = car;
      for(;;) {  // D508: car c2 on this row
        const uint16_t xrow = (uint16_t)(rd16(DP + 0x14) + 2);
        if(xrow == rd16(DP + 0x92)) goto next_row;
        bool c;
        if(c2 == 0x0035 && !(rd16(0x02F7) & 0x0001)) c = player_car_sprites_view2(xrow);
        else c = rival_car_sprites_view2(xrow, c2);
        if(c) goto done;
        wr16(DP + 0x28, (uint16_t)(rd16(DP + 0x28) + 2));  // D7A3
        c2 = rd16(0x1E6A + (uint32_t)rd16(DP + 0x28));
        if(rd16(0xFAB6 + (uint32_t)c2) != rd16(DP + 0x2C)) goto next_row;
      }
    }
    if(!((uint16_t)(at - rd16(DP + 0x2C)) & 0x8000)) goto next_row;  // past this row
    wr16(DP + 0x28, (uint16_t)(rd16(DP + 0x28) + 2));
  }
next_row:  // D7B9
  wr16(DP + 0x2C, (uint16_t)(rd16(DP + 0x2C) + 1));
  if(rd16(DP + 0x2C) == rd16(0x019A)) {
    wr16(DP + 0x2C, 0);
    wr16(DP + 0x28, 0);
  }
  wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 2));
  if(rd16(DP + 0x14) != rd16(DP + 0x92)) goto objects;
done:  // D7D3: the stream's end (0, $8000)
  dsp4_objects_end();
  wr16(0x1E0A, 0);
  {  // the near object's highlight
    const uint32_t k = rd16(0x1DF8);
    const uint16_t v = k ? bus_rd16(0x86AE36 + k) : 0;
    if(v != 0) {
      wr16(DP + 0x14, v);
      wr16(0x1E0C, 0x007F);
      const uint16_t t = bus_rd16(0x848000 + (uint32_t)rd16(0x3A2E));
      const uint32_t idx = (uint16_t)((uint16_t)(t << 1) + v + (t >> 15));  // the ASL's carry
      wr16(0x1E06, bus_rd16(0x860006 + idx));
      wr16(0x1E0A, bus_rd16(0x860008 + idx));
      wr16(0x1E06, (uint16_t)(rd16(0x6591 + (uint32_t)bus_rd16(0x860000 + (uint32_t)v)) + rd16(0x1E06)));
      wr16(0x1E08, (uint16_t)((uint16_t)(rd16(0x46C8) << 4) + 0x1000));
    }
  }
  wr16(0x0188, (uint16_t)(rd16(0x0184) - 0x0440));  // D82F
  wr16(DP + 0x92, (uint16_t)(rd16(DP + 0x92) - 0x0040));
  {
    const uint32_t t = (uint32_t)(((rd16(0x02ED) >> 8) & 0x00FF) << 3);
    wr16(0x1E58, bus_rd16(0x86C974 + t));
    wr16(0x1E5A, bus_rd16(0x86C976 + t));
    wr16(0x1E5C, bus_rd16(0x86C978 + t));
  }
}

// map-fw-17: race_frame_draw for mode 1's two views ($82:8F47 top, $82:8F6B bottom): each view's
// road, windows, shake, sprites and targets, then its high table (their tail jumps)
void mode1_frame_draw_view1_body(void) {
  wr16(DP + 0x86, 0);
  wr16(DP + 0x8E, 0);
  if(rd16(0x00B4) != 0) {
    wr16(DP + 0x86, 0x0220);
    wr16(DP + 0x8E, 0x0220);
  }
  (void)mode1_road_frame_view1();
  (void)mode1_window_view1();
  shake_step();
  mode1_view1_sprites();
  (void)target_marker_track();
}

// TG3000_ROUTINE($82:8F47) mode1_frame_draw_view1
void mode1_frame_draw_view1(void) {
  mode1_frame_draw_view1_body();
  oam_high_load();
}

void mode1_frame_draw_view2_body(void) {
  wr16(DP + 0x88, 0);
  wr16(DP + 0x8E, 0);
  if(rd16(0x00B6) != 0) {
    wr16(DP + 0x88, 0x0220);
    wr16(DP + 0x8E, 0x0220);
  }
  (void)mode1_road_frame_view2();
  (void)mode1_window_view2();
  shake_step2();
  mode1_view2_sprites();
  (void)target_marker_track_view2();
}

// TG3000_ROUTINE($82:8F6B) mode1_frame_draw_view2
void mode1_frame_draw_view2(void) {
  mode1_frame_draw_view2_body();
  oam_high_load2();
}
