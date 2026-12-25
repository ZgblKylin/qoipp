#!/usr/bin/env bash
# Build the lean-tiers experiment into bin/qoi-next-research/build-lean-tiers.
# Usage: build.sh [OPT_FLAGS] [target]   target: all | test | bench
#   OPT_FLAGS defaults to "-O2" (primary build: -O2 -DNDEBUG, GCC, WSL x86-64).
#   Set QNL_BUILD_DIR to build into another directory (dispatch ablation).
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNL_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-lean-tiers}"
OPT="${1:--O2}"
TARGET="${2:-all}"
CXX="${CXX:-g++}"
mkdir -p "$BUILD"
INC=(-I"$ROOT/research/qoi-next/lean-tiers" -I"$ROOT/benchmark" -I"$ROOT/include")
FLAGS=(-DQNL_BUILD_FLAGS="\"$OPT -DNDEBUG -std=c++14 (GCC)\"" -DQNL_OPT_FLAGS="\"$OPT\"")
echo "[build] root=$ROOT build=$BUILD opt=$OPT target=$TARGET"
if [ "$TARGET" = "all" ] || [ "$TARGET" = "test" ]; then
  "$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter "${FLAGS[@]}" "${INC[@]}" \
      "$ROOT/research/qoi-next/lean-tiers/lean_codec_test.cpp" \
      "$ROOT/benchmark/bench_image.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
      -lm -o "$BUILD/lean_codec_test"
  echo "[build] ok: $BUILD/lean_codec_test"
fi
if [ "$TARGET" = "all" ] || [ "$TARGET" = "bench" ]; then
  "$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter "${FLAGS[@]}" "${INC[@]}" \
      "$ROOT/research/qoi-next/lean-tiers/lean_bench.cpp" \
      "$ROOT/benchmark/bench_image.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
      -llz4 -lm -o "$BUILD/lean_bench"
  echo "[build] ok: $BUILD/lean_bench"
fi