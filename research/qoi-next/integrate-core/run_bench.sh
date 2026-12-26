#!/usr/bin/env bash
# Reproduce the integrate-core paired decode benchmark (CPU1 bound).
# 1 smoke round (3 samples x 1 warmup by default) then 3 rounds x 25 samples.
# Writes only research/qoi-next/integrate-core/results/ and bin/.../build-integrate-core/.
set -euo pipefail
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/../../.." && pwd)"
BUILD="${QN_CORE_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-integrate-core}"
RES="$DIR/results"
CPU="${QN_CORE_BENCH_CPU:-1}"
SAMPLES="${QN_CORE_BENCH_SAMPLES:-25}"
WARMUP="${QN_CORE_BENCH_WARMUP:-3}"
ITEMS="${QN_CORE_BENCH_ITEMS:-all}"
cd "$ROOT"
mkdir -p "$RES"
if [ "${QN_CORE_SKIP_BUILD:-0}" != "1" ]; then
  bash "$DIR/build.sh" bench
fi
if [ "${QN_CORE_SKIP_SMOKE:-0}" != "1" ]; then
  echo "[run] smoke loadavg $(cat /proc/loadavg)"
  taskset -c "$CPU" "$BUILD/core_bench" --cpu "$CPU" --round 0 --samples 3 --warmup 1 \
      --items "$ITEMS" --out "$RES/smoke.json" > "$RES/smoke.log" 2>&1
  tail -1 "$RES/smoke.log"
fi
if [ "${QN_CORE_SKIP_ROUNDS:-0}" != "1" ]; then
  for R in 1 2 3; do
    echo "[run] round $R loadavg $(cat /proc/loadavg)"
    taskset -c "$CPU" "$BUILD/core_bench" --cpu "$CPU" --round "$R" --samples "$SAMPLES" --warmup "$WARMUP" \
        --items "$ITEMS" --out "$RES/round${R}.json" > "$RES/round${R}.log" 2>&1
    tail -1 "$RES/round${R}.log"
  done
  python3 "$DIR/summarize.py" --out-dir "$RES" --prefix round "$RES/round1.json" "$RES/round2.json" "$RES/round3.json" \
      > "$RES/TABLES.md"
  tail -5 "$RES/TABLES.md"
fi
