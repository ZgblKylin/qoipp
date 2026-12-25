#!/usr/bin/env bash
# Reproduce the geometry experiment: build, verify (default + scalar-only +
# force-general variants) and benchmark on CPU2.  Writes only
# research/qoi-next/geometry/ and bin/qoi-next-research/build-geometry/.
#
# Schedule (same as REPORT.md):
#   I420/NV12 x 18 items x 2 policies x 25 samples x 3 rounds -> round{1,2,3}.json
#   RGB24    x 18 items x 2 policies x 25 samples x 1 round  -> rgb24_r11.json
# Env overrides:
#   QN_GEOM_SKIP_BUILD=1 QN_GEOM_SKIP_TEST=1 QN_GEOM_SKIP_BENCH=1
#   QN_GEOM_SKIP_RGB24=1   QN_GEOM_SAMPLES=25 QN_GEOM_WARMUP=3
#   QN_GEOM_ITEMS=all      QN_GEOM_POLICIES=2_4,2_4_5
#   QN_GEOM_TEST_FILTER="" (optional; disables sweep and variant tests)
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QN_GEOM_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-geometry}"
RES="$ROOT/research/qoi-next/geometry/results"
SAMPLES="${QN_GEOM_SAMPLES:-25}"
WARMUP="${QN_GEOM_WARMUP:-3}"
ITEMS="${QN_GEOM_ITEMS:-all}"
POLICIES="${QN_GEOM_POLICIES:-2_4,2_4_5}"
cd "$ROOT"
mkdir -p "$RES"
if [ "${QN_GEOM_SKIP_BUILD:-0}" != "1" ]; then
  {
    echo "date_utc: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo "uname: $(uname -a)"
    echo "gcc: $(g++ --version | head -1)"
    echo "cpu: $(grep -m1 'model name' /proc/cpuinfo | cut -d: -f2- | sed 's/^ //')"
    echo "nproc: $(nproc)"
    echo "build: -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter (SSE2 baseline)"
  } > "$RES/ENV.txt"
  bash "$SCRIPT_DIR/build.sh" -O2 all
fi
if [ "${QN_GEOM_SKIP_TEST:-0}" != "1" ]; then
  if [ -n "${QN_GEOM_TEST_FILTER:-}" ]; then
    taskset -c 2 "$BUILD/geometry_test" --filter "$QN_GEOM_TEST_FILTER" --out "$RES/test_summary.json" | tee "$RES/test.log"
  else
    taskset -c 2 "$BUILD/geometry_test" --out "$RES/test_summary.json" | tee "$RES/test.log"
    taskset -c 2 "$BUILD/varScalar/geometry_test" --out "$RES/test_scalar_summary.json" | tee "$RES/test_scalar.log"
    taskset -c 2 "$BUILD/varGeneral/geometry_test" --out "$RES/test_general_summary.json" | tee "$RES/test_general.log"
  fi
fi
if [ "${QN_GEOM_SKIP_BENCH:-0}" != "1" ]; then
  for R in 1 2 3; do
    echo "[run] 420 round $R loadavg $(cat /proc/loadavg)"
    taskset -c 2 "$BUILD/geometry_bench" --cpu 2 --round "$R" --samples "$SAMPLES" --warmup "$WARMUP" \
      --items "$ITEMS" --layouts i420,nv12 --policies "$POLICIES" \
      --out "$RES/round${R}.json" > "$RES/round${R}.log" 2>&1
    tail -1 "$RES/round${R}.log"
  done
  python3 "$SCRIPT_DIR/summarize.py" --out-dir "$RES" --prefix round \
    "$RES/round1.json" "$RES/round2.json" "$RES/round3.json"
  if [ "${QN_GEOM_SKIP_RGB24:-0}" != "1" ]; then
    echo "[run] RGB24 round 1 loadavg $(cat /proc/loadavg)"
    taskset -c 2 "$BUILD/geometry_bench" --cpu 2 --round 1 --samples "$SAMPLES" --warmup "$WARMUP" \
      --items "$ITEMS" --layouts rgb24 --policies "$POLICIES" \
      --out "$RES/rgb24_r11.json" > "$RES/rgb24_r11.log" 2>&1
    tail -1 "$RES/rgb24_r11.log"
    python3 "$SCRIPT_DIR/summarize.py" --out-dir "$RES" --prefix rgb24_r1 "$RES/rgb24_r11.json"
  fi
fi
