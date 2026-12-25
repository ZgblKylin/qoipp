#!/usr/bin/env bash
# Build the lean-hot experiment into bin/qoi-next-research/build-lean-hot.
# Usage: build.sh [OPT_FLAGS] [target]   target: all | test | bench
#   OPT_FLAGS defaults to "-O2" (primary build: -O2 -DNDEBUG, GCC, WSL x86-64).
#   QNH_BUILD_DIR overrides the build directory (e.g. scalar-only variant).
# The untouched lean-tiers headers are generated into $BUILD/ref under
# namespace qnlean_ref for byte-for-byte parity checks against the original.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNH_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-lean-hot}"
REF="$BUILD/ref"
OPT="${1:--O2}"
TARGET="${2:-all}"
CXX="${CXX:-g++}"
LEAN_TIERS="$ROOT/research/qoi-next/lean-tiers"
mkdir -p "$BUILD" "$REF"
sed -e 's/QN_LEAN_DECODE_HPP/QN_LEAN_REF_DECODE_HPP/g' -e 's/\bqnlean\b/qnlean_ref/g' \
    "$LEAN_TIERS/qn_lean_decode.hpp" > "$REF/qn_lean_ref_decode.hpp"
sed -e 's/QN_LEAN_ENCODE_HPP/QN_LEAN_REF_ENCODE_HPP/g' -e 's/\bqnlean\b/qnlean_ref/g' \
    -e 's|#include "qn_lean_decode.hpp"|#include "qn_lean_ref_decode.hpp"|' \
    "$LEAN_TIERS/qn_lean_encode.hpp" > "$REF/qn_lean_ref_encode.hpp"
INC=(-I"$ROOT/research/qoi-next/lean-hot" -I"$REF" -I"$ROOT/benchmark" -I"$ROOT/include")
FLAGS=(-DQNH_BUILD_FLAGS="\"$OPT -DNDEBUG -std=c++14 (GCC)\"" -DQNH_OPT_FLAGS="\"$OPT\"")
echo "[build] root=$ROOT build=$BUILD opt=$OPT target=$TARGET"
if [ "$TARGET" = "all" ] || [ "$TARGET" = "test" ]; then
  "$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter "${FLAGS[@]}" "${INC[@]}" \
      "$ROOT/research/qoi-next/lean-hot/lean_codec_test.cpp" \
      "$ROOT/benchmark/bench_image.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
      -lm -o "$BUILD/lean_hot_test"
  echo "[build] ok: $BUILD/lean_hot_test"
fi
if [ "$TARGET" = "all" ] || [ "$TARGET" = "bench" ]; then
  "$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter "${FLAGS[@]}" "${INC[@]}" \
      "$ROOT/research/qoi-next/lean-hot/lean_bench.cpp" \
      "$ROOT/benchmark/bench_image.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
      -llz4 -lm -o "$BUILD/lean_hot_bench"
  echo "[build] ok: $BUILD/lean_hot_bench"
fi
