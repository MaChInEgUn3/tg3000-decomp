// SPDX-License-Identifier: GPL-3.0-or-later
// The one-player race: its loop and frame, the cars, the player's controls, the HUD and the sprites (split from misc.c, two-race-89).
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

// TG3000_ROUTINE($81:F251) cars_order_nop
void cars_order_nop(void) {}

// TG3000_ROUTINE($81:F1FC) cars_order_relink
uint16_t cars_order_relink(void) {
  uint16_t index = rd16(ORDER_LIST);
  for(uint16_t i = 0; i < 0x26; i += 2) {
    uint16_t value = rd16(ORDER_LIST + 2 + i);
    wr16(ORDER_NEXT + index, value);
    index = value;
  }
  uint16_t first = rd16(ORDER_LIST);
  wr16(ORDER_NEXT + rd16(ORDER_LAST), first);
  return first;
}

// TG3000_ROUTINE($8A:A216) sprite_frame_column
void sprite_frame_column(uint16_t entry) {
  uint16_t slot = take_slot(DP + 0x8C);
  wr16(0x0500 + slot, 0xFFFF);
  wr16(0x0600 + slot, rd16(0x0D60 + entry));
  wr16(0x0700 + slot, rd16(0x0D68 + entry));
  wr16(0x0800 + slot, 0x3002);
  slot = take_slot(DP + 0x8C);
  wr16(0x0500 + slot, 0xFFFF);
  wr16(0x0600 + slot, rd16(0x0D60 + entry));
  wr16(0x0700 + slot, (uint16_t)(rd16(0x0D68 + entry) + 2 * rd16(DP + 0x4C)));
  wr16(0x0800 + slot, 0xB002);
  wr16(0x0D60 + entry, (uint16_t)(rd16(0x0D60 + entry) + 8));
}

// TG3000_ROUTINE($8A:A264) step_toward: $0D80,x towards $0D88,x
// TG3000_ROUTINE($8A:A27D) step_toward: $0D70,x towards $0D78,x
// TG3000_ROUTINE($8A:A296) step_toward: $0D68,x towards $0D90,x
uint16_t step_toward(uint16_t value, uint16_t target, uint16_t steps, uint16_t* last_diff) {
  for(;;) {
    uint16_t diff = (uint16_t)(rd16(target) - rd16(value));
    *last_diff = diff;
    if(diff == 0) return steps;
    wr16(value, (uint16_t)(rd16(value) + ((int16_t)diff < 0 ? -1 : 1)));
    if(--steps == 0) return 0;
  }
}

// One piece of a sprite frame: a slot from take_slot with tile/attributes `tile` at
// (`x`, `y`), $0500 = $FFFF.
static void frame_piece(uint16_t tile, uint16_t x, uint16_t y) {
  uint16_t slot = take_slot(DP + 0x8C);
  wr16(0x0500 + slot, 0xFFFF);
  wr16(0x0800 + slot, tile);
  wr16(0x0600 + slot, x);
  wr16(0x0700 + slot, y);
}

// TG3000_ROUTINE($8A:A0F9) sprite_frame
void sprite_frame(uint16_t entry) {
  uint16_t diff;
  step_toward(0x0D70 + entry, 0x0D78 + entry, rd16(DP + 0x7E), &diff);
  step_toward(0x0D68 + entry, 0x0D90 + entry, rd16(DP + 0x7C), &diff);
  step_toward(0x0D80 + entry, 0x0D88 + entry, rd16(DP + 0x7A), &diff);
  uint16_t x = rd16(0x0D60 + entry), y = rd16(0x0D68 + entry), width = rd16(0x0D70 + entry);
  uint16_t row = rd16(DP + 0x4C);
  wr16(DP + 0x48, width >> 1);
  uint16_t left = (uint16_t)(x - (width >> 1) + rd16(0x0D80 + entry));
  wr16(0x0D60 + entry, left);
  frame_piece(0x3000, left, y);  // left column: corner, side, corner flipped vertically
  frame_piece(0x3001, left, (uint16_t)(y + row));
  frame_piece(0xB000, left, (uint16_t)(y + 2 * row));
  wr16(0x0D60 + entry, (uint16_t)(left + 8));
  while(rd16(0x0D70 + entry) >= 8) {  // middle columns, 8 pixels each
    wr16(0x0D70 + entry, (uint16_t)(rd16(0x0D70 + entry) - 8));
    sprite_frame_column(entry);
  }
  uint16_t right = (uint16_t)(rd16(0x0D70 + entry) + rd16(0x0D60 + entry) - 8);
  wr16(0x0D60 + entry, right);
  frame_piece(0x7000, right, y);  // right column: the left one flipped horizontally
  frame_piece(0x7001, right, (uint16_t)(y + row));
  frame_piece(0xF000, right, (uint16_t)(y + 2 * row));
  wr16(0x0D70 + entry, width);
  wr16(0x0D68 + entry, y);
  wr16(0x0D60 + entry, x);
}

// TG3000_ROUTINE($8A:8F02) clear_sprites (long call)
void clear_sprites(void) {
  for(uint16_t i = 0; i < 0x200; i += 4) wr16(0x0900 + i, 0xE000);
}

// TG3000_ROUTINE($83:EA9B) car_handling_load
uint16_t car_handling_load(uint16_t i) {
  wr16(0x1EA2, rom16(tg3000_rom(0x86DB47) + i));
  wr16(0x1EA4, rom16(tg3000_rom(0x86DB99) + i));
  wr16(0x1EA6, rom16(tg3000_rom(0x86DBEB) + i));
  wr16(0x1EAA, rom16(tg3000_rom(0x86DC3D) + i));
  wr16(0x1EAC, rom16(tg3000_rom(0x86DC8F) + i));
  uint16_t first = rom16(tg3000_rom(0x86DAF5) + i);
  wr16(0x1EA0, first);
  return first;
}

// TG3000_ROUTINE($8A:8EEF) objects_clear_all (long call)
void objects_clear_all(void) {
  wr16(DP + 0x30, 0);
  for(uint16_t i = 0; i < 0x100; i += 2) wr16(0x0500 + i, 0);
  clear_sprites();
}

// The high word of start + (end - start) * 2 * frac / 65536 (a DSP-4 multiply whose low
// word the original skips by writing to the chip).
static uint16_t lerp(uint16_t start, uint16_t end, uint16_t frac) {
  uint16_t span = (uint16_t)((uint16_t)(end - start) << 1);
  uint16_t high = (uint16_t)((uint32_t)dsp4_multiply((int16_t)frac, (int16_t)span) >> 16);
  return (uint16_t)(start + high);
}

// TG3000_ROUTINE($82:AB3F) car_screen_xy
uint16_t car_screen_xy(uint16_t x, uint16_t y) {
  uint16_t frac = (uint16_t)((rd16(0xFAB4 + (uint32_t)x) & 0xFF00) >> 1);  // the byte $FAB5,x / 256, as 1.15
  wr16(DP + 0x14, frac);
  uint16_t a = lerp(rd16(0x34EC + (uint32_t)y), rd16(0x34EE + (uint32_t)y), frac);
  wr16(DP + 0x16, (uint16_t)(a - rd16(0xFABB + (uint32_t)x)));
  uint16_t b = lerp(rd16(0x36EC + (uint32_t)y), rd16(0x36EE + (uint32_t)y), frac);
  wr16(DP + 0x18, (uint16_t)(b - 0x0C));
  return rd16(DP + 0x18);
}

// Move `cur` towards `target` by at most `step`; "past the target" is judged by the sign of
// each difference (BMI/BPL), as the original does.
static uint16_t approach(uint16_t cur, uint16_t target, uint16_t step) {
  if((uint16_t)(target - cur) & 0x8000) {
    uint16_t t = (uint16_t)(cur - step);
    return ((uint16_t)(t - target) & 0x8000) ? target : t;
  }
  uint16_t t = (uint16_t)(cur + step);
  return ((uint16_t)(t - target) & 0x8000) ? t : target;
}

// TG3000_ROUTINE($82:A9B7) target_marker_track
uint16_t target_marker_track(void) {
  if(rd16(0x0281) & 0x8000) {
    wr16(DP + 0x18, 0xFFD0);
    wr16(DP + 0x16, 0);
  } else {
    car_screen_xy(rd16(0x0281), rd16(0x0283));
    int16_t scale = (int16_t)rd16(0x0293);
    uint16_t h1 = (uint16_t)((uint32_t)dsp4_multiply((int16_t)(rd16(DP + 0x16) << 1), scale) >> 16);
    wr16(DP + 0x16, (uint16_t)-h1);
    uint16_t h2 = (uint16_t)((uint32_t)dsp4_multiply((int16_t)(rd16(DP + 0x18) << 1), scale) >> 16);
    wr16(DP + 0x18, (uint16_t)(h2 - 0x33));
  }
  uint16_t step = (uint16_t)(rd16(0x1E9E) << 2);
  wr16(0x028B, approach(rd16(0x028B), rd16(DP + 0x16), step));
  wr16(0x028D, approach(rd16(0x028D), rd16(DP + 0x18), step));
  return rd16(0x028D);
}

// map-fw-16: target_marker_track for mode 1's second car (its record's $0334/$0336/$0346 and $033E/$0340)
// TG3000_ROUTINE($82:AA7B) target_marker_track_view2
uint16_t target_marker_track_view2(void) {
  if(rd16(0x0334) & 0x8000) {
    wr16(DP + 0x18, 0xFFD0);
    wr16(DP + 0x16, 0);
  } else {
    car_screen_xy(rd16(0x0334), rd16(0x0336));
    int16_t scale = (int16_t)rd16(0x0346);
    uint16_t h1 = (uint16_t)((uint32_t)dsp4_multiply((int16_t)(rd16(DP + 0x16) << 1), scale) >> 16);
    wr16(DP + 0x16, (uint16_t)-h1);
    uint16_t h2 = (uint16_t)((uint32_t)dsp4_multiply((int16_t)(rd16(DP + 0x18) << 1), scale) >> 16);
    wr16(DP + 0x18, (uint16_t)(h2 - 0x33));
  }
  uint16_t step = (uint16_t)(rd16(0x1E9E) << 2);
  wr16(0x033E, approach(rd16(0x033E), rd16(DP + 0x16), step));
  wr16(0x0340, approach(rd16(0x0340), rd16(DP + 0x18), step));
  return rd16(0x0340);
}

// v unless v - $3000 is non-negative (by sign, as the original's BMI), then $3000.
static uint16_t cap_3000(uint16_t v) { return ((uint16_t)(v - 0x3000) & 0x8000) ? v : 0x3000; }

// TG3000_ROUTINE($82:AC52) engine_sound_update
void engine_sound_update(void) {
  uint32_t p = (uint32_t)dsp4_multiply((int16_t)rd16(0x0213), 0x0300);
  wr16(DP + 0x14, (uint16_t)((p >> 8) & 0xFF));  // scratch: the product's byte 1
  wr16(0x4E2D, cap_3000((uint16_t)((uint16_t)(p >> 8) - 0x0B00)));  // bits 8-23 of the product
  uint16_t flags = rd16(0x0244);
  if(!(flags & 1)) return;
  // the high word of the 32-bit difference $7E:FAB4/$FAB6 - $0224/$0226, at least 0
  uint32_t a = ((uint32_t)rd16(0xFAB6) << 16) | rd16(0xFAB4), b = ((uint32_t)rd16(0x0226) << 16) | rd16(0x0224);
  uint16_t far = (uint16_t)((a - b) >> 16);
  if(far & 0x8000) far = 0;
  wr16(DP + 0x14, (uint16_t)(far << 1));
  uint16_t near = (uint16_t)(0xB0 - (uint16_t)(far << 1));
  if(near & 0x8000) near = 0;
  wr16(0x4E35, (uint16_t)(near & 0xF8));
  if(!(flags & 4)) return;
  uint16_t w = (uint16_t)(rd16(0x4E2D) + 0x0B00);
  if(w & 0x8000) w = 0;
  uint16_t d = (uint16_t)(rd16(0xFAB6) - rd16(0x0226));
  if(d & 0x8000) d = 0;
  d = (uint16_t)(d + 0x10);
  if(d >= 0xD0) d = 0xD0;
  uint16_t q = (uint16_t)(w / (uint8_t)d);  // the CPU's 16 / 8 divider
  wr16(0x4E2D, cap_3000((uint16_t)((uint16_t)(q << 4) - 0x0B00)));
}

// TG3000_ROUTINE($80:83E8) oam_clear
void oam_clear(void) {
  for(uint16_t x = 0x0200; x != 0; x = (uint16_t)(x - 2)) wr16(0x08FE + x, 0xE0E0);
  wr16(0x0172, 0);
  wr16(0x0174, 0);
}

// TG3000_ROUTINE($80:FBD8) oam_clear_long
void oam_clear_long(void) { oam_clear(); }

// TG3000_ROUTINE($82:AD12) sound_request
void sound_request(uint16_t a, uint16_t x) {
  if(rd16(0x047C) & 0x8000) return;
  wr16(0x0466, 0);
  wr16(0x0465, x);
  wr16(0x0463, a);
}

void object_flags_41(uint16_t x, uint16_t set_at) {
  wr16((uint16_t)(0x1516 + x), (uint16_t)(rd16((uint16_t)(0x1516 + x)) & 0xFFBE));
  wr16((uint16_t)(set_at + x), (uint16_t)(rd16((uint16_t)(set_at + x)) | 0x0041));
  wr16(DP + 0x64, 0);
  wr16(DP + 0x66, 0);
  wr16(DP + 0x6E, 0);
  menu_sfx_click();
}

static uint16_t divide16by8(uint16_t dividend, uint8_t divisor) {  // the CPU divider
  return divisor ? (uint16_t)(dividend / divisor) : 0xFFFF;
}

// TG3000_ROUTINE($80:D6F3) velocity_toward_target
//
// Its four negations ($80:D700, $80:D712, $80:D767, $80:D773) run in no recorded movie;
// they are checked by the fuzz.
uint16_t velocity_toward_target(uint16_t target) {
  wr16(DP + 0x26, target);
  uint16_t dx = (uint16_t)(((target & 0xFF) << 8) - rd16(DP + 0x34));
  wr16(DP + 0x16, dx);
  uint16_t ax = (dx & 0x8000) ? (uint16_t)-dx : dx;
  wr16(DP + 0x14, ax);
  uint16_t dy = (uint16_t)((target & 0xFF00) - rd16(DP + 0x36));
  wr16(DP + 0x18, dy);
  uint16_t ay = (dy & 0x8000) ? (uint16_t)-dy : dy;
  if(!((uint16_t)(ay - ax) & 0x8000)) {  // CMP + BMI: the sign of the difference
    uint8_t d = (uint8_t)(ay >> 8);
    wr16(DP + 0x26, d);
    wr16(DP + 0x38, divide16by8(ax & 0xFF00, d));
    wr16(DP + 0x3A, 0x0100);
  } else {
    uint8_t d = (uint8_t)(ax >> 8);
    wr16(DP + 0x26, d);
    wr16(DP + 0x3A, divide16by8(ay, d));
    wr16(DP + 0x38, 0x0100);
  }
  if(dx & 0x8000) wr16(DP + 0x38, (uint16_t)-rd16(DP + 0x38));
  uint16_t a = dy;
  if(dy & 0x8000) {
    a = (uint16_t)-rd16(DP + 0x3A);
    wr16(DP + 0x3A, a);
  }
  wr8(DP + 0x34, (uint8_t)a);
  wr8(DP + 0x36, (uint8_t)a);
  return a;
}

static uint64_t race_total(uint16_t car) {
  return (uint64_t)rd16(0x69E1 + (uint32_t)car) << 32 | (uint64_t)rd16(0x69B9 + (uint32_t)car) << 16 |
         rd16(0x6991 + (uint32_t)car);
}

// TG3000_ROUTINE($85:A066) race_order_sort (long)
uint16_t race_order_sort(uint16_t* x, uint16_t* y) {
  for(uint32_t i = 0; i < 20; i++) wr16(RACE_ORDER + 2 * i, (uint16_t)(2 * i));
  for(wr16(DP + 0x14, 0x0026); rd16(DP + 0x14) != 0; wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) - 2))) {
    for(wr16(DP + 0x16, 0); rd16(DP + 0x16) != rd16(DP + 0x14); wr16(DP + 0x16, (uint16_t)(rd16(DP + 0x16) + 2))) {
      const uint32_t at = RACE_ORDER + rd16(DP + 0x16);
      uint16_t a = rd16(at), b = rd16(at + 2);
      if(race_total(a) < race_total(b)) {  // the higher total first
        wr16(at, b);
        wr16(at + 2, a);
      }
    }
  }
  for(uint32_t i = 0; i < 20; i++) {
    uint16_t car = rd16(RACE_ORDER + 2 * i);
    if(rd16(0x6A09 + (uint32_t)car) & 0x0004) continue;
    uint16_t n = rd16(0x6A31);
    wr8(0x0446 + (uint32_t)n, (uint8_t)(car >> 1));
    wr16(0x6A31, (uint16_t)(n + 1));
  }
  wr16(0x03A8, 0xFFFF);
  wr16(0x03D7, 0xFFFF);
  uint16_t place = 0, left = 10, both;
  do {
    uint8_t car = rd8(0x0446 + (uint32_t)place);
    if(car == 0) wr16(0x03A8, place);
    else if(car == 1) wr16(0x03D7, place);
    place++;
    both = (uint16_t)(rd16(0x03A8) | rd16(0x03D7));
    if(!(both & 0x8000)) break;
  } while(--left);
  *x = place;
  *y = left;
  return both;
}

// TG3000_ROUTINE($80:D6A0) steer_state_init
void steer_state_init(void) {
  static const uint8_t cleared[] = {0x28, 0x34, 0x36, 0x24, 0x1E, 0x2C};
  for(unsigned i = 0; i < sizeof cleared; i++) wr16(DP + cleared[i], 0);
  wr16(DP + 0x30, 0x0028);
  wr16(DP + 0x32, 0x04B0);
  wr16(DP + 0x38, 0);
  wr16(DP + 0x3A, 0);
  wr16(DP + 0x3C, 0x0050);
  uint16_t at = rd16(0x0804);
  wr16(DP + 0x2A, at);
  wr16(DP + 0x2E, at);
  uint16_t a = at < 0x0080 ? 0 : (uint16_t)(at - 0x0080);
  if(a >= 0x0100) a = 0x0100;  // never run
  a = (uint16_t)(a - a % 3);   // the CPU's 16 / 8 divider's remainder
  wr16(DP + 0x22, a);
  wr16(DP + 0x20, a);
}

// TG3000_ROUTINE($82:ECEA) race_clear_0242_0208
void race_clear_0242_0208(void) {
  wr16(0x0242, 0);
  wr16(0x0208, 0);
}

// a countdown step passed: its value had reached `mark` (signed) and now has not
static bool countdown_passed(uint16_t before, uint16_t after, uint16_t mark) {
  return !((uint16_t)(before - mark) & 0x8000) && ((uint16_t)(after - mark) & 0x8000);
}

// TG3000_ROUTINE($82:AB9D) race_countdown
void race_countdown(void) {
  uint16_t count = rd16(0x1ECE);
  if(count & 0x8000) {
    if(rd16(0x047C) & 0x8000) return;
    wr16(0x0233, 0x003D);
    wr16(0x02E6, 0x003E);
    if((rd16(0x03DC) & 0x00F0) != 0x0030) wr16(0x02E6, 0x0045);
    return;
  }
  if(count == 0) return;
  uint16_t left = (uint16_t)(count - rd16(0x1E9E));
  if(left & 0x8000) left = 0;
  wr16(0x1ECE, left);
  wr16(DP + 0x14, 0x001E);
  uint16_t light = 0;
  if(countdown_passed(count, left, 0x00D2)) light = 2;
  if(countdown_passed(count, left, 0x008C)) light = 3;
  if(countdown_passed(count, left, 0x0046)) light = 4;
  if(countdown_passed(count, left, 0x0002)) {  // GO
    wr16(DP + 0x14, 0x0022);
    wr16(0x1ECE, 1);
    static const uint16_t flags[] = {0x0244, 0x02F7, 0x02A6, 0x0359};
    for(int i = 0; i < 4; i++) wr16(flags[i], (uint16_t)(rd16(flags[i]) | 0x0008));
    light = 5;
  }
  wr16(0x0233, light);
  wr16(0x02E6, light);
  wr16(0x0295, light);
  wr16(0x0348, light);
  if(light == 0) return;
  uint16_t volume = rd16(DP + 0x14);
  sound_request((uint16_t)(volume | 0xFF00), (uint16_t)(0x2000 | (volume >> 8)));
}

// TG3000_ROUTINE($82:ECF1) race_scroll_commit
uint16_t race_scroll_commit(void) {
  wr16(0x1EEE, 0);
  wr16(0x1EF0, 0);
  uint32_t total = ((uint32_t)rd16(0x1EF6) << 16 | rd16(0x1EF4)) + ((uint32_t)rd16(0x0206) << 16 | rd16(0x0204));
  wr16(0x0200, rd16(0x0204));
  wr16(0x0202, rd16(0x0206));
  wr16(0x1EF4, (uint16_t)total);
  wr16(0x1EF6, (uint16_t)(total >> 16));
  wr16(0x020A, 0);
  wr16(0x020C, 0);
  return (uint16_t)(total >> 16);
}

// TG3000_ROUTINE($83:F9D1) car_lap_check
void car_lap_check(uint16_t dp) {
  if(rd16(dp + 0x26) < rd16(0x019A)) return;
  wr16(dp + 0x35, (uint16_t)(rd16(dp + 0x35) + 1));
  if(rd16(dp + 0x35) == 0) return;
  uint16_t left = (uint16_t)(rd16(0x1F06) - rd16(dp + 0x35));
  if(left != 0) {
    wr16(dp + 0x33, (uint16_t)(left + 9));
    return;
  }
  if(rd16(dp + 0x31) != 0) wr16(dp + 0x7C, (uint16_t)(rd16(dp + 0x7C) | 0x0001));
  const uint32_t mark = 0xFADE + (uint32_t)rd16(0x1EBA);
  wr16(mark, (uint16_t)(rd16(mark) | 0x0004));
  wr16(dp + 0x44, (uint16_t)(rd16(dp + 0x44) | 0x0001));
  wr16(dp + 0x25, 0);
  wr16(dp + 0x26, rd16(0x019A));
  uint16_t x = rd16(0x1F08);
  wr16(0x0446 + (uint32_t)x, rd16(0x1ECA));
  wr16(dp + 0x33, (uint16_t)(x + 0x12));
  wr16(0x1F08, (uint16_t)(x + 1));
  wr16(dp + 0x44, (uint16_t)((rd16(dp + 0x44) | 0x0004) & ~0x0008));
}

// TG3000_ROUTINE($82:DA46) clc_82DA46
void clc_82DA46(void) {}

// A message `message` replaces the one at `slot` when its priority ($83:A0A4 + 2 * message)
// is at least the current one's.
static void message_request(uint32_t slot, uint16_t message) {
  uint16_t current = rom16(0x83A0A4 + (uint32_t)(uint16_t)(rd16(slot) << 1));
  if(current <= rom16(0x83A0A4 + (uint32_t)(uint16_t)(message << 1))) wr16(slot, message);
}

// TG3000_ROUTINE($83:FEBD) car_message_request
void car_message_request(uint16_t dp, uint16_t message) { message_request((uint16_t)(dp + 0x33), message); }

// TG3000_ROUTINE($82:9BC9) race_message_request_0233
void race_message_request_0233(uint16_t message) { message_request(0x0233, message); }

// TG3000_ROUTINE($82:9BE5) race_message_request_02e6
void race_message_request_02e6(uint16_t message) { message_request(0x02E6, message); }

// TG3000_ROUTINE($82:9C01) race_message_request_0295
// (the third and fourth cars' slots: only the VS race runs them)
void race_message_request_0295(uint16_t message) { message_request(0x0295, message); }

// TG3000_ROUTINE($82:9C1D) race_message_request_0348
void race_message_request_0348(uint16_t message) { message_request(0x0348, message); }

// TG3000_ROUTINE($83:FD3C) car_clear_53
void car_clear_53(uint16_t dp) { wr8(dp + 0x53, 0); }

// TG3000_ROUTINE($80:E8B5) block_copy_7f2000
void block_copy_7f2000(uint16_t dp, uint16_t* x, uint16_t* y) {
  // DB-relative reads ($D419,Y with DB = $81): past $81:FFFF they reach bank $82
  wr16(dp + 0x14, bus_rd16((tg3000_rom(0x81D419) + (uint32_t)*y) & 0xFFFFFF));
  *y = (uint16_t)(*y + 2);
  do {  // the count is an 8-bit DEC
    wr8(0x12000 + (uint32_t)*x, bus_rd8((tg3000_rom(0x81D419) + (uint32_t)*y) & 0xFFFFFF));
    *x = (uint16_t)(*x + 1);
    *y = (uint16_t)(*y + 1);
    wr8(dp + 0x14, (uint8_t)(rd8(dp + 0x14) - 1));
  } while(rd8(dp + 0x14) != 0);
}

// TG3000_ROUTINE($83:FD26) car_set_53 (value 1)
// TG3000_ROUTINE($83:FD31) car_set_53 (value 2)
// TG3000_ROUTINE($83:FD45) car_set_53 (their shared tail: D+$53 as set)
void car_set_53(uint16_t dp, uint8_t value) {
  wr8(dp + 0x53, value);
  const uint32_t x = rd16(0x011A);
  wr16(dp + 0xB1, (uint16_t)(rd8(0x8CB3 + x) | rd8(0x8CB5 + x) << 8));
}

static void race_section_seek(uint16_t position, uint16_t offset) {
  for(;;) {
    uint16_t pos = rd16(position);
    uint16_t entry = bus_rd16(0x840000 + (uint32_t)(uint16_t)(rd16(DP + 0x9C) + rd16(DP + offset)));
    if(pos < entry || (uint16_t)(pos - entry) < 0x0040) return;
    wr16(DP + offset, (uint16_t)(rd16(DP + offset) + 0x0014));
  }
}

// TG3000_ROUTINE($85:9D39) race_section_seek_1
void race_section_seek_1(void) { race_section_seek(0x023E, 0xA2); }

// TG3000_ROUTINE($85:9D5A) race_section_seek_2
void race_section_seek_2(void) { race_section_seek(0x02F1, 0xA6); }

// TG3000_ROUTINE($8A:C19C) sprite_slots_six
void sprite_slots_six(void) {
  for(uint32_t x = 0; x < 0x0C; x += 2) {
    wr16(0x0800 + x, (uint16_t)(rom16(tg3000_rom(0x8AC443) + x) | 0x2000));
    wr16(0x0600 + x, rd16(DP + 0x42));
    wr16(DP + 0x42, (uint16_t)(rd16(DP + 0x42) + 0x0010));
    wr16(0x0700 + x, rd16(DP + 0x44));
    wr16(0x0500 + x, 0x0001);
  }
}

// A car's progress: the words at $7E:FAB5, $FAB7 and $FAD3 + `x`, low to high.
static uint64_t car_progress(uint16_t x) {
  return (uint64_t)rd16(0xFAB5 + (uint32_t)x) | (uint64_t)rd16(0xFAB7 + (uint32_t)x) << 16 |
         (uint64_t)rd16(0xFAD3 + (uint32_t)x) << 32;
}

// TG3000_ROUTINE($82:AD2C) race_positions_update
void race_positions_update(void) {
  wr16(0x0142, 0);
  wr16(0x0144, 0);
  const uint64_t p1 = car_progress(0x0000), p2 = car_progress(0x0035);
  for(uint16_t car = 0, x = 0; car < 20; car++, x = (uint16_t)(x + 0x35)) {
    const uint64_t v = car_progress(x);
    if(!(((v - p1) >> 47) & 1)) wr16(0x0142, (uint16_t)(rd16(0x0142) + 1));
    if(!(((v - p2) >> 47) & 1)) wr16(0x0144, (uint16_t)(rd16(0x0144) + 1));
  }
  if(rd16(0x0142) != rd16(0x1ED2)) {
    wr16(0x1ED2, rd16(0x0142));
    race_message_request_0233((uint16_t)(rd16(0x0142) + 0x25));
  }
  if(rd16(0x0144) != rd16(0x1ED4)) {
    wr16(0x1ED4, rd16(0x0144));
    race_message_request_02e6((uint16_t)(rd16(0x0144) + 0x25));
  }
}

// The band merge's two views (vs-race-10): the one-player race and the VS race's first pair
// use the first, the VS race's second pair the second.
typedef struct {
  uint16_t aAt, bAt;       // the lists' start indices
  uint32_t aList, bList;   // the two players' line lists (bank $7E)
  uint16_t split;          // non-zero: the merged table starts at 2 (else $34)
  uint16_t yKept;          // where the start is kept
  uint16_t marks, lines, flags;
} BandsView;
static const BandsView bandsViews[2] = {
  {0x0164, 0x0168, 0x4CFE, 0x4D4A, 0x00B4, 0x00C0, 0x047E, 0x0486, 0x0596},
  {0x0166, 0x016A, 0x4D96, 0x4DE2, 0x00B6, 0x00C6, 0x0482, 0x050E, 0x061E},
};

static uint16_t bands_merge(const BandsView* v) {
  wr16(DP + 0x14, rd16(v->aAt));
  wr16(DP + 0x16, rd16(v->bAt));
  wr16(DP + 0x18, 0x8080);
  uint16_t y = 0x0002, x = 0x0002;
  if(rd16(v->split) == 0) {
    y = 0x0034;
    x = 0x0000;
  }
  wr16(v->yKept, y);
  wr16(DP + 0x1A, x);
#define BAND_A() rd8(v->aList + (uint32_t)rd16(DP + 0x14))
#define BAND_B() rd8(v->bList + (uint32_t)rd16(DP + 0x16))
  uint8_t a = BAND_A(), b = BAND_B();
  if(a == b) {
    wr8(v->marks + (uint32_t)x, 0x39);
  } else {
    wr8(v->marks + (uint32_t)x, a < b ? 0x19 : 0x29);
    wr8(v->marks + 1 + (uint32_t)x, 0x39);
  }
  for(;;) {
    a = BAND_A();
    b = BAND_B();
    if(a == b) {
      wr8(v->lines + (uint32_t)y, a);
      if(a == 0) return y;
      wr8(v->flags + (uint32_t)y, (uint8_t)(0x0E | rd8(DP + 0x18) | rd8(DP + 0x19)));
      wr8(DP + 0x18, 0);
      wr8(DP + 0x19, 0);
      y = (uint16_t)(y + 1);
      wr8(DP + 0x14, (uint8_t)(rd8(DP + 0x14) + 1));
      wr8(DP + 0x16, (uint8_t)(rd8(DP + 0x16) + 1));
      continue;
    }
    // the lower line goes first; a list already at its zero gives way to the other
    bool first = a < b;
    for(;;) {
      if(first) {
        if((a = BAND_A()) == 0) { first = false; continue; }
        wr8(v->lines + (uint32_t)y, a);
        wr8(v->flags + (uint32_t)y, (uint8_t)(0x02 | rd8(DP + 0x19)));
        wr8(DP + 0x19, 0);
        wr8(DP + 0x14, (uint8_t)(rd8(DP + 0x14) + 1));
      } else {
        if((b = BAND_B()) == 0) { first = true; continue; }
        wr8(v->lines + (uint32_t)y, b);
        wr8(v->flags + (uint32_t)y, (uint8_t)(0x0C | rd8(DP + 0x18)));
        wr8(DP + 0x18, 0);
        wr8(DP + 0x16, (uint8_t)(rd8(DP + 0x16) + 1));
      }
      y = (uint16_t)(y + 1);
      break;
    }
  }
#undef BAND_A
#undef BAND_B
}

// TG3000_ROUTINE($85:B1FF) race_bands_merge
uint16_t race_bands_merge(void) { return bands_merge(&bandsViews[0]); }

// TG3000_ROUTINE($85:B2B7) race_bands_merge2
uint16_t race_bands_merge2(void) { return bands_merge(&bandsViews[1]); }

static void flags_1e9c(uint16_t bits) { wr16(0x1E9C, (uint16_t)(rd16(0x1E9C) | bits)); }

void player_controls(const PlayerKeys* k) {
  const uint16_t pad = rd16(k->pad), presses = (uint16_t)(k->pad + 2);
  if(pad & rd16(k->keys)) flags_1e9c(0x0001);
  uint16_t view = 0x0058;
  if(pad & rd16((uint16_t)(k->keys + 2))) {
    flags_1e9c(0x0002);
    view = 0x109F;
  }
  wr16(k->view, view);
  if(pad & 0x0200) flags_1e9c(0x0004);
  if(pad & 0x0100) flags_1e9c(0x0008);
  const uint16_t use = rd16((uint16_t)(k->keys + 4));
  if(pressed_take_at(presses, use)) flags_1e9c(bus_rd16(tg3000_rom(0x86DD59) + (uint32_t)(uint16_t)(rd16(k->item) << 1)));
  if(use & rd16(k->pad)) flags_1e9c(bus_rd16(tg3000_rom(0x86DD63) + (uint32_t)(uint16_t)(rd16(k->item) << 1)));
  if(pressed_take_at(presses, rd16((uint16_t)(k->keys + 8)))) {  // the previous item carried, or item 0
    for(uint16_t i = rd16(k->item);;) {
      i = (uint16_t)(i - 1);
      if(i == 0) { wr16(k->item, i); break; }
      if(i & 0x8000) break;
      if(rd8(k->items + (uint32_t)i)) { wr16(k->item, i); break; }
    }
  }
  if(pressed_take_at(presses, rd16((uint16_t)(k->keys + 6))) && !(k->last_guard && rd16(k->item) == 5)) {
    for(uint16_t i = rd16(k->item);;) {  // the next item carried, below 5
      i = (uint16_t)(i + 1);
      if(i == 5) break;
      if(rd8(k->items + (uint32_t)i)) { wr16(k->item, i); break; }
    }
  }
  const uint16_t item = rd16(k->item);
  wr16(k->shown, rd8(k->parts + (uint32_t)item));
  wr16(0x1F2E, item);
}
static const PlayerKeys player1_keys = {0x000C, 0x039D, 0x014C, 0x0397, 0x024E, 0x025C, 0x2142, false};
const PlayerKeys player2_keys = {0x0010, 0x03CC, 0x014E, 0x03C6, 0x0301, 0x030F, 0x2160, true};

// TG3000_ROUTINE($83:E2D7) player_frame_setup
void player_frame_setup(void) {
  wr16(0x1EBE, 0x8000);
  const uint16_t t = rd8(0x0395);
  wr16(0x1EB2, t);
  wr16(0x022B, car_handling_load((uint16_t)((rd16(0x021F) << 1) + bus_rd16(tg3000_rom(0x86DAD9) + (uint32_t)((t & 0x7F) << 1)))));
  uint32_t x = (uint32_t)rd8(0x0393) << 1;
  wr16(0x1EA8, bus_rd16(tg3000_rom(0x86DCE1) + x));
  wr16(0x1EC0, bus_rd16(tg3000_rom(0x86DCED) + x));
  x = (uint32_t)rd8(0x0397) << 1;
  wr16(0x1EB4, bus_rd16(tg3000_rom(0x86DD29) + x));
  wr16(0x1EB6, bus_rd16(tg3000_rom(0x86DD35) + x));
  wr16(0x1EB8, bus_rd16(tg3000_rom(0x86DD41) + ((uint32_t)rd8(0x0394) << 1)));
  wr16(0x1F30, bus_rd16(tg3000_rom(0x86DD4D) + ((uint32_t)rd8(0x0396) << 1)));
  wr16(0x1ECA, 0);
  wr16(0x1EBA, 0);
  wr16(0x1ECC, 0);
  wr16(0x1F2C, rd16(0x1E66));
  wr16(0x1EBC, (uint16_t)((rd16(0x0226) << 1) & 0x003E));
  wr16(0x1E9C, 0);
  if((rd16(0x0244) & 0x0004) || !(rd16(0x03DC) & 0x0010)) {
    player_road_limits(0x0200);
    return;
  }
  player_controls(&player1_keys);
}

// TG3000_ROUTINE($82:884B) race_pause
bool race_pause(void) {
  wr16(0x0026, (uint16_t)(rd16(0x0026) | 0x0010));
  wr16(0x03E0, 0xFFFC);
  if(rd16(0x03E2) & 0x0004) wr16(0x1E94, (rd16(0x1E94) & 0x8000) ? rd16(0x047B) : 0x8000);
  const uint16_t saved = rd16(0x4E4D);  // $7E:4E4D
  wr16(0x4E4D, 0);
  for(;;) {
    for(int shown = 1; shown >= 0; shown--) {  // "PAUSE", then a blank
      text_centred_line_at(0x4E61, shown ? 0x0088 : 0x008C);
      wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0004));
      for(uint16_t x = 0x0040; x != 0; x--) {
        const uint16_t pad = rd16(0x000E);
        wr16(0x000E, (uint16_t)(pad & ~0x1000));  // TRB: Start taken off
        if(pad & 0x1000) {
          text_centred_line_at(0x4E61, (uint16_t)(rd16(0x0233) << 1));
          wr16(0x4E4D, saved);
          wr16(0x03E0, 0x0004);
          wr16(0x0026, (uint16_t)(rd16(0x0026) & ~0x0010));
          return false;
        }
        if(shown) wait_frames(1);
        if((rd16(0x000C) & 0x0030) == 0x0030) {  // L and R held: quit
          wr16(0x0148, 0);
          wr16(0x0146, 0xFF00);
          while(rd16(0x0146) != 0) platform_wait_vblank();  // (two-race-33: the fade, done by the NMI)
          wr16(0x0446, 0xFFFF);
          return true;
        }
        if(!shown) wait_frames(1);
      }
    }
  }
}

// TG3000_ROUTINE($8A:9D1E) clear_041c
void clear_041c(void) {
  for(uint32_t x = 0; x < 0x28; x += 2) wr16(0x041C + x, 0);
}

static uint16_t player_car(uint16_t dp) { return rd16(0x03A8 + (uint32_t)rd16(dp + 0x94)); }

// TG3000_ROUTINE($80:E8F4) car_blocks_7f2000
void car_blocks_7f2000(uint16_t dp, uint16_t* x, uint16_t* y) {
  const uint16_t car = player_car(dp);
  if(car & 0x8000) {
    *y = 0x00A8;
    block_copy_7f2000(dp, x, y);
    return;
  }
  *y = rom16(tg3000_rom(0x81D3C9) + (uint32_t)(uint16_t)(car << 1));
  block_copy_7f2000(dp, x, y);
  *y = 0x00BE;
  block_copy_7f2000(dp, x, y);
}

// TG3000_ROUTINE($80:E911) car_block_7f2000
void car_block_7f2000(uint16_t dp, uint16_t* x, uint16_t* y) {
  uint16_t car = player_car(dp);
  if(car & 0x8000) car = 0x0013;
  *y = rom16(tg3000_rom(0x81D3F1) + (uint32_t)(uint16_t)(car << 1));
  block_copy_7f2000(dp, x, y);
}

// TG3000_ROUTINE($8A:9AF1) player_names_put
void player_names_put(void) {
  const uint16_t v = (uint16_t)(rd16(0x03DC) & 0x000F);
  if(v == 0) {
    text_line_put(0x037E, 0x81);
    return;
  }
  if(v == 2) {
    text_line_put(0x03E4, 0x81);
    text_line_put(0x03F1, 0x81);
    text_line_put(0x03FE, 0x81);
    text_line_put(0x040B, 0x81);
    return;
  }
  if(v != 1) return;
  const uint16_t who = rd16(0x03DC);
  if((who & 0x0030) == 0x0010) {
    text_line_put(0x037E, 0x81);
    text_line_put(0x9B7D, 0x8A);  // "PLAYER2"
    return;
  }
  if(who & 0x0010) text_line_put(0x037E, 0x81);
  if(who & 0x0020) text_line_put(0x03AD, 0x81);
}


// A player's shake: shake_step's code for player 1 ($0231, $1F18, the item $0397, $1F1C/$1F20) and
// shake_step2's for mode 1's second player ($02E4, $1F1A, $03C6, $1F1E/$1F22; two-race-6: it runs
// in a two-player race; the bytes the listing left as incbin are the first copy's, with its
// addresses).
typedef struct { uint16_t on, state, item, dx, dy; } Shake;
static void shake_step_for(const Shake* sh) {
  if(rd16(sh->on) == 0) {
    wr16(sh->state, 0x8000);
    return;
  }
  const uint16_t s = rd16(sh->state);
  if(s & 0x8000) {
    wr16(sh->state, rd8(sh->item) >= 4 ? 0x0030 : 0x0000);
    return;
  }
  if(s < 0x0098) {
    wr16(sh->dx, 0xFFFD);
    wr16(sh->dy, 0x0002);
    const uint16_t before = (uint16_t)(s & 0xFFF8);
    const uint16_t now = (uint16_t)((rd16(0x1E9E) << 1) + s);
    wr16(sh->state, now);
    const uint16_t step = (uint16_t)(now & 0xFFF8);
    if(step >= 0x0098) wr16(sh->state, 0x00B0);
    else if(step >= 0x0030 && before < 0x0030) wr16(sh->state, 0x0098);
    return;
  }
  bool c;
  uint16_t k;
  do {
    wr16(sh->dx, (uint16_t)((uint32_t)dsp4_multiply((int16_t)(rng_next_long(&c) >> 1), -10) >> 16));
    wr16(sh->dy, (uint16_t)((uint32_t)dsp4_multiply((int16_t)(rng_next_long(&c) >> 1), 10) >> 16));
    k = (uint16_t)(rng_next_long(&c) & 0x0006);
  } while(k == 0x0006);
  wr16(sh->state, rom16((rd16(sh->state) >= 0x00B0 ? 0x82913F : 0x829139) + k));
}

// TG3000_ROUTINE($82:8F8F) shake_step
void shake_step(void) {
  static const Shake k = {0x0231, 0x1F18, 0x0397, 0x1F1C, 0x1F20};
  shake_step_for(&k);
}

// map-fw-16, two-race-6: shake_step's copy for mode 1's second player
// TG3000_ROUTINE($82:9064) shake_step2
void shake_step2(void) {
  static const Shake k = {0x02E4, 0x1F1A, 0x03C6, 0x1F1E, 0x1F22};
  shake_step_for(&k);
}

// TG3000_ROUTINE($8A:9CB0) player_in_top5
bool player_in_top5(void) {
  slot_order_fill();
  const uint16_t dc = rd16(0x03DC);
  const bool two = (dc & 0x000F) && (dc & 0x0030) != 0x0010;
  bool found = false;
  for(uint32_t x = 0; x < 0x0A && !found; x += 2) {
    const uint16_t slot = rd16(0x0D00 + x);
    found = slot == 0 || (two && slot == 1);
  }
  clear_041c();
  return !found;
}

// TG3000_ROUTINE($81:F48B) effect_request_p1
bool effect_request_p1(uint16_t a, uint16_t x, uint16_t y) { return sound_request_cooldown(0x0200, a, x, y); }

// A 32-bit word at `at` (low word first).
static uint32_t rd32w(uint32_t at) { return rd16(at) | (uint32_t)rd16(at + 2) << 16; }

// An object's car slot: by the $81:FE16 table in modes where $03DC & 3 is set (never run),
// else slot 0 for object 0 and none ($FFFF) for the others.
static uint16_t contact_slot(uint16_t obj) {
  if(rd16(0x03DC) & 0x0003) return bus_rd16(tg3000_rom(0x81FE16) + (uint32_t)(uint16_t)((obj / 0x35) << 1));
  return obj ? 0xFFFF : 0x0000;
}

// The original's division: the speed at `from` (+$14, 32 bits) times 2 over the slot's
// $022B, 40 shift-and-subtract steps through D+$20/$22 and A; the result goes to the
// slot's $0216/$0218.
static void contact_speed(uint16_t from, uint16_t slot) {
  wr16(DP + 0x24, rd16(0x022B + (uint32_t)slot));
  const uint16_t lo = rd16(0xFAC9 + (uint32_t)from), hi = rd16(0xFACB + (uint32_t)from);
  uint16_t q0 = (uint16_t)(lo << 1), q1 = (uint16_t)(hi << 1 | lo >> 15), a = (uint16_t)(hi >> 15);
  const uint16_t d = rd16(DP + 0x24);
  for(int i = 0; i < 0x28; i++) {
    bool c = a >= d;
    if(c) a = (uint16_t)(a - d);
    const bool c0 = (q0 & 0x8000) != 0;
    q0 = (uint16_t)(q0 << 1 | c);
    const bool c1 = (q1 & 0x8000) != 0;
    q1 = (uint16_t)(q1 << 1 | c0);
    a = (uint16_t)(a << 1 | c1);
  }
  wr16(DP + 0x20, q0);
  wr16(DP + 0x22, q1);
  wr16(0x0216 + (uint32_t)slot, q0);
  wr16(0x0218 + (uint32_t)slot, q1);
}

// TG3000_ROUTINE($81:F252) car_pair_contact
bool car_pair_contact(uint16_t x, uint16_t y) {
  if((rd16(0xFADE + (uint32_t)y) | rd16(0xFADE + (uint32_t)x)) & 0x0088) return false;
  const uint16_t d = (uint16_t)(rd16(0xFABF + (uint32_t)y) - rd16(0xFABF + (uint32_t)x));
  if(!(d & 0x8000) ? !((uint16_t)(d - 0x0018) & 0x8000) : ((uint16_t)(d - 0xFFE8) & 0x8000)) return false;
  const uint16_t e = (uint16_t)(rd16(0xFABB + (uint32_t)y) - rd16(0xFABB + (uint32_t)x));
  if(!(e & 0x8000) ? !((uint16_t)(e - 0x0040) & 0x8000) : ((uint16_t)(e - 0xFFC0) & 0x8000)) return false;
  wr16(DP + 0x14, x);
  wr16(DP + 0x16, y);
  wr16(DP + 0x18, contact_slot(x));
  wr16(DP + 0x1A, contact_slot(y));
  const uint32_t gap = rd32w(0xFAC1 + (uint32_t)y) - rd32w(0xFAC1 + (uint32_t)x);
  wr16(DP + 0x1C, (uint16_t)gap);
  wr16(DP + 0x1E, (uint16_t)(gap >> 16));
  const uint16_t sx = rd16(DP + 0x18), sy = rd16(DP + 0x1A);
  if((gap - 0x60) & 0x80000000u) {  // y less than $60 ahead: x pushed beside it
    const bool below = ((uint16_t)(rd16(0xFAD5 + (uint32_t)y) - rd16(0xFAD5 + (uint32_t)x)) & 0x8000) != 0;
    const uint16_t side = (uint16_t)(rd16(0xFABB + (uint32_t)y) + (below ? 0x0040 : (uint16_t)-0x0040));
    wr16(0xFABB + (uint32_t)x, side);
    if(!(sx & 0x8000) && !(rd16(0x0244 + (uint32_t)sx) & 0x0004))
      wr16(0x0206 + (uint32_t)sx, (uint16_t)(side + rd16(0x029C + (uint32_t)sx)));
    return false;  // the original leaves this way with the carry clear, as a miss
  }
  if(!(sy & 0x8000)) contact_speed(x, sy);
  if(!(sx & 0x8000)) {
    if(!(rd16(0x0244 + (uint32_t)sx) & 0x0004)) wr16(0x027C + (uint32_t)sx, (uint16_t)(rd16(0x027C + (uint32_t)sx) & 0xFFFB));
    contact_speed(y, sx);
  }
  const uint16_t vx_lo = rd16(0xFAC9 + (uint32_t)x), vx_hi = rd16(0xFACB + (uint32_t)x);
  wr16(0xFAC9 + (uint32_t)x, rd16(0xFAC9 + (uint32_t)y));
  wr16(0xFAC9 + (uint32_t)y, vx_lo);
  wr16(0xFACB + (uint32_t)x, rd16(0xFACB + (uint32_t)y));
  wr16(0xFACB + (uint32_t)y, vx_hi);
  const uint32_t was = rd32w(0xFAB5 + (uint32_t)x);
  uint32_t now = rd32w(0xFAB5 + (uint32_t)y) - 0x60;
  if((now - rd32w(0xFAC1 + (uint32_t)x)) & 0x80000000u) now = rd32w(0xFAC1 + (uint32_t)x);  // never run
  wr16(0xFAB5 + (uint32_t)x, (uint16_t)now);
  wr16(0xFAB7 + (uint32_t)x, (uint16_t)(now >> 16));
  const uint32_t drop = was - now;
  wr16(DP + 0x1C, (uint16_t)drop);
  wr16(DP + 0x1E, (uint16_t)(drop >> 16));
  if(!(sx & 0x8000) && !(rd16(0x0244 + (uint32_t)sx) & 0x0001)) {
    const uint32_t v = rd32w(0x0225 + (uint32_t)sx) - drop;
    wr16(0x0225 + (uint32_t)sx, (uint16_t)v);
    wr16(0x0227 + (uint32_t)sx, (uint16_t)(v >> 16));
  }
  uint16_t m = 0x0004;
  if(!(sx & 0x8000)) m &= rd16(0x0244 + (uint32_t)sx);
  if(!(sy & 0x8000)) m &= rd16(0x0244 + (uint32_t)sy);
  if(!(m & 0x0004)) effect_request_p1(0xFF24, 0x8000, y);
  return true;
}

// TG3000_ROUTINE($81:F21E) car_contacts_chain
bool car_contacts_chain(uint16_t x, uint16_t y) {
  if((uint16_t)(rd16(0xFAB5 + (uint32_t)y) - rd16(0xFAB5 + (uint32_t)x)) >= 0x0060) return true;  // BCS to the RTS
  wr16(DP + 0x3C, (uint16_t)(rd16(DP + 0x3C) + 1));
  const uint16_t count = rd16(DP + 0x3C);
  bool hit = false;
  for(;;) {
    if(car_pair_contact(x, y)) {
      hit = true;
      break;
    }
    y = rd16(0xFACD + (uint32_t)y);
    if((uint16_t)(rd16(0xFAB5 + (uint32_t)y) - rd16(0xFAB5 + (uint32_t)x)) >= 0x0060) break;
    wr16(DP + 0x3C, (uint16_t)(rd16(DP + 0x3C) - 1));
    if(rd16(DP + 0x3C) == 0) break;
  }
  wr16(DP + 0x3C, count);
  return hit;
}

// A 32-bit word pair at `at` (low word first).
static uint32_t rd32pair(uint32_t at) { return rd16(at) | (uint32_t)rd16(at + 2) << 16; }

// TG3000_ROUTINE($83:F73E) follow_car_step
void follow_car_step(uint16_t dp) {
  if(!(rd16(dp + 0x44) & 0x0001)) return;  // never run
  const uint32_t car = rd32pair(0xFAB5 + (uint32_t)rd16(0x1EBA));
  uint32_t gap = car - rd32pair(dp + 0x25) - 0x40;
  wr16(0x0114, (uint16_t)gap);
  wr16(0x0116, (uint16_t)(gap >> 16));
  uint16_t step = (uint16_t)((uint16_t)(rd16(0x0114) >> 4) + 8);
  if(step >= 0x0080) step = 0x0080;
  const uint32_t pos = rd32pair(dp + 0x25) + (uint32_t)dsp4_multiply((int16_t)rd16(0x1E9E), (int16_t)step);
  wr16(dp + 0x25, (uint16_t)pos);
  wr16(dp + 0x27, (uint16_t)(pos >> 16));
  const uint32_t ahead = car - pos;  // before the $40
  gap = ahead - 0x40;
  wr16(0x0114, (uint16_t)gap);
  wr16(0x0116, (uint16_t)(gap >> 16));
  if(gap != 0 && ahead >= 0x40) return;
  const uint32_t at = car - 0x40;
  wr16(dp + 0x25, (uint16_t)at);
  wr16(dp + 0x27, (uint16_t)(at >> 16));
  wr16(dp + 0x44, (uint16_t)(rd16(dp + 0x44) & ~0x0001));
  wr16(0x1ECE, (uint16_t)(rd16(0x1ECE) - 1));
  if(rd16(0x1ECE) == 0x8000) wr16(0x1ECE, 0x0118);
}

// The tile pair of digit `d` at $83:A4AC.
void hud_digit(uint16_t d, uint32_t lo, uint32_t hi) {
  wr16(lo, bus_rd16(tg3000_rom(0x83A4AC) + 4u * d));
  wr16(hi, bus_rd16(tg3000_rom(0x83A4AE) + 4u * d));
}

// The 8 rows of a bar's partial cell at $0080-$008E: `first`, then $0022 from row n on.
static void hud_bar_cell(uint16_t n, uint16_t first) {
  wr16(DP + 0x14, n);
  uint16_t a = first;
  for(int y = 0x0E; y >= 0; y -= 2) {
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) - 1));
    if(rd16(DP + 0x14) == 0) a = 0x0022;
    wr16(0x0080 + (uint32_t)y, a);
  }
}

// The offset of the block track_map_dot_draw masked (the X it leaves): 2 * $0158 + the word at
// $83:8C65 + ($0156 & ~1).
static uint16_t hud_block_offset(void) {
  return (uint16_t)(2 * rd16(DP + 0x58) + bus_rd16(0x838C65 + (uint32_t)(rd16(DP + 0x56) & 0xFFFE)));
}

// TG3000_ROUTINE($82:B4ED) race_hud_digits
void race_hud_digits(void) {
  if(!(rd16(0x0244) & 0x0004)) {
    uint16_t a = (uint16_t)((uint32_t)dsp4_multiply((int16_t)rd16(0x0213), 0x0160) >> 16);
    if(a & 0x8000) a = (uint16_t)-a;  // never run
    if(a >= 0x000C) a = 0x000C;
    wr16(0x003E, a);
    static const uint16_t blanks[] = {0x0042, 0x0044, 0x0046, 0x0048, 0x1E96, 0x1E98};
    for(unsigned i = 0; i < sizeof blanks / sizeof blanks[0]; i++) wr16(blanks[i], 0x0157);
    uint16_t s = rd16(0x0210);
    if(s & 0x8000) s = (uint16_t)-s;  // never run
    a = (uint16_t)((uint32_t)dsp4_multiply((int16_t)(uint16_t)(s << 3), (int16_t)(rd8(0x03A7) ? 0x4D3B : 0x3000)) >> 16);
    if(!(rd16(0x1E94) & 0x8000)) a = (uint16_t)(rd16(0x1E94) + 1);  // never run
    if(a >= 0x03E8) {  // never run
      hud_digit((uint16_t)(a / 0x03E8), 0x1E96, 0x1E98);
      a = (uint16_t)(a % 0x03E8);
    }
    if(a >= 10) {
      if(a >= 100) {  // the CPU divider
        hud_digit((uint16_t)(a / 100), 0x0042, 0x0044);
        a = (uint16_t)(a % 100);
      }
      hud_digit((uint16_t)(a / 10), 0x0046, 0x0048);
      a = (uint16_t)(a % 10);
    }
    hud_digit(a, 0x004A, 0x004C);
    wr16(0x0064, 0x0157);
    a = rd16(DP + 0x42);
    if(a >= 10) {
      if(a >= 20) {
        wr16(0x0064, bus_rd16(tg3000_rom(0x83A488)));
        a = (uint16_t)(a - 20);
      } else {
        wr16(0x0064, bus_rd16(tg3000_rom(0x83A486)));
        a = (uint16_t)(a - 10);
      }
    }
    wr16(0x0066, bus_rd16(tg3000_rom(0x83A484) + 2u * a));
    a = rd16(0x0258);
    if(a < 9 && (rd16(0x0297) & 0x8000)) a = 0;
    wr16(0x0074, 0x295B);
    if(a < 8) {
      wr16(0x0074, 0x295C);
      hud_bar_cell((uint16_t)(a + 1), 0x1C3E);
      wr16(0x008E, 0x003E);
      for(int x = 6; x >= 0; x -= 2) wr16(0x006C + (uint32_t)x, 0x2959);
    } else {
      for(int x = 6; x >= 0; x -= 2) {
        a = (uint16_t)(a - 8);
        if(a >= 8) {
          wr16(0x006C + (uint32_t)x, 0x295A);
          continue;
        }
        wr16(0x006C + (uint32_t)x, 0x295C);
        hud_bar_cell((uint16_t)(a + 1), 0x1C22);
        for(x -= 2; x >= 0; x -= 2) wr16(0x006C + (uint32_t)x, 0x2959);
        break;
      }
    }
    wr16(0x00A0, bus_rd16(0x838C35 + (uint32_t)((rd16(0x025B) >> 3) & 0x001E)));
    const uint32_t row = (uint16_t)(rd16(DP + 0x4C) << 3);
    for(uint32_t i = 0; i < 8; i += 2) wr16(0x00A4 + i, bus_rd16(tg3000_rom(0x83A4D4) + row + i));
  }
  if(rd16(0x03DC) & 0x0003) {  // never run: both players' blocks
    track_map_block_restore(rd16(DP + 0x50));
    track_map_block_restore(rd16(DP + 0x52));
    track_map_dot_put(rd16(0x0226), rd16(0x0235));
    wr16(DP + 0x50, hud_block_offset());
    track_map_dot_put(rd16(0x02D9), rd16(0x02E8));
    wr16(DP + 0x52, hud_block_offset());
  } else {
    track_map_block_restore(rd16(DP + 0x50));
    track_map_dot_put(rd16(0x0226), rd16(0x0235));
    wr16(DP + 0x50, hud_block_offset());
  }
  wr16(DP + 0x14, rd16(0x4E3D));
  wr16(DP + 0x16, rd16(0x0233));
  wr16(DP + 0x18, 0x4E61);
  wr16(DP + 0x1A, rd16(0x4E45));
  wr16(DP + 0x1C, rd16(0x4E4D));
  wr16(DP + 0x3A, 0x0C00);
  race_message_update();
  wr16(0x4E3D, rd16(DP + 0x14));
  wr16(0x0233, rd16(DP + 0x16));
  wr16(0x4E45, rd16(DP + 0x1A));
  wr16(0x4E4D, rd16(DP + 0x1C));
}

// map-fw-28: mode 1's HUD numbers ($82:B234), drafted by a delegated agent from the listing,
// hud_markers_write and race_hud_digits; checked by the differential test
void hud_bar_cell_at(uint32_t rows, uint16_t n, uint16_t first) {
  wr16(DP + 0x14, n);
  uint16_t a = first;
  for(int y = 0x0E; y >= 0; y -= 2) {
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) - 1));
    if(rd16(DP + 0x14) == 0) a = 0x0022;
    wr16(rows + (uint32_t)y, a);
  }
}

void hud_markers_at(uint16_t vram, uint16_t flags, uint16_t badge, uint16_t badgeVram);

// $82:89B5 whole, the race wrapper's mode 1: the setup's pieces, then the loop ($82:8C00) until
// mode1_frame_rest says it is over, then its way out. (race_wrapper's case 1 calls it.)
void race_mode_1(void) {
  for(;;) {
    mode1_load_head();
    mode1_load();
    mode1_sound();
    mode1_track_build();
    mode1_track_start();
    do {
      mode1_frame_head();
      mode1_frame_wait();
      mode1_frame_view1();
      mode1_frame_wait2();
    } while(!mode1_frame_rest());
    if(!mode1Restart) break;  // (two-race-56: the race again, on the chosen track)
    mode1Restart = false;
  }
  mode1_end();
}

// The car's 32-bit position at D+$25.
static uint32_t car_position(uint16_t dp) { return rd16(dp + 0x25) | (uint32_t)rd16(dp + 0x27) << 16; }
static void car_position_set(uint16_t dp, uint32_t v) {
  wr16(dp + 0x25, (uint16_t)v);
  wr16(dp + 0x27, (uint16_t)(v >> 16));
}
// The segment the position is in (its bits 8-23, rounded up by $100).
static uint16_t car_segment(uint16_t dp) { return (uint16_t)((car_position(dp) + 0x100) >> 8); }

// $83:F898 / $83:F8AA: D+$70 rises by 4 * $1E9E to at most $100 (`rise`), then the position
// moves by $1E9E * D+$70 (a DSP-4 multiply).
static void car_step_speed(uint16_t dp, bool rise) {
  if(rise) {
    uint16_t v = (uint16_t)(4 * rd16(0x1E9E) + rd16(dp + 0x70));
    if(v >= 0x0100) v = 0x0100;
    wr16(dp + 0x70, v);
  }
  car_position_set(dp, car_position(dp) + (uint32_t)dsp4_multiply((int16_t)rd16(0x1E9E), (int16_t)rd16(dp + 0x70)));
}

// $83:FD45: D+$B1 = the object entry's bytes 0 and 2 (the tail of car_set_53).
void car_object_mark(uint16_t dp) {
  const uint32_t x = rd16(0x011A);
  wr16(dp + 0xB1, (uint16_t)(rd8(0x8CB3 + x) | rd8(0x8CB5 + x) << 8));
}

// TG3000_ROUTINE($83:FD68) car_object_stop
// A stop marker: unless bit 5 of D+$44 is set, D+$53 = 4, D+$B1 = the entry's byte 0 and
// D+$5E = its word at +2 (the segment to stop at). (map-fw-20: mode 1 runs it; public for its row)
void car_object_stop(uint16_t dp) {
  if(rd16(dp + 0x44) & 0x0020) return;
  wr8(dp + 0x53, 4);
  const uint32_t x = rd16(0x011A);
  wr16(dp + 0xB1, rd8(0x8CB3 + x));
  wr16(dp + 0x5E, rd16(0x8CB5 + x));
}

// TG3000_ROUTINE($83:F7F9) car_track_step
void car_track_step(uint16_t dp) {
  wr16(dp + 0x2D, rd16(dp + 0x25));
  wr16(dp + 0x2F, rd16(dp + 0x27));
  wr16(0x0114, car_segment(dp));
  wr16(0x0120, 0);
  if(rd16(dp + 0x44) & 0x0080) {
    wr16(dp + 0x44, (uint16_t)(rd16(dp + 0x44) & ~0x0080));
    const uint32_t f = 0xFADE + (uint32_t)rd16(0x1EBA);
    wr16(f, (uint16_t)(rd16(f) & 0xFFF7));
  }
  const uint16_t state = rd16(dp + 0x44);
  bool end = false;
  if(!(state & 0x0020)) {
    if(!(state & 0x0001))
      car_position_set(dp, car_position(dp) + (uint32_t)dsp4_multiply((int16_t)rd16(0x1E9E), (int16_t)rd16(dp + 0x10)));
  } else if(!(state & 0x0001)) {
    if(state & 0x0100) {
      if(rd16(dp + 0x5E) != 0) {
        const uint16_t v = rd16(dp + 0x5E), step = rd16(0x1E9E);
        wr16(dp + 0x5E, v >= step ? (uint16_t)(v - step) : 0);
        car_step_speed(dp, true);
      } else {
        const uint16_t v = (uint16_t)(rd16(dp + 0x70) - 4 * rd16(0x1E9E));
        if((uint16_t)(v - rd16(dp + 0x72)) & 0x8000) end = true;
        else {
          wr16(dp + 0x70, v);
          car_step_speed(dp, false);
        }
      }
    } else {
      car_step_speed(dp, true);
      if(rd16(dp + 0x26) >= rd16(dp + 0x5E)) {
        wr16(dp + 0x26, rd16(dp + 0x5E));
        end = true;
      } else {
        wr16(0x0120, (uint16_t)(rd16(0x0120) - 1));
      }
    }
  }
  if(end) {
    wr16(dp + 0x44, (uint16_t)((rd16(dp + 0x44) & ~0x0120) | 0x0080));
    wr16(dp + 0x1A, 0x0004);
    sound_request_cooldown(dp, 0xFF2A, rd16(0x1EBE), 0x0000);
    wr16(0x0120, (uint16_t)(rd16(0x0120) - 1));
  }
  car_lap_check(dp);
  wr16(0x0116, (uint16_t)(car_segment(dp) - rd16(0x0114)));
  if(rd16(0x0116) != 0) {
    wr16(0x0114, (uint16_t)(rd16(0x0114) << 2));
    wr16(0x0118, (uint16_t)(rd16(0x019A) << 2));
    wr16(0x012C, rd16(0xFABF + (uint32_t)rd16(0x1EBA)));
    wr16(0x011E, (uint16_t)-rd16(0x3DEC + (uint32_t)((rd16(0x0114) >> 1) & 0x003E)));
    do {
      const uint32_t x = (rd16(0x0114) >> 1) & 0x003E;
      const uint16_t curve = (uint16_t)(rd16(0x3DEE + x) - rd16(0x3DEC + x));
      wr16(0x011E, (uint16_t)(rd16(0x011E) - curve - rd16(dp + 0x0C)));
      if(rd16(0x0114) >= rd16(0x0118)) wr16(0x0114, (uint16_t)(rd16(0x0114) - rd16(0x0118)));
      wr16(0x011A, rd16(0x0114));
      const uint16_t entry = rd16(0x8CB3 + (uint32_t)rd16(0x0114));
      if(entry != 0) {
        wr16(0x011C, (uint16_t)((entry >> 8) << 2));
        track_object_run(dp, (uint16_t)(entry >> 8));
      }
      wr16(0x0114, (uint16_t)(rd16(0x0114) + 4));
      wr16(0x0116, (uint16_t)(rd16(0x0116) - 1));
    } while(rd16(0x0116) != 0);
  }
  const uint32_t moved = car_position(dp) - (rd16(dp + 0x2D) | (uint32_t)rd16(dp + 0x2F) << 16);
  wr16(dp + 0x2D, (uint16_t)moved);
  wr16(dp + 0x2F, (uint16_t)(moved >> 16));
}

// TG3000_ROUTINE($82:D8C6) minimap_car
void minimap_car(uint16_t y, uint16_t at, uint16_t attr) {
  if((bus_rd16(tg3000_rom(0x82DC68) + (uint32_t)rd16(0x047B)) & 0x8000) && rd16(DP + 0x14) != 0)
    at = (rd16(DP + 0x14) & 0x8000) ? 0 : (uint16_t)(((uint16_t)(rd16(0x019A) - 1) >> 2) & 0xFFFC);
  const uint16_t py = (uint16_t)((y + rd8(0x4F32 + (uint32_t)at)) & 0x00FF);
  const uint16_t px = (uint16_t)(rd8(0x4F31 + (uint32_t)at) + 0x00BE);
  uint16_t out[2];
  if(!dsp4_list_sprite(px, py, attr, out)) return;  // $000B in the list (dsp4-09o)
  const uint32_t o = rd16(0x0184);
  wr16(0x1576 + o, out[0]);
  wr16(0x1578 + o, out[1]);
  wr16(0x0184, (uint16_t)(o + 4));
}

// TG3000_ROUTINE($82:F2B3) player_segment_step
void player_segment_step(void) {
  wr16(DP + 0x2A, 0);
  if(rd16(0x0226) >= rd16(0x1EDE)) {
    wr16(0x0226, (uint16_t)(rd16(0x1EE0) + rd16(0x0226)));
    wr16(0x023E, (uint16_t)(rd16(0x1EE0) + rd16(0x023E)));
    const uint32_t x = (uint16_t)(rd16(0x1EDE) << 1) & 0x003E;
    const uint16_t d = (uint16_t)(rd16(0x3DEE + x) - rd16(0x3DF0 + x));
    const uint16_t v = (uint16_t)(d + rd16(0x3DEE + x));
    wr16(0x3DEC + x, v);
    wr16(0x3E2C + x, v);
    wr16(0x0206, (uint16_t)(rd16(0x0206) - v));
    wr16(0x0202, rd16(0x0206));
    wr16(0x020C, d);
    wr16(0x1EC2, 0);
    wr16(0x1EC4, rd16(0x3DEC + x));
    wr16(0x1EE0, 0);
    wr16(0x1EDE, 0x7FFF);
  }
  for(;;) {
    uint32_t seg = (uint16_t)(rd16(0x019C) + rd16(0x1E5E));
    if(!((uint16_t)(segment_gap(seg) - 0x0040) & 0x8000)) {
      switch(code_us(0x82, bus_rd16(tg3000_rom(0x82F374) + (uint32_t)bus_rd8(0x840002 + seg)))) {
        case 0xF381:  // never run
          if(rd16(0x1E66) & 0x8000) {
            const uint32_t at = ((uint32_t)rd16(0x0204) | (uint32_t)rd16(0x0206) << 16) +
                                ((uint32_t)rd16(0x1EC2) | (uint32_t)rd16(0x1EC4) << 16);
            wr16(0x0204, (uint16_t)at);
            wr16(0x0206, (uint16_t)(at >> 16));
            const uint32_t s1 = (uint32_t)bus_rd16(0x840000 + seg) + 0x003F;
            wr16(0x1EDE, (uint16_t)(s1 + bus_rd16(0x840010 + seg) + (s1 >> 16)));
            wr16(0x1EE0, bus_rd16(0x840012 + seg));
            wr16(0x020A, 0);
            wr16(0x020C, 0);
          } else {
            wr16(0x0226, (uint16_t)(rd16(0x1EE6) + rd16(0x0226)));
            wr16(0x023E, (uint16_t)(rd16(0x1EE6) + rd16(0x023E)));
            wr16(0x1EE6, 0);
          }
          break;
        case 0xF3D0:  // never run
          wr16(0x1E66, 0);
          break;
        default:  // $F380: nothing
          break;
      }
      wr16(0x1E5E, (uint16_t)(rd16(0x1E5E) + 0x0014));
      continue;
    }
    seg = (uint16_t)(rd16(0x019C) + rd16(0x1E60));
    if(segment_gap(seg) & 0x8000) return;
    wr16(0x1E60, (uint16_t)(rd16(0x1E60) + 0x0014));
    wr16(DP + 0x2A, (uint16_t)(rd16(DP + 0x2A) | 0x0002));
  }
}

// TG3000_ROUTINE($82:FA4F) player2_segment_step
void player2_segment_step(void) {
  static const SegmentPlayer second = {
    .place = 0x02D9, .place2 = 0x02F1, .jumpAt = 0x1EE2, .jumpBy = 0x1EE4, .cursor = 0x1E62,
    .cursor2 = 0x1E64, .rows = 0x436C, .rows2 = 0x43AC, .at0 = 0x02B3, .at2 = 0x02B5,
    .at4 = 0x02B7, .at6 = 0x02B9, .atA = 0x02BD, .atC = 0x02BF, .shiftLo = 0x1EC6,
    .shiftHi = 0x1EC8, .flags = 0x1E68, .pending = 0x1EE8, .handlers = 0x82FB10,
  };
  segment_step(&second);
}

// TG3000_ROUTINE($82:A9AF) player_segment_step_long
void player_segment_step_long(void) { player_segment_step(); }

// TG3000_ROUTINE($82:A9B3) player2_segment_step_long
void player2_segment_step_long(void) { player2_segment_step(); }

// TG3000_ROUTINE($82:AE15) oam_high_load
void oam_high_load(void) {
  uint16_t high[16];
  dsp4_high_table(high);  // $0006, native (dsp4-09o)
  const uint32_t y = rd16(DP + 0x8E);
  for(uint32_t i = 0; i < 32; i += 2) wr16(0x1776 + y + i, high[i / 2]);
  const uint16_t room = (uint16_t)(0x0200 - (uint16_t)(rd16(DP + 0x86) - rd16(DP + 0x8E)));
  if(room == 0) return;
  uint16_t n = (uint16_t)(room >> 2), at = rd16(DP + 0x86);
  do {
    wr16(0x1576 + (uint32_t)at, 0xE0E0);
    at = (uint16_t)(at + 4);
    n = (uint16_t)(n - 1);
  } while(n != 0);
}

// TG3000_ROUTINE($82:AEA4) oam_high_load2
// oam_high_load for the VS race's second sprite table: the chip's 16 words to $1BB6 + D+$8E,
// the unused sprites from D+$88 off screen in the table at $19B6.
void oam_high_load2(void) {
  uint16_t high[16];
  dsp4_high_table(high);  // $0006, native (dsp4-0e-2)
  const uint32_t y = rd16(DP + 0x8E);
  for(uint32_t i = 0; i < 32; i += 2) wr16(0x1BB6 + y + i, high[i / 2]);
  const uint16_t room = (uint16_t)(0x0200 - (uint16_t)(rd16(DP + 0x88) - rd16(DP + 0x8E)));
  if(room == 0) return;
  uint16_t n = (uint16_t)(room >> 2), at = rd16(DP + 0x88);
  do {
    wr16(0x19B6 + (uint32_t)at, 0xE0E0);
    at = (uint16_t)(at + 4);
    n = (uint16_t)(n - 1);
  } while(n != 0);
}

// $82:DDBF's overflow: the part's remaining entries dropped, then the `open` lists still
// open ended (native: the original drains the chip's answers and sends a 0 word each).
static void sprite_parts_drain(int open) {
  for(int i = 0; i < open; i++) dsp4_objects_list_end();
}

// One part's entries (native: dsp4_objects_part) to $1574 + *y, 4 bytes an entry. Returns
// false when *y reached D+$1A after one (the rest of the part's entries dropped).
static bool sprite_part_entries(uint16_t w, uint16_t a, uint16_t b, uint16_t* y) {
  uint16_t out[2][2];
  const unsigned n = dsp4_objects_part(w, a, b, out);
  for(unsigned i = 0; i < n; i++) {
    *y = (uint16_t)(*y + 2);
    wr16(0x1574 + (uint32_t)*y, out[i][0]);
    *y = (uint16_t)(*y + 2);
    wr16(0x1574 + (uint32_t)*y, out[i][1]);
    if(*y == rd16(DP + 0x1A)) return false;
  }
  return true;
}

// One list of parts from $7F:0000 + *x (the 0 word ending it left at *x), native. Returns
// false when the buffer filled (`open` lists ended).
static bool sprite_parts_list(uint16_t* x, uint16_t* y, int open) {
  uint16_t w = rd16(0x10000 + (uint32_t)*x);
  while(w != 0) {
    if(!sprite_part_entries(w, rd16(0x10002 + (uint32_t)*x), rd16(0x10004 + (uint32_t)*x), y)) {
      sprite_parts_drain(open);
      return false;
    }
    *x = (uint16_t)(*x + 6);
    w = rd16(0x10000 + (uint32_t)*x);
  }
  dsp4_objects_list_end();
  return true;
}

// TG3000_ROUTINE($82:DDBF) sprite_parts_stream
bool sprite_parts_stream(uint16_t x) {
  uint16_t y = rd16(DP + 0x84);
  bool full = !sprite_parts_list(&x, &y, 2);  // the first list's overflow: never run
  if(!full) {
    x = (uint16_t)(x + 2);
    full = !sprite_parts_list(&x, &y, 1);
  }
  wr16(DP + 0x84, y);
  return full;
}

// The object's graphics place: its slot's place plus its part set's offset (the row's place
// looked up in `sets`: $84:8000, or $84:8080 for sprite_put_rows_c).
static uint16_t sprite_parts_at(uint32_t sets) {
  const uint16_t d24 = rd16(DP + 0x24);
  const uint16_t place = rd16(0x6591 + (uint32_t)bus_rd16(0x860000 + (uint32_t)d24));
  const uint16_t set = (uint16_t)(bus_rd16(sets + (uint32_t)rd16(0x39EC + (uint32_t)rd16(DP + 0x14))) + d24);
  return (uint16_t)(place + bus_rd16(0x860002 + (uint32_t)set));
}

static bool sprite_put_rows(uint32_t first, uint32_t second, uint32_t third, uint32_t fourth, uint16_t flags,
                            uint32_t sets) {
  const uint32_t x = rd16(DP + 0x14);
  const uint16_t head[7] = {rd16(first + x), rd16(second + x), rd16(third + x), rd16(fourth + x),
                            rd16(DP + 0x20), rd16(DP + 0x22), (uint16_t)(rd16(DP + 0x26) | flags)};
  dsp4_objects_scenery(head);  // native
  return sprite_parts_stream(sprite_parts_at(sets));
}

// TG3000_ROUTINE($82:D934) sprite_put_rows_a
bool sprite_put_rows_a(void) { return sprite_put_rows(0x386C, 0x38EC, 0x35EC, 0x37EC, rd16(DP + 0x3A), 0x848000); }

// TG3000_ROUTINE($82:D988) sprite_put_rows_b
bool sprite_put_rows_b(void) { return sprite_put_rows(0x386C, 0x38EC, 0x366C, 0x386C, 0x1000, 0x848000); }

// TG3000_ROUTINE($82:CAE5) sprite_put_rows_c
bool sprite_put_rows_c(void) { return sprite_put_rows(0x37EC, 0x38EC, 0x35EC, 0x37EC, rd16(DP + 0x3A), 0x848080); }

// TG3000_ROUTINE($82:DCEC) object_sprite_kind0
bool object_sprite_kind0(uint16_t x) {
  wr16(DP + 0x24, bus_rd16(0x86AF06 + (uint32_t)x));
  const uint32_t o = rd16(DP + 0x1C);
  uint16_t at = (uint16_t)(rd8(0x8CB3 + o) << 4);
  if(at & 0x0800) at |= 0xF000;
  wr16(DP + 0x20, at);
  wr16(DP + 0x26, (uint16_t)(((rd16(0x8CB4 + o) & 0x0700) << 1) | rd16(DP + 0x26)));
  const uint32_t r = (uint16_t)(rd16(0x0024) - rd16(0x8CB6 + o)) & 0x003E;
  wr16(DP + 0x22, (uint16_t)(bus_rd16(0x84A200 + r) - 0x0040));
  if(sprite_put_rows_c()) return true;
  wr16(DP + 0x22, 0);
  wr16(DP + 0x24, 0xBC30);
  return sprite_put_rows_c();
}

// One list of parts from `base` + *x (bus addresses: $7F:0000 or $86:0000), as
// sprite_parts_list.
static bool sprite_parts_list_at(uint32_t base, uint16_t* x, uint16_t* y, int open) {
  uint16_t w = bus_rd16(base + *x);
  while(w != 0) {
    if(!sprite_part_entries(w, bus_rd16(base + (uint16_t)(*x + 2)), bus_rd16(base + (uint16_t)(*x + 4)), y)) {
      sprite_parts_drain(open);
      return false;
    }
    *x = (uint16_t)(*x + 6);
    w = bus_rd16(base + *x);
  }
  dsp4_objects_list_end();
  return true;
}

// TG3000_ROUTINE($82:DEA8) sprite_parts_stream_rom
bool sprite_parts_stream_rom(uint16_t x) {
  uint16_t y = rd16(DP + 0x84);
  bool full = !sprite_parts_list_at(0x860000, &x, &y, 2);  // the first list's overflow: never run
  if(!full) {
    x = (uint16_t)(x + 2);
    full = !sprite_parts_list_at(0x860000, &x, &y, 1);
  }
  wr16(DP + 0x84, y);
  return full;
}

// car_sprite_head's code with the player's height byte at `height_at` (map-fw-6)
static uint16_t car_sprite_head_at(uint16_t x, uint16_t y, uint32_t height_at) {
  uint16_t h = rd8(height_at);
  if(h & 0x0080) h |= 0xFF00;  // never run
  const uint16_t height = (uint16_t)(h + 0x0033 + rd16(DP + 0x34));
  const uint16_t frame = (uint16_t)(((rd16(0xFAB5 + (uint32_t)y) >> 1) & 0x007E) + rd16(0x39EC + (uint32_t)rd16(DP + 0x14)));
  const uint16_t head[9] = {rd16(0x386A + (uint32_t)x), 0x9000, rd16(0xFAB4 + (uint32_t)y), height, height, 0,
                            rd16(DP + 0x32), bus_rd16(tg3000_rom(0x83ACEC) + (uint32_t)frame), 0};
  const uint16_t answer = dsp4_objects_car(head);  // native
  wr16(DP + 0x2A, answer);
  return answer;
}

// TG3000_ROUTINE($82:D267) car_sprite_head
uint16_t car_sprite_head(uint16_t x, uint16_t y) { return car_sprite_head_at(x, y, 0x0243); }

// TG3000_ROUTINE($82:D863) car_sprite_head2
// car_sprite_head for mode 1's second player: its height byte at $02F6 (record $02B3 + $43); the
// same code byte for byte but for it (and a NOP fewer, its timing).
uint16_t car_sprite_head2(uint16_t x, uint16_t y) { return car_sprite_head_at(x, y, 0x02F6); }

// The object sprite's common setup: D+$24, D+$26's bits, D+$20 (see object_sprite_raised).
uint32_t object_sprite_setup(uint16_t x) {
  wr16(DP + 0x24, bus_rd16(0x86AF06 + (uint32_t)x));
  const uint32_t o = rd16(DP + 0x1C);
  wr16(DP + 0x26, (uint16_t)(((rd16(0x8CB4 + o) & 0x0700) << 1) | rd16(DP + 0x26)));
  uint16_t at = (uint16_t)(rd8(0x8CB3 + o) << 4);
  if(at & 0x0800) at |= 0xF000;
  wr16(DP + 0x20, at);
  return o;
}

// TG3000_ROUTINE($82:DAFD) object_sprite_raised
bool object_sprite_raised(uint16_t x) {
  wr16(DP + 0x24, bus_rd16(0x86AF06 + (uint32_t)x));
  const uint32_t o = rd16(DP + 0x1C);
  uint16_t at = (uint16_t)(rd8(0x8CB3 + o) << 4);
  if(at & 0x0800) at |= 0xF000;
  wr16(DP + 0x20, at);
  wr16(DP + 0x26, (uint16_t)(((rd16(0x8CB4 + o) & 0x0700) << 1) | rd16(DP + 0x26)));
  const uint16_t lift = (uint16_t)((rd16(0x8CB5 + o) & 0x00F0) >> 1);
  const uint32_t row = (uint16_t)(rd16(0x0024) - rd16(0x8CB6 + o)) & 0x003E;
  wr16(DP + 0x22, (uint16_t)(bus_rd16(0x84A200 + row) - lift - 0x0020));
  return sprite_put_rows_a();
}

// TG3000_ROUTINE($82:DB4D) object_sprite_flat
bool object_sprite_flat(uint16_t x) {
  const uint32_t o = object_sprite_setup(x);
  wr16(DP + 0x22, 0);
  return (rd16(0x8CB5 + o) & 0x0010) ? sprite_put_rows_b() : sprite_put_rows_a();
}

// D+$20 negated, or less $80.
void sprite_place_negate(void) { wr16(DP + 0x20, (uint16_t)-rd16(DP + 0x20)); }
void sprite_place_back(void) { wr16(DP + 0x20, (uint16_t)(rd16(DP + 0x20) - 0x0080)); }

// TG3000_ROUTINE($82:DB87) object_sprite_group
bool object_sprite_group(uint16_t x) {
  wr16(DP + 0x24, bus_rd16(0x86AF06 + (uint32_t)x));
  const uint32_t o = rd16(DP + 0x1C);
  wr16(DP + 0x26, (uint16_t)(((rd16(0x8CB4 + o) & 0x0700) << 1) | rd16(DP + 0x26)));
  const uint16_t handler = code_us(0x82, bus_rd16(tg3000_rom(0x82DBAA) + (uint32_t)((rd16(0x8CB5 + o) & 0x0030) >> 3)));
  uint16_t at = (uint16_t)(rd8(0x8CB3 + o) << 4);
  if(at & 0x0800) at |= 0xF000;  // kind 2's: never run
  wr16(DP + 0x20, at);
  wr16(DP + 0x22, 0);
  if(handler == 0xDBF5) {  // kind 1: _a and _b at p, then at -p
    if(sprite_put_rows_a() || sprite_put_rows_b()) return true;
    sprite_place_negate();
    if(sprite_put_rows_a()) return true;
    return sprite_put_rows_b();
  }
  bool (*put)(void) = handler == 0xDC27 ? sprite_put_rows_b : sprite_put_rows_a;
  if(put()) return true;
  sprite_place_negate();
  if(put()) return true;
  sprite_place_back();
  if(put()) return true;
  sprite_place_negate();
  return put();
}

// TG3000_ROUTINE($82:DA48) object_sprite_shadowed
bool object_sprite_shadowed(uint16_t x) {
  wr16(DP + 0x24, bus_rd16(0x86AF06 + (uint32_t)x));
  const uint32_t o = rd16(DP + 0x1C);
  uint16_t at = (uint16_t)(rd8(0x8CB3 + o) << 4);
  if(at & 0x0800) at |= 0xF000;
  wr16(DP + 0x20, at);
  wr16(DP + 0x26, (uint16_t)(((rd16(0x8CB4 + o) & 0x0700) << 1) | rd16(DP + 0x26)));
  const uint32_t r = (uint16_t)(rd16(0x0024) - rd16(0x8CB6 + o)) & 0x003E;
  wr16(DP + 0x22, (uint16_t)(bus_rd16(0x84A200 + r) - 0x0040));
  const bool second_b = (rd16(0x8CB5 + r) & 0x0010) != 0;  // indexed by r, as the original
  if(sprite_put_rows_a()) return true;
  wr16(DP + 0x22, 0);
  wr16(DP + 0x24, 0xBC30);
  return second_b ? sprite_put_rows_b() : sprite_put_rows_a();
}

// TG3000_ROUTINE($81:8527) sprite_part_put
bool sprite_part_put(uint16_t x, uint16_t* y) {
  return !sprite_part_entries(x, (uint16_t)(rd16(DP + 0x32) - 8), rd16(DP + 0x16), y);  // full: never run
}

// TG3000_ROUTINE($81:8487) sprite_bar_put
bool sprite_bar_put(uint16_t length, uint16_t at, uint16_t d32) {
  if(length == 0) {  // both lists ended
    dsp4_objects_list_end();
    dsp4_objects_list_end();
    return false;
  }
  wr16(DP + 0x32, d32);
  const uint16_t saved14 = rd16(DP + 0x14), saved16 = rd16(DP + 0x16);
  wr16(DP + 0x14, (uint16_t)(length | 1));
  wr16(DP + 0x16, (uint16_t)(at - (rd16(DP + 0x14) >> 1)));
  uint16_t y = rd16(DP + 0x84);
  dsp4_objects_list_end();  // the first list
  uint16_t part = 0x20F6;
  for(;;) {
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) - 8));
    if(rd16(DP + 0x14) & 0x8000) break;
    if(sprite_part_put(part, &y)) goto full;
    wr16(DP + 0x16, (uint16_t)(rd16(DP + 0x16) + 8));
    part = 0x20F7;
  }
  wr16(DP + 0x16, (uint16_t)(rd16(DP + 0x14) + rd16(DP + 0x16)));
  if(sprite_part_put(0x60F6, &y)) goto full;
  wr16(DP + 0x16, saved16);
  wr16(DP + 0x14, saved14);
  dsp4_objects_list_end();
  wr16(DP + 0x84, y);
  return false;
full:  // never run: the part's other entries dropped, the list ended
  dsp4_objects_list_end();
  wr16(DP + 0x84, y);
  return true;
}

// TG3000_ROUTINE($85:9ADB) race_grid_setup
void race_grid_setup(void) {
  wr16(DP + 0x18, 0x00B9);
  wr16(DP + 0x1A, 0);
  wr16(DP + 0x1C, 0);
  wr16(DP + 0x16, 0x0040);
  wr16(DP + 0x14, (uint16_t)(rd16(0x019A) - 0x0014));
  const uint16_t variant = rd16(0x03DD) & 0x0003;
  uint16_t ahead = bus_rd8(0x859FA7 + variant);
  wr16(DP + 0x1E, ahead);
  const uint32_t t = (uint16_t)(rd16(0x047B) << 1);
  const uint32_t table = variant == 0 ? 0x859EEB : variant == 1 ? 0x859E8D : 0x859E2F;  // variant 0: never run
  wr16(DP + 0x1E, (uint16_t)(bus_rd16(table + t) + ahead));
  wr16(DP + 0x20, bus_rd16(0x859F49 + t));
  wr16(DP + 0x22, (uint16_t)((rd16(0x0391) & 0xFF00) << 1));
  wr16(DP + 0x24, (uint16_t)((rd16(0x03C0) & 0xFF00) << 1));
  for(uint32_t x = 0, y = 0; y != 0x28; x += 0x35, y += 2) {
    wr16(0xFADD + x, rd16(DP + 0x1C));
    wr16(DP + 0x1C, (uint16_t)(rd16(DP + 0x1C) + 1));
    static const uint16_t cleared[] = {0xFAB5, 0xFAB7, 0xFABD, 0xFABF, 0xFAB9, 0xFABB, 0xFAC5, 0xFADE};
    for(unsigned i = 0; i < sizeof cleared / sizeof cleared[0]; i++) wr16(cleared[i] + x, 0);
    wr16(0xFAD3 + x, 0xFFFF);
    wr16(0xFAE0 + x, rd16(0x019C));
    wr16(0xFAE2 + x, 0x7000);
    wr16(0xFACB + x, 0);
    wr16(DP + 0x18, 0);  // (0 - 5, negative, kept at 0)
    uint16_t lane = rd16(DP + 0x1A);
    wr16(0xFAD1 + x, lane);
    do {
      lane = (uint16_t)(lane + 0x0200);
      if(lane == 0x0E00) lane = 0;
    } while(lane == rd16(DP + 0x22) || lane == rd16(DP + 0x24));
    wr16(DP + 0x1A, lane);
    const uint16_t r = (uint16_t)(rng_next_long(0) & 0x001F);
    wr16(0xFAD7 + x, (uint16_t)(bus_rd16(0x859DDF + y) - r - rd16(DP + 0x1E)));
    wr16(0xFAD9 + x, (uint16_t)(bus_rd16(0x859E07 + y) - rd16(DP + 0x20)));
    uint16_t drift;
    for(;;) {
      drift = rng_next_long(0);
      if((uint16_t)(drift - 0xFFF0) & 0x8000) break;
      if(!((uint16_t)(drift - 0x0010) & 0x8000)) break;
    }
    drift &= 0x81FF;
    if(drift & 0x8000) drift |= 0xFE00;
    wr16(0xFADB + x, drift);
  }
  wr16(0xFAD1, (uint16_t)((rd16(0x0391) & 0xFF00) << 1));
  wr16(0xFB06, (uint16_t)((rd16(0x03C0) & 0xFF00) << 1));
  wr16(DP + 0x16, 0x0040);
  wr16(DP + 0x14, (uint16_t)(rd16(0x019A) - 0x0014));
  for(uint32_t y = 0; y != 0x28; y += 2) {
    const uint32_t x = rd16(0x1E6A + y);
    wr16(0xFAB6 + x, rd16(DP + 0x14));
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 1));
    wr16(0xFABB + x, rd16(DP + 0x16));
    wr16(DP + 0x16, (uint16_t)(rd16(DP + 0x16) ^ 0xFF80));
  }
  wr16(DP + 0x14, 0);
  wr16(DP + 0x16, 0);
  for(uint32_t y = 0; y != 0x28; y += 2) {
    const uint32_t x = rd16(0x1E6A + y);
    wr16(0xFAE6 + x, rd16(DP + 0x14));
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 0x0600));
    wr16(0xFAE8 + x, rd16(DP + 0x16));
    wr16(DP + 0x16, (uint16_t)(rd16(DP + 0x16) + 0x0300));
  }
  wr16(0xFADE, 2);
  wr16(0xFB13, 2);
  wr16(0xFED9, 0xFFFF);
  wr16(0xFEDB, 0x7FFF);
  uint32_t p = (rd16(0xFAB5) | (uint32_t)rd16(0xFAB7) << 16) - 0x4040;
  wr16(0x0225, (uint16_t)p);
  wr16(0x0227, (uint16_t)(p >> 16));
  wr16(0xFAC5, 2);
  p = (rd16(0xFAEA) | (uint32_t)rd16(0xFAEC) << 16) - 0x4040;
  wr16(0x02D8, (uint16_t)p);
  wr16(0x02DA, (uint16_t)(p >> 16));
  wr16(0xFAFA, 4);
  wr16(0x023E, (uint16_t)(rd16(0x0226) - 0x0020));
  wr16(0x02F1, (uint16_t)(rd16(0x02D9) - 0x0020));
  wr16(0xFED9, 0xFFFF);
  wr16(0xFEDB, 0x7FFF);
  wr16(0x1E92, 0x0424);
  wr16(0x1EDE, 0xFFFF);
  wr16(0x1EE2, 0xFFFF);
  race_section_seek_1();
  race_section_seek_2();
  player_segment_step_long();
  player2_segment_step_long();
  wr16(0x1EE6, 0);
  wr16(0x1EE8, 0);
  wr16(0x1EDE, 0xFFFF);
  wr16(0x1EE2, 0xFFFF);
  wr16(0x0204, rd16(0xFAB9));
  wr16(0x0206, rd16(0xFABB));
  wr16(0x02B7, rd16(0xFAB9 + 0x35));
  wr16(0x02B9, rd16(0xFABB + 0x35));
}

// TG3000_ROUTINE($82:8342) race_wrapper_head
// The race wrapper's head (its long entry, after SEI, PHD, PHB and DB = $83), up to the mode's call
// ($82:83B8): NMI and the pads on, HDMA off (its 16-bit STZ $420B), a frame's wait, the IRQ vector
// ($83:8623); $000C-$00FF and $0200-$02FF cleared; the track's settings; $0196 and $019A cleared;
// $7E:4CD9 = 0, $7E:4CDB = $FFFF, then $7E:4CDD-$7E:4CFB cleared. Then the mode's routine by
// $03DC & 3 (0: the race, 2: the VS race) runs.
void race_wrapper_head(void) {
  platform_set_interrupts(0x81);
  video_hdma_enable(0x00);
  wait_frames(1);
  wr16(0x0001, 0x8623);
  wr8(0x0003, 0x83);
  for(uint16_t x = 0x000C; x != 0x0100; x = (uint16_t)(x + 2)) wr16(x, 0);
  for(uint16_t x = 0x0000; x != 0x0100; x = (uint16_t)(x + 2)) wr16((uint16_t)(0x0200 + x), 0);
  track_settings_load();
  wr16(0x0196, 0);
  wr16(0x019A, 0);
  wr16(0x4CD9, 0x0000);
  wr16(0x4CDB, 0xFFFF);
  for(uint16_t x = 0x0020; x != 0; x = (uint16_t)(x - 2)) wr16((uint16_t)(0x4CDB + x), 0);
}

// $82:8428, the race wrapper's mode 0: the setup's pieces, then the race loop ($82:8645) until
// race_frame_rest says the race is over, then its way out. The debug track select (two-race-55)
// ends with a JMP back to race_load: the race again, on the chosen track.
static bool raceRestart;
void race_mode_one(void) {
  for(;;) {
    race_load();
    race_sound();
    race_track_build();
    race_track_start();
    do {
      race_frame_head();
      race_frame_wait();
      race_frame_body();
    } while(!race_frame_rest());
    if(!raceRestart) break;
    raceRestart = false;
  }
  race_end();
}
static void race_debug_select_hud(void) {  // once a frame: $00B8 bit 2 clear (the NMI clears it)
  if(!(rd16(0x00B8) & 0x0004)) {
    race_hud_digits();
    wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0004));
  }
}

void race_debug_select(void) {
  wr16(0x1E94, rd16(0x047B));
  race_debug_select_hud();
  for(;;) {
    if(pad_take(0x0010)) {
      wr16(0x1E94, (uint16_t)(rd16(0x1E94) + 1));
      if(!((uint16_t)(rd16(0x1E94) - 0x002F) & 0x8000)) wr16(0x1E94, 0);
    }
    if(pad_take(0x0020)) {
      wr16(0x1E94, (uint16_t)(rd16(0x1E94) - 1));
      if(rd16(0x1E94) & 0x8000) wr16(0x1E94, 0x002E);
    }
    if(pad_take(0x0040)) sound_request((uint16_t)(rd16(0x1E94) | 0xFF00), 0x1000);
    if(pad_take(0x2000)) break;
    race_debug_select_hud();  // the next pass's head
    // the original polls: the pads and $00B8 change at the NMI, which lands in the pad tests
    // (most of a pass): that pass's tests see the new pads, the next pass draws the HUD
    platform_wait_vblank();
  }
  wr16(0x047B, rd16(0x1E94));
  wr16(0x1E94, 0xFFFF);
  wr16(0x0148, 0);
  wr16(0x0146, 0xFF00);
  wr16(0x03E0, 0xFFFF);
  while(rd16(0x0146) != 0) platform_wait_vblank();
  while(rd16(0x00B8) & 0x0003) platform_wait_vblank();
  wait_frames(1);
  wr8(0x0007, 0x83);  // (after SEI)
  wr16(0x0005, 0x8B8E);
  wr16(0x0008, 0x838A);
  for(uint16_t i = 0; i < 10; i++) wr16((uint16_t)(0x0446 + 2 * i), (uint16_t)(0x0100 + 0x0202 * i));
  wait_frames(1);
}

// $82:8342 whole: the mode's routine from the table at $82:8418 (three entries).
void race_wrapper(void) {
  race_wrapper_head();
  switch(rd16(0x03DC) & 3) {
  case 0: race_mode_one(); break;
  case 2: race_mode_vs(); break;
  case 1: race_mode_1(); break;  // (map-fw-29)
  default: tg3000_unported("$82:8418: the race wrapper's mode 3 (past its table)"); break;
  }
  race_wrapper_tail();
}

// TG3000_ROUTINE($82:83BB) race_wrapper_tail
// The race wrapper after the mode's routine, up to its PLB, PLD and RTL ($82:8415): the two
// players' places kept ($03AB, $03DA); a frame's wait; the race's counters and requests cleared;
// the menus' vectors (NMI $80:8934, IRQ $80:8807, its trampoline $80:89B2).
void race_wrapper_tail(void) {
  wr16(0x03AB, rd16(0x027C));
  wr16(0x03DA, rd16(0x032F));
  wait_frames(1);
  static const uint16_t zero[] = {0x0026, 0x0196, 0x0198, 0x019A, 0x002A, 0x0028, 0x01FB, 0x01FC, 0x02FB, 0x02FC,
                                  0x1B24, 0x1B26};
  for(unsigned i = 0; i < sizeof zero / sizeof zero[0]; i++) wr16(zero[i], 0);
  wr16(0x0008, 0x8934);
  wr16(0x0001, 0x8807);
  wr8(0x0003, 0x80);
  wr16(0x0005, 0x89B2);
  wr8(0x0007, 0x80);
}

// TG3000_ROUTINE($82:8428) race_load
// The race setup's first piece, entered from the race wrapper's mode table ($82:8418, mode 0), up to
// the test of $047C at $82:854B: the screen image; the race's interrupt vectors (NMI $83:838A,
// IRQ $85:8377, its trampoline $85:95BD); the fixed colour; the track's settings and tiles;
// race_state_reset; $7E:FAFA cleared and two bits of $7E:FB13; 13 bytes from $85:8AAE to
// $7E:4CCC; the track's segments; the graphics (the car's by $01E4) unpacked to VRAM and to
// $7F:0000; the track's sky row; the blocks, the backdrop, the HUD rows; 32 colours from
// $8D:8B70; the HUD's tiles. The rest of the setup waits on the sound loader (not ported).
void race_load(void) {
  video_load_screen_long(0x8396DD);
  wr16(0x0008, 0x838A);
  wr16(0x0005, 0x95BD);
  wr8(0x0007, 0x85);
  wr16(0x0001, 0x8377);
  wr8(0x0003, 0x85);
  video_set_fixed_color(0x25);
  video_set_fixed_color(0x4B);
  video_set_fixed_color(0x8A);
  track_settings_load();
  track_tiles_load(rd16(0x047B));
  race_state_reset();
  wr16(0xFAFA, 0);
  wr16(0xFB13, (uint16_t)(rd16(0xFB13) & 0xFF7D));
  for(int i = 0; i < 13; i++) wr8((uint16_t)(0x4CCC + i), bus_rd8(0x858AAE + (uint32_t)i));
  track_segments_load(DP);
  const uint32_t gfx = tg3000_rom(0x8F85F5);
  decompress_to_vram(DP, (uint8_t)(gfx >> 16), (uint16_t)gfx, 0x5AC0);
  const uint16_t car = rd16(0x01E4);
  if(car & 0x8000) decompress_to_vram(DP, 0x9D, 0x9F2A, 0x0000);
  else if(car != 0) decompress_to_vram(DP, 0x9C, 0xA04F, 0x0000);
  else decompress_to_vram(DP, 0x9C, 0x9093, 0x0000);
  uint16_t end;
  const uint32_t blocks = tg3000_rom(0x878B3D);
  decompress(DP, (uint8_t)(blocks >> 16), (uint16_t)blocks, 0x7F, 0x0000, &end);
  wr16(0x10078, bus_rd16(tg3000_rom(0x83A484) + (uint32_t)(uint16_t)(rd16(0x1F06) << 1)));
  tile_block_5x5(0x30F4);
  wr16(DP + 0x14, 0x007F);  // (the uploads' bank, kept in D+$14 as the original does)
  upload_vram_now(0x7C00, 0x7F, 0x0000, 0x0700);
  track_backdrop_load(DP);
  track_block_triple(DP);
  wr16(DP + 0x14, 0x007E);
  upload_vram_now(0x57A0, 0x7E, 0x217C, 0x0190);
  wr16(DP + 0x14, 0x007E);
  upload_vram_now(0x5868, 0x7E, 0x217C, 0x0190);
  const uint32_t colours = tg3000_rom(0x8D8B70);
  upload_cgram_now(0x00, (uint8_t)(colours >> 16), (uint16_t)colours, 0x0040);
  decompress_to_vram(DP, 0x99, 0xB3D5, 0x0EE0);
}

// TG3000_ROUTINE($82:854B) race_sound
void race_sound(void) {
  if(rd16(0x047C) & 0x8000) return;
  wait_03e0();
  sound_load_race(DP);
  wr8(SOUND_VOLUME, 0x7F);
  wr8(0x045F, (uint8_t)(((rd8(0x03DD) & 0x04) >> 2) ^ 1));
}

// TG3000_ROUTINE($82:856D) race_track_build
// The race setup's piece after the sound loader, up to its first wait ($82:85D6): the clocks and
// counters cleared (D = $0100: $3E and $013E both; the overlapping words at $005A-$0060 in the
// original's order); the map, the track and its objects, the HUD's markers.
void race_track_build(void) {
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
  static const uint8_t dp_words[] = {0x5A, 0x0D, 0x4C, 0x4E, 0x50, 0x52, 0x54, 0x56, 0x58};
  for(unsigned i = 0; i < sizeof dp_words; i++) wr16((uint16_t)(DP + dp_words[i]), 0);
  uint16_t end;
  track_map_load(DP, &end);
  track_setup_load();
  track_rows_build();
  track_objects_stream();
  hud_markers_write();
}

// TG3000_ROUTINE($82:85D6) race_track_start
// The setup's rest, up to the race loop ($82:8645): a frame's wait; the sizes of DMA slots 1-3
// cleared; the race's vectors (NMI $83:83CE); the road's first frame; the fade in and the
// countdown's start; another frame's wait; the announcement; the interrupts on (CLI); the
// player's message (the demo's $43: never run, decoded from the ROM).
void race_track_start(void) {
  race_track_start_head();
  race_road_frame_alt();
  race_track_start_tail();
}

// (race_track_start's row runs this head alone, up to the JSL to race_road_frame_alt, $82:8608:
// dsp4-01t, the road's first frame on an unknown rounding)
void race_track_start_head(void) {
  wait_frames(1);
  dma_stream_size(1, 0);
  dma_stream_size(2, 0);
  dma_stream_size(3, 0);
  wr16(0x0008, 0x83CE);
  wr16(0x0001, 0x8377);
  wr16(0x0005, 0x95BD);
  wr8(0x0003, 0x85);
  wr8(0x0007, 0x85);
  road_rows_build_call();
}

// TG3000_ROUTINE($82:860C) race_track_start_tail
// After the road's first frame: the fade in and the countdown's start; a frame's wait; the
// announcement; the interrupts on (CLI); the player's message.
void race_track_start_tail(void) {
  wr16(0x0148, 0x0F00);
  wr16(0x0146, 0x0080);
  wr16(0x1ECE, 0x8001);
  wr16(0x00BA, 0);
  wr16(0x1E9E, 1);
  wait_frames(1);
  sound_request(0x0012, 0x4000);  // then CLI
  wr16(0x0233, (rd16(0x047C) & 0x8000) ? 0x0043 : 0x003D);
}

// The race setup's track piece whole ($82:856D up to the race loop).
void race_track(void) {
  race_track_build();
  race_track_start();
}

// TG3000_ROUTINE($82:8645) race_frame_head
// The race loop's head, up to its wait ($82:8656): the countdown, the player's frame, the other
// cars' frame, the speed and band words.
void race_frame_head(void) {
  race_countdown();
  player1_frame();
  race_cars_frame();
  engine_sound_update();
}

// TG3000_ROUTINE($82:8656) race_frame_wait
// The race loop's wait: until the NMI has taken the last frame ($00B8 bit 0 cleared).
void race_frame_wait(void) {
  while(rd16(0x00B8) & 0x0001) platform_wait_vblank();
}

// TG3000_ROUTINE($82:865B) race_frame_body
// The race loop's body after its wait, up to the frame drawn ($82:867B): the player's segment, the
// road's rows and shift, the places; the HUD's digits once per drawn frame; the frame drawn.
void race_frame_body(void) {
  player_segment_step();
  road_rows_build_call();
  road_shift_frame_call();
  race_positions_update();
  if(!(rd16(0x00B8) & 0x0004)) {
    race_hud_digits();
    wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0004));
  }
  race_frame_draw();
}

// TG3000_ROUTINE($82:867B) race_frame_rest
// The race loop's rest, up to the jump back ($82:8773): the frame flagged for the NMI; the frames
// it took kept ($1E9E); the demo's end on any button (never run),
// the Start button's pause, the Select button's way out (never run: a trap, $82:878A); after the
// race (bit 2 of $0244, or $1F08 at 10), the cars' places kept for the results and the fade out.
// Returns true when the loop ends (the fade done: $82:8776).
static bool raceQuit;  // two-race-33: the pause quit (L and R): the loop leaves at $82:877F

bool race_frame_rest(void) {
  wr16(0x00B8, (uint16_t)(rd16(0x00B8) | 0x0001));
  const uint16_t frames = rd16(0x00BA);
  if(rd16(0x047C) & 0x8000) {  // the demo: any button ends it (never run)
    if((rd16(0x000C) | rd16(0x0010) | rd16(0x0014) | rd16(0x0018)) & 0xFFF0) {
      wr16(0x047D, (uint16_t)(rd16(0x047D) & ~0x007F));
      wr16(0x0148, 0);
      wr16(0x0146, 0xFF80);
    }
  } else {
    const bool start = (rd16(0x000E) & 0x1000) != 0;
    wr16(0x000E, (uint16_t)(rd16(0x000E) & ~0x1000));
    // two-race-33: the pause's L and R quit pops its return address and jumps to $82:877F,
    // race_end past race_order_sort: the loop ends here
    if(start && rd16(0x014A) == 0x0F00 && race_pause()) {
      raceQuit = true;
      return true;
    }
  }
  if(rd16(0x03E2) & 0x0004) {
    const bool select = (rd16(0x000E) & 0x2000) != 0;
    wr16(0x000E, (uint16_t)(rd16(0x000E) & ~0x2000));
    if(select) {  // two-race-55: the debug track select, then the race again (race_mode_one)
      race_debug_select();
      raceRestart = true;
      return true;
    }
  }
  wr16(0x00BA, 0);
  wr16(0x1E9E, frames);
  if((rd16(0x0244) & 0x0004) || rd16(0x1F08) >= 0x000A) {  // the race over
    uint16_t t = rd16(0x1ED0);
    if(t == 0) {
      if(!(rd16(0x0244) & 0x0004)) wr16(0x0233, 0x003C);  // (never run)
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

// TG3000_ROUTINE($82:8776) race_end
// The race loop's way out: the cars ordered for the results (not in the demo), HDMA off and the
// interrupts off (SEI), a frame's wait; the race setup returns.
void race_end(void) {
  const bool quit = raceQuit;  // (two-race-33: the pause quit enters at $82:877F: no results' order)
  raceQuit = false;
  if(!quit && !(rd16(0x047C) & 0x8000)) {
    uint16_t x, y;
    race_order_sort(&x, &y);
  }
  video_hdma_enable(0x00);  // (its 16-bit STZ $420B: no DMA kicked, and HDMA off)
  wait_frames(1);  // (after SEI)
}

// TG3000_ROUTINE($82:A28B) race_state_reset
void race_state_reset(void) {
  wr16(0x00B4, 0);
  wr16(0x00B6, 0);
  wr16(0x00B8, 0);
  wr16(0x028B, 0x0040);
  wr16(0x028D, 0xFFC0);
  if((rd16(0x03DC) & 0x0030) != 0x0030) {
    wr16(0x03C2, rd16(0x0393));
    wr16(0x03C4, rd16(0x0395));
    if((rd16(0x0393) & 0x00FF) != 0x0005) wr16(0x03C2, (uint16_t)(rd16(0x03C2) + 1));
  }
  wr16(0x1ED0, 0);
  wr16(0x025C, 0);
  wr16(0x030F, 0);
  wr16(0x027C, 0x001C);
  wr16(0x032F, 0x001C);
  wr16(0x1F18, 0xFFFF);
  wr16(0x1F1A, 0xFFFF);
  wr16(0x1F24, 0xFFFF);
  wr16(0x1F26, 0xFFFF);
  wr16(0x0216, 0);
  wr16(0x0218, 0);
  wr16(0x02C9, 0);
  wr16(0x02CB, 0);
  wr16(0x0278, 0);
  wr16(0x027A, 0);
  wr16(0x032B, 0);
  wr16(0x032D, 0);
  wr16(0x0253, 0);
  wr16(0x0306, 0);
  wr16(0x0223, 0);
  wr16(0x02D6, 0);
  wr16(0x0285, 0);
  wr16(0x0338, 0);
  wr16(0x1F08, 0);
  wr16(0x1F0A, 0);
  wr16(0x1F0C, 0);
  wr16(0x4E3D, 0x0000);
  wr16(0x4E3F, 0x0000);
  wr16(0x4E41, 0x0000);
  wr16(0x4E43, 0x0000);
  wr16(0x0233, 0x0001);
  wr16(0x02E6, 0x0001);
  wr16(0x0295, 0x0001);
  wr16(0x0348, 0x0001);
  wr16(0x1F0E, 0);
  wr16(0x1F10, 0);
  wr16(0x1F12, 0);
  wr16(0x1F14, 0);
  wr16(0x0231, 0);
  wr16(0x02E4, 0);
  wr16(0x0258, 0x0028);
  wr16(0x030B, 0x0028);
  wr16(0x0256, 0xFFFF);
  wr16(0x0309, 0xFFFF);
  wr16(0x025A, 0);
  wr16(0x030D, 0);
  wr16(0x1F32, (uint16_t)(rd16(0x1F32) & ~0x00FF));
  wr16(0x1E94, 0x8000);
  wr16(0x1ECE, 0);
  wr16(0x021F, 0);
  wr16(0x02D2, 0);
  wr16(0x0244, 0x0001);
  wr16(0x02F7, 0x0001);
  wr16(0x0221, 0);
  wr16(0x02D4, 0);
  wr16(0x021A, 0);
  wr16(0x02CD, 0);
  wr16(0x0212, 0);
  wr16(0x0214, 0);
  wr16(0x02C5, 0);
  wr16(0x02C7, 0);
  wr16(0x1E5E, 0);
  wr16(0x1E62, 0);
  wr16(0x1E60, 0);
  wr16(0x1E64, 0);
  wr16(0x1E54, 0);
  wr16(0x1E5A, 0);
  wr16(0x023A, 0x0300);
  wr16(0x02ED, 0x0300);
  wr16(0x00E8, 0x000C);
  wr16(0x00E6, 0x0008);
  wr16(0x00E4, 0x0004);
  wr16(0x00E0, 0x0000);
  wr16(0x1E2E, 0x06C2);
  wr16(0x1E32, 0x06E0);
  wr16(0x1E36, 0x06FE);
  wr16(0x1E3A, 0x071C);
  wr16(0x1E30, 0x073A);
  wr16(0x1E34, 0x0758);
  wr16(0x1E38, 0x0776);
  wr16(0x1E3C, 0x0794);
  wr16(0x00BE, 0);
  wr16(0x00C0, 0);
  wr16(0x00BC, 0);
  wr16(0x0486, 0);
  wr16(0x00C4, 0);
  wr16(0x00C6, 0);
  wr16(0x00C2, 0);
  wr16(0x050E, 0);
  wr16(0x0176, 0);
  wr16(0x017A, 0);
  wr16(0x0208, 0);
  wr16(0x02BB, 0);
  wr16(0x026A, 0);
  wr16(0x031D, 0);
  wr16(0x0200, 0);
  wr16(0x0202, 0);
  wr16(0x02B3, 0);
  wr16(0x02B5, 0);
  wr16(0x0262, 0);
  wr16(0x0264, 0);
  wr16(0x0315, 0);
  wr16(0x0317, 0);
  wr16(0x023E, 0);
  wr16(0x02F1, 0);
  wr16(0x0210, 0);
  wr16(0x02C3, 0);
  wr16(0x0272, 0);
  wr16(0x0325, 0);
  wr16(0x0225, 0);
  wr16(0x0227, 0);
  wr16(0x02D8, 0);
  wr16(0x02DA, 0);
  wr16(0x0242, 0);
  wr16(0x02F5, 0);
  wr16(0x027E, 0x8000);
  wr16(0x0331, 0x8000);
  // 8-bit stores
  wr8(0x024E, 0x04);
  wr8(0x0301, 0x04);
  wr8(0x024F, 0);
  wr8(0x0302, 0);
  wr8(0x0251, 0x04);
  wr8(0x0304, 0x04);
  wr8(0x0252, 0x04);
  wr8(0x0305, 0x04);
  wr8(0x0250, 0x96);
  wr8(0x0303, 0x96);
  wr8(0x0280, 0);
  wr8(0x0333, 0);
  wr16(0x014C, 0);
  wr16(0x014E, 0);
  wr16(0x025C, rd8(0x024E));
  wr16(0x030F, rd8(0x0301));
  wr16(0x0240, 0);
  wr16(0x02F3, 0);
  wr16(0x003E, 0);
  wr16(0x0040, 0);
  wr16(0x00FE, 0);
  wr16(0x0100, 0);
  wr16(0x01A0, 0);
  wr16(0x01A2, 0);
  wr16(0x01A4, 0);
  wr16(0x01A6, 0);
  wr16(0x1E02, 0);
  wr16(0x1E0A, 0);
  wr16(0x0204, 0);
  wr16(0x0206, 0);
  wr16(0x02B7, 0);
  wr16(0x02B9, 0);
  wr16(0x020A, 0);
  wr16(0x02BD, 0);
  wr16(0x020C, 0);
  wr16(0x02BF, 0);
  static const uint16_t tables[] = {0x272C, 0x282C, 0x2B2C, 0x2C2C, 0x292C, 0x2A2C, 0x2D2C, 0x2E2C};
  for(uint32_t x = 0; x < 8; x += 2)
    for(unsigned i = 0; i < sizeof tables / sizeof tables[0]; i++) wr16(tables[i] + x, 0x18A6);
  // the colour offsets: each 5-bit channel less 6, 7, 8
  uint16_t v = rd16(0x6A33);
  wr16(0x4E55, (uint16_t)(((v & 0x001F) - 6) | 0x0020));
  wr16(0x4E57, (uint16_t)((((v & 0x03E0) >> 5) - 7) | 0x0040));
  wr16(0x4E59, (uint16_t)((((v & 0x7C00) >> 10) - 8) | 0x0080));
  v = rd16(0x6B33);
  wr16(0x4E5B, (uint16_t)((v & 0x001F) - 6));
  wr16(0x4E5D, (uint16_t)(((v & 0x03E0) >> 5) - 7));
  wr16(0x4E5F, (uint16_t)(((v & 0x7C00) >> 10) - 8));
  for(uint32_t y = 0; y < 0x14; y++)  // the cars' order: their record offsets
    wr16(0x1E6A + 2 * y, (uint16_t)dsp4_multiply((int16_t)rd8(0x0446 + y), 0x0035));
  race_grid_setup();
  const uint32_t slots = tg3000_rom(0x83A411);
  wr16(0x00EA, (uint16_t)slots);
  for(uint32_t i = 0; i < 0x11; i++) wr8(0x4CCC + i, bus_rd8(slots + i));
  uint16_t at = (uint16_t)((uint16_t)dsp4_multiply(0x001E, (int16_t)rd8(0x0392)) + 0xA118);
  for(uint32_t i = 0; i < 0x1E; i++) wr8(0x2140 + i, bus_rd8(0x850000 + (uint32_t)(uint16_t)(at + i)));
  at = (uint16_t)((uint16_t)dsp4_multiply(0x001E, (int16_t)rd8(0x03C1)) + 0xA118);
  for(uint32_t i = 0; i < 0x1E; i++) wr8(0x215E + i, bus_rd8(0x850000 + (uint32_t)(uint16_t)(at + i)));
  track_palettes_load(DP);
  wr16(0x1E66, 0);
  wr16(0x1E68, 0);
  for(uint32_t i = 0; i < 0x28; i++) {
    const uint16_t w = bus_rd16(tg3000_rom(0x97A2B8) + 2 * i);
    for(uint32_t k = 0; k < 8; k += 2) wr16(0x2000 + 8 * i + k, w);
  }
  wr16(DP + 0x14, 0);
  for(uint32_t x = 0x14; x != 0; x -= 2) wr16(0x0444 + x, 0xFFFF);
}

// the order list's i-th car (0: last place, 19: the leader)
static uint16_t cars_order(int i) { return rd16(ORDER_LIST + 2 * (uint32_t)i); }
static void cars_order_set(int i, uint16_t car) { wr16(ORDER_LIST + 2 * (uint32_t)i, car); }

// +$1A the car behind, +$18 the car ahead (round)
static void cars_order_link(void) {
  // jp-17: in the original's order, the 20th first, then the 19th down to the 2nd, the 1st last
  // ($81:E816). When a car is in the order twice (the VS race's list: its four cars, then the
  // end record 16 times), its last write is the one that stays.
  for(int i = 19; i >= 0; i--) {
    const uint32_t x = cars_order(i);
    wr16(0xFACF + x, cars_order((i + 19) % 20));
    wr16(0xFACD + x, cars_order((i + 1) % 20));
  }
}

void cars_handler(uint16_t car) {
  const uint16_t kind = rd16(0xFAC5 + (uint32_t)car);
  switch(code_us(0x81, bus_rd16(tg3000_rom(0x81F876) + kind))) {
    case 0xF887: car_road_step(car); break;
    case 0xFA8F: (void)car_sync_player(car); break;
    case 0xFB20: (void)car_sync_player2(car); break;  // never run
    case 0xF886: break;  // an RTS
    case 0xFC72: car_sync_slot_0200(car); break;  // (the VS race's players)
    case 0xFCD1: car_sync_slot_02b3(car); break;
    case 0xFD30: car_sync_slot_0262(car); break;
    case 0xFD8F: car_sync_slot_0315(car); break;
    default: break;  // not a handler (no kind the game sets)
  }
}

// pair k (cars k and k+1, k+1 meant to be ahead) and on down: the original's unrolled
// insertion sort
static void cars_order_sort(void) {
  wr16(DP + 0x3C, 0);
  int k = 18;
  uint16_t x = cars_order(18);
  for(;;) {
    const uint16_t y = cars_order(k + 1);
    const uint32_t lo_y = rd16(0xFAB5 + (uint32_t)y), lo_x = rd16(0xFAB5 + (uint32_t)x);
    const uint32_t hi_y = rd16(0xFAB7 + (uint32_t)y), hi_x = rd16(0xFAB7 + (uint32_t)x);
    const uint32_t borrow = lo_y < lo_x ? 1 : 0;
    const uint16_t hi = (uint16_t)(hi_y - hi_x - borrow);
    bool swap = false;
    if(hi == 0) (void)car_contacts_chain(x, y);
    else {
      wr16(DP + 0x3C, 0);
      if(hi & 0x8000) {
        cars_order_nop();
        swap = hi_y < hi_x + borrow;  // the SBC's carry clear
      }
    }
    if(swap) {
      cars_order_set(k, y);
      cars_order_set(k + 1, x);
      (void)cars_order_relink();
      if(k != 18) {
        k++;  // the same car against the next one up
        continue;
      }
    }
    if(k == 0) return;
    k--;
    x = cars_order(k);
  }
}

// the leader and the cars after it past the lap's end; returns whether the leader was
static bool cars_wrap_forward(void) {
  const uint16_t lap = rd16(0x019A);
  static const int cars[] = {19, 18, 17, 16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 2, 1, 0};
  int n = 0;
  for(unsigned i = 0; i < sizeof cars / sizeof cars[0]; i++) {
    const uint32_t x = cars_order(cars[i]);
    const uint16_t at = rd16(0xFAB6 + x);
    if(at < lap) {
      if(i == 0) return false;
      break;
    }
    wr16(0xFAB6 + x, (uint16_t)(at - lap));
    if(cars[i] != 0) n++;  // the last one is not counted
  }
  while(n-- > 0) {
    const uint16_t x = cars_order(19);
    for(int i = 19; i > 0; i--) cars_order_set(i, cars_order(i - 1));
    cars_order_set(0, x);
    wr16(0xFAD3 + (uint32_t)x, (uint16_t)(rd16(0xFAD3 + (uint32_t)x) + 1));
    wr16(0xFADE + (uint32_t)x, (uint16_t)(rd16(0xFADE + (uint32_t)x) | 0x0001));
    wr16(0xFAE0 + (uint32_t)x, rd16(0x019C));
  }
  return true;
}

// the last car and the cars after it behind the line; returns whether the last car was
static bool cars_wrap_back(void) {
  const uint16_t lap = rd16(0x019A);
  int n = 0;
  for(int i = 0; i < 20; i++) {
    const uint32_t x = cars_order(i);
    const uint16_t at = rd16(0xFAB6 + x);
    if(!(at & 0x8000)) {
      if(i == 0) return false;
      break;
    }
    wr16(0xFAB6 + x, (uint16_t)(at + lap));
    if(i != 19) n++;  // the last one is not counted
  }
  while(n-- > 0) {
    const uint16_t x = cars_order(0);
    for(int i = 0; i < 19; i++) cars_order_set(i, cars_order(i + 1));
    cars_order_set(19, x);
    wr16(0xFAD3 + (uint32_t)x, (uint16_t)(rd16(0xFAD3 + (uint32_t)x) - 1));
    wr16(0xFADE + (uint32_t)x, (uint16_t)(rd16(0xFADE + (uint32_t)x) & 0xFFFE));
  }
  return true;
}

// TG3000_ROUTINE($81:E812) race_cars_frame
void race_cars_frame(void) {
  cars_order_link();
  for(uint32_t o = 0; o < 20 * 0x35; o += 0x35) {
    wr16(0xFAD5 + o, rd16(0xFABB + o));
    wr16(0xFAC1 + o, rd16(0xFAB5 + o));
    wr16(0xFAC3 + o, rd16(0xFAB7 + o));
    wr16(0xFAC7 + o, 0);
    cars_handler((uint16_t)o);
  }
  do cars_order_sort();
  while(cars_wrap_forward() || cars_wrap_back());
  for(int i = 0; i < 20; i++) {
    const uint32_t x = cars_order(i);
    const uint16_t f = rd16(0xFADE + x);
    if((f & 0x0001) && !(f & 0x0002) && rd16(0xFAD3 + x) == rd16(0x1F06)) {
      wr8(0xFADE + x, (uint8_t)(rd8(0xFADE + x) | 0x04));
      const uint16_t j = rd16(0x1F08);
      wr8(0x0446 + (uint32_t)j, rd8(0xFADD + x));
      wr16(0x1F08, (uint16_t)(j + 1));
    }
    wr16(0xFADE + x, (uint16_t)(rd16(0xFADE + x) & 0xFF7E));
  }
  cars_order_link();
}
uint16_t sext8(uint8_t v) { return (uint16_t)(int16_t)(int8_t)v; }

/*
 * Differences applied (race road_rows_project2 $85:B828 -> view 1 $83:DA0A -> view 2 $83:D612;
 * all three are $3F8 bytes, paired by offset: a view 1 address is the race's low word + $21E2,
 * a view 2 address the race's + $1DEA):
 *  selector            $00B4 -> $00B4 ($DA1E, $DDCE) -> $00B6 ($D626, $D9D6)
 *  D+$18 small/big     $292B/$2A2B -> same ($DA11/$DA26) -> $2D2B/$2E2B ($D619/$D62E)
 *  D+$1A small/big     $035C/$050C -> $019C/$033C ($DA14/$DA29) -> $019C/$033C ($D61C/$D631)
 *  D+$1C small/big     $0004/$01A4 -> same -> same
 *  record              $0224/$0225/$0226/$0242 -> same -> $02D7/$02D8/$02D9/$02F5 (rec $02B3 + $24..$42)
 *  place               $1EF2 (+$1EF4/$1EF6, head 6/7) -> same -> $1EFC (+$1EFE/$1F00)
 *  D+$1E's base        $1EDA -> same -> $1EDC
 *  first word          $017C -> same -> $0180
 *  tables (+$580)      $3AEC/$3AEE/$3B6E/$3BEC/$3DEC/$3DEE/$3E6C/$3E6E/$3FEC -> same ->
 *                      $406C/$406E/$40EE/$416C/$436C/$436E/$43EC/$43EE/$456C
 *  row words (+$40)    $34EC/$356C/$35EC/$366C/$36EC/$376C/$37EC/$386C/$396C/$3A6C -> same ->
 *                      $352C/$35AC/$362C/$36AC/$372C/$37AC/$382C/$38AC/$39AC/$3AAC
 *  band bytes          $4D49/$4D4A -> same -> $4DE1/$4DE2
 *  band start, head 5  $00DC/$00DC -> $006C/$006C ($DB65, $DB95) -> $00DC/$00DC ($D76D, $D79D)
 *  head 3              $FF5B -> $FFCB ($DB7E) -> $FFCB ($D786)
 *  head 2, 4, 8, 10    $0033, $00BF, $0180, $00C0 -> same -> same
 *  command word        D+$E4 -> D+$E4 -> D+$E6 ($D73D, $D747, $D86F)
 *  object source       $7E6C33 (colour path only; the race's ported, port-req-U) -> same -> $7E7C73
 *                      (not used: mode 1's $10 traps)
 *  lines' pairs        $0E58/$0E56 -> same -> $11B8/$11B6
 *  D+$24's copy        D+$94 -> D+$94 ($DDC9) -> D+$96 ($D9D1)
 *  tail                $0168/$0160/$1E40 -> same -> $016A/$0162/$1E44
 *  jumps               JMP $BBCE/$BB7F/$BBA2/$B9EB -> $DDB0/$DD61/$DD84/$DBCD -> $D9B8/$D969/$D98C/$D7D5
 *                      (the same offsets: labels only)
 *  traps               $10: $85:B957 (ported: road_colour_object, port-req-U) -> $83:DB39 -> $83:D741
 *                      place negative: $85:B96F -> $83:DB51 -> $83:D759 (incbin in both views, $D
 *                      bytes as the race's static code; the later tests' incbins $DB72/$DB8F/$DBB2/
 *                      $DDDE and $D77A/$D797/$D7BA/$D9E6 are unreachable after it)
 *
 * Checked mechanically: a script pairing the three listings by offset from the entry found every
 * differing operand in the list above; the rest are the labels, and the five incbin per view sit
 * exactly where the race's static (never-run) code is ($D, 6, 6, 7, $D bytes).
 *
 * Unsure:
 *  - The colour path's per-row exchanges ($BA8C..$BB7F in the race; $83:DC6E..$DD61 and
 *    $83:D876..$D969, decoded rather than incbin in both views, as the race's, which its bench row
 *    holes as never run live) are not ported, as in the
 *    race C: D+$E4 / D+$E6 positive traps before the row loop. If a mode 1 movie ever sends $10,
 *    view 1 or 2 traps at its LDA #$0010.
 *  - head[3] $FFCB, as in the first road's views (src/dsp4.c's second road: whether it reads that
 *    word was not checked here; the race sends $FF5B).
 *  - The place negative arithmetic (head words 1, 2, 5, 9, the band start, the end clamp) is
 *    absent, not computed after the trap as in the race C: the listing has incbin there.
 *    tg3000_unported does not return, so the end's band store is always 0.
 *
 * Adapter (not written), as call_road_rows_project2 with the place non-negative; the existing
 * mode1_project_out fits as is:
 *   view 1: mode1_road_project2_view1(); mode1_project_out(out, 0x00B4, 0x0160);
 *   view 2: mode1_road_project2_view2(); mode1_project_out(out, 0x00B6, 0x0162);
 * i.e. RTL; A = D+$1A, X = the band ($23 when the selector is non-zero, else $45), Y = $0160 /
 * $0162 (D+$18 + 1), N set, Z clear (PLB of $83), C set (the rows' CMP #$0E00; the CMP #4 is in
 * the incbin), V clear, DB = $83. Row: entry $83DA0A end $83DE02 / entry $83D612 end $83DA0A,
 * .rtl, M16/X16, fixedD, .db = $83. Holes (the race row's, moved by offset):
 *   view 1: {83DB39,83DB41} {83DB51,83DB5E} {83DB72,83DB78} {83DB8F,83DB95} {83DBB2,83DBB9}
 *           {83DC6E,83DD61} {83DDDE,83DDEB}
 *   view 2: {83D741,83D749} {83D759,83D766} {83D77A,83D780} {83D797,83D79D} {83D7BA,83D7C1}
 *           {83D876,83D969} {83D9E6,83D9F3}
 * The race row has a fuzz (fuzz_road_rows_project2, D+$E4 negative, objects from bank $7E or $90);
 * the first road's views have none (.replays = 8). A fuzz for these would need the view's own
 * tables (tab + $500 for the object pointer, rows + $300/$100 for the row words) and D+$E6.
 */

// TG3000_ROUTINE($85:B36F) race_road_frame_alt
uint16_t race_road_frame_alt(void) {
  road_rows_project();
  road_rows_project2();
  wr16(0x1E46, rd16(0x00D0));
  wr16(0x1E4A, rd16(0x00D0));
  (void)scroll_tables_build();
  for(uint32_t i = 0; i < 8; i += 2) wr16(0x016C + i, rd16(0x015C + i));
  wr16(0x01DC, rd16(0x00E0));
  wr16(0x01DE, rd16(0x00E0));
  return race_bands_merge();
}

// TG3000_ROUTINE($85:B3A9) race_road_frame
uint16_t race_road_frame(void) {
  road_rows_project();
  road_rows_project2();
  (void)scroll_tables_build();
  wr16(0x1E46, rd16(0x00D0));
  wr16(0x1E48, rd16(0x00D2));
  wr16(0x016C, rd16(0x015C));
  wr16(0x0170, rd16(0x0160));
  wr16(0x01DC, rd16(0x00E0));
  return race_bands_merge();
}

// TG3000_ROUTINE($8A:84B9) objects_scatter_init
void objects_scatter_init(void) {
  uint16_t y = 0xFE84;
  for(uint32_t x = 0; x != 0x20; x += 2) {
    wr16(0x0510 + x, 0xFFFF);
    wr16(0x054C + x, 0xFFFF);
    wr16(0x0588 + x, 0xFFFF);
    wr16(0x0810 + x, 0x0402);
    wr16(0x084C + x, 0x0403);
    wr16(0x0888 + x, 0x0403);
    wr16(0x0710 + x, y);
    wr16(0x074C + x, y);
    wr16(0x0788 + x, y);
    wr16(0x0610 + x, rng_next(DP + 0x10, 0));
    wr16(0x064C + x, rng_next(DP + 0x10, 0));
    const uint16_t r = rng_next(DP + 0x10, 0);
    wr16(0x0688 + x, r);
    wr16(DP + 0x88, r);
    y = (uint16_t)(y + 0x000F);
  }
}

// The HUD's set markers and badge at a player's places ($82:8961; mode 1's two copies at $82:B234,
// two-race-31): four marker words at `vram` (a set marker's word is stepped over: the original
// reads VMDATA, the value unused), then the badge's four words at `badgeVram` when `badge` is set.
void hud_markers_at(uint16_t vram, uint16_t flags, uint16_t badge, uint16_t badgeVram) {
  bool written = false;
  for(uint16_t i = 0; i < 4; i++)
    if(rd8(flags + i) == 0) {
      video_write_vram_word((uint16_t)(vram + i), 0x0157);
      written = true;
    }
  if(rd8(badge) != 0) {
    for(uint16_t i = 0; i < 4; i++) video_write_vram_word((uint16_t)(badgeVram + i), bus_rd16(tg3000_rom(0x83A4FC) + 2 * (uint32_t)i));
    written = true;
  }
  if(!written) video_set_vram_address(vram);  // all four set, no badge: the address stays set
}

void hud_markers_put(void) {
  video_note_hud_run(HUD_RUN_MARKERS, 0x7C57);  // (port request T)
  if(rd8(0x03A7) != 0) video_note_hud_run(HUD_RUN_BADGE, 0x7F45);
  hud_markers_at(0x7C57, 0x0398, 0x03A7, 0x7F45);
}

// TG3000_ROUTINE($82:8961) hud_markers_write
void hud_markers_write(void) {
  hud_markers_put();
  race_hud_digits();
}

// D = dp ($0200); DB = $30 inside (chip at $8000), $83 on return; all DSP-4 use is command 0

static uint16_t xba16b(uint16_t v) { return (uint16_t)(v << 8 | v >> 8); }
static void mul32(uint16_t a, uint16_t b, uint16_t* lo, uint16_t* hi) {
  const uint32_t p = (uint32_t)dsp4_multiply((int16_t)a, (int16_t)b);
  *lo = (uint16_t)p;
  *hi = (uint16_t)(p >> 16);
}
// (hi:lo at dp+o) += (h:l), 32-bit
static void add32(uint32_t lo_at, uint32_t hi_at, uint16_t l, uint16_t h) {
  const uint32_t s = (uint32_t)rd16(lo_at) + l;
  wr16(lo_at, (uint16_t)s);
  wr16(hi_at, (uint16_t)(rd16(hi_at) + h + (s >> 16)));
}

// $83:F6E1 (never run): ($011E:$011C) * $1E9E -> $0114/$0116/$0118
static void car_step_product(void) {
  uint16_t lo, hi;
  mul32(rd16(0x011C), rd16(0x1E9E), &lo, &hi);
  wr16(0x0118, 0);
  wr16(0x0114, lo);
  wr16(0x0116, hi);
  if(hi & 0x8000) wr16(0x0118, 0xFFFF);
  uint16_t a = rd16(0x011E);
  if(rd16(0x011C) & 0x8000) a++;
  mul32(a, rd16(0x1E9E), &lo, &hi);
  const uint32_t s = (uint32_t)rd16(0x0116) + lo;
  wr16(0x0116, (uint16_t)s);
  wr16(0x0118, (uint16_t)(rd16(0x0118) + hi + (s >> 16)));
}

// TG3000_ROUTINE($83:EAC6) player_car_frame
void player_car_frame(uint16_t dp) {
  #define P(o) ((uint32_t)dp + (o))
  uint16_t lo, hi;
  const uint16_t steps = rd16(0x1E9E);
  if(rd16(0x1ECE) != 0) {  // following: only the view's distance
    if(rd16(0x1ECE) & 0x8000) follow_car_step(dp);
    if(rd16(0x1E9C) & 0x0001) {
      mul32(0x0060, xba16b(steps), &lo, &hi);
      add32(P(0x12), P(0x14), lo, hi);
      if(rd16(P(0x14)) >= 0x0009) {
        wr16(P(0x14), 0x0009);
        wr16(P(0x12), 0xFFFF);
      }
    }
    mul32(0xFFE0, xba16b(steps), &lo, &hi);
    add32(P(0x12), P(0x14), lo, hi);
    if(rd16(P(0x14)) & 0x8000) {
      wr16(P(0x12), 0);
      wr16(P(0x14), 0);
    }
    return;
  }
  wr16(0x013A, 0);
  wr16(0x013C, 0);
  if((rd16(0x1E9C) & 0x0010) && rd16(P(0x31)) == 0) {
    if(rd8(P(0x4E)) != 0) {
      wr16(P(0x4E), (uint16_t)(rd16(P(0x4E)) - 1));
      wr16(P(0x31), rd16(0x1EB6));
      (void)sound_request_cooldown(dp, 0xFF1B, rd16(0x1EBE), 0x003C);
    } else (void)sound_request_cooldown(dp, 0xFF1C, rd16(0x1EBE), 0);
  }
  {
    const uint16_t a = (uint16_t)(rd16(P(0x31)) - rd16(0x1E9E));
    wr16(P(0x31), (a & 0x8000) ? 0 : a);
  }
  if(rd16(0x1E9C) & 0x0080) {
    wr16(0x1E9C, (uint16_t)(rd16(0x1E9C) & ~0x0080));
    if(rd16(P(0x1A)) == 0 && rd8(P(0x51)) != 0) {
      wr16(P(0x51), (uint16_t)(rd16(P(0x51)) - 1));
      if(!(rd16(P(0x44)) & 0x0020)) {
        wr16(P(0x44), (uint16_t)(rd16(P(0x44)) | 0x0120));
        wr16(P(0x1A), 5);
        (void)sound_request_cooldown(dp, 0xFF29, rd16(0x1EBE), 0);
        const uint32_t car = rd16(0x1EBA);
        wr16(0xFADE + car, (uint16_t)(rd16(0xFADE + car) | 0x0008));
        wr16(P(0x5E), 0x0020);
        wr16(P(0x70), rd16(P(0x10)));
        wr16(P(0x72), rd16(P(0x10)));
      }
    }
  }
  if(rd16(0x1E9C) & 0x0020) {
    wr16(0x1E9C, (uint16_t)(rd16(0x1E9C) & ~0x0020));
    if(rd16(P(0x1A)) == 0) {  // (its AND #$7FFF / DEC / CMP #5 tests see A = 0)
      wr16(P(0x7E), 0);
      wr16(P(0x1A), 1);
      (void)sound_request_cooldown(dp, 0xFF1D, rd16(0x1EBE), 0);
    }
  }
  if(!(rd16(0x1F31) & 0x8000) && !(rd16(P(0x7E)) & 0x8000)) {
    const uint16_t x = rd16(P(0x7E)), a = (uint16_t)(x + rd16(0x1E9E));
    wr16(P(0x7E), a);
    if((x < 0x0054 && a >= 0x0054) || (x >= 0x0054 && x < 0x0058 && a >= 0x0058))
      (void)sound_request_cooldown(dp, 0x7F21, rd16(0x1EBE), 0);
  }
  if((rd16(0x1E9C) & 0x0040) && (rd16(P(0x50)) & 0x007F) && !(rd16(P(0x81)) & 0x8000)) {  // (EC33)
    const uint8_t s = (uint8_t)(rd8(0x1E9E) << 3);
    const uint16_t t = (uint16_t)(rd8(P(0x80)) + (uint8_t)~s + 1);
    wr8(P(0x80), (uint8_t)t);
    wr8(P(0x50), (uint8_t)(rd8(P(0x50)) - ((t >> 8) ? 0 : 1)));
    uint16_t x = rd16(P(0x81));
    bool record = x == 0;  // the player's record (ECAA) with X = 0
    if(!record && (rd16(0x03DC) & 0x000F) && x == 0x0035) {  // never run
      x = 0x00B3;
      record = true;
    }
    if(!record) {  // a car's (EC68)
      const uint32_t c = x;
      wr16(0x011C, rd16(0xFAC9 + c));
      wr16(0x011E, rd16(0xFACB + c));
      car_step_product();
      const uint32_t s1 = (uint32_t)rd16(0xFAC9 + c) - rd16(0x0115);
      wr16(0xFAC9 + c, (uint16_t)s1);
      const uint16_t h = (uint16_t)(rd16(0xFACB + c) - rd16(0x0117) - ((s1 >> 16) ? 1 : 0));
      wr16(0xFACB + c, h);
      if(h & 0x8000) {
        wr16(0xFAC9 + c, 0);
        wr16(0xFACB + c, 0);
      }
      wr16(0x013C, (uint16_t)(rd16(0x013C) - rd16(0x0116)));
    } else {  // never run (ECAA)
      const uint32_t r = x;
      wr16(0x011C, rd16(0x020E + r));
      wr16(0x011E, rd16(0x0210 + r));
      car_step_product();
      mul32(rd16(0x0116), rd16(0x0295 + r), &lo, &hi);
      const uint32_t s1 = (uint32_t)rd16(0x0216 + r) - lo;
      wr16(0x0216 + r, (uint16_t)s1);
      uint16_t h = (uint16_t)(rd16(0x0218 + r) - hi - ((s1 >> 16) ? 1 : 0));
      if(h & 0x8000) {
        wr16(0x0216, 0);  // the original's STZ is not indexed
        h = 0;
      }
      wr16(0x0218 + r, h);
      wr16(0x013C, (uint16_t)(rd16(0x013C) - rd16(0x0117)));
    }
  }
  // ECF6
  mul32(rd16(P(0x16)), rd16(0x1E9E), &lo, &hi);
  wr16(0x0136, lo);
  wr16(0x0138, hi);
  {
    uint16_t a = rd16(P(0x18));
    if(rd16(P(0x16)) & 0x8000) a++;
    mul32(a, rd16(0x1E9E), &lo, &hi);
    wr16(0x0138, (uint16_t)(rd16(0x0138) + lo));
  }
  if(!(rd16(0x1F31) & 0x8000) && rd16(P(0x58)) != 0) {
    mul32(rd16(P(0x17)), 0x3000, &lo, &hi);
    mul32(rd16(0x1E9E), hi, &lo, &hi);  // the answer's second word is skipped by a write
    const uint32_t s1 = (uint32_t)rd16(P(0x56)) - lo;
    wr16(P(0x56), (uint16_t)s1);
    const uint16_t h = (uint16_t)(rd16(P(0x58)) - ((s1 >> 16) ? 1 : 0));
    wr16(P(0x58), (h & 0x8000) ? 0 : h);
  }
  wr16(0x0134, rd16(0x1E9E));
  do {  // ED8A: one step per frame counted in $1E9E
    if(rd16(0x1E9C) & 0x0001) {
      uint16_t a = rd16(P(0x48)) ? 0x2400 : 0;
      if(rd16(P(0x31))) a = (uint16_t)(a + rd16(0x1EB4));
      a = (uint16_t)(a + rd16(0x1EA8));
      if(!(rd16(P(0x44)) & 0x0010)) a = (uint16_t)(a >> 1);
      mul32(a, rd16(0x1EA6), &lo, &hi);
      wr16(0x0114, (uint16_t)((lo >> 8) & 0x00FF));
      uint16_t h = hi;
      if(h & 0xFF80) h = 0x007F;
      const uint16_t v = (uint16_t)(((h << 8) & 0xFF00) | rd16(0x0114));
      mul32(v, 1, &lo, &hi);
      add32(P(0x16), P(0x18), lo, hi);
    }
    // EDF9
    const uint16_t d = (uint16_t)(rd16(0x1EA4) - rd16(0x1EC0));
    mul32(rd16(P(0x17)), rd16(P(0x17)), &lo, &hi);
    const uint16_t sq_lo = lo;
    uint16_t sq_hi = hi;
    if(sq_lo & 0x8000) sq_hi++;
    mul32(sq_lo, d, &lo, &hi);
    wr16(0x0114, lo);
    wr16(0x0116, hi);
    wr16(0x0118, (hi & 0x8000) ? 0xFFFF : 0);
    mul32(sq_hi, d, &lo, &hi);
    add32(0x0116, 0x0118, lo, hi);
    wr16(0x011A, 0);
    {
      const uint32_t s1 = (uint32_t)rd16(P(0x16)) - rd16(0x0117);
      wr16(P(0x16), (uint16_t)s1);
      wr16(P(0x18), (uint16_t)(rd16(P(0x18)) - rd16(0x0119) - ((s1 >> 16) ? 1 : 0)));
    }
    mul32(d, 1, &lo, &hi);
    {
      const uint32_t s1 = (uint32_t)rd16(P(0x16)) - lo;
      wr16(P(0x16), (uint16_t)s1);
      const uint16_t h = (uint16_t)(rd16(P(0x18)) - hi - ((s1 >> 16) ? 1 : 0));
      wr16(P(0x18), h);
      if(h & 0x8000) {
        wr16(P(0x16), 0);
        wr16(P(0x18), 0);
      }
    }
    wr16(0x0134, (uint16_t)(rd16(0x0134) - 1));
  } while(rd16(0x0134) != 0);
  // EEA0
  if(!(rd16(P(0x44)) & 0x0010)) {
    const uint16_t x = (rd16(0x1E9C) & 0x0001) ? 0xFFF0 : 0xFFC0;
    mul32(x, xba16b(rd16(0x1E9E)), &lo, &hi);
    add32(P(0x12), P(0x14), lo, hi);
    uint16_t a = rd16(P(0x14));
    if(a & 0x8000) {
      wr16(P(0x14), 0);
      wr16(P(0x12), 0);
      a = 0;
    }
    if(a <= rd16(P(0x18))) {
      wr16(P(0x44), (uint16_t)(rd16(P(0x44)) | 0x0010));
      wr16(P(0x12), rd16(P(0x16)));
      wr16(P(0x14), rd16(P(0x18)));
    }
  } else {
    wr16(P(0x12), rd16(P(0x16)));
    wr16(P(0x14), rd16(P(0x18)));
  }
  // EEEF
  mul32(rd16(P(0x17)), (uint16_t)(rd16(0x1EA0) >> 1), &lo, &hi);
  wr16(P(0x0E), (uint16_t)(lo << 1));
  wr16(P(0x10), (uint16_t)(hi << 1 | lo >> 15));
  {
    const uint16_t a = rd16(P(0x17));
    bool step = true;
    if(a >= rd16(0x1EAA)) wr16(P(0x1F), (uint16_t)(rd16(P(0x1F)) + 1));
    else if(a >= rd16(0x1EAC)) step = false;  // -> EF6E
    else wr16(P(0x1F), (uint16_t)(rd16(P(0x1F)) - 1));
    if(step) {
      const uint32_t x = (uint32_t)((rd16(0x1EB2) & 0x007F) << 1);
      wr16(P(0x2B), car_handling_load((uint16_t)((uint16_t)(rd16(P(0x1F)) << 1) + bus_rd16(tg3000_rom(0x86DAD9) + x))));
      if(!(rd16(0x1F31) & 0x8000)) wr16(P(0x95), rd16(0x1EA2));
      // EF3F: (D+$10:D+$0E) * 2 divided by $1EA0, bit by bit (40 steps) -> D+$16/D+$18
      uint16_t q0 = (uint16_t)(rd16(P(0x0E)) << 1), q1 = (uint16_t)(rd16(P(0x10)) << 1 | rd16(P(0x0E)) >> 15);
      uint16_t rem = (uint16_t)(rd16(P(0x10)) >> 15);
      const uint16_t div = rd16(0x1EA0);
      for(int n = 0; n < 0x28; n++) {
        bool c = rem >= div;
        if(c) rem = (uint16_t)(rem - div);
        const bool c0 = (q0 >> 15) != 0;
        q0 = (uint16_t)(q0 << 1 | (c ? 1 : 0));
        const bool c1 = (q1 >> 15) != 0;
        q1 = (uint16_t)(q1 << 1 | (c0 ? 1 : 0));
        rem = (uint16_t)(rem << 1 | (c1 ? 1 : 0));
      }
      wr16(0x0114, q0);
      wr16(0x0116, q1);
      wr16(P(0x16), q0);
      wr16(P(0x18), q1);
    }
  }
  // EF6E
  {
    mul32(rd16(P(0x10)), rd16(P(0x10)), &lo, &hi);
    wr16(0x0114, (uint16_t)(lo >> 8));
    uint16_t x = 0x7FFF;
    if(hi < 0x0100) x = (uint16_t)(((hi & 0x00FF) << 8) | rd16(0x0114));
    mul32(0, x, &lo, &hi);  // (the original multiplies by 0 here)
    add32(0x013A, 0x013C, lo, hi);
  }
  if(rd16(P(0x10)) >= 0x0010) {
    mul32(rd16(P(0x37)), rd16(0x1E9E), &lo, &hi);
    wr16(0x013C, (uint16_t)(rd16(0x013C) + lo));
  }
  if(!(rd16(0x1F31) & 0x8000) && rd16(P(0x58)) == 0 && rd16(P(0x10)) >= 0x0010) {
    mul32(rd16(0x1E9E), 0x0080, &lo, &hi);
    wr16(0x013C, (uint16_t)(rd16(0x013C) + lo));
  }
  if(!(rd16(0x1F31) & 0x8000)) {  // F004: the road's slope at the player's row
    const uint32_t x = rd16(0x1EBC);
    uint16_t a = 0;
    if(!(rd16(0x3D6E + x) & 0x0008)) {
      mul32((uint16_t)((rd16(0x3DEE + x) - rd16(0x3DEC + x)) << 1), (uint16_t)((rd16(0x0224) & 0xFF00) >> 1), &lo, &hi);
      a = (uint16_t)-(uint16_t)(rd16(0x3DEC + x) + hi);  // a write takes the answer's first word
    }
    wr16(P(0x9E), a);
    wr16(P(0x9C), 0);
    if(rd16(0x1F2C) & 0x8001) wr16(P(0x9C), rd16(P(0x9E)));
  }
  {  // F05B
    const uint32_t x = rd16(0x1EBC);
    const uint32_t y = rd16(0x3BEC + x) ? 2 : 0;
    uint16_t a = rd16(P(0x06));
    if(a & 0x8000) a = (uint16_t)-a;
    bool skip = a < rd16(0x1F28 + y);
    if(!skip && !(rd16(0x1F31) & 0x8000)) {
      uint16_t b = (uint16_t)(rd16(P(0x06)) - rd16(P(0x9E)));
      if(b & 0x8000) b = (uint16_t)-b;
      if(b < rd16(0x1F28 + y)) skip = true;
      else wr16(P(0x7C), (uint16_t)(rd16(P(0x7C)) & ~0x0010));
    }
    if(!skip && rd16(P(0x10)) >= 0x0010) {
      mul32(rd16(0x1E9E), 0x0080, &lo, &hi);
      wr16(0x013C, (uint16_t)(rd16(0x013C) + lo));
    }
  }
  if(!(rd16(0x1F31) & 0x8000) && rd16(P(0x10)) >= 0x0010) {  // F0C5
    mul32(rd16(0x1E9E), (uint16_t)(rd8(P(0x5B)) >> 2), &lo, &hi);
    wr16(0x013C, (uint16_t)(rd16(0x013C) + lo));
  }
  if(rd16(0x1E9C) & 0x0002) {  // F0F1
    mul32(rd16(0x1E9E), 0x0100, &lo, &hi);
    wr16(0x013C, (uint16_t)(rd16(0x013C) + lo));
  }
  {  // F115: the drag
    mul32(rd16(0x013C), rd16(0x1EA2), &lo, &hi);
    const uint32_t s1 = (uint32_t)rd16(P(0x16)) - lo;
    wr16(P(0x16), (uint16_t)s1);
    const uint16_t h = (uint16_t)(rd16(P(0x18)) - hi - ((s1 >> 16) ? 1 : 0));
    if(h & 0x8000) {
      wr16(P(0x16), 0);
      wr16(P(0x18), 0);
    } else wr16(P(0x18), h);
  }
  // the second operand of the side steps: D+$0F, or $7FFF from $80 on
  const uint16_t side = rd16(P(0x10)) >= 0x0080 ? 0x7FFF : rd16(P(0x0F));
  if(rd16(P(0x21)) != 0) {  // F13B: the side speed D+$21 eases back to 0
    const uint16_t was = rd16(P(0x21));
    wr16(0x0114, was);
    mul32(rd16(0x1E9E), (was & 0x8000) ? 0x000C : 0xFFF4, &lo, &hi);
    mul32(side, lo, &lo, &hi);
    const uint16_t a = (uint16_t)(rd16(P(0x21)) + hi);
    wr16(P(0x21), a);
    if((a ^ rd16(0x0114)) & 0x8000) wr16(P(0x21), 0);
  }
  wr16(0x013C, 0);  // F186
  if(rd16(0x1E9C) & 0x000C) {  // steering: $18 right ($1E9C bit 3) or $FFE8 left (bit 2)
    const uint16_t by = (rd16(0x1E9C) & 0x0008) ? 0x0018 : 0xFFE8;
    mul32(rd16(0x1E9E), by, &lo, &hi);
    mul32(side, lo, &lo, &hi);
    uint16_t a = (uint16_t)(rd16(P(0x21)) + hi);
    if(!((uint16_t)(a - 0x0080) & 0x8000)) {
      a = 0x0080;
      wr16(0x013C, a);
    }
    if((uint16_t)(a - 0xFF80) & 0x8000) {
      a = 0xFF80;
      wr16(0x013C, a);
    }
    wr16(P(0x21), a);
  }
  if(rd16(P(0x1C)) != 0) {  // F1EC: a push across D+$1C, slowing by $A0 a frame
    mul32(rd16(P(0x1C)), xba16b(rd16(0x1E9E)), &lo, &hi);
    add32(P(0x04), P(0x06), lo, hi);
    mul32(0x00A0, rd16(0x1E9E), &lo, &hi);  // its second word is skipped by a write
    if(rd16(P(0x1C)) & 0x8000) {
      const uint16_t a = (uint16_t)(rd16(P(0x1C)) + lo);
      wr16(P(0x1C), (a & 0x8000) ? a : 0);
    } else {
      const uint16_t a = (uint16_t)(rd16(P(0x1C)) - lo);
      wr16(P(0x1C), (a & 0x8000) ? 0 : a);
    }
  }
  if(!(rd16(P(0x44)) & 0x0021)) {  // F250 (bit 5 or bit 0 set: F35C)
    mul32(rd16(P(0x0E)), rd16(0x1EB8), &lo, &hi);
    wr16(0x0114, lo);
    wr16(0x0116, hi);
    wr16(0x0118, (hi & 0x8000) ? 0xFFFF : 0);
    uint16_t a = rd16(P(0x10));
    if(rd16(P(0x0E)) & 0x8000) a++;
    mul32(a, rd16(0x1EB8), &lo, &hi);
    add32(0x0116, 0x0118, lo, hi);
    a = rd16(P(0x21));
    if(a & 0x8000) {
      a = (uint16_t)(a + rd16(0x0117));
      if(!(a & 0x8000)) a = 0;
    } else {
      a = (uint16_t)(a - rd16(0x0117));
      if(a & 0x8000) a = 0;
    }
    mul32(a, rd16(0x1E9E), &lo, &hi);
    const uint16_t xs = lo;  // F2C0 (its second word read by a BIT)
    mul32((uint16_t)(rd16(P(0x0F)) >> 2), xs, &lo, &hi);
    wr16(0x0114, lo);
    wr16(0x0116, hi);
    add32(P(0x04), P(0x06), rd16(0x0114), rd16(0x0116));
    if(rd16(P(0x1C)) == 0) {  // F2EF: the side's drift
      wr16(0x0118, (uint16_t)(rd16(P(0x28)) & 0xFF00));
      wr16(0x011A, sext8(rd8(P(0x2A))));
      add32(P(0x04), P(0x06), rd16(0x0118), rd16(0x011A));
    }
    bool clear = false;  // F314
    if(rd16(P(0x44)) & 0x0010) {
      if(rd16(P(0x29)) == 0 || !((rd16(0x013C) ^ rd16(P(0x29))) & 0x8000) ||
         ((uint16_t)(rd16(0x0115) + rd16(0x0119)) & 0x8000))
        clear = true;
    }
    if(!clear) {  // F32F
      const uint16_t k = (uint16_t)((rd16(P(0x1A)) & 0x7FFF) - 1);
      if(k == 0 || k == 5) clear = true;
      else {
        const uint16_t t = (uint16_t)(rd16(P(0x46)) - rd16(0x1E9E));
        wr16(P(0x46), t);
        if(t & 0x8000) {
          wr16(P(0x46), (uint16_t)(t + 4));
          (void)sound_request_cooldown(dp, 0x4F21, rd16(0x1EBE), 0);
        }
      }
    }
    if(clear) wr16(P(0x46), 0);
  }
  // F35C: the side kept within $280 of the road's middle (or of D+$9E)
  if(rd16(0x1F31) & 0x8000) {  // F407 (decoded by hand: $83:F403-$F422 holds data the bench read)
    uint16_t a = rd16(P(0x06));
    if(a & 0x8000) a = (uint16_t)-a;
    if(a >= 0x0280) wr16(P(0x06), (rd16(P(0x06)) & 0x8000) ? 0xFD80 : 0x0280);
  } else {
    uint16_t a = rd16(P(0x06));
    if(a & 0x8000) a = (uint16_t)-a;
    if(a >= 0x0280) {
      uint16_t b = (uint16_t)(rd16(P(0x06)) - rd16(P(0x9E)));
      if(b & 0x8000) b = (uint16_t)-b;
      if(b >= 0x0280) {
        if(!(rd16(0x1F2C) & 0x8001)) wr16(P(0x06), (rd16(P(0x06)) & 0x8000) ? 0xFD80 : 0x0280);
        else if((uint16_t)(rd16(P(0x06)) - rd16(P(0x9E))) & 0x8000) wr16(P(0x06), (uint16_t)(rd16(P(0x9E)) + 0xFD80));
        else wr16(P(0x06), (uint16_t)(rd16(P(0x9E)) + 0x0280));
      }
    }
    // F3B0: by D+$60's byte, the table at $83:F3B9: 6 runs F3C5, 0/2/4/8/10 go on
    if(rd8(P(0x60)) == 6) {
      const uint16_t t = (uint16_t)(rd16(P(0x26)) & 0x003F);
      if(t < 0x0038 && t >= 0x0018) {
        uint16_t h = rd16(P(0x9E));
        const bool neg = (h & 0x8000) != 0;
        h = neg ? (uint16_t)(h >> 1 | 0x8000) : (uint16_t)(h >> 1);
        const bool below = ((uint16_t)(h - rd16(P(0x06))) & 0x8000) != 0;
        // $1F2C negative: kept to the right of half D+$9E's side; else to the left
        const bool take = (rd16(0x1F2C) & 0x8000) ? (neg ? below : !below) : (neg ? !below : below);
        if(take) wr16(P(0x06), h);
      }
    }
  }
  // F423: the engine's state D+$1A (its gear table at $86:DCF7/DD03/DD0F/DD1B) or the side
  // speed's band
  bool band = (rd16(0x03DC) & 0x0003) == 2 || rd16(P(0x1A)) == 0;
  if(!band) {
    if(!(rd16(P(0x1A)) & 0x8000)) {
      wr16(P(0x1A), (uint16_t)(rd16(P(0x1A)) | 0x8000));
      const uint32_t x = (uint16_t)(rd16(P(0x1A)) << 1);
      wr16(P(0x44), (uint16_t)(rd16(P(0x44)) & ~0x0040));
      wr16(P(0x3A), bus_rd16(tg3000_rom(0x86DCF7) + x));
    } else {
      const uint32_t x = (uint16_t)(rd16(P(0x1A)) << 1);
      if(!(rd16(P(0x44)) & 0x0040)) {
        mul32(rd16(0x1E9E), bus_rd16(tg3000_rom(0x86DD1B) + x), &lo, &hi);
        const uint16_t a = (uint16_t)(rd16(P(0x3A)) + lo);
        wr16(P(0x3A), a);
        if(a >= bus_rd16(tg3000_rom(0x86DD03) + x)) {
          if(bus_rd16(tg3000_rom(0x86DD0F) + x) & 1) {
            wr16(P(0x44), (uint16_t)(rd16(P(0x44)) | 0x0040));
            wr16(P(0x3A), bus_rd16(tg3000_rom(0x86DD03) + x));
          } else {
            wr16(P(0x1A), 0);
            band = true;
          }
        }
      }
    }
  }
  if(band) {  // F48E
    const uint16_t a = rd16(P(0x21));
    static const uint16_t steps[] = {0xFFA0, 0xFFC0, 0xFFE8, 0x0018, 0x0040, 0x0060};
    uint16_t x = 6;
    for(unsigned i = 0; i < 6; i++, x--)
      if((uint16_t)(a - steps[i]) & 0x8000) break;
    wr16(P(0x3A), (uint16_t)(x << 8));
  }
  {  // F4BB
    const uint32_t x = (uint32_t)(rd8(P(0x3B)) << 1);
    wr16(0xFABF + (uint32_t)rd16(0x1EBA), bus_rd16(0x86CB54 + x));
    mul32(rd16(0x1E9E), 0x001E, &lo, &hi);  // its second word is skipped by a write
    const uint16_t a = (uint16_t)(rd16(P(0x48)) - lo);
    wr16(P(0x48), (a & 0x8000) ? 0 : a);
  }
  bool items = !(rd16(0x1F31) & 0x8000);  // F4F6: the road items under the car (D+$53, by $83:F54B)
  if(items) {
    const uint16_t k = (uint16_t)((rd16(P(0x1A)) & 0x7FFF) - 1);
    if(k == 0 || k == 5 || rd8(P(0x53)) == 0) items = false;
  }
  if(items) {
    uint16_t a = (uint16_t)(rd8(P(0xB1)) << 4);
    if(a & 0x0800) a |= 0xF000;
    wr16(0x0114, a);
    wr16(0x0116, (uint16_t)(rd8(P(0xB2)) + 0x0020));
    uint16_t d = (uint16_t)(rd16(P(0x06)) - rd16(0x0114));
    if(d & 0x8000) d = (uint16_t)-d;
    if(!((uint16_t)(d - rd16(0x0116)) & 0x8000)) items = false;
  }
  if(!items) wr16(P(0x4C), 0);  // F645
  else switch(rd8(P(0x53))) {
    case 1:  // F555
      car_message_request(dp, 0x003A);
      // the boost pad: the Japanese release's is half as strong again (jp-3)
      mul32(g_release == TG3000_JAPAN ? 0x3000 : 0x2000, rd16(0x1E9E), &lo, &hi);
      add32(P(0x56), P(0x58), lo, hi);
      if(rd16(P(0x58)) >= 0x0028) {
        wr16(P(0x58), 0x0028);
        wr16(P(0x56), 0xFFFF);
      }
      scene_timer_ping(dp, 0xFF20);
      break;
    case 2:  // F5B8
      car_message_request(dp, 0x003B);
      if(!(rd16(0x1F31) & 0x8000)) {
        mul32(0x0200, rd16(0x1E9E), &lo, &hi);
        wr16(P(0x5A), rd16(P(0x5A)) >= lo ? (uint16_t)(rd16(P(0x5A)) - lo) : 0);
      }
      scene_timer_ping(dp, 0xFF14);
      break;
    case 3:  // F611
      wr16(P(0x48), 0x0258);
      break;
    case 4:  // F618
      if(!(rd16(P(0x44)) & 0x0020)) {
        wr16(P(0x44), (uint16_t)(rd16(P(0x44)) | 0x0020));
        wr16(P(0x1A), 5);
        const uint32_t car = rd16(0x1EBA);
        wr16(0xFADE + car, (uint16_t)(rd16(0xFADE + car) | 0x0008));
        (void)sound_request_cooldown(dp, 0xFF29, rd16(0x1EBE), 0);
      }
      break;
    default:  // no item the game places
      break;
  }
  if(!(rd16(0x1F31) & 0x8000)) {  // F647: D+$97 counts up by $800 a frame; its carry plays a sound
    mul32(rd16(0x1E9E), 0x0800, &lo, &hi);
    const uint32_t t = (uint32_t)rd16(P(0x97)) + lo;
    wr16(P(0x97), (uint16_t)t);
    if((t >> 16) && rd16(P(0x58)) != 0 && rd16(P(0x58)) < 0x0009 && !(rd16(P(0x44)) & 0x0004))
      (void)sound_request_cooldown(dp, 0xFF26, rd16(0x1EBE), 0);
  }
  {  // F68D: D+$1E's byte moves on by the speed, at most $80
    mul32(rd16(P(0x10)), 0x0100, &lo, &hi);
    wr16(0x0114, lo);
    wr16(0x0116, hi);
    mul32(rd16(0x0115), rd16(0x1E9E), &lo, &hi);
    const uint16_t a = lo >= 0x0080 ? 0x0080 : lo;
    wr8(P(0x1E), (uint8_t)(rd8(P(0x1E)) + (uint8_t)a));
  }
  #undef P
}

// TG3000_ROUTINE($83:E241) player1_frame
void player1_frame(void) {
  const uint32_t at = 0x4CDD + (uint32_t)(uint16_t)(rd16(0x1E9E) << 1);  // bank $7E
  wr16(at, (uint16_t)(rd16(at) + 1));
  player_frame_setup();
  player_car_frame(0x0200);
  car_track_step(0x0200);
}


// $82:DAAF (ran in the TAS only): a track object's sprite, its height from the table less
// $40; sprite_put_rows_a either way (the original branches on bit 4 of the +2 byte to the
// same JMP)
// TG3000_ROUTINE($82:DAAF) object_sprite_hover
bool object_sprite_hover(uint16_t x) {
  wr16(DP + 0x24, bus_rd16(0x86AF06 + (uint32_t)x));
  const uint32_t o = rd16(DP + 0x1C);
  uint16_t place = (uint16_t)((rd16(0x8CB3 + o) & 0x00FF) << 4);
  if(place & 0x0800) place |= 0xF000;
  wr16(DP + 0x20, place);
  wr16(DP + 0x26, (uint16_t)(((rd16(0x8CB4 + o) & 0x0700) << 1) | rd16(DP + 0x26)));
  const uint32_t h = (uint16_t)((rd16(0x0024) - rd16(0x8CB6 + o)) & 0x003E);
  wr16(DP + 0x22, (uint16_t)(bus_rd16(0x84A200 + h) + 0xFFC0));
  return sprite_put_rows_a();
}

// the object table's handler by kind ($82:80CE + kind * 2); carry_in: the original's carry
// at its JSR, which the empty handler ($82:EA80, an RTS) hands back
bool object_handler(uint16_t kind2, bool carry_in) {
  switch(code_us(0x82, bus_rd16(tg3000_rom(0x8280CE) + kind2))) {
    case 0xDA48: return object_sprite_shadowed(kind2);
    case 0xDB87: return object_sprite_group(kind2);
    case 0xDB4D: return object_sprite_flat(kind2);
    case 0xDAFD: return object_sprite_raised(kind2);
    case 0xDAAF: return object_sprite_hover(kind2);
    case 0xDA46: clc_82DA46(); return false;
    case 0xEA80: track_event_none(); return carry_in;
    case 0xDCEC: return object_sprite_kind0(kind2);  // kind 0: no movie or the TAS runs it
    default:  // kind 9: its entry is $0000. The original's JSR ($80CE,X) would run low WRAM
              // ($82:0000) as code; no track places kind 9, and there is no routine to port
      return carry_in;
  }
}


// CF30-D05F: the player's car (offset 0) on row `xrow`: its shadow car (when $021A is 0 and
// $1F18 is not negative), its marker ($021D negative), its body, its bar (sprite_bar_put)
// and the item ($014C = 2). The parts' results are not looked at; never fills.
static bool player_car_sprites(uint16_t xrow) {
  const uint16_t k8 = (uint16_t)(((rd16(0x023A) >> 8) & 0x00FF));
  if(rd16(0x021A) == 0) {
    wr16(0x1F24, rd16(0x1F18));
    if(!(rd16(0x1F18) & 0x8000)) {
      wr16(DP + 0x32, rd16(0x1F1C));
      wr16(DP + 0x34, rd16(0x1F20));
      (void)car_sprite_head(xrow, 0);
      dsp4_objects_car_tail(rd16(0xFABF), (uint16_t)(rd16(DP + 0x3C) + rd16(0x1F34) + 0x0138));
      wr16(0x1F24, (uint16_t)(rd16(0x1F18) & 0xFFF8));
      (void)sprite_parts_stream_rom(bus_rd16(0x86C8B2 + (uint32_t)rd16(0x1F24)));
    }
  }
  if(rd16(0x021D) & 0x8000) {
    wr16(DP + 0x32, 0);
    wr16(DP + 0x34, 0);
    (void)car_sprite_head(xrow, 0);
    dsp4_objects_car_tail(rd16(0xFABF), (uint16_t)(rd16(DP + 0x3C) + 0x0F00));
    (void)sprite_parts_stream_rom(bus_rd16(0x86CBEC + 2 * (uint32_t)k8));
  }
  wr16(DP + 0x32, 0);
  wr16(DP + 0x34, 0);
  (void)car_sprite_head(xrow, 0);
  dsp4_objects_car_tail(rd16(0xFABF), (uint16_t)(rd16(DP + 0x3C) + 0x0F00));
  (void)sprite_parts_stream_rom(bus_rd16(0x86C97A + 8 * (uint32_t)k8));
  (void)car_sprite_head(xrow, 0);
  dsp4_objects_car_tail(0, rd16(DP + 0x3C));
  {
    // If the sprite buffer filled inside the bar, the original's full exit ($81:8508) would
    // return with two words left on the stack and crash; the C goes on. No live frame comes
    // near it: at least $168 bytes free when the bar starts, at most $20 used (measured).
    const uint32_t t = 8 * (uint32_t)k8;
    (void)sprite_bar_put(bus_rd16(0x86CC64 + t), bus_rd16(0x86CC66 + t), bus_rd16(0x86CC68 + t));
  }
  if(rd16(0x014C) == 0x0002) {  // the item
    const uint16_t head[9] = {rd16(0x386A + (uint32_t)rd16(DP + 0x14)), 0x9000, 0, 0x0033, 0x0033, 0, 0, 0x7FFF,
                              rd16(0x028B)};
    (void)dsp4_objects_car(head);
    dsp4_objects_car_tail(rd16(0x028D), rd16(DP + 0x3C));
    (void)sprite_parts_stream_rom(0xAD4A);
  }
  wr16(0x0281, 0xFFFF);
  return false;
}

// D062-D1B2: a rival car `car` on row `xrow`; returns whether the buffer filled
static bool rival_car_sprites(uint16_t xrow, uint16_t car) {
  const uint32_t c = car;
  uint16_t x = xrow;
  if(rd16(0x0281) & 0x8000) {  // the first rival drawn: its frame for later
    wr16(0x0281, car);
    wr16(0x0283, x);
    const uint32_t v = (uint16_t)(((rd16(0xFAB5 + c) >> 1) & 0x007E) + rd16(0x39EC + (uint32_t)rd16(DP + 0x14)));
    wr16(0x0293, bus_rd16(tg3000_rom(0x83ACEC) + v));
    x = rd16(0x0283);
  }
  const uint16_t line = rd16(0x386A + (uint32_t)x), dist = rd16(0xFAB4 + c);
  const uint32_t r = rd16(DP + 0x14);
  const uint32_t frame = (uint16_t)(((rd16(0xFAB5 + c) >> 1) & 0x007E) + rd16(0x39EC + r));
  uint16_t d;
  if((rd16(0xFADE + c) & 0x0022) == 0x0020) {  // on the branch road
    const uint16_t head[9] = {line, 0x9000, dist, rd16(0x376E + r), rd16(0x376C + r), rd16(0x356E + r),
                              rd16(0x356C + r), bus_rd16(tg3000_rom(0x83ACEC) + frame), rd16(0xFABB + c)};
    wr16(DP + 0x2A, dsp4_objects_car(head));
    dsp4_objects_car_tail(rd16(0xFABF + c), (uint16_t)(0x1000 | rd16(0xFAD1 + c)));
    d = (uint16_t)(rd16(0x356C + r) - rd16(0x356E + r));
  } else {
    const uint16_t head[9] = {line, 0x9000, dist, rd16(0x36EE + r), rd16(0x36EC + r), rd16(0x34EE + r),
                              rd16(0x34EC + r), bus_rd16(tg3000_rom(0x83ACEC) + frame), rd16(0xFABB + c)};
    wr16(DP + 0x2A, dsp4_objects_car(head));
    dsp4_objects_car_tail(rd16(0xFABF + c), (uint16_t)(rd16(DP + 0x3C) | rd16(0xFAD1 + c)));
    d = (uint16_t)(rd16(0x34EC + r) - rd16(0x34EE + r));
  }
  // D16E: the car's turn against the road's: its band (0-12, by the steps of $82:F48E's kind)
  const uint16_t a = (uint16_t)(rd16(DP + 0x2A) - (uint16_t)(d << 1));
  static const uint16_t steps[] = {0xFFA0, 0xFFC0, 0xFFE8, 0x0018, 0x0040, 0x0060};
  uint32_t band = 0;
  for(unsigned i = 0; i < 6; i++, band += 2)
    if((uint16_t)(a - steps[i]) & 0x8000) break;
  const uint32_t parts = (uint16_t)(rd16(0x10000 + band) + bus_rd16(0x849180 + frame));  // bank $7F
  return sprite_parts_stream_rom(rd16(0x10000 + parts));
}

// object_sprites_stream's prologue and body ($82:CBD4 and mode 1's view 1, $82:CCC7: the same bytes
// but for the stream's centre y and bottom, map-fw-8)
void object_sprites_stream_at(uint16_t centre_y, uint16_t bottom) {
  wr16(0x0184, rd16(0x0186));
  dsp4_list_open();   // $0003, native (dsp4-09o: the chip's sprite list)
  dsp4_list_sizes();  // $0005
  wr16(DP + 0x1A, (uint16_t)(rd16(DP + 0x8E) + 0x0200));
  wr16(DP + 0x3C, rd16(DP + 0xC8) ? 0 : 0x1000);
  {  // the player's place in the race order: D+$28
    uint16_t y = 0x0028;
    const uint32_t me = rd16(0x0225) | (uint32_t)rd16(0x0227) << 16;
    uint32_t x = rd16(0x1E90);
    if(me < (rd16(0xFAB5 + x) | (uint32_t)rd16(0xFAB7 + x) << 16)) {
      for(y = 0x0026; y != 0; y = (uint16_t)(y - 2)) {
        x = rd16(0x1E68 + (uint32_t)y);
        if(me >= (rd16(0xFAB5 + x) | (uint32_t)rd16(0xFAB7 + x) << 16)) break;
      }
    }
    wr16(DP + 0x28, y);
  }
  wr16(DP + 0x2C, rd16(0x0226));
  {  // the two players' dots on the mini-map
    uint16_t at = (uint16_t)((rd16(0x0226) >> 2) & 0xFFFC);
    if(rd16(0x1E66) & 0x8000) at = (uint16_t)(at + 2);
    wr16(DP + 0x14, rd16(0x0235));
    minimap_car(0x001E, at, (uint16_t)(rd16(0xFAD1) | 0x30FD));
    at = (uint16_t)((rd16(0x02D9) >> 2) & 0xFFFC);
    if(rd16(0x1E68) & 0x8000) at = (uint16_t)(at + 2);
    wr16(DP + 0x14, rd16(0x02E8));
    minimap_car(0x001E, at, (uint16_t)(rd16(0xFAD1 + 0x35) | 0x30FD));
  }
  {  // the $09 stream, native
    const uint16_t pre[7] = {0x0080, centre_y, 0, 0, 0x0100, 0x0004,
                             (rd16(0x1EF2) & 0x8000) ? (uint16_t)(rd16(0x1EF2) + bottom) : bottom};
    dsp4_objects_begin(pre);
  }
  // CDB7
  wr16(DP + 0x14, 0);
  wr16(DP + 0x16, (uint16_t)(rd16(0x0226) << 2));
  wr16(DP + 0x18, (uint16_t)(rd16(0x019A) << 2));
  wr16(DP + 0x30, (uint16_t)(rd16(0x1EDE) << 2));
  {
    const uint32_t seg = (uint16_t)(rd16(0x019C) + rd16(0x1E5E));
    wr16(DP + 0x2E, (uint16_t)((uint16_t)(bus_rd16(0x840000 + seg) + 0x003F) << 2));
    uint16_t a = (uint16_t)(bus_rd16(0x840010 + seg) << 2);
    if(rd16(0x1E66) & 0x8000) a = 0;
    wr16(DP + 0x36, a);
  }
  wr16(0x1DF6, 0);
  wr16(0x1DF8, 0);
  wr16(0x34EC, (uint16_t)(rd16(0x34EE) - rd16(0x020C)));
  wr16(0x36EC, (uint16_t)(rd16(0x36EE) - sext8(rd8(0x0209))));
  wr16(0x356C, (uint16_t)(rd16(0x356C) + rd16(0x34EC)));
  wr16(0x376C, (uint16_t)(rd16(0x376C) + rd16(0x36EC)));
  wr16(0x386C, 0x0033);
  wr16(0x39EC, (uint16_t)(rd16(0x39EE) - 0x0080));
  goto cars;           // the first row's cars (the original jumps to CEFD)
objects:               // CE4E: the row D+$14's object, if any
  {
    const uint16_t x = rd16(DP + 0x16);
    uint16_t a = (uint16_t)(x + 4);
    if(a >= rd16(DP + 0x18)) a = (uint16_t)(a - rd16(DP + 0x18));
    if(a == rd16(DP + 0x30)) {  // the armed jump
      wr16(DP + 0x16, a);
      wr16(DP + 0x2C, (uint16_t)(rd16(0x1EE0) + rd16(DP + 0x2C)));
      const uint16_t j = rd16(0x1EE0);
      a = (uint16_t)((uint16_t)(j << 2) + rd16(DP + 0x16) + ((j >> 14) & 1));  // the second ASL's carry
    }
    if(a == rd16(DP + 0x2E)) {  // the segment's end: its length
      a = (uint16_t)(a + rd16(DP + 0x36));
      wr16(DP + 0x2C, (uint16_t)((rd16(DP + 0x36) >> 2) + rd16(DP + 0x2C)));
    }
    wr16(DP + 0x16, a);
    const uint16_t w = rd16(0x8CB3 + (uint32_t)x);
    if(w == 0) {  // CEEE: an empty entry
      dsp4_objects_slot(rd16(0x386C + (uint32_t)rd16(DP + 0x14)));
    } else {
      wr16(DP + 0x1C, x);
      const uint16_t kind2 = (uint16_t)(((w >> 8) & 0x007F) << 1);
      wr16(DP + 0x1E, kind2);
      wr16(DP + 0x3A, rd16(DP + 0x3C));
      const uint16_t row = rd16(0x39EC + (uint32_t)rd16(DP + 0x14));
      bool c;
      if(row < 0x0082) {  // CEDA: near (the original's TAX of the row is dropped)
        wr16(DP + 0x26, rd16(0x45EC));
        wr16(0x1DF6, kind2);
        c = object_handler(kind2, false);
      } else if(row >= 0x0442) {  // CEC1: far
        wr16(DP + 0x26, rd16(0x495C + (uint32_t)bus_rd16(0x86AD66 + kind2)));
        c = object_handler(kind2, true);
      } else {
        wr16(DP + 0x26, rd16(0x45EC + (uint32_t)bus_rd16(0x86AD66 + kind2)));
        c = object_handler(kind2, false);
      }
      if(c) goto done;  // the OAM buffer filled: the stream ends early (D1E7)
    }
  }
cars:  // CEFD: the race order from D+$28 on, to the cars on this row (D+$2C)
  for(;;) {
    const uint16_t car = rd16(0x1E6A + (uint32_t)rd16(DP + 0x28));
    const uint16_t at = rd16(0xFAB6 + (uint32_t)car);
    if(at == rd16(DP + 0x2C)) {
      uint16_t c2 = car;
      for(;;) {  // CF1A: car c2 on this row
        const uint16_t xrow = (uint16_t)(rd16(DP + 0x14) + 2);
        if(xrow == rd16(DP + 0x90)) goto next_row;
        bool c;
        if(c2 == 0 && !(rd16(0x0244) & 0x0001)) c = player_car_sprites(xrow);
        else c = rival_car_sprites(xrow, c2);
        if(c) goto done;
        wr16(DP + 0x28, (uint16_t)(rd16(DP + 0x28) + 2));  // D1B7
        c2 = rd16(0x1E6A + (uint32_t)rd16(DP + 0x28));
        if(rd16(0xFAB6 + (uint32_t)c2) != rd16(DP + 0x2C)) goto next_row;
      }
    }
    if(!((uint16_t)(at - rd16(DP + 0x2C)) & 0x8000)) goto next_row;  // past this row
    wr16(DP + 0x28, (uint16_t)(rd16(DP + 0x28) + 2));
  }
next_row:  // D1CD
  wr16(DP + 0x2C, (uint16_t)(rd16(DP + 0x2C) + 1));
  if(rd16(DP + 0x2C) == rd16(0x019A)) {
    wr16(DP + 0x2C, 0);
    wr16(DP + 0x28, 0);
  }
  wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 2));
  if(rd16(DP + 0x14) != rd16(DP + 0x90)) goto objects;
done:  // D1E7: the stream's end (0, $8000)
  dsp4_objects_end();
  wr16(0x1E02, 0);
  {  // the near object's highlight
    const uint32_t k = rd16(0x1DF6);
    const uint16_t v = k ? bus_rd16(0x86AE36 + k) : 0;
    if(v != 0) {
      wr16(DP + 0x14, v);
      wr16(0x1E04, 0x007F);
      const uint16_t t = bus_rd16(0x848000 + (uint32_t)rd16(0x39EE));
      const uint32_t idx = (uint16_t)((uint16_t)(t << 1) + v + (t >> 15));  // the ASL's carry
      wr16(0x1DFE, bus_rd16(0x860006 + idx));
      wr16(0x1E02, bus_rd16(0x860008 + idx));
      wr16(0x1DFE, (uint16_t)(rd16(0x6591 + (uint32_t)bus_rd16(0x860000 + (uint32_t)v)) + rd16(0x1DFE)));
      wr16(0x1E00, (uint16_t)(rd16(0x45EC) << 4));
    }
  }
  wr16(0x0186, rd16(0x0184));
  {
    const uint32_t t = (uint32_t)(((rd16(0x023A) >> 8) & 0x00FF) << 3);
    wr16(0x1E52, bus_rd16(0x86C974 + t));
    wr16(0x1E54, bus_rd16(0x86C976 + t));
    wr16(0x1E56, bus_rd16(0x86C978 + t));
  }
}

// TG3000_ROUTINE($82:CBD4) object_sprites_stream
void object_sprites_stream(void) { object_sprites_stream_at(0x00A9, 0x00DC); }

// TG3000_ROUTINE($82:D2CC) mode1_view2_sprites (map-fw-9: drafted by a delegated agent from the
// listing and object_sprites_stream_at; checked by the differential test)
// ---- draft: mode 1's second view's sprites ($82:D2CC) ----
// To go into src/misc.c after mode1_view1_sprites (it uses object_handler, car_sprite_head2,
// minimap_car, sprite_parts_stream_rom, sprite_bar_put and the dsp4_* list calls, all there).

// D508-D64B: the second player's car (car $35) on row `xrow`, player_car_sprites' code on record
// $02B3: $02CD/$1F1A/$1F26 for $021A/$1F18/$1F24, $02D0 for $021D, $02ED for $023A, $014E for
// $014C, car_sprite_head2 on car $35, $0334 for $0281. Its shadow car runs in the two-player race
// (two-race-6); its item is not in the listing (incbin: never run). The parts' results are not looked at; never fills.
bool player_car_sprites_view2(uint16_t xrow) {
  const uint16_t k8 = (uint16_t)(((rd16(0x02ED) >> 8) & 0x00FF));
  const uint32_t me = 0x0035;
  if(rd16(0x02CD) == 0) {
    wr16(0x1F26, rd16(0x1F1A));
    if(!(rd16(0x1F1A) & 0x8000)) {  // its shadow car while it shakes (two-race-6: player 1's, $82:D52B)
      wr16(DP + 0x32, rd16(0x1F1E));
      wr16(DP + 0x34, rd16(0x1F22));
      (void)car_sprite_head2(xrow, (uint16_t)me);
      dsp4_objects_car_tail(rd16(0xFABF + me), (uint16_t)(rd16(DP + 0x3C) + rd16(0x1F34) + 0x0138));
      wr16(0x1F26, (uint16_t)(rd16(0x1F1A) & 0xFFF8));
      (void)sprite_parts_stream_rom(bus_rd16(0x86C8B2 + (uint32_t)rd16(0x1F26)));
    }
  }
  if(rd16(0x02D0) & 0x8000) {  // D567: its marker
    wr16(DP + 0x32, 0);
    wr16(DP + 0x34, 0);
    (void)car_sprite_head2(xrow, (uint16_t)me);
    dsp4_objects_car_tail(rd16(0xFABF + me), (uint16_t)(rd16(DP + 0x3C) + 0x0F00));
    (void)sprite_parts_stream_rom(bus_rd16(0x86CBEC + 2 * (uint32_t)k8));
  }
  wr16(DP + 0x32, 0);  // D593: its body
  wr16(DP + 0x34, 0);
  (void)car_sprite_head2(xrow, (uint16_t)me);
  dsp4_objects_car_tail(rd16(0xFABF + me), (uint16_t)(rd16(DP + 0x3C) + 0x0F00));
  (void)sprite_parts_stream_rom(bus_rd16(0x86C97A + 8 * (uint32_t)k8));
  (void)car_sprite_head2(xrow, (uint16_t)me);  // D5C1: its bar
  dsp4_objects_car_tail(0, rd16(DP + 0x3C));
  {
    const uint32_t t = 8 * (uint32_t)k8;  // (the same full-buffer note as player_car_sprites')
    (void)sprite_bar_put(bus_rd16(0x86CC64 + t), bus_rd16(0x86CC66 + t), bus_rd16(0x86CC68 + t));
  }
  if(rd16(0x014E) == 0x0002) {  // the item (two-race-36: player_car_sprites' code on $033E/$0340,
                                // incbin, from its bytes; two extra NOPs: timing only)
    const uint16_t head[9] = {rd16(0x386A + (uint32_t)rd16(DP + 0x14)), 0x9000, 0, 0x0033, 0x0033, 0, 0, 0x7FFF,
                              rd16(0x033E)};
    (void)dsp4_objects_car(head);
    dsp4_objects_car_tail(rd16(0x0340), rd16(DP + 0x3C));
    (void)sprite_parts_stream_rom(0xAD4A);
  }
  wr16(0x0334, 0xFFFF);
  return false;  // D64A: CLC
}

void race_frame_draw_body(void) {
  wr16(DP + 0x86, 0);
  wr16(DP + 0x8E, 0);
  if(rd16(0x00B4) != 0) {
    wr16(DP + 0x86, 0x0220);
    wr16(DP + 0x8E, 0x0220);
  }
  (void)race_road_frame();
  (void)road_rows_stream();
  shake_step();
  object_sprites_stream();
  (void)target_marker_track();
}

// TG3000_ROUTINE($82:8923) race_frame_draw
void race_frame_draw(void) {
  race_frame_draw_body();
  oam_high_load();
}

// The race choice ($80:D168): the menu task leaves (its four PLAs drop two returns), the
// menu bar closes, and the pre-race screen loads. In parts between its waits, its hardware
// polls ($4212, the HDMA line counter $431A, written too) and its PLA.

// TG3000_ROUTINE($80:D16C) race_start_close
// The bar's window closing (either player's D: the $80:BE32 screen jumps here too).
void race_start_close(uint16_t dp) {
  wr16((uint16_t)(dp + 0x4C), 0);
  wr16((uint16_t)(dp + 0x4E), 0x0001);
  wr16((uint16_t)(dp + 0xEC), tg3000_rom16(0x80C5E0));
}

// TG3000_ROUTINE($80:D17F) race_start_bar
// After the bar is closed: $036A's low byte cleared, the window's HDMA lines ($81:C1E9, 30
// bytes) to $1B00, BG2's vertical scroll $FFDB.
void race_start_bar(void) {
  wr16(0x036A, (uint16_t)(rd16(0x036A) & 0xFF00));
  for(uint16_t i = 0; i < 30; i++) wr8((uint16_t)(0x1B00 + i), rom8(tg3000_rom(0x81C1E9) + i));
  video_set_bg2_vofs(0xFFDB);
}

// TG3000_ROUTINE($80:D1B4) race_start_load
// The race's NMI and IRQ targets back ($8934, $89B2; interrupts masked: SEI, a comment), the
// scroll step D+$14 (8, or $3A for $0176 bit 6), the pre-race NMI target ($E175), three
// graphics to $7F ($0000, $1000, $2700), the map at $7F:2000 filled with $0048, eight
// columns at $7F:C410... cleared, the scenery, the star layers, the sprites cleared. Returns
// the second graphic's length (the original pushes it).
uint16_t race_start_load(uint16_t dp) {
  uint16_t end;
  wr16(0x0008, 0x8934);
  wr16(0x0005, 0x89B2);
  wr16(dp + 0x14, (rd16(0x0176) & 0x0040) ? 0x003A : 0x0008);
  wr16(dp + 0x16, 0);
  wr16(0x0008, tg3000_rom16(0x80E175));
  decompress_near(dp, 0x9C, 0x8FC3, 0x7F, 0x0000, &end);
  const uint16_t len = decompress_near(dp, 0x87, 0x8190, 0x7F, 0x1000, &end);
  decompress_near(dp, 0x92, 0x80B2, 0x7F, 0x2700, &end);
  for(uint32_t x = 0x0700; x != 0; x -= 2) wr16(0x7F1FFE + x, 0x0048);
  static const uint32_t cols[8] = {0x7FC40E, 0x7FC68E, 0x7FC90E, 0x7FCB8E, 0x7FCE0E, 0x7FD08E, 0x7FD30E, 0x7FD58E};
  for(uint32_t x = 0x0280; x != 0; x -= 2)
    for(int c = 0; c < 8; c++) wr16(cols[c] + x, 0);
  scenery_build(dp);
  star_layers_init();
  oam_clear();
  return len;
}

// TG3000_ROUTINE($80:D269) race_start_setup
// The pre-race screen: the sprite records at $0500, five HDMA channels (2, 3 from $7F:0000 and
// $7F:0100; 6, 5 from the lists at $0D28 and $0D00; 4 from $95:0D14), the windows (edges $FF,
// $00; logic $AA, $0A), two colours, the palettes ($89:8452...; MVN into bank $81), seven
// graphics queued for VRAM.
void race_start_setup(void) {
  wr16(0x0504, 0);
  wr16(0x0502, 0x2D6B);
  wr16(0x0500, 0x1BE6);
  wr16(0x7F0000, 0);
  dma_hdma_setup(2, 0x01, 0x26, 0x7F0000);
  dma_hdma_setup(3, 0x01, 0x28, 0x7F0100);
  dma_hdma_setup(6, 0x01, 0x2E, 0x810D28);
  dma_hdma_setup(5, 0x01, 0x05, 0x810D00);
  wr16(0x0D00, 0);
  wr16(0x0D14, 0);
  dma_hdma_setup(4, 0x02, 0x0F, 0x950D14);
  video_hdma_enable(0x7E);
  video_set_window_position(0, 0xFF);
  video_set_window_position(1, 0x00);
  video_set_window_logic_bg(0xAA);
  video_set_window_logic_obj(0x0A);
  wr16(0x0622, 0x17FF);
  wr16(0x0624, 0x00C6);
  for(uint16_t i = 0; i < 0x60; i++) wr8((uint16_t)(0x0520 + i), rom8(tg3000_rom(0x898452) + i));
  for(uint16_t i = 0; i < 0x20; i++) wr8((uint16_t)(0x0600 + i), rom8(tg3000_rom(0x8984B2) + i));
  for(uint16_t i = 0; i < 0x20; i++) wr8((uint16_t)(0x0640 + i), rom8(tg3000_rom(0x8984D2) + i));
  wr16(0x0026, (uint16_t)(rd16(0x0026) | 0x0001));
  static const uint16_t q[7][3] = {  // size, VRAM word, $7F source
    {0x0700, 0x5000, 0xAE50}, {0x0700, 0x5400, 0xCB10}, {0x0700, 0x0000, 0xB550}, {0x0700, 0x5800, 0xBD10},
    {0x0700, 0x5C00, 0xC410}, {0x0600, 0x3010, 0xD210}, {0x0700, 0x0400, 0x2000},
  };
  for(int i = 0; i < 7; i++) {
    wr16(DP + 0x14, 0x007F);
    vram_queue_push(q[i][0], q[i][1], q[i][2], 0x007F);
  }
  wr16(DP + 0x14, 0x007F);
}

// TG3000_ROUTINE($80:D3BA) race_start_setup_end
// Four more graphics queued (the first `len` bytes, from the load), the steering state, the
// meter, the HUD's sprites, the race's music choice ($0368: by $84:A240 + the track; first
// velocity_toward_target with the old one's $81:CB14 word).
void race_start_setup_end(uint16_t len) {
  static const uint16_t q[4][3] = {{0, 0x6000, 0x1000}, {0x24E0, 0x1400, 0x2700}, {0x1A40, 0x7000, 0x4BE0}, {0x0020, 0x3000, 0x6620}};
  for(int i = 0; i < 4; i++) {
    if(i > 0) wr16(DP + 0x14, 0x007F);
    vram_queue_push(i == 0 ? len : q[i][0], q[i][1], q[i][2], 0x007F);
  }
  wr16(DP + 0x7A, 0x0072);
  steer_state_init();
  draw_meter(DP);
  race_hud_sprites(DP);
  oam_finish_0b00_near(DP);
  wr16(0x0026, (uint16_t)(rd16(0x0026) | 0x0002));
  velocity_toward_target(rom16(tg3000_rom(0x81CB14) + (uint32_t)(uint16_t)(rd16(0x0368) << 1)));
  wr16(0x0368, rom8(0x84A240 + (uint32_t)rd16(0x0444)));
}

// $80:DAAE (never run): the star layers' positions moved by their speeds, wrapping at $8800
// (star_layers_move's sibling, called when the screen scrolls back).
static void star_layers_add(void) {
  for(uint16_t x = 0; x != 0x0200; x = (uint16_t)(x + 8)) {
    uint16_t v = (uint16_t)(rd16((uint16_t)(0x0F06 + x)) + rd16((uint16_t)(0x0F00 + x)));
    if(v >= 0x8800) v = (uint16_t)(v - 0x8800);
    wr16((uint16_t)(0x0F06 + x), v);
  }
}

// A frame of the pre-race screen, and its end when the fade is done.
bool race_start_frame(uint16_t dp) {
  race_start_frame_draw(dp);
  if(rd16(0x019A) & 0x0F00) return false;
  race_start_end(dp);
  return true;
}

// TG3000_ROUTINE($80:D475) race_start_frame_draw
//
// A frame of the pre-race screen (after its wait; interrupts on: CLI, a comment): the meter;
// the animated tiles' high bytes to VRAM $3010 (a list at $0700 + 10n: step, phase; each
// phase's $80 bytes from $7E:8000 + n * $800); the big animation's frame to VRAM $2DC0
// ($480 bytes at $7F:6640 + its frame * $480, by the PPU multiplier); the camera D+$2A eased
// toward the track's place (its record by $81:C7B8 and the track), the stars moved when the
// view rises; the text colour D+$1E between the course's markers (by the CPU divider and the
// PPU multiplier); a button starts the fade out; the course's slide (D+$34/D+$36); the HUD's
// sprites; D+$30 counting the colour cycle ($81:CAFA).
void race_start_frame_draw(uint16_t dp) {
  draw_meter(dp);
  wr16(dp + 0x20, rd16(dp + 0x22));
  wr16(dp + 0x2E, rd16(dp + 0x2A));
  wr16(dp + 0x14, 0x8000);
  video_set_vram_address(0x3010);
  for(uint16_t x = 0x000A; rd16((uint16_t)(0x0700 + x)) != 0; x = (uint16_t)(x + 0x000A)) {
    const uint16_t phase = (uint16_t)(rd16((uint16_t)(0x0700 + x)) + rd16((uint16_t)(0x0702 + x)));
    wr16((uint16_t)(0x0702 + x), phase);
    dma_stream_setup(0, 0x02, 0x19, 0x7E0000 | (uint16_t)(((phase & 0x0F00) >> 1) + rd16(dp + 0x14)));
    dma_stream_size(0, 0x0080);
    dma_stream_kick(0x01);
    wr16(dp + 0x14, (uint16_t)(rd16(dp + 0x14) + 0x0800));
  }
  if(rd16(0x0700) != 0) {
    wr16(0x0702, (uint16_t)(rd16(0x0700) + rd16(0x0702)));
    const uint8_t frame = (uint8_t)(rd8(0x0703) & 0x0F);
    video_set_m7a(0x0480);
    video_set_m7b((int16_t)(frame << 8 | 0x04));
    // (port-req-R: a plain VRAM upload, word steps; the shop_infrared movie's track $2A has these
    // animated tiles, and the raw DMA the C wrote here was not one)
    video_upload_vram(0x2DC0, 0x7F0000 | (uint16_t)(0x0480 * frame + 0x6640), 0x0480);
  }
  const uint16_t rec = rom8(tg3000_rom(0x81C7B8) + (uint32_t)rd16(0x0444));
  wr16(dp + 0x2C, rec);
  wr16(dp + 0x32, rom16(tg3000_rom(0x81C7E8) + (uint32_t)rd16((uint16_t)(0x0806 + rec))));
  uint16_t d = (uint16_t)(rd16((uint16_t)(0x0804 + rec)) - rd16(dp + 0x2A));
  if(!((uint16_t)(d - 0x0008) & 0x8000)) d = 0x0008;
  else if((uint16_t)(d - 0xFFF8) & 0x8000) d = 0xFFF8;  // (never run)
  const bool odd = d & 1;
  d = (uint16_t)((d >> 1) | (d & 0x8000));  // (CMP #$8000 / ROR: halved, rounded up when positive)
  if(!(d & 0x8000)) d = (uint16_t)(d + odd);
  wr16(dp + 0x2A, (uint16_t)(d + rd16(dp + 0x2A)));
  const uint16_t rise = (uint16_t)(rd16(dp + 0x2A) - rd16(dp + 0x20) - 0x0080);
  if(!(rise & 0x8000)) {
    if(!((uint16_t)(rise - 0x0003) & 0x8000) && rd16(dp + 0x22) != 0x00FF) {
      wr16(dp + 0x22, (uint16_t)(rd16(dp + 0x22) + 3));
      star_layers_move();
    }
  } else if((uint16_t)(rise - 0xFFFD) & 0x8000 && rd16(dp + 0x22) != 0) {  // never run
    wr16(dp + 0x22, (uint16_t)(rd16(dp + 0x22) - 3));
    star_layers_add();
  }
  for(uint16_t x = 0;; x = (uint16_t)(x + 4)) {
    const uint16_t at = rd16(dp + 0x2E), mark = rd16((uint16_t)(0x0884 + x));
    if(at == mark) {
      wr16(dp + 0x1E, rom16(tg3000_rom(0x81CAEE) + (uint32_t)rd16((uint16_t)(0x0882 + x))));
      break;
    }
    if(at < mark) {  // between two markers: the colour interpolated
      const uint16_t prev = rd16((uint16_t)(0x0880 + x));
      const uint16_t num = (uint16_t)(at - prev), dividend = (uint16_t)(num << 8 | num >> 8);
      const uint8_t divisor = (uint8_t)(mark - prev);
      const uint16_t q = divisor ? (uint16_t)(dividend / divisor) : 0xFFFF;
      const uint16_t y1 = rd16((uint16_t)(0x0882 + x)), y0 = rd16((uint16_t)(0x087E + x));
      const uint8_t b = (uint8_t)(rom8(tg3000_rom(0x81CAEE) + (uint32_t)y1) - rom8(tg3000_rom(0x81CAEE) + (uint32_t)y0));
      video_set_m7a((int16_t)q);
      video_set_m7b((int16_t)(b << 8 | q >> 8));
      const uint32_t p = (uint32_t)((int32_t)(int16_t)q * (int8_t)b);
      wr16(dp + 0x1E, (uint16_t)(rom16(tg3000_rom(0x81CAEE) + (uint32_t)y0) + (uint16_t)(p >> 8)));
      break;
    }
    if((uint16_t)(x + 4) == rd16(0x0880)) break;  // (never run: past the last marker)
  }
  bool press = (rd16(0x0012) & 0xC0C0) != 0;
  wr16(0x0012, (uint16_t)(rd16(0x0012) & ~0xC0C0));
  if(!press) {
    press = (rd16(0x000E) & 0xC0C0) != 0;
    wr16(0x000E, (uint16_t)(rd16(0x000E) & ~0xC0C0));
  }
  if(press) {
    wr16(0x0198, 0);
    wr16(0x0196, 0xFF80);
    sfx_confirm_at(dp);
  }
  if(rd16(dp + 0x30) < 0x000D && rd16(dp + 0x26) != 0) {
    wr16(dp + 0x34, (uint16_t)(rd16(dp + 0x34) + rd16(dp + 0x38)));
    wr16(dp + 0x36, (uint16_t)(rd16(dp + 0x36) + rd16(dp + 0x3A)));
    wr16(dp + 0x26, (uint16_t)(rd16(dp + 0x26) - 1));
  }
  race_hud_sprites(dp);
  oam_finish_0b00_near(dp);
  wr16(0x0026, (uint16_t)(rd16(0x0026) | 0x0002));
  wr16(dp + 0x30, (uint16_t)(rd16(dp + 0x30) - 1));
  if(rd16(dp + 0x30) & 0x8000) {
    wr16(dp + 0x30, 0x000C);
    wr16(dp + 0x24, (uint16_t)(rd8(dp + 0x37) << 8 | rd8(dp + 0x35)));
  }
  const uint16_t k = rd16(dp + 0x30) < 0x000C ? rd16(dp + 0x30) : 0;
  wr16(dp + 0x7C, rom16(tg3000_rom(0x81CAFA) + (uint32_t)(uint16_t)(k << 1)));
}

// TG3000_ROUTINE($80:D668) race_start_end
// The pre-race screen's end (its fade done): the race's NMI and IRQ targets back (SEI: a
// comment), HDMA off, the track's bit in $036A and its number in $036B.
void race_start_end(uint16_t dp) {
  wr16(0x019A, 0);
  wr16(0x0005, 0x89B2);
  video_hdma_enable(0x00);  // (a 16-bit store at $420B)
  wr16(0x0008, 0x8934);
  wr16(0x0196, 0);
  const uint16_t bits = rd16((uint16_t)(0x0808 + rd16(dp + 0x2C)));
  wr16(0x036A, (uint16_t)(bits | rd16(0x036A)));
  uint16_t a = 1, n = 0;
  while(!(bits & a)) {
    a = (uint16_t)(a << 1);
    n++;
  }
  wr8(0x036B, (uint8_t)n);
}

// $80:D17F-$80:D668: the race's start screen, task 1 alone (its NMI is its own from the load on).
void race_start_screen(void) {
  race_start_bar();
  // ($80:D1A1-$80:D1B3: past hblank, the HDMA's line counter for channel 1 awaited at $10 and set
  // to $14, a raster detail with no state in WRAM: a port has no HDMA to adjust)
  const uint16_t len = race_start_load(DP);
  while(rd16(DP + 0x16) == 0) platform_wait_vblank();
  wait_frames(1);
  while(rd16(DP + 0x2A) != rd16(DP + 0x28)) platform_wait_vblank();
  wr16(0x0008, tg3000_rom16(0x80D784));
  wait_frames(1);
  wr16(0x0008, 0x8934);
  wait_frames(1);
  race_start_setup();
  race_start_setup_end(len);
  const uint16_t queued = rd16(0x0028);
  while(rd16(0x002A) != queued) platform_wait_vblank();
  video_set_main_screen(0x17);
  video_set_sub_screen(0x10);
  video_set_main_window_mask(0x17);
  video_set_sub_window_mask(0x00);
  wr16(DP + 0x7C, 0x5FA6);
  wr16(0x0008, tg3000_rom16(0x80E28C));
  wr16(DP + 0x16, 0);
  if(rd16(0x0176) & 0x0040) {
    video_set_bg3_vofs(0xFFFF);
    video_set_bg1_vofs(0xFFFF);
    video_set_bg2_vofs(0xFFFF);
    wr16(0x0198, 0x0F00);
    wr16(0x0196, 0x0100);
    wr16(0x019A, 0x0100);
  }
  do {
    wait_frames(1);
  } while(!race_start_frame(DP));
}
