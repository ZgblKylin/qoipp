#!/usr/bin/env bash
# Rebuild and reproduce dict-tiers results (WSL x86-64, CPU4, 25 samples x 3 rounds).
# Usage: bash research/qoi-next/dict-tiers/run_all.sh [runs]   (default runs=3)
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="$ROOT/bin/qoi-next-research/build-dict-tiers"
RES="$SCRIPT_DIR/results"
RUNS="${1:-3}"
mkdir -p "$RES"
if [ "${SKIP_BUILD:-0}" != "1" ]; then
  bash "$SCRIPT_DIR/build.sh" "-O2" all
fi
{
  date -u '+%Y-%m-%dT%H:%M:%SZ'
  uname -a
  echo "nproc=$(nproc)"
  g++ --version | head -1
  lscpu | sed -n '1,22p'
  echo "loadavg_before_test=$(cat /proc/loadavg)"
} > "$RES/ENV.txt"
echo "[test] dict_tiers_test (CPU4)" | tee -a "$RES/ENV.txt"
if [ "${SKIP_TEST:-0}" != "1" ]; then
  taskset -c 4 "$BUILD/dict_tiers_test" > "$RES/dict_tiers_test.log" 2>&1 || { echo "[fail] dict_tiers_test"; tail -30 "$RES/dict_tiers_test.log"; exit 1; }
  grep 'dict_tiers_test:' "$RES/dict_tiers_test.log"
  echo "test_utc=$(date -u '+%Y-%m-%dT%H:%M:%SZ') loadavg_after_test=$(cat /proc/loadavg)" >> "$RES/ENV.txt"
fi
i=0
while [ "$i" -lt "$RUNS" ]; do
  r=$((i + 1))
  echo "[run] round $r (CPU4, 25 samples, loadavg $(cut -d' ' -f1-3 /proc/loadavg))" | tee -a "$RES/ENV.txt"
  echo "round$r utc=$(date -u '+%Y-%m-%dT%H:%M:%SZ') loadavg_before=$(cat /proc/loadavg)" >> "$RES/ENV.txt"
  taskset -c 4 "$BUILD/dict_tiers_bench" --cpu 4 --samples 25 --warmup 3 \
      --out "$RES/dict_tiers_bench_round$r.json" > "$RES/dict_tiers_bench_round$r.log" 2>&1
  echo "round$r loadavg_after=$(cat /proc/loadavg)" | tee -a "$RES/ENV.txt"
  i=$((i + 1))
done
python3 "$SCRIPT_DIR/make_tables.py"
echo "[done] results in $RES"
