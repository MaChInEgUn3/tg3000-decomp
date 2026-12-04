// SPDX-License-Identifier: GPL-3.0-or-later
// Power-on and the top loop: the title card, the intro, the menus and the games they start.
#include "boot.h"

#include "ending.h"

#include <string.h>

#include "frame.h"
#include "misc.h"
#include "platform.h"
#include "sound.h"
#include "tg3000.h"
#include "video_dma.h"
#include "shop.h"
#include "vs.h"

// TG3000_ROUTINE($80:8002) game_boot_head
void game_boot_head(void) {
  platform_set_interrupts(0x00);
  platform_wait_vblank_start();
  video_hdma_enable(0x00);
  video_set_display(0x80);
  platform_wait_vblank_start();
}

// TG3000_ROUTINE($80:803C) game_boot_body
// (between the two, $80:802E-$80:803B: D = $0100, the stack at $1FFF, a JML into the fast
// bank: the CPU's own set-up)
void game_boot_body(void) {
  memset(&g_ram[0x10000], 0, 0x10000);   // $7F:0000-$FFFF
  memset(&g_ram[0x0000], 0, 0x0366);     // $7E:0000-$0365
  memset(&g_ram[0x03E0], 0, 0xFA3A - 0x03E0);  // $7E:03E0-$FA39
  video_load_screen(0x8080A0);
  sound_boot(DP);
  interrupt_vectors_init();
  platform_set_interrupts(0x81);
}

// TG3000_ROUTINE($80:807A) game_boot_tail
// (the NMI is on from here: its first one lands during the saved data's check)
void game_boot_tail(void) {
  save_data_check();
  platform_wait_dsp4_start();
}

void game_boot(void) {
  game_boot_head();
  game_boot_body();
  game_boot_tail();
}

// TG3000_ROUTINE($80:FC2D) options_entry_head
// (its D = $0100 and DB = $8A are the CPU's)
void options_entry_head(void) { video_hdma_enable(0x00); }

// TG3000_ROUTINE($80:FC45) options_entry_tail
void options_entry_tail(void) {
  clear_dp_scratch();
  for(uint16_t x = 0; x < 0x0100; x += 2) wr16((uint16_t)(0x0D00 + x), 0);
  video_hdma_enable(0x00);
}

void options_entry(uint16_t x) {
  options_entry_head();
  options_screens(x);
  options_entry_tail();
}

// TG3000_ROUTINE($80:89EB) top_volumes
void top_volumes(void) {
  wr8(0x045F, 0x01);
  wr8(0x045D, 0x7F);
  wr8(0x045C, 0x7F);
  wr8(0x045E, 0x7F);
}

// TG3000_ROUTINE($80:8A2B) top_after_options
// After the options' main menu, up to the test of bit 13 of $03DC: TOP_OPT_DEMO when it is set (the
// title screen, left alone, asks for its demo race; $80:8A61), else TOP_OPT_GAME ($80:8A71); with bit
// 15 set (DISPLAY CREDITS), the credits first and TOP_OPT_CREDITS (the top again).
int top_after_options(void) {
  if(!(rd16(0x03DC) & 0x5000)) results_init();
  const uint16_t v = rd16(0x03DC);
  wr16(0x03DC, (uint16_t)(v & ~0x8000));
  if(v & 0x8000) {  // $80:8A3F (two-race-70, from its bytes; the code DISPLAY CREDITS sets it): the credits
    sound_load_waiting(2);
    game_credits();
    sound_load_waiting(0);
    return TOP_OPT_CREDITS;  // (BRA $8A1F: the top again)
  }
  wr16(0x03DC, (uint16_t)(rd16(0x03DC) & ~0x4000));
  return (rd16(0x03DC) & 0x2000) ? TOP_OPT_DEMO : TOP_OPT_GAME;
}

// TG3000_ROUTINE($80:8A61) top_demo_head
// The demo race's flag: the low byte of $047D set (cleared for a game, $80:8A71).
void top_demo_head(void) { wr16(0x047D, (uint16_t)(rd16(0x047D) | 0x00FF)); }

// TG3000_ROUTINE($80:8A71) top_pick_mode
// A game: the low byte of $047D cleared; true for the two-player game ($03DC & $F == 2).
bool top_pick_mode(void) {
  wr16(0x047D, (uint16_t)(rd16(0x047D) & 0xFF00));
  return (rd16(0x03DC) & 0x000F) == 2;
}

// TG3000_ROUTINE($80:8A9B) top_tallies
// (the track in D+$14)
void top_tallies(void) {
  if(rd16(0x0444) == 0) return;
  wr16(DP + 0x14, 0);
  do {
    result_tally_at(rd16(DP + 0x14));
    result_slot_step_at(rd16(DP + 0x14));
    wr16(DP + 0x14, (uint16_t)(rd16(DP + 0x14) + 1));
  } while(rd16(DP + 0x14) != rd16(0x0444));
}

// TG3000_ROUTINE($80:8AC3) top_race_prep
void top_race_prep(void) {
  wr16(0x03E0, 0xFFFF);
  wr16(0x047B, rd16(0x0444));
}

// TG3000_ROUTINE($80:8ADF) top_after_race
bool top_after_race(void) {
  wr16(0x03E0, 0x0001);
  return rd16(0x0446) == 0xFFFF;  // no ticker: the championship is over ($80:8B11, never run)
}

// TG3000_ROUTINE($80:8AF1) top_after_ticker
// (the test at $30, $80:8B09: the two-player race runs it, two_race.txt)
bool top_after_ticker(void) {
  if(rd16(0x03E2) & 0x0001) return false;
  uint16_t v = rd16(0x03A8);
  if((rd16(0x03DC) & 0x00F0) == 0x0030) v &= rd16(0x03D7);
  return (v & 0x8000) != 0;  // no place: the championship is over ($80:8B11; race1_demos runs it)
}

// TG3000_ROUTINE($80:8B25) top_after_title
// $80:FC82: the game's ending (two-race-68; ending.txt runs it): HDMA off, the ending ($8A:D017 with
// X = 0, D = $0100, DB $8A), the direct page cleared ($8A:8001), HDMA off. $80:FC7D is the same with
// X = 1 (game_credits): the credits alone.
static void game_ending_x(uint16_t x) {
  video_hdma_enable(0x00);
  ending_run(x);
  clear_dp_scratch();
  video_hdma_enable(0x00);
}
static void game_ending(void) { game_ending_x(0); }
// TG3000_ROUTINE($80:FC7D) game_credits (long)
void game_credits(void) { game_ending_x(1); }

int top_after_title(void) {
  if(rd16(0x0444) == 0x00FF) {  // $80:8B5F (never run): the last track done
    game_ending();
    const uint16_t v = rd16(0x03DC);
    if((v & 0x0300) != 0x0200) wr16(0x03DC, (uint16_t)(v + 0x0100));  // the next difficulty
    return TOP_OVER;
  }
  wr16(0x047B, rd16(0x0444));
  if((uint16_t)rom8(0x84A240 + (uint32_t)rd16(0x0444)) == rd16(0x0368)) return TOP_NEXT;
  if(!(rd16(0x03E2) & 0x0001) && player_in_top5()) {  // $80:8B50 (never run): not in the first five
    options_entry(3);
    return TOP_OVER;
  }
  return TOP_PASSWORD;
}

// $80:8A8C: the championship's loop, until the championship is over (back to $80:8A1F)
static void championship(void) {
  champ_screen(true);
  save_data_seal();
  player_in_top5();
  bool overflow = false;
  track_snap(&overflow);
  top_tallies();
  for(;;) {
    result_tally();
    shop_screen();
    result_slot_step();
    top_race_prep();
    race_wrapper();
    wait_03e0();
    sound_load_menu(DP, 1);
    if(top_after_race()) return;
    ticker_screen();
    if(top_after_ticker()) return;
    prize_money_award(false, &overflow);
    results_screen_run();
    title_screen_run(rd16(0x047B));
    track_next();
    const int next = top_after_title();
    if(next == TOP_OVER) return;
    if(next == TOP_PASSWORD) options_entry(1);
    champ_screen(false);
  }
}

// $80:FBF8 (never run): the two-player game's last screen ($8A:96AD, two-race-52), then HDMA off
// (results_screen_run_close's code: $420C and $420B = 0).
static void two_player_final(void) {
  two_player_last_screen();
  results_screen_run_close();
}

// $80:8B79-$80:8BC4: the two-player game: races (and their results) up to track 7, then its last
// screen and the slots' order. Its race end and results are never run in the movies.
static void two_player_game(void) {
  player_in_top5();
  for(;;) {
    top_race_prep();  // $80:8B7D
    race_wrapper();
    wait_03e0();
    sound_load_menu(DP, 1);
    wr16(0x03E0, 0x0001);
    if(rd16(0x0446) == 0xFFFF) return;
    if(rd16(0x0444) == 0x0007) {
      wr16(0x0444, 0);
      two_player_final();
      player_in_top5();
      return;
    }
    results_screen_run();
    wr16(0x0444, (uint16_t)(rd16(0x0444) + 1));
  }
}

// eu-1: the European release's own screen on power-on, before the title card (EU $85:CDF7; no
// USA counterpart, its places are the European ROM's): the screen image $81:CB81, two graphics
// ($85:CE7E to VRAM $1000, $85:D436 to 0) and 16 colours ($85:D4E1); faded in, shown 180 frames
// or until a button on any pad, faded out.
void europe_boot_screen(void) {
  europe_boot_screen_load();
  europe_boot_screen_show();
}

// (europe_boot_screen up to its fade in, EU $85:CE3D)
void europe_boot_screen_load(void) {
  video_load_screen_long(0x81CB81);
  wr16(0x019A, 0);
  video_set_main_screen(0x01);  // (16-bit stores: $212C/$212D, $212E/$212F, $2107/$2108, $210B/$210C)
  video_set_sub_screen(0x00);
  video_set_main_window_mask(0x00);
  video_set_sub_window_mask(0x00);
  video_set_bg_map(1, 0x00);
  video_set_bg_map(2, 0x00);
  video_set_bg_tiles(0, 0x01);
  video_set_bg_tiles(1, 0x00);
  decompress_to_vram(DP, 0x85, 0xCE7E, 0x1000);
  decompress_to_vram(DP, 0x85, 0xD436, 0x0000);
  upload_cgram_now(0x00, 0x85, 0xD4E1, 0x0020);
}

// eu-1: europe_boot_screen from its fade in (EU $85:CE3D; its own row: the load's decompressions
// make lag frames, harness-15, as title_screen's do)
void europe_boot_screen_show(void) {
  wr16(0x0198, 0x0F00);
  wr16(0x0196, 0x0080);
  wr16(0x0114, 0x00B4);
  do {
    const uint16_t was = rd16(0x0024);
    while(rd16(0x0024) == was) platform_wait_vblank();
    if((rd16(0x000C) | rd16(0x0010) | rd16(0x0014) | rd16(0x0018)) & 0xFFF0) break;
    wr16(0x0114, (uint16_t)(rd16(0x0114) - 1));
  } while(rd16(0x0114) != 0);
  wr16(0x0198, 0);
  wr16(0x0196, 0xFF80);
  while(rd16(0x0196) != 0) platform_wait_vblank();
}

void game_main(void) {
  game_boot();
  // $80:89DB: $045A's top bit (the word at $0459) set by save_data_check when the saved data in
  // WRAM ($0366, and its copy at $7E:FA3B) failed its checksum: a power-on. Then the title card
  // and the intro. Clear after a reset (WRAM kept, two-race-71): $80:8A04, the sound set and the
  // volumes alone, straight to the options' main menu.
  const bool powerOn = (rd16(0x0459) & 0x8000) != 0;
  if(powerOn && g_release == TG3000_EUROPE) europe_boot_screen();  // eu-1 (EU $80:89E0)
  if(powerOn) options_entry(2);
  sound_load_set(DP, 0);
  top_volumes();
  if(powerOn) intro_screen();
  for(;;) {  // $80:8A1F
    results_init();
    options_entry(0);
    save_data_seal();
    const int next = top_after_options();
    if(next == TOP_OPT_CREDITS) continue;  // (the credits, then the top again)
    if(next == TOP_OPT_DEMO) {  // $80:8A61: the title's demo race, then the top again
      top_demo_head();
      demo_track_pick();
      race_wrapper();
    } else if(top_pick_mode()) two_player_game();  // $80:8B79
    else championship();
  }
}
