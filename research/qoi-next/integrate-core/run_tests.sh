#!/usr/bin/env bash
# Reproduce the integrate-core correctness run on CPU1 (bound with taskset).
# Writes only research/qoi-next/integrate-core/results/ and bin/qoi-next-research/build-integrate-core/.
set -euo pipefail
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/../../.." && pwd)"
BUILD="${QN_CORE_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-integrate-core}"
RES="$DIR/results"
mkdir -p "$RES"
cd "$ROOT"
if [ "${QN_CORE_SKIP_BUILD:-0}" != "1" ]; then
  bash "$DIR/build.sh" test
fi
echo "[run] loadavg $(cat /proc/loadavg)"
if [ "${QN_CORE_VARIANT:-default}" = "default" ]; then
  taskset -c 1 "$BUILD/default/core_test" --out "$RES/test_summary.json" | tee "$RES/test.log"
elif [ "${QN_CORE_VARIANT:-default}" = "sc" ]; then
  taskset -c 1 "$BUILD/sc/core_test" --out "$RES/test_scalar_summary.json" | tee "$RES/test_scalar.log"
elif [ "${QN_CORE_VARIANT:-default}" = "gen" ]; then
  taskset -c 1 "$BUILD/gen/core_test" --out "$RES/test_general_summary.json" | tee "$RES/test_general.log"
elif [ "${QN_CORE_VARIANT:-default}" = "nt" ]; then
  taskset -c 1 "$BUILD/nt/core_test" --out "$RES/test_nt_summary.json" | tee "$RES/test_nt.log"
fi
