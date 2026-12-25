#!/usr/bin/env bash
# Build, verify, run the three formal rounds on CPU2, then summarize and
# cross-check against E2b.  Run from anywhere inside WSL; the repository root
# is derived from this file.  The optional layout ablation is separate:
#   bash research/qoi-next/lean-tiers/ablation_layout.sh
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="$ROOT/bin/qoi-next-research/build-lean-tiers"
RES="$ROOT/research/qoi-next/lean-tiers/results"
cd "$ROOT"
mkdir -p "$RES"

# Primary build: -O2 -DNDEBUG -std=c++14 (GCC), default QNL_SIMD_LAYOUT=2.
bash "$SCRIPT_DIR/build.sh" -O2 all
taskset -c 2 "$BUILD/lean_codec_test" | tee "$RES/lean_codec_test.log"

# Scalar-only build of the same test: forces the portable encoder/decoder.
QNL_BUILD_DIR="$BUILD/varScalar" bash "$SCRIPT_DIR/build.sh" "-O2 -DQN_LEAN_NO_SIMD" test
taskset -c 2 "$BUILD/varScalar/lean_codec_test" | tee "$RES/lean_codec_test_scalar.log"

# Formal benchmark: 25 samples x 3 rounds, CPU 2, same binary and buffers.
for R in 1 2 3; do
  echo "[run] round $R loadavg $(cat /proc/loadavg)"
  taskset -c 2 "$BUILD/lean_bench" --cpu 2 --round "$R" --samples 25 --warmup 3 \
    --out "$RES/bench_round${R}.json"
done

python3 "$SCRIPT_DIR/summarize.py"
python3 "$SCRIPT_DIR/crosscheck_e2b.py"