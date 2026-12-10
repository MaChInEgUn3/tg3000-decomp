# Workflow — Top Gear 3000 disassembly + readable C

Operational minimum. `DECISIONS.md` has the scope and the reasoning; read it once.
Progress and the current to-do list live in claude-mem work state, list `tg3000`.

## Layout (target)

```
TG3000.sfc          your ROM (ignored by git; SHA-1 058aadf1...)
docs/               DECISIONS.md, WORKFLOW.md, notes
tools/bench/        reference runner: runs the ROM, traces, diffs the C (may emulate)
tools/              scripts: mapper, listing generator, checks
map/                code/data map produced from traces (committed)
asm/                generated disassembly (committed; must reassemble to the exact ROM)
src/                readable, portable C of the game logic
```

## Bench quick start

```
tools/bench/fetch.sh            # ext/ at pinned commits + DSP-4 patch (refuses to wipe edits)
tools/bench/export-patch.sh     # after editing ext/lakesnes-dinkc64: save edits into patches/
make -C tools/bench             # -> build/bench/bench
build/bench/bench TG3000.sfc 600 --dsp4-log dsp4.log
build/bench/bench TG3000.sfc 3600 --movie tools/bench/movies/start_taps.txt --dump /tmp/f --every 120
build/bench/bench TG3000.sfc 60000 --movie tools/bench/movies/autopilot_60k.txt --coverage traces/coverage.bin
build/bench/bench TG3000.sfc 60000 --movie tools/bench/movies/autopilot_60k.txt --dsp4-firmware ext/firmware/dsp4.rom --coverage traces/coverage.bin   # map-fw-1: the console's path (mode 1); about 45 min
build/bench/bench TG3000.sfc 60000 --movie tools/bench/movies/race1.txt --autopilot 8000 --record new.txt   # new autopilot run
build/bench/bench TG3000.sfc 7650 --movie tools/bench/movies/race1.txt --coverage /tmp/c.bin --explore 40 --explore-cands 6 --explore-known /tmp/known.bin --record new.txt   # coverage explorer (+ --explore-want ADDR, --explore-goal WRAMADR=VAL)
python3 -I tools/map.py && python3 -I tools/progress.py   # -> map/*.txt, README numbers
build/bench/bench TG3000.sfc 60000 --movie tools/bench/movies/autopilot_60k.txt --hdma-report /tmp/hdma.txt   # HDMA setup and writers, handlers, two-task screens
build/bench/bench TG3000.sfc 60000 --movie tools/bench/movies/autopilot_60k.txt --apu-report /tmp/apu.txt     # APU port traffic
build/bench/bench TG3000.sfc 3000 --movie tools/bench/movies/autopilot_60k.txt --voice-report /tmp/voices.txt  # every S-DSP write, by voice and name (the driver's output)
build/bench/bench TG3000.sfc 60000 --movie tools/bench/movies/autopilot_60k.txt --dsp4-report /tmp/d4.txt    # DSP-4 commands by site, bytes per run
build/bench/bench TG3000.sfc 9000 --movie tools/bench/movies/vs_race.txt --dsp4-firmware ext/firmware/dsp4.rom   # the DSP-4 run from its firmware (needs tools/refbench/fetch.sh)
make -C tools/bench probe && build/bench/dsp4_probe ext/firmware/dsp4.rom 50000 32768   # src/dsp4.c's $11/$0A/$03 against the firmware on chosen inputs
make -C tools/bench probe && python3 -I tools/dsp4_road_check.py   # src/dsp4.c's road ($01) against the firmware: 6,000 random runs and race1's tape
build/bench/dsp4_replay ext/firmware/dsp4.rom /tmp/t.bin   # a refbench --dsp4-tape replayed into the firmware: whole, per $09 stream, per frame
build/bench/bench TG3000.sfc 9450 --movie tools/bench/movies/race1.txt --dsp4-firmware ext/firmware/dsp4.rom --dsp4-tape-out /tmp/r1.tape && python3 -I tools/dsp4_09_deps.py /tmp/r1.tape   # what the sprite stream $09 needs from its frame (dsp4_tape_run)
build/bench/bench TG3000.sfc 9450 --movie tools/bench/movies/race1.txt --dsp4-firmware ext/firmware/dsp4.rom --dsp4-tape-out /tmp/r.tape && python3 -I tools/dsp4_sites.py > /tmp/sites.txt && build/bench/dsp4_compare /tmp/r.tape /tmp/sites.txt   # src/dsp4.c's chip against the firmware, per command
make -C tools/bench probe && python3 -I tools/dsp4_09_pairs.py /tmp/fw.tape 53   # the sprite budget on chosen lists: shift test, probe table (firmware and src/dsp4.c)
python3 -I tools/dsp4_0f.py /tmp/fw60k.tape   # mode 1's $0F/$10 off a firmware tape: grammar, src/dsp4.c's $01/$07 on them, the exchanges
build/bench/bench TG3000.sfc 19500 --movie tools/bench/movies/demo_mode1.txt --dsp4-firmware ext/firmware/dsp4.rom --first-pc 82:89B5   # mode 1 (the title demo left alone), where an instruction first runs
build/bench/bench TG3000.sfc 6500 --movie tools/bench/movies/two_players.txt --pc-count 80:C2BB /tmp/p.txt   # each time an instruction runs: step, frame, D
python3 -I tools/password_encode.py track=0x2E parts=3   # a password the game accepts (two-race-58): track, money, parts, mode
build/bench/bench TG3000.sfc 34000 --movie tools/bench/movies/ending.txt --dsp4-firmware ext/firmware/dsp4.rom --first-pc 8A:D017   # the game's ending (step 26902; credits, out at 33236)
python3 -I tools/menu_passes_check.py   # the championship menu's pace in the C against the original's (port request Y)
python3 -I tools/holes_census.py   # the rows' holes that real play runs (traces/coverage.bin) and no gate movie does
python3 -I tools/holes_audit.py D   # the holes a compared sample runs, from every gate job's logs run with DIFFTEST_NO_HOLES=1 DIFFTEST_ALL_PATHS=1 (its docstring: how)
python3 -I tools/road_lists_scan.py TG3000.sfc   # whether any track's row inside its lap needs a row list's second pair (road_rows_build's hole, jp-22)
build/refbench/refbench TG3000.sfc "traces/tas/unpacked/Input Log.txt" --firmware ext/firmware/dsp4.rom --bizhawk --first-pc 85:B75D   # the TAS frame where an instruction first runs (it stops there)
DIFFTEST_ALL_PATHS=1 build/bench/bench ... --difftest /tmp/r.txt --difftest-only NAME   # every path a row's compared samples did not reach
build/bench/bench TG3000.sfc 19540 --movie tools/bench/movies/demo_mode1.txt --dsp4-firmware ext/firmware/dsp4.rom --difftest /tmp/r.txt --fuzz 500 --fuzz-base-at 19470   # the fuzz cases' base taken at a step, not at the run's end
tools/bench/selftest.sh         # determinism + fresh-process save/load + race reached + all rows (sharded); SELFTEST_DIFFTEST=0 skips the rows
python3 -I tools/listing.py && tools/build_asm.sh   # asm/ -> exact ROM (SHA-1 + code-from-text proof)
tools/refbench/fetch.sh && make -C tools/refbench    # TAS reference: bsnes from BizHawk 1.9.4
tools/fetch_tas.sh                 # the reference TAS into traces/tas/ (not committed)
build/refbench/refbench TG3000.sfc "traces/tas/unpacked/Input Log.txt" --firmware ext/firmware/dsp4.rom --bizhawk --tail 30000 --coverage traces/coverage.bin   # --tail: idle frames after the log, into the game's ending (two-race-57)
build/refbench/refbench TG3000.sfc "traces/tas/unpacked/Input Log.txt" --firmware ext/firmware/dsp4.rom --bizhawk --dsp4-mul /tmp/mul.txt   # src/dsp4.c vs the chip
build/refbench/refbench TG3000.sfc "traces/tas/unpacked/Input Log.txt" --firmware ext/firmware/dsp4.rom --bizhawk --dsp4-catalogue /tmp/cat.txt   # commands + clean-room shadow
build/refbench/refbench TG3000.sfc "traces/tas/unpacked/Input Log.txt" --firmware ext/firmware/dsp4.rom --bizhawk --frames 50000 --dsp4-cmdlog 0A /tmp/0a.txt   # one command's runs (in, out); checked against src/dsp4.c
build/refbench/refbench TG3000.sfc "traces/tas/unpacked/Input Log.txt" --firmware ext/firmware/dsp4.rom --bizhawk --frames 20000 --dsp4-tape /tmp/t.bin 0 && python3 -I tools/dsp4_tape.py /tmp/t.bin   # every DSP-4 data byte in order; the $09 streams measured
```

Movies drive the first pad; a line `<step> 2:<buttons>` drives the second (two-race-1), and
`<step> RESET` presses the console's reset button (two-race-71: WRAM kept; `reset.txt`).
`--vram-dma FILE` logs every general DMA to VRAM (step, PC, source, size, VRAM address; port request AL), and CPU VMDATA words written while the screen is drawn, which the console drops; two-race-93).
Other releases (jp-1, jp-2): `python3 -I tools/variant_map.py TG3000.sfc TG3000_JP.sfc --out map/jp_map.txt`
(and `TG3000_EU.sfc` -> `map/eu_map.txt`; `--constants FILE` lists the code operands that differ) maps each
USA place into the release; `build/bench/bench TG3000_JP.sfc 9450 --movie tools/bench/movies/race1.txt
--variant-map map/jp_map.txt --difftest /tmp/jp.txt` runs the difftest there (results to a scratch file:
never `map/verified.txt`). The bench refuses a map made for another ROM. The C reads every ROM place its
code names through `tg3000_rom()` (identity on the USA ROM), and a code address read back from work RAM
or a jump table through `tg3000_rom_us()` / `code_us()`.
The full run on a release (jp-6): `TG3000_ROM=TG3000_JP.sfc TG3000_VARIANT_MAP=map/jp_map.txt
TG3000_VERIFIED=map/verified_jp.txt tools/verify_all.sh` (`TG3000_KEEP=DIR` keeps the slices' logs).
A release's own movies live in `tools/bench/movies/jp/` (and `eu/`): there `verify_all.sh` and
`rerun_hidden.py` take `jp/NAME.txt` in place of `NAME.txt` (jp-8: the Japanese menus differ).
`--pal` runs the bench as a 50 Hz console (two-race-72; gate job `pal`: `demo_mode1.txt` with the firmware).
`build/bench/bench TG3000.sfc 16000 --movie tools/bench/movies/two_race.txt --dsp4-firmware ext/firmware/dsp4.rom --coverage traces/coverage.bin` adds the two-player race to the map.
`tools/bench/movies/race1_demos.txt` (two-race-16) is race1 left alone into the title's demos, to mode 1 on its second track (gate job `r1d`, on the firmware).
Frame dumps are game assets: write them outside the repo (they are also ignored).
The bench draws the picture only for `--dump` (or `--render`); without it, emulation runs
about three times faster and gives the same per-frame WRAM hashes.

## Phases

1. **Bench.** Embeddable core (licence verified, working SPC700) + DSP-4 mapped at
   the addresses the ROM itself uses. Boot headless, dump PNGs and look at them.
   Prove determinism: same input movie → same per-frame WRAM hash, twice.
   The server is headless and nobody plays by hand, so coverage comes from an
   automated driver: it reads game state from WRAM (menu cursor, game mode, car
   position/speed) to navigate menus and drive races, and a coverage-guided explorer
   tries input variations from save states, keeping whatever executes new code.
2. **Map.** Log every executed PC with its M/X/E/DB/D state; classify every ROM byte
   as code / data / unknown. Statically discovered but never-executed code is
   marked unverified.
3. **Listing.** Generate the disassembly from the map, with labels; it must
   assemble back to the exact ROM (SHA-1 check).
4. **C.** `python3 -I tools/roots.py` ranks what to port next (needs `map/census.txt`:
   `bench ... --census map/census.txt` over the 60k movie); `python3 -I tools/portable.py`
   lists what the listing says is portable now. Port leaf routines first; each must pass the per-routine differential test:
   write the C in `src/`, name it in `map/symbols.txt`, register it with an adapter in
   `tools/bench/routines.c`, then run
   `build/bench/bench TG3000.sfc 9450 --movie tools/bench/movies/race1.txt --difftest map/verified.txt --fuzz 500`
   (and other movies until it is reached) and `python3 -I tools/progress.py`.
   To iterate on a few rows, add `--difftest-only name1,name2` (a scratch results file:
   live counts differ when another row no longer owns the interrupts). Entries an
   interrupt lands in are run again from their entry state in the fuzz phase
   (`replayed N/M`, counted apart from live samples).
   Before committing, verify one of two ways:
   - `tools/verify_new.sh name1,name2` when the unit only adds lines to `src/` and
     `tools/bench/` (new routines, rows and adapters) and does not touch `difftest.c` or
     `platform_bench.c`. It verifies the new rows over the 60k, shop, shop-buy, password, INFODATA, the shop's list 9 (`shop_infrared`), the two-player championship (`two_players`), the race after buying Infra-Red (`infra_race`, with `--dsp4-firmware`), 1 PLAYER SPLIT after Infra-Red (`split_infra`, with `--dsp4-firmware`), menu, options, VS race (with `--dsp4-firmware`), demo race and mode 1 (`demo_mode1`, on the firmware) movies (about 10
     minutes) and merges them into `map/verified.txt`; the other rows keep their last
     result. `tools/bench/selftest.sh` still runs every routine the short movie reaches.
     It refuses a new waiting row (`waitsForInterrupts`): such a row can enclose older rows'
     samples, so it needs the full run.
   - `tools/verify_all.sh` otherwise. It re-verifies every routine from the full autopilot
     movie (in parallel slices: `TG3000_SHARDS`, default 5, plus two each for the explored movies,
     run from a queue of at most `TG3000_JOBS` at once, the longest first), and checks that every negative row (deliberately wrong
     C) fails over that movie too.

   Both scripts judge each routine on the evidence pooled over the movies
   (`tools/merge_verified.py`, harness-8). A hard failure on any movie fails it, while the
   100-return flag rule, the live flags and the paths count over all movies together.

   `verify_all.sh` first records `race1` with the firmware chip and runs
   `tools/dsp4_road_check.py` on it (about 30 s): the bench answers the road commands with
   `src/dsp4.c` (dsp4-route-1), so only the firmware can judge them. A difference stops the run.

   `progress.py --check` (and CI) accepts an older row only while the code changed by
   additions alone since its run, and only for 5 commits. It also refuses when the last
   full run (the `# full run:` line `verify_all.sh` writes into `map/verified.txt`) is
   more than 5 commits back, or when anything in `src/` or `tools/bench/` changed since by
   more than additions. `verify_new.sh` refuses up front in that case.
   `tools/test_carry.sh` tests the rule without the ROM.
   It also refuses a verified row that goes missing, unless `map/symbols.txt` marks that
   routine "folded into NAME" and the row NAME is verified (dsp4-08g).

## Metrics

- Phase 2–3: bytes classified (code / data / unknown).
- Phase 4: routines passing the differential test / routines discovered.

## Rules

- One unit of work at a time, each with its own check.
- Anything that is the owner's call (licence, scope, commits): stop and ask.
- One local commit per finished unit, gated on its check with `&&`
  (`check && git commit`), never on reading output. Stage paths explicitly.
- The repo is public (github.com/MaChInEgUn3/tg3000-decomp): push each unit's commit
  and check the CI run. Before every commit: `git status --short`, no assets, no
  personal data, and `python3 -I tools/progress.py` if the numbers moved.
