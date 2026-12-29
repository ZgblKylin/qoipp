#!/bin/bash
set -uo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
B=bin/qoi-next-research/build-verify16; M=research/qoi-next/perf14/manifests
run_t() {
  name=$1; fmt=$2; up=$3; upso=$4
  mkdir -p "$B/time_$name"
  timeout 300 "$B/perf_driver_own" --manifest "$M/$name.tsv" --format "$fmt" --cpu 10 --modes public --ops encode,decode --hw-counters --samples 3 --target-ms 80 --warmup-ms 20 --seed 1607 --out "$B/time_$name/raw_samples.csv" --verify-out "$B/time_$name/verify.csv" --plugin "$B/plugins/qnc3_verify16.so:qnc3" --plugin "$B/plugins/$upso:$up" > "$B/time_$name/log.txt" 2>&1
  echo "$name exit=$? $(tail -1 "$B/time_$name/log.txt")"
}
run_t i420_strat i420 qoy_e2e qoy_e2e.so
run_t yuva_strat yuva qoy_e2e qoy_e2e.so
run_t rgb_strat rgb qoi_c qoi_c.so
run_t rgba_strat rgba qoi_c qoi_c.so
cat /proc/loadavg