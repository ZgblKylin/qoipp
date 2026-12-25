#!/usr/bin/env bash
# Build lean-hot, verify (SIMD + scalar-only builds), run three formal rounds
# on CPU1 (25 samples x 3 rounds) and summarize.  Run from anywhere in WSL;
# the repository root is derived from this file.
#
# Env overrides:
#   QNH_SKIP_BUILD=1 QNH_SKIP_TEST=1   reuse the built binaries / logs
#   QNH_OUT_PREFIX=round               output results/${PREFIX}${R}.json (default round)
#   QNH_SCENARIOS=...                  pass --scenarios to lean_hot_bench
#   QNH_SUMMARY_TAG=quiet              write SUMMARY_quiet.md etc. (with QNH_ROUND_GLOB)
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="$ROOT/bin/qoi-next-research/build-lean-hot"
RES="$ROOT/research/qoi-next/lean-hot/results"
PREFIX="${QNH_OUT_PREFIX:-round}"
SAMPLES="${QNH_SAMPLES:-25}"
WARMUP="${QNH_WARMUP:-3}"
cd "$ROOT"
mkdir -p "$RES"
if [ "${QNH_SKIP_BUILD:-0}" != "1" ]; then
  {
    echo "date_utc: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo "uname: $(uname -a)"
    echo "gcc: $(g++ --version | head -1)"
    echo "cpu: $(grep -m1 'model name' /proc/cpuinfo | cut -d: -f2- | sed 's/^ //')"
    echo "nproc: $(nproc)"
    echo "build: -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter (SSE2 baseline)"
  } > "$RES/ENV.txt"
  bash "$SCRIPT_DIR/build.sh" -O2 all
  QNH_BUILD_DIR="$BUILD/varScalar" bash "$SCRIPT_DIR/build.sh" "-O2 -DQN_LEAN_NO_SIMD" test
fi
if [ "${QNH_SKIP_TEST:-0}" != "1" ]; then
  taskset -c 1 "$BUILD/lean_hot_test" | tee "$RES/lean_hot_test.log"
  taskset -c 1 "$BUILD/varScalar/lean_hot_test" | tee "$RES/lean_hot_test_scalar.log"
fi
SCEN_ARG=()
if [ -n "${QNH_SCENARIOS:-}" ]; then SCEN_ARG=(--scenarios "$QNH_SCENARIOS"); fi
for R in 1 2 3; do
  echo "[run] ${PREFIX}${R} loadavg $(cat /proc/loadavg)"
  taskset -c 1 "$BUILD/lean_hot_bench" --cpu 1 --round "$R" --samples "$SAMPLES" --warmup "$WARMUP" \
    "${SCEN_ARG[@]}" --out "$RES/${PREFIX}${R}.json" > "$RES/${PREFIX}${R}.log" 2>&1
  tail -1 "$RES/${PREFIX}${R}.log"
done
python3 "$SCRIPT_DIR/summarize.py"
