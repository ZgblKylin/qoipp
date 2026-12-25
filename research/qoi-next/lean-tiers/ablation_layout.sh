#!/usr/bin/env bash
# SIMD inlining-layout ablation on photo/nv12 (all five policies in one binary
# per layout).  Default sample count is 15; override with SAMPLES=N.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD_ROOT="$ROOT/bin/qoi-next-research/build-lean-tiers"
RES="$ROOT/research/qoi-next/lean-tiers/results"
SAMPLES="${SAMPLES:-15}"
LAYOUTS="${LAYOUTS:-0 1 2 3}"
mkdir -p "$RES"
for N in $LAYOUTS; do
  V="$BUILD_ROOT/varL$N"
  QNL_BUILD_DIR="$V" bash "$SCRIPT_DIR/build.sh" "-O2 -DQNL_SIMD_LAYOUT=$N" bench >/dev/null
  taskset -c 2 "$V/lean_bench" --cpu 2 --samples "$SAMPLES" --warmup 2 --scenarios photo/nv12 \
    --out "$RES/ablation_layout${N}_photo_nv12.json" >/dev/null
  echo "layout$N done"
done