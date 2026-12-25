#!/usr/bin/env bash
# Build a list of variants sequentially; logs go to $BUILD/logs.
# Usage: build_variants.sh [variant ...]   target via QN_ISA_TARGET (default all)
set -uo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QN_ISA_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-isa-opt}"
TARGET="${QN_ISA_TARGET:-all}"
mkdir -p "$BUILD/logs"
if [ "$#" -gt 0 ]; then VARIANTS="$*"; else VARIANTS="base_sse2 mssse3_flags mavx2_flags opt_sse2 opt_ssse3 opt_avx2 opt_avx2_d1 opt_avx2_d2"; fi
fail=0
for v in $VARIANTS; do
  echo "[build_variants] $v ($TARGET) ..."
  if bash "$SCRIPT_DIR/build.sh" "$v" "$TARGET" > "$BUILD/logs/build_${v}.log" 2>&1; then
    echo "[build_variants] ok $v: $(grep -c '^\[build\] ok' "$BUILD/logs/build_${v}.log") binaries"
  else
    echo "[build_variants] FAIL $v"; tail -20 "$BUILD/logs/build_${v}.log"; fail=1
  fi
done
exit $fail
