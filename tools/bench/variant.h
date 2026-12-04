// SPDX-License-Identifier: GPL-3.0-or-later
// jp-2: another release of the game on the bench (the Japanese or European cartridge). A map
// from tools/variant_map.py (map/jp_map.txt) says where each USA code and data range sits in
// it; the difftest's registry (USA addresses) is translated through it. Without a map every
// function here is the identity.
#ifndef BENCH_VARIANT_H
#define BENCH_VARIANT_H

#include <stdbool.h>
#include <stdint.h>

// Load `path` for the loaded `rom` (1 MB): refuses (false, a message) a map made for another
// ROM (the map's checksum line).
bool variant_load(const char* path, const uint8_t* rom);
bool variant_on(void);
// A USA CPU address in ROM -> the same place in the loaded release ($80+ mirror kept);
// work RAM and I/O addresses unchanged. *exact (may be NULL) = false when the place is in no
// mapped range (the nearest range below in its bank gives the offset).
uint32_t variant_addr(uint32_t us, bool* exact);
// The loaded release's CPU address in ROM -> the USA place it was mapped from, or `adr`
// itself when it maps from none (code of the release's own).
uint32_t variant_us(uint32_t adr);

#endif
