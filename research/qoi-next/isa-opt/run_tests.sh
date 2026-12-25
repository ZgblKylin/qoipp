#!/usr/bin/env bash
# Run the native x86 correctness suites (33,250 checks each) for the given variants.
# Usage: run_tests.sh [variant ...]  (default: all variants with a built test binary)
set -uo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QN_ISA_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-isa-opt}"
OUT="$ROOT/research/qoi-next/isa-opt/results/test_logs"
mkdir -p "$OUT"
if [ "$#" -gt 0 ]; then VARIANTS="$*"; else VARIANTS="base_sse2 opt_sse2 opt_ssse3 opt_avx2 opt_avx2_d1 opt_avx2_d2"; fi
fail=0
for v in $VARIANTS; do
  bin="$BUILD/$v/isa_codec_test"
  [ -x "$bin" ] || { echo "[test] SKIP missing $bin"; continue; }
  log="$OUT/${v}.log"
  la="$(cat /proc/loadavg)"
  echo "[test] start $v loadavg=$la"
  ( cd "$ROOT" && taskset -c 5 "$bin" ) > "$log" 2>&1
  rc=$?
  last=$(grep -E 'isa_codec_test: .* checks' "$log" | tail -1 || true)
  echo "[test] $v rc=$rc ${last:-NO-SUMMARY} loadavg=$(cat /proc/loadavg)"
  if [ $rc -ne 0 ]; then fail=1; tail -20 "$log"; fi
done
exit $fail
