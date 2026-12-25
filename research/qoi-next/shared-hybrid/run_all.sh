#!/usr/bin/env bash
# Rebuild and rerun the whole shared-hybrid experiment (tests, 3 formal
# rounds on CPU2, supplementary round, scalar reference round, summaries).
# Usage: bash research/qoi-next/shared-hybrid/run_all.sh
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNH_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-shared-hybrid}"
RES="$ROOT/research/qoi-next/shared-hybrid/results"
cd "$ROOT"
mkdir -p "$RES"

# Primary build: -O2 -DNDEBUG -std=c++14 (GCC), SSE2 baseline, no -march.
bash "$SCRIPT_DIR/build.sh" -O2 all
taskset -c 2 "$BUILD/hybrid_codec_test" > "$RES/test_output.txt" 2>&1
tail -1 "$RES/test_output.txt"

# Scalar-only build: forces the portable scalar encoder/decoder paths.
QNH_BUILD_DIR="$BUILD/varScalar" bash "$SCRIPT_DIR/build.sh" "-O2 -DQNH_NO_SIMD" test
taskset -c 2 "$BUILD/varScalar/hybrid_codec_test" > "$RES/test_output_scalar.txt" 2>&1
tail -1 "$RES/test_output_scalar.txt"

# Formal 25 samples x 3 rounds (CPU2): photo/nv12, photo/i420, noise/nv12.
bash "$SCRIPT_DIR/formal_rounds.sh"

# Supplementary single round: UI / gradient / real win_img28 NV12+I420.
taskset -c 2 "$BUILD/hybrid_bench" --cpu 2 --round 1 --samples 25 --warmup 3 \
  --scenarios ui/nv12,gradient/nv12,real/win_img28/nv12,real/win_img28/i420 \
  --out "$RES/bench_supplementary.json" > "$RES/bench_supplementary.log" 2>&1

# Scalar + SIMD reference single round on photo/nv12.
taskset -c 2 "$BUILD/hybrid_bench" --cpu 2 --round 1 --samples 25 --warmup 3 --with-scalar \
  --scenarios photo/nv12 --out "$RES/bench_scalar_photo.json" > "$RES/bench_scalar_photo.log" 2>&1

python3 "$SCRIPT_DIR/summarize.py"
