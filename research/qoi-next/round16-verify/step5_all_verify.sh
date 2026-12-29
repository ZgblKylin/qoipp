#!/bin/bash
set -uo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
B=bin/qoi-next-research/build-verify16
M=research/qoi-next/perf14/manifests
run_one() {
  name=$1; fmt=$2; up=$3; upso=$4
  mkdir -p "$B/run_$name"
  timeout 1800 "$B/perf_driver_own" --manifest "$M/$name.tsv" --format "$fmt" --cpu 10 --modes public --ops encode,decode --hw-counters --samples 0 --seed 1607 --out "$B/run_$name/raw.csv" --verify-out "$B/run_$name/verify.csv" --plugin "$B/plugins/qnc3_verify16.so:qnc3" --plugin "$B/plugins/$upso:$up" > "$B/run_$name/log.txt" 2>&1
  echo "$name exit=$? $(tail -1 "$B/run_$name/log.txt")"
}
run_one i420_strat i420 qoy_e2e qoy_e2e.so
run_one i420_full320 i420 qoy_e2e qoy_e2e.so
run_one yuva_strat yuva qoy_e2e qoy_e2e.so
run_one yuva_full119 yuva qoy_e2e qoy_e2e.so
run_one bear_i420 i420 qoy_e2e qoy_e2e.so
run_one bear_yuva yuva qoy_e2e qoy_e2e.so
run_one new4_i420 i420 qoy_e2e qoy_e2e.so
run_one new4_yuva yuva qoy_e2e qoy_e2e.so
run_one rgb_strat rgb qoi_c qoi_c.so
run_one rgb_full59 rgb qoi_c qoi_c.so
run_one rgba_strat rgba qoi_c qoi_c.so
run_one rgba_full148 rgba qoi_c qoi_c.so
run_one bear_rgba rgba qoi_c qoi_c.so
run_one new4_rgba rgba qoi_c qoi_c.so