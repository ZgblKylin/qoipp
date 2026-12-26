#!/usr/bin/env bash
# Reproduce the whole integrate-core round: build all test variants + bench,
# run correctness variants and the 3-round paired benchmark on CPU1.
set -euo pipefail
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/../../.." && pwd)"
BUILD="${QN_CORE_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-integrate-core}"
RES="$DIR/results"
cd "$ROOT"
mkdir -p "$RES"
if [ "${QN_CORE_SKIP_BUILD:-0}" != "1" ]; then
  bash "$DIR/build.sh" all
fi
if [ "${QN_CORE_SKIP_TESTS:-0}" != "1" ]; then
  echo "[run] tests default loadavg $(cat /proc/loadavg)"
  taskset -c 1 "$BUILD/default/core_test" --out "$RES/test_summary.json" | tee "$RES/test.log"
  echo "[run] tests scalar loadavg $(cat /proc/loadavg)"
  taskset -c 1 "$BUILD/sc/core_test" --out "$RES/test_scalar_summary.json" | tee "$RES/test_scalar.log"
  echo "[run] tests general loadavg $(cat /proc/loadavg)"
  taskset -c 1 "$BUILD/gen/core_test" --out "$RES/test_general_summary.json" | tee "$RES/test_general.log"
  echo "[run] tests nt loadavg $(cat /proc/loadavg)"
  taskset -c 1 "$BUILD/nt/core_test" --out "$RES/test_nt_summary.json" | tee "$RES/test_nt.log"
fi
if [ "${QN_CORE_SKIP_BENCH:-0}" != "1" ]; then
  QN_CORE_SKIP_BUILD=1 bash "$DIR/run_bench.sh"
fi
