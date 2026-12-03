// SPDX-License-Identifier: GPL-3.0-or-later
// Pieces of the race NMI's full frame ($85:83CE).
#ifndef TG3000_RACE_FRAME_H
#define TG3000_RACE_FRAME_H

#include <stdint.h>

#include <stdbool.h>

// The race's VRAM upload queue: a ring of 128 transfers in parallel word tables in
// $7E:F433-$7E:F9B2, indexed by a byte offset (even, wraps at $100). Each entry: size,
// source address, VRAM word address, source bank (low byte; bit 15 set = skip the entry),
// and an optional WRAM address ($7E:xxxx, 0 = none) that gets a word once it is sent.
#define RACE_QUEUE_SIZE 0xF433
#define RACE_QUEUE_SRC 0xF533
#define RACE_QUEUE_DEST 0xF633
#define RACE_QUEUE_BANK 0xF733
#define RACE_QUEUE_FLAG_ADR 0xF833
#define RACE_QUEUE_FLAG_VAL 0xF933
#define RACE_QUEUE_TAIL 0x00FE    // next entry to send
#define RACE_QUEUE_HEAD 0x0100    // where the next entry goes
#define RACE_DMA_BUDGET 0x00FC    // bytes the frame may still send by DMA (signed)

bool race_upload_queue_drain(void);       // true: a flag word was written
bool race_upload_queue_drain_long(void);  // $83:96D1
void race_view_scrolls(void);
void race_view_scrolls_long(void);              // $83:96D5
void vs_view_scrolls(void);               // $83:886A, the VS split screen's race_view_scrolls
void mode1_view_scrolls(void);            // $83:8909, the same for mode 1's two views
void vs_hud_draw(void);                   // $83:9B49, race_hud_draw for the VS split screen's four players
// The VS race's progress strip, VRAM words $57A0-$587F, as the game wrote them: the C's own copy
// (port request H; the original reads VRAM back). Loaded from the race's graphics buffer right
// after their upload (`src`: the words for $57C0), then kept by vs_hud_draw's writes.
void vs_strip_load(uint32_t src);
uint16_t vs_strip_word(uint16_t vram_word);
void vs_strip_set(uint16_t vram_word, uint16_t value);
void nmi_vs_full(void);                   // $83:9777, the VS split screen's NMI frame (then its tail)
void race_cycle_blocks(void);             // $85:9147
// Port request M: the BG mode ($09 or $29) the race NMIs' band start last chose (race_bands_start,
// vs_bands_start, mode1_bands_start), the value they write to $2105; a port's drawing may read it.
extern uint8_t race_bg_mode;
void race_hud_draw(void);                 // $85:8814 (long)
void mode1_hud_draw(void);                // $85:95C7: race_hud_draw for mode 1's two players (RTS)
void irq_race_band(void);                 // $85:87BA, the race's raster IRQ
void irq_vs_band(void);                   // $83:8A26, the VS race's raster IRQ (top views)
void irq_vs_band2(void);                  // $83:8BE3, the same for the bottom views
void irq_mode1_band(void);                // $85:93A7, mode 1's raster IRQ (top view): irq_vs_band's at dot $65
void nmi_mode1_full(void);                // $85:8B49, mode 1's full NMI frame (then its tail)
void irq_mode1_split(void);               // $85:9405, mode 1's split between its views (irq_vs_split's, with the bottom palette)
void irq_mode1_band2(void);               // $85:956B, the same for its bottom view
void irq_vs_split(void);                  // $83:8A84, the split between the VS race's two halves
void nmi_race_full(void);                 // $85:83CE, the race NMI's full frame (then its tail)

#endif
