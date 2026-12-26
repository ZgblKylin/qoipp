#!/usr/bin/env bash
# Build the round-6 headerless experiment into bin/qoi-next-research/build-headerless.
# Usage: build.sh [OPT_FLAGS] [target]   target: all | test | bench
#   OPT_FLAGS defaults to "-O2" (primary build: -O2 -DNDEBUG, GCC, WSL x86-64).
#   Set QNH_BUILD_DIR to build into another directory (e.g. scalar-only test).
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNH_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-headerless}"
OPT="${1:--O2}"
TARGET="${2:-all}"
CXX="${CXX:-g++}"
mkdir -p "$BUILD"
INC=(-I"$ROOT/research/qoi-next/headerless" -I"$ROOT/research/qoi-next/shared-hybrid" -I"$ROOT/benchmark" -I"$ROOT/include")
FLAGS=(-DQNH_BUILD_FLAGS="\"$OPT -DNDEBUG -std=c++14 (GCC)\"" -DQNH_OPT_FLAGS="\"$OPT\"")
echo "[build] root=$ROOT build=$BUILD opt=$OPT target=$TARGET"
if [ "$TARGET" = "all" ] || [ "$TARGET" = "test" ]; then
  "$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter "${FLAGS[@]}" "${INC[@]}" \
      "$ROOT/research/qoi-next/headerless/headerless_codec_test.cpp" \
      "$ROOT/benchmark/bench_image.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
      -lm -o "$BUILD/headerless_codec_test"
  echo "[build] ok: $BUILD/headerless_codec_test"
fi
if [ "$TARGET" = "all" ] || [ "$TARGET" = "bench" ]; then
  "$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter "${FLAGS[@]}" "${INC[@]}" \
      "$ROOT/research/qoi-next/headerless/headerless_bench.cpp" \
      "$ROOT/benchmark/bench_image.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
      -llz4 -lm -o "$BUILD/headerless_bench"
  echo "[build] ok: $BUILD/headerless_bench"
fi