#!/bin/sh
# Re-run the differential test for every registered routine over the full autopilot movie
# (which starts with race1.txt), over the explored movies (shop, buy, password, menus) and the
# INFODATA movie, and
# rewrite map/verified.txt from scratch (tools/merge_verified.py joins them). Needs the ROM.
# Run it whenever src/, tools/bench/routines.c or tools/bench/difftest.c changes; CI
# (progress.py --check) rejects verified rows whose inputs changed.
#
# Each movie's rows run as parallel slices (bench --difftest-shard K/N, contiguous, so
# the joined results keep the registry's order): TG3000_SHARDS slices of the 60k movie
# (default 5), two each of the shop, shop-buy and password movies and one of the INFODATA
# movie, beside the negative rows, and one each of the other check movies (the port's shop_infrared and
# two_players, the race after buying Infra-Red on the firmware, the two-player race over mode 1's
# race rows, menu, options, VS, demo, mode 1).
# A slice still runs its
# whole movie; a waiting row nested in another one's sample is sampled when the outer row
# is in another slice, so live counts can differ from a single run. A row that fails after
# the merge because a waiting row in its slice hid entries from it runs again alone over
# that movie (tools/rerun_hidden.py, harness-24).
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root"
make -s -C tools/bench >/dev/null
rom="${TG3000_ROM:-TG3000.sfc}"
# jp-6: another release (TG3000_ROM=TG3000_JP.sfc TG3000_VARIANT_MAP=map/jp_map.txt
# TG3000_VERIFIED=map/verified_jp.txt): every bench run takes the map, the results go to their own
# file, and the full-run mark and the README numbers (the USA's) are left alone
variant="${TG3000_VARIANT_MAP:-}"
release=""  # jp-8: map/jp_map.txt -> jp (its movies' folder)
[ -z "$variant" ] || release=$(basename "$variant" _map.txt)
movie_file() {  # NAME -> its file: the release's own (tools/bench/movies/jp/NAME.txt) when there is one
  if [ -n "$release" ] && [ -e "tools/bench/movies/$release/$1.txt" ]; then echo "tools/bench/movies/$release/$1.txt"
  else echo "tools/bench/movies/$1.txt"; fi
}
verified="${TG3000_VERIFIED:-map/verified.txt}"
shards="${TG3000_SHARDS:-5}"
shopshards=2
buyshards=2
pwshards=2
tmp=$(mktemp -d)
# jp-6: TG3000_KEEP=DIR keeps every slice's log and results there (a crash's reason included)
trap 'if [ -n "${TG3000_KEEP:-}" ]; then mkdir -p "$TG3000_KEEP" && cp "$tmp"/*.log "$tmp"/*.txt "$TG3000_KEEP"/ 2>/dev/null; fi; rm -rf "$tmp"' EXIT
status=0
shopframes=$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file explore_shop)")
buyframes=$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file explore_buy)")
pwframes=$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file explore_pw)")
infoframes=$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file code_infodata)")
irframes=$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file shop_infrared)")  # (port-req-R)
twoframes=$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file two_players)")  # (port-req-S)
irraceframes=$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file infra_race)")  # (port-req-U)
tworaceframes=$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file two_race)")  # (two-race-1)
twoshopframes=$(sed -n 's/.*shop part (two-race-2): the first \([0-9]*\) steps.*/\1/p' "$(movie_file two_race)")
splitframes=$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file split_infra)")  # (two-race-13)
demoframes=$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file demo_race)")
mode1frames=$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file demo_mode1)")
mode1base=$(sed -n 's/.*fuzz base at step \([0-9]*\).*/\1/p' "$(movie_file demo_mode1)")  # (map-fw-31)
r1dframes=$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file race1_demos)")  # (two-race-16)
endframes=$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file ending)")  # (two-race-61)
# two-race-61: the rows only ending.txt reaches (the game's ending, src/ending.c)
endrows=ending_column_draw,ending_sprites_place,ending_bg1_scroll,ending_bg1_scroll_2,ending_bg1_scroll_clear,ending_shift_right,rng_next_8a_3,ending_text_at,ending_text_box,ending_blink,wait_frames_long_2,ending_rows_shift,ending_text_column_a,ending_text_column_b,ending_sprites_xy,ending_stars_move,ending_screen_setup,ending_text_char,ending_rows_init,ending_rows_rotate,ending_ship_setup,ending_block_draw,ending_state_step,ending_difficulty,ending_palette_upload,ending_scene2_setup,ending_stars_init,ending_text_put,ending_text_line,ending_hdma_setup,ending_frame_a,ending_frame_b,ending_frame_c,nmi_target_80FCAD,nmi_target_80FCCB,nmi_target_80FCE9,ending_script_choose,ending_scene1,ending_scene2,ending_graphics_load,ending_credits,ending_text_step,sound_load_waiting
r1dbase=$(sed -n 's/.*fuzz base at step \([0-9]*\).*/\1/p' "$(movie_file race1_demos)")
tqframes=$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file two_quit)")  # (two-race-32)
menuframes=$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file explore_menu)")
optframes=$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file explore_options)")
vsframes=$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file vs_race)")
# the VS race runs only with the DSP-4 run from its firmware (harness-27, the owner's file)
firmware="${TG3000_DSP4_FIRMWARE:-ext/firmware/dsp4.rom}"
# dsp4-check-1: since dsp4-route-1 the bench answers the road commands ($01, $07, $08) with
# src/dsp4.c, so the slices below compare that C with itself there. The firmware judges it
# first: race1 recorded with the firmware chip, then tools/dsp4_road_check.py (random runs on
# both, and the tape's runs against the native C). A difference stops the run.
make -s -C tools/bench probe >/dev/null
build/bench/bench "$rom" 9450 --movie tools/bench/movies/race1.txt --dsp4-firmware "$firmware" \
  --dsp4-tape-out "$tmp/race1.tape" >/dev/null 2>&1
if ! python3 -I tools/dsp4_road_check.py 2000 "$tmp/race1.tape" > "$tmp/roadcheck.txt" 2>&1; then
  cat "$tmp/roadcheck.txt" >&2
  echo "verify_all: src/dsp4.c's roads differ from the firmware (tools/dsp4_road_check.py)" >&2
  exit 1
fi
# port request Y: the championship menu's passes a frame in the C against the original's
# (the bench runs the original's loop, never the C's: this compares the C's fixed pace with it)
if ! python3 -I tools/menu_passes_check.py > "$tmp/menupasses.txt" 2>&1; then
  cat "$tmp/menupasses.txt" >&2
  echo "verify_all: the menu's pace in src/misc.c is off the original's (tools/menu_passes_check.py)" >&2
  exit 1
fi
vsfuzzskip=vs_screen_frame,player_car_frame,car_sprite_head,vs_cars_frame
pwfuzzskip=car_sprite_head  # (dsp4-11a: the password movie's last RAM)
# The slices run from a queue, at most TG3000_JOBS at once (default: the cores), the longest first
# (by their measured CPU: verify-speed-1), instead of all at once: the same slices and checks, less
# time lost to more processes than cores. A slice that crashes (a status other than 0 and 4)
# skips the slices not yet started.
jobs="${TG3000_JOBS:-$(nproc 2>/dev/null || echo 8)}"
: > "$tmp/queue"
job() {  # name, then the bench's arguments (its output to $tmp/name.log, its status to $tmp/name.st)
  jn=$1  # (not `name`: sh has no local variables, and the composed rows' loop uses it)
  shift
  {
    echo "if [ -e '$tmp/crashed' ]; then echo 99 > '$tmp/$jn.st'; exit 0; fi"
    echo "t0=\$(date +%s)"
    printf 'build/bench/bench'
    for a in "$@"; do
      # jp-8: a release's own movie (tools/bench/movies/jp/NAME.txt) replaces NAME.txt (its step
      # counts read from it above, through movie_file)
      case "$a" in tools/bench/movies/*.txt) a=$(movie_file "$(basename "$a" .txt)");; esac
      printf " '%s'" "$a"
    done
    [ -z "$variant" ] || printf " --variant-map '%s'" "$variant"
    echo " > '$tmp/$jn.log' 2>&1"
    echo "s=\$?; echo \$s > '$tmp/$jn.st'; echo \$((\$(date +%s) - t0)) > '$tmp/$jn.time'"
    echo "if [ \$s -ne 0 ] && [ \$s -ne 4 ] && [ '$jn' != neg ]; then : > '$tmp/crashed'; fi"
  } > "$tmp/$jn.sh"
  echo "$tmp/$jn.sh" >> "$tmp/queue"
}
main() { job "main$1" "$rom" 60000 --movie tools/bench/movies/autopilot_60k.txt --difftest-shard "$1/$shards" \
  --difftest "$tmp/main$1.txt" --fuzz 500; }
# (the queue's order is set below, the longest first)
k=$((shards - 1))
while [ $k -ge $((shards - 2)) ] && [ $k -ge 0 ]; do main $k; k=$((k - 1)); done
job buy1 "$rom" "$buyframes" --movie tools/bench/movies/explore_buy.txt --difftest-shard "1/$buyshards" \
  --difftest "$tmp/buy1.txt" --fuzz 500
job pw1 "$rom" "$pwframes" --movie tools/bench/movies/explore_pw.txt --difftest-shard "1/$pwshards" \
  --fuzz-skip "$pwfuzzskip" --difftest "$tmp/pw1.txt" --fuzz 500
# the INFODATA movie (explore-4): short, one slice
job info "$rom" "$infoframes" --movie tools/bench/movies/code_infodata.txt --difftest "$tmp/info.txt" --fuzz 500
# port-req-R: the port's movie to the shop's list 9 (Infra-Red), bought
job infra "$rom" "$irframes" --movie tools/bench/movies/shop_infrared.txt --difftest "$tmp/infra.txt" --fuzz 500
# port-req-S: the port's movie to the two-player championship's menu (task 2 on D = $0200)
job two "$rom" "$twoframes" --movie tools/bench/movies/two_players.txt --difftest "$tmp/two.txt" --fuzz 500
# the title's demo race (port-trap-1): a four-player VS race, so the firmware DSP-4 and the VS
# race's skips; also vs_sprites_view1, whose fuzz from the demo's last state makes the C read
# $86:7CE6, below bank $86's ROM (its fuzz runs in the VS movie)
job demo "$rom" "$demoframes" --movie tools/bench/movies/demo_race.txt --dsp4-firmware "$firmware" \
  --fuzz-skip "$vsfuzzskip,vs_sprites_view1" --difftest "$tmp/demo.txt" --fuzz 500
# map-fw-3: mode 1, the title demo left alone (demo_mode1.txt), on the firmware DSP-4 (the bench's
# own chip never gets there), with the demo's skips
job mode1 "$rom" "$mode1frames" --movie tools/bench/movies/demo_mode1.txt --dsp4-firmware "$firmware" \
  --fuzz-skip "$vsfuzzskip,vs_sprites_view1" --difftest "$tmp/mode1.txt" --fuzz 500 --fuzz-base-at "$mode1base"
# two-race-16 (port request AB): race1, then the title's demos left alone, to mode 1 on another
# track (its negative curve and player 2's road shift by place), every row, fuzzed from inside mode 1
job r1d "$rom" "$r1dframes" --movie tools/bench/movies/race1_demos.txt --dsp4-firmware "$firmware" \
  --fuzz-skip "$vsfuzzskip,vs_sprites_view1" --difftest "$tmp/r1d.txt" --fuzz 500 --fuzz-base-at "$r1dbase"
# jp-16: a release's own way into the title's mode 1 demo (tools/bench/movies/jp/title_mode1.txt), when it
# has one: only the rows nothing else of that release reaches there. Every row would lose fuzz cases: the
# demo abandons samples (mode1_road_rows_build_call, road_rows_build_call), which the other movies keep.
relfiles=""
if [ -n "$release" ] && [ -e "tools/bench/movies/$release/title_mode1.txt" ]; then
  tm1="tools/bench/movies/$release/title_mode1.txt"
  job tm1 "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$tm1")" --movie "$tm1" --dsp4-firmware "$firmware" \
    --fuzz-skip "$vsfuzzskip,vs_sprites_view1" \
    --difftest-only track_event_20c7,track_event_2107,track_event_place_only,track_event2_20c7,track_event2_2107,track_event2_place_only,car_object_stop,mode1_road_shift_settle2,mode1_view1_sprites,mode1_road_project_view1,mode1_road_project_view2,mode1_first_frame,mode1_view_scrolls,race_cars_frame,sprite_bar_put,nmi_mode1_full,mode1_road_rows_view2 \
    --difftest "$tmp/tm1.txt" --fuzz 500 --fuzz-base-at "$(sed -n 's/.*fuzz base at step \([0-9]*\).*/\1/p' "$tm1")"
  relfiles="$tmp/tm1.txt"
fi
# jp-20: a release's own tour of the shop (tools/bench/movies/eu/shop_tour.txt), when it has one: every row, beside
# explore_pw.txt, whose explorer inputs desync there but still reach paths the tour does not
if [ -n "$release" ] && [ -e "tools/bench/movies/$release/shop_tour.txt" ]; then
  tour="tools/bench/movies/$release/shop_tour.txt"
  job tour "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$tour")" --movie "$tour" \
    --fuzz-skip "$pwfuzzskip" --difftest "$tmp/tour.txt" --fuzz 500
  relfiles="$relfiles $tmp/tour.txt"
fi
# jp-20: a release's own way to track 17's negative minimap flag (tools/bench/movies/eu/minimap_track17.txt), when it
# has one: minimap_car only (race_track17.txt stays for t17 and t17o: on EU it still reaches more of object_sprites_stream)
if [ -n "$release" ] && [ -e "tools/bench/movies/$release/minimap_track17.txt" ]; then
  t17r="tools/bench/movies/$release/minimap_track17.txt"
  job t17r "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$t17r")" --movie "$t17r" --dsp4-firmware "$firmware" \
    --difftest-only minimap_car --difftest "$tmp/t17r.txt" --fuzz 0
  relfiles="$relfiles $tmp/t17r.txt"
fi
# jp-25: a release's shop with too little money (tools/bench/movies/jp/shop_poor.txt), when it has one: the buy
# lists' refusals (shop_buy_list4's Armor on JP: every part is affordable with the other movies' money)
if [ -n "$release" ] && [ -e "tools/bench/movies/$release/shop_poor.txt" ]; then
  poor="tools/bench/movies/$release/shop_poor.txt"
  job poor "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$poor")" --movie "$poor" \
    --difftest-only shop_buy_list1,shop_buy_list2,shop_buy_list3,shop_buy_list4,shop_buy_list5,shop_item_affordable \
    --difftest "$tmp/poor.txt" --fuzz 0
  relfiles="$relfiles $tmp/poor.txt"
fi
# jp-26: a release's own short movies for a few rows each (JOB:MOVIE:firmware y/n:ROWS), when it has them: eu/tour_race
# (the race after the shop tour, driven on: object_sprite_shadowed), eu/ticker_win and eu/ticker_unplaced (the results
# ticker after a win and after a place out of the first ten: ticker_screen_show), no fuzz
for extra in tourr:tour_race:y:object_sprite_shadowed twin:ticker_win:n:ticker_screen_show tunpl:ticker_unplaced:n:ticker_screen_show; do
  xj=$(echo "$extra" | cut -d: -f1); xm=$(echo "$extra" | cut -d: -f2); xf=$(echo "$extra" | cut -d: -f3); xr=$(echo "$extra" | cut -d: -f4)
  [ -n "$release" ] && [ -e "tools/bench/movies/$release/$xm.txt" ] || continue
  xmov="tools/bench/movies/$release/$xm.txt"
  if [ "$xf" = y ]; then
    job "$xj" "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$xmov")" --movie "$xmov" --dsp4-firmware "$firmware" \
      --difftest-only "$xr" --difftest "$tmp/$xj.txt" --fuzz 0
  else
    job "$xj" "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$xmov")" --movie "$xmov" \
      --difftest-only "$xr" --difftest "$tmp/$xj.txt" --fuzz 0
  fi
  relfiles="$relfiles $tmp/$xj.txt"
done
# two-race-32: two_race to the pause, then pad 2's L and R: mode 1's pause quits ($82:8EFC); its rows only
job tquit "$rom" "$tqframes" --movie tools/bench/movies/two_quit.txt --dsp4-firmware "$firmware" \
  --difftest-only mode1_pause,mode1_frame_rest,mode1_frame_rest2,mode1_end --difftest "$tmp/tquit.txt" --fuzz 0
# port request AG: the VS race paused, resumed, paused and quit with L and R ($82:9657); its rows only
job vsp "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file vs_pause)")" \
  --movie tools/bench/movies/vs_pause.txt --dsp4-firmware "$firmware" --difftest-only vs_race_frame_tail,vs_race_end \
  --difftest "$tmp/vsp.txt" --fuzz 0
# two-race-33: race1 to the first race, then Start and L and R: race_pause's quit ($82:88D8); its rows only
job end "$rom" "$endframes" --movie tools/bench/movies/ending.txt --dsp4-firmware "$firmware" \
  --difftest-only "$endrows" --difftest "$tmp/end.txt" --fuzz 500  # (two-race-61: the ending, on the firmware)
job endh "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file ending_hard)")" \
  --movie tools/bench/movies/ending_hard.txt --dsp4-firmware "$firmware" --difftest-only ending_scene2,nmi_target_80FCE9 \
  --difftest "$tmp/endh.txt" --fuzz 0  # (two-race-76: the hard level's ending)
job lost "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file race_lost)")" \
  --movie tools/bench/movies/race_lost.txt --difftest-only qualify_failed_screen --difftest "$tmp/lost.txt" --fuzz 0  # (two-race-69)
job cred "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file credits)")" \
  --movie tools/bench/movies/credits.txt --difftest-only game_credits,sound_load_waiting,password_code_credits --difftest "$tmp/cred.txt" --fuzz 0  # (two-race-70)
job rst "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file reset)")" \
  --movie tools/bench/movies/reset.txt --difftest-only top_volumes_reset,save_data_check --difftest "$tmp/rst.txt" --fuzz 0  # (two-race-71)
# two-race-72: mode 1 on a 50 Hz console (--pal): its NMI's $2600 budget ($85:8B54), the sound flag
job pal "$rom" "$mode1frames" --movie tools/bench/movies/demo_mode1.txt --dsp4-firmware "$firmware" --pal \
  --difftest-only nmi_mode1_full,sound_send_message --difftest "$tmp/pal.txt" --fuzz 0
job ring "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file shop_ring)")" \
  --movie tools/bench/movies/shop_ring.txt --difftest-only shop_item_view_f2,shop_ring4,shop_item_view_f,shop_ring,shop_ring_piece_front,shop_ring_piece_back,shop_item_dispatch_view,shop_item_text,shop_item_picture,shop_item_slide_list,shop_item_up,shop_item_down,shop_item_slide_row,shop_item_icon_0,shop_item_view_g,shop_item_panel_0,shop_item_affordable,shop_item_show_icon,shop_item_icon_settle --difftest "$tmp/ring.txt" --fuzz 500  # (two-race-73; jp-11, jp-12: the item rows, from jp/shop_ring.txt's item changes, its Paintshop and its buying)
# jp-12: the buying rows over the same movie, apart: a waiting row inside another's sample is not sampled
# (one interrupt recorder at a time), so with them shop_item_affordable and shop_item_show_icon get none
job ringb "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file shop_ring)")" \
  --movie tools/bench/movies/shop_ring.txt --difftest-only shop_buy_list1,shop_buy_list2,shop_buy_list3,shop_buy_list4,shop_buy_list5 --difftest "$tmp/ringb.txt" --fuzz 0
# jp-12: shop_item_screen over the same movie, alone (its sample, the whole visit, would hold the recorder
# from the rows above): on JP its other paths come from the shop-buy movie (merged)
job rings "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file shop_ring)")" \
  --movie tools/bench/movies/shop_ring.txt --difftest-only shop_item_screen --difftest "$tmp/rings.txt" --fuzz 0
# jp-12: shop_item_affordable over the shop-buy movie, alone: its "too dear" way (the money of the shop after the
# first race), where a buying row's or shop_item_screen's sample would hold the interrupt recorder
job buya "$rom" "$buyframes" --movie tools/bench/movies/explore_buy.txt --difftest-only shop_item_affordable \
  --difftest "$tmp/buya.txt" --fuzz 500
job boost "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file shop_boost)")" \
  --movie tools/bench/movies/shop_boost.txt --difftest-only shop_buy_list5 --difftest "$tmp/boost.txt" --fuzz 0  # (two-race-74)
job l7 "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file shop_list7)")" \
  --movie tools/bench/movies/shop_list7.txt --difftest-only shop_buy_list7 --difftest "$tmp/l7.txt" --fuzz 0  # (two-race-75)
job pdel "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file password_del)")" \
  --movie tools/bench/movies/password_del.txt --difftest-only password_delete --difftest "$tmp/pdel.txt" --fuzz 0  # (two-race-75)
job rsub "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file race_subrat)")" \
  --movie tools/bench/movies/race_subrat.txt --difftest-only race_load --difftest "$tmp/rsub.txt" --fuzz 10  # (two-race-78)
job msub "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file split_subrat)")" \
  --movie tools/bench/movies/split_subrat.txt --dsp4-firmware "$firmware" --difftest-only mode1_load \
  --difftest "$tmp/msub.txt" --fuzz 10  # (two-race-78)
job t17 "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file race_track17)")" \
  --movie tools/bench/movies/race_track17.txt --dsp4-firmware "$firmware" --difftest-only minimap_car,road_rows_stream \
  --difftest "$tmp/t17.txt" --fuzz 0  # (two-race-80)
job iskip "$rom" 1200 --movie tools/bench/movies/intro_skip.txt --difftest-only intro_screen_show \
  --difftest "$tmp/iskip.txt" --fuzz 0  # (two-race-85)
job t17o "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file race_track17)")" \
  --movie tools/bench/movies/race_track17.txt --dsp4-firmware "$firmware" --difftest-only object_sprites_stream \
  --difftest "$tmp/t17o.txt" --fuzz 10  # (two-race-95: its replays)
job rquit "$rom" "$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file race_quit)")" \
  --movie tools/bench/movies/race_quit.txt --difftest-only race_pause,race_frame_rest,race_end --difftest "$tmp/rquit.txt" --fuzz 0
# the VS race's movie (verify-vs): the firmware DSP-4; its last state is a race, which is no
# base for the VS screen's frame's fuzz (harness-28: skipped there)
job vs "$rom" "$vsframes" --movie tools/bench/movies/vs_race.txt --dsp4-firmware "$firmware" \
  --fuzz-skip "$vsfuzzskip" --difftest "$tmp/vs.txt" --fuzz 500
# port-req-U: the race after buying Infra-Red (the colour roads $0F/$10), on the firmware DSP-4
job irace "$rom" "$irraceframes" --movie tools/bench/movies/infra_race.txt --dsp4-firmware "$firmware" \
  --fuzz-skip "$vsfuzzskip,vs_sprites_view1" --difftest "$tmp/irace.txt" --fuzz 500
# two-race-13: 1 PLAYER SPLIT after Infra-Red, mode 1's colour roads, every row on the firmware (the
# shop's item view's fuzz cases need a shop to start from: its fuzz runs on the shop movies)
job sinfra "$rom" "$splitframes" --movie tools/bench/movies/split_infra.txt --dsp4-firmware "$firmware" \
  --fuzz-skip "$vsfuzzskip,vs_sprites_view1,shop_item_dispatch_view" --difftest "$tmp/sinfra.txt" --fuzz 500
# two-race-2: the same movie's two-player shop (task 2 on D = $0200), every row, up to the race
job tshop "$rom" "$twoshopframes" --movie tools/bench/movies/two_race.txt --dsp4-firmware "$firmware" \
  --fuzz-skip "$vsfuzzskip,vs_sprites_view1" --difftest "$tmp/tshop.txt" --fuzz 500
# two-race-1: the two-player race, the second player by hand (pad 2), on the firmware. For now only
# mode 1's race rows (in a run of every row, some row keeps a sample open from before the race and the
# race's rows take none: to be found; the shop part runs every row above, job tshop)
job trace "$rom" "$tworaceframes" --movie tools/bench/movies/two_race.txt --dsp4-firmware "$firmware" \
  --difftest-only player_frame_setup,mode1_player2_frame_setup,nmi_mode1_full,mode1_frame_rest,mode1_load,mode1_sound,mode1_cars_frame,mode1_hud_draw,irq_mode1_band,irq_mode1_band2,shake_step2,mode1_view2_sprites,mode1_frame_rest2,mode1_pause,mode1_end,mode1_window_view1,mode1_window_view2,shop_item_frame_view,shop_item_frame_draw,shop_item_frame_tail,shop_panel_upload,shop_item_picture,shop_item_text,sprite_number_centered,shop_item_price,shop_item_icon_draw,shop_item_icon_0,shop_item_dispatch_icon,shop_item_dispatch_upload,shop_level_marks,shop_panel_blank,shop_item_view_g,shop_item_dispatch_view,shop_item_panel_0,shop_item_dispatch_panel,shop_item_slide_list,shop_item_slide_list_in,shop_item_down,mode1_road_lists,mode1_road_project_view1,mode1_road_project_view2,mode1_road_project2_view1,mode1_road_project2_view2,mode1_road_frame_view1,mode1_road_frame_view2,shop_panel_frame,irq_menu_frame_tail \
  --difftest "$tmp/trace.txt" --fuzz 500
while [ $k -ge 0 ]; do main $k; k=$((k - 1)); done
# every deliberately wrong C must fail over the same movie: the selftest's short movie does not
# reach them all
job neg "$rom" 60000 --movie tools/bench/movies/autopilot_60k.txt --difftest-negative --fuzz 50
k=0
while [ $k -lt $shopshards ]; do
  job "shop$k" "$rom" "$shopframes" --movie tools/bench/movies/explore_shop.txt --difftest-shard "$k/$shopshards" \
    --difftest "$tmp/shop$k.txt" --fuzz 500
  k=$((k + 1))
done
k=0
while [ $k -lt $buyshards ]; do
  [ $k -eq 1 ] || job "buy$k" "$rom" "$buyframes" --movie tools/bench/movies/explore_buy.txt \
    --difftest-shard "$k/$buyshards" --difftest "$tmp/buy$k.txt" --fuzz 500
  k=$((k + 1))
done
k=0
while [ $k -lt $pwshards ]; do
  [ $k -eq 1 ] || job "pw$k" "$rom" "$pwframes" --movie tools/bench/movies/explore_pw.txt \
    --difftest-shard "$k/$pwshards" --fuzz-skip "$pwfuzzskip" --difftest "$tmp/pw$k.txt" --fuzz 500
  k=$((k + 1))
done
# the menus' movie (explore-5) and the options submenu's (explore-7): short, one slice each
job menu "$rom" "$menuframes" --movie tools/bench/movies/explore_menu.txt --difftest "$tmp/menu.txt" --fuzz 500
job opt "$rom" "$optframes" --movie tools/bench/movies/explore_options.txt --difftest "$tmp/opt.txt" --fuzz 500
# glue-1: the composed rows (a screen whole, its parts' rows inside it), one per process and
# movie, live samples only (each encloses waiting rows, so apart from the slices), over the
# movies its "// movies:" comment in tools/bench/routines.c names
composed=$(awk '/^const Routine composedRoutines\[\]/ {p = 1} p && /\/\/ movies:/ {m = $0; sub(/.*movies: */, "", m)} p && /\.name = "/ {match($0, /\.name = "[^"]+"/); print substr($0, RSTART + 9, RLENGTH - 10) ":" m; gsub(/ /, "", m)} p && /^};/ {exit}' tools/bench/routines.c | tr ' ' ',')
compfiles=""
compnames=""
for row in $composed; do
  name=${row%%:*}
  for movie in $(echo "${row#*:}" | tr ',' ' '); do
    frames=$(sed -n 's/.*Run it for \([0-9]*\) steps.*/\1/p' "$(movie_file "$movie")")
    [ -n "$frames" ] || frames=60000  # (the 60k movie has no such line)
    if [ "$movie" = vs_race ]; then
      job "comp_${name}_$movie" "$rom" "$frames" --movie "tools/bench/movies/$movie.txt" --dsp4-firmware "$firmware" \
        --difftest-composed --difftest-only "$name" --difftest "$tmp/comp_${name}_$movie.txt" --fuzz 0
    else
      job "comp_${name}_$movie" "$rom" "$frames" --movie "tools/bench/movies/$movie.txt" \
        --difftest-composed --difftest-only "$name" --difftest "$tmp/comp_${name}_$movie.txt" --fuzz 0
    fi
    compfiles="$compfiles $tmp/comp_${name}_$movie.txt"
    compnames="$compnames comp_${name}_$movie"
  done
done
# the queue longest first, by the slices' wall times measured at 8 at once (verify-speed-1); a
# slice not named here (a new composed row) runs after them
longest="end tour buy1 main4 pw1 info main3 vs main2 main0 main1 neg shop1 comp_password_show_autopilot_60k pw0 buy0 shop0 menu opt demo mode1"
: > "$tmp/queue2"
for n in $longest; do grep "/$n\.sh\$" "$tmp/queue" >> "$tmp/queue2" || true; done
grep -v -x -F -f "$tmp/queue2" "$tmp/queue" >> "$tmp/queue2" || true
started=$(date +%s)
xargs -P "$jobs" -n 1 sh < "$tmp/queue2"
echo "verify_all: $(wc -l < "$tmp/queue") slices, $jobs at a time, $(( $(date +%s) - started )) s:$(for f in "$tmp"/*.time; do printf ' %s %ss' "$(basename "$f" .time)" "$(cat "$f")"; done)"
names="neg"
k=0
while [ $k -lt "$shards" ]; do names="$names main$k"; k=$((k + 1)); done
for n in shop buy pw; do
  k=0
  while [ $k -lt 2 ]; do names="$names $n$k"; k=$((k + 1)); done
done
for name in $names info menu opt vs demo mode1 $compnames; do
  s=$(cat "$tmp/$name.st" 2>/dev/null || echo 98)
  [ "$name" = neg ] && continue
  # harness-8: a routine that fails on one movie by the flag or path rule alone may pass on
  # the evidence pooled over the movies; the merge below decides (other statuses fail)
  if [ "$s" -ne 0 ] && [ "$s" -ne 4 ]; then
    echo "verify_all: slice $name failed (bench status $s)" >&2
    status=$s
  fi
done
cp "$tmp/neg.log" "$tmp/neg" 2>/dev/null || :  # (not run when a slice crashed)
if [ $status -ne 0 ]; then echo "verify_all: FAILED (a slice crashed; the merge is skipped)" >&2; exit $status; fi
# the 60k slices in order, then the shop slices: one row each per movie
mains=""
k=0
while [ $k -lt "$shards" ]; do mains="$mains $tmp/main$k.txt"; k=$((k + 1)); done
head -n 1 "$tmp/main0.txt" > "$tmp/main.txt"
for f in $mains; do tail -n +2 "$f" >> "$tmp/main.txt"; done
head -n 1 "$tmp/shop0.txt" > "$tmp/shop.txt"
k=0
while [ $k -lt $shopshards ]; do tail -n +2 "$tmp/shop$k.txt" >> "$tmp/shop.txt"; k=$((k + 1)); done
head -n 1 "$tmp/buy0.txt" > "$tmp/buy.txt"
k=0
while [ $k -lt $buyshards ]; do tail -n +2 "$tmp/buy$k.txt" >> "$tmp/buy.txt"; k=$((k + 1)); done
head -n 1 "$tmp/pw0.txt" > "$tmp/pw.txt"
k=0
while [ $k -lt $pwshards ]; do tail -n +2 "$tmp/pw$k.txt" >> "$tmp/pw.txt"; k=$((k + 1)); done
python3 -I tools/merge_verified.py "$verified" "$tmp/main.txt" "$tmp/shop.txt" "$tmp/buy.txt" "$tmp/pw.txt" "$tmp/info.txt" "$tmp/infra.txt" "$tmp/two.txt" "$tmp/irace.txt" "$tmp/tshop.txt" "$tmp/trace.txt" "$tmp/sinfra.txt" "$tmp/menu.txt" "$tmp/opt.txt" "$tmp/vs.txt" "$tmp/demo.txt" "$tmp/mode1.txt" "$tmp/r1d.txt" "$tmp/tquit.txt" "$tmp/rquit.txt" "$tmp/vsp.txt" "$tmp/end.txt" "$tmp/lost.txt" "$tmp/cred.txt" "$tmp/rst.txt" "$tmp/pal.txt" "$tmp/ring.txt" "$tmp/ringb.txt" "$tmp/rings.txt" "$tmp/buya.txt" "$tmp/boost.txt" "$tmp/l7.txt" "$tmp/pdel.txt" "$tmp/endh.txt" "$tmp/rsub.txt" "$tmp/msub.txt" "$tmp/t17.txt" "$tmp/iskip.txt" "$tmp/t17o.txt" $relfiles $compfiles
# harness-24: a row a slice's waiting row hid entries from (and with no hard failure) runs
# again alone over that movie, its line replacing the slice's; then the movies merge again
TG3000_VARIANT_MAP="$variant" TG3000_VERIFIED="$verified" TG3000_JOBS="$jobs" python3 -I tools/rerun_hidden.py "$tmp" "$rom"
python3 -I tools/merge_verified.py "$verified" "$tmp/main.txt" "$tmp/shop.txt" "$tmp/buy.txt" "$tmp/pw.txt" "$tmp/info.txt" "$tmp/infra.txt" "$tmp/two.txt" "$tmp/irace.txt" "$tmp/tshop.txt" "$tmp/trace.txt" "$tmp/sinfra.txt" "$tmp/menu.txt" "$tmp/opt.txt" "$tmp/vs.txt" "$tmp/demo.txt" "$tmp/mode1.txt" "$tmp/r1d.txt" "$tmp/tquit.txt" "$tmp/rquit.txt" "$tmp/vsp.txt" "$tmp/end.txt" "$tmp/lost.txt" "$tmp/cred.txt" "$tmp/rst.txt" "$tmp/pal.txt" "$tmp/ring.txt" "$tmp/ringb.txt" "$tmp/rings.txt" "$tmp/buya.txt" "$tmp/boost.txt" "$tmp/l7.txt" "$tmp/pdel.txt" "$tmp/endh.txt" "$tmp/rsub.txt" "$tmp/msub.txt" "$tmp/t17.txt" "$tmp/iskip.txt" "$tmp/t17o.txt" $relfiles $compfiles
# the verdict: a routine the merge failed (its per-movie lines show why)
failed=$(awk '!/^#/ && $8 == "failed" {print $2}' "$verified")
if [ -n "$failed" ]; then
  for name in $failed; do grep -h -A6 "^difftest $name .*: FAIL" "$tmp"/main*.log "$tmp"/shop*.log "$tmp"/buy*.log "$tmp"/pw*.log "$tmp"/info.log "$tmp"/menu.log "$tmp"/opt.log "$tmp"/vs.log "$tmp"/demo.log "$tmp"/mode1.log "$tmp"/comp_*.log >&2 || true; done
  echo "verify_all: failed after pooling the movies: $(echo $failed | tr ' ' ',')" >&2
  status=4
fi
k=0
while [ $k -lt "$shards" ]; do grep -A6 "^difftest" "$tmp/main$k.log" || true; k=$((k + 1)); done
# (jp-6: another release's movies go elsewhere, the European at 50 Hz: a negative row they do
# not reach is no proof either way; one that passes still fails the run)
negbad="PASS\\|UNREACHED"
[ -z "$variant" ] || negbad="PASS"
if grep -q "^difftest.*: \($negbad\)" "$tmp/neg" || ! grep -q "^difftest.*: FAIL" "$tmp/neg"; then
  echo "verify_all: a deliberately wrong C passed or was not reached:" >&2
  grep "^difftest.*: \(PASS\|UNREACHED\)" "$tmp/neg" >&2 || true
  status=5
else
  echo "negative rows: every deliberately wrong C fails over the full movie ($(grep -c ': FAIL' "$tmp/neg"))"
fi
# the mark of a full run (progress.py finds its commit with git blame), only when it passed
if [ $status -eq 0 ] && [ -z "$variant" ]; then
  sed -i "1a # full run: $(date -u +%Y-%m-%dT%H:%M:%SZ) (tools/verify_all.sh)" map/verified.txt
fi
[ -n "$variant" ] || python3 -I tools/progress.py
if [ $status -ne 0 ]; then echo "verify_all: FAILED (bench status $status)" >&2; fi
exit $status
