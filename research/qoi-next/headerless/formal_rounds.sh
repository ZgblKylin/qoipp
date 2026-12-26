#!/usr/bin/env bash
# Formal 25-sample x 3-round runs for the round-6 headerless experiment (CPU2).
# Scenarios: photo/nv12, photo/i420, ui/nv12, gradient/nv12, noise/nv12,
# real/win_img28/nv12, real/win_img28/i420.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNH_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-headerless}"
RES="$ROOT/research/qoi-next/headerless/results"
cd "$ROOT"
mkdir -p "$RES"
SCEN="photo/nv12,photo/i420,ui/nv12,gradient/nv12,noise/nv12,real/win_img28/nv12,real/win_img28/i420"
for R in 1 2 3; do
  echo "[round $R] loadavg before: $(cat /proc/loadavg)"
  taskset -c 2 "$BUILD/headerless_bench" --cpu 2 --round "$R" --samples 25 --warmup 3 \
    --scenarios "$SCEN" --out "$RES/bench_round${R}.json" \
    > "$RES/bench_round${R}.log" 2>&1
  tail -2 "$RES/bench_round${R}.log"
  echo "[round $R] loadavg after: $(cat /proc/loadavg)"
done