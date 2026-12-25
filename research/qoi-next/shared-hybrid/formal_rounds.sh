#!/usr/bin/env bash
# Formal 25-sample x 3-round runs for the shared-hybrid experiment (CPU2).
# Main scenarios: photo/nv12, photo/i420, noise/nv12.  Writes raw JSON/logs
# into research/qoi-next/shared-hybrid/results/.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNH_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-shared-hybrid}"
RES="$ROOT/research/qoi-next/shared-hybrid/results"
cd "$ROOT"
mkdir -p "$RES"
for R in 1 2 3; do
  echo "[round $R] loadavg before: $(cat /proc/loadavg)"
  taskset -c 2 "$BUILD/hybrid_bench" --cpu 2 --round "$R" --samples 25 --warmup 3 \
    --scenarios photo/nv12,photo/i420,noise/nv12 --out "$RES/bench_round${R}.json" \
    > "$RES/bench_round${R}.log" 2>&1
  tail -2 "$RES/bench_round${R}.log"
  echo "[round $R] loadavg after: $(cat /proc/loadavg)"
done
