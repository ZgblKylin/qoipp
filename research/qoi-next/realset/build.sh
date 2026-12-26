#!/usr/bin/env bash
# Build the round-6 realset benchmark into ignored bin/qoi-next-research/build-realset.
# Usage: build.sh [-O2]
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNR_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-realset}"
REF="$BUILD/ref"
OPT="${1:--O2}"
CXX="${CXX:-g++}"
HOT="$ROOT/research/qoi-next/lean-hot"
TIERS="$ROOT/research/qoi-next/lean-tiers"
GEOM="$ROOT/research/qoi-next/geometry"
REAL="$ROOT/research/qoi-next/realset"
mkdir -p "$BUILD" "$REF"

# Same-process untouched references: qnhot = lean-hot (round-4 source),
# qntiers = lean-tiers (round-3 source); geometry_dispatch.hpp includes them.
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

INC=(-I"$REAL" -I"$GEOM" -I"$REF" -I"$ROOT/benchmark" -I"$ROOT/include" -I"$ROOT/third_party")
echo "[build] root=$ROOT build=$BUILD opt=$OPT"
CC="${CC:-gcc}"
"$CC" "$OPT" -std=c99 -DNDEBUG -w -I"$ROOT/third_party" -c "$ROOT/benchmark/qoy_ref.c" -o "$BUILD/qoy_ref.o"
"$CXX" "$OPT" -std=c++14 -DNDEBUG -w -I"$ROOT/benchmark" -c "$ROOT/benchmark/qoypp_bench_image.cpp" -o "$BUILD/qoypp_bench_image.o"
"$CXX" "$OPT" -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter \
    -DREALSET_BUILD_FLAGS="\"$OPT -DNDEBUG -std=c++14 (GCC)\"" "${INC[@]}" \
    "$REAL/realset_bench.cpp" "$ROOT/benchmark/qoi_ref.cpp" "$BUILD/qoy_ref.o" "$BUILD/qoypp_bench_image.o" \
    -llz4 -lm -o "$BUILD/realset_bench"
echo "[build] ok: $BUILD/realset_bench"