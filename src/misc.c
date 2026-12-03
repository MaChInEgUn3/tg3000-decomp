// SPDX-License-Identifier: GPL-3.0-or-later
// A few small routines that fit none of the topic files.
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

// TG3000_ROUTINE($8A:B909) tilemap_offset
uint16_t tilemap_offset(void) {
  uint16_t column = (uint16_t)(rd16(DP + 0x36) << 1);
  wr16(DP + 0x36, column);
  return (uint16_t)((rd16(DP + 0x38) << 6) + column);
}

// TG3000_ROUTINE($80:8FFC) shop_level_marks_return
// (two-race-2: the two-player shop runs it on task 2's direct page, $0200)
uint16_t shop_level_marks_return_at(uint16_t dp) {  // (on its caller's direct page: two-race-2)
  uint16_t x = rd16(dp + 0x74), count = rd16(dp + 0xEE);
  if(count != 0) wr16(dp + 0xEE, --count);
  // absolute,X past $FFFF carries into DB + 1, whose low 8 KB is the same WRAM: 16 bits
  wr16((uint16_t)(0x0902 + x), 0x3892);
  wr16((uint16_t)(0x0900 + x), (uint16_t)(0x085A + count + rd16(dp + 0xE7)));
  wr16((uint16_t)(0x0B01 + x), 0x0100);
  wr16((uint16_t)(0x0906 + x), 0x3890);
  wr16((uint16_t)(0x0904 + x), (uint16_t)(0x0A5C + rd16(dp + 0xE7)));
  wr16((uint16_t)(0x0B05 + x), 0x0100);
  wr16(dp + 0x74, (uint16_t)(x + 8));
  return (uint16_t)(x + 8);
}
uint16_t shop_level_marks_return(void) { return shop_level_marks_return_at(DP); }

// TG3000_ROUTINE($82:F380) func_82F380
void func_82F380(void) {}

// TG3000_ROUTINE($82:FB1C) func_82FB1C
void func_82FB1C(void) {}

// TG3000_ROUTINE($80:B94F) empty_80B94F
void empty_80B94F(void) {}

// TG3000_ROUTINE($80:F225) empty_80F225
void empty_80F225(void) {}

// TG3000_ROUTINE($8A:96AD) two_player_last_screen (long)
// The two-player game's last screen (two-race-52, from its bytes; never run: no movie plays the
// two-player game's eight tracks): results_screen with $1B38's low byte set ($FF: TSB) instead
// of cleared; its own text_map_clear, variant_offsets_add and results_text, then JMP $94D5, into
// results_screen's code (to its RTL).
void two_player_last_screen(void) {
  wr16(0x1B38, (uint16_t)(rd16(0x1B38) | 0x00FF));
  results_screen_load_rest();
  results_screen_show();
}

// two-player-load: two_player_last_screen's part up to the first wait (its row's endAt $8A:95EB)
void two_player_last_screen_load(void) {
  wr16(0x1B38, (uint16_t)(rd16(0x1B38) | 0x00FF));
  results_screen_load_rest();
}

// TG3000_ROUTINE($84:A553) demo_track_pick
// The demo race's track into $047B, from the random generator: in the two-player mode
// ($03DC & 3 == 2) its low three bits; otherwise the high word of (its value >> 1) times 94,
// by the DSP-4's multiply (0-46).
void demo_track_pick(void) {
  if((rd16(0x03DC) & 3) == 2) {
    wr16(0x047B, (uint16_t)(rng_next_long(NULL) & 7));
    return;
  }
  const uint16_t r = (uint16_t)(rng_next_long(NULL) >> 1);
  wr16(0x047B, (uint16_t)((uint32_t)dsp4_multiply((int16_t)r, 0x005E) >> 16));
}

// One player's prize: decimal adds into the money at `money`; *v = the last add's V.
static bool prize_one(uint16_t place_at, uint16_t money, uint16_t bonus_at, bool carry, bool* v) {
  const uint16_t place = rd16(place_at);
  if(place & 0x8000) return carry;
  const uint32_t p = (uint16_t)(place << 2);
  bool c = false;
  wr16(money, adc_decimal16(rd16(money), bus_rd16(0x84A2B3 + p), &c, v));
  wr16(money + 2u, adc_decimal16(rd16(money + 2u), bus_rd16(0x84A2B5 + p), &c, v));
  for(uint32_t x = 0;; x += 4) {
    const uint16_t bits = rd16(bonus_at);
    wr16(bonus_at, (uint16_t)(bits >> 1));
    c = bits & 1;
    if(c) {
      c = false;
      wr16(money, adc_decimal16(rd16(money), bus_rd16(0x84A2DB + x), &c, v));
      wr16(money + 2u, adc_decimal16(rd16(money + 2u), bus_rd16(0x84A2DD + x), &c, v));
    }
    if(rd16(bonus_at) == 0) return c;
  }
}

// TG3000_ROUTINE($84:A388) prize_money_award
bool prize_money_award(bool carry, bool* overflow) {
  carry = prize_one(0x03A8, 0x038E, 0x03AB, carry, overflow);
  return prize_one(0x03D7, 0x03BD, 0x03DA, carry, overflow);
}
