#!/usr/bin/env bash
# Remaining B-stage runs: real win_img50 full matrix, real 4K reduced matrix, MT all scenarios.
set -euo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
OUT=research/qoi-next/bench/results
BIN=bin/qoi-next-research/build/bench-b/qoi_next_bench
mkdir -p "$OUT"
echo "start_utc=$(date -u +%Y-%m-%dT%H:%M:%SZ) loadavg=$(cat /proc/loadavg)" > "$OUT/run_real_mt.runmeta.txt"

echo "== core: real win_img50 =="
"$BIN" --suite core --filter real/win_img50 --samples 25 --warmup 3 --cpu 0 --out "$OUT/core_real_small.json" > "$OUT/core_real_small.log" 2>&1
echo "after core_real_small utc=$(date -u +%Y-%m-%dT%H:%M:%SZ) loadavg=$(cat /proc/loadavg)" >> "$OUT/run_real_mt.runmeta.txt"

echo "== core: real win_img0/win_img28 reduced =="
EX="proto-rawskip-1,proto-rawskip-2,proto-rawskip-4,proto-pred-up,proto-pred-average,proto-pred-paeth,-seq,proto-slice8,proto-slice32,proto-tag32,proto-dict-none-diff4,proto-dict-fifo-diff4"
"$BIN" --suite core --filter real/win_img0,real/win_img28 --exclude "$EX" --samples 25 --warmup 3 --cpu 0 --out "$OUT/core_real_big.json" > "$OUT/core_real_big.log" 2>&1
echo "after core_real_big utc=$(date -u +%Y-%m-%dT%H:%M:%SZ) loadavg=$(cat /proc/loadavg)" >> "$OUT/run_real_mt.runmeta.txt"

echo "== mt: all scenarios =="
"$BIN" --suite mt --samples 25 --warmup 3 --cpu 0 --out "$OUT/mt_all.json" > "$OUT/mt_all.log" 2>&1
echo "after mt_all utc=$(date -u +%Y-%m-%dT%H:%M:%SZ) loadavg=$(cat /proc/loadavg)" >> "$OUT/run_real_mt.runmeta.txt"
echo done
