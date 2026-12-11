// SPDX-License-Identifier: GPL-3.0-or-later
// Per-routine differential test (see difftest.h).
//
// Live samples: when the CPU reaches a registered entry (also inside another routine's
// sample, up to MAX_DEPTH deep), WRAM and the registers are copied; the original runs on to its return (an interrupt inside discards the sample,
// a hardware access fails it, since the C cannot reproduce it yet); then the C runs from
// the copy and WRAM (minus the stack bytes the routine pushed), registers and flags must
// match. Fuzz samples do the same from synthetic inputs, run on the interpreter after the
// movie, so every branch is reached. A routine passes only if every instruction start in
// its extent ran in a compared sample.
#include "difftest.h"
#include "dsp4_bridge.h"
#include "dsp4.h"
bool dsp4_bridge_firmware_on(void);  // (tools/bench/dsp4_bridge.cpp, harness-29)
void dsp4_bridge_direct(const uint8_t* bytes, int nWrite, int nRead);  // (dsp4-01t)

#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "coverage.h"
#include "opflags.h"
#include "cpu.h"
#include "dma.h"
#include "ppu.h"
#include "routines.h"
#include "variant.h"
#include "tg3000.h"

uint8_t g_ram[TG3000_WRAM_SIZE];
const uint8_t* g_rom;

#define MAX_SAMPLES 4000     // compared live samples per routine
#define SAMPLE_STRIDE 3      // take one entry in N...
#define SAMPLE_ALL_FIRST 32  // ...after the first entries, which are all taken: a routine the
                             // movies enter only a few times gets every entry compared
#define MAX_EXTENT 0x1000   // a row's extent in bytes (findStarts refuses a longer one)
#define MAX_CONTRACTS 8
#define MAX_INSNS 4000000    // a sample that runs longer is abandoned
#define FOREIGN_IRQS 2000   // two-race-8: interrupts a waiting sample may spend on another task's stack
static uint32_t foreignSince;  // (two-race-8: the interrupt count + 1 when it went foreign, 0 for none)
#define WATCH_CAP 400        // flag liveness: instructions watched after a return
#define WATCH_CAP_HANDLER 20000  // after a prologue's end: its target runs to its RTI (which writes all flags)
#define MIN_WATCHED 100      // fewer watched returns than this: every flag counts as live

enum { FN = 8, FV = 4, FZ = 2, FC = 1 };
static const char flagNames[4] = {'N', 'V', 'Z', 'C'};
static const uint8_t flagBits[4] = {FN, FV, FZ, FC};

typedef struct {
  uint16_t d;
  uint8_t db;
  bool m8, x8, e;
} Contract;

typedef struct {
  unsigned long entries, samples, pass, fail, interrupted, abandoned, fuzzPass, fuzzFail, fuzzRequested;
  unsigned long hidden;  // entries inside a handler a waiting sample records (not sampled)
  unsigned long replayPass, replayFail, replayRequested;  // interrupted entries run again (see Replay)
  unsigned long replayListApart;  // dsp4-09p: replays set apart for a tainted sprite list (not lost)
  bool contractBroken;
  Contract contracts[MAX_CONTRACTS];
  int contractCount;
  bool starts[MAX_EXTENT], visited[MAX_EXTENT];
  // harness-37: the paths of compared samples (live, replayed, fuzz), which alone are credited,
  // and those of the interrupted samples kept for a replay
  bool visitedCmp[MAX_EXTENT], visitedKept[MAX_EXTENT];
  int keptSpread;  // a `replays` row's replays kept by the spread rule (the rest: by a new path)
  char firstFailure[400];
  // flags: compared separately; a mismatch only fails the routine if the flag is live
  unsigned long watched, live[4], dead[4], flagMismatch[4];
  // harness-17: watches of a cut (a sample that ended at endAt, inside a routine) that found
  // the flag written in straight-line code after it; at every watched cut: dead there
  unsigned long straightDead[4];
  char firstFlagFailure[4][160];
  // the original's PPU field writes in live samples: scanlines, how many while the picture
  // is being drawn (line < 225, screen on), BG modes, HDMA targets at the time, and how
  // many samples changed a field's value
  int ppuLineMin, ppuLineMax, ppuDotMin, ppuDotMax;
  bool ppuLines;
  unsigned long ppuWrites, ppuDrawn, ppuSamplesChanged;
  unsigned long foreignStack;  // passing samples that waited through a switch to another task's stack
  // harness-15: waiting samples an interrupt stopped outside a wait (a lag frame), failing
  // ones (not a failure while some sample without lag passes), and passes without lag
  unsigned long lagFail, cleanPass;
  unsigned long apartFail, apartPass;  // dsp4-01t: samples whose road ran on an unknown rounding
  unsigned long fuzzApart, replayApart;  // and fuzz cases and replays, not counted
  char firstApartFailure[400];
  char firstLagFailure[400];
  uint8_t ppuModes;
  uint8_t ppuHdma[32];  // B-bus addresses ($21xx) of HDMA channels active at the writes
} Stats;

static Snes* snes;
static const Routine* table;
static int tableCount;
static Stats* stats;

// Samples in progress, innermost last: a registered routine called from inside another
// one's sample gets its own sample too (it would otherwise never be sampled once its
// callers are registered).
#define MAX_DEPTH 8
#define MAX_EFFECTS 512  // track_objects_stream's replay on the password movie makes 158
// harness-18: a row with a budget (maxInsns: a screen's frame loop, thousands of frames)
// keeps more effects and input reads; the buffers live outside the sample, one per depth
#define MAX_EFFECTS_LONG (1 << 19)  // harness-38: a race sound set sends about 200,000 port writes
#define MAX_INPUTS 256
#define MAX_INPUTS_LONG (1 << 19)  // (serial pad reads count every bit: ~70 a frame)
// dsp4-09n: the sprite list shadow (see trackSprites)
enum { SH_IDLE, SH_ARGS, SH_READS, SH_OBJ0, SH_OBJ1, SH_HEAD, SH_TAIL, SH_PART, SH_SKIP };
typedef struct {
  Dsp4Sprites list;  // (shOrig's own; shC works on src/dsp4.c's)
  bool own;          // the list is its own (swapped in and out); else src/dsp4.c's
  bool live, lost, afterRead, half, halfRead, tainted;
  uint8_t byte;
  int state, cmd, need, got, lists, after;
  uint16_t args[9], expect[40];
  int expectN, expectAt;
  int readMode, readLeft;  // dsp4-09o: how the answer's length is read (the game's reads decide it)
  bool pendingOpen;  // dsp4-09q: a $0003 seen after an answer: the list opens if $0005 follows
  bool foreign;      // dsp4-09q: in a VS list ($000E), which the shadow does not follow
  unsigned long nLists, nClean, nTainted, nLost;
} Shadow;
static Shadow shC;  // (dsp4-09o: the C's; defined with the original's at trackSprites)
static void shByte(Shadow* sh, uint8_t val, bool read);

typedef struct { uint16_t reg; uint8_t val; uint32_t frame; } InputRead;  // frame: cpu_interruptCount
// `vram`: for a raw DMA to VMDATA ($2118/$2119), the VRAM state it wrote with (vramPack:
// the word pointer and VMAIN's fields), 0 otherwise.
typedef struct { int kind; uint32_t target, src, size, vram; } Effect;

// PPU fields the C sets through platform calls (src/platform.h): the original's register
// writes are compared by end state, as the bench's PPU decoded them (which fields were
// written, and their final values). Bits of each field that the PPU keeps:
static const uint16_t ppuFieldMask[PF_COUNT] = {
  0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0x1FFF, 0x1FFF, 0x1FFF, 0x1FFF, 0x03FF, 0x03FF, 0x03FF, 0x03FF, 0x03FF, 0x03FF, 0x03FF, 0x03FF, 0x1F, 0x1F, 0x1F};
static const char* const ppuFieldName[PF_COUNT] = {
  "M7A", "M7B", "M7C", "M7D", "M7X", "M7Y", "M7HOFS", "M7VOFS", "BG1HOFS", "BG1VOFS", "BG2HOFS", "BG2VOFS",
  "BG3HOFS", "BG3VOFS", "BG4HOFS", "BG4VOFS", "COLDATA red", "COLDATA green", "COLDATA blue"};

// Pure byte registers: their state is the last byte written.
static const uint16_t byteRegs[] = {0x212C, 0x212D, 0x2123, 0x2124, 0x2125, 0x2130, 0x2131,
                                    0x4200, 0x4207, 0x4208, 0x4209, 0x420A,
                                    0x2101, 0x2105, 0x2107, 0x2108, 0x2109, 0x210A, 0x210B, 0x210C,
                                    0x2100, 0x2102, 0x2103, 0x2115, 0x420C,
                                    0x2106, 0x211A, 0x2126, 0x2127, 0x2128, 0x2129, 0x212A, 0x212B,
                                    0x212E, 0x212F, 0x2133, 0x420D,
                                    0x2181, 0x2182, 0x2183};  // (harness-14: the WRAM port's address)
#define N_BYTE_REGS ((int)(sizeof byteRegs / sizeof byteRegs[0]))
static int byteRegIndex(uint32_t adr) {
  if(((adr >> 16) & 0x7F) >= 0x40) return -1;
  for(int i = 0; i < N_BYTE_REGS; i++) if(byteRegs[i] == (adr & 0xFFFF)) return i;
  return -1;
}

typedef struct {
  int idx;
  Regs entryRegs;
  uint16_t entrySp, minSp, retPc, retSp;
  uint16_t altRetPc, altRetSp;  // mayLeaveCaller: the caller's own return
  bool leftCaller;
  uint8_t retBank;
  uint32_t interruptsAtEntry, insns;
  bool hwAccess, mathWritten, leftExtent, setupPending, vramAdrPending, effectOverflow;
  bool vramLowSet;  // a $2118 byte waiting for its $2119 half
  uint8_t vramLow;
  bool cgLowSet, cgAdrPending;  // a $2122 byte waiting for its second one; $2121 set, unused
  uint16_t vramAdr;  // the address bytes last written to $2116/$2117, and $2121
  uint8_t cgAdr;
  uint8_t cgLow;
  // reads of input registers, in order (served to the C by difftest_input)
  InputRead* inputs;  // (sampleInputs[depth]; inputCap of them)
  int nInputs, inputCap;
  bool inputOverflow;
  // where the routine is in a DSP-4 command (see dsp4Step): phase 0 idle, 1 half of the
  // command word, 2 parameters, 3 results; the command and the bytes of the phase so far
  uint8_t dsp4Phase, dsp4Cmd, dsp4Count;
  uint16_t dsp4Flag;  // the result's first word so far (dsp4-03c)
  // the road, $01 (dsp4-01t): bytes this row needs, whether it is the first, whether a row drew;
  // a $0A's parameters (the tracker computes its edges)
  uint16_t dsp4RoadNeed, dsp4RoadCount;
  bool dsp4RoadFirst, dsp4RoadDrew;
  uint8_t dsp4Param[6];
  // dsp4-01t: the road's rounding when the sample began (roundKnown: the tracker knew it), and
  // whether the original ran a road while it did not (the sample is then set apart)
  bool roundKnown, roadUnknown;
  // dsp4-09o: the sprite list shadow at the sample's entry (its C is seeded from it)
  Shadow shEntry;
  bool listApart;  // dsp4-09p: set apart only for a list the shadow found tainted
  bool vsList;     // dsp4-09q: it saw a list site's byte the shadow does not follow (VS's)
  int16_t roundE2, roundE3;
  // a taped row's DSP-4 data-port bytes, in order, in tapes[depth] (the C consumes them:
  // difftest_dsp4_byte); kept out of the sample, which every entry clears
  int nTape;
  bool tapeOverflow;
  // harness-30: the words read at the row's live VMDATA sites, in order (vramLiveAt)
  uint16_t vramReads[8];
  int nVramReads;
  uint8_t vramReadLow;
  bool vramReadOverflow;
  // harness-31: the words read at the row's DMA register read sites (dmaReadAt)
  uint16_t regReads[8];
  int nRegReads;
  uint8_t regReadLow;
  bool regReadLowSet, regReadOverflow;
  uint32_t hwAccessAdr, leftExtentPc;
  bool foreignStack;  // a handler it recorded switched to another stack (two-task screens)
  const char* hwWhy;
  Effect* effects;  // hardware effects of the original, from its DMA kicks (sampleEffects[depth]; effectCap)
  int effectCap;
  int effectCount;
  // PPU fields written (bit per PF_*), and those whose last write combined a latch byte
  // written before the sample (the result depends on state the C does not get)
  uint32_t ppuWritten, ppuStale;
  uint16_t ppuStart[PF_COUNT], ppuEnd[PF_COUNT];
  uint32_t ppuPending;  // fields written by the last instruction: read back at the next one
  uint64_t regWritten;  // byte registers written (bit per byteRegs entry) and their last values
  uint8_t regVal[64];
  // DMA channels: registers written in the sample (bits 0-7 for $43x0-$43x7), those left
  // set up after the channel's last kick (0-4 and 7: the sizes are a kick's own), and the
  // values; the CGRAM address at entry (a stream kick records the one at the kick)
  uint8_t chanWritten[8], chanPrepared[8], chanVal[8][8];
  uint16_t cgPtrEntry;
  uint32_t vramEntry;  // the VRAM pointer and VMAIN at entry (vramPack)
  bool m7Latch, scrollLatch, scrollLatch2;  // latch bytes written inside the sample
  int replaySlot;  // the entry state kept in case an interrupt drops the sample, or -1
  bool lagged;  // harness-15: an interrupt it recorded stopped code outside a wait (lagPc)
  uint32_t lagPc;
} Sample;

// harness-15: the waits, as the original's polling loops: an interrupt whose last instruction
// before it lies in one of these ranges (from the poll's target read to its branch) was
// waited for. Elsewhere it stopped the routine's own work (a decompression, a clear, the
// body of a frame loop): a lag frame, which a port that waits in step with the frame does
// not have. Such a sample can differ in its frame count; see finishSample.
static const struct { uint32_t lo, hi; } waitSites[] = {
  {0x808374, 0x80837A},  // wait_frames: ADC $0024 .. BNE
  {0x82841F, 0x828425},  // wait_frames_82
  {0x8ABA91, 0x8ABA99},  // wait_frames_long
  {0x8A9881, 0x8A9889},  // wait_frames_8a9880
  {0x8A8BB7, 0x8A8BBF},  // wait_frames_8a8bb6
  {0x80B953, 0x80B95A},  // wait_flag_76: TSB $76 .. BEQ
  {0x84A4CD, 0x84A4D1},  // wait_03e0
  {0x8ABAE9, 0x8ABAEF},  // fade_out_wait: STA $0196 .. BNE
  {0x808FCB, 0x808FCD},  // shop_item_down: CMP $4E / BCS
  {0x808FF3, 0x808FF5},  // shop_item_up
  {0x809B04, 0x809B08},  // shop_item_slide_row: $8C = $8E
  {0x809B99, 0x809B9D},  // shop_item_slide_list_in
  {0x80B10C, 0x80B115},  // shop_panel_clear
  {0x8AC0E5, 0x8AC0EB},  // title_card_show: STA $0196 .. the $019A poll
  {0x80B95E, 0x80B960},  // queue_unpacked_upload: the $64 poll
  {0x808CE1, 0x808CE3},  // the $64 polls around a wait_frames ($80:8CE1, $80:8CEB)
  {0x808CEB, 0x808CED},
  {0x808EFB, 0x808EFF},  // shop_item_screen: the $8C/$8E poll, D+$4E up to 4, the typed poll, $0024 past D+$4E
  {0x808F32, 0x808F34},
  {0x808F46, 0x808F48},
  {0x808F5F, 0x808F62},
};
static bool atWaitSite(uint32_t pc) {
  pc = variant_us(pc);  // (jp-2: the sites are the USA's)
  for(size_t i = 0; i < sizeof waitSites / sizeof waitSites[0]; i++)
    if(pc >= waitSites[i].lo && pc <= waitSites[i].hi) return true;
  return false;
}
static bool visitedAtStart[MAX_DEPTH][MAX_EXTENT];
static bool sampVisited[MAX_DEPTH][MAX_EXTENT];  // (harness-37: the paths a sample ran)  // a waiting row's paths before the sample
static uint32_t prevInsnPc;  // the instruction before the current one (a handler's first: the stopped one)

static Sample samples[MAX_DEPTH];
static Effect sampleEffects[MAX_DEPTH][MAX_EFFECTS_LONG];
static InputRead sampleInputs[MAX_DEPTH][MAX_INPUTS_LONG];

// Replays. A live sample an interrupt lands in is dropped (the handler changes memory the C
// does not model). While a routine has no completed live sample yet, its entry states
// (WRAM, PPU, DMA, registers) are kept, at most REPLAYS_PER_ROUTINE (or the row's `replays`,
// harness-34); the ones whose sample
// an interrupt dropped are run again in the fuzz phase, from that exact state with the
// interrupts off, and compared like any sample. They are counted apart ("replayed"), not
// as live samples: the original did not run them that way in the movie.
#define MAX_REPLAYS 480  // (harness-36: above the rows' shares together, 7 rows of 32 and the rest of 2; map-fw-17:
                         // 480, mode 1's rows took the last slots that its window and sprite rows needed)
#define REPLAYS_PER_ROUTINE 2
#define REPLAY_SPREAD 24  // a row with its own `replays` keeps one entry in N (a multiple of SAMPLE_STRIDE)
typedef struct {
  bool used, kept;  // taken by a sample; kept: its sample was dropped by an interrupt
  int idx;
  Regs regs;
  bool decimal;
  uint8_t ram[TG3000_WRAM_SIZE];
  Ppu ppu;
  Dma dma;
  // harness-29: with the firmware DSP-4 (harness-27), its state at the entry, so that a
  // replay finds the chip where the sample did (mid-command); the clean-room chip is reset
  uint8_t dsp4[32768];  // (dsp4-09p: the bench's own chip too, with the bridge's routing)
  int dsp4Size;
  Shadow sh;  // dsp4-09o: the sprite list shadow at the entry (restored with the chip's state)
  // dsp4-09p: the rounding tracker at the entry, restored with the chip (dsp4-01t)
  Sample trackSmp;
  bool trackLost, trackKnown;
  int16_t trackE2, trackE3;
} Replay;
static Replay* replays;
static bool replaying;

static uint8_t sampleRam[MAX_DEPTH][TG3000_WRAM_SIZE];  // WRAM at each sample's entry
#define MAX_TAPE 16384
static struct { uint8_t val; bool read; } tapes[MAX_DEPTH][MAX_TAPE];  // DSP-4 tapes (dsp4Tape rows)
static int depth;
static bool fuzzing;
static uint8_t afterRam[TG3000_WRAM_SIZE];

// Interrupts inside the sample of a routine that waits for them (at most one such sample
// at a time): the WRAM bytes each handler changed (harness-16: the changes, not two whole
// copies of WRAM), replayed in order by platform_wait_vblank() on the C side.
#define MAX_IRQS 8192       // interrupts a row with a budget (maxInsns) records in one sample
#define MAX_IRQS_DEFAULT 64 // the others: past it a recording stops, and the routines its
                            // handlers call are sampled again (raising it for every row hid
                            // two rows only reached from handlers inside wait_flag_76)
static uint8_t irqPre[TG3000_WRAM_SIZE];  // WRAM as the handler being recorded began
typedef struct { uint32_t adr; uint8_t val; } IrqByte;
static IrqByte* irqBytes;                    // every recorded handler's changes, in order
static size_t irqBytesUsed, irqBytesCap;
static size_t irqFirst[MAX_IRQS + 1];        // handler i's changes: [irqFirst[i], irqFirst[i + 1])
static int irqOwner = -1;  // depth of the sample that records them
static int irqCount, irqReplayed, irqLimit;
static bool irqActive, irqOverflow;
static uint16_t irqReturnSp;
static int irqBaseDepth;  // samples from this depth on began inside the handler being recorded
// A recorded handler that loads SP (TCS/TXS) far from its own frame has switched to another
// task's stack (the two-task screens): its stack use is not the waiting sample's, so it
// does not widen that sample's stack window. A routine's own stack stays within
// STACK_REACH bytes below its entry; a row that loads SP outside that fails.
#define STACK_REACH 0x100
static bool irqForeign;
static uint8_t lastOp;  // the opcode of the instruction just executed
static int accessBase;    // the first sample a hardware access belongs to
static uint32_t irqSeen;
static jmp_buf cAbort;
static bool cWaitedTooLong;

static void applyIrq(int i) {
  for(size_t k = irqFirst[i]; k < irqFirst[i + 1]; k++) g_ram[irqBytes[k].adr] = irqBytes[k].val;
}

// The handler just recorded returned: keep the bytes it changed. A frame's interrupt (it moved
// the frame counter $0024: the NMI) that stopped the routine outside a wait makes the sample
// lagged (harness-15); a raster IRQ does not (harness-22: it is part of every frame of a
// split screen, and no frame is lost to it).
static uint32_t irqStoppedPc;
static void recordIrqEnd(void) {
  const bool frame = irqPre[0x24] != snes->ram[0x24] || irqPre[0x25] != snes->ram[0x25];
  if(frame && !atWaitSite(irqStoppedPc) && !samples[irqOwner].lagged) {
    samples[irqOwner].lagged = true;
    samples[irqOwner].lagPc = irqStoppedPc;
  }
  if(irqCount == 0) irqBytesUsed = 0;
  irqFirst[irqCount] = irqBytesUsed;
  for(uint32_t a = 0; a < TG3000_WRAM_SIZE; a++) {
    if(irqPre[a] == snes->ram[a]) continue;
    if(irqBytesUsed == irqBytesCap) {
      irqBytesCap = irqBytesCap ? irqBytesCap * 2 : 1u << 16;
      irqBytes = realloc(irqBytes, irqBytesCap * sizeof *irqBytes);
      if(irqBytes == NULL) { fprintf(stderr, "difftest: out of memory for interrupts\n"); exit(1); }
    }
    irqBytes[irqBytesUsed++] = (IrqByte){a, snes->ram[a]};
  }
  irqFirst[++irqCount] = irqBytesUsed;
}

static int benchStep = -1;  // two-race-22: the movie's step (difftest_set_step)

void difftest_replay_interrupt(void) {
  if(irqReplayed >= irqLimit) {  // the C wants a frame the original never waited for
    cWaitedTooLong = true;
    longjmp(cAbort, 1);
  }
  applyIrq(irqReplayed++);
}

// The C's platform calls, recorded while it runs.
static Effect cEffects[MAX_EFFECTS_LONG];
static int cEffectCap;  // the compared sample's
static int cEffectCount;
static bool cEffectOverflow;
static void* cSample;  // the sample the C is being compared with
static uint8_t cChanClaim[8], cChanVal[8][8];
static uint32_t cStreamSize[8];
static int32_t cCgPtr;  // the C's CGRAM address (-1: the one at entry)
// an address the C set and nothing used yet (-1: none), compared with the original's
// $2116/$2117 or $2121 left written but unused
static int32_t cVramAdrClaim, cCgAdrClaim;
static int32_t cVramPtr;  // the C's VRAM pointer after a raw VMDATA DMA (-1: not moved)
static uint64_t cRegWritten;  // (defined with the byte registers below)
static uint8_t cRegVal[64];

// The VRAM state a raw VMDATA DMA writes with: the word pointer, and VMAIN as the PPU keeps
// it (increment after the high byte, the step 1/32/128, the remap mode), flagged present.
static uint32_t vramPack(uint16_t ptr, bool onHigh, uint16_t inc, uint8_t remap) {
  const uint32_t code = inc == 1 ? 0 : inc == 32 ? 1 : 2;
  return 0x80000000u | ptr | (uint32_t)onHigh << 16 | code << 17 | (uint32_t)(remap & 3) << 19;
}
static uint32_t vramNow(void) {
  const Ppu* p = snes->ppu;
  return vramPack(p->vramPointer, p->vramIncrementOnHigh, p->vramIncrement, p->vramRemapMode);
}
static bool cInputUsed[MAX_INPUTS_LONG], cInputMissing;
static uint16_t cMissingReg;


// Input registers whose values the C receives through platform calls (difftest_input):
// the APU ports, $213F (the PPU status with the 50/60 Hz flag), the joypad registers
// ($4212 status, with $4213 that a 16-bit BIT of it reads too; $4218-$421F automatic
// reads; $4016/$4017 serial lines).
static bool isInputReg(uint32_t adr) {
  if(((adr >> 16) & 0x7F) >= 0x40) return false;
  uint16_t a = adr & 0xFFFF;
  return a == 0x213F || (a >= 0x2140 && a <= 0x217F) || a == 0x4212 || a == 0x4213 || (a >= 0x4218 && a <= 0x421F) ||
         a == 0x4016 || a == 0x4017;
}

// Writes that drive the joypad protocol (the latch strobe $4016, the I/O line $4201): the
// platform's input calls stand for them.
static bool isJoypadProtocolWrite(uint32_t adr) {
  if(((adr >> 16) & 0x7F) >= 0x40) return false;
  uint16_t a = adr & 0xFFFF;
  return a == 0x4016 || a == 0x4201;
}
static bool collectingC;

// The C's place on the sample's DSP-4 tape, and its first mismatch.
static int cTapePos;
static char cTapeWhy[160];
static int cVramReadPos;  // harness-30
static int cRegReadPos;   // harness-31

// Each register's reads are served in order: a cursor per register (harness-18: a long row
// has hundreds of thousands, so no scan from the start).
typedef struct { uint16_t reg; int pos; } InputCursor;
static InputCursor cInputPos[32];
static int cInputPosCount;
static uint8_t inputFor(void* p, uint16_t reg) {
  Sample* smp = p;
  int c = 0;
  while(c < cInputPosCount && cInputPos[c].reg != reg) c++;
  if(c == cInputPosCount && cInputPosCount < 32) cInputPos[cInputPosCount++] = (InputCursor){reg, 0};
  for(int i = c < 32 ? cInputPos[c].pos : 0; i < smp->nInputs; i++) {
    if(smp->inputs[i].reg != reg || cInputUsed[i]) continue;
    cInputUsed[i] = true;
    if(c < 32) cInputPos[c].pos = i + 1;
    return smp->inputs[i].val;
  }
  if(!cInputMissing) cMissingReg = reg;
  cInputMissing = true;
  return 0;
}

int difftest_input_peek(uint16_t reg, int n) {
  Sample* smp = cSample;
  if(smp == NULL) return -1;
  for(int i = 0; i < smp->nInputs; i++) if(smp->inputs[i].reg == reg && n-- == 0) return smp->inputs[i].val;
  return -1;
}

uint8_t difftest_input(uint16_t reg) {
  if(!collectingC || cSample == NULL) return 0;
  return inputFor(cSample, reg);
}

// The native sites (harness-5): code whose DSP-4 bytes are whole commands of src/dsp4.c, not
// any tape's. Every untaped row's extent (with its tail ranges) and the ranges a taped row
// declares (dsp4Native), from the whole registry (not the rows this run tests), by the PC of
// the accessing instruction. A bitmap over the LoROM halves of banks $00-$7F.
static uint8_t nativeSite[0x80][0x8000 / 8];
static uint32_t insnPc;  // the instruction running (set by difftest_on_insn)
static uint32_t insnPcUs;  // jp-2: its USA place (= insnPc on the USA ROM): the PC literals below are the USA's
static void markNative(uint32_t from, uint32_t to) {
  for(uint32_t a = from; a < to; a++) {
    const uint32_t bank = (a >> 16) & 0x7F, adr = a & 0xFFFF;
    if(adr >= 0x8000) nativeSite[bank][(adr - 0x8000) >> 3] |= (uint8_t)(1u << (adr & 7));
  }
}
// jp-2: the whole registry, translated to the loaded release's addresses when one is mapped
static const Routine* registry = routines;
static void buildNativeSites(void) {
  memset(nativeSite, 0, sizeof nativeSite);
  for(int i = 0; i < routineCount; i++) {
    const Routine* r = &registry[i];
    if(!r->dsp4Tape) {
      markNative(r->entry, r->end);
      for(int t = 0; t < 2; t++) if(r->alsoIn[t][1]) markNative(r->alsoIn[t][0], r->alsoIn[t][1]);
    }
    for(int t = 0; t < 2; t++) if(r->dsp4Native[t][1]) markNative(r->dsp4Native[t][0], r->dsp4Native[t][1]);
  }
}
// harness-9: the PCs of the registry's declared dead VMDATA reads (vramReadAt)
static bool vramReadSite(uint32_t pc) {
  for(int i = 0; i < routineCount; i++) {
    if(registry[i].vramReadAt && registry[i].vramReadAt == pc) return true;
    for(int k = 0; k < 4; k++)
      if((registry[i].vramDeadAt[k] && registry[i].vramDeadAt[k] == pc) || (registry[i].vramLiveAt[k] && registry[i].vramLiveAt[k] == pc))
        return true;
  }
  return false;
}
// harness-31: a DMA register read site of this row
static bool dmaReadSite(const Routine* r, uint32_t pc) {
  for(int k = 0; k < 4; k++) if(r->dmaReadAt[k] && r->dmaReadAt[k] == pc) return true;
  return false;
}
// harness-30: a live VMDATA read site of this row
static bool vramLiveSite(const Routine* r, uint32_t pc) {
  for(int k = 0; k < 4; k++) if(r->vramLiveAt[k] && r->vramLiveAt[k] == pc) return true;
  return false;
}
// dsp4-09p: the sites of the sprite list's native rows (oam_high_load; object_sprites_stream's
// $0003/$0005 prologue; minimap_car), whose bytes the shadow owns when it follows the list
// the last original byte is the list's as the shadow follows it, a $0003's pending first byte too
static bool listFollowed(void);
static bool listSite(uint32_t pc) {
  static bool built;
  static uint8_t site[0x80][0x8000 / 8];
  if(!built) {  // the extents of the rows marked spriteList (dsp4-09q)
    built = true;
    for(int i = 0; i < routineCount; i++) {
      if(!registry[i].spriteList) continue;
      for(uint32_t a = registry[i].entry; a < registry[i].end; a++)
        if((a & 0xFFFF) >= 0x8000) site[(a >> 16) & 0x7F][((a & 0xFFFF) - 0x8000) >> 3] |= (uint8_t)(1u << (a & 7));
      for(int t = 0; t < 2; t++)
        for(uint32_t a = registry[i].alsoIn[t][0]; a < registry[i].alsoIn[t][1]; a++)
          if((a & 0xFFFF) >= 0x8000) site[(a >> 16) & 0x7F][((a & 0xFFFF) - 0x8000) >> 3] |= (uint8_t)(1u << (a & 7));
    }
  }
  const uint32_t adr = pc & 0xFFFF;
  return adr >= 0x8000 && (site[(pc >> 16) & 0x7F][(adr - 0x8000) >> 3] >> (adr & 7) & 1);
}
static bool nativeAt(uint32_t pc) {
  const uint32_t bank = (pc >> 16) & 0x7F, adr = pc & 0xFFFF;
  return adr >= 0x8000 && (nativeSite[bank][(adr - 0x8000) >> 3] >> (adr & 7) & 1);
}
// For the bridge: in a fuzz case, a native site's bytes go to the real stand-in, not the script
static int fuzzRow = -1;  // dsp4-09q: the row the fuzz phase is running (its index in table)
bool difftest_dsp4_native_now(void) {
  // (dsp4-09q: a sprite list site is native in a fuzz case only for a native list row; a row on
  // the port, VS's, gets its script's answers there)
  if(fuzzing && listSite(insnPc)) return fuzzRow >= 0 && table[fuzzRow].spriteList;
  return fuzzing && nativeAt(insnPc);
}

uint8_t difftest_dsp4_byte(uint8_t value, bool write) {
  if(!collectingC || cSample == NULL) return 0;
  Sample* smp = cSample;
  const int k = (int)(smp - samples);
  const int pos = cTapePos++;
  if(cTapeWhy[0] != '\0') return 0;
  if(!table[smp->idx].dsp4Tape) {
    snprintf(cTapeWhy, sizeof cTapeWhy, "the C used the DSP-4 port in a row without a tape");
    return 0;
  }
  if(pos >= smp->nTape) {
    snprintf(cTapeWhy, sizeof cTapeWhy, "the C %s DSP-4 byte %d, past the tape's %d", write ? "wrote" : "read", pos, smp->nTape);
    return 0;
  }
  if(tapes[k][pos].read == write) {
    snprintf(cTapeWhy, sizeof cTapeWhy, "DSP-4 tape byte %d: the original %s, the C %s", pos,
      tapes[k][pos].read ? "read" : "wrote", write ? "wrote" : "read");
    return 0;
  }
  if(write && tapes[k][pos].val != value) {
    snprintf(cTapeWhy, sizeof cTapeWhy, "DSP-4 tape byte %d: the original wrote $%02X, the C $%02X", pos, tapes[k][pos].val, value);
    return 0;
  }
  shByte(&shC, tapes[k][pos].val, !write);  // dsp4-09o: the C's list follows its port traffic
  return tapes[k][pos].val;
}

bool difftest_sample_vs_list(void) { return collectingC && cSample != NULL && ((const Sample*)cSample)->vsList; }

// how many of the original's VRAM read words the C side has not taken yet (port-req-H3)
int difftest_vram_reads_left(void) {
  if(!collectingC || cSample == NULL) return 0;
  return ((const Sample*)cSample)->nVramReads - cVramReadPos;
}

uint16_t difftest_vram_read(void) {
  if(!collectingC || cSample == NULL) return 0;
  const Sample* smp = cSample;
  const int pos = cVramReadPos++;
  if(pos >= smp->nVramReads) {
    if(cTapeWhy[0] == '\0')
      snprintf(cTapeWhy, sizeof cTapeWhy, "the C read VRAM word %d, past the original's %d", pos, smp->nVramReads);
    return 0;
  }
  return smp->vramReads[pos];
}

uint16_t difftest_reg_read(void) {
  if(!collectingC || cSample == NULL) return 0;
  const Sample* smp = cSample;
  const int pos = cRegReadPos++;
  if(pos >= smp->nRegReads) {
    if(cTapeWhy[0] == '\0')
      snprintf(cTapeWhy, sizeof cTapeWhy, "the C read DMA register word %d, past the original's %d", pos, smp->nRegReads);
    return 0;
  }
  return smp->regReads[pos];
}

void difftest_dma_claim(int slot, int reg, uint8_t value) {
  if(!collectingC || slot < 0 || slot > 7 || reg < 0 || reg > 7) return;
  cChanClaim[slot] |= (uint8_t)(1u << reg);
  cChanVal[slot][reg] = value;
}
void difftest_stream_size(int slot, uint32_t size) { if(collectingC && slot >= 0 && slot < 8) cStreamSize[slot] = size; }
void difftest_cgram_address(uint8_t index) {
  if(!collectingC) return;
  cCgPtr = index;
  cCgAdrClaim = index;
}
void difftest_vram_address(uint16_t word) { if(collectingC) cVramAdrClaim = word; }

// A stream kick, packed: target = mask | CGRAM address << 8; src = the sizes of slots 0-3
// (a byte each), size = those of slots 4-7. Sizes above 255 are not modelled.
static Effect streamEffect(uint8_t mask, uint16_t cgPtr, const uint32_t* sizes) {
  uint32_t lo = 0, hi = 0;
  for(int c = 0; c < 8; c++) {
    if(!(mask & (1 << c))) continue;
    uint32_t s = sizes[c] > 255 ? 255 : sizes[c];
    if(c < 4) lo |= s << (8 * c); else hi |= s << (8 * (c - 4));
  }
  return (Effect){EFFECT_STREAM, (uint32_t)mask | (uint32_t)cgPtr << 8, lo, hi};
}

static uint8_t peekByte(uint32_t adr);

// Slots the C set up in this sample (mode, target, source claimed) are sent like the
// original's uploads, decoded the same way; the others are stream kicks. Either way a
// kicked slot's setup is used up (no longer left set up).
void difftest_stream_kick(uint8_t mask) {
  if(!collectingC) return;
  // the CGRAM address is used only by slots to $2121/$2122: those the C set up here by
  // their claimed target, the others by the target the routine left them with
  for(int c = 0; c < 8; c++) {
    if(!(mask & (1 << c))) continue;
    uint8_t target = (cChanClaim[c] & 0x02) ? cChanVal[c][1] : snes->dma->channel[c].bAdr;
    if(target == 0x21 || target == 0x22) cCgAdrClaim = -1;
  }
  uint16_t ptr = cCgPtr >= 0 ? (uint16_t)cCgPtr : ((Sample*)cSample)->cgPtrEntry;
  uint8_t stream = 0;
  for(int c = 0; c < 8; c++) {
    if(!(mask & (1 << c))) continue;
    const uint8_t claim = cChanClaim[c] & 0x1F;
    if(claim != 0x1F && claim && !(claim & 0x10)) {  // harness-32: a re-pointed stream
      const uint8_t w = claim & 0x0F;
      const uint8_t* v = cChanVal[c];
      Effect e = {EFFECT_STREAM_SOURCE, (uint32_t)c | (uint32_t)w << 8,
                  (uint32_t)((w & 1) ? v[0] : 0) | (uint32_t)((w & 2) ? v[1] : 0) << 8,
                  (uint32_t)((w & 4) ? v[2] : 0) | (uint32_t)((w & 8) ? v[3] : 0) << 8};
      if(cEffectCount >= cEffectCap) { cEffectOverflow = true; return; }
      cEffects[cEffectCount++] = e;
      cChanClaim[c] = 0;
    }
    if(claim != 0x1F) { stream |= (uint8_t)(1 << c); continue; }
    uint8_t dmap = cChanVal[c][0], target = cChanVal[c][1];
    uint32_t src = (uint32_t)cChanVal[c][4] << 16 | (uint32_t)cChanVal[c][3] << 8 | cChanVal[c][2];
    uint32_t size = cStreamSize[c] ? cStreamSize[c] : 0x10000;
    bool fromB = dmap & 0x80, fixed = dmap & 0x08, decrement = dmap & 0x10;
    Effect e = {EFFECT_RAW_DMA, ((uint32_t)target << 8) | (dmap & 7), src, size};
    if(!fromB && !fixed && !decrement && target == 0x22 && ((dmap & 7) == 0 || (dmap & 7) == 2))
      e = (Effect){EFFECT_CGRAM, ptr, src, size};
    if(e.kind == EFFECT_RAW_DMA && !fromB && (target == 0x18 || target == 0x19)) {
      // the VRAM state as the C left it: its address, else where its last such DMA ended,
      // else the entry's; VMAIN as the C wrote it, else the entry's
      const Sample* sm = (const Sample*)cSample;
      uint32_t st = sm->vramEntry;
      bool onHigh = (st >> 16) & 1;
      uint16_t inc = ((st >> 17) & 3) == 0 ? 1 : ((st >> 17) & 3) == 1 ? 32 : 128;
      uint8_t remap = (uint8_t)((st >> 19) & 3);
      for(int i = 0; i < N_BYTE_REGS; i++) {
        if(byteRegs[i] != 0x2115 || !(cRegWritten & (1ull << i))) continue;
        const uint8_t v = cRegVal[i];
        onHigh = (v & 0x80) != 0;
        inc = (v & 3) == 0 ? 1 : (v & 3) == 1 ? 32 : 128;
        remap = (uint8_t)((v >> 2) & 3);
      }
      const uint16_t at = cVramAdrClaim >= 0 ? (uint16_t)cVramAdrClaim : cVramPtr >= 0 ? (uint16_t)cVramPtr : (uint16_t)st;
      e.vram = vramPack(at, onHigh, inc, remap);
      // the pointer moves on with each write to the byte that increments it
      uint32_t steps = 0;
      // (harness-21: modes 2 and 6, one register written twice per unit, step as mode 0)
      if((dmap & 7) == 0 || (dmap & 7) == 2 || (dmap & 7) == 6) steps = ((target == 0x19) == onHigh) ? size : 0;
      else if((dmap & 7) == 1 && target == 0x18) steps = onHigh ? size / 2 : (size + 1) / 2;
      cVramPtr = (uint16_t)(at + steps * inc);
      cVramAdrClaim = -1;
    }
    if(!fromB && target == 0x22) ptr = (uint16_t)((ptr + size / 2) & 0xFF);
    else if(!fromB && target == 0x21) ptr = peekByte(fixed ? src : src + size - 1);
    if(cEffectCount >= cEffectCap) { cEffectOverflow = true; return; }
    cEffects[cEffectCount++] = e;
    cChanClaim[c] = 0;
  }
  cCgPtr = ptr;
  if(!stream) return;
  if(cEffectCount >= cEffectCap) { cEffectOverflow = true; return; }
  cEffects[cEffectCount++] = streamEffect(stream, ptr, cStreamSize);
}

void difftest_effect(int kind, uint32_t target, uint32_t src, uint32_t size) {
  if(!collectingC) return;
  if(kind == EFFECT_VRAM || kind == EFFECT_VRAM_FILL || kind == EFFECT_VRAM_WORD) cVramAdrClaim = -1;
  if(kind == EFFECT_CGRAM || kind == EFFECT_CGRAM_WORD) cCgAdrClaim = -1;
  if(cEffectCount >= cEffectCap) { cEffectOverflow = true; return; }
  cEffects[cEffectCount++] = (Effect){kind, target, src, size};
}

static void vramWordWrite(uint32_t adr, uint8_t val);
static void cgramWordWrite(uint32_t adr, uint8_t val);
static void mode7ProductRead(uint32_t adr);

static uint32_t cPpuWritten;
static uint16_t cPpu[PF_COUNT];
static uint64_t cRegWritten;
static uint8_t cRegVal[64];

void difftest_reg(uint16_t adr, uint8_t value) {
  if(!collectingC) return;
  int i = byteRegIndex(adr);
  if(i < 0) return;
  cRegWritten |= 1ull << i;
  cRegVal[i] = value;
}

void difftest_ppu_field(int field, uint16_t value) {
  if(!collectingC) return;
  cPpuWritten |= 1u << field;
  cPpu[field] = value;
}

static uint16_t ppuFieldValue(int field) {
  const Ppu* ppu = snes->ppu;
  if(field <= PF_M7V) return (uint16_t)ppu->m7matrix[field];
  if(field == PF_FIXR) return ppu->fixedColorR;
  if(field == PF_FIXG) return ppu->fixedColorG;
  if(field == PF_FIXB) return ppu->fixedColorB;
  const BgLayer* bg = &ppu->bgLayer[(field - PF_BG1H) / 2];  // BG1-BG3
  return (field - PF_BG1H) % 2 == 0 ? bg->hScroll : bg->vScroll;
}

// A write to a PPU register the C models as fields: $210D/$210E (BG1 scroll, also the
// Mode 7 offset), $210F-$2112 (BG2, BG3 scroll) and $211B-$2120 (Mode 7 matrix and centre). Each is written twice, low
// byte then high, through latches shared between registers (LakeSnes's ppu_write).
static bool ppuFieldWrite(uint32_t adr, uint8_t val) {
  if(((adr >> 16) & 0x7F) >= 0x40) return false;
  uint16_t a = adr & 0xFFFF;
  if(a == 0x2132) {  // the fixed colour: each channel whose select bit is set takes the value
    for(int k = accessBase; k < depth; k++) {
      Sample* smp = &samples[k];
      uint32_t f = 0;
      if(val & 0x20) f |= 1u << PF_FIXR;
      if(val & 0x40) f |= 1u << PF_FIXG;
      if(val & 0x80) f |= 1u << PF_FIXB;
      smp->ppuWritten |= f;
      smp->ppuStale &= ~f;
      smp->ppuPending |= f;
    }
    return true;
  }
  bool scroll = a >= 0x210D && a <= 0x2114, m7 = a == 0x210D || a == 0x210E || (a >= 0x211B && a <= 0x2120);
  if(!scroll && !m7) return false;
  bool hofs = scroll && (a & 1);  // $210D/$210F: horizontal; $210E/$2110: vertical
  for(int k = accessBase; k < depth; k++) {
    Sample* smp = &samples[k];
    uint32_t fresh = 0, stale = 0;
    if(m7) {
      int f = a == 0x210D ? PF_M7H : a == 0x210E ? PF_M7V : a - 0x211B;
      *(smp->m7Latch ? &fresh : &stale) |= 1u << f;
      smp->m7Latch = true;
    }
    if(scroll) {  // BGnHOFS takes both scroll latches, BGnVOFS the first one
      int f = PF_BG1H + (a - 0x210D);
      bool ok = smp->scrollLatch && (!hofs || smp->scrollLatch2);
      *(ok ? &fresh : &stale) |= 1u << f;
      smp->scrollLatch = true;
      if(hofs) smp->scrollLatch2 = true;
    }
    smp->ppuWritten |= fresh | stale;
    smp->ppuStale = (smp->ppuStale & ~fresh) | stale;
    smp->ppuPending |= fresh | stale;  // the field's value once this write lands
    if(!fuzzing && cpu_interruptCount == smp->interruptsAtEntry) {  // not a handler's write
      Stats* s = &stats[smp->idx];
      int line = snes->vPos;
      int dot = snes->hPos;
      if(!s->ppuLines || dot < s->ppuDotMin) s->ppuDotMin = dot;
      if(!s->ppuLines || dot > s->ppuDotMax) s->ppuDotMax = dot;
      if(!s->ppuLines || line < s->ppuLineMin) s->ppuLineMin = line;
      if(!s->ppuLines || line > s->ppuLineMax) s->ppuLineMax = line;
      s->ppuLines = true;
      const Ppu* ppu = snes->ppu;
      s->ppuWrites++;
      if(line < 225 && !ppu->forcedBlank && ppu->brightness != 0) s->ppuDrawn++;
      s->ppuModes |= (uint8_t)(1u << (ppu->mode & 7));
      for(int c = 0; c < 8; c++) {
        const DmaChannel* ch = &snes->dma->channel[c];
        if(ch->hdmaActive && !ch->terminated) s->ppuHdma[ch->bAdr >> 3] |= (uint8_t)(1u << (ch->bAdr & 7));
      }
    }
  }
  return true;
}

static const char* effectName(int kind) {
  return kind == EFFECT_VRAM ? "VRAM upload" : kind == EFFECT_CGRAM ? "CGRAM upload" :
         kind == EFFECT_VRAM_FILL ? "VRAM fill" : kind == EFFECT_VRAM_WORD ? "VRAM word" :
         kind == EFFECT_APU ? "APU port write" : kind == EFFECT_CGRAM_WORD ? "CGRAM colour" :
         kind == EFFECT_OAM ? "OAM upload" : kind == EFFECT_STREAM ? "stream kick (mask | CGRAM address << 8, sizes)" :
         kind == EFFECT_STREAM_SOURCE ? "stream re-pointed (channel | registers << 8, mode | target << 8, source)" :
         "other DMA";
}

// A write of `val` to MDMAEN ($420B): one effect per channel started, read from the
// channel's registers and the PPU's address state as they are at the kick, for every
// sample in progress (an inner routine's upload is also its caller's).
static uint8_t peekByte(uint32_t adr);

// The CGRAM address the kick model expects after a kick (-1: none), checked against the
// PPU at the first instruction after the transfers ran: the model that decodes the
// original's effects must agree with the hardware.
static int32_t cgPtrAfterKick = -1;

static void checkCgPtrAfterKick(void) {
  if(cgPtrAfterKick < 0 || snes->dma->dmaState != 0) return;  // once the kick's transfers have run
  if((uint16_t)cgPtrAfterKick != snes->ppu->cgramPointer) {
    static char msg[96];
    snprintf(msg, sizeof msg, "the CGRAM address after a kick: model %02X, PPU %02X", (unsigned)cgPtrAfterKick,
      snes->ppu->cgramPointer);
    for(int k = 0; k < depth; k++) {
      if(samples[k].hwAccess) continue;
      samples[k].hwAccess = true;
      samples[k].hwWhy = msg;
      samples[k].hwAccessAdr = 0x420B;
    }
  }
  cgPtrAfterKick = -1;
}

static void recordKick(uint8_t val) {
  Effect plainEffect[8];
  uint32_t sizes[8] = {0};
  // the channels of one kick run in order: the CGRAM address moves on with each colour
  // written, and a byte sent to $2121 sets it
  uint16_t cgPtr = snes->ppu->cgramPointer;
  for(int c = 0; c < 8; c++) {
    if(!(val & (1 << c))) continue;
    DmaChannel* ch = &snes->dma->channel[c];
    Ppu* ppu = snes->ppu;
    uint32_t src = ((uint32_t)ch->aBank << 16) | ch->aAdr;
    uint32_t size = ch->size ? ch->size : 0x10000;
    sizes[c] = size;
    bool plain = !ch->fromB && !ch->fixed && !ch->decrement;
    Effect e = {EFFECT_RAW_DMA, ((uint32_t)ch->bAdr << 8) | ch->mode, src, size};
    if(plain && ch->bAdr == 0x18 && ch->mode == 1 && ppu->vramIncrementOnHigh && ppu->vramIncrement == 1 &&
       ppu->vramRemapMode == 0) {
      e = (Effect){EFFECT_VRAM, ppu->vramPointer, src, size};
    } else if(plain && ch->bAdr == 0x22 && (ch->mode == 0 || ch->mode == 2) && !ppu->cgramSecondWrite) {
      e = (Effect){EFFECT_CGRAM, cgPtr, src, size};
    } else if(plain && ch->bAdr == 0x04 && (ch->mode == 0 || ch->mode == 2) && !ppu->oamSecondWrite) {
      // the sprite table, from the OAM word address (bit 8: the high table) set at the kick
      e = (Effect){EFFECT_OAM, (uint32_t)(ppu->oamInHigh ? 0x100 : 0) | ppu->oamAdr, src, size};
    } else if(!ch->fromB && ch->fixed && ch->bAdr == 0x18 && ch->mode == 1 && ppu->vramIncrementOnHigh &&
              ppu->vramIncrement == 1 && ppu->vramRemapMode == 0) {
      // a fixed source writes the same byte to both halves of every word
      e = (Effect){EFFECT_VRAM_FILL, ppu->vramPointer, peekByte(src), size};
    }
    if(e.kind == EFFECT_RAW_DMA && !ch->fromB && (ch->bAdr == 0x18 || ch->bAdr == 0x19)) e.vram = vramNow();
    plainEffect[c] = e;
    if(!ch->fromB && ch->bAdr == 0x22) cgPtr = (uint16_t)((cgPtr + size / 2) & 0xFF);
    else if(!ch->fromB && ch->bAdr == 0x21) cgPtr = peekByte(ch->fixed ? src : src + size - 1);
  }
  cgPtrAfterKick = cgPtr;
  for(int k = accessBase; k < depth; k++) {
    Sample* smp = &samples[k];
    // per channel: set up in this sample (mode, target, source: an upload), or wholly
    // before it (a stream kick: the platform keeps the source going)
    uint8_t stream = 0, plainMask = 0, repointed = 0, repointBits[8] = {0};
    for(int c = 0; c < 8; c++) {
      if(!(val & (1 << c))) continue;
      // (harness-32: a new mode and target since the channel's last kick, but not its bank: a
      // stream re-pointed, even when an upload set the channel up earlier in the sample; a new
      // source alone after such an upload is another upload)
      const uint8_t prep = smp->chanPrepared[c] & 0x1F;
      uint8_t w = (prep && !(prep & 0x10) && (prep & 0x03)) ? prep : smp->chanWritten[c] & 0x1F;
      if(w == 0x1F) plainMask |= (uint8_t)(1 << c);
      else if(w == 0) stream |= (uint8_t)(1 << c);
      else if(!(w & 0x10)) {  // harness-32: mode, target or source re-pointed here, the bank before
        stream |= (uint8_t)(1 << c);
        repointed |= (uint8_t)(1 << c);
        repointBits[c] = w;
      } else if(!smp->hwAccess) {
        static char partly[120];
        snprintf(partly, sizeof partly, "a DMA kick on channel %d set up partly before the routine (registers %02X; not modelled)", c, w);
        smp->hwAccess = true;
        smp->hwWhy = partly;
        smp->hwAccessAdr = 0x420B;
      }
      smp->chanPrepared[c] = 0;
    }
    // (harness-32: streams and uploads in one kick are modelled when no upload goes to CGRAM:
    // then the CGRAM address the streams start from is the kick's on both sides)
    bool plainCg = false;
    for(int c = 0; c < 8; c++)
      if((plainMask & (1 << c)) && (snes->dma->channel[c].bAdr == 0x21 || snes->dma->channel[c].bAdr == 0x22)) plainCg = true;
    if(stream && plainMask && plainCg && !smp->hwAccess) {
      smp->hwAccess = true;
      smp->hwWhy = "one kick of streams and uploads together (not modelled)";
      smp->hwAccessAdr = 0x420B;
    }
    for(int c = 0; c < 8; c++) {
      if(!(plainMask & (1 << c))) continue;
      if(smp->effectCount < smp->effectCap) smp->effects[smp->effectCount++] = plainEffect[c];
      else smp->effectOverflow = true;
    }
    for(int c = 0; c < 8; c++) {  // harness-32: each re-pointed stream's new registers, then the kick
      if(!(repointed & (1 << c))) continue;
      const uint8_t w = repointBits[c] & 0x0F;
      const uint8_t* v = smp->chanVal[c];
      Effect e = {EFFECT_STREAM_SOURCE, (uint32_t)c | (uint32_t)w << 8,
                  (uint32_t)((w & 1) ? v[0] : 0) | (uint32_t)((w & 2) ? v[1] : 0) << 8,
                  (uint32_t)((w & 4) ? v[2] : 0) | (uint32_t)((w & 8) ? v[3] : 0) << 8};
      if(smp->effectCount < smp->effectCap) smp->effects[smp->effectCount++] = e;
      else smp->effectOverflow = true;
      smp->chanWritten[c] = 0;
    }
    if(stream) {
      for(int c = 0; c < 8; c++) {
        if((stream & (1 << c)) && sizes[c] > 255 && !smp->hwAccess) {
          smp->hwAccess = true;
          smp->hwWhy = "a stream kick of more than 255 bytes (not modelled)";
          smp->hwAccessAdr = 0x420B;
        }
      }
      if(smp->effectCount < smp->effectCap) smp->effects[smp->effectCount++] = streamEffect(stream, snes->ppu->cgramPointer, sizes);
      else smp->effectOverflow = true;
    }
  }
}

// Registers a DMA upload is set up through; on their own they have no visible effect, the
// kick turns them into one.
static bool isUploadSetup(uint32_t adr) {
  if(((adr >> 16) & 0x7F) >= 0x40) return false;
  uint16_t a = adr & 0xFFFF;
  return a == 0x2116 || a == 0x2117 || a == 0x2121;
}

// Flag liveness: after a live sample of a routine returns, its watch follows the caller
// until each flag is read (live) or overwritten (dead). One watch per routine.
typedef struct {
  bool active;
  uint8_t unresolved;
  int count;
  uint32_t interrupts;
  int32_t pausedUntilSp;
  // PHP ... PLP pairs entered since the return: inside one, a flag written is shadowed
  // (the PLP brings the watched value back), not dead; the matching PLP (by SP) restores
  // the shadow mask the PHP saw
  uint8_t shadow;
  int phpDepth;
  struct { uint16_t sp; uint8_t shadow; } php[4];
  bool straight;  // harness-17: a cut's watch still in the straight-line code after it
} Watch;
static Watch* watches;
static void watchStart(int idx);  // (below, with the active-watch list)

static uint32_t norm(uint32_t adr) {  // ROM banks $00-$3F/$40-$7D -> $80+ mirror
  uint8_t bank = adr >> 16;
  if(bank < 0x7E) bank |= 0x80;
  return ((uint32_t)bank << 16) | (adr & 0xFFFF);
}

static Regs readRegs(const Cpu* cpu) {
  Regs r = {cpu->a, cpu->x, cpu->y, cpu->dp, cpu->db, cpu->n, cpu->v, cpu->z, cpu->c,
            cpu->e || cpu->mf, cpu->e || cpu->xf, cpu->e, cpu->sp};
  return r;
}

static bool isWram(uint32_t adr) {
  uint8_t bank = adr >> 16;
  if(bank == 0x7E || bank == 0x7F) return true;
  return (bank & 0x7F) < 0x40 && (adr & 0xFFFF) < 0x2000;
}

static bool isRom(uint32_t adr) {
  uint8_t bank = (adr >> 16) & 0x7F;
  return bank < 0x7E && ((adr & 0xFFFF) >= 0x8000 || bank >= 0x40);
}

// CPU multiply/divide unit ($4202-$4206 operands, $4214-$4217 results): the C computes
// natively, so these accesses are part of the routine's own work, provided the result it
// reads was started inside the routine.
static bool isMathReg(uint32_t adr, bool write) {
  if(((adr >> 16) & 0x7F) >= 0x40) return false;
  uint16_t a = adr & 0xFFFF;
  return write ? (a >= 0x4202 && a <= 0x4206) : (a >= 0x4214 && a <= 0x4217);
}

// The DSP-4 at $30-$3F:8000 (data below $C000, status above). The C calls the chip's
// commands as native functions (src/dsp4.c), so a routine's DSP-4 traffic is its own work
// when it is made of whole commands the C has (the table below: the command word, its
// parameter bytes, its result bytes; each checked on the real firmware with refbench).
// The multiply's results may also be skipped by a write (the chip's behaviour, measured);
// other commands' results must be read. Status reads are free. Anything else, or a command
// left unfinished, is a hardware access the C cannot reproduce. Returns whether the access
// fits.
// flagEnds: a first result word of 0 is the whole result (dsp4-03c: a hidden sprite).
static const struct { uint8_t cmd, in, out; bool writeSkips, flagEnds; } dsp4Commands[] = {
  {0x00, 4, 4, true, false},   // dsp4_multiply
  {0x0A, 6, 8, false, false},  // dsp4_edges
  {0x11, 8, 2, false, false},  // dsp4_row
  {0x03, 10, 6, false, true},  // dsp4_sprite: its word, then a sprite entry
  {0x0B, 6, 6, false, true},   // dsp4_sprite
  {0x01, 30, 0, false, false},  // the road (dsp4-01t): its header here; its rows in dsp4Step
  {0x07, 22, 0, false, false},  // the second road (dsp4-07b): likewise
  {0x08, 90, 0, false, false},  // the windows (dsp4-08g): its header here; the rest in dsp4Step
  {0x0D, 30, 0, false, false},  // the VS road (dsp4-0d-1): $01's header; its first row 12 bytes
  {0x0F, 32, 0, false, false},  // port-req-U: the colour road, a word (the colour) then $01's header
  {0x10, 24, 0, false, false},  // port-req-U: the second colour road, a word then $07's header
};
// port-req-U (dsp4-0f-1): the colour roads $0F and $10, the roads $01 and $07 with 4 exchanges (2
// words written, 1 read) between a row's answer and its lines when its count is not 0
static bool dsp4IsRoad(uint8_t c) { return c == 0x01 || c == 0x07 || c == 0x0D || c == 0x0F || c == 0x10; }
static bool dsp4IsRoad2(uint8_t c) { return c == 0x07 || c == 0x10; }
static bool isDsp4(uint32_t adr) {
  uint8_t bank = (adr >> 16) & 0x7F;
  return bank >= 0x30 && bank < 0x40 && (adr & 0xFFFF) >= 0x8000;
}

// harness-20: no device answers here ($2000-$20FF, $2200-$3FFF, $4400-$7FFF of the system
// banks, outside the DSP-4's): a write is lost, as on the console; the C drops it too
// (bus_wr16). Reads (open bus) stay hardware accesses.
static bool isUnmapped(uint32_t adr) {
  const uint8_t bank = (adr >> 16) & 0x7F;
  const uint16_t lo = adr & 0xFFFF;
  if(bank >= 0x40) return false;
  return (lo >= 0x2000 && lo < 0x2100) || (lo >= 0x2200 && lo < 0x4000) || (lo >= 0x4400 && lo < 0x8000);
}

static int dsp4CommandIndex(uint8_t cmd) {
  for(int i = 0; i < (int)(sizeof dsp4Commands / sizeof dsp4Commands[0]); i++) if(dsp4Commands[i].cmd == cmd) return i;
  return -1;
}

static bool dsp4Step(Sample* smp, uint32_t adr, uint8_t val, bool write) {
  if((adr & 0xFFFF) >= 0xC000) return !write;          // status: reads only
  switch(smp->dsp4Phase) {
  case 0:  // the command word's low byte
    if(!write || dsp4CommandIndex(val) < 0) return false;
    smp->dsp4Cmd = val;
    smp->dsp4Phase = 1;
    break;
  case 1:  // its high byte: 0
    if(!write || val != 0) return false;
    smp->dsp4Phase = 2;
    smp->dsp4Count = 0;
    break;
  case 2: {  // the parameters
    if(!write) return false;
    const int i = dsp4CommandIndex(smp->dsp4Cmd);
    if(smp->dsp4Count < 6) smp->dsp4Param[smp->dsp4Count] = val;
    if(++smp->dsp4Count == dsp4Commands[i].in) {
      smp->dsp4Phase = dsp4IsRoad(smp->dsp4Cmd) ? 4 : smp->dsp4Cmd == 0x08 ? 6 : 3;
      smp->dsp4Count = 0;
      smp->dsp4Flag = 0;
      smp->dsp4RoadFirst = true;
      smp->dsp4RoadDrew = false;
      smp->dsp4RoadCount = 0;
    }
    break;
  }
  // the road's rows (dsp4-01t): a row's words (14 bytes for the first, 8 after), its answer (10
  // bytes, then 6 a line, the line count in bytes 8-9), then the next row's height or $8000. The
  // second road, $07 (dsp4-07b): rows of 12 bytes, answers of 6 (the count in bytes 4-5)
  case 4:
    if(!write) return false;
    if(smp->dsp4RoadCount == 0) smp->dsp4Flag = val;
    if(smp->dsp4RoadCount == 1 && (uint16_t)(smp->dsp4Flag | val << 8) == 0x8000) {  // the end
      smp->dsp4Phase = 0;
      smp->dsp4Count = 0;
      break;
    }
    if(smp->dsp4RoadCount == 1 && (uint16_t)(smp->dsp4Flag | val << 8) == 0x8001) {
      if(smp->dsp4Cmd != 0x01 && smp->dsp4Cmd != 0x0F) return false;  // (two-race-15: $0F's too)
      smp->dsp4Phase = 12;  // two-race-12: an edge, its 3 words written, no answer (src/dsp4.c's)
      smp->dsp4Count = 0;
      smp->dsp4RoadCount = 0;
      break;
    }
    if(++smp->dsp4RoadCount == (dsp4IsRoad2(smp->dsp4Cmd) ? 12 : smp->dsp4RoadFirst ? (smp->dsp4Cmd == 0x0D ? 12 : 14) : 8)) {
      smp->dsp4Phase = 5;
      smp->dsp4RoadCount = 0;
      smp->dsp4RoadNeed = dsp4IsRoad2(smp->dsp4Cmd) ? 6 : 10;
      smp->dsp4RoadFirst = false;
    }
    break;
  case 5:
    if(write) return false;
    {
      const int at = dsp4IsRoad2(smp->dsp4Cmd) ? 4 : 8;  // the count's bytes
      // dsp4-07b: a line's $0796 word (its bytes 4-5) outside -128..896, which the firmware never
      // gives (it clamps, dsp4-01n), is the bench's own chip's: the sample is set apart
      if(smp->dsp4RoadCount >= at + 2) {
        const int b = (smp->dsp4RoadCount - at - 2) % 6;
        if(b == 4) smp->dsp4Param[0] = val;
        if(b == 5) {
          const int16_t w = (int16_t)(smp->dsp4Param[0] | val << 8);
          if(w < -128 || w > 896) smp->roadUnknown = true;
        }
      }
      if(smp->dsp4RoadCount == at) smp->dsp4Flag = val;
      if(smp->dsp4RoadCount == at + 1) {
        const uint16_t n = (uint16_t)(smp->dsp4Flag | val << 8);
        smp->dsp4RoadNeed = (uint16_t)(at + 2 + 6 * n);
        if(n) smp->dsp4RoadDrew = true;
      }
    }
    if(++smp->dsp4RoadCount == smp->dsp4RoadNeed) {
      smp->dsp4Phase = 4;
      smp->dsp4RoadCount = 0;
    } else if((smp->dsp4Cmd == 0x0F || smp->dsp4Cmd == 0x10) && smp->dsp4RoadCount == (dsp4IsRoad2(smp->dsp4Cmd) ? 6 : 10)) {
      smp->dsp4Phase = 10;  // port-req-U: the 4 exchanges before the lines
      smp->dsp4Count = 0;
    }
    break;
  case 12:  // two-race-12: a road edge's 3 words
    if(!write) return false;
    if(++smp->dsp4Count == 6) {
      smp->dsp4Phase = 4;
      smp->dsp4Count = 0;
      smp->dsp4RoadCount = 0;
    }
    break;
  case 10:  // port-req-U: an exchange's two words written, then its answer read, 4 times
    if(write != (smp->dsp4Count % 6 < 4)) return false;
    if(++smp->dsp4Count == 24) {
      smp->dsp4Phase = 5;
      smp->dsp4Count = 0;
    }
    break;
  // the windows, $08 (dsp4-08g): the header's answer (a word); rows of 18 bytes, each answered
  // by two runs (a count, then 4 bytes a pair); a row word of $8000 ends it, then a last word
  case 6:
  case 8:
    if(write) return false;
    if(++smp->dsp4Count == 2) {
      smp->dsp4Phase = smp->dsp4Phase == 6 ? 7 : 0;
      smp->dsp4Count = 0;
      smp->dsp4RoadCount = 0;
    }
    break;
  case 7:
    if(!write) return false;
    if(smp->dsp4RoadCount == 0) smp->dsp4Flag = val;
    if(smp->dsp4RoadCount == 1 && (uint16_t)(smp->dsp4Flag | val << 8) == 0x8000) {
      smp->dsp4Phase = 8;
      smp->dsp4Count = 0;
      break;
    }
    if(++smp->dsp4RoadCount == 18) {
      smp->dsp4Phase = 9;
      smp->dsp4RoadCount = 0;
      smp->dsp4RoadNeed = 2;
      smp->dsp4RoadDrew = false;  // (here: the second run)
    }
    break;
  case 9:
    if(write) return false;
    if(smp->dsp4RoadCount == 0) smp->dsp4Flag = val;
    if(smp->dsp4RoadCount == 1) smp->dsp4RoadNeed = (uint16_t)(2 + 4 * (uint16_t)(smp->dsp4Flag | val << 8));
    if(++smp->dsp4RoadCount == smp->dsp4RoadNeed) {
      smp->dsp4RoadCount = 0;
      smp->dsp4RoadNeed = 2;
      if(smp->dsp4RoadDrew) smp->dsp4Phase = 7;
      smp->dsp4RoadDrew = true;
    }
    break;
  default: {  // the results: a read takes one (a write skips one, for the multiply)
    const int i = dsp4CommandIndex(smp->dsp4Cmd);
    if(write && !dsp4Commands[i].writeSkips) return false;
    if(smp->dsp4Count < 2) smp->dsp4Flag |= (uint16_t)(val << (8 * smp->dsp4Count));
    if(++smp->dsp4Count == dsp4Commands[i].out || (dsp4Commands[i].flagEnds && smp->dsp4Count == 2 && smp->dsp4Flag == 0)) {
      smp->dsp4Phase = 0;
      smp->dsp4Count = 0;
    }
    break;
  }
  }
  return true;
}

// dsp4-01t: the road's rounding, tracked over the original's whole DSP-4 traffic (not per
// sample). Known only after a $0A (its edges 2 and 3) or a road that drew ($8000): multiplies
// and $0B leave it; any other command (the sprite and road streams $07/$08/$09/$06, and $11 and
// $03, unmeasured) makes it unknown, and the parser, lost in a command it does not have, waits
// for the next $0A at one of the listing's $0A sites.
static Sample trackSmp;
static bool trackerRestored;  // dsp4-0d-1: the replay running restored the chip with its tracker
static bool trackLost = false, trackKnown = false;  // power-on: idle; the rounding 0 (dsp4-01u), trusted with the firmware only
static int16_t trackE2 = 0, trackE3 = 0;  // (dsp4-01u: the power-on rounding)
static const uint32_t dsp4EdgeSites[] = {0x81E663, 0x81F90E, 0x82902F, 0x82E0E8, 0x82EA5F, 0x83E8B2,
                                         0x83E8F7, 0x85C09D, 0x85C43B, 0x85C7C7, 0x85CB1D, 0x85CD8E};
static void trackDsp4(uint32_t adr, uint8_t val, bool write) {
  if((adr & 0xFFFF) >= 0xC000) return;  // status
  if(trackLost) {
    bool site = false;
    for(unsigned i = 0; i < sizeof dsp4EdgeSites / sizeof dsp4EdgeSites[0]; i++) site |= insnPcUs == dsp4EdgeSites[i];
    if(!write || val != 0x0A || !site) return;
    trackLost = false;
    trackSmp.dsp4Phase = 0;
  }
  const uint8_t phase = trackSmp.dsp4Phase, cmd = trackSmp.dsp4Cmd;
  if(phase == 0 && write) {
    if(val != 0x00 && val != 0x0A && val != 0x0B && !dsp4IsRoad(val)) trackKnown = false;
  }
  if(!dsp4Step(&trackSmp, adr, val, write)) {
    if(getenv("DIFFTEST_SHADOW_DEBUG") && replaying && !trackLost)
      fprintf(stderr, "tracker lost at pc %06X %s %02X (phase %d cmd %02X count %d)\n", insnPc, write ? "w" : "r", val, trackSmp.dsp4Phase, trackSmp.dsp4Cmd, trackSmp.dsp4Count);
    trackLost = true;
    trackKnown = false;
    return;
  }
  if(trackSmp.dsp4Phase == 0 && phase != 0) {  // a command just ended
    if(cmd == 0x0A) {
      int16_t e[4];
      const uint8_t* q = trackSmp.dsp4Param;
      dsp4_edges((uint16_t)(q[0] | q[1] << 8), (uint16_t)(q[2] | q[3] << 8), (uint16_t)(q[4] | q[5] << 8), e);
      trackE2 = e[2];
      trackE3 = e[3];
      trackKnown = true;
    } else if(dsp4IsRoad(cmd) && trackSmp.dsp4RoadDrew) {
      trackE2 = trackE3 = (int16_t)0x8000;
      trackKnown = true;
    }
  }
}

// dsp4-09n: a shadow of the chip's sprite list ($0003, $0005, $000B, $0009, $0006: src/dsp4.c's
// dsp4_list_* / dsp4_objects_* / dsp4_high_table), fed DSP-4 words in order, as
// tools/dsp4_09_check.py reads a tape (multiplies and $000A read past). Two instances:
// - the original's (shOrig): fed the original's words; it keeps its own Dsp4Sprites, swapped in
//   and out of src/dsp4.c's around each call, and compares each word the game reads with its
//   own answer: a list is tainted from the first word that differs until the next $0003, and
//   lost when another command comes inside it (or a fuzz case or replay ran);
// - the C's (shC, dsp4-09o): a copy of shOrig at a sample's entry, fed the words the C sends
//   and takes from the tape (difftest_dsp4_byte), working on src/dsp4.c's own state, so the
//   native list stays in step with what a partly native C sends through the port.
static Shadow shOrig = {.own = true, .lost = true};
static bool shOrigConsumed;  // the last original byte was the list's (dsp4-09o)
static bool shOrigOpened;    // ... and it opened the list ($0003's second byte)

static void shSwap(Shadow* sh, bool in) {
  static Dsp4Sprites saved;
  if(!sh->own) return;
  if(in) {
    dsp4_sprites_get(&saved);
    dsp4_sprites_set(&sh->list);
  } else {
    dsp4_sprites_get(&sh->list);
    dsp4_sprites_set(&saved);
  }
}
// a shadow as it was at an entry, its counters kept (they count the whole run)
static void shRestore(const Shadow* from) {
  const unsigned long n[4] = {shOrig.nLists, shOrig.nClean, shOrig.nTainted, shOrig.nLost};
  shOrig = *from;
  shOrig.nLists = n[0];
  shOrig.nClean = n[1];
  shOrig.nTainted = n[2];
  shOrig.nLost = n[3];
}
static void shLose(Shadow* sh) {
  if(sh->live) sh->nLost++;
  sh->live = false;
  sh->lost = true;
  sh->tainted = true;  // (until the next $0003: where the list's bytes end is not known)
  sh->state = SH_IDLE;
}
// the answer due: the shadow's own words to compare; its length read from the game's reads
// (RM_N: n words; RM_SPRITE: a flag, then 2 words when it is not 0; RM_PART: a flag, then per
// nonzero flag 2 words and another flag), so a differing answer taints but never loses the list
enum { RM_N, RM_SPRITE, RM_PART };
static void shExpect(Shadow* sh, const uint16_t* w, int n, int after, int mode) {
  for(int i = 0; i < n && i < 40; i++) sh->expect[i] = w[i];
  sh->expectN = n < 40 ? n : 40;
  sh->expectAt = 0;
  sh->after = after;
  sh->readMode = mode;
  sh->readLeft = mode == RM_N ? n : -1;  // -1: a flag is due
  sh->state = SH_READS;
}
// The PCs where the game writes a list's $0003: the race's object_sprites_stream prologue
// ($82:CBD4-$82:CC8F), and mode 1's two views (map-fw-7: object_sprites_stream's $82:CCD4 and
// the second view's $82:D2DD)
static bool listOpenSite(uint32_t pc) {
  pc = variant_us(pc);  // (jp-2: the USA's sites)
  return (pc >= 0x82CBD4 && pc < 0x82CC8F) || pc == 0x82CCD4 || pc == 0x82D2DD;
}
static void shWord(Shadow* sh, uint16_t w, bool read) {
  const bool afterRead = sh->afterRead;
  sh->afterRead = read;
  if(!sh->live && !sh->own && !read && w == 9) {  // (dsp4-09p: the C opened its list natively,
    sh->live = true;                                // dsp4_list_open: its stream comes by the port)
    sh->tainted = false;
    sh->state = SH_IDLE;
  }
  if(!sh->live) {  // between lists: a $0003 command word (after an answer) then $0005, as the race sends
    // dsp4-0e-2: VS's lists, followed: a $000E command word after an answer, written in the views'
    // code ($82:BE18-$82:CAE5), opens one (dsp4_list_view); a C's shadow has no PC: it opens on $0009
    // (after an answer, or after a command the tracker saw end: a frame's first $000E follows the
    // last road's $8000, a write)
    if(!read && w == 0x0E && (afterRead || (trackSmp.dsp4Phase == 0 && !trackLost)) && sh->own &&
       insnPcUs >= 0x82BE18 && insnPcUs < 0x82CAE5) {
      sh->foreign = false;
      sh->pendingOpen = false;
      sh->live = true;
      sh->lost = false;
      sh->tainted = false;
      sh->nLists++;
      shSwap(sh, true);
      dsp4_list_view();
      shSwap(sh, false);
      sh->state = SH_IDLE;
      return;
    }
    // (the race writes its $0003 in object_sprites_stream's prologue, $82:CBD4-$82:CC8F; a C's
    // shadow, fed by the C, has no PC: it opens on $0009 instead)
    if(!read && w == 3 && afterRead && (!sh->own || listOpenSite(insnPc))) {
      sh->pendingOpen = true;
      return;
    }
    const bool open = sh->pendingOpen && !read && w == 5;
    sh->pendingOpen = false;
    if(!open) return;
    sh->foreign = false;
    sh->live = true;
    sh->lost = false;
    sh->tainted = false;
    sh->nLists++;
    shSwap(sh, true);
    dsp4_list_open();
    dsp4_list_sizes();  // (the $0005 that confirmed it)
    shSwap(sh, false);
    sh->state = SH_IDLE;
    return;
  }
  switch(sh->state) {
  case SH_READS:
    if(!read) { shLose(sh); return; }
    if(sh->expectAt >= sh->expectN || w != sh->expect[sh->expectAt]) sh->tainted = true;  // (dsp4-09o)
    sh->expectAt++;
    if(sh->readMode == RM_N) {
      if(--sh->readLeft > 0) return;
    } else if(sh->readLeft < 0) {  // a flag
      if(w != 0) {
        sh->readLeft = 2;
        return;
      }
    } else {  // an entry's words
      if(--sh->readLeft > 0) return;
      if(sh->readMode == RM_PART) {
        sh->readLeft = -1;  // the next flag
        return;
      }
    }
    if(sh->expectAt != sh->expectN) sh->tainted = true;  // fewer words than the shadow's
    if(sh->after == -1) {  // the high table read whole: the list's end
      if(sh->tainted) sh->nTainted++;
      else sh->nClean++;
      sh->live = false;
      sh->tainted = false;
      sh->state = SH_IDLE;
    } else sh->state = sh->after;
    return;
  case SH_IDLE:
    if(read) { shLose(sh); return; }
    sh->cmd = w;
    sh->got = 0;
    if(w == 5) { shSwap(sh, true); dsp4_list_sizes(); shSwap(sh, false); return; }
    if(w == 0x0E) { shSwap(sh, true); dsp4_list_view(); shSwap(sh, false); return; }  // (dsp4-0e-2: the next view)
    if(w == 0x0B) { sh->need = 3; sh->state = SH_ARGS; return; }
    if(w == 9) { sh->need = 7; sh->state = SH_ARGS; return; }
    if(w == 0) { sh->need = 2; sh->state = SH_ARGS; return; }
    if(w == 0x0A) { sh->need = 3; sh->state = SH_ARGS; return; }
    if(w == 6) {
      uint16_t h[16];
      shSwap(sh, true);
      dsp4_high_table(h);
      shSwap(sh, false);
      shExpect(sh, h, 16, -1, RM_N);
      return;
    }
    shLose(sh);
    return;
  case SH_ARGS:
    if(read) { shLose(sh); return; }
    sh->args[sh->got++] = w;
    if(sh->got < sh->need) return;
    if(sh->cmd == 0x0B) {
      uint16_t out[2], e[3];
      shSwap(sh, true);
      const uint16_t f = dsp4_list_sprite(sh->args[0], sh->args[1], sh->args[2], out);
      shSwap(sh, false);
      e[0] = f;
      e[1] = out[0];
      e[2] = out[1];
      shExpect(sh, e, f ? 3 : 1, SH_IDLE, RM_SPRITE);
    } else if(sh->cmd == 9) {
      shSwap(sh, true);
      dsp4_objects_begin(sh->args);
      shSwap(sh, false);
      sh->state = SH_OBJ0;
    } else {  // a multiply's two answers (read or skipped by writes), or $000A's four
      sh->need = sh->cmd == 0 ? 2 : 4;
      sh->got = 0;
      sh->state = SH_SKIP;
    }
    return;
  case SH_SKIP:
    if(++sh->got >= sh->need) sh->state = SH_IDLE;
    return;
  case SH_OBJ0:
    if(read) { shLose(sh); return; }
    sh->args[0] = w;
    sh->state = SH_OBJ1;
    return;
  case SH_OBJ1:
    if(read) { shLose(sh); return; }
    sh->args[1] = w;
    if(sh->args[0] == 0 && w == 0x8000) {
      int16_t r2, r3;
      dsp4_round_get(&r2, &r3);
      shSwap(sh, true);
      dsp4_objects_end();
      const uint16_t left = dsp4_list_rounding(), left1 = dsp4_list_rounding1();
      shSwap(sh, false);
      if(sh == &shOrig) {  // dsp4-01v: the original's list sets the tracker's rounding, not the C's
        dsp4_round_set(r2, r3);
        // (the road reads lines 127/128's budget left: the firmware, and the bench's chip model
        // following the list, dsp4-01w)
        if(sh->tainted) trackKnown = false;
        else {
          trackE3 = (int16_t)left;
          trackE2 = (int16_t)left1;  // (two-race-4: lines 95/96's)
        }
      }
      sh->state = SH_IDLE;
    } else if(w == 0) {
      shSwap(sh, true);
      dsp4_objects_slot(sh->args[0]);
      shSwap(sh, false);
      sh->state = SH_OBJ0;
    } else {
      sh->cmd = (w & 0x8000) ? 2 : 1;
      sh->need = sh->cmd == 2 ? 9 : 7;
      sh->got = 2;
      sh->state = SH_HEAD;
    }
    return;
  case SH_HEAD:
    if(read) { shLose(sh); return; }
    sh->args[sh->got++] = w;
    if(sh->got < sh->need) return;
    sh->lists = 0;
    sh->got = 0;
    if(sh->cmd == 2) {
      shSwap(sh, true);
      const uint16_t a = dsp4_objects_car(sh->args);
      shSwap(sh, false);
      shExpect(sh, &a, 1, SH_TAIL, RM_N);
    } else {
      shSwap(sh, true);
      dsp4_objects_scenery(sh->args);
      shSwap(sh, false);
      sh->state = SH_PART;
    }
    return;
  case SH_TAIL:
    if(read) { shLose(sh); return; }
    sh->args[sh->got++] = w;
    if(sh->got < 2) return;
    shSwap(sh, true);
    dsp4_objects_car_tail(sh->args[0], sh->args[1]);
    shSwap(sh, false);
    sh->got = 0;
    sh->state = SH_PART;
    return;
  case SH_PART:
    if(read) { shLose(sh); return; }
    if(sh->got == 0 && w == 0) {  // a list's end
      shSwap(sh, true);
      dsp4_objects_list_end();
      shSwap(sh, false);
      if(++sh->lists == 2) sh->state = SH_OBJ0;
      return;
    }
    sh->args[sh->got++] = w;
    if(sh->got < 3) return;
    {
      uint16_t out[2][2], e[8];
      shSwap(sh, true);
      const unsigned k = dsp4_objects_part(sh->args[0], sh->args[1], sh->args[2], out);
      shSwap(sh, false);
      int n = 0;
      for(unsigned i = 0; i < k; i++) {
        e[n++] = 1;
        e[n++] = out[i][0];
        e[n++] = out[i][1];
      }
      e[n++] = 0;
      sh->got = 0;
      shExpect(sh, e, n, SH_PART, RM_PART);
    }
    return;
  default:
    shLose(sh);
    return;
  }
}
// a byte into the shadow: two of the same direction in a row make a word
static void shByte(Shadow* sh, uint8_t val, bool read) {
  if(sh->half && sh->halfRead == read) {
    sh->half = false;
    shWord(sh, (uint16_t)(sh->byte | val << 8), read);
    return;
  }
  sh->half = true;
  sh->halfRead = read;
  sh->byte = val;
}
static bool listFollowed(void) {
  // (a $0003 pending, its $0005 not yet confirmed: the race's; a VS $000E's first byte)
  return shOrigConsumed ||
         (!shOrig.live && !shOrig.foreign &&
          (shOrig.pendingOpen ||
           (shOrig.half && !shOrig.halfRead && shOrig.byte == 0x03 && listOpenSite(insnPc)) ||
           // (dsp4-0e-2: a VS $000E's first byte, written in the views' code: the shadow opens on its second)
           (shOrig.half && !shOrig.halfRead && shOrig.byte == 0x0E && insnPcUs >= 0x82BE18 && insnPcUs < 0x82CAE5)));
}
static void trackSprites(uint32_t adr, uint8_t val, bool write) {
  shOrigConsumed = false;
  if((adr & 0xFFFF) >= 0xC000) return;  // status
  if(fuzzing && !replaying) {  // (a fuzz case scripts the chip; a replay runs it, dsp4-09p)
    shOrig.lost = true;
    shOrig.live = false;
    return;
  }
  const bool wasLive = shOrig.live;
  // a multiply or $000A inside a list is not the list's: its bytes stay the sample's parser's
  const bool passing = wasLive &&
    (((shOrig.state == SH_ARGS || shOrig.state == SH_SKIP) && (shOrig.cmd == 0 || shOrig.cmd == 0x0A)) ||
     (shOrig.state == SH_IDLE && (shOrig.half ? (shOrig.byte == 0 || shOrig.byte == 0x0A) : write && (val == 0 || val == 0x0A))));
  shByte(&shOrig, val, !write);
  if(passing) {
    shOrigConsumed = false;
    return;
  }
  // (dsp4-09o: the sample's parser leaves these to the shadow. A $0003's first byte stays the
  // parser's, since a 3 can be any word's low byte; when its second opens the list, the parser,
  // which took the 3 for a command, is told to wait for the next one: shOrigOpened)
  shOrigConsumed = wasLive || shOrig.live;
  shOrigOpened = !wasLive && shOrig.live;
}

// dsp4-01t: a fuzz case or replay resets the bench's chip, whose rounding is then unmeasured: a
// $0A with equal rows ($C4C4, edges -192 and 192), sent to the chip itself, sets a known one
static void primeDsp4(void) {
  shOrig.lost = true;  // (dsp4-09n: the shadow waits for the next $0003, its word state cleared)
  shOrig.live = false;
  shOrig.half = false;
  shOrig.afterRead = true;
  shOrig.tainted = false;
  shOrig.state = SH_IDLE;
  static const uint8_t command[] = {0x0A, 0x00, 0x00, 0x00, 0xC4, 0xC4, 0xC4, 0xC4};
  dsp4_bridge_direct(command, (int)sizeof command, 8);
  memset(&trackSmp, 0, sizeof trackSmp);
  trackLost = false;
  trackKnown = true;
  trackE2 = -192;
  trackE3 = 192;
}

void difftest_on_access(uint32_t adr, uint8_t val, bool write) {
  // a CGRAM access right after a kick: the check must see the address before it moves
  if(cgPtrAfterKick >= 0 && ((adr >> 16) & 0x7F) < 0x40 && ((adr & 0xFFFF) == 0x2121 || (adr & 0xFFFF) == 0x2122 ||
                             (adr & 0xFFFF) == 0x213B))
    checkCgPtrAfterKick();
  // a handler recorded for a waiting sample: its hardware is its own, and only the samples
  // that began inside it see it
  accessBase = (irqOwner >= 0 && irqActive) ? irqBaseDepth : 0;
  if(isDsp4(adr) && !(!write && insnPcUs >= 0x808085 && insnPcUs < 0x80809A)) {
    trackSprites(adr, val, write);  // (dsp4-09n)
    // dsp4-01u: the sprite list's bytes leave the road's rounding as it is, but its $0003, which
    // sets it to $2121, and its stream's end (dsp4-01v: lines 127/128's budget, from shOrig's list);
    // the tracker only sees the rest
    if(shOrigOpened) {
      trackKnown = true;
      trackLost = false;
      trackE2 = trackE3 = 0x2121;
      memset(&trackSmp, 0, sizeof trackSmp);
    } else if(!listFollowed()) trackDsp4(adr, val, write);  // (dsp4-01t)
  }
  if(depth <= accessBase) return;
  // harness-39: the start-up's wait for the DSP-4 ($80:8085-$80:8099) is the platform's
  if(isDsp4(adr) && !write && insnPcUs >= 0x808085 && insnPcUs < 0x80809A) return;
  if(isDsp4(adr)) {  // before the ROM test: $30:8000 reads look like ROM reads to it
    for(int k = accessBase; k < depth; k++) {
      Sample* smp = &samples[k];
      // dsp4-09p: a sprite list site's bytes leave the tape only when the shadow follows the list
      // (the race's); VS's ($000E lists, not followed) stay on the VS rows' tapes
      if((adr & 0xFFFF) < 0xC000 && listSite(insnPc) && !listFollowed() && !(fuzzing && !replaying)) smp->vsList = true;
      // (dsp4-09q: at a sprite list row's site the byte is the tape's only when the shadow does not
      // follow it, VS's, or in a fuzz case of a row on the port, VS's; elsewhere when it is not a
      // native site, as harness-5)
      if(table[smp->idx].dsp4Tape &&
         (listSite(insnPc) ? (fuzzing && !replaying ? !table[smp->idx].spriteList : !listFollowed()) : !nativeAt(insnPc))) {  // its tape: the data bytes in order; status reads free
        if((adr & 0xFFFF) >= 0xC000) {
          if(!write) continue;
        } else if(smp->nTape < MAX_TAPE) {
          tapes[k][smp->nTape].val = val;
          tapes[k][smp->nTape++].read = !write;
          continue;
        } else {
          smp->tapeOverflow = true;
          continue;
        }
      }
      if(write && smp->dsp4Phase == 0 && dsp4IsRoad(val) && (adr & 0xFFFF) < 0xC000 && (!trackKnown || trackLost) &&
         !listFollowed()) {  // (dsp4-09q: not a byte of the sprite list, which the shadow owns)
        smp->roadUnknown = true;  // dsp4-01t: a road on an unknown rounding
        smp->listApart = false;
      }
      if(getenv("DIFFTEST_SHADOW_DEBUG") && replaying && write && smp->dsp4Phase == 0 && (val == 0x01 || val == 0x07) && (adr & 0xFFFF) < 0xC000 && (!trackKnown || trackLost))
        fprintf(stderr, "apart (road) %s pc %06X known %d lost %d\n", table[smp->idx].name, insnPc, trackKnown, trackLost);
      // dsp4-09o: the sprite list's traffic is the shadow's (the C does it with src/dsp4.c's
      // list, seeded from the shadow); a list the shadow found tainted sets the sample apart
      if((adr & 0xFFFF) < 0xC000 && !listFollowed() && listSite(insnPc) && !table[smp->idx].dsp4Tape && !(fuzzing && !replaying)) {
        smp->roadUnknown = true;  // dsp4-09p: a list the shadow does not follow (VS's): set apart
        if(!smp->dsp4Phase) smp->listApart = true;
        continue;
      }
      if((adr & 0xFFFF) < 0xC000 && (shOrigConsumed || shOrig.tainted)) {
        if(shOrig.tainted) {
          if(!smp->roadUnknown) smp->listApart = true;
          smp->roadUnknown = true;
        }
        if(shOrig.tainted && replaying && getenv("DIFFTEST_SHADOW_DEBUG"))
          fprintf(stderr, "apart (list) %s pc %06X live %d lost %d\n", table[smp->idx].name, insnPc, shOrig.live, shOrig.lost);
        if(shOrigOpened) smp->dsp4Phase = 0;  // (its parser had taken the $0003's 3 for a command)
        continue;
      }

      // dsp4-0e-2: a VS $000E's first byte, pending in the shadow (which opens on its second): the
      // list's, not a command for the sample's parser (which has no $0E)
      if((adr & 0xFFFF) < 0xC000 && !shOrig.live && shOrig.half && !shOrig.halfRead && shOrig.byte == 0x0E &&
         insnPcUs >= 0x82BE18 && insnPcUs < 0x82CAE5)
        continue;
      if(smp->hwAccess || dsp4Step(smp, adr, val, write)) continue;
      if(getenv("DIFFTEST_SHADOW_DEBUG"))
        fprintf(stderr, "dsp4 reject %s pc %06X %s %02X: shadow live %d state %d cmd %X tainted %d half %d phase %d cmd %02X\n",
                table[smp->idx].name, insnPc, write ? "w" : "r", val, shOrig.live, shOrig.state, shOrig.cmd,
                shOrig.tainted, shOrig.half, smp->dsp4Phase, smp->dsp4Cmd);
      smp->hwWhy = "DSP-4 traffic other than whole commands of src/dsp4.c";
      smp->hwAccess = true;
      smp->hwAccessAdr = adr;
    }
    return;
  }
  if(write && isUnmapped(adr)) return;  // (harness-20)
  if(isWram(adr) || (!write && isRom(adr))) return;
  if(write && ppuFieldWrite(adr, val)) return;
  if(write && ((adr >> 16) & 0x7F) < 0x40 && (adr & 0xFFFF) == 0x2122) { cgramWordWrite(adr, val); return; }
  int bri = write ? byteRegIndex(adr) : -1;
  if(bri >= 0) {
    for(int k = accessBase; k < depth; k++) {
      samples[k].regWritten |= 1ull << bri;
      samples[k].regVal[bri] = val;
    }
    return;
  }
  if(write && isJoypadProtocolWrite(adr)) return;
  uint16_t lo = adr & 0xFFFF;
  bool apuPort = lo >= 0x2140 && lo <= 0x217F && ((adr >> 16) & 0x7F) < 0x40;
  // harness-38: the sound senders' handshakes are the platform's (their polls are not inputs):
  // the frame's message, the start-up loader and a set's uploads ($86:DFFB-$86:E3A9)
  if(!write && apuPort && insnPcUs >= 0x86DFFB && insnPcUs < 0x86E3AA) return;
  // harness-39: the start-up's waits for the vertical blank ($80:8010-$80:802D, $4212)
  if(!write && lo == 0x4212 && insnPcUs >= 0x808010 && insnPcUs < 0x80802E) return;
  if((write && apuPort) || (!write && isInputReg(adr))) {
    // APU port writes are effects (port, value) in order; input reads are recorded
    for(int k = accessBase; k < depth; k++) {
      Sample* smp = &samples[k];
      if(write) {
        if(smp->effectCount < smp->effectCap) smp->effects[smp->effectCount++] = (Effect){EFFECT_APU, (adr & 3), val, 1};
        else smp->effectOverflow = true;
      } else {
        // a value repeated by a polling loop is one input: only changes are recorded, and
        // (harness-18) a repeat after an interrupt, a frame's own read of it
        uint16_t reg = apuPort ? (uint16_t)(0x2140 + (adr & 3)) : lo;
        int last = -1;
        for(int i = smp->nInputs - 1; i >= 0 && last < 0; i--) if(smp->inputs[i].reg == reg) last = i;
        // serial joypad reads are bits: every one counts
        if(reg != 0x4016 && reg != 0x4017 && last >= 0 && smp->inputs[last].val == val &&
           smp->inputs[last].frame == cpu_interruptCount) continue;
        if(smp->nInputs < smp->inputCap) smp->inputs[smp->nInputs++] = (InputRead){reg, val, cpu_interruptCount};
        else smp->inputOverflow = true;
      }
    }
    return;
  }
  if(((adr >> 16) & 0x7F) < 0x40 && lo >= 0x4300 && lo <= 0x437F) {  // a DMA channel register
    int c = (lo >> 4) & 7, r = lo & 0xF;
    for(int k = accessBase; k < depth; k++) {
      Sample* smp = &samples[k];
      if(!write && dmaReadSite(&table[smp->idx], insnPc)) {  // harness-31: kept for the C, low byte then high
        if(!smp->regReadLowSet) {
          smp->regReadLow = val;
          smp->regReadLowSet = true;
        } else {
          smp->regReadLowSet = false;
          if(smp->nRegReads < 8) smp->regReads[smp->nRegReads++] = (uint16_t)(smp->regReadLow | val << 8);
          else smp->regReadOverflow = true;
        }
        continue;
      }
      if(!write || r >= 8) {
        if(!smp->hwAccess) {
          smp->hwAccess = true;
          smp->hwWhy = write ? "writes a channel's HDMA counters ($43x8-$43xF)" : "reads a DMA channel register";
          smp->hwAccessAdr = adr;
        }
        continue;
      }
      smp->chanWritten[c] |= (uint8_t)(1u << r);
      if(r != 5 && r != 6) {
        smp->chanPrepared[c] |= (uint8_t)(1u << r);
        smp->chanVal[c][r] = val;
      }
    }
    return;
  }
  if(write && ((adr >> 16) & 0x7F) < 0x40 && (adr & 0xFFFF) == 0x420B) {
    recordKick(val);
    // a kick uses the VRAM address only through a channel to $2118/$2119, the CGRAM address
    // only through one to $2121/$2122
    bool vram = false, cg = false;
    for(int c = 0; c < 8; c++) {
      if(!(val & (1 << c))) continue;
      uint8_t b = snes->dma->channel[c].bAdr;
      vram |= b == 0x18 || b == 0x19;
      cg |= b == 0x21 || b == 0x22;
    }
    for(int k = accessBase; k < depth; k++) {
      samples[k].setupPending = false;
      if(vram) samples[k].vramAdrPending = false;
      if(cg) samples[k].cgAdrPending = false;
    }
    return;
  }
  if(((adr >> 16) & 0x7F) < 0x40 && (write ? ((adr & 0xFFFF) == 0x2118 || (adr & 0xFFFF) == 0x2119)
                                             : ((adr & 0xFFFF) >= 0x2134 && (adr & 0xFFFF) <= 0x2136))) {
    if(write) vramWordWrite(adr, val);
    else mode7ProductRead(adr);
    return;
  }
  for(int k = accessBase; k < depth; k++) {
    Sample* smp = &samples[k];
    if(smp->hwAccess) continue;
    uint16_t lo16 = adr & 0xFFFF;
    if(!write && table[smp->idx].rti && ((adr >> 16) & 0x7F) < 0x40 && lo16 >= 0x4210 && lo16 <= 0x4212) continue;
    if(!write && table[smp->idx].nmiAckRead && ((adr >> 16) & 0x7F) < 0x40 && (lo16 == 0x4210 || lo16 == 0x4211)) continue;  // (map-fw-30)
    // harness-14: a read of the WRAM port ($2180) is a WRAM read at its address ($2181-$2183,
    // compared as byte registers), which the C reads directly
    if(!write && ((adr >> 16) & 0x7F) < 0x40 && lo16 == 0x2180) continue;
    if(isMathReg(adr, write)) {
      if(write) { smp->mathWritten = true; continue; }
      if(smp->mathWritten) continue;
      smp->hwWhy = "reads a multiply/divide result it did not start";
    } else if(write && isUploadSetup(adr)) {
      uint16_t a16 = adr & 0xFFFF;
      if(a16 == 0x2116 || a16 == 0x2117) {  // a DMA or a word write uses it
        smp->vramAdrPending = true;
        smp->vramAdr = a16 == 0x2116 ? (uint16_t)((smp->vramAdr & 0xFF00) | val) : (uint16_t)((smp->vramAdr & 0x00FF) | val << 8);
      } else if(a16 == 0x2121) {  // a DMA or a colour write uses it
        smp->cgAdrPending = true;
        smp->cgAdr = val;
      }
      else smp->setupPending = true;
      continue;
    } else if(!write && (lo16 == 0x2139 || lo16 == 0x213A) && vramReadSite(insnPc)) {
      if(vramLiveSite(&table[smp->idx], insnPc)) {  // harness-30: kept for the C, low byte then high
        if(lo16 == 0x2139) smp->vramReadLow = val;
        else if(smp->nVramReads < 8) smp->vramReads[smp->nVramReads++] = (uint16_t)(smp->vramReadLow | val << 8);
        else smp->vramReadOverflow = true;
      }
      continue;  // harness-9: a declared dead VMDATA read; the PPU's pointer takes its step
    } else {
      smp->hwWhy = "hardware access (not supported by this routine's C)";
    }
    smp->hwAccess = true;
    smp->hwAccessAdr = adr;
  }
}

// A CPU write to VMDATA ($2118 low, $2119 high): with VMAIN = $80 or $81 (increment by one
// word or by 32 words, a column, after the high byte, no remapping) each pair is one word
// written at the VRAM address
// (the hook runs before the PPU takes the write, so the pointer is this word's). The
// console only stores it in vblank or under forced blank; a word written while the screen
// is drawn is lost there, which the C (no scanlines) cannot reproduce.
static void vramWordWrite(uint32_t adr, uint8_t val) {
  const Ppu* ppu = snes->ppu;
  bool mode = ppu->vramIncrementOnHigh && (ppu->vramIncrement == 1 || ppu->vramIncrement == 32) && ppu->vramRemapMode == 0;
  bool high = (adr & 0xFFFF) == 0x2119;
  for(int k = accessBase; k < depth; k++) {
    Sample* smp = &samples[k];
    if(smp->hwAccess) continue;
    const char* why = NULL;
    if(!mode) why = "VRAM data written under a VMAIN mode the C does not model";
    else if(high && !smp->vramLowSet) why = "VRAM high byte written without its low byte";
    else if(high && !ppu->forcedBlank && !snes->inVblank) why = "VRAM word written while the screen is drawn (the console drops it)";
    if(why) {
      smp->hwWhy = why;
      smp->hwAccess = true;
      smp->hwAccessAdr = adr;
      continue;
    }
    if(!high) {
      smp->vramLow = val;
      smp->vramLowSet = true;
      continue;
    }
    smp->vramLowSet = false;
    smp->vramAdrPending = false;
    if(smp->effectCount < smp->effectCap)
      smp->effects[smp->effectCount++] = (Effect){EFFECT_VRAM_WORD, ppu->vramPointer, (uint32_t)(smp->vramLow | val << 8), 1};
    else smp->effectOverflow = true;
  }
}

// A CPU write to CGDATA ($2122): two of them are one colour, stored at the CGRAM address on
// the second (the hook runs before the PPU takes it, so the pointer is that colour's). An
// effect (index, colour). The first byte must have been written inside the sample.
static void cgramWordWrite(uint32_t adr, uint8_t val) {
  const Ppu* ppu = snes->ppu;
  for(int k = accessBase; k < depth; k++) {
    Sample* smp = &samples[k];
    if(smp->hwAccess) continue;
    if(!ppu->cgramSecondWrite) {
      smp->cgLow = val;
      smp->cgLowSet = true;
      continue;
    }
    if(!smp->cgLowSet) {
      smp->hwWhy = "a colour completed from a byte written before the routine";
      smp->hwAccess = true;
      smp->hwAccessAdr = adr;
      continue;
    }
    smp->cgLowSet = false;
    smp->cgAdrPending = false;
    if(smp->effectCount < smp->effectCap)
      smp->effects[smp->effectCount++] = (Effect){EFFECT_CGRAM_WORD, ppu->cgramPointer, (uint32_t)(smp->cgLow | val << 8), 1};
    else smp->effectOverflow = true;
  }
}

// A read of the Mode 7 product ($2134-$2136: matrix A times the high byte of B): the C
// computes it natively, so the read is the routine's own work provided both operands were
// written inside the sample, from bytes written inside it.
static void mode7ProductRead(uint32_t adr) {
  uint32_t need = 1u << PF_M7A | 1u << PF_M7B;
  for(int k = accessBase; k < depth; k++) {
    Sample* smp = &samples[k];
    if(smp->hwAccess || ((smp->ppuWritten & need) == need && !(smp->ppuStale & need))) continue;
    smp->hwWhy = "reads a Mode 7 product it did not set up";
    smp->hwAccess = true;
    smp->hwAccessAdr = adr;
  }
}

// Instruction starts of a routine's extent, by linear decode with the contract's widths.
// REP/SEP change the widths as the decode goes (the routines are straight-line enough for
// a linear sweep).
static void findStarts(const Routine* r, Stats* s) {
  uint32_t off = (((r->entry >> 16) & 0x7F) << 15) | (r->entry & 0x7FFF);
  uint32_t n = r->end - r->entry;
  if(n > MAX_EXTENT) {  // its paths and visits would not fit (they were cut off, and overran)
    fprintf(stderr, "difftest: %s's extent ($%06X-$%06X) is longer than MAX_EXTENT ($%X)\n", r->name, r->entry,
            r->end, MAX_EXTENT);
    exit(2);
  }
  bool m8 = !r->needM16, x8 = !r->needX16;
  const bool noHoles = getenv("DIFFTEST_NO_HOLES") != NULL;  // (two-race-18: the holes audit)
  for(uint32_t i = 0; i < n;) {
    bool skipped = false;
    for(int h = 0; !noHoles && h < (int)(sizeof r->holes / sizeof r->holes[0]); h++) {
      if(r->holes[h][1] && r->entry + i >= r->holes[h][0] && r->entry + i < r->holes[h][1]) {
        i = r->holes[h][1] - r->entry;
        skipped = true;
      }
    }
    if(skipped) continue;
    for(int h = 0; h < 2; h++) if(r->m8At[h] == r->entry + i) m8 = true;
    s->starts[i] = true;
    uint8_t op = g_rom[off + i], arg = g_rom[off + i + 1];
    i += coverage_insn_length(op, m8, x8);
    if(op == 0xC2) { if(arg & 0x20) m8 = false; if(arg & 0x10) x8 = false; }
    if(op == 0xE2) { if(arg & 0x20) m8 = true; if(arg & 0x10) x8 = true; }
  }
}

static void noteContract(Stats* s, const Routine* r, const Regs* in) {
  Contract c = {in->d, in->db, in->m8, in->x8, in->e};
  if((in->e && !r->emuEntry) || (r->needM16 && in->m8) || (r->needX16 && in->x8)) s->contractBroken = true;
  if(r->lowWramDb && !((in->db & 0x7F) < 0x40 || in->db == 0x7E)) s->contractBroken = true;
  if(r->fixedD && in->d != DP) s->contractBroken = true;
  if(r->db != 0 && in->db != r->db) s->contractBroken = true;
  for(int i = 0; i < s->contractCount; i++) {
    Contract* o = &s->contracts[i];
    if(o->d == c.d && o->db == c.db && o->m8 == c.m8 && o->x8 == c.x8 && o->e == c.e) return;
  }
  if(s->contractCount < MAX_CONTRACTS) s->contracts[s->contractCount++] = c;
}

// Run the C from sample k's entry state and compare with the original's result.
static bool compareWithC(int k, const Regs* after, char* why, size_t whyLen, uint8_t* flagDiff) {
  Sample* smp = &samples[k];
  const Routine* r = &table[smp->idx];
  memcpy(g_ram, sampleRam[k], sizeof g_ram);
  Regs out = smp->entryRegs;
  cEffectCount = 0;
  cEffectOverflow = false;
  cRegWritten = 0;
  memset(cChanClaim, 0, sizeof cChanClaim);
  memset(cStreamSize, 0, sizeof cStreamSize);
  cCgPtr = -1;
  cVramAdrClaim = cCgAdrClaim = -1;
  cVramPtr = -1;
  cSample = smp;
  cEffectCap = smp->effectCap;
  memset(cInputUsed, 0, (size_t)smp->nInputs * sizeof cInputUsed[0]);
  cInputPosCount = 0;
  cInputMissing = false;
  cTapePos = 0;
  cTapeWhy[0] = '\0';
  cVramReadPos = 0;
  cRegReadPos = 0;
  cPpuWritten = 0;
  collectingC = true;
  irqReplayed = 0;
  irqLimit = irqOwner == k ? irqCount : 0;
  cWaitedTooLong = false;
  dsp4_round_set(smp->roundKnown ? smp->roundE2 : (int16_t)0x8000, smp->roundKnown ? smp->roundE3 : (int16_t)0x8000);  // dsp4-01t
  if(r->dsp4Tape || r->spriteList) {
    shC = smp->shEntry;  // dsp4-09o: the C's list starts as the original's did, on src/dsp4.c's state
    shC.own = false;
    dsp4_sprites_set(&smp->shEntry.list);
  }
  if(setjmp(cAbort) == 0) r->call(&smp->entryRegs, &out);
  collectingC = false;
  if(cWaitedTooLong) {
    snprintf(why, whyLen, "the C waited for more interrupts than the original's %d", irqLimit);
    return false;
  }
  while(irqReplayed < irqLimit) applyIrq(irqReplayed++);  // interrupts after the C's last wait
  if(cInputMissing) {
    snprintf(why, whyLen, "the C read $%04X more times than the original", cMissingReg);
    return false;
  }
  if(cTapeWhy[0] != '\0') {
    snprintf(why, whyLen, "%s", cTapeWhy);
    return false;
  }
  if(r->dsp4Tape && smp->tapeOverflow) {
    snprintf(why, whyLen, "the original's DSP-4 tape overflowed (%d bytes)", smp->nTape);
    return false;
  }
  if(smp->regReadOverflow || (cRegReadPos != smp->nRegReads && !r->dmaReadsFree)) {
    snprintf(why, whyLen, "the C read %d DMA register words, the original %d%s", cRegReadPos, smp->nRegReads,
      smp->regReadOverflow ? " (and more than 8)" : "");
    return false;
  }
  if(smp->vramReadOverflow || cVramReadPos != smp->nVramReads) {
    snprintf(why, whyLen, "the C read %d VRAM words, the original %d%s", cVramReadPos, smp->nVramReads,
      smp->vramReadOverflow ? " (and more than 8)" : "");
    return false;
  }
  if(r->dsp4Tape && cTapePos != smp->nTape) {
    snprintf(why, whyLen, "the C used %d of the DSP-4 tape's %d bytes", cTapePos, smp->nTape);
    return false;
  }
  if(cEffectOverflow) {
    snprintf(why, whyLen, "the C made more than %d hardware effects", cEffectCap);
    return false;
  }
  for(int i = 0; i < smp->effectCount || i < cEffectCount; i++) {
    if(i >= smp->effectCount || i >= cEffectCount) {
      snprintf(why, whyLen, "%d hardware effect(s) in the original, %d from the C", smp->effectCount, cEffectCount);
      return false;
    }
    Effect* o = &smp->effects[i];
    Effect* c = &cEffects[i];
    if(o->kind != c->kind || o->target != c->target || o->src != c->src || o->size != c->size || o->vram != c->vram) {
      snprintf(why, whyLen, "effect %d: original %s $%X <- $%06X x%u (VRAM %06X), C %s $%X <- $%06X x%u (VRAM %06X)", i,
        effectName(o->kind), o->target, o->src, o->size, o->vram, effectName(c->kind), c->target, c->src, c->size, c->vram);
      return false;
    }
  }
  if(cPpuWritten != smp->ppuWritten) {
    snprintf(why, whyLen, "PPU fields written: original %05X, C %05X (bits: M7A..M7VOFS, BG1HOFS..BG3VOFS, COLDATA R G B)",
      (unsigned)smp->ppuWritten, (unsigned)cPpuWritten);
    return false;
  }
  for(int f = 0; f < PF_COUNT; f++) {
    if(!(smp->ppuWritten & (1u << f))) continue;
    uint16_t o = smp->ppuEnd[f] & ppuFieldMask[f], c = cPpu[f] & ppuFieldMask[f];
    if(o != c) {
      snprintf(why, whyLen, "PPU %s: original %04X, C %04X", ppuFieldName[f], o, c);
      return false;
    }
  }
  if(cRegWritten != smp->regWritten) {
    snprintf(why, whyLen, "byte registers written: original %llX, C %llX", (unsigned long long)smp->regWritten,
      (unsigned long long)cRegWritten);
    return false;
  }
  for(int i = 0; i < N_BYTE_REGS; i++) {
    if((smp->regWritten & (1ull << i)) && smp->regVal[i] != cRegVal[i]) {
      snprintf(why, whyLen, "$%04X: original %02X, C %02X", byteRegs[i], smp->regVal[i], cRegVal[i]);
      return false;
    }
  }
  if(smp->vramAdrPending != (cVramAdrClaim >= 0) || (smp->vramAdrPending && smp->vramAdr != (uint16_t)cVramAdrClaim)) {
    snprintf(why, whyLen, "VRAM address left set: original %s $%04X, C %s $%04X", smp->vramAdrPending ? "yes" : "no",
      smp->vramAdr, cVramAdrClaim >= 0 ? "yes" : "no", (unsigned)(cVramAdrClaim & 0xFFFF));
    return false;
  }
  if(smp->cgAdrPending != (cCgAdrClaim >= 0) || (smp->cgAdrPending && smp->cgAdr != (uint8_t)cCgAdrClaim)) {
    snprintf(why, whyLen, "CGRAM address left set: original %s $%02X, C %s $%02X", smp->cgAdrPending ? "yes" : "no",
      smp->cgAdr, cCgAdrClaim >= 0 ? "yes" : "no", (unsigned)(cCgAdrClaim & 0xFF));
    return false;
  }
  for(int c = 0; c < 8; c++) {
    if(smp->chanPrepared[c] != cChanClaim[c]) {
      snprintf(why, whyLen, "DMA channel %d left set up: original registers %02X, C %02X (bits: $43x0-$43x7)", c,
        smp->chanPrepared[c], cChanClaim[c]);
      return false;
    }
    for(int r = 0; r < 8; r++) {
      if((smp->chanPrepared[c] & (1u << r)) && smp->chanVal[c][r] != cChanVal[c][r]) {
        snprintf(why, whyLen, "$43%d%d: original %02X, C %02X", c, r, smp->chanVal[c][r], cChanVal[c][r]);
        return false;
      }
    }
  }
  int diffs = 0, shown = 0;
  size_t used = 0;
  for(uint32_t i = 0; i < TG3000_WRAM_SIZE; i++) {
    if(i > smp->minSp && i <= smp->entrySp) continue;  // bytes pushed below the entry SP
    if(g_ram[i] == afterRam[i]) continue;
    if(diffs++ == 0) used = (size_t)snprintf(why, whyLen, "WRAM");
    if(shown < 4 && used < whyLen) {
      used += (size_t)snprintf(why + used, whyLen - used, " $%05X: original %02X, C %02X;", i, afterRam[i], g_ram[i]);
      shown++;
    }
  }
  if(diffs) {
    if(used < whyLen) snprintf(why + used, whyLen - used, " %d byte(s) differ", diffs);
    return false;
  }
#define CHECK(field, enabled) \
  if((enabled) && out.field != after->field) { \
    snprintf(why, whyLen, #field ": original %X, C %X", (unsigned)after->field, (unsigned)out.field); \
    return false; \
  }
  CHECK(a, r->compareA) CHECK(x, r->compareX) CHECK(y, r->compareY) CHECK(d, true) CHECK(db, true)
  CHECK(leftCaller, r->mayLeaveCaller)
  CHECK(atEnd2, r->endAt2 != 0)  // (harness-40: which cut it ended at)
#undef CHECK
  *flagDiff = (out.n != after->n ? FN : 0) | (out.v != after->v ? FV : 0) |
              (out.z != after->z ? FZ : 0) | (out.c != after->c ? FC : 0);
  return true;
}

// Sample k (the innermost) has returned: compare, record, start its flag watch.
static void finishSample(int k, const Cpu* cpu) {
  Sample* smp = &samples[k];
  int idx = smp->idx;
  Stats* s = &stats[idx];
  bool owner = irqOwner == k;
  depth = k;
  if(owner) irqOwner = -1;
  memcpy(afterRam, snes->ram, sizeof afterRam);
  for(int f = 0; f < PF_COUNT; f++) if(smp->ppuPending & (1u << f)) smp->ppuEnd[f] = ppuFieldValue(f);
  smp->ppuPending = 0;
  if(!fuzzing && cpu_interruptCount == smp->interruptsAtEntry) {
    for(int f = 0; f < PF_COUNT; f++) {
      if((smp->ppuWritten & (1u << f)) && ((smp->ppuEnd[f] ^ smp->ppuStart[f]) & ppuFieldMask[f])) {
        s->ppuSamplesChanged++;
        break;
      }
    }
  }
  Regs after = readRegs(cpu);
  after.leftCaller = smp->leftCaller;
  after.atEnd2 = table[idx].endAt2 != 0 && ((uint32_t)cpu->k << 16 | cpu->pc) == table[idx].endAt2;
  if(table[idx].waitsForInterrupts) {
    if(!owner || irqOverflow || irqActive) { s->abandoned++; return; }
  } else if(cpu_interruptCount != smp->interruptsAtEntry) {
    s->interrupted++;
    if(smp->replaySlot >= 0) {  // run it again later
      const Routine* rr = &table[idx];
      bool keep = true;
      if(rr->replays) {
        // harness-37: a `replays` row keeps half its share spread over the movie (harness-34),
        // the rest for samples that ran a path no compared or kept sample has
        bool fresh = false;
        for(int q = 0; q < MAX_EXTENT && !fresh; q++)
          if(sampVisited[k][q] && !s->visitedCmp[q] && !s->visitedKept[q]) fresh = true;
        const bool spread = (s->interrupted - 1) % (REPLAY_SPREAD / SAMPLE_STRIDE) == 0 && s->keptSpread < rr->replays / 2;
        keep = fresh || spread;
        if(keep && !fresh) s->keptSpread++;
      }
      if(keep) {
        replays[smp->replaySlot].kept = true;
        for(int q = 0; q < MAX_EXTENT; q++) if(sampVisited[k][q]) s->visitedKept[q] = true;
      }
    }
    // not compared, but its caller's use of the flags is the same (harness-6): watch it
    Watch* w = &watches[idx];
    if(!fuzzing && !w->active) {
      watchStart(idx);
      s->watched++;
    }
    return;
  }
  char why[320] = "";
  bool ok;
  uint8_t flagDiff = 0;
  if(!smp->hwAccess && smp->dsp4Phase != 0) {
    static char unfinished[96];
    snprintf(unfinished, sizeof unfinished, "a DSP-4 command $%02X left unfinished (phase %d, %d bytes)", smp->dsp4Cmd,
      smp->dsp4Phase, smp->dsp4Count);
    smp->hwAccess = true;
    smp->hwWhy = unfinished;
    smp->hwAccessAdr = 0x308000;
  }
  if(smp->hwAccess) {
    snprintf(why, sizeof why, "%s at $%06X", smp->hwWhy, smp->hwAccessAdr);
    ok = false;
  } else if(smp->ppuStale) {
    snprintf(why, sizeof why, "a PPU register write completed a latch byte written before the routine (fields %05X)",
      (unsigned)smp->ppuStale);
    ok = false;
  } else if(smp->inputOverflow) {
    snprintf(why, sizeof why, "more than %d input reads", smp->inputCap);
    ok = false;
  } else if(smp->effectOverflow) {
    snprintf(why, sizeof why, "more than %d hardware effects", smp->effectCap);
    ok = false;
  } else if(smp->vramLowSet) {
    snprintf(why, sizeof why, "VRAM low byte written without its high byte (not modelled)");
    ok = false;
  } else if(smp->cgLowSet) {
    snprintf(why, sizeof why, "a colour's first byte written without its second (not modelled)");
    ok = false;
  } else if(smp->setupPending) {
    snprintf(why, sizeof why, "DMA/PPU address set up but no DMA started afterwards (not modelled)");
    ok = false;
  } else if(smp->leftExtent) {
    snprintf(why, sizeof why, "ran outside its declared extent at $%06X", smp->leftExtentPc);
    ok = false;
  } else {
    // the replay reads the recorded interrupts; an outer waiting sample keeps recording
    int outerOwner = irqOwner;
    if(owner) irqOwner = k;
    ok = compareWithC(k, &after, why, sizeof why, &flagDiff);
    irqOwner = owner ? -1 : outerOwner;
  }
  // harness-15: a lagged sample that fails is set apart (its own count; its paths and flags
  // not credited); it fails the routine only when no sample without lag passed
  if(!ok && smp->lagged && !fuzzing && !replaying) {
    s->lagFail++;
    memcpy(s->visited, visitedAtStart[k], MAX_EXTENT);
    if(s->firstLagFailure[0] == '\0')
      snprintf(s->firstLagFailure, sizeof s->firstLagFailure, "%s at D=%04X A=%04X (lag frame at $%06X): %s", table[idx].name,
        smp->entryRegs.d, smp->entryRegs.a, smp->lagPc, why);
    return;
  }
  // dsp4-01t: a sample whose original ran a road while the tracker did not know its rounding (the
  // race's first frames, after the sprite streams) is set apart the same way; so is one whose
  // bench chip gave an unclamped $0796 word (dsp4-07b)
  if(smp->roadUnknown && replaying && smp->listApart) {  // dsp4-09p: the bench's chip and the native list
    s->replayListApart++;                               // disagreed: not lost, as a live sample set apart
    return;
  }
  // dsp4-0d-1: a replay whose chip and rounding tracker came back as they were at its entry, on a
  // rounding the tracker did not know: its live sample's case, set apart as that sample would be
  if(smp->roadUnknown && replaying && trackerRestored) {
    s->replayListApart++;
    return;
  }
  if(smp->roadUnknown && (fuzzing || replaying)) {  // (dsp4-01t: a road the primed chip did not cover)
    if(replaying) s->replayApart++; else s->fuzzApart++;  // counted as lost: it fails the row
    return;
  }
  if(smp->roadUnknown && !fuzzing && !replaying) {
    if(!ok) {
      s->apartFail++;
      if(table[idx].waitsForInterrupts) memcpy(s->visited, visitedAtStart[k], MAX_EXTENT);
      if(s->firstApartFailure[0] == '\0')
        snprintf(s->firstApartFailure, sizeof s->firstApartFailure, "%s at D=%04X A=%04X: %s", table[idx].name,
          smp->entryRegs.d, smp->entryRegs.a, why);
      return;
    }
    s->apartPass++;
  }
  if(ok && !smp->lagged && !smp->roadUnknown && !fuzzing && !replaying) s->cleanPass++;
  for(int f = 0; f < 4; f++) {
    if(!(flagDiff & flagBits[f])) continue;
    s->flagMismatch[f]++;
    if(s->firstFlagFailure[f][0] == '\0') {
      bool orig = f == 0 ? after.n : f == 1 ? after.v : f == 2 ? after.z : after.c;
      snprintf(s->firstFlagFailure[f], sizeof s->firstFlagFailure[f], "%s%c: original %d, C %d (D=%04X A=%04X)",
        replaying ? "replay " : fuzzing ? "fuzz " : "", flagNames[f], (int)orig, (int)!orig, smp->entryRegs.d,
        smp->entryRegs.a);
    }
  }
  Watch* w = &watches[idx];
  // two-race-52: a fuzz-only row (fuzzUnreached) that ended at its endAt: no live sample ever
  // watches the code after the cut, so its fuzz cases do (that code is the same every time;
  // harness-17's straight rule); the fuzz loop runs the original on until the watch resolves
  const bool fuzzStraight = fuzzing && !replaying && table[idx].fuzzUnreached && table[idx].endAt != 0 &&
                            insnPc == norm(table[idx].endAt);
  if((!fuzzing || fuzzStraight) && !w->active) {  // watch which flags the caller goes on to read
    watchStart(idx);
    s->watched++;
  }
  for(int q = 0; q < MAX_EXTENT; q++) if(sampVisited[k][q]) s->visitedCmp[q] = true;  // (harness-37)
  if(replaying) { if(ok) s->replayPass++; else s->replayFail++; }
  else if(fuzzing) { if(ok) s->fuzzPass++; else s->fuzzFail++; }
  else { s->samples++; if(ok) s->pass++; else s->fail++; if(ok && smp->foreignStack) s->foreignStack++; }
  if(!ok && s->firstFailure[0] == '\0') {
    char at[24] = "";
    if(!replaying && !fuzzing && benchStep >= 0) snprintf(at, sizeof at, " (step %d)", benchStep);
    snprintf(s->firstFailure, sizeof s->firstFailure, "%s%s%s at D=%04X A=%04X X=%04X Y=%04X: %s",
      replaying ? "replay " : fuzzing ? "fuzz " : "", table[idx].name, at, smp->entryRegs.d, smp->entryRegs.a,
      smp->entryRegs.x, smp->entryRegs.y, why);
  }
}

// A slot for an entry state: free, or taken by a sample that is no longer running and was
// not dropped by an interrupt. -1 when none (or the routine has its share).
static int replaySlotFor(int idx) {
  if(replays == NULL) replays = calloc(MAX_REPLAYS, sizeof *replays);
  int mine = 0, slot = -1;
  for(int q = 0; q < MAX_REPLAYS; q++) {
    Replay* p = &replays[q];
    bool active = false;
    for(int k = 0; k < depth; k++) if(samples[k].replaySlot == q) active = true;
    if(p->used && (p->kept || active)) { if(p->idx == idx) mine++; continue; }
    if(slot < 0) slot = q;
  }
  const int share = table[idx].replays ? table[idx].replays : REPLAYS_PER_ROUTINE;
  return mine < share ? slot : -1;
}

static void startSample(int idx, const Cpu* cpu) {
  const Routine* r = &table[idx];
  int slot = -1;
  // (harness-37: a `replays` row keeps taking slots after its live samples: its paths may run
  // only in interrupted ones)
  if(!fuzzing && !r->waitsForInterrupts && !r->rti && (stats[idx].samples == 0 || r->replays)) slot = replaySlotFor(idx);
  int k = depth++;
  Sample* smp = &samples[k];
  memcpy(sampleRam[k], snes->ram, TG3000_WRAM_SIZE);
  if(r->waitsForInterrupts) memcpy(visitedAtStart[k], stats[idx].visited, MAX_EXTENT);  // (harness-15)
  memset(sampVisited[k], 0, MAX_EXTENT);
  sampVisited[k][0] = true;
  uint16_t sp = cpu->sp;
  *smp = (Sample){
    .idx = idx, .entryRegs = readRegs(cpu), .entrySp = sp, .minSp = sp,
    .retPc = (uint16_t)((snes->ram[(uint16_t)(sp + 1)] | (snes->ram[(uint16_t)(sp + 2)] << 8)) + 1),
    .retBank = r->rtl ? snes->ram[(uint16_t)(sp + 3)] : cpu->k,
    .retSp = (uint16_t)(sp + (r->rtl ? 3 : 2)),
    .interruptsAtEntry = cpu_interruptCount,
  };
  smp->replaySlot = slot;
  smp->roundKnown = trackKnown && !trackLost;  // dsp4-01t
  if(r->dsp4Tape || r->spriteList) smp->shEntry = shOrig;  // dsp4-09o (dsp4-09q: only the rows that use it)
  smp->roundE2 = trackE2;
  smp->roundE3 = trackE3;
  smp->effects = sampleEffects[k];
  smp->inputs = sampleInputs[k];
  smp->effectCap = (r->manyEffects || (r->waitsForInterrupts && r->maxInsns)) ? MAX_EFFECTS_LONG : MAX_EFFECTS;
  smp->inputCap = (r->waitsForInterrupts && r->maxInsns) ? MAX_INPUTS_LONG : MAX_INPUTS;
  smp->vramEntry = vramNow();
  if(slot >= 0) {
    Replay* p = &replays[slot];
    p->used = true;
    p->kept = false;
    p->idx = idx;
    p->regs = smp->entryRegs;
    p->regs.sp = sp;
    p->decimal = cpu->d;
    memcpy(p->ram, snes->ram, TG3000_WRAM_SIZE);
    memcpy(&p->ppu, snes->ppu, sizeof p->ppu);
    memcpy(&p->dma, snes->dma, sizeof p->dma);
    p->dsp4Size = 0;
    if(dsp4_bridge_firmware_on() && dsp4_bridge_state_size() <= (int)sizeof p->dsp4) {  // (harness-29; the bench chip's
      // own state saved here changed later replays, dsp4-09p: so the firmware's only)
      p->dsp4Size = dsp4_bridge_state_size();
      dsp4_bridge_save_state(p->dsp4);
    }
    p->sh = shOrig;
    p->trackSmp = trackSmp;
    p->trackLost = trackLost;
    p->trackKnown = trackKnown;
    p->trackE2 = trackE2;
    p->trackE3 = trackE3;
  }
  if(r->mayLeaveCaller) {  // the caller's return address, above this routine's
    smp->altRetPc = (uint16_t)((snes->ram[(uint16_t)(sp + 3)] | (snes->ram[(uint16_t)(sp + 4)] << 8)) + 1);
    smp->altRetSp = (uint16_t)(sp + 4);
  }
  if(r->rti) {  // the interrupt frame (P, PC low, PC high, PB) above what the prologue pushed
    uint16_t f = (uint16_t)(sp + r->rtiFrame);
    smp->retPc = (uint16_t)(snes->ram[(uint16_t)(f + 2)] | (snes->ram[(uint16_t)(f + 3)] << 8));
    smp->retBank = snes->ram[(uint16_t)(f + 4)];
    smp->retSp = (uint16_t)(f + 4);
  }
  for(int f = 0; f < PF_COUNT; f++) smp->ppuStart[f] = ppuFieldValue(f);
  smp->cgPtrEntry = snes->ppu->cgramPointer;
  // A waiting routine records the interrupts it waits through, unless an outer waiting
  // sample already does (a wipe that waits through wait_frames): the outer one keeps them
  // and the inner one goes unsampled. (An owner index at or past k is stale.)
  if(r->waitsForInterrupts && (irqOwner < 0 || irqOwner >= k)) {
    irqOwner = k;
    irqCount = 0;
    irqActive = irqOverflow = false;
    irqSeen = cpu_interruptCount;
  }
}

static uint8_t peekByte(uint32_t adr) {
  if(isRom(adr)) return g_rom[(((adr >> 16) & 0x7F) << 15 | (adr & 0x7FFF)) & 0xFFFFF];
  if(isWram(adr)) {
    uint8_t bank = adr >> 16;
    return snes->ram[(bank == 0x7F ? 0x10000 : 0) | (bank == 0x7E || bank == 0x7F ? (adr & 0xFFFF) : (adr & 0x1FFF))];
  }
  return 0xEA;  // unknown: treat as NOP (reads and writes no flag)
}

// The rows whose watch is active (harness-11: watchAll steps these, not the whole table). A
// row is added when its watch starts; it leaves the list when watchAll finds it inactive.
static int* activeWatches;
static int activeWatchCount;
static void watchStart(int idx) {
  watches[idx] = (Watch){true, FN | FV | FZ | FC, 0, cpu_interruptCount, -1};
  // harness-17: a sample that ended at its endAt (not at a return): the code after the cut
  // is the same every time, so up to its first branch one watch has seen all of it
  watches[idx].straight = (table[idx].endAt != 0 && insnPc == norm(table[idx].endAt)) ||
                          (table[idx].endAt2 != 0 && insnPc == norm(table[idx].endAt2));
  activeWatches[activeWatchCount++] = idx;
}

static void resolveFlags(int idx, uint8_t mask, bool live) {
  Watch* w = &watches[idx];
  Stats* s = &stats[idx];
  for(int f = 0; f < 4; f++) {
    if(!(w->unresolved & mask & flagBits[f])) continue;
    if(live) s->live[f]++; else s->dead[f]++;
    if(!live && w->straight) s->straightDead[f]++;
    w->unresolved &= ~flagBits[f];
  }
  if(w->unresolved == 0) w->active = false;
}

// One instruction after a live sample of routine idx returned: which flags does it read
// before writing them? Interrupt handlers are skipped (they restore P with RTI).
static void watchStep(int idx, const Cpu* cpu, uint8_t op, uint8_t reads, uint8_t writes) {
  Watch* w = &watches[idx];
  if(cpu_interruptCount != w->interrupts) {
    w->interrupts = cpu_interruptCount;
    w->straight = false;
    if(w->pausedUntilSp < 0) w->pausedUntilSp = (uint16_t)(cpu->sp + (cpu->e ? 3 : 4));
  }
  if(w->pausedUntilSp >= 0) {
    if(cpu->sp != (uint16_t)w->pausedUntilSp) return;
    w->pausedUntilSp = -1;
  }
  if(++w->count > (table[idx].endAt ? WATCH_CAP_HANDLER : WATCH_CAP)) { resolveFlags(idx, FN | FV | FZ | FC, true); return; }
  if((op == 0x08 || op == 0x28)) w->straight = false;  // (harness-17: PHP, PLP end the straight code)
  if(op == 0x08 && w->phpDepth < 4) {  // PHP: the flags are saved, not read
    w->php[w->phpDepth].sp = cpu->sp;
    w->php[w->phpDepth++].shadow = w->shadow;
    return;
  }
  if(op == 0x28 && w->phpDepth > 0 && cpu->sp == (uint16_t)(w->php[w->phpDepth - 1].sp - 1)) {
    w->shadow = w->php[--w->phpDepth].shadow;  // PLP of that PHP: the saved flags are back
    return;
  }
  reads &= (uint8_t)~w->shadow;  // a shadowed flag holds a value written since the PHP
  if(reads) resolveFlags(idx, reads, true);
  if(w->phpDepth > 0) w->shadow |= writes;
  else if(w->active && writes) resolveFlags(idx, writes, false);
  // the straight-line code ends at a conditional branch, an indirect jump, a return, a
  // break, PHP or PLP (the flags a later path sees depend on the state)
  switch(op) {
    case 0x10: case 0x30: case 0x50: case 0x70: case 0x90: case 0xB0: case 0xD0: case 0xF0:
    case 0x6C: case 0x7C: case 0xDC: case 0xFC: case 0x60: case 0x6B: case 0x40: case 0x00: case 0x02:
    case 0x08: case 0x28:
      w->straight = false;
      break;
    default:
      break;
  }
}

// Inside a handler that a waiting sample records, only the watches of rows that end inside
// the handler (endAt: a prologue's flags flow into its target, up to the RTI) go on.
static void watchAll(const Cpu* cpu, bool inHandler) {
  uint32_t pc = ((uint32_t)cpu->k << 16) | cpu->pc;
  uint8_t op = peekByte(pc);
  uint8_t reads = opFlagsRead[op], writes = opFlagsWritten[op];
  if(op == 0xC2 || op == 0xE2) {
    uint8_t p = peekByte((pc & 0xFF0000) | (uint16_t)(pc + 1));
    writes = (p & 0x80 ? FN : 0) | (p & 0x40 ? FV : 0) | (p & 0x02 ? FZ : 0) | (p & 0x01 ? FC : 0);
  }
  for(int j = 0; j < activeWatchCount;) {
    const int i = activeWatches[j];
    if(watches[i].active && (!inHandler || table[i].endAt)) watchStep(i, cpu, op, reads, writes);
    // harness-35: skipped inside a recorded handler, a watch keeps the interrupt count, or its
    // first step after the handler took the handler for one just entered and paused for good
    else if(watches[i].active) watches[i].interrupts = cpu_interruptCount;
    if(!watches[i].active) activeWatches[j] = activeWatches[--activeWatchCount];  // done: off the list
    else j++;
  }
}

// Every entry of a registered routine counts and is checked against its contract; the first
// SAMPLE_ALL_FIRST and then one in SAMPLE_STRIDE become compared samples, nested inside
// other samples if need be.
// One bit per 24-bit PC: set where some row has its entry (harness-11: checkEntries scans the
// table only there).
static uint8_t* entryBits;

static void checkEntries(Cpu* cpu, uint32_t pc, bool inHandler) {
  if(!(entryBits[(pc & 0xFFFFFF) >> 3] & (1u << (pc & 7)))) return;
  for(int i = 0; i < tableCount; i++) {
    if(table[i].entry != pc) continue;
    if(inHandler && !table[i].rti) {  // inside a recorded handler: only handler rows
      stats[i].hidden++;
      return;
    }
    Stats* s = &stats[i];
    Regs in = readRegs(cpu);
    noteContract(s, &table[i], &in);
    unsigned long e = s->entries++;
    // (harness-37: a `replays` row samples every entry: a path that runs on one frame of a race,
    // in an interrupted sample, can only be kept for a replay if that entry is sampled)
    if((e >= SAMPLE_ALL_FIRST && e % SAMPLE_STRIDE != 0 && !table[i].replays) || s->samples >= MAX_SAMPLES ||
       depth >= MAX_DEPTH)
      return;
    if(table[i].waitsForInterrupts && irqOwner >= 0) return;  // one interrupt recorder at a time
    // an entry reached in a stack frame that is already being sampled is a branch back to
    // the entry (a loop) or a tail jump, not a call: it would steal the real sample's return
    for(int k = 0; k < depth; k++) if(samples[k].entrySp == cpu->sp) return;
    if(cpu->sp >= 0x2000) return;  // stack outside WRAM: not handled
    startSample(i, cpu);
    s->visited[0] = true;
    return;
  }
}

// two-race-71: the console's reset (a movie's RESET line): every open sample is abandoned (none
// returns), the interrupt recording and the flag watches dropped.
void difftest_reset(void) {
  for(int j = depth - 1; j >= 0; j--) stats[samples[j].idx].abandoned++;
  depth = 0;
  irqOwner = -1;
  irqActive = irqOverflow = irqForeign = false;
  foreignSince = 0;
  if(watches != NULL) for(int i = 0; i < tableCount; i++) watches[i].active = false;
  activeWatchCount = 0;
}

void difftest_on_insn(Cpu* cpu) {
  uint32_t pc = norm(((uint32_t)cpu->k << 16) | cpu->pc);
  insnPc = pc;
  insnPcUs = variant_us(pc);
  const uint32_t stoppedPc = prevInsnPc;
  prevInsnPc = pc;
  // fuzz and replay cases run with interrupts off, even after the routine itself writes
  // $4200 (harness-13: an NMI the routine enabled lost a case; the write itself is still
  // compared, as a byte register)
  if(fuzzing || replaying) {
    snes->nmiEnabled = snes->hIrqEnabled = snes->vIrqEnabled = false;
    cpu->nmiWanted = cpu->irqWanted = cpu->intWanted = false;  // (a $4200 write in vblank raises one at once)
  }
  checkCgPtrAfterKick();
  if(irqOwner >= 0) {
    if(irqActive && cpu->sp == irqReturnSp) {  // the handler has returned (RTI)
      recordIrqEnd();
      irqActive = false;
    }
    if(cpu_interruptCount != irqSeen) {  // this instruction is a handler's first
      irqSeen = cpu_interruptCount;
      if(!irqActive) {
        if(irqCount >= (table[samples[irqOwner].idx].maxInsns ? MAX_IRQS : MAX_IRQS_DEFAULT)) irqOverflow = true;
        else {
          memcpy(irqPre, snes->ram, TG3000_WRAM_SIZE);
          irqStoppedPc = stoppedPc;  // (the lag test waits for its RTI: harness-22)
          irqActive = true;
          irqForeign = false;
          irqBaseDepth = depth;
          irqReturnSp = (uint16_t)(cpu->sp + (cpu->e ? 3 : 4));
        }
      }
    }
  }
  // inside a handler while a waiting sample records it, only the handler's own samples
  // (interrupt-handler rows) go on; the others just see its stack use
  bool inHandler = irqOwner >= 0 && irqActive;
  int base = inHandler ? irqBaseDepth : 0;
  bool loadedSp = lastOp == 0x1B || lastOp == 0x9A;  // TCS, TXS
  if(inHandler && loadedSp)
    irqForeign = cpu->sp > irqReturnSp || (int)irqReturnSp - (int)cpu->sp > STACK_REACH;
  if(inHandler && !irqForeign) for(int k = 0; k < base && k < depth; k++) if(cpu->sp < samples[k].minSp) samples[k].minSp = cpu->sp;
  if(inHandler && irqForeign && irqOwner >= 0 && irqOwner < depth) samples[irqOwner].foreignStack = true;
  // two-race-8: a waiting sample whose handler switched to another task's stack and never came
  // back (the two-player shop's close: both tasks leave, the race runs on one stack). In a two-task
  // screen the tasks take turns, so the owner's stack returns within a few interrupts; past
  // FOREIGN_IRQS interrupts on a foreign stack the sample is abandoned, and the rows go on
  // sampling (before, every later main-thread row took no sample).
  if(inHandler && irqForeign && irqOwner >= 0) {
    if(!foreignSince) foreignSince = cpu_interruptCount + 1;
    else if(cpu_interruptCount + 1 - foreignSince > FOREIGN_IRQS) {
      for(int j = depth - 1; j >= irqOwner; j--) stats[samples[j].idx].abandoned++;
      depth = irqOwner;
      irqOwner = -1;
      irqActive = false;
      irqForeign = false;
      foreignSince = 0;
      inHandler = false;
      base = 0;
    }
  } else foreignSince = 0;
  // fields written by the previous instruction have landed: keep their values now (HDMA may
  // rewrite them later in the frame)
  for(int k = 0; k < depth; k++) {
    Sample* smp = &samples[k];
    for(int f = 0; smp->ppuPending && f < PF_COUNT; f++)
      if(smp->ppuPending & (1u << f)) { smp->ppuEnd[f] = ppuFieldValue(f); smp->ppuPending &= ~(1u << f); }
  }
  // the innermost sample that has returned (normally the innermost one); then the next one
  // out may end on the same instruction too: an endAt that an inner sample returns to
  // (harness-7: race_frame_draw's tail jump comes right after target_marker_track's RTS)
  for(int k = depth - 1; k >= base; k--) {
    Sample* smp = &samples[k];
    bool ended = ((table[smp->idx].endAt != 0 && pc == table[smp->idx].endAt) ||
                  (table[smp->idx].endAt2 != 0 && pc == table[smp->idx].endAt2)) && k == depth - 1;
    bool left = table[smp->idx].mayLeaveCaller && cpu->pc == smp->altRetPc && cpu->k == smp->retBank &&
                cpu->sp == smp->altRetSp;
    if(left) smp->leftCaller = true;
    if(ended || left || (cpu->pc == smp->retPc && cpu->k == smp->retBank && cpu->sp == smp->retSp)) {
      for(int j = depth - 1; j > k; j--) stats[samples[j].idx].abandoned++;  // left without returning
      // harness-42: an abandoned owner's recording is dropped with it (as the other abandons do); left, the
      // next sample in its slot took it as its own (and no waiting row could start a sample meanwhile)
      if(irqOwner > k) irqOwner = -1;
      depth = k + 1;
      finishSample(k, cpu);
      if(k == 0 || (table[samples[k - 1].idx].endAt != pc && table[samples[k - 1].idx].endAt2 != pc)) break;
    }
  }
  for(int k = base; k < depth; k++) {
    Sample* smp = &samples[k];
    const Routine* r = &table[smp->idx];
    // (inside an interrupt that landed in the sample, the stack is the handler's: such a
    // sample is not compared, or, for a waiting routine, the recording covers it)
    if(loadedSp && cpu_interruptCount == smp->interruptsAtEntry && (cpu->sp > smp->retSp || (int)smp->entrySp - (int)cpu->sp > STACK_REACH)) {
      // it switched stacks: fail it (and the samples inside it) now, it will not return here
      Stats* s = &stats[smp->idx];
      if(fuzzing) s->fuzzFail++; else { s->samples++; s->fail++; }
      if(s->firstFailure[0] == '\0')
        snprintf(s->firstFailure, sizeof s->firstFailure, "%s%s loaded SP = $%04X (entry SP $%04X) before $%06X: an undeclared stack switch",
          fuzzing ? "fuzz " : "", r->name, cpu->sp, smp->entrySp, pc);
      for(int j = depth - 1; j > k; j--) stats[samples[j].idx].abandoned++;
      if(irqOwner >= k) irqOwner = -1;
      depth = k;
      break;
    }
    if(pc >= r->entry && pc < r->end) {
      stats[smp->idx].visited[pc - r->entry] = true;
      sampVisited[k][pc - r->entry] = true;
    }
    if(cpu->sp < smp->minSp) smp->minSp = cpu->sp;
    // at the routine's own stack depth, every instruction must lie inside its extent (or a
    // range it tail-jumps into)
    bool inside = pc >= r->entry && pc < r->end;
    for(int t = 0; t < 2; t++) if(r->alsoIn[t][1] && pc >= r->alsoIn[t][0] && pc < r->alsoIn[t][1]) inside = true;
    if(cpu->sp == smp->entrySp && !inside && !smp->leftExtent) {
      smp->leftExtent = true;
      smp->leftExtentPc = pc;
    }
    if(++smp->insns > ((r->waitsForInterrupts && r->maxInsns) ? r->maxInsns : MAX_INSNS)) {
      for(int j = depth - 1; j >= k; j--) stats[samples[j].idx].abandoned++;
      if(irqOwner >= k) irqOwner = -1;
      depth = k;
      break;
    }
  }
  watchAll(cpu, inHandler);
  if(!fuzzing) checkEntries(cpu, pc, inHandler);
  lastOp = peekByte(((uint32_t)cpu->k << 16) | cpu->pc);
}

static const char* onlyNames;
void difftest_only(const char* names) { onlyNames = names; }
static int shardK, shardN;
void difftest_shard(int k, int n) {
  shardK = k;
  shardN = n;
}

static bool named(const char* list, const char* name) {
  size_t n = strlen(name);
  for(const char* p = list; *p;) {
    const char* e = strchr(p, ',');
    size_t len = e ? (size_t)(e - p) : strlen(p);
    if(len == n && strncmp(p, name, n) == 0) return true;
    if(!e) break;
    p = e + 1;
  }
  return false;
}

// glue-1: the composed rows' table instead of the main one (bench --difftest-composed)
static bool useComposed;
void difftest_composed(void) { useComposed = true; }

// jp-2: a copy of `rows` with every ROM address field moved to the loaded release
static Routine* translated(const Routine* rows, int n) {
  Routine* t = malloc((size_t)(n > 0 ? n : 1) * sizeof *t);
  for(int i = 0; i < n; i++) {
    Routine r = rows[i];
#define V(f) do { if(f) f = variant_addr(f, NULL); } while(0)
    V(r.entry);
    if(r.end) r.end = variant_addr(r.end - 1, NULL) + 1;
    for(int k = 0; k < 2; k++) { V(r.alsoIn[k][0]); if(r.alsoIn[k][1]) r.alsoIn[k][1] = variant_addr(r.alsoIn[k][1] - 1, NULL) + 1; }
    V(r.vramReadAt);
    for(int k = 0; k < 4; k++) { V(r.vramDeadAt[k]); V(r.vramLiveAt[k]); V(r.dmaReadAt[k]); }
    V(r.endAt);
    V(r.endAt2);
    // jp-24: a hole's end is the first byte after it; when that byte maps exactly (the code after a data
    // hole), the release's hole ends there, even if the release's data is longer (JP's ticker marks: two
    // bytes more, which otherwise counted as paths never reached)
    for(int k = 0; k < 16; k++) {
      V(r.holes[k][0]);
      if(r.holes[k][1]) {
        bool exact = false;
        const uint32_t after = variant_addr(r.holes[k][1], &exact);
        r.holes[k][1] = exact ? after : variant_addr(r.holes[k][1] - 1, NULL) + 1;
      }
    }
    for(int k = 0; k < 2; k++) V(r.m8At[k]);
    for(int k = 0; k < 2; k++) { V(r.dsp4Native[k][0]); if(r.dsp4Native[k][1]) r.dsp4Native[k][1] = variant_addr(r.dsp4Native[k][1] - 1, NULL) + 1; }
#undef V
    for(int k = 0; k < releaseExtentCount; k++)  // jp-4: the release's own end
      if(releaseExtents[k].release == g_release + 1 && strcmp(releaseExtents[k].name, r.name) == 0) {
        if(releaseExtents[k].entry) r.entry = releaseExtents[k].entry;
        if(releaseExtents[k].end) r.end = releaseExtents[k].end;
        if(releaseExtents[k].m8At[0]) memcpy(r.m8At, releaseExtents[k].m8At, sizeof r.m8At);  // (jp-7)
        if(releaseExtents[k].endAt) r.endAt = releaseExtents[k].endAt;  // (jp-25)
        if(releaseExtents[k].endAt2) r.endAt2 = releaseExtents[k].endAt2;
      }
    const uint32_t span = rows[i].end - rows[i].entry;
    if(r.end <= r.entry || r.end - r.entry > span + 0x100 || (r.entry >> 16) != (r.end - 1) >> 16) {
      fprintf(stderr, "variant: %s's extent $%06X-$%06X has no single place in this release ($%06X-$%06X); left out\n",
              r.name, rows[i].entry, rows[i].end, r.entry, r.end);
      r.entry = r.end = 0;  // (never entered)
    }
    t[i] = r;
  }
  return t;
}

void difftest_init(Snes* s, const uint8_t* rom, bool negative) {
  snes = s;
  g_rom = rom;
  table = negative ? negativeRoutines : useComposed ? composedRoutines : routines;
  tableCount = negative ? negativeRoutineCount : useComposed ? composedRoutineCount : routineCount;
  if(variant_on()) {
    registry = translated(routines, routineCount);
    table = translated(table, tableCount);
    if(!negative && !useComposed) {  // jp-3: the loaded release's own rows, as they are
      int n = 0;
      for(int i = 0; i < releaseRoutineCount; i++) n += releaseRoutines[i].release == g_release + 1;
      Routine* all = malloc((size_t)(tableCount + n) * sizeof *all);
      memcpy(all, table, (size_t)tableCount * sizeof *all);
      for(int i = 0; i < releaseRoutineCount; i++)
        if(releaseRoutines[i].release == g_release + 1) all[tableCount++] = releaseRoutines[i];
      table = all;
    }
  }
  if(onlyNames != NULL) {  // the named rows only
    Routine* kept = calloc((size_t)tableCount, sizeof *kept);
    int n = 0;
    for(int i = 0; i < tableCount; i++) if(named(onlyNames, table[i].name)) kept[n++] = table[i];
    table = kept;
    tableCount = n;
  }
  if(shardN > 1) {  // rows [k * count / n, (k + 1) * count / n)
    int from = shardK * tableCount / shardN, to = (shardK + 1) * tableCount / shardN;
    table += from;
    tableCount = to - from;
  }
  stats = calloc(tableCount, sizeof *stats);
  watches = calloc(tableCount, sizeof *watches);
  activeWatches = calloc((size_t)tableCount + 1, sizeof *activeWatches);
  activeWatchCount = 0;
  entryBits = calloc(1u << 21, 1);
  for(int i = 0; i < tableCount; i++) entryBits[(table[i].entry & 0xFFFFFF) >> 3] |= (uint8_t)(1u << (table[i].entry & 7));
  buildNativeSites();
  trackKnown = dsp4_bridge_firmware_on();  // (dsp4-01t: the firmware's fresh rounding is $8000; the bench's own chip's is unmeasured)
  for(int i = 0; i < tableCount; i++) findStarts(&table[i], &stats[i]);
}

// harness-28: rows not fuzzed on this movie (bench --fuzz-skip): their fuzz needs a base this
// movie's last RAM is not (the VS race ends in a race; the VS screen's frame needs its own)
static const char* fuzzSkipNames;
void difftest_fuzz_skip(const char* names) { fuzzSkipNames = names; }

// Fuzz: synthetic inputs, run on the interpreter from the entry, interrupts disabled.
static uint32_t fuzzSeed;
static uint32_t fuzzRandom(void) {
  fuzzSeed = fuzzSeed * 1103515245u + 12345u;
  return (fuzzSeed >> 16) | ((fuzzSeed * 1103515245u + 12345u) & 0xFFFF0000u);
}

// map-fw-31: the fuzz cases' base taken at a chosen step of the run (--fuzz-base-at), not at its end:
// a movie that goes on past what its rows need (demo_mode1's quit) keeps their base where they run
static bool fuzzBaseSet;
static uint8_t fuzzBaseRam[TG3000_WRAM_SIZE];
static Ppu fuzzBasePpu;
static Dma fuzzBaseDma;
void difftest_set_step(int step) { benchStep = step; }

void difftest_fuzz_base_snapshot(void) {
  memcpy(fuzzBaseRam, snes->ram, sizeof fuzzBaseRam);
  memcpy(&fuzzBasePpu, snes->ppu, sizeof fuzzBasePpu);
  memcpy(&fuzzBaseDma, snes->dma, sizeof fuzzBaseDma);
  fuzzBaseSet = true;
}

static void difftestPrintOpen(void);
void difftest_fuzz(int iterations) {
  difftestPrintOpen();
  fuzzing = true;
  depth = 0;
  irqOwner = -1;
  snes->nmiEnabled = false;
  snes->hIrqEnabled = snes->vIrqEnabled = false;
  // Every fuzz case starts from the same RAM (as the live run left it): what one case
  // leaves behind must not change another's.
  static uint8_t base[TG3000_WRAM_SIZE];
  memcpy(base, snes->ram, sizeof base);
  // and the same PPU and DMA state: a case that writes PPU registers (video_load_screen
  // writes all of them) must not set the stage for the next routine's cases
  static Ppu ppuBase;
  static Dma dmaBase;
  memcpy(&ppuBase, snes->ppu, sizeof ppuBase);
  memcpy(&dmaBase, snes->dma, sizeof dmaBase);
  if(fuzzBaseSet) {  // (map-fw-31)
    memcpy(base, fuzzBaseRam, sizeof base);
    memcpy(&ppuBase, &fuzzBasePpu, sizeof ppuBase);
    memcpy(&dmaBase, &fuzzBaseDma, sizeof dmaBase);
  }
  for(int i = 0; i < tableCount; i++) {
    const Routine* r = &table[i];
    fuzzRow = i;
    Stats* s = &stats[i];
    for(int q = 0; replays != NULL && q < MAX_REPLAYS; q++) {
      Replay* p = &replays[q];
      if(!p->used || !p->kept || p->idx != i) continue;
      memcpy(snes->ram, p->ram, sizeof p->ram);
      memcpy(snes->ppu, &p->ppu, sizeof p->ppu);
      memcpy(snes->dma, &p->dma, sizeof p->dma);
      snes->nmiEnabled = false;
      snes->hIrqEnabled = snes->vIrqEnabled = false;
      for(int ch = 0; ch < 8; ch++) snes->dma->channel[ch].hdmaActive = false;
      snes->dma->hdmaInitRequested = snes->dma->hdmaRunRequested = false;
      // dsp4-09p: the firmware's state is restored (harness-29); the bench chip's too when the
      // entry is inside a sprite list (the shadow live), with the shadow and the rounding tracker
      // as they were. Otherwise the chip is reset and primed as before, the shadow between lists.
      trackerRestored = false;  // dsp4-0d-1: the chip and its rounding tracker restored together
      if(p->dsp4Size > 0 && (dsp4_bridge_firmware_on() || p->sh.live)) {
        trackerRestored = true;
        dsp4_bridge_load_state(p->dsp4, p->dsp4Size);  // (harness-29)
        shRestore(&p->sh);
        trackSmp = p->trackSmp;
        trackLost = p->trackLost;
        trackKnown = p->trackKnown;
        trackE2 = p->trackE2;
        trackE3 = p->trackE3;
        if(getenv("DIFFTEST_SHADOW_DEBUG"))
          fprintf(stderr, "replay restore %s: tracker phase %d cmd %02X lost %d known %d; shadow state %d half %d\n",
                  table[p->idx].name, trackSmp.dsp4Phase, trackSmp.dsp4Cmd, trackLost, trackKnown, shOrig.state, shOrig.half);
      } else {
        dsp4_bridge_reset();
        primeDsp4();  // (dsp4-01t)
      }
      s->replayRequested++;
      Cpu* cpu = snes->cpu;
      cpu->nmiWanted = cpu->irqWanted = cpu->intWanted = false;
      cpu->i = true;
      cpu->d = p->decimal;
      cpu->stopped = cpu->waiting = false;  // (jp-6: as a fuzz case)
      cpu->e = p->regs.e;
      cpu->mf = p->regs.m8; cpu->xf = p->regs.x8;
      cpu->a = p->regs.a; cpu->x = p->regs.x; cpu->y = p->regs.y; cpu->dp = p->regs.d; cpu->db = p->regs.db;
      cpu->n = p->regs.n; cpu->v = p->regs.v; cpu->z = p->regs.z; cpu->c = p->regs.c;
      cpu->sp = p->regs.sp;  // the real stack: the sample ends at the real return
      cpu->k = r->entry >> 16;
      cpu->pc = r->entry & 0xFFFF;
      replaying = true;
      if(p->dsp4Size > 0 && !trackerRestored) {  // (dsp4-01t: a chip restored mid-command cannot be
        trackKnown = false;                       // primed: unknown; dsp4-0d-1: unless the tracker came
        trackLost = true;                         // back with it, as dsp4-09p restores it)
      }
      startSample(i, cpu);
      s->visited[0] = true;
      for(int n = 0; n < MAX_INSNS && depth > 0; n++) cpu_runOpcode(cpu);
      // jp-18: a replay already set apart for its sprite list (the bench's chip reset under the list's
      // bytes) that then never returns (sprite_bar_put on JP's shop: the chip's answers send it into
      // the budget's drain loop, which waits for a zero) is set apart as it would be at its return
      if(depth > 0 && samples[0].listApart && samples[0].roadUnknown) s->replayListApart++;
      if(depth > 0) { depth = 0; irqOwner = -1; }  // lost: counted against it below
      replaying = false;
    }
    if(r->fuzz != NULL && s->contractCount == 0 && r->fuzzUnreached && r->fixedD && r->db != 0)  // (port-req-R)
      s->contracts[s->contractCount++] = (Contract){DP, r->db, !r->needM16, !r->needX16, false};
    if(r->fuzz == NULL || s->contractCount == 0) continue;
    if(fuzzSkipNames != NULL && named(fuzzSkipNames, r->name)) continue;  // (harness-28)
    // Each routine's inputs depend only on its own entry, not on its place in the
    // registry: adding a routine must not change what the others are tested with.
    fuzzSeed = 0x13579BDFu ^ (r->entry * 2654435761u);
    for(int k = 0; k < iterations; k++) {
      // each case starts clean: the same WRAM, and no interrupt or HDMA that an earlier
      // case (or the game) left enabled can run during it
      memcpy(snes->ram, base, sizeof base);
      memcpy(snes->ppu, &ppuBase, sizeof ppuBase);
      memcpy(snes->dma, &dmaBase, sizeof dmaBase);
      snes->nmiEnabled = false;
      snes->hIrqEnabled = snes->vIrqEnabled = false;
      for(int ch = 0; ch < 8; ch++) snes->dma->channel[ch].hdmaActive = false;
      dsp4_bridge_reset();  // and the DSP-4 waits for a command
      // the controllers hold random buttons (their serial reads; signature bits included)
      snes->input1->currentState = (uint16_t)fuzzRandom();
      snes->input2->currentState = (uint16_t)fuzzRandom();
      // the screen blanked, as when the game writes VRAM itself: the console takes VRAM data
      // at any line then (the live samples check the game's own timing)
      snes->ppu->forcedBlank = true;
      // jp-6: and VMAIN at the game's standing $80 (increment by one word after the high byte,
      // no remap), which the routines that write VRAM take as given; the movies' last screens
      // differ on the other releases (a row that wants another VMAIN sets it itself)
      snes->ppu->vramIncrementOnHigh = true;
      snes->ppu->vramIncrement = 1;
      snes->ppu->vramRemapMode = 0;
      snes->dma->hdmaInitRequested = snes->dma->hdmaRunRequested = false;
      s->fuzzRequested++;
      Contract c = s->contracts[k % s->contractCount];
      Regs in = {(uint16_t)fuzzRandom(), (uint16_t)fuzzRandom(), (uint16_t)fuzzRandom(), c.d, c.db,
                 fuzzRandom() & 1, fuzzRandom() & 1, fuzzRandom() & 1, fuzzRandom() & 1, c.m8, c.x8, false};
      if(in.x8) { in.x &= 0xFF; in.y &= 0xFF; }
      r->fuzz(&in, snes->ram, fuzzRandom);
      primeDsp4();  // (dsp4-01t: after the row's script, which resets the chip)
      Cpu* cpu = snes->cpu;
      cpu->nmiWanted = cpu->irqWanted = cpu->intWanted = false;
      // jp-6: awake; the code after an earlier case's cut (two-race-52) may have run a STP or a
      // WAI (the European $81:8000 is $DB: STP), which would stop every later case
      cpu->stopped = cpu->waiting = false;
      cpu->i = true;
      cpu->d = false;  // binary mode (an earlier case's RTI may have restored a P with D set)
      cpu->e = false;
      cpu->mf = in.m8; cpu->xf = in.x8;
      cpu->a = in.a; cpu->x = in.x; cpu->y = in.y; cpu->dp = in.d; cpu->db = in.db;
      cpu->n = in.n; cpu->v = in.v; cpu->z = in.z; cpu->c = in.c;
      // sentinel return to $8000 of the entry bank (a BRA * trap), stack at $1F00 (or the
      // row's fuzzStack)
      const uint16_t top = r->fuzzStack ? r->fuzzStack : 0x1F00;
      if(r->rti) {  // an interrupt frame: PB, PC = $8000, a random P; then what the prologue pushed
        snes->ram[top] = r->entry >> 16;
        snes->ram[top - 1] = 0x80; snes->ram[top - 2] = 0x00;
        snes->ram[top - 3] = (uint8_t)(fuzzRandom() & ~0x08);  // decimal mode off
        for(int b = 0; b < r->rtiFrame; b++) snes->ram[top - 4 - b] = (uint8_t)fuzzRandom();
        cpu->sp = (uint16_t)(top - 4 - r->rtiFrame);
      } else if(r->rtl) {
        snes->ram[top] = r->entry >> 16;
        snes->ram[top - 1] = 0x7F; snes->ram[top - 2] = 0xFF;
        cpu->sp = (uint16_t)(top - 3);
      } else {
        snes->ram[top] = 0x7F; snes->ram[top - 1] = 0xFF;
        cpu->sp = (uint16_t)(top - 2);
      }
      cpu->k = r->entry >> 16;
      cpu->pc = r->entry & 0xFFFF;
      startSample(i, cpu);
      s->visited[0] = true;
      for(int n = 0; n < MAX_INSNS && depth > 0; n++) {
        cpu_runOpcode(cpu);  // the bench's trace hook calls difftest_on_insn
      }
      if(depth > 0) { s->abandoned++; depth = 0; irqOwner = -1; }
      // two-race-52: the code after a fuzz-only row's cut, until its flags are resolved
      for(int n = 0; n < WATCH_CAP_HANDLER && watches[i].active; n++) cpu_runOpcode(cpu);
      if(watches[i].active) resolveFlags(i, FN | FV | FZ | FC, true);
    }
  }
  fuzzing = false;
}

// What a "verified" row vouches for: the routine's C source, the registry (adapters,
// extents, contracts) and this harness. A change to any of them makes the row stale.
static uint64_t verificationHash(const char* source) {
  const char* files[4] = {source, "tools/bench/routines.c", "tools/bench/difftest.c", "tools/bench/platform_bench.c"};
  uint64_t h = 0xcbf29ce484222325ull;
  for(int i = 0; i < 4; i++) {
    FILE* f = fopen(files[i], "rb");
    if(f == NULL) return 0;
    int ch;
    while((ch = fgetc(f)) != EOF) { h ^= (uint8_t)ch; h *= 0x100000001b3ull; }
    fclose(f);
  }
  return h;
}

static unsigned long fuzzLostOf(const Stats* s) { return s->fuzzRequested - (s->fuzzPass + s->fuzzFail); }

// two-race-8: the samples still open when the movie ends (DIFFTEST_OPEN=1, before the fuzz): a
// sample left open (its routine never returned) keeps every later row from taking one
static void difftestPrintOpen(void) {
  static bool done;
  if(done || !getenv("DIFFTEST_OPEN")) return;
  done = true;
  for(int k = 0; k < depth; k++)
    fprintf(stderr, "difftest: open at the end: depth %d %s (interrupts at entry %lu)\n", k, table[samples[k].idx].name,
            (unsigned long)samples[k].interruptsAtEntry);
}

bool difftest_report(const char* resultsPath) {
  difftestPrintOpen();
  fprintf(stderr, "difftest: sprite list shadow (dsp4-09n): lists %lu, agreed %lu, tainted %lu, lost %lu\n",
          shOrig.nLists, shOrig.nClean, shOrig.nTainted, shOrig.nLost);
  bool allOk = true;
  // keep earlier rows for routines this run did not reach
  char kept[64][256];
  int keptCount = 0;
  if(resultsPath != NULL) {
    FILE* in = fopen(resultsPath, "r");
    char line[256];
    while(in != NULL && fgets(line, sizeof line, in) && keptCount < 64) {
      unsigned entry;
      if(line[0] == '#' || sscanf(line, "%x", &entry) != 1) continue;
      for(int i = 0; i < tableCount; i++) {
        if(table[i].entry == entry && stats[i].entries == 0 && stats[i].fuzzPass + stats[i].fuzzFail == 0) {
          snprintf(kept[keptCount++], sizeof kept[0], "%s", line);
        }
      }
    }
    if(in != NULL) fclose(in);
  }
  FILE* out = NULL;
  if(resultsPath != NULL) out = fopen(resultsPath, "w");
  if(out != NULL) fprintf(out, "# entry name source fnv1a64(source+routines.c+difftest.c+platform_bench.c) live fuzz paths status live-flags  -- written by the bench (--difftest)\n");
  for(int i = 0; i < tableCount; i++) {
    const Routine* r = &table[i];
    Stats* s = &stats[i];
    int need = 0, seen = 0;
    for(int k = 0; k < MAX_EXTENT; k++) if(s->starts[k]) { need++; if(s->visitedCmp[k]) seen++; }  // (harness-37)
    bool reached = s->entries > 0 || s->fuzzPass + s->fuzzFail > 0;
    char liveFlags[5] = "", flagNote[64] = "";
    bool flagsOk = true;
    for(int f = 0, n = 0; f < 4; f++) {
      bool live = s->live[f] > 0 || (s->watched < MIN_WATCHED && !(s->watched > 0 && s->straightDead[f] == s->watched));
      if(live) liveFlags[n++] = flagNames[f];
      if(live && s->flagMismatch[f] > 0) flagsOk = false;
    }
    if(liveFlags[0] == '\0') strcpy(liveFlags, "-");
    snprintf(flagNote, sizeof flagNote, "flags live %s (of %lu returns watched)", liveFlags, s->watched);
    // a fuzz case that was interrupted or abandoned was neither compared nor passed: the
    // harness lost it, and a lost case may hide a deviation (e.g. an input on which the
    // original runs away), so it fails the routine
    unsigned long fuzzLost = s->fuzzRequested - (s->fuzzPass + s->fuzzFail);
    unsigned long replayLost = s->replayRequested - (s->replayPass + s->replayFail + s->replayListApart);
    bool ok = flagsOk && s->fail == 0 && s->fuzzFail == 0 && fuzzLost == 0 && s->replayFail == 0 && replayLost == 0 &&
              (s->pass + s->fuzzPass + s->replayPass) > 0 && seen == need && !s->contractBroken &&
              (s->lagFail == 0 || s->cleanPass > 0) &&  // harness-15
              (s->apartFail == 0 || s->cleanPass + s->fuzzPass + s->replayPass > 0);  // dsp4-01t: primed cases count
    const char* status = !reached ? "unreached" : ok ? "verified" : "failed";
    if(reached) allOk &= ok;  // a routine this run never reached is reported, not failed
    printf("difftest %-16s $%06X: %s  live %lu/%lu pass (%lu entries, %lu interrupted, %lu abandoned), fuzz %lu/%lu (%lu lost), paths %d/%d%s\n",
      r->name, r->entry, !reached ? "UNREACHED" : ok ? "PASS" : "FAIL", s->pass, s->samples, s->entries, s->interrupted, s->abandoned,
      s->fuzzPass, s->fuzzPass + s->fuzzFail, fuzzLost, seen, need, s->contractBroken ? ", ENTRY CONTRACT BROKEN" : "");
    if(s->replayRequested)
      printf("    replayed %lu/%lu interrupted entries from their entry state (%lu lost)\n", s->replayPass,
        s->replayPass + s->replayFail, replayLost);
    for(int c = 0; c < s->contractCount; c++) {
      Contract* k = &s->contracts[c];
      printf("    entry state: D=%04X DB=%02X %s %s%s\n", k->d, k->db, k->m8 ? "m8" : "m16", k->x8 ? "x8" : "x16", k->e ? " emu" : "");
    }
    printf("    %s; mismatches N%lu V%lu Z%lu C%lu\n", flagNote, s->flagMismatch[0], s->flagMismatch[1], s->flagMismatch[2], s->flagMismatch[3]);
    if(s->firstFailure[0]) printf("    first failure: %s\n", s->firstFailure);
    if(s->lagFail)
      printf("    %lu lagged sample(s) failed, set apart (harness-15; %lu passed without lag): %s\n", s->lagFail, s->cleanPass,
        s->firstLagFailure);
    if(s->fuzzApart + s->replayApart)
      printf("    %lu fuzz case(s) and %lu replay(s) ran a road on an unknown rounding (dsp4-01t), lost\n", s->fuzzApart,
        s->replayApart);
    if(s->apartFail + s->apartPass)
      printf("    %lu sample(s) ran a road on an unknown rounding or an unclamped bench chip (dsp4-01t/07b), set apart: %lu passed, %lu failed%s%s\n",
        s->apartFail + s->apartPass, s->apartPass, s->apartFail, s->apartFail ? ": " : "", s->firstApartFailure);
    if(s->hidden)
      printf("    %lu entries inside interrupt handlers a waiting sample recorded (not sampled)\n", s->hidden);
    if(s->foreignStack)
      printf("    %lu passing sample(s) waited through a switch to the other task's stack (left out of the stack window)\n", s->foreignStack);
    if(s->ppuLines) {
      printf("    PPU field writes on scanlines %d..%d, h %d..%d (live samples): %lu of %lu while drawing, BG modes", s->ppuLineMin,
        s->ppuLineMax, s->ppuDotMin, s->ppuDotMax, s->ppuDrawn, s->ppuWrites);
      for(int m = 0; m < 8; m++) if(s->ppuModes & (1u << m)) printf(" %d", m);
      printf(", HDMA to");
      bool any = false;
      for(int b = 0; b < 256; b++) if(s->ppuHdma[b >> 3] & (1u << (b & 7))) { printf(" $21%02X", b); any = true; }
      printf("%s; %lu sample(s) changed a field\n", any ? "" : " none", s->ppuSamplesChanged);
    }
    if(getenv("DIFFTEST_STARTS")) {  // dsp4-09q: every instruction start, in the order of the vis bits
      printf("    starts:");
      for(int k = 0; k < MAX_EXTENT; k++) if(s->starts[k]) printf(" %06X", (unsigned)(r->entry + k));
      printf("\n");
    }
    if(reached && seen < need) {  // which instruction starts no sample reached
      printf("    paths not reached:");
      const int most = getenv("DIFFTEST_ALL_PATHS") ? MAX_EXTENT : 8;  // (map-fw-9: all of them, on request)
      for(int k = 0, shown = 0; k < MAX_EXTENT && shown < most; k++)
        if(s->starts[k] && !s->visitedCmp[k]) { printf(" $%06X", (unsigned)(r->entry + k)); shown++; }
      printf("\n");
    }
    for(int f = 0; f < 4; f++) {
      bool live = s->live[f] > 0 || (s->watched < MIN_WATCHED && !(s->watched > 0 && s->straightDead[f] == s->watched));
      if(live && s->firstFlagFailure[f][0]) printf("    first live-flag failure: %s\n", s->firstFlagFailure[f]);
    }
    bool keptRow = false;
    for(int k = 0; k < keptCount; k++) {
      unsigned entry;
      if(sscanf(kept[k], "%x", &entry) == 1 && entry == r->entry) {
        if(out != NULL) fputs(kept[k], out);
        keptRow = true;
      }
    }
    if(out != NULL && !keptRow) {
      // harness-8: this movie's raw evidence, for tools/merge_verified.py to pool over the
      // movies: the returns watched, the flags seen read (before the MIN_WATCHED rule), the
      // flags with a compared mismatch, a hard failure (anything but the flag and path
      // rules), the cases compared, and the paths visited (one bit per instruction start,
      // in order, as hex)
      char readSet[5] = "", mismSet[5] = "", sdeadSet[5] = "", vis[MAX_EXTENT / 4 + 2] = "";
      for(int f = 0, nr = 0, nm = 0, nd = 0; f < 4; f++) {
        if(s->live[f] > 0) readSet[nr++] = flagNames[f];
        if(s->flagMismatch[f] > 0) mismSet[nm++] = flagNames[f];
        if(s->watched > 0 && s->straightDead[f] == s->watched) sdeadSet[nd++] = flagNames[f];  // (harness-17)
      }
      if(readSet[0] == '\0') strcpy(readSet, "-");
      if(mismSet[0] == '\0') strcpy(mismSet, "-");
      if(sdeadSet[0] == '\0') strcpy(sdeadSet, "-");
      {
        int bit = 0, nib = 0, at = 0;
        for(int k = 0; k < MAX_EXTENT; k++) {
          if(!s->starts[k]) continue;
          if(s->visitedCmp[k]) nib |= 8 >> bit;
          if(++bit == 4) { vis[at++] = "0123456789abcdef"[nib]; bit = nib = 0; }
        }
        if(bit) vis[at++] = "0123456789abcdef"[nib];
        if(at == 0) vis[at++] = '-';
        vis[at] = '\0';
      }
      const bool hard = s->fail > 0 || s->fuzzFail > 0 || fuzzLostOf(s) > 0 || s->replayFail > 0 ||
                        (s->replayRequested - (s->replayPass + s->replayFail + s->replayListApart)) > 0 || s->contractBroken;
      fprintf(out, "%06X %s %s %016llx %lu %lu %d/%d %s live-flags:%s replayed:%lu watched:%lu read:%s mism:%s hard:%d compared:%lu vis:%s lagfail:%lu cleanpass:%lu sdead:%s roadapart:%lu\n",
        r->entry, r->name, r->source, (unsigned long long)verificationHash(r->source), s->pass, s->fuzzPass, seen, need,
        status, liveFlags, s->replayPass, s->watched, readSet, mismSet, hard ? 1 : 0, s->pass + s->fuzzPass + s->replayPass, vis, s->lagFail, s->cleanPass, sdeadSet, s->apartFail);
    }
  }
  if(out != NULL) fclose(out);
  return allOk;
}
