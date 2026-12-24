#!/usr/bin/env bash
# Core candidate benchmark on the 16 generated 1024x1024 scenarios (25 samples, CPU 0).
set -euo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
OUT=research/qoi-next/bench/results
BIN=bin/qoi-next-research/build/bench-b/qoi_next_bench
mkdir -p "$OUT"
echo "start_utc=$(date -u +%Y-%m-%dT%H:%M:%SZ) loadavg=$(cat /proc/loadavg)" | tee "$OUT/core_gen.runmeta.txt"
"$BIN" --suite core --filter gen/ --samples 25 --warmup 3 --cpu 0 --out "$OUT/core_gen.json" > "$OUT/core_gen.log" 2>&1
rc=$?
echo "end_utc=$(date -u +%Y-%m-%dT%H:%M:%SZ) loadavg=$(cat /proc/loadavg) rc=$rc" | tee -a "$OUT/core_gen.runmeta.txt"
tail -5 "$OUT/core_gen.log"
