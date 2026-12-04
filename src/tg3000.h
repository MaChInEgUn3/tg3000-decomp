// SPDX-License-Identifier: GPL-3.0-or-later
// Top Gear 3000 — readable C of the game logic.
//
// Game state lives in one flat array at the original WRAM offsets, so the bench can
// compare it byte for byte with the original game. Always access it through the
// helpers below (explicit little-endian), never by casting pointers: the code must
// also build on big-endian CPUs such as the 68000.
#ifndef TG3000_H
#define TG3000_H

#include <stdbool.h>
#include <stdint.h>

#define TG3000_WRAM_SIZE 0x20000

extern uint8_t g_ram[TG3000_WRAM_SIZE];  // $7E:0000-$7F:FFFF
extern const uint8_t* g_rom;              // the 1 MB ROM image, as file offsets

// jp-2: the release the ROM image is (the USA's, the Japanese or the European one). The C is
// written with the USA's addresses. A ROM place the original's code names itself (a table, a
// graphic, a routine's address kept in work RAM) goes through tg3000_rom(); a pointer read out
// of the ROM's own data is already the loaded release's and is used as it is. The platform
// sets the pieces for another release (tools/variant_map.py's map); NULL is the USA ROM.
typedef struct {
  uint32_t from, to;  // [from, to): USA file offsets
  int32_t delta;      // added to reach the release's file offset
  bool same;          // the bytes are equal (a data range); code moves with its operands changed
} TgRomPiece;
extern const TgRomPiece* g_rom_pieces;  // sorted by `from`
extern int g_rom_piece_count;
// A USA CPU address in ROM -> the loaded release's (the bank's $80 mirror bit kept); other
// addresses (work RAM, I/O) unchanged.
uint32_t tg3000_rom(uint32_t us);
// The low word of tg3000_rom (a routine's or a table's address within its bank).
static inline uint16_t tg3000_rom16(uint32_t us) { return (uint16_t)tg3000_rom(us); }
// The loaded release's CPU address in ROM -> the USA place it was moved from (itself if none).
uint32_t tg3000_rom_us(uint32_t adr);
// Port request (jp-2): true when the USA bytes [us, us + size) sit unchanged in the loaded
// release, all within one equal range (always true on the USA ROM). False: moved in pieces,
// changed, or unknown; such a table's place must come from the code (tg3000_rom) and be checked.
bool tg3000_rom_range_same(uint32_t us, uint32_t size);
// A code address read out of one of the original's jump tables in `bank` (a handler word): the
// USA's address for it, which the C compares and switches on.
static inline uint16_t code_us(uint8_t bank, uint16_t word) {
  return (uint16_t)tg3000_rom_us((uint32_t)bank << 16 | word);
}
// Which release it is, for the few places where the releases behave differently (set by the
// platform with the pieces; the cartridge header's region byte: $01 USA, $00 Japan, $02 Europe).
typedef enum { TG3000_USA = 0, TG3000_JAPAN, TG3000_EUROPE } TgRelease;
extern TgRelease g_release;

// The platform is told first (port request 2: a player sees what was hit; it may not return).
void platform_unported(const char* what);

// Code the movies never run and that is not ported yet: reaching it in C stops the program
// (`what` names it), after platform_unported.
static inline void tg3000_unported(const char* what) {
  platform_unported(what);
  __builtin_trap();
}

static inline uint8_t rd8(uint32_t adr) { return g_ram[adr & (TG3000_WRAM_SIZE - 1)]; }

static inline uint16_t rd16(uint32_t adr) {
  return (uint16_t)(rd8(adr) | (rd8(adr + 1) << 8));
}

static inline void wr8(uint32_t adr, uint8_t val) { g_ram[adr & (TG3000_WRAM_SIZE - 1)] = val; }

static inline void wr16(uint32_t adr, uint16_t val) {
  wr8(adr, (uint8_t)val);
  wr8(adr + 1, (uint8_t)(val >> 8));
}

// The direct page the game runs with: every routine entry seen so far had D = $0100, so
// the original's "direct page $14" is WRAM $0114. (The bench checks D on every entry.)
#define DP 0x0100

// Read the ROM through a 24-bit bus address (LoROM: bank & $7F selects a 32 KB half).
static inline uint8_t rom8(uint32_t bus) {
  return g_rom[(((bus >> 16) & 0x7F) << 15) | (bus & 0x7FFF)];
}

static inline uint16_t rom16(uint32_t bus) {
  return (uint16_t)(rom8(bus) | (rom8((bus & 0xFF0000) | ((bus + 1) & 0xFFFF)) << 8));
}

// Read/write through a 24-bit bus address, for the original's long and DB-relative
// pointers: $7E/$7F and $0000-$1FFF of banks $00-$3F/$80-$BF are WRAM; other reads come
// from ROM. (No pointer the game follows here points at hardware registers.)
static inline int bus_wram(uint32_t bus, uint32_t* index) {
  uint8_t bank = (uint8_t)(bus >> 16);
  uint16_t adr = (uint16_t)bus;
  if(bank == 0x7E || bank == 0x7F) { *index = ((uint32_t)(bank - 0x7E) << 16) | adr; return 1; }
  if((bank & 0x7F) < 0x40 && adr < 0x2000) { *index = adr; return 1; }
  return 0;
}

static inline uint8_t bus_rd8(uint32_t bus) {
  uint32_t i = 0;  // (set whenever it is read; GCC cannot always see it)
  return bus_wram(bus, &i) ? g_ram[i] : rom8(bus);
}

static inline uint16_t bus_rd16(uint32_t bus) {
  return (uint16_t)(bus_rd8(bus) | (bus_rd8(bus + 1) << 8));
}

static inline void bus_wr8(uint32_t bus, uint8_t val) {
  uint32_t i;
  if(bus_wram(bus, &i)) wr8(i, val);
}

static inline void bus_wr16(uint32_t bus, uint16_t val) {
  uint32_t i;
  if(bus_wram(bus, &i)) wr16(i, val);
}

static inline uint32_t rd32(uint32_t adr) { return rd16(adr) | ((uint32_t)rd16(adr + 2) << 16); }

static inline void wr32(uint32_t adr, uint32_t val) {
  wr16(adr, (uint16_t)val);
  wr16(adr + 2, (uint16_t)(val >> 16));
}

#endif
