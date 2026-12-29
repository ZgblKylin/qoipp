#!/bin/bash
set -uo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
B=bin/qoi-next-research/build-verify16
M=research/qoi-next/perf14/manifests
mkdir -p "$B/run_i420_strat"
timeout 300 "$B/perf_driver_own" --manifest "$M/i420_strat.tsv" --format i420 --cpu 10 --modes public --ops encode,decode --hw-counters --samples 0 --seed 1607 --out "$B/run_i420_strat/raw.csv" --verify-out "$B/run_i420_strat/verify.csv" --plugin "$B/plugins/qnc3_verify16.so:qnc3" --plugin "$B/plugins/qoy_e2e.so:qoy_e2e" > "$B/run_i420_strat/log.txt" 2>&1
echo "exit=$?"
head -3 "$B/run_i420_strat/verify.csv"
tail -2 "$B/run_i420_strat/log.txt"
wc -l "$B/run_i420_strat/verify.csv"