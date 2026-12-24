#!/usr/bin/env bash
# Reproduce the whole B-stage dataset (generated + real 1024/3840x2400; core + MT).
# Needs the prototype files, qoipp/qoypp headers, the benchmark generators and liblz4.
# Run inside WSL from the repository worktree root (see build_bench.sh).
set -euo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
OUT=research/qoi-next/bench/results
BIN=bin/qoi-next-research/build/bench-b/qoi_next_bench
mkdir -p "$OUT"
bash research/qoi-next/bench/scripts/build_bench.sh

echo "== core: generated 16 scenarios (full variant matrix) =="
echo "start_utc=$(date -u +%Y-%m-%dT%H:%M:%SZ) loadavg=$(cat /proc/loadavg)" >> "$OUT/run_all.runmeta.txt"
"$BIN" --suite core --filter gen/ --samples 25 --warmup 3 --cpu 0 --out "$OUT/core_gen.json" > "$OUT/core_gen.log" 2>&1
echo "after core_gen utc=$(date -u +%Y-%m-%dT%H:%M:%SZ) loadavg=$(cat /proc/loadavg)" >> "$OUT/run_all.runmeta.txt"

echo "== core: real win_img50 (full variant matrix) =="
"$BIN" --suite core --filter real/win_img50 --samples 25 --warmup 3 --cpu 0 --out "$OUT/core_real_small.json" > "$OUT/core_real_small.log" 2>&1
echo "after core_real_small utc=$(date -u +%Y-%m-%dT%H:%M:%SZ) loadavg=$(cat /proc/loadavg)" >> "$OUT/run_all.runmeta.txt"

echo "== core: real win_img0 / win_img28 (reduced variant matrix at 3840x2400) =="
EX="proto-rawskip-1,proto-rawskip-2,proto-rawskip-4,proto-pred-up,proto-pred-average,proto-pred-paeth,-seq,proto-slice8,proto-slice32,proto-tag32,proto-dict-none-diff4,proto-dict-fifo-diff4"
"$BIN" --suite core --filter real/win_img0,real/win_img28 --exclude "$EX" --samples 25 --warmup 3 --cpu 0 --out "$OUT/core_real_big.json" > "$OUT/core_real_big.log" 2>&1
echo "after core_real_big utc=$(date -u +%Y-%m-%dT%H:%M:%SZ) loadavg=$(cat /proc/loadavg)" >> "$OUT/run_all.runmeta.txt"

echo "== mt: slice decode scaling, all 25 scenarios =="
"$BIN" --suite mt --samples 25 --warmup 3 --cpu 0 --out "$OUT/mt_all.json" > "$OUT/mt_all.log" 2>&1
echo "after mt_all utc=$(date -u +%Y-%m-%dT%H:%M:%SZ) loadavg=$(cat /proc/loadavg)" >> "$OUT/run_all.runmeta.txt"

echo "== csv + tables =="
python3 research/qoi-next/bench/scripts/bench_json_to_csv.py --core "$OUT/core.csv" --mt "$OUT/mt.csv" \
  "$OUT/core_gen.json" "$OUT/core_real_small.json" "$OUT/core_real_big.json" "$OUT/mt_all.json"
python3 research/qoi-next/bench/scripts/make_tables.py
