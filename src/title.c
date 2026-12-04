// SPDX-License-Identifier: GPL-3.0-or-later
// The title screen and its scenes, the intro, the fades and the HDMA gradients (split from misc.c, two-race-89).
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

// TG3000_ROUTINE($8A:8001) clear_dp_scratch (long call)
void clear_dp_scratch(void) {
  for(int i = 0x7E; i >= 0; i -= 2) wr16(DP + 0x14 + i, 0);
}

// TG3000_ROUTINE($8A:92CF) scene_object_small
uint16_t scene_object_small(uint16_t slot) {
  uint16_t x = rd16(DP + 0x7A), y = rd16(DP + 0x7C);
  wr16(0x06C0 + slot, x);
  wr16(0x06C2 + slot, (uint16_t)(x + 0x10));
  wr16(0x07C0 + slot, y);
  wr16(0x07C2 + slot, y);
  wr16(0x05C0 + slot, 1);
  wr16(0x05C2 + slot, 1);
  wr16(0x08C0 + slot, 0x04A0);
  wr16(0x08C2 + slot, 0x04A2);
  return (uint16_t)(slot + 4);
}

// TG3000_ROUTINE($8A:B942) wipe_columns_step
void wipe_columns_step(void) {
  uint16_t base = rd16(DP + 0x70);
  for(int row = 0; row < 0x1C; row++) {
    uint32_t ptr = ((uint32_t)rd8(DP + 0x72) << 16) | rd16(DP + 0x70);
    uint16_t cols[2] = {rd16(DP + 0x76), rd16(DP + 0x74)};
    for(int k = 0; k < 2; k++) {
      if(bus_rd16(ptr + cols[k]) != 0x003D) wr16(DP + 0x78, (uint16_t)(rd16(DP + 0x78) + 1));
      bus_wr16(ptr + cols[k], 0x003D);
    }
    wr16(DP + 0x70, (uint16_t)(rd16(DP + 0x70) + 0x40));
  }
  wr16(DP + 0x70, base);
  wr16(DP + 0x76, (uint16_t)(rd16(DP + 0x76) + 2));
  wr16(DP + 0x74, (uint16_t)(rd16(DP + 0x74) - 2));
}

// TG3000_ROUTINE($8A:B91A) wipe_columns
uint16_t wipe_columns(void) {
  wr16(DP + 0x70, 0x0000);  // the map at $7F:0000
  wr16(DP + 0x72, 0x007F);
  wr16(DP + 0x76, 0);       // from the left edge and the right edge inwards
  wr16(DP + 0x74, 0x003E);
  uint16_t last = 0;
  for(int step = 0; step < 16; step++) {
    wr16(DP + 0x78, 0);
    wipe_columns_step();
    last = 0;
    if(rd16(DP + 0x78) != 0) last = wait_frames(1);
  }
  return last;
}

// TG3000_ROUTINE($8A:8232) title_view_line_a
uint16_t title_view_line_a(void) {
  uint16_t v = (uint16_t)((rd16(DP + 0x36) >> 2) + 0x0108);
  wr16(DP + 0x4A, v);
  return v;
}

// TG3000_ROUTINE($8A:8290) title_bob_step
//
// Everything past the first test ($8A:8295) runs in no recorded movie; it is checked by
// the fuzz.
uint16_t title_bob_step(void) {
  if(rd16(DP + 0x54) == 0) return 0;
  uint16_t count = (uint16_t)(rd16(DP + 0x52) + 1);
  wr16(DP + 0x52, count);
  if(count & 7) return (uint16_t)(count & 7);
  uint16_t x = rd16(DP + 0x50);
  uint16_t v = bus_rd16(0x8A82B4 + (uint32_t)x);  // LDA long,X: the index may carry into $8B
  wr16(DP + 0x64, v);
  x = (uint16_t)(x + 2);
  wr16(DP + 0x50, x == 12 ? 0 : x);
  return v;
}

// TG3000_ROUTINE($8A:869A) title_bg2_scroll
uint16_t title_bg2_scroll(void) {
  uint16_t v = (uint16_t)(0x2A - (rd16(DP + 0x3C) >> 4));
  wr16(DP + 0x3A, v);
  return v;
}

// TG3000_ROUTINE($8A:823D) title_view_line_b
uint16_t title_view_line_b(void) {
  uint16_t v = (uint16_t)((rd16(DP + 0x38) >> 2) + 0xFFB7 + rd16(DP + 0x64));
  wr16(DP + 0x4C, v);
  return v;
}

// TG3000_ROUTINE($8A:8325) scene_lead_sprite_place
uint16_t scene_lead_sprite_place(void) {
  wr16(0x0600, (uint16_t)((rd16(DP + 0x3C) >> 2) - 0xCA));
  uint16_t v = (uint16_t)((rd16(DP + 0x3E) >> 2) + 0x1B);
  wr16(0x0700, v);
  return v;
}

// TG3000_ROUTINE($8A:9202) scene_object_large
uint16_t scene_object_large(uint16_t x) {
  static const uint16_t tiles[10] = {0x04AA, 0x04AC, 0x04AE, 0x04C0, 0x04C2, 0x04C4, 0x04C6, 0x04C8, 0x04CA, 0x04CC};
  uint16_t base = rd16(DP + 0x7A), y = rd16(DP + 0x7C), a = base;
  uint32_t carry = 0;
  for(int k = 0; k < 10; k++) {
    if(k == 5) a = base;  // the second row restarts from D+$7A, keeping the carry
    wr16((uint16_t)(0x06C0 + x + 2 * k), a);
    if(k != 4 && k != 9) {
      uint32_t sum = (uint32_t)a + 0x10 + carry;
      carry = sum >> 16;
      a = (uint16_t)sum;
    }
  }
  for(int k = 0; k < 10; k++) wr16((uint16_t)(0x07C0 + x + 2 * k), k < 5 ? y : (uint16_t)(y + 0x10));
  for(int k = 0; k < 10; k++) wr16((uint16_t)(0x05C0 + x + 2 * k), 1);
  for(int k = 0; k < 10; k++) wr16((uint16_t)(0x08C0 + x + 2 * k), tiles[k]);
  return (uint16_t)(x + 0x14);
}

// TG3000_ROUTINE($8A:8000) title_nmi_none
void title_nmi_none(void) {}

// TG3000_ROUTINE($8A:BAF2) fade_in_start
void fade_in_start(void) {
  wr16(0x0198, 0x0F00);
  wr16(0x0196, 0x0080);
}

// TG3000_ROUTINE($8A:A09F) hdma_window_tables_init
void hdma_window_tables_init(void) {
  wr8(0x0D00, 0x4C);
  for(uint16_t a = 0x0D03; a <= 0x0D15; a += 3) wr8(a, 0x18);
  wr8(0x0D18, 0x00);
  wr8(0x0D20, 0x4C);
  for(uint16_t a = 0x0D22; a <= 0x0D2E; a += 2) wr8(a, 0x18);
  wr8(0x0D30, 0x00);
  for(uint16_t a = 0x0D23; a <= 0x0D2F; a += 2) wr8(a, 0xE0);
}


static void fade_out_start(void) {
  wr16(0x0198, 0);
  wr16(0x0196, 0xFF80);
}

// TG3000_ROUTINE($8A:BAE3) fade_out_wait
void fade_out_wait(void) {
  fade_out_start();
  while(rd16(0x0196) != 0) platform_wait_vblank();
}

// TG3000_ROUTINE($8A:9675) fade_out_on_confirm
bool fade_out_on_confirm(void) {
  if(!take_confirm(PAD_BASE + 2) && !take_confirm(PAD_BASE + 6)) return false;
  fade_out_start();
  return true;
}

// TG3000_ROUTINE($8A:8181) fade_out_on_confirm_once
void fade_out_on_confirm_once(void) {
  if(rd16(DP + 0x8C) != 0) return;
  if(!take_confirm(PAD_BASE + 2) && !take_confirm(PAD_BASE + 6)) return;
  fade_out_start();
  wr16(DP + 0x8C, (uint16_t)(rd16(DP + 0x8C) + 1));
}

// TG3000_ROUTINE($8A:9C86) hdma_table_0d00_init
void hdma_table_0d00_init(void) {
  wr8(0x0D00, 0x36);
  wr8(0x0D01, 0xFF);
  uint32_t x = 0;
  for(int n = 0; n < 0x15; n++, x += 2) {
    wr8(0x0D02 + x, 0x08);
    wr8(0x0D03 + x, 0xFF);
  }
  wr8(0x0D02 + x, 0);
  wr8(0x0D03 + x, 0);
}

// TG3000_ROUTINE($8A:8AE7) table_062a_fill
void table_062a_fill(uint16_t x) {
  uint16_t first = rd16(DP + 0x3C);
  for(int n = 0; n < 12; n++, x = (uint16_t)(x + 2)) {
    wr16(0x062A + (uint32_t)x, rd16(DP + 0x3C));
    wr16(0x072A + (uint32_t)x, rd16(DP + 0x3E));
    wr16(DP + 0x3C, (uint16_t)(rd16(DP + 0x3C) + 0x10));
  }
  wr16(DP + 0x3C, first);
}

// TG3000_ROUTINE($8A:9C27) hdma_table_0d00_step
void hdma_table_0d00_step(void) {
  wr16(DP + 0x6C, (uint16_t)(rd16(DP + 0x6C) + 1));
  if(rd16(DP + 0x6C) & 0x0003) return;
  uint16_t x = rd16(DP + 0x6E);
  if(x == 0x002A) return;
  if(rd16(0x0D01 + (uint32_t)x) != 0x00E0) wr16(0x0D01 + (uint32_t)x, (uint16_t)(rd16(0x0D01 + (uint32_t)x) - 1));
  wr16(DP + 0x6E, (uint16_t)(x + 2));
}

// TG3000_ROUTINE($8A:9C48) hdma_table_0d00_settle
void hdma_table_0d00_settle(void) {
  hdma_table_0d00_step();
  for(uint32_t x = 0; x < 0x2A; x += 2) {
    uint8_t b = rd8(0x0D01 + x);
    if(b != 0xFF && b != 0xE0) wr8(0x0D01 + x, (uint8_t)(b - 1));
  }
}

// A channel of the gradient (red, green, blue) keeps five words at $1516 + 10 * channel:
// its value before and now (8.8), its first and second steps, its dither pattern.
static uint16_t gradient_value(uint16_t colour, int channel) {
  switch(channel) {
  case 0: return (uint16_t)((colour & 0x001F) << 8);
  case 1: return (uint16_t)((colour & 0x03E0) << 3);
  default: return (uint16_t)((colour & 0x7C00) >> 2);
  }
}

// a step: 2 * the difference of two 8.8 values whose low bytes are 0 (its high byte)
static uint16_t gradient_step(uint16_t to, uint16_t from) {
  uint16_t d = (uint16_t)(to - from);
  if(d & 0x8000) d |= 0x00FF;
  d = (uint16_t)((d << 8) | (d >> 8));  // XBA
  return (uint16_t)(d << 1);
}

// TG3000_ROUTINE($8A:8FA4) hdma_gradient_build (long)
void hdma_gradient_build(void) {
  for(int c = 0; c < 3; c++) {
    const uint32_t f = 0x1516 + 10 * (uint32_t)c;  // before, now, step 1, step 2, dither
    uint16_t from = gradient_value(rd16(DP + 0x34), c), mid = gradient_value(rd16(DP + 0x36), c),
             to = gradient_value(rd16(DP + 0x38), c);
    wr16(f, from);
    wr16(f + 2, from);
    wr16(f + 8, 0);
    wr16(f + 6, gradient_step(to, mid));
    wr16(f + 4, gradient_step(mid, from));
  }
  for(int half = 0; half < 2; half++) {
    uint16_t pattern = rd16(DP + (half ? 0x3C : 0x3A));
    for(int line = 0; line < 0x80; line++) {
      uint16_t colour = 0;
      for(int c = 0; c < 3; c++) {
        const uint32_t f = 0x1516 + 10 * (uint32_t)c;
        uint16_t dither = rd16(f + 8);
        wr16(f + 8, (uint16_t)(dither >> 1));
        uint16_t v = (uint16_t)((dither & 1 ? rd16(f) : rd16(f + 2)) & 0x1F00);
        colour |= c == 0 ? (uint16_t)(v >> 8) : c == 1 ? (uint16_t)(v >> 3) : (uint16_t)(v << 2);
      }
      wr16(DP + 0x3E, colour);
      uint32_t table = (uint32_t)rd8(DP + 0x6A) << 16 | rd16(DP + 0x68);
      uint16_t y = rd16(DP + 0x6C);
      bus_wr16((table + y) & 0xFFFFFF, 0);
      bus_wr16((table + (uint16_t)(y + 2)) & 0xFFFFFF, colour);
      wr16(DP + 0x6C, (uint16_t)(y + 4));
      for(int c = 0; c < 3; c++) {
        const uint32_t f = 0x1516 + 10 * (uint32_t)c;
        uint16_t now = rd16(f + 2), next = (uint16_t)(now + rd16(f + (half ? 6 : 4)));
        if((now & 0xFF00) != (next & 0xFF00)) {  // a whole value crossed: dither the two
          wr16(f + 8, pattern);
          wr16(f, now);
        }
        wr16(f + 2, next);
      }
    }
  }
  wr16(DP + 0x70, 0);
}

// TG3000_ROUTINE($8A:824B) title_sprites_place
void title_sprites_place(void) {
  if(rd16(DP + 0x62) != 0xFFFF) return;  // never run
  wr16(0x080A, 0x00A4);
  wr16(0x060A, (uint16_t)(0x404D - rd16(DP + 0x4A) + rd16(DP + 0x74)));
  wr16(0x070A, (uint16_t)(0x0053 - rd16(DP + 0x4C) + rd16(DP + 0x76)));
  wr16(0x080C, 0x00A6);
  wr16(0x060C, (uint16_t)(rd16(0x060A) + 0x0010));
  wr16(0x070C, rd16(0x070A));
}

// TG3000_ROUTINE($8A:867C) rotation_from_angle
void rotation_from_angle(void) {
  const uint32_t x = (uint16_t)((rd16(DP + 0x34) >> 3) & 0x03FE);
  wr16(DP + 0x14, rom16(tg3000_rom(0x81CEA9) + x));
  wr16(DP + 0x1A, rom16(tg3000_rom(0x81CEA9) + x));
  wr16(DP + 0x16, rom16(tg3000_rom(0x81CDA9) + x));
  wr16(DP + 0x18, (uint16_t)(0 - rom16(tg3000_rom(0x81CDA9) + x)));
}

// TG3000_ROUTINE($8A:81BA) palettes_load_8a
void palettes_load_8a(void) {
  upload_cgram_now(0x80, 0x7E, 0x81E2, 0x0020);
  upload_cgram_now(0x90, 0x7E, 0x8202, 0x0020);
  upload_cgram_now(0xA0, 0x7E, 0x8222, 0x0020);
  upload_cgram_now(0x01, 0x7E, 0x8114, 0x001E);
  const uint16_t at = bus_rd16(0x8A934F + (uint32_t)(uint16_t)(rd16(0x1536) << 3));
  upload_cgram_now(0xA0, 0x7E, at, 0x0020);
}

static void tiles_planar_to(uint16_t offset, uint16_t x, uint16_t vram);

// TG3000_ROUTINE($8A:8CB7) tiles_planar_upload
void tiles_planar_upload(uint16_t offset, uint16_t x) { tiles_planar_to(offset, x, 0x6FE0); }

// TG3000_ROUTINE($85:817B) tiles_planar_upload_5fe0
void tiles_planar_upload_5fe0(uint16_t offset, uint16_t x) { tiles_planar_to(offset, x, 0x5FE0); }

static void tiles_planar_to(uint16_t offset, uint16_t x, uint16_t vram) {
  wr16(DP + 0x38, offset);
  const uint16_t size = bus_rd16(0x83851B + (uint32_t)x);  // DB = $83 at entry
  wr16(DP + 0x3C, (uint16_t)(size >> 5));  // tiles
  uint16_t at = (uint16_t)(bus_rd16(0x8384B1 + (uint32_t)x) + offset);
  do {
    for(uint32_t row = 0; row < 0x10; row += 2) {
      wr8(DP + 0x3A, 0x04);
      do {  // a byte: two pixels, high nibble first, each bit rotated into its plane byte
        uint8_t b = rd8(0x10000 + (uint32_t)at);
        for(int half = 0; half < 2; half++, b = (uint8_t)(b << 4)) {
          static const uint8_t plane[4] = {0x25, 0x24, 0x15, 0x14};  // bit 3, 2, 1, 0
          for(int bit = 0; bit < 4; bit++) {
            const uint32_t p = DP + plane[bit] + row;
            wr8(p, (uint8_t)((rd8(p) << 1) | ((b >> (7 - bit)) & 1)));
          }
        }
        at = (uint16_t)(at + 1);
        wr8(DP + 0x3A, (uint8_t)(rd8(DP + 0x3A) - 1));
      } while(rd8(DP + 0x3A) != 0);
    }
    at = (uint16_t)(at - 0x20);
    for(uint32_t i = 0; i < 0x20; i += 2) wr16(0x10000 + (uint32_t)(uint16_t)(at + i), rd16(DP + 0x14 + i));
    at = (uint16_t)(at + 0x20);
    wr16(DP + 0x3C, (uint16_t)(rd16(DP + 0x3C) - 1));
  } while(rd16(DP + 0x3C) != 0);
  wr16(DP + 0x14, 0x007F);
  upload_vram_now(vram, 0x7F, (uint16_t)(bus_rd16(0x8384B1 + (uint32_t)x) + rd16(DP + 0x38)), size);
}

// TG3000_ROUTINE($8A:8F18) hdma_gradients_init
void hdma_gradients_init(void) {
  wr8(0x2C00, 0xFF);
  wr8(0x2C03, 0xFF);
  wr8(0x2C06, 0x00);
  wr16(0x2C01, 0x2800);
  wr16(0x2C04, 0x2A00);
  wr16(DP + 0x68, 0x2000);
  wr16(DP + 0x6A, 0x007E);
  wr16(DP + 0x6C, 0x0000);
  wr16(DP + 0x3A, 0);
  wr16(DP + 0x3C, 0);
  wr16(DP + 0x34, 0);
  wr16(DP + 0x36, 0);
  wr16(DP + 0x38, 0);
  hdma_gradient_build();
  uint32_t x = (uint16_t)(rd16(0x1536) << 3);
  wr16(DP + 0x34, 0);
  wr16(DP + 0x36, 0);
  wr16(DP + 0x38, bus_rd16(0x8A934B + x));
  hdma_gradient_build();
  wr16(DP + 0x3A, 1);
  wr16(DP + 0x3C, 1);
  x = (uint16_t)(rd16(0x1536) << 3);
  wr16(DP + 0x34, bus_rd16(0x8A934B + x));
  wr16(DP + 0x36, bus_rd16(0x8A934D + x));
  wr16(DP + 0x38, rd16(DP + 0x72));
  hdma_gradient_build();
}

// One object: D+$7C = D+$84 + `dy`, D+$7A = the word at D+`base` + `dx` + that sum's carry.
static void scene_object_at(uint16_t dy, uint16_t base, uint16_t dx) {
  const uint32_t sum = (uint32_t)rd16(DP + 0x84) + dy;
  wr16(DP + 0x7C, (uint16_t)sum);
  wr16(DP + 0x7A, (uint16_t)(rd16(DP + base) + dx + (sum >> 16)));
}

// TG3000_ROUTINE($8A:86AB) scene_objects_place
uint16_t scene_objects_place(void) {
  const uint16_t x8 = (uint16_t)(rd16(0x1536) << 3);
  if(!(bus_rd16(0x8A9351 + (uint32_t)x8) & 0x0001)) return x8;
  const uint16_t v = (uint16_t)(rd16(DP + 0x3C) >> 6);
  wr16(DP + 0x7E, v);
  wr16(DP + 0x80, (uint16_t)(v >> 1));
  wr16(DP + 0x82, (uint16_t)(v >> 1));
  const uint16_t neg = (uint16_t)-rd16(DP + 0x62);
  wr16(DP + 0x84, neg);
  wr16(DP + 0x86, neg);
  wr16(DP + 0x88, neg);
  uint16_t x = 0;
  scene_object_at(0x0010, 0x7E, 0x0014);
  x = scene_object_large(x);
  scene_object_at(0x0020, 0x7E, 0x00C8);
  x = scene_object_large(x);
  wr16(DP + 0x7C, rd16(DP + 0x84));  // no add: the carry stays clear
  wr16(DP + 0x7A, (uint16_t)(rd16(DP + 0x80) + 0x000A));
  x = scene_object_small(x);
  scene_object_at(0x0032, 0x82, 0x0012);
  x = scene_object_small(x);
  scene_object_at(0x0028, 0x80, 0x00F0);
  x = scene_object_small(x);
  scene_object_at(0x0032, 0x82, 0x00C8);
  x = scene_object_small(x);
  scene_object_at(0x0019, 0x82, 0x0080);
  x = scene_object_small(x);
  // CLC then SBC #$0A: $0B less; its carry (no borrow) goes into the ADC
  const uint16_t y = rd16(DP + 0x84);
  wr16(DP + 0x7C, (uint16_t)(y - 0x000B));
  wr16(DP + 0x7A, (uint16_t)(rd16(DP + 0x80) + 0x0140 + (y >= 0x000B)));
  return scene_object_small(x);
}

// TG3000_ROUTINE($80:F6FD) title_scroll_start
void title_scroll_start(void) {
  wr16(0x0198, 0);
  wr16(0x0196, 0xFF80);
  wr16(DP + 0x3E, (uint16_t)(rd16(DP + 0x3E) + 1));
}

// TG3000_ROUTINE($8A:8600) anim_tiles_put
void anim_tiles_put(uint16_t x) {
  static const uint16_t rows[3] = {0x0496, 0x0516, 0x0596};
  for(uint32_t r = 0; r < 3; r++)
    for(uint32_t k = 0; k < 5; k++)
      video_write_vram_word((uint16_t)(rows[r] + k), rd16(0x8000 + (uint32_t)(uint16_t)(x + 2 * (5 * r + k))));
}

// TG3000_ROUTINE($8A:85AF) tile_anim_step
void tile_anim_step(void) {
  const uint16_t mode = rd16(DP + 0x42);
  if(mode == 0) return;
  if(mode == 1) {
    const uint16_t f = (uint16_t)((rd16(DP + 0x40) + 1) & 0x0007);
    wr16(DP + 0x40, f);
    if(f == 1) anim_tiles_put(0x005A);
    else if(f == 3) anim_tiles_put(0x0078);
    else if(f == 5) anim_tiles_put(0x003C);
    return;
  }
  const uint16_t f = (uint16_t)((rd16(DP + 0x40) + 1) & 0x000F);
  wr16(DP + 0x40, f);
  anim_tiles_put((f & 0x0002) ? 0x0000 : 0x001E);
}

// One player's palette row: 8 words from $7F:(*from) at `to` + 4, and 7 from $85:A1EC +
// *pick at `to`, `to` + 2 and `to` + $14-$1C; both sources move on by $10.
void palette_row(uint16_t* from, uint16_t* pick, uint32_t to) {
  for(uint32_t k = 0; k < 16; k += 2) wr16(to + 4 + k, rd16(0x10000 + (uint32_t)(uint16_t)(*from + k)));
  *from = (uint16_t)(*from + 0x10);
  static const uint8_t at[7] = {0x00, 0x02, 0x14, 0x16, 0x18, 0x1A, 0x1C};
  for(uint32_t k = 0; k < 7; k++) wr16(to + at[k], bus_rd16(0x85A1EC + (uint32_t)(uint16_t)(*pick + 2 * k)));
  *pick = (uint16_t)(*pick + 0x10);
}

// A component less the fade, 0 if it would go below.
static uint16_t fade_part(uint32_t at, uint16_t s) {
  const uint16_t v = bus_rd16(at);
  return v >= s ? (uint16_t)(v - s) : 0;
}

static uint16_t swap_bytes(uint16_t v) { return (uint16_t)(v << 8 | v >> 8); }

// TG3000_ROUTINE($80:FAEE) palette_fade_60
void palette_fade_60(uint16_t level) {
  const uint16_t s = (uint16_t)(bus_rd16(tg3000_rom(0x81D9AC) + (uint16_t)(level << 1)) & 0x001F);
  wr16(DP + 0x14, s);
  for(uint32_t x = 0; x < 0x20; x += 2) {
    wr16(DP + 0x16, fade_part(tg3000_rom(0x81DB4C) + x, s));
    wr16(DP + 0x16, (uint16_t)((swap_bytes(fade_part(tg3000_rom(0x81DB6C) + x, s)) >> 3) | rd16(DP + 0x16)));
    wr16(0x0500 + x, (uint16_t)((uint16_t)(swap_bytes(fade_part(tg3000_rom(0x81DB8C) + x, s)) << 2) | rd16(DP + 0x16)));
  }
  video_upload_cgram(0x60, 0x810500, 0x0020);
}

// TG3000_ROUTINE($8A:9C69) hdma_coldata_setup
void hdma_coldata_setup(void) {
  hdma_table_0d00_init();
  dma_hdma_setup(2, 0x00, 0x32, 0x810D00);
}

// TG3000_ROUTINE($8A:8787) hdma_title_setup
void hdma_title_setup(void) {
  dma_hdma_setup(1, 0x00, 0x05, 0x8A88DE);
  dma_hdma_setup(2, 0x00, 0x2C, 0x8A88E7);
  dma_hdma_setup(4, 0x00, 0x0B, 0x8A88F0);
  dma_hdma_setup(3, 0x00, 0x07, 0x8A88F9);
  for(uint32_t i = 0; i < 13; i++) wr8(0x0D00 + i, bus_rd8(0x8A8902 + i));  // MVN
  dma_hdma_setup(5, 0x02, 0x0E, 0x810D00);
  dma_hdma_set_indirect_bank(5, 0x81);
  for(uint32_t i = 0; i < 13; i++) wr8(0x0D20 + i, bus_rd8(0x8A890F + i));  // MVN
  dma_hdma_setup(7, 0x02, 0x0D, 0xA10D20);
  dma_hdma_set_indirect_bank(7, 0xA1);
}

// TG3000_ROUTINE($8A:8DBF) palette_load_70
void palette_load_70(uint16_t pick) {
  const uint16_t p = bus_rd16(0x8384B1 + (uint32_t)pick);
  video_set_color(0, (uint16_t)(bus_rd8(0x7F0000 + (uint32_t)p) | bus_rd8(0x7F0001 + (uint32_t)p) << 8));
  wr16(DP + 0x72, bus_rd16(0x7F0000 + (uint32_t)p));
  upload_cgram_now(0x70, 0x7F, p, 0x0020);
}

// TG3000_ROUTINE($8A:A06D) hdma_window_setup
void hdma_window_setup(void) {
  hdma_window_tables_init();
  dma_hdma_setup(7, 0x02, 0x0F, 0x810D00);
  dma_hdma_setup(1, 0x00, 0x32, 0x810D20);
}

// The window settings of the title's picture ($80:F644): windows 1 and 2 at 255-0, BG1/BG2
// masked by window 1, the line tables cleared.
static void title_windows(void) {
  wr16(DP + 0x7E, 0xFFFF);
  video_set_window_bg12(0x0A);
  wr16(0x0D00, 0);
  wr16(0x0D40, 0);
  wr16(0x0E00, 0);
  wr16(0x0E40, 0);
  video_set_window_position(0, 0xFF);
  video_set_window_position(1, 0x00);
  video_set_window_position(2, 0xFF);
  video_set_window_position(3, 0x00);
  video_set_window_bg12(0x02);
  video_set_window_bg34(0x00);
  video_set_window_logic_bg(0x00);
  video_set_window_logic_obj(0x00);
}

static uint16_t title_frame_tail(void);

// TG3000_ROUTINE($80:F5DE) title_frame_step
uint16_t title_frame_step(void) {
  static const uint16_t from[4] = {0x9180, 0x9768, 0x9D50, 0xA338}, to[4] = {0x0000, 0x02F4, 0x05E8, 0x08DC};
  const uint16_t f = rd16(DP + 0x40);
  for(int i = 0; i < 4; i++)
    if(f == 0x013A + 2 * i) video_upload_vram(to[i], 0x7E0000 | from[i], 0x0614);
  title_windows();
  return title_frame_tail();
}

// $80:F670 on: the curve from frame $15C, the frame's picture, the next frame.
static uint16_t title_frame_tail(void) {
  if(rd16(DP + 0x40) >= 0x015C) {
    wr16(DP + 0x42, (uint16_t)(rd16(DP + 0x42) + 1));
    wr16(DP + 0x30, (uint16_t)((rd16(DP + 0x42) >> 1) + 0x0040));
    wr16(DP + 0x36, 0x0800);
    window_curve_build();
  }
  uint16_t end;
  const uint16_t src = rd16(0xA920 + (uint32_t)(rd16(DP + 0x40) & 0xFFFE));
  const uint16_t len = decompress_near(DP, 0x7E, src, 0x7F, 0x0000, &end);
  wr16(DP + 0x40, (uint16_t)(rd16(DP + 0x40) + 2));
  if(rd16(DP + 0x40) == 0x017C) wr16(DP + 0x3E, (uint16_t)(rd16(DP + 0x3E) + 1));
  return len;
}

// TG3000_ROUTINE($80:F6AD) title_fade_step
uint16_t title_fade_step(void) {
  const uint16_t n = (uint16_t)(rd16(DP + 0x42) + 1);
  if(n == 0x007F) wr16(DP + 0x3E, (uint16_t)(rd16(DP + 0x3E) + 1));
  wr16(DP + 0x42, n);
  uint16_t level;
  if(n < 0x0020) {
    level = (uint16_t)((n >> 1) + 0x0040);
  } else {
    const uint16_t t = n >= 0x003F ? (uint16_t)(n - 0x003F) : 0;
    level = (uint16_t)((t >> 1) + 0x0020);
    if(level >= 0x0040) level = 0x003F;
  }
  wr16(DP + 0x30, level);
  palette_fade_60(level);
  wr16(DP + 0x36, 0x0800);
  window_curve_build();
  if(rd16(DP + 0x42) != 0x003F) return 0;
  uint16_t end;
  return decompress_near(DP, 0x7E, 0xC730, 0x7F, 0x0000, &end);
}

// TG3000_ROUTINE($80:F5CD) title_frame_begin
uint16_t title_frame_begin(void) {
  wr16(DP + 0x40, 0);
  wr16(DP + 0x3E, (uint16_t)(rd16(DP + 0x3E) + 1));
  wr16(DP + 0x42, 0x0001);
  wr16(DP + 0x1E, 0x003C);
  return title_frame_tail();
}

// TG3000_ROUTINE($8A:C056) title_card_show
uint16_t title_card_show(void) {
  const uint16_t handler = rd16(0x0008);
  wr16(0x0196, 0);
  wr16(0x0198, 0);
  wr16(0x019A, 0);
  clear_dp_scratch();
  wr16(DP + 0x8E, 0);
  video_load_screen_long(tg3000_rom(0x8AC4B0));
  clear_vram();
  menu_gfx_load(DP);
  const uint32_t font = tg3000_rom(0x87F861), card = tg3000_rom(0x87F5BC);
  decompress_to_vram(DP, (uint8_t)(font >> 16), (uint16_t)font, 0x0800);
  text_palettes_load();
  const bool europe = g_release == TG3000_EUROPE;  // eu-1: no Kemco card (its graphic, its sprites)
  if(!europe) decompress_to_vram(DP, (uint8_t)(card >> 16), (uint16_t)card, 0x0000);
  objects_clear_all();
  clear_tilemap_7f();
  wr16(0x0008, tg3000_rom16(0x80FC5F));
  wr16(DP + 0x8E, (uint16_t)(rd16(DP + 0x8E) + 1));
  video_set_bg1_vofs(0xFFBF);
  if(!europe) {
    wr16(DP + 0x42, 0x0058);
    wr16(DP + 0x44, 0x0014);
    sprite_slots_six();
  }
  title_card_text();
  wr16(0x0198, 0x0F00);
  wr16(0x0196, 0x0080);
  uint16_t frame = 0;
  for(int i = 0; i < 0xB4; i++) frame = wait_frames(1);
  wr16(0x0198, 0);
  wr16(0x0196, 0xFFC0);
  while(rd16(0x019A) != 0) platform_wait_vblank();
  wr16(0x0008, handler);
  return frame;
}

// TG3000_ROUTINE($8A:8828) vram_planes_build
void vram_planes_build(void) {
  video_set_vram_address(0x0000);
  dma_stream_setup(0, 0x00, 0x19, 0x7E8633);
  dma_stream_size(0, 0x1200);
  dma_stream_kick(0x01);
  video_set_vram_address(0x1200);
  dma_stream_setup(0, 0x00, 0x19, 0x7E9833);
  dma_stream_size(0, 0x06C0);
  dma_stream_kick(0x01);
  video_set_vram_address(0x0000);
  video_set_vram_increment(0x00);
  dma_stream_setup(0, 0x08, 0x18, 0x8A88DD);  // a fixed source
  dma_stream_size(0, 0x4000);
  dma_stream_kick(0x01);
  for(uint32_t i = 0; i < 6; i++) {
    dma_stream_setup(0, 0x00, 0x18, 0x7E80BA + 15 * i);
    dma_stream_size(0, 0x000F);
    video_set_vram_address((uint16_t)(0x0308 + 0x80 * i));
    dma_stream_kick(0x01);
  }
  video_set_vram_increment(0x80);
}

static uint16_t adc16(uint16_t a, uint16_t b, uint32_t* carry) {
  const uint32_t s = (uint32_t)a + b + *carry;
  *carry = s >> 16;
  return (uint16_t)s;
}

// TG3000_ROUTINE($8A:898F) screen_objects_place
uint16_t screen_objects_place(void) {
  if(rd16(DP + 0x5E) != 0) return rd16(DP + 0x5E);  // never run
  const uint16_t x0 = rd16(DP + 0x3C);
  wr16(DP + 0x3C, (uint16_t)((x0 >> 2) - 0x0100));
  if(!((uint16_t)(rd16(DP + 0x3C) - 0x0120) & 0x8000)) {  // never run
    wr16(DP + 0x3C, x0);
    wr16(DP + 0x5E, (uint16_t)(rd16(DP + 0x5E) + 1));
    objects_scatter_init();
    return (uint16_t)(0xFE84 + 16 * 0x000F);
  }
  uint16_t v = (uint16_t)(rd16(DP + 0x3C) + 0x0030);
  wr16(0x0602, v);
  wr16(0x0606, v);
  v = (uint16_t)(v + 0x0010);
  wr16(0x0604, v);
  wr16(0x0608, v);
  const uint16_t y0 = rd16(DP + 0x3E);
  wr16(DP + 0x3E, (uint16_t)(y0 >> 2));
  v = (uint16_t)(rd16(DP + 0x3E) + 0x0008);
  wr16(0x0702, v);
  wr16(0x0704, v);
  v = (uint16_t)(v + 0x0010);
  wr16(0x0706, v);
  wr16(0x0708, v);
  for(uint16_t x = 0, n = 6; n != 0; n--, x = (uint16_t)(x + 24)) {
    table_062a_fill(x);
    wr16(DP + 0x3E, (uint16_t)(rd16(DP + 0x3E) + 0x0010));
  }
  for(uint32_t x = 0, y = 0x48; y != 0; x += 2, y--) {
    uint16_t kind = rd16(0x8152 + x);  // bank $7E
    if(kind == 4) continue;
    if(y < 0x32) kind |= 0x3000;
    wr16(0x082A + x, kind);
    wr16(0x052A + x, 1);
  }
  wr16(DP + 0x3E, y0);
  wr16(DP + 0x3C, x0);
  uint32_t c = 0;
  v = rd16(0x072A);
  for(int col = 0; col < 3; col++) {
    v = adc16(v, col == 0 ? 0x0010 : 0x0008, &c);
    for(uint32_t k = 0; k < 8; k += 2) wr16(0x0712 + 8 * (uint32_t)col + k, v);
  }
  v = rd16(0x062A);
  for(int row = 0; row < 4; row++) {
    v = adc16(v, row == 0 ? 0x0050 : 0x0008, &c);
    for(uint32_t k = 0; k < 0x18; k += 8) wr16(0x0612 + 2 * (uint32_t)row + k, v);
  }
  return v;
}
static void scene_inc(uint32_t a) { wr16(a, (uint16_t)(rd16(a) + 1)); }
static bool scene_dec(uint32_t a) {  // DEC: true when it reaches 0
  wr16(a, (uint16_t)(rd16(a) - 1));
  return rd16(a) == 0;
}

// $8A:83BA: the 12-word row at $7E:BDF2 + D+$78 into $0812, $0512 = $FFFF
static void scene_row_copy(void) {
  for(uint32_t y = 0, x = rd16(SCENE(0x78)); y != 0x18; y += 2, x += 2) {
    wr16(0x0812 + y, rd16(0xBDF2 + (uint32_t)(uint16_t)x));
    wr16(0x0512 + y, 0xFFFF);
  }
}

// $8A:8524: the 16 objects' three bytes stepped by D+$8A, D+$8A - 1, D+$8A - 2
static void scene_objects_jitter(void) {
  for(int32_t x = 0x1E; x >= 0; x -= 2) {
    const uint16_t j = rd16(SCENE(0x8A));
    wr16(0x0610 + (uint32_t)x, (uint16_t)((rd16(0x0610 + (uint32_t)x) + j) & 0x00FF));
    wr16(0x064C + (uint32_t)x, (uint16_t)((rd16(0x064C + (uint32_t)x) + (uint16_t)(j - 1)) & 0x00FF));
    wr16(0x0688 + (uint32_t)x, (uint16_t)((rd16(0x0688 + (uint32_t)x) + (uint16_t)(j - 2)) & 0x00FF));
  }
}

// $8A:855A: D+$7E = by; 112 words from $0710 moved by it
static void scene_rows_move(uint16_t by) {
  wr16(SCENE(0x7E), by);
  for(int32_t x = 0xDE; x >= 0; x -= 2) wr16(0x0710 + (uint32_t)x, (uint16_t)(rd16(0x0710 + (uint32_t)x) + by));
}

static void scene_slide(void) {
  wr16(SCENE(0x54), 0);
  wr16(SCENE(0x3C), (uint16_t)(rd16(SCENE(0x3C)) + rd16(SCENE(0x56))));
  wr16(SCENE(0x36), (uint16_t)(rd16(SCENE(0x36)) - rd16(SCENE(0x56))));
}

// TG3000_ROUTINE($8A:82C0) scene_step
void scene_step(void) {
  if(rd16(SCENE(0x48)) != 0) {
    wr16(SCENE(0x48), (uint16_t)(rd16(SCENE(0x48)) - 1));
    return;
  }
  switch(rd16(SCENE(0x44))) {
    case 0x82CA:
      scene_slide();
      if(scene_dec(SCENE(0x46))) {
        wr16(SCENE(0x46), 0x0040);
        wr16(SCENE(0x44), 0x82EC);
      }
      (void)scene_lead_sprite_place();
      break;
    case 0x82EC:
      scene_slide();
      scene_inc(SCENE(0x60));
      if(!(rd16(SCENE(0x60)) & 1) && rd16(SCENE(0x56)) != 0) wr16(SCENE(0x56), (uint16_t)(rd16(SCENE(0x56)) - 1));
      (void)scene_lead_sprite_place();
      if(scene_dec(SCENE(0x46))) {
        wr16(SCENE(0x48), 0x0008);
        wr16(SCENE(0x46), 0x0036);
        wr16(SCENE(0x44), 0x833D);
      }
      break;
    case 0x8322:  // never run, from here on
      scene_inc(SCENE(0x58));
      break;
    case 0x833D:
      scene_inc(0x0600);
      if(rd16(0x0600) == 0x006C) wr16(SCENE(0x42), 1);
      if(scene_dec(SCENE(0x46))) {
        wr16(SCENE(0x48), 0x0008);
        wr16(SCENE(0x46), 0);
        wr16(SCENE(0x44), 0x8361);
      }
      break;
    case 0x8361: {
      wr16(SCENE(0x48), 0x0006);
      uint16_t x = rd16(SCENE(0x46));
      wr16(0x0800, rd16(0x8096 + (uint32_t)x));  // bank $7E
      x = (uint16_t)(x + 2);
      if(x == 0x0024) {
        wr16(0x0500, 0);
        wr16(SCENE(0x48), 0x0020);
        wr16(SCENE(0x44), 0x8393);
        wr16(SCENE(0x46), 0x000E);
        wr16(SCENE(0x5A), 1);
        scene_inc(SCENE(0x5C));
      } else wr16(SCENE(0x46), x);
      break;
    }
    case 0x8393:
      scene_inc(SCENE(0x4E));
      if(rd16(SCENE(0x4E)) & 0x0007) break;
      scene_inc(SCENE(0x5C));
      if(scene_dec(SCENE(0x46))) {
        wr16(SCENE(0x44), 0x83D6);
        wr16(SCENE(0x46), 0x005A);
        wr16(SCENE(0x56), 0);
        wr16(SCENE(0x5A), 2);
        wr16(SCENE(0x78), 0);
        scene_row_copy();
      }
      break;
    case 0x83D6: {
      wr16(SCENE(0x38), (uint16_t)(rd16(SCENE(0x38)) + rd16(SCENE(0x56))));
      scene_inc(SCENE(0x60));
      if(!(rd16(SCENE(0x60)) & 0x000F)) scene_inc(SCENE(0x56));
      if(scene_dec(SCENE(0x46))) {
        wr16(SCENE(0x44), 0x8412);
        wr16(SCENE(0x46), 0x0010);
        scene_inc(SCENE(0x54));
      }
      const uint16_t a = (uint16_t)(rd16(SCENE(0x4C)) + 0x0049);  // - $FFB7
      if(!((uint16_t)(a - 0x0015) & 0x8000)) break;
      wr16(SCENE(0x4E), (uint16_t)(a << 3));
      wr16(SCENE(0x78), (uint16_t)((uint16_t)(a << 4) + rd16(SCENE(0x4E))));
      scene_row_copy();
      break;
    }
    case 0x8412:
      scene_inc(0x0160);
      if(rd16(0x0160) & 0x0003) break;
      scene_inc(SCENE(0x74));
      wr16(SCENE(0x76), (uint16_t)(rd16(SCENE(0x76)) - 1));
      if(scene_dec(SCENE(0x46))) {
        wr16(SCENE(0x44), 0x843D);
        wr16(SCENE(0x46), 0x0370);
        wr16(SCENE(0x48), 0x0006);
        wr16(SCENE(0x56), 0);
        wr16(0x050A, 0);
        wr16(0x050C, 0);
      }
      break;
    case 0x843D:
      scene_objects_jitter();
      wr16(SCENE(0x42), 2);
      wr16(SCENE(0x3C), (uint16_t)(rd16(SCENE(0x3C)) + rd16(SCENE(0x56)) + rd16(SCENE(0x56))));
      scene_inc(SCENE(0x60));
      if(!(rd16(SCENE(0x60)) & 1)) {
        uint16_t a = rd16(SCENE(0x56));
        if(a == 0x0063) {
          wr16(SCENE(0x5A), 3);
          scene_inc(SCENE(0x56));
          a = 3;  // the LDA #3 is what the next CMP sees
        }
        if(!((uint16_t)(a - 0x0064) & 0x8000)) {
          wr16(SCENE(0x62), (uint16_t)(rd16(SCENE(0x62)) - 1));
          if(!((uint16_t)(rd16(SCENE(0x34)) - 0x0100) & 0x8000)) wr16(SCENE(0x62), (uint16_t)(rd16(SCENE(0x62)) - 1));
          scene_rows_move(1);
          const uint16_t w = (uint16_t)(rd16(0x2C01) - 4);  // bank $7E
          wr16(0x2C01, w);
          wr16(0x2C04, (uint16_t)(w + 0x0200));
          if((uint16_t)(rd16(SCENE(0x34)) - 0x01E0) & 0x8000) wr16(SCENE(0x34), (uint16_t)(rd16(SCENE(0x34)) + 8));
        }
        if(rd16(SCENE(0x56)) != 0x00AA) scene_inc(SCENE(0x56));
      }
      if(scene_dec(SCENE(0x46))) {
        wr16(SCENE(0x46), 0x0046);
        wr16(SCENE(0x44), 0x856D);
      }
      break;
    case 0x856D: {
      scene_objects_jitter();
      const uint16_t a = rd16(SCENE(0x34));
      if(a == 0 || (a & 0x8000)) {
        wr16(SCENE(0x34), 0);
        wr16(SCENE(0x42), 1);
      } else {
        wr16(SCENE(0x38), (uint16_t)(rd16(SCENE(0x38)) + 2));
        wr16(SCENE(0x36), (uint16_t)(rd16(SCENE(0x36)) + 2));
        scene_rows_move(1);
      }
      if(scene_dec(SCENE(0x46))) wr16(SCENE(0x44), 0x8322);
      else if(rd16(SCENE(0x46)) == 0x0032) {
        wr16(SCENE(0x98), 0);
        wr16(SCENE(0x96), 0xFFC0);
      }
      break;
    }
    default:  // no state the game sets
      break;
  }
}

// TG3000_ROUTINE($8A:891C) title_scene_load
void title_scene_load(void) {
  (void)decompress_to_vram(DP, 0x7E, 0x8256, 0x2000);
  (void)decompress_to_vram(DP, 0x7E, 0xB385, 0x2A00);
  (void)decompress_to_vram(DP, 0x7E, 0x9F07, 0x3000);
  wr16(DP + 0x14, 0x007E);
  upload_vram_now(0x3600, 0x7E, 0xA071, 0x0800);
  wr16(DP + 0x5A, 0);
  wr16(DP + 0x3C, 0);
  wr16(DP + 0x3E, 0x0200);
  (void)screen_objects_place();
  wr16(DP + 0x36, 3);
  wr16(DP + 0x4A, 0);  // 3 / 4
  wr16(DP + 0x38, 0);
  wr16(DP + 0x4C, 0);
  wr16(0x0600, 0xFF36);
  wr16(0x0700, 0x009B);
  wr16(0x0800, 0x0100);
  wr16(0x0500, 1);
}

// $83:F590 / $83:F5EA: D+$4C counts the frames down; at 0, with no sound request queued
// ($0463), D+$4C = $10 and sound_request_cooldown(message)
void scene_timer_ping(uint16_t dp, uint16_t message) {
  const uint32_t at = (uint32_t)dp + 0x4C;
  const uint16_t t = (uint16_t)(rd16(at) - rd16(0x1E9E));
  wr16(at, t);
  if(!(t & 0x8000)) return;
  wr16(at, 0);
  if(rd16(0x0463) & 0x00FF) return;
  wr16(at, 0x0010);
  (void)sound_request_cooldown(dp, message, rd16(0x1EBE), 0);
}

// TG3000_ROUTINE($8A:800B) title_screen (long)
//
// The title screen in three parts, cut at its first two waits (as results_screen): the
// load, the scene (each with a long decompression or two that NMIs land in), the show.
void title_screen(void) {
  title_screen_load();
  title_screen_scene();
  title_screen_show();
}

// (the part up to the first wait: its row is title_screen's entry with endAt $8A:8042)
void title_screen_load(void) {
  wr16(0x0196, 0);
  wr16(0x0198, 0);
  wr16(0x019A, 0);
  video_hdma_enable(0x00);  // (and $420B = 0: no DMA started)
  video_load_screen_long(0x8A9307);
  wr16(0x0008, tg3000_rom16(0x80FBD1));  // the NMI hook
  clear_dp_scratch();
  clear_vram();
  wr16(DP + 0x8C, 0);
  for(int x = 0x1E; x >= 0; x -= 2) wr16((uint16_t)(0x1516 + x), 0);
}

// TG3000_ROUTINE($8A:8042) title_screen_scene
//
// From the first wait: the scene, the mode 7 view, the sprites, the HDMA and the palettes.
void title_screen_scene(void) {
  wait_frames(1);
  track_preview_maybe();
  hdma_gradients_init();
  clear_dp_scratch();
  objects_clear_all();
  vram_planes_build();
  title_scene_load();
  mode7_view(DP);
  oam_from_objects();
  hdma_title_setup();
  wr16(DP + 0x46, 0x0087);
  wr16(DP + 0x44, 0x82CA);
  wr16(DP + 0x56, 0x0008);
  wr16(DP + 0x62, 0xFFFF);
  wr16(0x050A, 0x0001);
  wr16(0x050C, 0x0001);
  scene_step();
  title_view_line_a();
  title_view_line_b();
  title_bob_step();
  title_sprites_place();
  rotation_from_angle();
  title_bg2_scroll();
  scene_objects_place();
  screen_objects_place();
  oam_from_objects();
  wr16(DP + 0x8A, 0x0004);
  dma_hdma_setup(6, 0x43, 0x21, 0x7E2C00);
  dma_hdma_set_indirect_bank(6, 0x7E);
  palettes_load_8a();
}

// TG3000_ROUTINE($8A:80C8) title_screen_show
//
// From the second wait: the screen on, then a frame at a time until D+$58 is set, or D+$8C
// is set with D+$9A at 0. D+$5A (never set in the movies) asks for one of three graphics
// uploads first.
void title_screen_show(void) {
  wait_frames(1);
  video_hdma_enable(0xFE);
  platform_set_interrupts(0x81);
  wr16(DP + 0x98, 0x0F00);
  wr16(DP + 0x96, 0x0080);
  for(;;) {
    fade_out_on_confirm_once();
    wait_frames(1);
    mode7_view(DP);
    const uint16_t ask = rd16(DP + 0x5A);
    if(ask != 0) {
      wr16(DP + 0x14, 0x007E);
      if(ask == 2) upload_vram_now(0x3000, 0x7E, 0xB5D2, 0x0520);
      else if(ask == 3) upload_vram_now(0x2000, 0x7E, 0xBAF2, 0x0280);
      else upload_vram_now(0x3000, 0x7E, 0xA071, 0x1300);
      wr16(DP + 0x5A, 0);
    }
    tile_anim_step();
    wr16(0x0026, (uint16_t)(rd16(0x0026) | 0x0002));
    scene_step();
    title_view_line_a();
    title_view_line_b();
    title_bob_step();
    title_sprites_place();
    rotation_from_angle();
    scene_objects_place();
    screen_objects_place();
    title_bg2_scroll();
    oam_from_objects();
    if(rd16(DP + 0x58) != 0) break;
    if(rd16(DP + 0x8C) != 0 && rd16(DP + 0x9A) == 0) break;
  }
  wait_frames(8);
}

// TG3000_ROUTINE($80:EE56) intro_screen
//
// The intro (the mode 7 zoom to the title), in two parts cut at its first wait: the load,
// then the show.
void intro_screen(void) {
  intro_screen_load();
  intro_screen_show();
}

// (the part up to the first wait: its row is intro_screen's entry with endAt $80:F115)
void intro_screen_load(void) {
  uint16_t end;
  wr16(0x0196, 0);
  wr16(0x0198, 0);
  wr16(0x019A, 0);
  video_load_screen(tg3000_rom(0x80FB5C));
  const uint32_t gfx = tg3000_rom(0x8D8000);
  decompress_to_vram(DP, (uint8_t)(gfx >> 16), (uint16_t)gfx, 0x5010);
  decompress_to_vram(DP, 0x91, 0xAADF, 0x7400);
  decompress_near(DP, 0x91, 0xAB17, 0x7E, 0x2000, &end);
  // the mode 7 graphics: a map's high bytes (the characters) to VRAM from word 0
  const uint16_t len = decompress_near(DP, 0x94, 0x8020, 0x7F, 0x0000, &end);
  video_set_vram_address(0x0000);
  dma_stream_setup(0, 0x02, 0x19, 0x7F0000);
  dma_stream_size(0, len ? len : 0x10000);
  dma_stream_kick(0x01);
  for(uint32_t x = 0; x < 0x8000; x += 2) wr16(0x7F0000 + x, 0);
  // the mode 7 map: eight rows of ten tiles from $7F:4000 (20 bytes a row, one tile in two
  // bytes' low half) into the cleared $7F:0000 map at $7F:050B, a row every 128 bytes; each
  // 16-bit store overlaps the next (DB = $7F)
  decompress_near(DP, 0x90, 0xC343, 0x7F, 0x4000, &end);
  for(uint16_t r = 0, x = 0x050B, y = 0x4000; r < 8; r++, x = (uint16_t)(x + 0x80), y = (uint16_t)(y + 0x14)) {
    for(uint16_t k = 0; k < 10; k++) wr16(0x7F0000 + (uint16_t)(x + k), rd16(0x7F0000 + (uint16_t)(y + 2 * k)));
  }
  wr16(DP + 0x14, 0);  // (its row count)
  video_set_vram_address(0x0000);
  video_set_vram_increment(0x00);
  dma_stream_setup(0, 0x02, 0x18, 0x7F0000);
  dma_stream_size(0, 0x4000);
  dma_stream_kick(0x01);
  video_set_vram_increment(0x80);
  for(uint16_t i = 0; i < 0x0140; i++) video_write_vram_word((uint16_t)(0x4400 + i), 0x00A8);
  for(uint16_t i = 0; i < 0x0008; i++) video_write_vram_word((uint16_t)(0x4540 + i), 0x00FF);
  for(uint16_t x = 0; x < 0x0800; x += 2) wr16(0x7F0000 + x, 0);
  for(uint16_t i = 0; i < 0x0010; i++) video_write_vram_word((uint16_t)(0x5000 + i), 0x0000);
  oam_clear();
  // seven MVNs into bank $81 (the palettes and sprite records at $0500-$05DF)
  static const struct { uint32_t src; uint16_t dst, n; } moves[7] = {
    {0x8C95C3, 0x0600, 0x20}, {0x8984F2, 0x0502, 0x20}, {0x9D9ECA, 0x0540, 0x40}, {0x8F84AE, 0x0520, 0x20},
    {0x8F84CE, 0x0580, 0x20}, {0x8F84EE, 0x05A0, 0x20}, {0x8F850E, 0x05C0, 0x20},
  };
  for(int m = 0; m < 7; m++)
    for(uint16_t i = 0; i < moves[m].n; i++) wr8((uint16_t)(moves[m].dst + i), bus_rd8(tg3000_rom(moves[m].src) + i));
  wr16(0x0500, 0x17E5);
  stars_scatter_8a();  // (the bank $80 copy, stars_scatter)
  const uint32_t text = tg3000_rom(0x81D750);
  type_text_start((uint8_t)(text >> 16), (uint16_t)text, 0x05C4);
  wr16(DP + 0xE5, 0x0080);
  wr16(DP + 0xF9, 0x001C);
  video_set_bg_mode(0x07);
  video_set_m7a(0x0100);
  video_set_m7b(0);
  video_set_m7c(0);
  video_set_m7d(0x0100);
  video_set_m7_select(0xC0);
  stars_draw(0x0000, 0x0040);
  oam_finish_0b00_near(DP);
  wr16(0x0026, (uint16_t)(rd16(0x0026) | 0x0003));
  // six HDMA channels from bank $81: 1-4 by tables, 4 indirect (bank $81), 6 and 7 from the
  // WRAM lists at $0D40 and $0D00 (each first count cleared)
  dma_hdma_setup(1, 0x00, 0x05, tg3000_rom(0x81D712));
  dma_hdma_setup(2, 0x01, 0x2C, tg3000_rom(0x81D72E));
  dma_hdma_setup(3, 0x00, 0x0B, tg3000_rom(0x81D720));
  dma_hdma_setup(4, 0x42, 0x10, tg3000_rom(0x81D738));
  dma_hdma_set_indirect_bank(4, 0x81);
  dma_hdma_setup(7, 0x01, 0x26, 0x810D00);
  wr16(0x0D00, 0);
  dma_hdma_setup(6, 0x01, 0x28, 0x810D40);
  wr16(0x0D40, 0);
  video_hdma_enable(0xDE);
  wr16(DP + 0x3E, 0);
  wr16(DP + 0x7A, 0x27FF);
  wr16(DP + 0x7C, 0);
  wr16(DP + 0x80, 0);
  wr16(DP + 0x82, 0);
  wr16(DP + 0x86, 0x4000);
  wr16(DP + 0x7E, 0x001B);
  wr16(DP + 0x3C, 0xC000);
  wr16(DP + 0x3A, 0x1C00);
  wr16(DP + 0x38, 0x0800);
  wr16(DP + 0x36, 0x0100);
  wr16(DP + 0x34, 0);
  wr16(DP + 0x32, 0);
  zoom_line_tables_build();
  wr16(DP + 0x30, 0);
  wr16(0x0198, 0x0F00);
  wr16(0x0196, 0x0080);
  wr16(0x000E, 0);
  wr16(0x0012, 0);
  wr16(DP + 0x40, 0);
  wr16(DP + 0x7C, 0x0200);
  wr16(DP + 0x86, 0);
  wr16(DP + 0x3A, 0);
  wr16(0x0026, (uint16_t)(rd16(0x0026) | 0x0004));
}

// One step of the intro, by D+$3E ($80:F1E3's table): the zoom, the stars, the slices of
// the title graphic, the title frames and the fade. Returns its carry (set: no stars this
// frame). `carry` is the one before the call (the ASL of D+$3E), which the empty steps leave.
static bool intro_step(uint16_t step, bool carry) {
  bool done;
  if(step >= 8 && step <= 23) {
    upload_slice(step - 8);
    return false;
  }
  switch(step) {
    case 0: mode7_zoom_step(DP); return false;
    case 1: title_stars_spread(carry); return false;
    case 2: title_zoom_pan(&done); return false;
    case 3: title_zoom_cycle(); return false;
    case 4: title_zoom_settle(); return false;
    case 5: intro_upload_part_a(); return false;
    case 6: intro_upload_part_b(); return false;
    case 7: title_mode7_setup(); return false;
    case 24: title_zoom_drop(); return false;
    case 26: title_zoom_count(); return false;
    case 27: title_frame_begin(); return true;
    case 28: title_frame_step(); return true;
    case 29: title_fade_step(); return true;
    case 31: title_scroll_start(); return carry;
    default: return carry;  // 25, 30, 32: empty_80F225 (past 32: never run)
  }
}

// TG3000_ROUTINE($80:F115) intro_screen_show
//
// From the first wait: a frame at a time, the mode 7 map to VRAM $4000, the background
// colour by D+$30, the BG2 scroll, the HDMA lists by D+$36, one intro step, the stars, the
// typed text; a button (B, Y, A or X on either pad) starts the fade out; until the fade is
// done. Returns whether $0026 bit 2 was still set at the end (the TRB's Z clear).
bool intro_screen_show(void) {
  for(;;) {
    wait_frames(1);
    video_upload_vram(0x4000, 0x7F0000, 0x0800);
    video_set_color(0x00, bus_rd16(tg3000_rom(0x81D9AC) + (uint32_t)(uint16_t)(rd16(DP + 0x30) * 2)));
    video_set_bg2_vofs(rd16(DP + 0x82));
    const uint16_t lists = (uint16_t)(rd16(DP + 0x36) + 0x0D00);
    dma_hdma_set_table(7, lists);
    dma_hdma_set_table(6, (uint16_t)(lists + 0x0040));
    wr16(DP + 0x84, rd16(DP + 0x82));
    const uint16_t step = rd16(DP + 0x3E);
    if(!intro_step(step, (step & 0x8000) != 0)) {
      stars_draw(rd16(DP + 0x7C), (uint16_t)(rd16(DP + 0x86) >> 8));
      oam_finish_0b00_near(DP);
      wr16(0x0026, (uint16_t)(rd16(0x0026) | 0x0002));
    }
    text_type_step(DP);
    uint16_t a = (uint16_t)(rd16(DP + 0xF6) - 3);
    if(a & 0x8000) a = 0;
    wr16(DP + 0x82, (uint16_t)((uint16_t)(a << 3) + 0xFFFF));
    if(rd16(DP + 0xF8) & 0x0001) {
      wr16(DP + 0xF8, (uint16_t)(rd16(DP + 0xF8) & ~0x0001));
      wr16(DP + 0x3E, (uint16_t)(rd16(DP + 0x3E) + 1));
    }
    bool press = (rd16(0x000E) & 0xC0C0) != 0;
    wr16(0x000E, (uint16_t)(rd16(0x000E) & ~0xC0C0));
    if(!press) {
      press = (rd16(0x0012) & 0xC0C0) != 0;
      wr16(0x0012, (uint16_t)(rd16(0x0012) & ~0xC0C0));
    }
    if(press) {
      wr16(0x0198, 0);
      wr16(0x0196, 0xFF80);
      sfx_confirm();
    }
    pads_read_long();  // (with D = 0)
    if(rd16(0x019A) == 0) break;
  }
  const bool set = (rd16(0x0026) & 0x0004) != 0;
  wr16(0x0026, (uint16_t)(rd16(0x0026) & ~0x0004));
  return set;
}

// TG3000_ROUTINE($80:FBA5) title_screen_run (long)
//
// The title screen from bank $80: the track in $1536, the title graphics decompressed from
// $9A:EB44 to $7E:8000 (with DB = $8A, D = $0100), the screen, then HDMA off. Its prologue
// and epilogue are rows of their own around the JSL.
void title_screen_run(uint16_t track) {
  title_screen_run_open(track);
  title_screen();
  title_screen_run_close();
}
void title_screen_run_open(uint16_t track) {
  wr16(0x1536, track);
  uint16_t end;
  decompress(DP, 0x9A, 0xEB44, 0x7E, 0x8000, &end);
}
// TG3000_ROUTINE($80:FBC5) title_screen_run_close
void title_screen_run_close(void) {
  video_hdma_enable(0x00);  // (and $420B = 0: no DMA)
}
