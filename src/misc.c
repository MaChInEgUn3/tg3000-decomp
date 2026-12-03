// SPDX-License-Identifier: GPL-3.0-or-later
// What fits none of the topic files: the VS race's projections and small shared pieces.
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

// The VS race's road projection ($85:A471), road_rows_project's counterpart for the four players
// (DSP-4 command $0D, with no track-event rows): each player's pass is the same code with its
// record, tables and constants (below; in the original's order: players 3, 1, 4, 2). Each pass
// is followed by its HDMA list's tail, of two kinds (A: the first of a pair, B: the second).
typedef struct {
  uint16_t rec, tab, sky, rows, bands, x_small, x_big, k1, k2, pairs;
  uint8_t save24;
  uint16_t at22, at18, list, sub, base_k, edge1, edge2, e0add, fin_at;
  bool a_type;
} VsProjView;

static const VsProjView vs_proj_views[4] = {
  {0x0262, 0x3DEC, 0x0178, 0x356C, 0x4D95, 0x2B2B, 0x2C2B, 0x00DC, 0x01C4, 0x0AF6, 0x94, 0x0166, 0x015E, 0x00D0, 0x74, 0x6C, 0xAB28, 0xA79C, 0x1546, 0x1548, true},
  {0x0200, 0x3AEC, 0x0174, 0x34EC, 0x4CFD, 0x272B, 0x282B, 0x006C, 0x01C4, 0x0796, 0x90, 0x0164, 0x015C, 0x00D0, 0x04, 0x68, 0xA968, 0xA5DC, 0x1536, 0x1538, false},
  {0x0315, 0x436C, 0x0180, 0x35AC, 0x4DE1, 0x2D2B, 0x2E2B, 0x00DC, 0x013C, 0x11B6, 0x96, 0x016A, 0x0162, 0x00D2, 0x74, 0x6C, 0xAB28, 0xA79C, 0x1566, 0x1568, true},
  {0x02B3, 0x406C, 0x017C, 0x352C, 0x4D49, 0x292B, 0x2A2B, 0x006C, 0x013C, 0x0E56, 0x92, 0x0168, 0x0160, 0x00D2, 0x04, 0x68, 0xA968, 0xA5DC, 0x1556, 0x1558, false},
};

static uint16_t vs_proj_ext(const VsProjView* c, uint8_t v) {  // BIT #$80 / BEQ / ORA #$FF00
  (void)c;
  return sext8(v);
}

static void vs_proj_pass(const VsProjView* c) {
  const bool small = rd16(0x00B4) != 0;
  const uint16_t band = small ? 0x0023 : 0x0045;
  wr16(DP + 0x18, small ? c->x_small : c->x_big);
  wr16(DP + 0x1A, small ? 0x019C : 0x033C);
  wr16(DP + 0x1C, small ? 0x0004 : 0x01A4);
  wr16(DP + 0x14, (uint16_t)(0x0080 - ((rd16(c->rec + 0x25) >> 1) & 0x007E)));
  wr16(DP + 0x16, (uint16_t)((rd16(c->rec + 0x26) << 1) & 0x003E));
  const uint32_t x = rd16(DP + 0x16);
  const uint16_t at = rd16(DP + 0x14);
  const uint16_t ahead = xba16((uint16_t)((uint16_t)(0x0080 - at) >> 1)), behind = xba16((uint16_t)(at >> 1));
  uint16_t lo, hi;
  road_product32(rd16(c->tab + x), 0xFC00, &lo, &hi);
  wr16(c->sky, (uint16_t)(hi + (lo >= 0x8000 ? 1 : 0)));
  road_product32(rd16(c->tab + 0x82 + x), ahead, &lo, &hi);
  wr16(DP + 0x1E, (uint16_t)(rd16(c->rec + 8) - (uint16_t)(hi << 2 | lo >> 14)));
  road_product32(rd16(DP + 0x1E), behind, &lo, &hi);  // (its answers dropped: $20 cleared)
  wr16(DP + 0x20, 0);
  road_product32(rd16(c->tab + 2 + x), ahead, &lo, &hi);
  wr16(DP + 0x26, (uint16_t)-(uint16_t)(hi << 2 | lo >> 14));
  road_product32(rd16(DP + 0x26), behind, &lo, &hi);
  wr16(DP + 0x28, (uint16_t)(hi << 2 | lo >> 14));
  wr16(c->bands + band, c->k1);
  // dsp4-0d-1: $0D is $01 (measured on the firmware, outputs only): its 15 header words as sent;
  // its first row's two words after the height, $20 and $28, are $01's three as $20, $28's low
  // byte << 8 and its high byte sign-extended. src/dsp4.c's road answers it, rounding and all.
  uint16_t head[15] = {0x0000, 0x0033, 0x0033, 0xFFCB, 0x00BF, c->k1, rd16(c->rec), rd16(c->rec + 2), c->k2,
                       rd16(DP + 0x1A), 0x00C0, 0, 0, 0, 0};
  wr16(DP + 0x22, (uint16_t)(band - 1));
  wr16(DP + 0x24, 2);
  head[11] = (uint16_t)(rd16(DP + 0x1D) & 0xFF00);
  head[12] = vs_proj_ext(c, rd8(DP + 0x1F));
  head[13] = (uint16_t)(rd16(DP + 0x25) & 0xFF00);
  head[14] = vs_proj_ext(c, rd8(DP + 0x27));
  Dsp4Road road;
  dsp4_road_start(&road, head);
  bool first = true;
  for(;;) {
    wr16(DP + 0x30, bus_rd16(0x83ACEC + rd16(DP + 0x14)));
    uint16_t firstWords[3];
    if(first) {
      const uint16_t w28 = rd16(DP + 0x28);
      firstWords[0] = rd16(DP + 0x20);
      firstWords[1] = (uint16_t)(w28 << 8);
      firstWords[2] = sext8((uint8_t)(w28 >> 8));
    }
    const uint32_t k = rd16(DP + 0x16);
    const uint16_t track[3] = {rd16(c->tab + 0x82 + k), rd16(c->tab + 2 + k), rd16(c->tab + 0x102 + k)};
    wr16(DP + 0x16, (uint16_t)(k + 2));
    uint16_t answer[4];
    static uint16_t lines[512][3];
    const uint16_t count = (uint16_t)dsp4_road_row(&road, rd16(DP + 0x30), first ? firstWords : NULL, track, answer, lines, 512);
    first = false;
    const uint32_t r = rd16(DP + 0x24);
    for(uint32_t col = 0; col < 4; col++) wr16(c->rows + 0x100 * col + r, answer[col]);
    wr16(c->rows + 0x400 + r, rd16(DP + 0x30));
    wr16(c->rows + 0x500 + r, rd16(DP + 0x14));
    wr16(DP + 0x24, (uint16_t)(r + 2));
    if(count != 0) {
      const uint32_t b = rd16(DP + 0x22);
      wr8(c->bands + b, (uint8_t)(rd8(c->bands + 1 + b) - (uint8_t)count));
      const uint16_t s = rd16(c->tab + 0x200 + (uint32_t)rd16(DP + 0x16));  // the object's bytes in bank $90
      const uint16_t y = rd16(DP + 0x18);
      for(uint16_t i = 0; i < 8; i++) wr8((uint16_t)(y - i), bus_rd8(0x900000 + (uint16_t)(s - i)));  // MVP, top down
      wr16(DP + 0x18, (uint16_t)(y - 8));
      uint16_t last = 0;
      for(uint16_t n = 0; n < count; n++) {
        last = lines[n][0];
        wr16(c->pairs + 2 + (uint32_t)last, lines[n][1]);  // in low WRAM (DB $30)
        wr16(c->pairs + (uint32_t)last, lines[n][2]);
      }
      wr16(DP + 0x22, (uint16_t)(rd16(DP + 0x22) - 1));
      if(cmp_n(last, rd16(DP + 0x1C))) return;  // CPX $1C / BMI: straight to the tail
    }
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 0x0080));
    if(rd16(DP + 0x14) >= 0x0E00) return;
  }
}

static void vs_proj_tail(const VsProjView* c) {
  // (the original ends the $0D stream with $8000 here; src/dsp4.c's road has no stream to end)
  wr16(DP + c->save24, rd16(DP + 0x24));
  wr16(c->bands + 0x23, 0);
  wr16(c->bands + 0x45, 0);
  wr16(c->at22, rd16(DP + 0x22));
  wr16(c->at18, (uint16_t)(rd16(DP + 0x18) + 1));
  uint16_t y = rd16(c->list);
  wr16(y, c->a_type ? 0x0000 : 0x0008);
  y = (uint16_t)(y - 3);
  uint16_t a = (uint16_t)(rd8(c->bands + 1 + (uint32_t)rd16(DP + 0x22)) - c->sub);
  if(a & 0x8000) a = 0;  // the last band's line below the limit: 0 (never run; decoded from the ROM)
  wr16(DP + 0x14, a);
  wr16(y, (uint16_t)((uint16_t)(c->base_k - a) | 0x0080));
  wr16((uint16_t)(y + 1), (uint16_t)(c->pairs + rd16(DP + 0x1A) - (uint16_t)((uint16_t)(0x0067 - a) << 2)));
  y = (uint16_t)(y - 3);
  const uint16_t r37 = rd16(c->rec + 0x37);
  a = (uint16_t)(r37 + 0x0040);
  if(a & 0x8000) {
    a = 0;
  }
  wr16(DP + 0x16, a);
  uint16_t d = (uint16_t)(a - rd16(DP + 0x14));
  if(d & 0x8000) {
    wr16(y, (uint16_t)((uint16_t)-d | 0x0080));
    wr16(DP + 0x14, a);
    wr16((uint16_t)(y + 1), (uint16_t)((uint16_t)(a << 2) + c->edge1));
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
    wr16((uint16_t)(y + 1), c->edge2);
    y = (uint16_t)(y - 3);
  }
  if(!c->a_type) wr16(y, 0x0004);
  wr16(c->list, y);
  wr16(c->fin_at + (uint32_t)rd16(0x00E0), (uint16_t)((c->a_type ? 0x004B : 0x00BB) - r37));
}

// TG3000_ROUTINE($85:A471) vs_road_project
uint16_t vs_road_project(void) {
  const bool small = rd16(0x00B4) != 0;
  wr16(0x00E0, small ? 4 : 0);
  wr16(0x00D0, small ? 0x06E0 : 0x06C2);
  for(int i = 0; i < 2; i++) {
    vs_proj_pass(&vs_proj_views[i]);
    vs_proj_tail(&vs_proj_views[i]);
  }
  wr16(0x00E0, small ? 4 : 0);
  wr16(0x00D2, small ? 0x0758 : 0x073A);
  for(int i = 2; i < 4; i++) {
    vs_proj_pass(&vs_proj_views[i]);
    vs_proj_tail(&vs_proj_views[i]);
  }
  wr16(0x016C, rd16(0x015C));
  wr16(0x016E, rd16(0x015E));
  wr16(0x0170, rd16(0x0160));
  wr16(0x0172, rd16(0x0162));
  return vs_bands_merge();
}

/*
 * Differences applied against mode1_view1_sprites / object_sprites_stream_at (view 1 -> view 2),
 * each checked in asm/bank_02.asm lines 7823-8406:
 *
 * Prologue
 *   D2D0  $0184 = $0186                      -> $0188 + $0440
 *   D2E0  D+$1A = D+$8E + $200               -> D+$8E + $200 + $440
 *   D2EE  D+$3C test on D+$C8                -> D+$CA
 *   D30A..D32D  race order: $0225/$0227      -> $02D8/$02DA (tables $1E90/$1E68 unchanged)
 *   D339  D+$2C = $0226                      -> $02D9
 *   D343..D389  mini-map: view 1 = (at from $0226/$1E66, D+$14=$0235, attr $FAD1) then
 *         ($02D9/$1E68, $02E8, $FAD1+$35), both y $1E;
 *         view 2 = ($02D9/$1E68, D+$14=$0235, attr $FAD1+$35) then ($0226/$1E66, $02E8, $FAD1),
 *         both y $8E. (Only the at/attr pairs swap; the D+$14 values keep their order.)
 *   D392..D3C1  $09 words: centre $39 -> $A9; word 6 $0004 -> $0074; bottom $6C -> $DC;
 *         test $1EF2 -> $1EFC, its negative case incbin: the same bytes (two-race-36).
 * Body setup
 *   D3C4  D+$14 = 0                          -> $0040; D3C9 D+$92 += $0040 (new)
 *   D3D1  D+$16 = $0226 << 2                 -> $02D9 << 2
 *   D3DF  D+$30 = $1EDE << 2                 -> $1EE2 << 2
 *   D3E6  segment $019C + $1E5E              -> $019C + $1E62
 *   D400  D+$36's test $1E66                 -> $1E68
 *   D40A  clear $1DF6, $1DF8                 -> $1DF8, $1DFA
 *   D410  $34EC = $34EE - $020C              -> $352C = $352E - $02BF
 *   D41C  $36EC = $36EE - sext8($0209)       -> $372C = $372E - $02BB (a 16-bit SBC, no sign extension)
 *         $356C += $34EC, $376C += $36EC     -> (absent)
 *   D428  $386C = $33                        -> $38AC = $33
 *   D42F  $39EC = $39EE - $80                -> $3A2C = $3A2E - $80
 *   D43B  JMP $CEFD                          -> JMP $D4EB
 * Objects
 *   D451/D459  jump length $1EE0             -> $1EE4
 *   D49F/D4CB  heights $45EC                 -> $46C8; D4B8 $495C -> $4A38
 *   D4D3  near object $1DF6                  -> $1DF8
 *   D4C7  view 1's far-case JMP $D1E7 (static) -> incbin; unreachable (the far case's BCS goes to
 *         D4AE's JMP $D7D3), so no trap.
 *   D4E7  empty slot: two NOPs fewer (timing only)
 * Cars loop
 *   D50D  row end D+$90                      -> D+$92; D7CC the same
 *   D511  own car $0000                      -> $0035; D516 its flag $0244 -> $02F7
 * Player car (player_car_sprites_view2)
 *   D51E  $021A -> $02CD; D523 $1F18/$1F24 -> $1F1A/$1F26; the shadow car's code (D52B..D561)
 *         is incbin -> tg3000_unported("$82:D52B ...") after the store to $1F26.
 *   D562  marker test $021D                  -> $02D0
 *   car_sprite_head(xrow, 0)                 -> car_sprite_head2(xrow, $35) (Y = $35 from TXY)
 *   tails' $FABF (X = Y = 0)                 -> $FABF + $35 (X = Y = $35 after car_sprite_head2's TYX)
 *   $023A (k8)                               -> $02ED
 *   view 1's dead LDA $86CC6A,X              -> absent (no effect)
 *   D5ED  item test $014C                    -> $014E; the item's code (D5F5..D643) incbin: the
 *         same bytes on $033E/$0340 for $028B/$028D (two-race-36)
 *   D647  $0281 = $FFFF                      -> $0334 = $FFFF
 * Rival (rival_car_sprites_view2)
 *   $0281/$0283/$0293                        -> $0334/$0336/$0346
 *   branch road: $376E/$376C/$356E/$356C     -> $36EE/$36EC/$34EE/$34EC; attr $1000 | $FAD1 -> D+$3C | $FAD1
 *         (D6E3); its d $356C - $356E -> $34EC - $34EE. So both cases are the same and the
 *         $FADE test is dropped (no side effect: a read only).
 *   D67B  one extra NOP (timing only)
 * End
 *   D7DC  $1E02 = 0                          -> $1E0A = 0
 *   D7DF  near object $1DF6                  -> $1DF8
 *   D7F0  $1E04 = $7F                        -> $1E0C
 *   D7F3  $39EE                              -> $3A2E
 *   D804/D80B/D81D  $1DFE/$1E02/$1DFE        -> $1E06/$1E0A/$1E06
 *   D820  $1E00 = $45EC << 4                 -> $1E08 = ($46C8 << 4) + $1000
 *   D82F  $0186 = $0184                      -> $0188 = $0184 - $0440
 *   D839  (new) D+$92 -= $0040 (on both the normal and the early (full-buffer) exit)
 *   D841  $023A, $1E52/$1E54/$1E56           -> $02ED, $1E58/$1E5A/$1E5C
 *
 * Unsure / to check in the harness:
 *   - The mini-map order: the listing pairs D+$14 = $0235 with player 2's dot ($02D9, car $35)
 *     and $02E8 with player 1's ($0226, car 0). Transcribed as written; it matters only when
 *     $82:DC68[$047B] is negative (minimap_car's D+$14 test).
 *   - $372C = $372E - $02BB reads a word at $02BB (record + 8), not view 1's sign-extended byte
 *     at record + 9: a real difference in the bytes, transcribed as is.
 *   - The dsp4_list_sizes call is placed after D+$1A/D+$3C (listing order); view 1's C calls it
 *     before them. Neither dsp4_list_open nor dsp4_list_sizes touches WRAM (checked in
 *     src/dsp4.c: they set dsp4_sp only), so the order makes no difference.
 *   - Three traps depend on entry state ($1EFC negative; $02CD == 0 with $1F1A not negative;
 *     $014E == 2). If the fuzz phase hits one, that is never-run code being reached, not a
 *     transcription error.
 *   - The $1EFC-negative trap is raised before dsp4_objects_begin (the original would have sent
 *     6 of the 7 words first); it stops the program either way.
 *   - The player car's shadow trap fires after $1F26 = $1F1A, like the original's STA before
 *     its BMI.
 *   - The incbin at D4C7 (3 bytes, after the far case's BRA) is unreachable, so it has no trap.
 *   - Not declared in misc.h / map/symbols.txt / routines.c yet (a draft only).
 */

// ---- the VS race's four views' sprites ($82:BE18, $C170, $C489, $C7BA) ----
// object_sprites_stream's per-player counterparts: one body, each view's slice of the road's rows
// (D+$14 from `first` to D+`end`) and its player's record `rec`. Commands $0E, $05 (views 0 and 2)
// and $09 go on the tape. Against the one-player's: no mini-map (command $03), no segment jumps,
// no branch-road rival, a short own-car path, the VS object handlers ($82:7FFE + kind * 2). The
// carry at the end is the original's. One never-run path stays a trap: view 0's highlight tail
// ($1DF6, which nothing in the VS race sets). The own car shaking (+$31) is port request AH's.
// $82:CB39 (port request AH, incbin until now, decoded through map/static_code.txt): a shaking own
// car's extra sprites, after its row's line was sent ($82:BFB1 and its copies): D+$36 = its record's
// +$3B byte * 2, D+$38 = the next random word (rng_next_long), then a car object run ($9000, the
// car's $FAB4, $33, $33, $FABB twice, D+$34, D+$39's bits 0-1 + the word at $82:CBB8 + D+$36 +
// $FABB; its answer dead), its tail (D+$39's bits 2-3 + $82:CBC6's word + $FABF, D+$3C) and the
// parts at $86:CE44 + 2 * (the random word mod 3, the CPU divider)
static void vs_car_shake_sprites(uint16_t line, uint32_t c, uint16_t shake) {
  wr16(DP + 0x36, (uint16_t)((shake & 0x00FF) << 1));
  const uint16_t r = rng_next_long(NULL);
  wr16(DP + 0x38, r);
  const uint32_t d36 = rd16(DP + 0x36);
  const uint16_t b39 = rd16(DP + 0x39);
  const uint16_t head[9] = {line, 0x9000, rd16(0xFAB4 + c), 0x0033, 0x0033, rd16(0xFABB + c), rd16(0xFABB + c),
                            rd16(DP + 0x34),
                            (uint16_t)((b39 & 0x0003) + bus_rd16(0x82CBB8 + d36) + rd16(0xFABB + c))};
  (void)dsp4_objects_car(head);
  dsp4_objects_car_tail((uint16_t)(((b39 >> 2) & 0x0003) + bus_rd16(0x82CBC6 + d36) + rd16(0xFABF + c)),
                        rd16(DP + 0x3C));
  (void)sprite_parts_stream(bus_rd16(0x86CE44 + 2 * (uint32_t)(r % 3)));
}

typedef struct {
  uint16_t rec, first, end, car, nearT, farT, buf, bias, limit, bump, clr;
  bool five;  // command $05 after $0E (views 0 and 2)
  uint16_t head[8];
} VsSprites;
static const VsSprites vs_sprites_tab[4] = {
  {0x0200, 0x00, 0x90, 0x00, 0x45EC, 0x495C, 0x0186, 0x0000, 0x0100, 0x0000, 0x1DF6, true,
   {0x0009, 0x003C, 0x0039, 0, 0x0000, 0x0078, 0x0004, 0x006C}},
  {0x02B3, 0x40, 0x92, 0x35, 0x46C8, 0x4A38, 0x0186, 0x0000, 0x0200, 0x0192, 0x1DF8, false,
   {0x0009, 0x00C4, 0x0039, 0, 0x0088, 0x0100, 0x0004, 0x006C}},
  {0x0262, 0x80, 0x94, 0x6A, 0x47A4, 0x4B14, 0x0188, 0x0440, 0x0540, 0x0194, 0x1DFA, true,
   {0x0009, 0x003C, 0x00A9, 0, 0x0000, 0x0078, 0x0074, 0x00DC}},
  {0x0315, 0xC0, 0x96, 0x9F, 0x4880, 0x4BF0, 0x0188, 0x0440, 0x0640, 0x0196, 0x1DFC, false,
   {0x0009, 0x00C4, 0x00A9, 0, 0x0088, 0x0100, 0x0074, 0x00DC}},
};

// TG3000_ROUTINE($82:DD3B) vs_object_flat
// The VS race's flat object: object_sprite_flat with the third rows' shape (sprite_put_rows_c).
bool vs_object_flat(uint16_t x) {
  object_sprite_setup(x);
  wr16(DP + 0x22, 0);
  return sprite_put_rows_c();
}

// TG3000_ROUTINE($82:DD69) vs_object_group
// The VS race's group of four: at p, -p, -p - $80 and p + $80 (object_sprite_group's way, rows c).
bool vs_object_group(uint16_t x) {
  object_sprite_setup(x);
  wr16(DP + 0x22, 0);
  if(sprite_put_rows_c()) return true;
  sprite_place_negate();
  if(sprite_put_rows_c()) return true;
  sprite_place_back();
  if(sprite_put_rows_c()) return true;
  sprite_place_negate();
  return sprite_put_rows_c();
}

// The VS object handlers by the table at $82:7FFE + kind * 2 (kind 0 reads below the table).
static bool vs_object_handler(uint16_t kind2) {
  if(kind2 == 0) tg3000_unported("$82:BF3D: kind 0 (JSR ($7FFE,X) below the table)");
  switch(bus_rd16(0x827FFE + (uint32_t)kind2)) {
    case 0xDD3B: return vs_object_flat(kind2);
    case 0xDD69: return vs_object_group(kind2);
    case 0xDCEC: return object_sprite_kind0(kind2);
    case 0xDA46: clc_82DA46(); return false;
    default: tg3000_unported("$82:7FFE: a VS object handler of no kind"); return false;
  }
}

static uint32_t vs_car_pos(uint32_t car) { return rd16(0xFAB5 + car) | (uint32_t)rd16(0xFAB7 + car) << 16; }

static bool vs_sprites(const VsSprites* v) {
  const uint32_t R = v->rec, k = v->first;
  wr16(0x0184, (uint16_t)(rd16(v->buf) + v->bias));
  dsp4_list_view();  // $000E (dsp4-0e-1: the view, 16 slivers a line)
  wr16(DP + 0x1A, (uint16_t)(rd16(DP + 0x8E) + v->limit));
  wr16(DP + 0x3C, 0x1000);
  if(v->five) dsp4_list_sizes();
  {  // the player's place in the race order: D+$28 (0-8)
    uint16_t y = 8;
    const uint32_t me = rd16(R + 0x25) | (uint32_t)rd16(R + 0x27) << 16;
    if(me < vs_car_pos(rd16(0x1E70))) {
      for(y = 6; y != 0; y = (uint16_t)(y - 2))
        if(me >= vs_car_pos(rd16(0x1E68 + (uint32_t)y))) break;
    }
    wr16(DP + 0x28, y);
  }
  wr16(DP + 0x2C, rd16(R + 0x26));
  dsp4_objects_begin(&v->head[1]);  // the $09 stream (head[0] its command word)
  wr16(DP + 0x14, v->first);
  if(v->bump) wr16(v->bump, (uint16_t)(rd16(v->bump) + v->first));
  wr16(DP + 0x16, (uint16_t)(rd16(R + 0x26) << 2));
  wr16(DP + 0x18, (uint16_t)(rd16(0x019A) << 2));
  wr16(v->clr, 0);
  wr16((uint16_t)(v->clr + 2), 0);
  wr16(0x34EC + k, (uint16_t)(rd16(0x34EE + k) - rd16(R + 0x0C)));
  wr16(0x37EC + k, 0x006C);
  wr16(0x36EC + k, (uint16_t)(rd16(0x36EE + k) - sext8(rd8(R + 9))));  // (its sign extension: never run)
  wr16(0x39EC + k, (uint16_t)(rd16(0x39EE + k) - 0x0080));
  goto cars;
objects:  // the row D+$14's object, if any
  {
    const uint16_t x = rd16(DP + 0x16);
    uint16_t a = (uint16_t)(x + 4);
    if(a >= rd16(DP + 0x18)) a = (uint16_t)(a - rd16(DP + 0x18));
    wr16(DP + 0x16, a);
    const uint16_t w = rd16(0x8CB3 + (uint32_t)x);
    if(w == 0) {
      dsp4_objects_slot(rd16(0x37EC + (uint32_t)rd16(DP + 0x14)));
    } else {
      wr16(DP + 0x1C, x);
      const uint16_t kind2 = (uint16_t)(((w >> 8) & 0x007F) << 1);
      wr16(DP + 0x1E, kind2);
      wr16(DP + 0x3A, rd16(DP + 0x3C));
      const bool near = rd16(0x39EC + (uint32_t)rd16(DP + 0x14)) < 0x03C2;
      wr16(DP + 0x26, rd16((near ? v->nearT : v->farT) + (uint32_t)bus_rd16(0x86AD66 + kind2)));
      if(vs_object_handler(kind2)) goto done;  // the buffer full (a JMP to the end: never run)
    }
  }
cars:  // the cars on this row (D+$2C), from the race order at D+$28
  {
    uint16_t car = rd16(0x1E6A + (uint32_t)rd16(DP + 0x28));
    if(rd16(0xFAB6 + (uint32_t)car) != rd16(DP + 0x2C)) goto next_row;
    for(;;) {
      const uint32_t c = car, r14 = rd16(DP + 0x14);
      if((uint16_t)(r14 + 2) == rd16(DP + v->end)) goto next_row;
      const uint32_t frame = (uint16_t)(((rd16(0xFAB5 + c) >> 1) & 0x007E) + rd16(0x39EC + r14));
      wr16(DP + 0x34, bus_rd16(0x83ACEC + frame));
      bool full;
      if(!(rd16(R + 0x44) & 1) && car == v->car) {  // the player's own car
        // port request AH: shaking (+$31 set), its extra sprites first ($82:BFB1 and its copies)
        if(rd16(R + 0x31) != 0) vs_car_shake_sprites(rd16(0x37EC + r14), c, rd16(R + 0x3B));
        const uint16_t head[9] = {rd16(0x37EC + r14), 0x9000, rd16(0xFAB4 + c), 0x0033, 0x0033, rd16(R + 2), rd16(R + 2),
                                  rd16(DP + 0x34), rd16(R + 2)};
        wr16(DP + 0x2A, dsp4_objects_car(head));
        dsp4_objects_car_tail(rd16(0xFABF + c), (uint16_t)(rd16(DP + 0x3C) | rd16(0xFAD1 + c)));
        full = sprite_parts_stream(bus_rd16(0x86C89E + (uint32_t)((rd16(R + 0x3B) << 1) & 0x00FE)));
      } else {  // a rival's way
        const uint16_t head[9] = {rd16(0x37EC + r14), 0x9000, rd16(0xFAB4 + c), rd16(0x36EE + r14), rd16(0x36EC + r14),
                                  rd16(0x34EE + r14), rd16(0x34EC + r14), bus_rd16(0x83ACEC + frame), rd16(0xFABB + c)};
        wr16(DP + 0x2A, dsp4_objects_car(head));
        dsp4_objects_car_tail(rd16(0xFABF + c), (uint16_t)(rd16(DP + 0x3C) | rd16(0xFAD1 + c)));
        const uint16_t d = (uint16_t)(rd16(0x34EC + r14) - rd16(0x34EE + r14));
        const uint16_t a = (uint16_t)(rd16(DP + 0x2A) - (uint16_t)(d << 1));
        static const uint16_t steps[] = {0xFFA0, 0xFFC0, 0xFFE8, 0x0018, 0x0040, 0x0060};
        uint32_t band = 0;
        for(unsigned i = 0; i < 6; i++, band += 2)
          if((uint16_t)(a - steps[i]) & 0x8000) break;
        const uint16_t parts = (uint16_t)(bus_rd16(0x86AFD8 + band) + bus_rd16(0x849180 + frame));
        full = sprite_parts_stream(bus_rd16(0x860000 + (uint32_t)parts));
      }
      if(full) goto done;
      wr16(DP + 0x28, (uint16_t)(rd16(DP + 0x28) + 2));
      car = rd16(0x1E6A + (uint32_t)rd16(DP + 0x28));
      if(rd16(0xFAB6 + (uint32_t)car) != rd16(DP + 0x2C)) break;
    }
  }
next_row:
  wr16(DP + 0x2C, (uint16_t)(rd16(DP + 0x2C) + 1));
  if(rd16(DP + 0x2C) == rd16(0x019A)) {
    wr16(DP + 0x2C, 0);
    wr16(DP + 0x28, 0);
  }
  wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 2));
  if(rd16(DP + 0x14) != rd16(DP + v->end)) goto objects;
done:
  dsp4_objects_end();  // (0, $8000)
  bool c = true;  // the carry at the original's exits
  if(v->first == 0) {
    wr16(0x1E02, 0);
    // the near object's highlight ($82:C123-$C167; two-race-54, from its bytes; dead in the VS race:
    // view 0's head clears $1DF6 ($82:BEBE) and no VS code sets it). Player 1's copy ($82:D1F8)
    // with two differences: no stop on a zero table word, and the row table at $84:8100
    if(rd16(0x1DF6) != 0) {
      const uint16_t v = bus_rd16(0x86AE36 + (uint32_t)rd16(0x1DF6));
      wr16(DP + 0x14, v);
      wr16(0x1E04, 0x007F);
      const uint16_t t = bus_rd16(0x848100 + (uint32_t)rd16(0x39EE));
      const uint32_t idx = (uint16_t)((uint16_t)(t << 1) + v + (t >> 15));  // the ASL's carry
      wr16(0x1DFE, bus_rd16(0x860006 + idx));
      wr16(0x1E02, bus_rd16(0x860008 + idx));
      wr16(0x1DFE, (uint16_t)(rd16(0x6591 + (uint32_t)bus_rd16(0x860000 + (uint32_t)v)) + rd16(0x1DFE)));
      wr16(0x1E00, (uint16_t)(rd16(0x45EC) << 4));
      c = (rd16(0x45EC) & 0x1000) != 0;  // the exit's carry: the fourth ASL's (view 0 has no bump or bias)
    }
  }
  if(v->bump) {
    const uint16_t b = rd16(v->bump);
    c = b >= v->first;
    wr16(v->bump, (uint16_t)(b - v->first));
  }
  const uint16_t b4 = rd16(0x0184);
  if(v->bias) c = b4 >= v->bias;
  wr16(v->buf, (uint16_t)(b4 - v->bias));
  return c;
}

// TG3000_ROUTINE($82:BE18) vs_sprites_view0
bool vs_sprites_view0(void) { return vs_sprites(&vs_sprites_tab[0]); }
// TG3000_ROUTINE($82:C170) vs_sprites_view1
bool vs_sprites_view1(void) { return vs_sprites(&vs_sprites_tab[1]); }
// TG3000_ROUTINE($82:C489) vs_sprites_view2
bool vs_sprites_view2(void) { return vs_sprites(&vs_sprites_tab[2]); }
// TG3000_ROUTINE($82:C7BA) vs_sprites_view3
bool vs_sprites_view3(void) { return vs_sprites(&vs_sprites_tab[3]); }
