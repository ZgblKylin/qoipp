#!/usr/bin/env bash
# Low-load retest (3 rounds, 25 samples, CPU2, all 7 scenarios) with the
# existing headerless_bench binary.  Writes results/quiet_*; does not touch
# the original high-load bench_round* files.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNH_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-headerless}"
RES="$ROOT/research/qoi-next/headerless/results"
LOGS="$BUILD/logs"
cd "$ROOT"
mkdir -p "$RES" "$LOGS"
SCEN="photo/nv12,photo/i420,ui/nv12,gradient/nv12,noise/nv12,real/win_img28/nv12,real/win_img28/i420"
for R in 1 2 3; do
  echo "[quiet round $R] loadavg before: $(cat /proc/loadavg)"
  taskset -c 2 "$BUILD/headerless_bench" --cpu 2 --round "$R" --samples 25 --warmup 3 \
    --scenarios "$SCEN" --out "$RES/quiet_round${R}.json" \
    > "$LOGS/quiet_round${R}.log" 2>&1
  tail -2 "$LOGS/quiet_round${R}.log"
  echo "[quiet round $R] loadavg after: $(cat /proc/loadavg)"
  if [ "$R" != "3" ]; then sleep 5; fi
done