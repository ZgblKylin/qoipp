#!/usr/bin/env bash
# Build the geometry (arbitrary W/H 4:2:0 SIMD) experiment.
# Usage: build.sh [OPT_FLAGS] [target]   target: all | test | bench
# Outputs go only to bin/qoi-next-research/build-geometry/ by default
# (override with QN_GEOM_BUILD_DIR).
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QN_GEOM_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-geometry}"
REF="$BUILD/ref"
OPT="${1:--O2}"
TARGET="${2:-all}"
CXX="${CXX:-g++}"
HOT="$ROOT/research/qoi-next/lean-hot"
TIERS="$ROOT/research/qoi-next/lean-tiers"
GEOM="$ROOT/research/qoi-next/geometry"
mkdir -p "$BUILD" "$REF"

# Same-process original references, namespaced to avoid ODR clashes:
#   qnhot   = untouched lean-hot decoder+encoder (round-4 source)
#   qntiers = untouched lean-tiers decoder+encoder (round-3 reference)
sed -e 's/QN_LEAN_DECODE_HPP/QNHOT_DECODE_HPP/g' -e 's/\bqnlean\b/qnhot/g' \
    "$HOT/qn_lean_decode.hpp" > "$REF/qnhot_decode.hpp"
sed -e 's/QN_LEAN_ENCODE_HPP/QNHOT_ENCODE_HPP/g' -e 's/\bqnlean\b/qnhot/g' \
    -e 's|#include "qn_lean_decode.hpp"|#include "qnhot_decode.hpp"|' \
    "$HOT/qn_lean_encode.hpp" > "$REF/qnhot_encode.hpp"
sed -e 's/QN_LEAN_DECODE_HPP/QNTIERS_DECODE_HPP/g' -e 's/\bqnlean\b/qntiers/g' \
    "$TIERS/qn_lean_decode.hpp" > "$REF/qntiers_decode.hpp"
sed -e 's/QN_LEAN_ENCODE_HPP/QNTIERS_ENCODE_HPP/g' -e 's/\bqnlean\b/qntiers/g' \
    -e 's|#include "qn_lean_decode.hpp"|#include "qntiers_decode.hpp"|' \
    "$TIERS/qn_lean_encode.hpp" > "$REF/qntiers_encode.hpp"

INC=(-I"$GEOM" -I"$REF" -I"$ROOT/benchmark" -I"$ROOT/include")
COMMON=($OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter)
FLAGS=(-DQN_GEOM_BUILD_FLAGS="\"$OPT -DNDEBUG -std=c++14 (GCC)\"")
echo "[build] root=$ROOT build=$BUILD opt=$OPT target=$TARGET"

if [ "$TARGET" = "all" ] || [ "$TARGET" = "test" ]; then
  "$CXX" "${COMMON[@]}" "${FLAGS[@]}" "${INC[@]}" "$GEOM/geometry_test.cpp" -lm -o "$BUILD/geometry_test"
  echo "[build] ok: $BUILD/geometry_test"
  mkdir -p "$BUILD/varScalar" "$BUILD/varGeneral"
  "$CXX" "${COMMON[@]}" -DQN_LEAN_NO_SIMD "${FLAGS[@]}" "${INC[@]}" "$GEOM/geometry_test.cpp" -lm -o "$BUILD/varScalar/geometry_test"
  echo "[build] ok: $BUILD/varScalar/geometry_test"
  "$CXX" "${COMMON[@]}" -DQN_GEOM_FORCE_GENERAL=1 "${FLAGS[@]}" "${INC[@]}" "$GEOM/geometry_test.cpp" -lm -o "$BUILD/varGeneral/geometry_test"
  echo "[build] ok: $BUILD/varGeneral/geometry_test"
fi
if [ "$TARGET" = "all" ] || [ "$TARGET" = "bench" ]; then
  "$CXX" "${COMMON[@]}" "${FLAGS[@]}" "${INC[@]}" "$GEOM/geometry_bench.cpp" -lm -o "$BUILD/geometry_bench"
  echo "[build] ok: $BUILD/geometry_bench"
  mkdir -p "$BUILD/varGeneral"
  "$CXX" "${COMMON[@]}" -DQN_GEOM_FORCE_GENERAL=1 "${FLAGS[@]}" "${INC[@]}" "$GEOM/geometry_bench.cpp" -lm -o "$BUILD/varGeneral/geometry_bench"
  echo "[build] ok: $BUILD/varGeneral/geometry_bench"
fi
