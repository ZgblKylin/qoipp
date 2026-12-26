#!/usr/bin/env bash
# Rebuild and rerun the whole round-6 headerless experiment.
# Usage: bash research/qoi-next/headerless/run_all.sh
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNH_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-headerless}"
RES="$ROOT/research/qoi-next/headerless/results"
cd "$ROOT"
mkdir -p "$RES"
# Primary build: -O2 -DNDEBUG -std=c++14 (GCC), SSE2 baseline, no -march.
bash "$SCRIPT_DIR/build.sh" -O2 all
taskset -c 2 "$BUILD/headerless_codec_test" > "$RES/test_output.txt" 2>&1
tail -1 "$RES/test_output.txt"
# Scalar-only build: forces the portable scalar encoder/decoder paths.
QNH_BUILD_DIR="$BUILD/varScalar" bash "$SCRIPT_DIR/build.sh" "-O2 -DQNH_NO_SIMD" test
taskset -c 2 "$BUILD/varScalar/headerless_codec_test" > "$RES/test_output_scalar.txt" 2>&1
tail -1 "$RES/test_output_scalar.txt"
# Formal 25 samples x 3 rounds (CPU2), all 7 scenarios.
bash "$SCRIPT_DIR/formal_rounds.sh"
# Optional scalar reference round on photo/nv12.
taskset -c 2 "$BUILD/headerless_bench" --cpu 2 --round 1 --samples 25 --warmup 3 --with-scalar \
  --scenarios photo/nv12 --out "$RES/bench_scalar_photo.json" > "$RES/bench_scalar_photo.log" 2>&1
python3 "$SCRIPT_DIR/summarize.py"